#pragma once
#include <filesystem>

namespace birch {
class Renderer;
namespace app {
class PreferencesStore;
}
} // namespace birch
namespace bittitan {
class Arena;
class CourseRecord;
void play(birch::Renderer &renderer, Arena &arena, const std::filesystem::path &assets,
          birch::app::PreferencesStore &prefs, CourseRecord &record,
          bool olympusDemo, bool firstLight = false);
} // namespace bittitan
