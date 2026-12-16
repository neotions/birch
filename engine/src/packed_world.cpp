#include "birch/packed_world.hpp"
#include "terrain_column_input.hpp"

#include <bit>
#include <chrono>
#include <fstream>
#include <future>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <unordered_map>

namespace birch {
namespace {
constexpr std::string_view kMagic = "BIRCHWP1";
constexpr std::uint32_t kVersion = 1;
constexpr std::size_t kHeaderBytes = 88, kIndexBytes = 32;
constexpr std::size_t kMaxColumns = 1U << 20, kMaxFrameBytes = 16U << 20;
constexpr std::size_t kMaxHeight = 8192, kMaxNames = 4096, kMaxNameBytes = 128;
constexpr std::size_t kRays = kColumnWidth * kColumnWidth;
constexpr std::size_t kCacheBytes = 32U << 20, kCacheColumns = 128;
constexpr MaterialId kAir{};
// Build an exact, fixed-stride exterior projection beside the index. Map
// and near-mesh frames remain independent; coarse view queries cannot turn
// every far column into a blocking near-terrain decode on the render thread.
constexpr int kProjectionStep = 8;
constexpr int kProjectionSide = kColumnWidth / kProjectionStep + 1;
constexpr std::size_t kProjectionSampleBytes = 18; // u16 height and four f32 channels.
constexpr std::size_t kProjectionColumnBytes =
    kProjectionSide * kProjectionSide * kProjectionSampleBytes;
constexpr std::uint64_t kMaxProjectionBytes = 64U << 20;
constexpr std::uint64_t projection_bytes(std::uint64_t count) {
    return count <= kMaxProjectionBytes / kProjectionColumnBytes ? count * kProjectionColumnBytes : 0;
}
constexpr int projected_axis(int local) {
    return local == kColumnWidth - 1 ? kProjectionSide - 1
        : local % kProjectionStep == 0 ? local / kProjectionStep : -1;
}

[[noreturn]] void corrupt(std::string_view message) {
    throw std::runtime_error("World pack: " + std::string(message));
}

struct Bytes {
    std::vector<std::uint8_t> data;

