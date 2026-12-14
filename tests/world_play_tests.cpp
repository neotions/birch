#include "../games/birch_demo/demo_world_play.hpp"
#include "../app/world_route.hpp"
#include "../app/world_trace.hpp"
#include "birch/world_play.hpp"

#include <chrono>
#include <iostream>
#include <set>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;
using namespace std::chrono_literals;

void check(bool condition, std::string_view message) {
    if (!condition)
        throw std::runtime_error(std::string(message));
}

void wait_for_spawn(WorldPlay &play) {
    const auto deadline = std::chrono::steady_clock::now() + 15s;
    while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(1ms);
    }
    check(play.ready(), "World spawned on collision-ready terrain");
}

class ActorStepRoom final : public WorldSceneProvider {
  public:
    explicit ActorStepRoom(bool planted = false) : planted_(planted) {}
    [[nodiscard]] WorldBounds bounds() const noexcept override { return {{0,0,0},{256,32,64}}; }
    [[nodiscard]] SceneBiome biome() const noexcept override { return {"actor-step", "Actor Step"}; }
    [[nodiscard]] const MaterialRegistry &materials() const noexcept override { return materials_; }
    [[nodiscard]] Vec3 spawn() const noexcept override { return {5.F,.34F,5.F}; }
    [[nodiscard]] std::size_t plant_capacity() const noexcept override {
        return planted_ ? kColumnWidth : 0;
    }
    [[nodiscard]] SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                                  std::span<MaterialId> cells) const override {
        if (!bounds().contains({x,0,z}))
            return {};
        const auto top = x == 25 ? 9 : x == 34 ? 0 : 1;
        std::fill_n(cells.begin(),top,solid_);
        if (planted_ && z == 0)
            return {top, ScenePlant{{x,top,z}, "Fern"}};
        return {.top=top};
    }
    [[nodiscard]] MaterialId material(CellCoord cell) const override {
        if (!bounds().contains(cell) || cell.x == 34)
            return 0;
        return cell.y == 0 || (cell.x == 25 && cell.y < 9) ? solid_ : 0;
    }
    [[nodiscard]] DistantSurface navigation_surface(std::int64_t, std::int64_t) const override {
        return {1,{.3F,.25F,.25F,1.F}};
    }
  private:
    bool planted_{};
    MaterialRegistry materials_;
    MaterialId solid_ = materials_.add({"test:actor-step", {.3F,.25F,.25F,1.F}});
};

void disjoint_observers_keep_both_plant_populations() {
    ColumnRuntimeConfig config;
    config.radii = {0, 0, 0};
    WorldPlay play{WorldDefinition{std::make_shared<ActorStepRoom>(true)}, nullptr, config, {}, {}, {}, 1};
    wait_for_spawn(play);
    const auto before = play.entities().size();
    check(before > kColumnWidth, "primary observer has plants and a player");
    const std::array<Vec3, 1> remote{Vec3{70.F, .34F, 5.F}};
    play.stream_actor_positions(remote);
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (play.entities().size() == before && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(1ms);
    }
    check(play.entities().size() == before + kColumnWidth, "remote plants fit alongside the primary observer");
}

