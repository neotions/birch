#include "birch/net_session.hpp"

#include <algorithm>

namespace birch::net {
namespace {

bool valid_visibility(GroupVisibility visibility) noexcept {
    return visibility == GroupVisibility::server_only || visibility == GroupVisibility::members ||
           visibility == GroupVisibility::room;
}

bool contains(const GroupRoster &group, SessionId session) {
    return std::ranges::binary_search(group.members, session);
}

} // namespace

// Track freshness per recipient. A hidden party change must not invalidate an
// unrelated player's view or generate traffic that reveals the change.
void SessionScheduler::dirty_group(const GroupRoster &roster, SessionId removed) {
    if (roster.visibility == GroupVisibility::room) {
        for (auto &entry : sessions_)
            ++entry.second.groupRevision;
    } else if (roster.visibility == GroupVisibility::members) {
        for (const auto member : roster.members)
            ++sessions_.at(member).groupRevision;
        if (removed)
            ++sessions_.at(removed).groupRevision;
    }
}

GroupId SessionScheduler::create_group(GroupVisibility visibility) {
    if (!groups_enabled() || !valid_visibility(visibility) || groups_.size() >= kMaxGroups)
        return {};
    // Independent opaque IDs keep a room's public identifiers from enumerating
    // its private groups. Membership is never authorized by knowing an ID.
    GroupId id{next_token()};
    while (groups_.contains(id))
        id = GroupId{next_token()};
    const auto group = groups_.emplace(id, GroupRoster{id, visibility}).first;
    dirty_group(group->second);
    return id;
}

GroupResult SessionScheduler::disband_group(GroupId id) {
    if (!groups_enabled())
        return GroupResult::disabled;
    const auto group = groups_.extract(id);
    if (!group)
        return GroupResult::unknown_group;
    dirty_group(group.mapped());
    if (config_.onGroupChange) {
        for (const auto member : group.mapped().members)
            config_.onGroupChange({id, member, GroupChangeKind::disbanded});
    }
    return GroupResult::changed;
}

GroupResult SessionScheduler::set_group_visibility(GroupId id, GroupVisibility visibility) {
    if (!groups_enabled())
        return GroupResult::disabled;
    if (!valid_visibility(visibility))
        return GroupResult::invalid_visibility;
    const auto group = groups_.find(id);
    if (group == groups_.end())
        return GroupResult::unknown_group;
    auto &roster = group->second;
    if (roster.visibility == visibility)
        return GroupResult::unchanged;
    // Notify the union of previous and new viewers, including revoked readers.
    const bool narrowing =
        roster.visibility == GroupVisibility::room || visibility == GroupVisibility::server_only;
    if (narrowing)
        dirty_group(roster);
    roster.visibility = visibility;
    if (!narrowing)
        dirty_group(roster);
    return GroupResult::changed;
}

GroupResult SessionScheduler::add_group_member(GroupId id, SessionId member) {
    if (!groups_enabled())
        return GroupResult::disabled;
    const auto group = groups_.find(id);
    if (group == groups_.end())
        return GroupResult::unknown_group;
    if (!group_revision(member))
        return GroupResult::unknown_session;
    auto &members = group->second.members;
    const auto pos = std::ranges::lower_bound(members, member);
    if (pos != members.end() && *pos == member)
        return GroupResult::unchanged;
    if (members.size() >= kMaxGroupMembers)
        return GroupResult::full;
    members.insert(pos, member);
    dirty_group(group->second);
    if (config_.onGroupChange)
        config_.onGroupChange({id, member, GroupChangeKind::added});
    return GroupResult::changed;
}

void SessionScheduler::remove_member(GroupRoster &roster, SessionId member, GroupChangeKind kind) {
    std::erase(roster.members, member);
    dirty_group(roster, member);
    if (config_.onGroupChange)
        config_.onGroupChange({roster.id, member, kind});
}

GroupResult SessionScheduler::remove_group_member(GroupId id, SessionId member) {
    if (!groups_enabled())
        return GroupResult::disabled;
    const auto group = groups_.find(id);
    if (group == groups_.end())
        return GroupResult::unknown_group;
    if (!group_revision(member))
        return GroupResult::unknown_session;
    if (!contains(group->second, member))
        return GroupResult::unchanged;
    remove_member(group->second, member, GroupChangeKind::removed);
    return GroupResult::changed;
}

std::optional<GroupRoster> SessionScheduler::group_roster(GroupId id) const {
    const auto group = groups_.find(id);
    return group == groups_.end() ? std::nullopt : std::optional{group->second};
}

std::vector<GroupId> SessionScheduler::memberships(SessionId member) const {
    std::vector<GroupId> result;
    for (const auto &[id, roster] : groups_)
        if (contains(roster, member))
            result.push_back(id);
    return result;
}

std::uint64_t SessionScheduler::group_revision(SessionId viewer) const noexcept {
    if (!groups_enabled())
        return 0;
    const auto entry = sessions_.find(viewer);
    if (entry == sessions_.end() || entry->second.lifecycle == SessionLifecycle::detached)
        return 0;
    return entry->second.groupRevision;
}

std::optional<GroupSnapshot> SessionScheduler::group_snapshot(SessionId viewer) const {
    const auto revision = group_revision(viewer);
    if (!revision)
        return std::nullopt;
    GroupSnapshot result{viewer, sessions_.at(viewer).controlGeneration, revision};
    for (const auto &entry : groups_) {
        const auto &roster = entry.second;
        if (roster.visibility == GroupVisibility::room ||
            (roster.visibility == GroupVisibility::members && contains(roster, viewer)))
            result.rosters.push_back(roster);
    }
    return result;
}

} // namespace birch::net