    void integer(std::uint64_t n, unsigned width) {
        for (unsigned i = 0; i < width; ++i) {
            data.push_back(static_cast<std::uint8_t>(n & 255U));
            n >>= 8U;
        }
    }
    void coordinate(std::int64_t n) { integer(std::bit_cast<std::uint64_t>(n), 8); }
    void var(std::uint32_t n) {
        while (n >= 128U) {
            data.push_back(static_cast<std::uint8_t>((n & 127U) | 128U));
            n >>= 7U;
        }
        data.push_back(static_cast<std::uint8_t>(n));
    }
    void string(std::string_view s) { data.insert(data.end(), s.begin(), s.end()); }
};

struct Cursor {
    std::span<const std::uint8_t> bytes;
    std::size_t used{};
    std::span<const std::uint8_t> take(std::size_t size) {
        if (size > bytes.size() - used) corrupt("truncated record");
        const auto result = bytes.subspan(used, size);
        used += size;
        return result;
    }
    std::uint64_t integer(unsigned width) {
        const auto s = take(width);
        std::uint64_t n = 0;
        for (unsigned i = 0; i < width; ++i) n |= std::uint64_t{s[i]} << (i * 8U);
        return n;
    }
    std::int64_t coordinate() { return std::bit_cast<std::int64_t>(integer(8)); }
    std::uint32_t var() {
        for (std::uint32_t n = 0, i = 0; i < 5; ++i) {
            const auto byte = static_cast<std::uint32_t>(integer(1));
            if (i == 4 && byte > 15U) corrupt("integer exceeds 32 bits");
            n |= (byte & 127U) << (i * 7U);
            if (byte < 128U) return n;
        }
        corrupt("incomplete variable-length integer");
    }
    void finish() const {
        if (used != bytes.size()) corrupt("unexpected payload bytes");
    }
};

constexpr auto crc_table() {
    std::array<std::uint32_t, 256> result{};
    for (std::uint32_t i = 0; i < result.size(); ++i) {
        auto r = i;
        for (int bit = 0; bit < 8; ++bit)
            r = (r >> 1U) ^ ((r & 1U) != 0U ? 0xedb88320U : 0U);
        result[i] = r;
    }
    return result;
}

std::uint32_t checksum(std::span<const std::uint8_t> bytes) noexcept {
    static constexpr auto table = crc_table();
    auto crc = std::numeric_limits<std::uint32_t>::max();
    for (const auto b : bytes) crc = table[(crc ^ b) & 255U] ^ (crc >> 8U);
    return ~crc;
}

std::array<std::uint32_t, 4> color_bits(Color c) {
    return {std::bit_cast<std::uint32_t>(c.r), std::bit_cast<std::uint32_t>(c.g),
            std::bit_cast<std::uint32_t>(c.b), std::bit_cast<std::uint32_t>(c.a)};
}

std::uint64_t source_identity(const WorldDefinition &world) {
    Bytes w;
    const auto string = [&](std::string_view s) {
        w.integer(s.size(), 8);
        w.string(s);
    };
    string(world.biome()->id);
    w.integer(world.authored_provider()->deep_material(), 2);
    w.integer(world.materials().size(), 8);
    for (std::size_t i = 0; i < world.materials().size(); ++i) {
        const auto &m = world.materials()[static_cast<MaterialId>(i)];
        string(m.name);
        for (auto bit : color_bits(m.color)) w.integer(bit, 4);
        w.integer(m.solid, 1);
        w.integer(m.visible, 1);
        w.integer(m.liquid, 1);
        w.integer(m.textureLayer, 1);
    }
    std::uint64_t hash = 14695981039346656037ULL;
    for (const auto b : w.data) hash = (hash ^ b) * 1099511628211ULL;
    return hash;
}

bool world_bounds_equal(WorldBounds a, WorldBounds b) noexcept {
    return a.min == b.min && a.max == b.max;
}

std::uint64_t column_count(WorldBounds b) {
    constexpr WorldBounds domain{};
    if (b.min.x < domain.min.x || b.min.z < domain.min.z ||
        b.max.x > domain.max.x || b.max.z > domain.max.z ||
        b.min.x >= b.max.x || b.min.z >= b.max.z ||
        b.min.x % kColumnWidth || b.min.z % kColumnWidth ||
        b.max.x % kColumnWidth || b.max.z % kColumnWidth ||
        b.min.y != 0 || b.max.y <= 0 || b.max.y > static_cast<std::int64_t>(kMaxHeight) ||
        b.max.y % kChunkSize)
        corrupt("invalid terrain extent");
    return static_cast<std::uint64_t>((b.max.x - b.min.x) / kColumnWidth) *
           static_cast<std::uint64_t>((b.max.z - b.min.z) / kColumnWidth);
}

bool in_bounds(WorldBounds b, ColumnCoord key) noexcept {
    return key.x >= b.min.x / kColumnWidth && key.x < b.max.x / kColumnWidth &&
           key.z >= b.min.z / kColumnWidth && key.z < b.max.z / kColumnWidth;
}

bool row_major(ColumnCoord a, ColumnCoord b) noexcept {
    return a.z < b.z || (a.z == b.z && a.x < b.x);
}

void validate_count(PackedCoverage coverage, std::uint64_t total, std::uint64_t baked) {
    if (baked > kMaxColumns || baked > total) corrupt("column index exceeds format limits");
    if (coverage == PackedCoverage::complete) {
        if (baked != total) corrupt("complete pack is missing terrain columns");
    } else if (coverage == PackedCoverage::sparse) {
        if (baked == 0 || baked == total) corrupt("sparse packs need both baked and unbaked columns");
    } else if (coverage != PackedCoverage::recipe || baked != 0) {
        corrupt("invalid coverage mode or column count");
    }
}

struct Entry {
    ColumnCoord key;
    std::uint64_t offset;
    std::uint32_t size, crc;
};

struct Header {
    WorldBounds bounds;
    std::uint64_t sourceIdentity;
    WorldPackInfo info;
};

void write_bytes(std::ofstream &out, const Bytes &bytes) {
    out.write(reinterpret_cast<const char *>(bytes.data.data()),
              static_cast<std::streamsize>(bytes.data.size()));
    if (!out) corrupt("could not write file");
}

std::vector<std::uint8_t> read_bytes(std::ifstream &in, std::size_t size) {
    std::vector<std::uint8_t> data(size);
    if (size != 0) {
        in.read(reinterpret_cast<char *>(data.data()), static_cast<std::streamsize>(size));
        if (!in) corrupt("could not read file");
    }
    return data;
}

// Validate the complete index once. Entries are immutable row-major byte
// ranges, not masks shared across mutable columns.
class Archive {
  public:
    explicit Archive(const std::filesystem::path &path) : file_(path, std::ios::binary) {
        if (!file_) corrupt("could not open " + path.string());
        file_.seekg(0, std::ios::end);
        const auto length = static_cast<std::streamoff>(file_.tellg());
        if (length < static_cast<std::streamoff>(kHeaderBytes)) corrupt("missing header");
        file_.seekg(0);
        const auto headerBytes = read_bytes(file_, kHeaderBytes);
        Cursor h{headerBytes};
        const auto magic = h.take(kMagic.size());
        if (!std::equal(magic.begin(), magic.end(), kMagic.begin()) || h.integer(4) != kVersion)
            corrupt("unrecognized format or version");
        const auto coverage = h.integer(4);
        if (coverage > static_cast<unsigned>(PackedCoverage::recipe)) corrupt("unknown coverage mode");
        header.info.coverage = static_cast<PackedCoverage>(coverage);
        header.info.revision = h.integer(8);
        header.bounds.min = {h.coordinate(), 0, h.coordinate()};
        header.bounds.max = {h.coordinate(), h.coordinate(), h.coordinate()};
        header.sourceIdentity = h.integer(8);
        const auto count = h.integer(8);
        const auto projectionCrc = h.integer(8);
        if (projectionCrc > std::numeric_limits<std::uint32_t>::max())
            corrupt("invalid exterior projection checksum");
        h.finish();
        validate_count(header.info.coverage, column_count(header.bounds), count);
        header.info.columns = static_cast<std::size_t>(count);
        header.info.fileBytes = static_cast<std::uint64_t>(length);
        const auto projectionBytes = projection_bytes(count);
        auto next = static_cast<std::uint64_t>(kHeaderBytes) + count * kIndexBytes + projectionBytes;
        if (next > header.info.fileBytes) corrupt("index or exterior projection extends beyond file");
        const auto indexBytes = read_bytes(file_, header.info.columns * kIndexBytes);
        Cursor idx{indexBytes};
        entries_.reserve(header.info.columns);
        for (std::size_t i = 0; i < header.info.columns; ++i) {
            const Entry e{{idx.coordinate(), idx.coordinate()}, idx.integer(8),
                          static_cast<std::uint32_t>(idx.integer(4)),
                          static_cast<std::uint32_t>(idx.integer(4))};
            if (!in_bounds(header.bounds, e.key) ||
                (!entries_.empty() && !row_major(entries_.back().key, e.key)) ||
                e.offset != next || e.size == 0 || e.size > kMaxFrameBytes ||
                e.size > header.info.fileBytes - next)
                corrupt("invalid column entry or byte range");
            next += e.size;
            entries_.push_back(e);
        }
        if (next != header.info.fileBytes) corrupt("unexpected trailing bytes");
        projection_ = read_bytes(file_, static_cast<std::size_t>(projectionBytes));
        if (checksum(projection_) != projectionCrc) corrupt("exterior projection checksum mismatch");
    }