void mount_rides_use_the_real_player_and_reject_blocked_exits() {
    WorldPlay play{WorldDefinition{std::make_shared<ActorStepRoom>()}};
    wait_for_spawn(play);
    const auto player = play.player_handle();
    const auto health = play.health();
    const auto before = play.position();
    constexpr Vec3 firstSeat{6.4F,1.F,5.F};
    constexpr Vec3 firstCarrier = firstSeat+Vec3{0.F,2.F,0.F};
    const auto carrier = play.spawn_mount({12.F,3.F,5.F});
    check(carrier && play.try_reset_unoccupied_mount(*carrier,firstCarrier),
          "a registered carrier accepts an empty trip before the first rider");
    check(!play.try_reset_unoccupied_mount(player,firstCarrier),
          "the carrier API cannot move the player");
    check(!play.try_mount(player,before) && !play.try_mount(*carrier,{17.F,1.F,5.F}),
          "self-mount and out-of-reach seats are rejected");
    check(play.try_mount(*carrier,firstSeat) && play.mounted_on() == carrier,
          "board an unoccupied mount without replacing the player");
    check(!play.try_reset_unoccupied_mount(*carrier,firstCarrier),
          "an occupied mount cannot be reset from under its rider");
    check(play.player_handle() == player && play.health() == health &&
          play.entities().get(player)->position == firstSeat,
          "boarding keeps player identity and state at the authoritative seat");
    const auto tick = play.time();
    play.tick({.direction={1.F,0.F,0.F},.jump_pressed=true,.sprint=true});
    check(play.position() == firstSeat && play.time() == tick+1U,
          "movement input and gravity are muted while mounted without stopping simulation");
    constexpr Vec3 side{.22F,0.F,0.F};
    check(play.try_step_mount(*carrier,firstCarrier+side),"open swept ride step moves");
    check(!play.try_step_mount(*carrier,firstCarrier+side*2.F) &&
          !play.try_step_mount(*carrier,firstCarrier+Vec3{11.F,0.F,0.F}),
          "the same fixed tick cannot commit a second mount move");
    check(play.position() == firstSeat+side &&
          play.entities().get(*carrier)->position == firstCarrier+side,
          "accepted motion advances both entity poses");
    play.tick({});
    const Vec3 poseCarrier = firstCarrier + side + Vec3{.125F,.125F,0.F};
    const Vec3 poseFeet = firstSeat + side + Vec3{.09375F,.125F,.125F};
    check(!play.try_step_mount_pose(*carrier,poseCarrier,poseFeet+Vec3{0.F,.60F,0.F}) &&
          play.position() == firstSeat+side &&
          play.entities().get(*carrier)->position == firstCarrier+side,
          "an oversized seat step changes neither entity nor consumes the tick");
    check(play.try_step_mount_pose(*carrier,poseCarrier,poseFeet) &&
          play.position() == poseFeet && play.entities().get(player)->position == poseFeet &&
          play.entities().get(*carrier)->position == poseCarrier,
          "an accepted pose places the rider at the new explicit seat");
    play.tick({});
    constexpr Vec3 forward{0.F,0.F,.125F};
    check(play.try_step_mount(*carrier,poseCarrier+forward) &&
          length(play.position()-(poseFeet+forward)) < 1.e-5F,
          "translation-only motion preserves the updated seat offset");

    check(!play.try_dismount(*carrier,{7.F,2.F,5.F}) && play.mounted_on() == carrier,
          "unsupported exit cannot detach or displace the rider");
    const Vec3 exit{6.7F,kWorldVoxelSize+.02F,5.F};
    check(play.try_dismount(*carrier,exit) && !play.mounted_on() && play.position() == exit,
          "a supported, clear exit restores the on-foot motor");

    constexpr Vec3 wallSeat{7.9F,.4F,5.F};
    const Vec3 wallCarrier = wallSeat+Vec3{0.F,2.F,0.F};
    check(play.try_reset_unoccupied_mount(*carrier,wallCarrier) &&
          play.try_mount(*carrier,wallSeat),"empty carrier can serve a second ride");
    const Vec3 beyondWall{9.1F,kWorldVoxelSize+.02F,5.F};
    constexpr Vec3 wallMotion{.35F,0.F,0.F};
    check(!play.try_step_mount_pose(*carrier,wallCarrier+wallMotion,wallSeat+wallMotion) &&
          !play.try_dismount(*carrier,beyondWall) && play.position() == wallSeat &&
          play.entities().get(*carrier)->position == wallCarrier,
          "a live wall blocks both a mounted motion and a supported exit beyond it");
    play.return_to_spawn();
    check(!play.mounted_on(),"reset drops mounted state");
    wait_for_spawn(play);
    check(play.player_handle() == player && play.health() == health,
          "reset preserves player identity and attributes");
    check(play.try_reset_unoccupied_mount(*carrier,firstCarrier) &&
          play.try_mount(*carrier,firstSeat),"reset rider can board again");
    check(play.change_entity_health(player,-health),"mounted player still receives damage");
    play.tick({});
    check(play.player_dead() && !play.mounted_on() && play.player_handle() == player,
          "ordinary death clears the ride and retains player identity");
}

