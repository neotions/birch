#include "birch/world_play.hpp"

namespace birch {

std::optional<ObjectiveHandle> WorldPlay::create_objective(std::string_view title, ObjectiveState state,
                                                           const std::optional<ObjectiveMarker> &marker) {
    const auto fact = objectives_.create(title, state, marker);
    if (!fact)
        return {};
    entities_.recordObjectiveChanged(*fact);
    return fact->objective;
}

bool WorldPlay::set_objective_state(ObjectiveHandle handle, ObjectiveState state) {
    const auto fact = objectives_.set_state(handle, state);
    if (!fact)
        return false;
    entities_.recordObjectiveChanged(*fact);
    return true;
}

bool WorldPlay::set_objective_marker(ObjectiveHandle handle, const std::optional<ObjectiveMarker> &marker) {
    const auto fact = objectives_.set_marker(handle, marker);
    if (!fact)
        return false;
    entities_.recordObjectiveChanged(*fact);
    return true;
}

bool WorldPlay::remove_objective(ObjectiveHandle handle) {
    const auto fact = objectives_.remove(handle);
    if (!fact)
        return false;
    entities_.recordObjectiveChanged(*fact);
    return true;
}

} // namespace birch