    [[nodiscard]] std::optional<DistantSurface> exterior(std::int64_t x, std::int64_t z) const {
        if (projection_.empty()) return {};
        const auto ix = projected_axis(static_cast<int>(floorMod(x, kColumnWidth)));
        const auto iz = projected_axis(static_cast<int>(floorMod(z, kColumnWidth)));
        if (ix < 0 || iz < 0) return {};
        const auto *entry = find(columnOf({x, 0, z}));
        if (!entry) return {};
        const auto start = static_cast<std::size_t>(entry - entries_.data()) * kProjectionColumnBytes +
            static_cast<std::size_t>(iz * kProjectionSide + ix) * kProjectionSampleBytes;
        Cursor in{std::span{projection_}.subspan(start, kProjectionSampleBytes)};
        const auto height = static_cast<int>(in.integer(2));
        const auto channel = [&]() {
            return std::bit_cast<float>(static_cast<std::uint32_t>(in.integer(4)));
        };
        const Color c{channel(), channel(), channel(), channel()};
        if (height > header.bounds.max.y || !std::isfinite(c.r) || !std::isfinite(c.g) ||
            !std::isfinite(c.b) || !std::isfinite(c.a)) corrupt("invalid exterior projection sample");
        return DistantSurface{height, c};
    }

    [[nodiscard]] const Entry *find(ColumnCoord key) const noexcept {
        const auto found = std::lower_bound(entries_.begin(), entries_.end(), key,
                                            [](const Entry &e, ColumnCoord column) {
                                                return row_major(e.key, column);
                                            });
        return found != entries_.end() && found->key == key ? &*found : nullptr;
    }

    [[nodiscard]] std::vector<std::uint8_t> read(const Entry &e) const {
        std::vector<std::uint8_t> data;
        {
            std::scoped_lock lock(io_);
            file_.clear();
            file_.seekg(static_cast<std::streamoff>(e.offset));
            data = read_bytes(file_, e.size);
        }
        if (checksum(data) != e.crc) corrupt("column checksum mismatch");
        return data;
    }

    Header header{};
  private:
    std::vector<Entry> entries_;
    std::vector<std::uint8_t> projection_;
    mutable std::mutex io_;
    mutable std::ifstream file_;
};

struct Run {
    int end; // Exclusive end; implicit first start = 0 and implicit air above the list.
    MaterialId material;
    friend bool operator==(Run, Run) = default;
};
struct RunHash {
    std::size_t operator()(const std::vector<Run> &runs) const noexcept {
        std::size_t h = 5381;
        for (const auto &r : runs)
            h = (h * 33U) ^ (static_cast<std::size_t>(r.end) << 16U) ^ r.material;
        return h;
    }
};

struct Ray {
    std::uint16_t run{};
    std::int16_t ground{};
    DistantSurface navigation{}, exterior{};
    Color tint{};
};

struct DecodedFrame {
    std::vector<std::vector<Run>> lists;
    std::vector<ScenePlant> roots;
    std::array<Ray, kRays> rays{};