void grounded_actor_steps_are_transactional() {
    WorldPlay play{WorldDefinition{std::make_shared<ActorStepRoom>()}};
    wait_for_spawn(play);
    constexpr Vec3 step{.06F,0.F,0.F};
    constexpr auto feet = kWorldVoxelSize;
    constexpr float radius = .22F, height = 1.8F;
    const auto spawn = [&](Vec3 where) {
        const auto actor = play.spawn_mortal_entity(where,{0.F,10.F,10.F});
        check(actor.has_value(),"step test actor can spawn");
        return *actor;
    };
    const auto clear = spawn({6.5F,feet,5.F});
    const auto before = play.entities().get(clear)->position;
    check(play.try_grounded_actor_step(clear,step,radius,height),"open grounded sweep moves");
    check(play.entities().get(clear)->position == before+step,"accepted entity pose matches the step");
    const auto after = play.entities().get(clear)->position;
    check(!play.try_grounded_actor_step(clear,{.1F,0.F,0.F},radius,height) &&
          !play.try_grounded_actor_step(clear,{0.F,.01F,0.F},radius,height) &&
          play.entities().get(clear)->position == after,"invalid motion cannot move the actor");

    for (const auto obstacle : {25,34}) {
        const auto roleFeet = Vec3{static_cast<float>(obstacle)*kWorldVoxelSize-.25F,feet,5.F};
        const auto actor = spawn(roleFeet);
        check(!play.try_grounded_actor_step(actor,step,radius,height) &&
                  play.entities().get(actor)->position == roleFeet,
              obstacle == 25 ? "wall blocks actor sweep" : "missing support blocks actor sweep");
    }
    const auto distantFeet = Vec3{225.5F*kWorldVoxelSize,feet,5.F};
    const auto distant = spawn(distantFeet);
    check(!play.terrain().collision_ready({3,0}) &&
          !play.try_grounded_actor_step(distant,step,radius,height) &&
          play.entities().get(distant)->position == distantFeet,
          "a distant unloaded actor cannot walk into unknown cells");
}

constexpr int kAuthorOffset = kWorldSceneCenter - 2048;

