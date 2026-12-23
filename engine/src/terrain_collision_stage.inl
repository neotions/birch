// Included inside namespace birch in physics.cpp, after PhysicsWorld::Impl.
// No Jolt types escape the physics translation unit.
namespace detail {
struct DetachedTerrainBody {
    JPH::BodyID id;
    std::size_t bytes;
};
} // namespace detail

namespace {
// Shared with the ordinary streaming path: validation, triangulation, shape budget,
// and body configuration must not differ depending on whether this is an edit.
detail::DetachedTerrainBody make_detached_terrain_body(JPH::BodyInterface &bodies,
                                                       const SectionMesh &mesh, std::size_t byteLimit) {
    check_position(mesh.origin);
    if (mesh.collisionIndices.size() % 3 != 0 || mesh.collisionIndices.size() > 3000000)
        throw std::invalid_argument("collision section has an invalid triangle count");
    if (mesh.collisionIndices.empty())
        return {JPH::BodyID{}, 0};

    JPH::TriangleList triangles;
    triangles.reserve(mesh.collisionIndices.size() / 3);
    for (std::size_t i = 0; i < mesh.collisionIndices.size(); i += 3) {
        Vec3 p[3];
        for (std::size_t j = 0; j < 3; ++j) {
            const auto index = mesh.collisionIndices[i + j];
            if (index >= mesh.collisionVertices.size())
                throw std::invalid_argument("collision mesh index is out of range");
            p[j] = mesh.collisionVertices[index];
            check_position(p[j]);
            check_position(p[j] + mesh.origin);
        }
        triangles.emplace_back(jolt(p[0]), jolt(p[1]), jolt(p[2]));
    }
    JPH::MeshShapeSettings settings(triangles);
    const auto shape = settings.Create();
    if (shape.HasError())
        throw std::runtime_error("Jolt collision mesh build failed: " +
                                 std::string(shape.GetError().c_str()));
    const auto bytes = shape.Get()->GetStats().mSizeBytes;
    if (bytes > byteLimit)
        throw std::length_error("World collider exceeds reserved shape byte budget");
    JPH::BodyCreationSettings cfg(shape.Get(), jolt_position(mesh.origin),
                                  JPH::Quat::sIdentity(), JPH::EMotionType::Static, terrain_layer);
    cfg.mFriction = 0.F;
    cfg.mEnhancedInternalEdgeRemoval = true;
    const auto *body = bodies.CreateBody(cfg); // Created, deliberately NOT added.
    if (!body)
        throw std::runtime_error("Jolt collision section capacity exceeded");
    return {body->GetID(), bytes};
}

// Only keys held by a prepared edit incur a notification. In particular an absent
// section that was created and retired between prepare and commit (ABA) invalidates
// just its watchers; no global physics generation invalidates unrelated columns.
using TerrainSectionWatchers = std::unordered_multimap<SectionCoord, bool *, CellHash>;
void notify_terrain_section_change(TerrainSectionWatchers &watchers, SectionCoord key) noexcept {
    if (watchers.empty()) return;
    const auto [first, last] = watchers.equal_range(key);
    for (auto it = first; it != last; ++it)
        *it->second = false;
}
} // namespace

struct TerrainCollisionStage::Impl {
    struct Part {
        SectionCoord key;
        std::uint64_t revision;
        detail::DetachedTerrainBody next{JPH::BodyID{}, 0};
        bool inserted{}; // Transient registry node reserved by adopt, never public.
    };
    PhysicsWorld::Impl &world;
    std::vector<Part> parts;
    std::size_t byteLimit, maxSections, bytes{};
    bool fresh{true}, closed{};

    Impl(PhysicsWorld::Impl &w, std::size_t limit, std::size_t count)
        : world(w), byteLimit(limit), maxSections(count) {
        // PhysicsWorld currently has 8192 body slots. Do not admit an unbounded
        // number of removal-only requests merely because their shape size is zero.
        if (maxSections == 0 || maxSections > 8192)
            throw std::invalid_argument("invalid terrain collision transaction section limit");
    }

    void discard() noexcept {
        if (closed) return;
        for (const auto &part : parts) {
            const auto [first, last] = world.terrain_watchers.equal_range(part.key);
            for (auto it = first; it != last; ++it)
                if (it->second == &fresh) {
                    world.terrain_watchers.erase(it);
                    break;
                }
            if (part.inserted)
                world.sections.erase(part.key);
            if (!part.next.id.IsInvalid())
                world.system.GetBodyInterface().DestroyBody(part.next.id);
        }
        parts.clear();
        bytes = 0;
        closed = true;
    }
    ~Impl() { discard(); }
};