    [[nodiscard]] std::size_t storage_bytes() const noexcept {
        auto bytes = sizeof(DecodedFrame) + sizeof(ScenePlant) * roots.capacity() +
                     sizeof(std::vector<Run>) * lists.capacity();
        for (const auto &list : lists) bytes += sizeof(Run) * list.capacity();
        return bytes;
    }
};

bool finite_color(Color c) noexcept {
    return std::isfinite(c.r) && std::isfinite(c.g) && std::isfinite(c.b) && std::isfinite(c.a);
}

std::size_t ray_index(std::int64_t x, std::int64_t z) noexcept {
    return static_cast<std::size_t>(floorMod(z, kColumnWidth) * kColumnWidth +
                                    floorMod(x, kColumnWidth));
}

struct EncodedFrame {
    Bytes rays, exterior;
    std::size_t plantCount{};
};

EncodedFrame encode_frame(const WorldSceneProvider &source, ColumnCoord key, bool projectExterior) {
    const auto b = source.bounds();
    const auto height = static_cast<int>(b.max.y);
    std::vector<MaterialId> cells(static_cast<std::size_t>(height));
    std::unordered_map<std::vector<Run>, std::uint32_t, RunHash> lists;
    std::map<std::array<std::uint32_t, 4>, std::uint32_t> colors;
    std::vector<ScenePlant> roots;
    std::vector<Run> runs;
    Bytes listBytes, colorBytes, rays, projection;
    std::size_t totalRuns = 0;
    const auto color_index = [&](Color c) {
        if (!finite_color(c)) corrupt("source provided a nonfinite color");
        const auto bits = color_bits(c);
        const auto [it, inserted] = colors.try_emplace(bits, static_cast<std::uint32_t>(colors.size()));
        if (inserted) for (const auto bit : bits) colorBytes.integer(bit, 4);
        return it->second;
    };
    const auto world_y = [&](int y) {
        if (y < 0 || y > height) corrupt("source provided out-of-range ray metadata");
        return static_cast<std::uint32_t>(y);
    };
    for (int z = 0; z < kColumnWidth; ++z) {
        for (int x = 0; x < kColumnWidth; ++x) {
            const auto wx = key.x * kColumnWidth + x, wz = key.z * kColumnWidth + z;
            // The source owns [0, top). Clearing also lets simple providers
            // omit implicit air pockets inside that interval.
            std::fill(cells.begin(), cells.end(), kAir);
            const auto data = source.pack_ray(wx, wz, cells, roots, true);
            auto top = static_cast<int>(world_y(data.top));
            while (top > 0 && cells[static_cast<std::size_t>(top - 1)] == kAir) --top;
            runs.clear();
            for (int start = 0, end = 1; end <= top; ++end) {
                const auto id = cells[static_cast<std::size_t>(start)];
                if (end == top || cells[static_cast<std::size_t>(end)] != id) {
                    if (!source.materials().valid(id)) corrupt("source provided an unknown material");
                    runs.push_back({end, id});
                    start = end;
                }
            }
            const auto [list, inserted] = lists.try_emplace(runs, static_cast<std::uint32_t>(lists.size()));
            if (inserted) {
                totalRuns += runs.size();
                if (totalRuns * sizeof(Run) > kMaxFrameBytes)
                    corrupt("decoded run dictionary exceeds format limit");
                listBytes.var(static_cast<std::uint32_t>(runs.size()));
                for (const auto &run : runs) {
                    listBytes.var(static_cast<std::uint32_t>(run.end));
                    listBytes.var(run.material);
                }
            }
            const bool otherGround = data.ground != data.navigation.height;
            const bool otherExterior = data.exterior.height != data.navigation.height ||
                                       color_bits(data.exterior.color) != color_bits(data.navigation.color);
            const bool otherTint = color_bits(data.tint) != color_bits(data.navigation.color);
            rays.integer((otherGround ? 1U : 0U) | (otherExterior ? 2U : 0U) | (otherTint ? 4U : 0U), 1);
            rays.var(list->second);
            rays.var(world_y(data.navigation.height));
            rays.var(color_index(data.navigation.color));
            if (otherGround) rays.var(world_y(data.ground));
            if (otherExterior) {
                rays.var(world_y(data.exterior.height));
                rays.var(color_index(data.exterior.color));
            }
            if (otherTint) rays.var(color_index(data.tint));
            if (projectExterior && projected_axis(x) >= 0 && projected_axis(z) >= 0) {
                projection.integer(world_y(data.exterior.height), 2);
                for (const auto channel : color_bits(data.exterior.color)) projection.integer(channel, 4);
            }
        }
    }
    if (roots.size() > source.packed_root_capacity(key) || roots.size() > kRays)
        corrupt("source exceeded rooted entity budget");

    Bytes result;
    result.var(static_cast<std::uint32_t>(roots.size()));
    for (const auto &root : roots) {
        if (!b.contains(root.root) || columnOf(root.root) != key ||
            root.name.empty() || root.name.size() > kMaxNameBytes)
            corrupt("source supplied an invalid rooted entity");
        result.var(static_cast<std::uint32_t>(ray_index(root.root.x, root.root.z)));
        result.var(static_cast<std::uint32_t>(root.root.y));
        result.var(static_cast<std::uint32_t>(root.name.size()));
        result.string(root.name);
    }
    result.var(static_cast<std::uint32_t>(lists.size()));
    result.data.insert(result.data.end(), listBytes.data.begin(), listBytes.data.end());
    result.var(static_cast<std::uint32_t>(colors.size()));
    result.data.insert(result.data.end(), colorBytes.data.begin(), colorBytes.data.end());
    result.data.insert(result.data.end(), rays.data.begin(), rays.data.end());
    if (result.data.size() > kMaxFrameBytes) corrupt("encoded column exceeds format limit");
    return {std::move(result), std::move(projection), roots.size()};
}

template <class Intern>
std::shared_ptr<DecodedFrame> decode_frame(std::span<const std::uint8_t> bytes,
    ColumnCoord key, const WorldSceneProvider &source, Intern &&intern) {
    Cursor in{bytes};
    const auto height = static_cast<std::uint32_t>(source.bounds().max.y);
    auto result = std::make_shared<DecodedFrame>();
    const auto count = in.var();
    if (count > source.packed_root_capacity(key) || count > kRays) corrupt("invalid rooted entity count");
    result->roots.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto ray = in.var(), y = in.var(), size = in.var();
        if (ray >= kRays || y >= height || size == 0 || size > kMaxNameBytes)
            corrupt("invalid rooted entity record");
        const auto name = in.take(size);
        if (std::find(name.begin(), name.end(), std::uint8_t{}) != name.end())
            corrupt("invalid rooted entity name");
        result->roots.push_back({{key.x * kColumnWidth + ray % kColumnWidth, y,
                                  key.z * kColumnWidth + ray / kColumnWidth},
            intern({reinterpret_cast<const char *>(name.data()), name.size()})});
    }
    const auto listCount = in.var();
    if (listCount == 0 || listCount > kRays) corrupt("invalid run dictionary count");
    result->lists.resize(listCount);
    std::size_t decodedRuns = 0;
    for (auto &list : result->lists) {
        const auto runCount = in.var();
        decodedRuns += runCount;
        // Bound allocations independently from compressed frame length.
        if (runCount > height || decodedRuns * sizeof(Run) > kMaxFrameBytes)
            corrupt("invalid run count");
        list.reserve(runCount);
        std::uint32_t previousEnd = 0;
        for (std::uint32_t i = 0; i < runCount; ++i) {
            const auto end = in.var(), id = in.var();
            if (end <= previousEnd || end > height || id >= source.materials().size() ||
                (i + 1 == runCount && id == kAir))
                corrupt("invalid voxel run");
            list.push_back({static_cast<int>(end), static_cast<MaterialId>(id)});
            previousEnd = end;
        }
    }
    const auto paletteCount = in.var();
    if (paletteCount == 0 || paletteCount > 3U * kRays) corrupt("invalid color palette count");
    std::vector<Color> colors(paletteCount);
    for (auto &color : colors) {
        const auto channel = [&]() { return std::bit_cast<float>(static_cast<std::uint32_t>(in.integer(4))); };
        color = {channel(), channel(), channel(), channel()};
        if (!finite_color(color)) corrupt("invalid color channel");
    }
    const auto y_value = [&]() {
        const auto y = in.var();
        if (y > height) corrupt("invalid surface height");
        return static_cast<std::int16_t>(y);
    };
    const auto color = [&]() {
        const auto index = in.var();
        if (index >= colors.size()) corrupt("invalid color index");
        return colors[index];
    };
    for (auto &ray : result->rays) {
        const auto flags = in.integer(1);
        const auto list = in.var();
        if (flags > 7U || list >= result->lists.size()) corrupt("invalid ray fields");
        ray.run = static_cast<std::uint16_t>(list);
        ray.navigation = {y_value(), color()};
        ray.ground = (flags & 1U) != 0 ? y_value() : static_cast<std::int16_t>(ray.navigation.height);
        ray.exterior = (flags & 2U) != 0 ? DistantSurface{y_value(), color()} : ray.navigation;
        ray.tint = (flags & 4U) != 0 ? color() : ray.navigation.color;
    }
    in.finish();
    return result;
}


class PackedSource final : public WorldSceneProvider {
  public:
    PackedSource(const std::filesystem::path &path, WorldDefinition authored,
                 PackedCoverage mode, std::uint64_t revision)
        : archive_(path), authored_(authored.shared_provider()) {
        if (archive_.header.info.coverage != mode || archive_.header.info.revision != revision ||
            !world_bounds_equal(archive_.header.bounds, authored.bounds()) ||
            archive_.header.sourceIdentity != source_identity(authored))
            corrupt("wrong authoring revision, coverage, extent or palette");
    }