void column_contract() {
    DemoWorldDefinition definition;
    const auto west = build_column(definition, {kMiniColumn.x - 1, kMiniColumn.z});
    const auto mini = build_column(definition, kMiniColumn);
    const auto repeated = build_column(definition, kMiniColumn);
    const auto westAgain = build_column(definition, {kMiniColumn.x - 1, kMiniColumn.z});
    check(mini.sections.size() == repeated.sections.size() &&
              west.sections.size() == westAgain.sections.size() &&
              mini.storage_bytes() == repeated.storage_bytes(),
          "absolute sampling is stable across column generation order");
    for (std::size_t i = 0; i < mini.sections.size(); ++i) {
        const auto &a = mini.sections[i], &b = repeated.sections[i];
        check(a.section == b.section && a.indices == b.indices &&
                  a.collisionIndices == b.collisionIndices &&
                  a.vertices.size() == b.vertices.size(),
              "matching Mini and full World meshes");
        for (std::size_t j = 0; j < a.vertices.size(); ++j)
            check(a.vertices[j].position == b.vertices[j].position &&
                      a.vertices[j].material == b.vertices[j].material &&
                      a.vertices[j].color == b.vertices[j].color,
                  "matching positions and tints");
    }
    for (const auto *column : {&west, &mini}) {
        for (const auto &mesh : column->sections)
            for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
                const auto &a = mesh.vertices[mesh.indices[i]];
                const auto center = (a.position + mesh.vertices[mesh.indices[i + 1]].position +
                                     mesh.vertices[mesh.indices[i + 2]].position) /
                                        3 +
                                    mesh.origin;
                if (std::abs(center.x - kWorldSceneCenter * kWorldVoxelSize) > .0001F ||
                    a.normal.x == 0)
                    continue;
                const auto y = static_cast<std::int64_t>(std::floor(center.y / kWorldVoxelSize));
                const auto z = static_cast<std::int64_t>(std::floor(center.z / kWorldVoxelSize));
                const auto &materials = definition.materials();
                check(materials[definition.material({kWorldSceneCenter - 1, y, z})].visible !=
                          materials[definition.material({kWorldSceneCenter, y, z})].visible,
                      "halo suppresses faces between two visible seam voxels");
            }
    }

    int depth = 0;
    std::set<ColumnCoord> waterColumns;
    // The pond is authored around the starter area; don't scan the whole
    // streamed extent just to check waterline continuity.
    for (std::int64_t z = kWorldSceneCenter - 128; z < kWorldSceneCenter + 256; ++z)
        for (std::int64_t x = kWorldSceneCenter - 192; x < kWorldSceneCenter + 128; ++x) {
            const int cellDepth = definition.pond_depth(x, z);
            if (!cellDepth)
                continue;
            waterColumns.insert(columnOf({x, 0, z}));
            depth = std::max(depth, cellDepth);
            const auto &materials = definition.materials();
            const int bottom = kPondSurface - cellDepth;
            const auto water = definition.material({x, bottom, z});
            check(materials[water].visible && !materials[water].solid &&
                      definition.material({x, kPondSurface - 1, z}) == water &&
                      materials[definition.material({x, bottom - 1, z})].solid &&
                      !materials[definition.material({x, kPondSurface, z})].visible,
                  "pond has a common waterline and a solid floor");
        }
    check(depth == kPondMaxDepth && waterColumns.size() > 1,
          "pond reaches full depth across columns");

    const auto landmarks = definition.landmarks();
    const auto plaza = landmarks.front().waypoints.front();
    int nearbyHigh = 0, summit = 0;
    for (std::int64_t z = 0; z < kWorldSceneBounds.max.z; z += 32)
        for (std::int64_t x = 0; x < kWorldSceneBounds.max.x; x += 32) {
            const int y = definition.ground_height(x, z);
            summit = std::max(summit, y);
            const auto dx = x - plaza.x, dz = z - plaza.z;
            if (dx * dx + dz * dz <= 96 * 96)
                nearbyHigh = std::max(nearbyHigh, y);
        }
    check(nearbyHigh >= plaza.y + 25 && summit >= 150 && summit < kWorldSceneHeight,
          "nearby shoulders and distant summits use the vertical world extent");
    check(landmarks[0].waypoints.back().y >= plaza.y + 35 &&
              landmarks[1].waypoints.back().y <= plaza.y - 8 &&
              landmarks[2].waypoints.back().y >= plaza.y + 50 &&
              landmarks[3].waypoints.back().y == kPondSurface,
          "the roads reach an elevated forest, low fen, high ridge, and level pond landing");
    for (const auto &landmark : landmarks) {
        int previous = definition.ground_height(plaza.x, plaza.z);
        for (std::size_t i = 1; i < landmark.waypoints.size(); ++i) {
            const auto a = landmark.waypoints[i - 1], b = landmark.waypoints[i];
            const auto steps = std::max(std::abs(b.x - a.x), std::abs(b.z - a.z));
            check(steps > 0, "route segment covers horizontal terrain");
            for (std::int64_t step = 1; step <= steps; ++step) {
                const auto x = a.x + (b.x - a.x) * step / steps;
                const auto z = a.z + (b.z - a.z) * step / steps;
                const int y = definition.ground_height(x, z);
                check(std::abs(y - previous) <= 1 && definition.pond_depth(x, z) == 0,
                      "a graded route makes only single-voxel steps on dry land");
                previous = y;
            }
            check(previous == b.y, "landmark waypoint agrees with its authored grade");
        }
    }
}