TerrainCollisionStage::TerrainCollisionStage(PhysicsWorld &world, std::size_t stagedShapeByteLimit,
                                           std::size_t maxSections)
    : impl_(std::make_unique<Impl>(*world.impl_, stagedShapeByteLimit, maxSections)) {}
TerrainCollisionStage::~TerrainCollisionStage() = default;
std::size_t TerrainCollisionStage::staged_bytes() const noexcept { return impl_->bytes; }

bool TerrainCollisionStage::prepare(const SectionMesh &mesh) {
    return prepare(mesh.section, mesh);
}

bool TerrainCollisionStage::prepare(SectionCoord section, const SectionMesh &mesh) {
    auto &p = *impl_;
    if (p.closed || !p.fresh) {
        p.discard();
        return false;
    }
    try {
        if (p.parts.size() >= p.maxSections)
            throw std::length_error("terrain collision transaction section limit reached");
        const auto [first, last] = p.world.terrain_watchers.equal_range(section);
        for (auto it = first; it != last; ++it)
            if (it->second == &p.fresh)
                throw std::invalid_argument("duplicate section in terrain collision transaction");
        const auto prior = p.world.sections.find(section);
        if (prior != p.world.sections.end() && prior->second.revision >= mesh.revision) {
            p.discard();
            return false;
        }
        // Register cleanup before any potentially throwing shape build or body creation.
        auto &part = p.parts.emplace_back(Impl::Part{section, mesh.revision});
        p.world.terrain_watchers.emplace(section, &p.fresh);
        part.next = make_detached_terrain_body(p.world.system.GetBodyInterface(), mesh,
                                               p.byteLimit - p.bytes);
        p.bytes += part.next.bytes;
        return true;
    } catch (...) {
        p.discard();
        throw;
    }
}

bool TerrainCollisionStage::remove(SectionCoord section, std::uint64_t newRevision) {
    SectionMesh empty;
    empty.revision = newRevision;
    return prepare(section, empty);
}

bool TerrainCollisionStage::adopt() {
    auto &p = *impl_;
    if (p.closed || !p.fresh || p.parts.empty()) {
        p.discard();
        return false;
    }
    auto &w = p.world;
    auto &bodies = w.system.GetBodyInterface();
    std::vector<JPH::BodyID> adding;
    JPH::BodyInterface::AddState broadPhase{};
    try {
        adding.reserve(p.parts.size());
        if (p.bytes > std::numeric_limits<std::size_t>::max() - w.section_bytes)
            throw std::length_error("terrain collider byte counter overflow");
        for (auto &part : p.parts) {
            if (part.next.id.IsInvalid()) continue;
            // Nodes and Jolt's broadphase may allocate. Do ALL such work while the old
            // world is live. Unpublished placeholders are unobservable on this thread,
            // and discard() erases them if any later preparation fails.
            part.inserted = w.sections.try_emplace(
                part.key, PhysicsWorld::Impl::SectionBody{JPH::BodyID{}, 0, 0}).second;
            adding.push_back(part.next.id);
        }
        if (!adding.empty()) {
            const auto count = static_cast<int>(adding.size());
            broadPhase = bodies.AddBodiesPrepare(adding.data(), count);
            // All bodies are in a single broadphase layer. Jolt may allocate a
            // replacement root in Finalize before linking that layer's subtree.
            // Keep the previous support live through both these calls.
            bodies.AddBodiesFinalize(adding.data(), count, broadPhase,
                                     JPH::EActivation::DontActivate);
        }
    } catch (...) {
        if (broadPhase)
            bodies.AddBodiesAbort(adding.data(), static_cast<int>(adding.size()), broadPhase);
        p.discard();
        throw;
    }

    // New bodies now participate in queries. Only non-allocating bookkeeping
    // and retirement remain, with no interleaved draw or simulation step.
    for (auto &part : p.parts) {
        const auto it = w.sections.find(part.key);
        if (it != w.sections.end()) {
            auto &entry = it->second;
            if (!entry.body.IsInvalid()) {
                bodies.RemoveBody(entry.body);
                bodies.DestroyBody(entry.body);
                w.section_bytes -= entry.bytes;
            }
            if (part.next.id.IsInvalid()) {
                w.sections.erase(it);
            } else {
                entry = {part.next.id, part.revision, part.next.bytes};
                w.section_bytes += part.next.bytes;
                part.next.id = JPH::BodyID{}; // body ownership transferred to PhysicsWorld
            }
        }
        part.inserted = false;
        notify_terrain_section_change(w.terrain_watchers, part.key);
    }
    p.discard(); // unregister observers; no transferred bodies are destroyed
    return true;
}