    [[nodiscard]] WorldBounds bounds() const noexcept override { return archive_.header.bounds; }
    [[nodiscard]] SceneBiome biome() const noexcept override { return authored_->biome(); }
    [[nodiscard]] const MaterialRegistry &materials() const noexcept override { return authored_->materials(); }
    [[nodiscard]] Vec3 spawn() const noexcept override { return authored_->spawn(); }
    [[nodiscard]] bool has_test_fixtures() const noexcept override { return authored_->has_test_fixtures(); }
    [[nodiscard]] bool includes_exterior_shell() const noexcept override { return authored_->includes_exterior_shell(); }
    [[nodiscard]] bool has_garden() const noexcept override { return authored_->has_garden(); }
    [[nodiscard]] std::optional<LiquidSource> liquid_source() const noexcept override { return authored_->liquid_source(); }
    [[nodiscard]] LiquidSpace liquid_space(CellCoord c) const noexcept override { return authored_->liquid_space(c); }
    [[nodiscard]] bool water_motion() const noexcept override { return authored_->water_motion(); }
    [[nodiscard]] Vec3 liquid_current(Vec3 p) const noexcept override { return authored_->liquid_current(p); }
    [[nodiscard]] int pond_depth(std::int64_t x, std::int64_t z) const noexcept override { return authored_->pond_depth(x, z); }
    [[nodiscard]] const std::array<std::array<Vec3, 6>, 2> &plant_positions() const noexcept override {
        return authored_->plant_positions();
    }
    [[nodiscard]] std::span<const SceneResident> pond_life() const noexcept override { return authored_->pond_life(); }
    [[nodiscard]] std::span<const CellCoord> saddle_route() const noexcept override { return authored_->saddle_route(); }
    [[nodiscard]] std::span<const LabStation> laboratory_stations() const noexcept override {
        return authored_->laboratory_stations();
    }
    [[nodiscard]] std::optional<LabLeverPlacement> laboratory_lever() const noexcept override {
        return authored_->laboratory_lever();
    }
    [[nodiscard]] const LabLightingPlacement *laboratory_lighting() const noexcept override {
        return authored_->laboratory_lighting();
    }
    [[nodiscard]] std::optional<LabPartitionPlacement> laboratory_partition() const noexcept override {
        return authored_->laboratory_partition();
    }
    [[nodiscard]] std::optional<LabDemonstrator> laboratory_demonstrator() const noexcept override {
        return authored_->laboratory_demonstrator();
    }
    [[nodiscard]] std::optional<SceneTerrainControl> laboratory_terrain_control() const noexcept override {
        return authored_->laboratory_terrain_control();
    }
    [[nodiscard]] std::string_view laboratory_room(Vec3 feet) const noexcept override {
        return authored_->laboratory_room(feet);
    }
    [[nodiscard]] std::span<const CellCoord> mountain_return() const noexcept override {
        return authored_->mountain_return();
    }
    [[nodiscard]] std::size_t plant_capacity() const noexcept override { return authored_->plant_capacity(); }
    [[nodiscard]] std::optional<std::size_t> total_plant_capacity() const noexcept override {
        return authored_->total_plant_capacity();
    }
    [[nodiscard]] std::size_t packed_root_capacity(ColumnCoord k) const noexcept override {
        return authored_->packed_root_capacity(k);
    }
    [[nodiscard]] int packed_sample_height() const noexcept override { return authored_->packed_sample_height(); }
    [[nodiscard]] MaterialId deep_material() const noexcept override { return authored_->deep_material(); }
    [[nodiscard]] TerrainPresentation terrain_presentation() const noexcept override {
        return authored_->terrain_presentation();
    }
    [[nodiscard]] std::optional<float> fixed_solar_hour() const noexcept override {
        return authored_->fixed_solar_hour();
    }
    [[nodiscard]] AtmosphereLighting atmosphere_lighting() const noexcept override {
        return authored_->atmosphere_lighting();
    }
    [[nodiscard]] std::optional<WeatherProfile> weather_profile() const noexcept override {
        return authored_->weather_profile();
    }
    [[nodiscard]] std::optional<CellCoord> plant_owner(CellCoord c, MaterialId m) const override {
        // The source maps overhanging rendered cells to their entity identity.
        // Occupancy is already resolved by the packed source before this query.
        return authored_->plant_owner(c, m);
    }
    [[nodiscard]] SoundCue step_sound(MaterialId m) const noexcept override { return authored_->step_sound(m); }
    [[nodiscard]] std::span<const SoundSource> shore_sounds() const noexcept override {
        return authored_->shore_sounds();
    }
    [[nodiscard]] std::span<const SceneObject> objects() const noexcept override { return authored_->objects(); }
    [[nodiscard]] std::span<const SceneSign> signs() const noexcept override { return authored_->signs(); }
    [[nodiscard]] std::span<const SceneNpc> npcs() const noexcept override { return authored_->npcs(); }
    [[nodiscard]] std::span<const SceneResident> residents() const noexcept override { return authored_->residents(); }
    [[nodiscard]] std::span<const SceneLandmark> landmarks() const noexcept override { return authored_->landmarks(); }
    [[nodiscard]] std::span<const SceneItemPlacement> item_placements() const noexcept override {
        return authored_->item_placements();
    }