void column_envelope() {
    DemoWorldDefinition definition;
    // Sample every height on a grid through the outer cliffs, pond and
    // authored feature boxes. material() remains the per-voxel reference.
    constexpr std::array columns{ColumnCoord{0, 0},
                                 kMiniColumn,
                                 ColumnCoord{kMiniColumn.x - 1, kMiniColumn.z + 2},
                                 ColumnCoord{51, 51},
                                 ColumnCoord{64, 77},
                                 ColumnCoord{79, 59},
                                 ColumnCoord{52, 32},
                                 ColumnCoord{127, 127}};
    for (const auto coord : columns) {
        const auto column = build_column(definition, coord);
        for (int z = 0; z < kColumnWidth; z += 3)
            for (int x = 0; x < kColumnWidth; x += 3)
                for (int y = 0; y < kWorldSceneBounds.max.y; ++y) {
                    const CellCoord cell{coord.x * kColumnWidth + x, y, coord.z * kColumnWidth + z};
                    check(column.material_at(cell) == definition.material(cell),
                          "vertical bound preserves direct material sampling");
                }
    }

    const auto edge = build_column(definition, {0, 0});
    bool buriedCliff = false;
    for (const auto &mesh : edge.sections)
        if (mesh.section.x == 0 && mesh.section.y == 0)
            for (const auto &vertex : mesh.vertices)
                if (vertex.position.x == 0 && vertex.normal.x == -1)
                    buriedCliff = true;
    check(buriedCliff, "world-edge air still exposes the lowest cliff slab");
}

void mini_replay() {
    DemoWorldPlay mini(true);
    wait_for_spawn(mini);
    check(mini.terrain().stats().resident_columns == 4 && mini.plot_visible(),
          "Mini presents the complete four spawn columns");
    const auto &sign = mini.definition().signs().front();
    const auto middle = (sign.object.bounds.min + sign.object.bounds.max) * .5F;
    const auto eye = mini.position() + kWorldEyeOffset;
    const auto label = mini.hover(eye, middle - eye);
    check(label && label->name == sign.object.name && label->detail == sign.destination,
          "targeted sign blade names its destination");
    const auto bounds = scene_bounds(true);
    const auto edge = static_cast<float>(bounds.max.x) * kWorldVoxelSize;
    for (int i = 0; i < 360; ++i) {
        mini.pump();
        mini.tick({{1, 0, 0}, false});
    }
    check(mini.position().x < edge - .30F && mini.grounded(),
          "Mini motor stays on the loaded side of the edge");
    mini.teleport(mini.definition().spawn());
    wait_for_spawn(mini);
    app::WorldRoute garden(app::garden_route(mini.definition(), true, true));
    for (int i = 0; !garden.finished() && i < 1800; ++i) {
        mini.pump();
        garden.step(mini);
    }
    check(garden.finished() && garden.watered(), "Mini shares the garden interaction");

    const auto id = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path =
        std::filesystem::current_path() / ("world-trace-test-" + std::to_string(id) + ".csv");
    app::WorldTrace trace;
    trace.start(path);
    const WorldAim recent{"Birchwood, west", "See \"lodge\"", {}, {}};
    trace.frame(true, true, 5, 16, 78, garden.aim(), mini, mini.terrain().stats(), recent, {}, {});
    trace.stop();
    std::ifstream output(path);
    std::string header, row;
    std::getline(output, header);
    std::getline(output, row);
    output.close();
    std::filesystem::remove(path);
    check(header.find(",hover_name,hover_detail,frame_work_ms,") != std::string::npos && row.starts_with("mark,1,") &&
              row.find(",\"Birchwood, west\",\"See \"\"lodge\"\"\",") != std::string::npos,
          "trace marker captures the current hover with valid CSV quoting");
}

void uphill_walking_pace() {
    DemoWorldPlay play;
    // The straight Ember Ridge road rises one voxel every four cells here.
    constexpr int x = 2103 + kAuthorOffset, z = 2070 + kAuthorOffset;
    const auto start = app::road_feet({x, play.definition().ground_height(x, z), z});
    play.teleport(start);
    wait_for_spawn(play);

    float worst = 1;
    for (int window = 0; window < 8; ++window) {
        const float startX = play.position().x;
        for (int tick = 0; tick < 12; ++tick) {
            const float before = play.position().x;
            play.tick({{1, 0, 0}, false});
            if (window >= 2)
                worst = std::min(worst, play.position().x - before);
            check(play.position().x - before < .08F, "a stair probe cannot lurch the player ahead");
        }
        // At the 5.6 m/s walking cap, 100 ms covers .56 m on level ground.
        if (window >= 2)
            check(play.position().x - startX > .35F,
                  "walking uphill keeps making forward progress");
    }
    constexpr float fullStep = 5.6F * kWorldFixedStep;
    // Hold the existing ~16 mm contact-loss allowance as the walk cap changes.
    check(worst > fullStep - .016F,
          "one-block riser interrupted walking pace: " + std::to_string(worst));
    check(play.position().y >= start.y + 2 * kWorldVoxelSize, "the walk climbed successive risers");
}

