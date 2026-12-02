#include "birch/content.hpp"
#include "birch/path.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <limits>
#include <locale>
#include <set>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <yaml-cpp/eventhandler.h>
#include <yaml-cpp/parser.h>
#include <yaml-cpp/yaml.h>

namespace birch {
namespace {
std::string quote_json(const std::string &value) {
    std::string out = "\"";
    for (char ch : value) {
        const auto c = static_cast<unsigned char>(ch);
        switch (c) {
        case '\\':
            out += "\\\\";
            break;
        case '"':
            out += "\\\"";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            if (c < 0x20) {
                const char *hex = "0123456789abcdef";
                out += "\\u00";
                out += hex[c >> 4];
                out += hex[c & 15];
            } else
                out += static_cast<char>(c);
        }
    }
    return out + '"';
}
[[noreturn]] void fail(const std::string &code, const std::filesystem::path &file,
                       const std::string &path, const YAML::Mark &mark,
                       const std::string &message) {
    throw ContentError(
        {code, path_to_utf8(file), path, message, mark.is_null() ? 0 : mark.line + 1});
}
struct StructureGuard final : YAML::EventHandler {
    std::filesystem::path file;
    int depth = 0, documents = 0;
    std::size_t nodes = 0;
    explicit StructureGuard(std::filesystem::path path) : file(std::move(path)) {}
    void check(const YAML::Mark &m, const std::string &tag = {}, YAML::anchor_t anchor = 0) {
        if (++nodes > 50000)
            fail("E_LIMIT", file, "$", m, "YAML exceeds 50000 nodes");
        if (anchor != 0)
            fail("E_YAML_ANCHOR", file, "$", m, "anchors and aliases are not supported");
        if (!tag.empty() && tag != "?" && tag != "!")
            fail("E_YAML_TAG", file, "$", m, "explicit YAML tags are not supported");
    }
    void enter(const YAML::Mark &m, const std::string &tag, YAML::anchor_t a) {
        check(m, tag, a);
        if (++depth > 32)
            fail("E_LIMIT", file, "$", m, "YAML nesting exceeds 32 levels");
    }
    void OnDocumentStart(const YAML::Mark &m) override {
        if (++documents > 1)
            fail("E_YAML_DOCUMENT", file, "$", m, "exactly one YAML document is required");
    }
    void OnDocumentEnd() override {}
    void OnNull(const YAML::Mark &m, YAML::anchor_t a) override {
        check(m, {}, a);
    }
    void OnAlias(const YAML::Mark &m, YAML::anchor_t) override {
        fail("E_YAML_ALIAS", file, "$", m, "YAML aliases are not supported");
    }
    void OnScalar(const YAML::Mark &m, const std::string &t, YAML::anchor_t a,
                  const std::string &) override {
        check(m, t, a);
    }
    void OnSequenceStart(const YAML::Mark &m, const std::string &t, YAML::anchor_t a,
                         YAML::EmitterStyle::value) override {
        enter(m, t, a);
    }
    void OnSequenceEnd() override {
        --depth;
    }
    void OnMapStart(const YAML::Mark &m, const std::string &t, YAML::anchor_t a,
                    YAML::EmitterStyle::value) override {
        enter(m, t, a);
    }
    void OnMapEnd() override {
        --depth;
    }
};
struct Source {
    std::filesystem::path file;
    YAML::Node root;
    explicit Source(std::filesystem::path path) : file(std::move(path)) {
        std::error_code ec;
        const auto bytes = std::filesystem::file_size(file, ec);
        if (ec)
            fail("E_IO", file, "$", YAML::Mark::null_mark(), "cannot read file: " + ec.message());
        if (bytes > 2 * 1024 * 1024)
            fail("E_LIMIT", file, "$", YAML::Mark::null_mark(), "YAML file exceeds 2 MiB");
        std::ifstream in(file, std::ios::binary);
        if (!in)
            fail("E_IO", file, "$", YAML::Mark::null_mark(), "cannot open file");
        const std::string text((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
        try {
            std::istringstream stream(text);
            YAML::Parser parser(stream);
            StructureGuard guard(file);
            while (parser.HandleNextDocument(guard)) {
            }
            root = YAML::Load(text);
            unique(root, "$");
        } catch (const YAML::Exception &e) {
            fail("E_YAML", file, "$", e.mark, e.msg);
        }
    }
    [[noreturn]] void error(const std::string &code, const YAML::Node &n, const std::string &p,
                            const std::string &message) const {
        fail(code, file, p, n.Mark(), message);
    }
    void unique(const YAML::Node &n, const std::string &p) const {
        if (n.IsMap()) {
            std::set<std::string> seen;
            for (const auto &pair : n) {
                if (!pair.first.IsScalar())
                    error("E_KEY", pair.first, p, "mapping keys must be strings");
                const std::string key = pair.first.Scalar();
                if (!seen.insert(key).second)
                    error("E_DUPLICATE", pair.first, p + "." + key, "duplicate field");
                if (key == "<<")
                    error("E_YAML_MERGE", pair.first, p, "YAML merge keys are not supported");
                unique(pair.second, p + "." + key);
            }
        } else if (n.IsSequence()) {
            for (std::size_t i = 0; i < n.size(); ++i)
                unique(n[i], p + "[" + std::to_string(i) + "]");
        }
    }
    void map(const YAML::Node &n, const std::string &p,
             std::initializer_list<std::string_view> fields) const {
        if (!n.IsMap())
            error("E_TYPE", n, p, "expected a mapping");
        for (const auto &pair : n) {
            const auto key = pair.first.Scalar();
            if (std::find(fields.begin(), fields.end(), key) == fields.end())
                error("E_UNKNOWN", pair.first, p + "." + key, "unknown field");
        }
        for (const auto field : fields)
            if (!n[std::string(field)])
                error("E_REQUIRED", n, p + "." + std::string(field), "required field is missing");
    }
    void sequence(const YAML::Node &n, const std::string &p, std::size_t min,
                  std::size_t max) const {
        if (!n.IsSequence())
            error("E_TYPE", n, p, "expected a sequence");
        if (n.size() < min || n.size() > max)
            error("E_LIMIT", n, p,
                  "sequence size must be between " + std::to_string(min) + " and " +
                      std::to_string(max));
    }
    std::string string(const YAML::Node &n, const std::string &p) const {
        if (!n.IsScalar())
            error("E_TYPE", n, p, "expected a string");
        const auto value = n.Scalar();
        if (value.empty() || value.size() > 160)
            error("E_RANGE", n, p, "string must contain 1 to 160 bytes");
        if (std::any_of(value.begin(), value.end(),
                        [](unsigned char c) { return c < 32 || c == 127; }))
            error("E_RANGE", n, p, "control characters are not allowed");
        return value;
    }
    std::int64_t integer(const YAML::Node &n, const std::string &p, std::int64_t min,
                         std::int64_t max) const {
        if (!n.IsScalar())
            error("E_TYPE", n, p, "expected an integer");
        const auto text = n.Scalar();
        std::int64_t value = 0;
        const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
        if (result.ec != std::errc{} || result.ptr != text.data() + text.size())
            error("E_INTEGER", n, p, "expected a base-10 integer");
        if (value < min || value > max)
            error("E_RANGE", n, p,
                  "integer must be between " + std::to_string(min) + " and " + std::to_string(max));
        return value;
    }
    float number(const YAML::Node &n, const std::string &p, float min, float max) const {
        if (!n.IsScalar())
            error("E_TYPE", n, p, "expected a finite number");
        const auto text = n.Scalar();
        // Some Apple libc++ versions have integer from_chars but no floating
        // overload. Validate the same decimal grammar explicitly, then parse in
        // the classic locale so editor/system locales cannot alter YAML values.
        std::size_t cursor = !text.empty() && text.front() == '-' ? 1 : 0;
        bool digits = false, nonzero = false;
        auto consume_digits = [&]() {
            while (cursor < text.size() && text[cursor] >= '0' && text[cursor] <= '9') {
                nonzero = nonzero || text[cursor] != '0';
                digits = true;
                ++cursor;
            }
        };
        consume_digits();
        if (cursor < text.size() && text[cursor] == '.') {
            ++cursor;
            consume_digits();
        }
        bool valid = digits;
        if (cursor < text.size() && (text[cursor] == 'e' || text[cursor] == 'E')) {
            ++cursor;
            if (cursor < text.size() && (text[cursor] == '+' || text[cursor] == '-'))
                ++cursor;
            const auto exponent_start = cursor;
            while (cursor < text.size() && text[cursor] >= '0' && text[cursor] <= '9')
                ++cursor;
            valid = valid && cursor > exponent_start;
        }
        float value = 0;
        std::istringstream stream(text);
        stream.imbue(std::locale::classic());
        stream >> std::noskipws >> value;
        if (!valid || cursor != text.size() || !stream || !std::isfinite(value) ||
            (value == 0 && nonzero))
            error("E_NUMBER", n, p, "expected a finite decimal number");
        if (value < min || value > max)
            error("E_RANGE", n, p,
                  "number must be between " + std::to_string(min) + " and " + std::to_string(max));
        return value;
    }
    Vec3 vec(const YAML::Node &n, const std::string &p, float min = -4096, float max = 4096) const {
        sequence(n, p, 3, 3);
        return {number(n[0], p + "[0]", min, max), number(n[1], p + "[1]", min, max),
                number(n[2], p + "[2]", min, max)};
    }
    CellCoord cell(const YAML::Node &n, const std::string &p) const {
        sequence(n, p, 3, 3);
        return {integer(n[0], p + "[0]", -4096, 4096), integer(n[1], p + "[1]", -4096, 4096),
                integer(n[2], p + "[2]", -4096, 4096)};
    }
    void version(const YAML::Node &n) const {
        integer(n["schema_version"], "$.schema_version", 1, 1);
    }
};
std::filesystem::path bounded_path(const Source &source, const YAML::Node &node,
                                   const std::string &field, const std::filesystem::path &root) {
    const auto relative = path_from_utf8(source.string(node, field));
    if (relative.is_absolute() || relative.has_root_name())
        source.error("E_PATH", node, field, "path must be relative to the game package");
    for (const auto &component : relative)
        if (component == "..")
            source.error("E_PATH", node, field, "parent traversal is forbidden");
    std::error_code ec;
    const auto result = std::filesystem::canonical(root / relative, ec);
    if (ec)
        source.error("E_IO", node, field,
                     "referenced file is unavailable: " + path_to_utf8(relative));
    const auto within = result.lexically_relative(root);
    if (within.empty() || *within.begin() == ".." || !std::filesystem::is_regular_file(result))
        source.error("E_PATH", node, field, "referenced file must remain inside the game package");
    return result;
}
MotorConfig load_motor(const std::filesystem::path &path) {
    Source s(path);
    const auto &n = s.root;
    s.map(
        n, "$",
        {"schema_version", "id", "capsule", "ground", "air", "gravity_mps2", "jump", "collision"});
    s.version(n);
    s.string(n["id"], "$.id");
    s.map(n["capsule"], "$.capsule", {"radius_m", "standing_height_m"});
    s.map(n["ground"], "$.ground", {"max_speed_mps", "acceleration_mps2", "braking_mps2"});
    s.map(n["air"], "$.air", {"acceleration_mps2"});
    s.map(n["jump"], "$.jump", {"height_m", "coyote_time_s", "buffer_time_s"});
    s.map(n["collision"], "$.collision", {"step_height_m", "max_slope_deg"});
    MotorConfig m;
    m.radius = s.number(n["capsule"]["radius_m"], "$.capsule.radius_m", 0.1F, 1.0F);
    m.standing_height =
        s.number(n["capsule"]["standing_height_m"], "$.capsule.standing_height_m", 0.3F, 3.0F);
    if (m.standing_height <= 2 * m.radius)
        s.error("E_RELATION", n["capsule"], "$.capsule",
                "standing height must exceed twice the capsule radius");
    m.max_speed = s.number(n["ground"]["max_speed_mps"], "$.ground.max_speed_mps", 0.1F, 30.0F);
    m.ground_acceleration =
        s.number(n["ground"]["acceleration_mps2"], "$.ground.acceleration_mps2", 0.1F, 200.0F);
    m.braking = s.number(n["ground"]["braking_mps2"], "$.ground.braking_mps2", 0.1F, 200.0F);
    m.air_acceleration = s.number(n["air"]["acceleration_mps2"], "$.air.acceleration_mps2", 0, 100);
    if (m.air_acceleration <= 0)
        s.error("E_RANGE", n["air"]["acceleration_mps2"], "$.air.acceleration_mps2",
                "air acceleration must be greater than zero");
    m.gravity = s.number(n["gravity_mps2"], "$.gravity_mps2", 0.1F, 100);
    m.jump_height = s.number(n["jump"]["height_m"], "$.jump.height_m", 0.1F, 5);
    m.coyote_time = s.number(n["jump"]["coyote_time_s"], "$.jump.coyote_time_s", 0, 0.5F);
    m.jump_buffer = s.number(n["jump"]["buffer_time_s"], "$.jump.buffer_time_s", 0, 0.5F);
    m.step_height = s.number(n["collision"]["step_height_m"], "$.collision.step_height_m", 0, 0.5F);
    m.max_slope_deg = s.number(n["collision"]["max_slope_deg"], "$.collision.max_slope_deg", 0, 60);
    if (m.max_slope_deg <= 0)
        s.error("E_RANGE", n["collision"]["max_slope_deg"], "$.collision.max_slope_deg",
                "slope limit must be greater than zero");
    if (m.step_height >= m.standing_height / 2)
        s.error("E_RELATION", n["collision"], "$.collision.step_height_m",
                "step height must be below half the capsule height");
    return m;
}
void clear_spawn(const Source &s, const YAML::Node &node, const std::string &path, const Vec3 &p,
                 const GameConfig &g) {
    // Conservative upright capsule envelope: rejects authored spawn placements intersecting solid
    // terrain.
    for (const auto &b : g.terrain) {
        const float vx = g.voxel_size;
        if (p.x + g.motor.radius > static_cast<float>(b.min.x) * vx &&
            p.x - g.motor.radius < static_cast<float>(b.max.x + 1) * vx &&
            p.z + g.motor.radius > static_cast<float>(b.min.z) * vx &&
            p.z - g.motor.radius < static_cast<float>(b.max.z + 1) * vx &&
            p.y + g.motor.standing_height > static_cast<float>(b.min.y) * vx &&
            p.y + 0.01F < static_cast<float>(b.max.y + 1) * vx)
            s.error("E_SPAWN_BLOCKED", node, path, "spawn capsule overlaps solid terrain");
    }
}
void load_map(const std::filesystem::path &path, GameConfig &g) {
    Source s(path);
    const auto &n = s.root;
    s.map(n, "$",
          {"schema_version", "spawn", "spawn_yaw_rad", "kill_y", "materials", "terrain",
           "checkpoints", "pickup_prefabs", "pickups"});
    s.version(n);
    g.spawn = s.vec(n["spawn"], "$.spawn");
    g.spawn_yaw = s.number(n["spawn_yaw_rad"], "$.spawn_yaw_rad", -6.2832F, 6.2832F);
    g.kill_y = s.number(n["kill_y"], "$.kill_y", -4096, 4096);
    if (g.kill_y >= g.spawn.y)
        s.error("E_RELATION", n["kill_y"], "$.kill_y", "kill plane must be below spawn");
    s.sequence(n["materials"], "$.materials", 1, 32);
    std::set<std::uint16_t> materials;
    std::set<std::string> names;
    for (std::size_t i = 0; i < n["materials"].size(); ++i) {
        const auto m = n["materials"][i];
        const std::string p = "$.materials[" + std::to_string(i) + "]";
        s.map(m, p, {"id", "name", "color"});
        const auto id = static_cast<std::uint16_t>(s.integer(m["id"], p + ".id", 1, 255));
        const auto name = s.string(m["name"], p + ".name");
        if (name.size() > 128)
            s.error("E_RANGE", m["name"], p + ".name", "material name exceeds 128 bytes");
        if (name == "birch:air")
            s.error("E_RESERVED_NAME", m["name"], p + ".name",
                    "birch:air is reserved for material zero");
        if (!materials.insert(id).second || !names.insert(name).second)
            s.error("E_DUPLICATE_ID", m, p, "material id and name must each be unique");
        if (id != i + 1)
            s.error("E_MATERIAL_ORDER", m["id"], p + ".id",
                    "material IDs must be contiguous and ordered starting at 1");
        g.materials.push_back({id, name, s.vec(m["color"], p + ".color", 0, 1)});
    }
    s.sequence(n["terrain"], "$.terrain", 1, 512);
    std::int64_t cells = 0;
    for (std::size_t i = 0; i < n["terrain"].size(); ++i) {
        const auto b = n["terrain"][i];
        const std::string p = "$.terrain[" + std::to_string(i) + "]";
        s.map(b, p, {"min", "max", "material"});
        TerrainBox box{
            s.cell(b["min"], p + ".min"), s.cell(b["max"], p + ".max"),
            static_cast<std::uint16_t>(s.integer(b["material"], p + ".material", 1, 255))};
        if (box.min.x > box.max.x || box.min.y > box.max.y || box.min.z > box.max.z)
            s.error("E_BOUNDS", b, p, "box min must not exceed inclusive max on any axis");
        if (!materials.contains(box.material))
            s.error("E_REFERENCE", b["material"], p + ".material", "unknown material id");
        cells +=
            (box.max.x - box.min.x + 1) * (box.max.y - box.min.y + 1) * (box.max.z - box.min.z + 1);
        if (cells > 250000)
            s.error("E_LIMIT", b, p, "authored terrain exceeds the 250000-cell limit");
        g.terrain.push_back(box);
    }
    s.sequence(n["checkpoints"], "$.checkpoints", 1, 32);
    names.clear();
    for (std::size_t i = 0; i < n["checkpoints"].size(); ++i) {
        const auto c = n["checkpoints"][i];
        const std::string p = "$.checkpoints[" + std::to_string(i) + "]";
        s.map(c, p, {"id", "position", "radius"});
        const auto id = s.string(c["id"], p + ".id");
        if (!names.insert(id).second)
            s.error("E_DUPLICATE_ID", c, p, "checkpoint id must be unique");
        CheckpointDef cp{id, s.vec(c["position"], p + ".position"),
                         s.number(c["radius"], p + ".radius", 0.3F, 8)};
        if (cp.position.y <= g.kill_y)
            s.error("E_RELATION", c, p, "checkpoint must be above the kill plane");
        g.checkpoints.push_back(cp);
    }
    s.sequence(n["pickup_prefabs"], "$.pickup_prefabs", 0, 16);
    std::unordered_map<std::string, PickupDef> prefabs;
    for (std::size_t i = 0; i < n["pickup_prefabs"].size(); ++i) {
        const auto v = n["pickup_prefabs"][i];
        const std::string p = "$.pickup_prefabs[" + std::to_string(i) + "]";
        s.map(v, p, {"id", "shape", "radius", "color", "score"});
        const auto id = s.string(v["id"], p + ".id");
        if (s.string(v["shape"], p + ".shape") != "sphere")
            s.error("E_ENUM", v["shape"], p + ".shape",
                    "only sphere pickup prefabs are supported in schema 1");
        PickupDef prefab{id,
                         {},
                         s.number(v["radius"], p + ".radius", 0.1F, 2),
                         s.vec(v["color"], p + ".color", 0, 1),
                         static_cast<int>(s.integer(v["score"], p + ".score", 1, 1000))};
        if (!prefabs.emplace(id, prefab).second)
            s.error("E_DUPLICATE_ID", v, p, "pickup prefab id must be unique");
    }
    s.sequence(n["pickups"], "$.pickups", 0, 128);
    names.clear();
    for (std::size_t i = 0; i < n["pickups"].size(); ++i) {
        const auto v = n["pickups"][i];
        const std::string p = "$.pickups[" + std::to_string(i) + "]";
        s.map(v, p, {"id", "prefab", "position"});
        const auto id = s.string(v["id"], p + ".id");
        if (!names.insert(id).second)
            s.error("E_DUPLICATE_ID", v, p, "pickup id must be unique");
        const auto prefab = s.string(v["prefab"], p + ".prefab");
        const auto found = prefabs.find(prefab);
        if (found == prefabs.end())
            s.error("E_REFERENCE", v["prefab"], p + ".prefab", "unknown pickup prefab");
        auto pickup = found->second;
        pickup.id = id;
        pickup.position = s.vec(v["position"], p + ".position");
        g.pickups.push_back(pickup);
    }
    clear_spawn(s, n["spawn"], "$.spawn", g.spawn, g);
    for (std::size_t i = 0; i < g.checkpoints.size(); ++i)
        clear_spawn(s, n["checkpoints"][i], "$.checkpoints[" + std::to_string(i) + "].position",
                    g.checkpoints[i].position, g);
}
} // namespace
std::string Diagnostic::text() const {
    return file + (line ? ":" + std::to_string(line) : "") + ": " + code + " " + path + ": " +
           message;
}
std::string Diagnostic::json() const {
    return "{\"code\":" + quote_json(code) + ",\"file\":" + quote_json(file) +
           ",\"path\":" + quote_json(path) + ",\"line\":" + std::to_string(line) +
           ",\"message\":" + quote_json(message) + "}";
}
ContentError::ContentError(Diagnostic value)
    : std::runtime_error(value.text()), diagnostic(std::move(value)) {}
GameConfig load_game(const std::filesystem::path &package_or_game_yaml) {
    std::error_code ec;
    const auto input = std::filesystem::is_directory(package_or_game_yaml, ec)
                           ? package_or_game_yaml / "game.yaml"
                           : package_or_game_yaml;
    const auto file = std::filesystem::canonical(input, ec);
    if (ec)
        fail("E_IO", input, "$", YAML::Mark::null_mark(),
             "game package is unavailable: " + ec.message());
    Source s(file);
    const auto &n = s.root;
    s.map(n, "$",
          {"schema_version", "api_version", "id", "title", "entry_script", "world", "simulation",
           "player"});
    s.version(n);
    s.integer(n["api_version"], "$.api_version", 1, 1);
    GameConfig g;
    g.package_root = file.parent_path();
    g.id = s.string(n["id"], "$.id");
    g.title = s.string(n["title"], "$.title");
    g.entry_script = bounded_path(s, n["entry_script"], "$.entry_script", g.package_root);
    if (std::filesystem::file_size(g.entry_script) > 128 * 1024)
        s.error("E_LIMIT", n["entry_script"], "$.entry_script", "script exceeds 128 KiB");
    s.map(n["simulation"], "$.simulation", {"fixed_hz"});
    g.fixed_hz =
        static_cast<int>(s.integer(n["simulation"]["fixed_hz"], "$.simulation.fixed_hz", 120, 120));
    s.map(n["world"], "$.world", {"voxel_size_m", "map"});
    g.voxel_size = s.number(n["world"]["voxel_size_m"], "$.world.voxel_size_m", 1, 1);
    s.map(n["player"], "$.player", {"motor", "camera"});
    g.motor = load_motor(bounded_path(s, n["player"]["motor"], "$.player.motor", g.package_root));
    const auto camera = n["player"]["camera"];
    s.map(camera, "$.player.camera",
          {"fov_deg", "follow_distance_m", "follow_height_m", "mouse_sensitivity"});
    g.camera.fov_deg = s.number(camera["fov_deg"], "$.player.camera.fov_deg", 40, 110);
    g.camera.follow_distance =
        s.number(camera["follow_distance_m"], "$.player.camera.follow_distance_m", 1, 15);
    g.camera.follow_height =
        s.number(camera["follow_height_m"], "$.player.camera.follow_height_m", 0.2F, 8);
    g.camera.mouse_sensitivity =
        s.number(camera["mouse_sensitivity"], "$.player.camera.mouse_sensitivity", 0.0001F, 0.02F);
    load_map(bounded_path(s, n["world"]["map"], "$.world.map", g.package_root), g);
    return g;
}
} // namespace birch