    [[nodiscard]] MaterialId material(CellCoord c) const override {
        if (!bounds().contains(c)) return kAir;
        const auto data = frame(columnOf(c));
        if (!data) return authored_->material(c);
        const auto &runs = data->lists[data->rays[ray_index(c.x, c.z)].run];
        for (const auto &run : runs)
            if (c.y < run.end) return run.material;
        return kAir;
    }
    [[nodiscard]] SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                                  std::span<MaterialId> cells) const override {
        if (!bounds().contains({x, 0, z})) return {};
        const auto data = frame(columnOf({x, 0, z}));
        if (!data) return authored_->sample_column(x, z, cells);
        std::vector<ScenePlant> roots;
        const auto ray = unpack_ray(*data, x, z, cells, roots);
        return {ray.top, roots.empty() ? std::nullopt : std::optional{roots.front()}};
    }
    [[nodiscard]] ScenePackRay pack_ray(std::int64_t x, std::int64_t z,
        std::span<MaterialId> cells, std::vector<ScenePlant> &roots, bool includeViews) const override {
        if (!bounds().contains({x, 0, z})) return {};
        const auto data = frame(columnOf({x, 0, z}));
        return data ? unpack_ray(*data, x, z, cells, roots)
                    : authored_->pack_ray(x, z, cells, roots, includeViews);
    }
    [[nodiscard]] int ground_height(std::int64_t x, std::int64_t z) const override {
        if (!bounds().contains({x, 0, z})) return 0;
        const auto data = frame(columnOf({x, 0, z}));
        return data ? data->rays[ray_index(x, z)].ground : authored_->ground_height(x, z);
    }
    [[nodiscard]] DistantSurface navigation_surface(std::int64_t x, std::int64_t z) const override {
        if (!bounds().contains({x, 0, z})) return {};
        const auto data = frame(columnOf({x, 0, z}));
        return data ? data->rays[ray_index(x, z)].navigation : authored_->navigation_surface(x, z);
    }
    [[nodiscard]] DistantSurface exterior_surface(std::int64_t x, std::int64_t z) const override {
        if (!bounds().contains({x, 0, z})) return {};
        if (const auto projected = archive_.exterior(x, z)) return *projected;
        const auto data = frame(columnOf({x, 0, z}));
        return data ? data->rays[ray_index(x, z)].exterior : authored_->exterior_surface(x, z);
    }

    [[nodiscard]] Color packed_material_tint(MaterialId id, Color tint) const override {
        return authored_->packed_material_tint(id, tint);
    }
    void filter_packed_plants(std::vector<ScenePlant> &roots,
                              const TerrainDeltaSnapshot &edits) const override {
        authored_->filter_packed_plants(roots, edits);
    }
    void decorate_packed_section(SectionMesh &mesh, std::span<const ScenePlant> roots,
                                 const SceneTintAt &tint, std::size_t bytes) const override {
        authored_->decorate_packed_section(mesh, roots, tint, bytes);
    }