void garden_replay() {
    DemoWorldPlay play;
    wait_for_spawn(play);
    const std::vector<EntityHandle> handles(play.npc_handles().begin(), play.npc_handles().end());
    app::WorldRoute route(app::garden_route(play.definition(), false, true));
    GardenPlot control(kWorldCrop, 6, 0);
    bool evicted = false, returned = false;
    std::size_t previousStop = 0;
    GrowthTick lastProgress = play.time();
    while (!route.finished() && play.time() < 120U * 60U) {
        play.pump();
        if (play.plot_visible())
            returned = returned || evicted;
        else
            evicted = true;
        const auto before = play.time();
        const bool wasWatered = route.watered();
        route.step(play);
        if (!wasWatered && route.watered())
            control.setWatered(0, true, before);
        control.advanceTo(play.time());
        check(play.position().y > 8.5F, "real streamed ground supports the crossing");
        if (route.stop() != previousStop) {
            previousStop = route.stop();
            lastProgress = play.time();
        }
        if (play.time() - lastProgress > 3600) {
            std::cerr << "Stopped at " << route.stop() << " target=" << route.target().x << ','
                      << route.target().z << " from=" << play.position().x << ','
                      << play.position().z << '\n';
            break;
        }
        if (play.time() % 4 == 0)
            std::this_thread::sleep_for(1ms);
    }
    check(route.finished() && route.watered() && evicted && returned,
          "motor replay waters, walks beyond retention, and returns");
    while (play.time() % 12 != 0) {
        play.pump();
        play.tick({});
    }
    control.advanceTo(play.time());
    for (std::size_t half = 0; half < 2; ++half)
        for (std::size_t plant = 0; plant < 6; ++plant)
            check(play.garden().growthUnits(half, plant) == control.growthUnits(half, plant) &&
                      play.garden().stage(half, plant) == control.stage(half, plant),
                  "every plant matches the continuous fixed-point control");
    check(play.garden().stage(0, 0) > play.garden().stage(1, 0), "watered plants grow faster");
    check(std::equal(handles.begin(), handles.end(), play.npc_handles().begin(),
                     play.npc_handles().end()),
          "tile residency cannot replace NPC identities");
    const auto stats = play.terrain().stats();
    check(stats.peak_resident_bytes <= 128U * 1024U * 1024U &&
              stats.peak_pending_bytes <= 32U * 1024U * 1024U && stats.peak_pending_jobs <= 4,
          "streamed replay stays under CPU storage and pending caps");

    play.teleport(play.definition().landmarks().front().position);
    wait_for_spawn(play);
    const auto figures = play.figures();
    const auto npc = std::find_if(figures.begin(), figures.end(), [](const auto &figure) {
        return figure.name == "Forester Iona";
    });
    check(npc != figures.end(), "Iona is present after a distant streamed teleport");
    const auto eye = play.position() + kWorldEyeOffset;
    const auto center = (npc->bounds.min + npc->bounds.max) * .5F;
    const auto hovered = play.hover(eye, center - eye);
    check(hovered && hovered->name == npc->name && hovered->entity == handles.front(),
          "crosshair identifies a loaded NPC by its persistent entity handle");
}
} // namespace

int main() {
    try {
        disjoint_observers_keep_both_plant_populations();
        mount_rides_use_the_real_player_and_reject_blocked_exits();
        grounded_actor_steps_are_transactional();
        column_contract();
        column_envelope();
        mini_replay();
        uphill_walking_pace();
        garden_replay();
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