    [[nodiscard]] BuiltColumn compile_column(ColumnCoord key, std::size_t byteLimit,
                                              const TerrainDeltaSnapshot &snapshot) const override {
        // A recipe has no occupancy records. A sparse mount may use explicitly
        // unbaked space, but always honors packed bytes on a sampled halo.
        const auto range = bounds();
        if (!in_bounds(range, key)) throw std::out_of_range("World pack: column outside source");
        using Clock = std::chrono::steady_clock;
        const auto pinStart = Clock::now();
        ColumnSourceTiming timing;
        std::array<std::shared_ptr<const DecodedFrame>, 9> pins;
        bool hasBakedNeighbor = false;
        for (int z = -1; z <= 1; ++z) {
            for (int x = -1; x <= 1; ++x) {
                auto &pin = pins[static_cast<std::size_t>((z + 1) * 3 + x + 1)];
                pin = frame({key.x + x, key.z + z}, &timing);
                hasBakedNeighbor = hasBakedNeighbor || static_cast<bool>(pin);
            }
        }
        timing.pin_ms = std::chrono::duration<double, std::milli>(Clock::now() - pinStart).count();
        if (!hasBakedNeighbor) {
            auto built = authored_->compile_column(key, byteLimit, snapshot);
            built.source_timing = timing;
            return built;
        }

        const int height = static_cast<int>(range.max.y);
        const auto deep = deep_material();
        std::span<const ScenePlant> activeRoots;
        const auto rootLimit = packed_root_capacity(key);
        const auto fill = [&](detail::ColumnField &field, std::vector<ScenePlant> &roots) {
            constexpr auto side = detail::ColumnField::side;
            const auto index = detail::ColumnField::index;
            std::vector<MaterialId> fallbackRay(static_cast<std::size_t>(field.height));
            std::vector<ScenePlant> fallbackRoots;
            if (pins[4]) roots = pins[4]->roots;
            for (int z = 0; z < side; ++z) {
                for (int x = 0; x < side; ++x) {
                    const auto wx = field.origin.x + x - 1, wz = field.origin.z + z - 1;
                    if (!range.contains({wx, 0, wz})) {
                        field.uniformBelow = 0; // Only the actual world edge has implicit air.
                        continue;
                    }
                    field.cells[index(x, -1, z)] = deep;
                    const int dx = x == 0 ? 0 : x == side - 1 ? 2 : 1;
                    const int dz = z == 0 ? 0 : z == side - 1 ? 2 : 1;
                    const auto &pin = pins[static_cast<std::size_t>(dz * 3 + dx)];
                    const auto set_tint = [&](Color c) { field.tints[detail::ColumnField::xz(x, z)] = c; };
                    if (pin) {
                        const auto &ray = pin->rays[ray_index(wx, wz)];
                        const auto &runs = pin->lists[ray.run];
                        const auto top = runs.empty() ? 0 : runs.back().end;
                        if (top > field.height) corrupt("packed ray exceeds declared sample height");
                        field.highest = std::max(field.highest, top);
                        field.uniformBelow = std::min(field.uniformBelow, top);
                        set_tint(ray.tint);
                        int start = 0;
                        for (const auto &run : runs) {
                            if (run.material != deep)
                                field.uniformBelow = std::min(field.uniformBelow, start);
                            if (run.material != kAir)
                                for (int y = start; y < run.end; ++y)
                                    field.cells[index(x, y, z)] = run.material;
                            start = run.end;
                        }
                    } else {
                        std::fill(fallbackRay.begin(), fallbackRay.end(), kAir);
                        fallbackRoots.clear();
                        const auto ray = authored_->pack_ray(wx, wz, fallbackRay, fallbackRoots, false);
                        if (ray.top < 0 || ray.top > field.height)
                            corrupt("authored halo exceeds declared sample height");
                        field.highest = std::max(field.highest, ray.top);
                        field.uniformBelow = std::min(field.uniformBelow, ray.top);
                        set_tint(ray.tint);
                        for (int y = 0; y < ray.top; ++y) {
                            const auto id = fallbackRay[static_cast<std::size_t>(y)];
                            if (!materials().valid(id)) corrupt("invalid material in authored halo");
                            field.cells[index(x, y, z)] = id;
                            if (id != deep) field.uniformBelow = std::min(field.uniformBelow, y);
                        }
                        if (dx == 1 && dz == 1) {
                            if (fallbackRoots.size() > rootLimit - roots.size())
                                corrupt("authored roots exceed column capacity");
                            roots.insert(roots.end(), fallbackRoots.begin(), fallbackRoots.end());
                        }
                    }
                }
            }
            filter_packed_plants(roots, snapshot);
            activeRoots = roots;
        };
        const auto tint = [&](const detail::ColumnField &field, CellCoord c, MaterialId id) {
            return packed_material_tint(id, field.tint_at(c));
        };
        const auto decorate = [&](const detail::ColumnField &field, SectionMesh &mesh, std::size_t budget) {
            if (!activeRoots.empty()) {
                const SceneTintAt tintAt = [&](CellCoord c, MaterialId id) { return tint(field, c, id); };
                decorate_packed_section(mesh, activeRoots, tintAt, budget);
            }
        };
        auto built = detail::compile_column(
            key, height, packed_sample_height(), deep, rootLimit, materials(), snapshot, byteLimit,
            fill, tint, decorate, water_motion() ? this : nullptr, weather_profile().has_value());
        built.source_timing = timing;
        return built;
    }

  private:
    struct CacheEntry {
        std::shared_ptr<const DecodedFrame> frame;
        std::size_t bytes;
        std::uint64_t lastUse;
    };

    static ScenePackRay unpack_ray(const DecodedFrame &data, std::int64_t x, std::int64_t z,
        std::span<MaterialId> cells, std::vector<ScenePlant> &roots) {
        const auto &ray = data.rays[ray_index(x, z)];
        const auto &runs = data.lists[ray.run];
        const auto top = runs.empty() ? 0 : runs.back().end;
        if (static_cast<std::size_t>(top) > cells.size()) corrupt("ray destination too short");
        auto position = cells.begin();
        for (const auto &run : runs)
            position = std::fill_n(position, static_cast<std::size_t>(run.end - (position - cells.begin())), run.material);
        for (const auto &root : data.roots)
            if (root.root.x == x && root.root.z == z) roots.push_back(root);
        return {top, ray.ground, ray.navigation, ray.exterior, ray.tint};
    }

    std::shared_ptr<const DecodedFrame> frame(ColumnCoord key, ColumnSourceTiming *timing = nullptr) const {
        using Clock = std::chrono::steady_clock;
        const auto *record = archive_.find(key);
        if (!record) return {};
        {
            std::scoped_lock lock(cacheMutex_);
            if (auto existing = cache_.find(key); existing != cache_.end()) {
                if (timing) ++timing->cache_hits;
                existing->second.lastUse = ++clock_;
                return existing->second.frame;
            }
        }
        const auto readStart = timing ? Clock::now() : Clock::time_point{};
        const auto encoded = archive_.read(*record);
        const auto decodeStart = timing ? Clock::now() : Clock::time_point{};
        if (timing) {
            ++timing->cache_misses;
            timing->encoded_bytes += encoded.size();
            timing->read_ms += std::chrono::duration<double, std::milli>(decodeStart - readStart).count();
        }
        const auto intern = [&](std::string_view name) -> std::string_view {
            std::scoped_lock lock(nameMutex_);
            if (const auto old = names_.find(name); old != names_.end()) return *old;
            if (names_.size() == kMaxNames) corrupt("referenced plant names exceed mount budget");
            // String views retained by live entities must outlast cache eviction.
            return *names_.emplace(name).first;
        };
        auto result = decode_frame(encoded, key, *authored_, intern);
        if (timing)
            timing->decode_ms += std::chrono::duration<double, std::milli>(Clock::now() - decodeStart).count();
        std::scoped_lock lock(cacheMutex_);
        const auto entryBytes = result->storage_bytes();
        const auto [it, inserted] = cache_.try_emplace(key, CacheEntry{result, entryBytes, ++clock_});
        if (!inserted) {
            it->second.lastUse = clock_;
            return it->second.frame;
        }
        cacheBytes_ += entryBytes;
        while (cacheBytes_ > kCacheBytes || cache_.size() > kCacheColumns) {
            const auto oldest = std::min_element(cache_.begin(), cache_.end(), [](const auto &a, const auto &b) {
                return a.second.lastUse < b.second.lastUse;
            });
            cacheBytes_ -= oldest->second.bytes;
            cache_.erase(oldest);
        }
        return result;
    }

    Archive archive_;
    std::shared_ptr<const WorldSceneProvider> authored_;
    mutable std::mutex cacheMutex_, nameMutex_;
    mutable std::map<ColumnCoord, CacheEntry> cache_;
    mutable std::set<std::string, std::less<>> names_;
    mutable std::uint64_t clock_{};
    mutable std::size_t cacheBytes_{};
};
} // namespace

ScenePackRay WorldSceneProvider::pack_ray(std::int64_t x, std::int64_t z,
    std::span<MaterialId> cells, std::vector<ScenePlant> &roots, bool includeViews) const {
    const auto sample = sample_column(x, z, cells);
    if (sample.plant) roots.push_back(*sample.plant);
    if (!includeViews) return {sample.top};
    const auto nav = navigation_surface(x, z);
    return {sample.top, ground_height(x, z), nav, exterior_surface(x, z), nav.color};
}

void write_world_pack(const std::filesystem::path &path, const WorldDefinition &authored,
                      std::span<const ColumnCoord> selected, PackedCoverage coverage,
                      std::uint64_t revision) {
    const auto b = authored.bounds();
    const auto total = column_count(b);
    const auto count = selected.empty() && coverage == PackedCoverage::complete ? total : selected.size();
    validate_count(coverage, total, count);
    std::vector<ColumnCoord> keys(selected.begin(), selected.end());
    if (selected.empty() && coverage == PackedCoverage::complete) {
        keys.reserve(static_cast<std::size_t>(total));
        for (auto z = b.min.z / kColumnWidth; z < b.max.z / kColumnWidth; ++z)
            for (auto x = b.min.x / kColumnWidth; x < b.max.x / kColumnWidth; ++x)
                keys.push_back({x, z});
    } else {
        std::sort(keys.begin(), keys.end(), row_major);
        if (std::adjacent_find(keys.begin(), keys.end()) != keys.end()) corrupt("duplicate source column");
        for (const auto key : keys)
            if (!in_bounds(b, key)) corrupt("requested bake column lies outside source");
    }
    auto temporary = path;
    temporary += ".partial";
    try {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (!out) corrupt("could not create " + temporary.string());
        Bytes header;
        header.string(kMagic);
        header.integer(kVersion, 4);
        header.integer(static_cast<unsigned>(coverage), 4);
        header.integer(revision, 8);
        header.coordinate(b.min.x);
        header.coordinate(b.min.z);
        header.coordinate(b.max.x);
        header.coordinate(b.max.y);
        header.coordinate(b.max.z);
        header.integer(source_identity(authored), 8);
        header.integer(count, 8);
        header.integer(0, 8);
        write_bytes(out, header);
        const auto tableBytes = keys.size() * kIndexBytes;
        const auto projectionBytes = projection_bytes(count);
        auto offset = static_cast<std::uint64_t>(header.data.size() + tableBytes) + projectionBytes;
        out.seekp(static_cast<std::streamoff>(offset));
        Bytes table, projection;
        table.data.reserve(tableBytes);
        projection.data.reserve(static_cast<std::size_t>(projectionBytes));
        const auto &source = *authored.authored_provider();
        auto remainingPlants = source.total_plant_capacity();
        // The workers build a bounded batch in parallel, but both index and
        // payload order are deterministic. Only this thread owns the archive.
        constexpr std::size_t batchSize = 32;
        const auto workers = std::clamp<std::size_t>(std::thread::hardware_concurrency(), 1, 12);
        for (std::size_t start = 0; start < keys.size(); start += batchSize) {
            const auto n = std::min(batchSize, keys.size() - start);
            const auto jobs = std::min(n, workers);
            std::vector<EncodedFrame> frames(n);
            std::vector<std::future<void>> tasks;
            const auto bake = [&](std::size_t worker) {
                for (std::size_t i = worker; i < n; i += jobs)
                    frames[i] = encode_frame(source, keys[start + i], projectionBytes != 0);
            };
            for (std::size_t worker = 1; worker < jobs; ++worker)
                tasks.push_back(std::async(std::launch::async, bake, worker));
            bake(0);
            for (auto &task : tasks) task.get();
            for (std::size_t i = 0; i < n; ++i) {
                const auto key = keys[start + i];
                if (remainingPlants) {
                    if (frames[i].plantCount > *remainingPlants)
                        corrupt("source exceeded scene plant capacity");
                    *remainingPlants -= frames[i].plantCount;
                }
                const auto &data = frames[i].rays;
                const auto &summary = frames[i].exterior.data;
                projection.data.insert(projection.data.end(), summary.begin(), summary.end());
                table.coordinate(key.x);
                table.coordinate(key.z);
                table.integer(offset, 8);
                table.integer(data.data.size(), 4);
                table.integer(checksum(data.data), 4);
                write_bytes(out, data);
                offset += data.data.size();
            }
        }
        if (projection.data.size() != projectionBytes) corrupt("projection size did not match its index");
        out.seekp(static_cast<std::streamoff>(header.data.size() - 8U));
        Bytes projectionStamp;
        projectionStamp.integer(checksum(projection.data), 8);
        write_bytes(out, projectionStamp);
        write_bytes(out, table);
        write_bytes(out, projection);
        out.close();
        if (!out) corrupt("could not finalize file");
        std::filesystem::rename(temporary, path);
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        throw;
    }
}

WorldPackInfo inspect_world_pack(const std::filesystem::path &path) {
    return Archive{path}.header.info;
}

WorldDefinition mount_world_pack(const std::filesystem::path &path, WorldDefinition authored,
                                 PackedCoverage coverage, std::uint64_t revision) {
    return WorldDefinition(std::make_shared<PackedSource>(path, std::move(authored), coverage, revision));
}
} // namespace birch

