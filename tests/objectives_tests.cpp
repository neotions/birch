#include "birch/objectives.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <string>
#include <type_traits>

using namespace birch;

static_assert(std::is_same_v<decltype(std::declval<const ObjectiveStore &>().snapshot()),
                             std::span<const ObjectiveSnapshot>>);

TEST(Objectives, CompletionIsMutableAndRemovalIsSeparate) {
    ObjectiveStore store;
    const auto created = store.create("First objective");
    ASSERT_TRUE(created);
    const auto handle = created->objective;
    EXPECT_EQ(created->change, ObjectiveChange::added);
    EXPECT_EQ(created->before, std::nullopt);
    EXPECT_EQ(created->after, ObjectiveState::active);
    EXPECT_FALSE(store.set_state(handle, ObjectiveState::active));

    const auto completed = store.set_state(handle, ObjectiveState::completed);
    ASSERT_TRUE(completed);
    EXPECT_EQ(completed->objective, handle);
    EXPECT_EQ(completed->change, ObjectiveChange::state_changed);
    EXPECT_EQ(completed->before, ObjectiveState::active);
    EXPECT_EQ(completed->after, ObjectiveState::completed);
    ASSERT_EQ(store.snapshot().size(), 1U);
    EXPECT_EQ(store.snapshot().front().state, ObjectiveState::completed);
    EXPECT_FALSE(store.set_state(handle, ObjectiveState::completed));

    const auto restarted = store.set_state(handle, ObjectiveState::active);
    ASSERT_TRUE(restarted);
    EXPECT_EQ(restarted->before, ObjectiveState::completed);
    EXPECT_EQ(restarted->after, ObjectiveState::active);
    ASSERT_TRUE(store.set_state(handle, ObjectiveState::failed));
    ASSERT_TRUE(store.set_state(handle, ObjectiveState::inactive));

    const auto removed = store.remove(handle);
    ASSERT_TRUE(removed);
    EXPECT_EQ(removed->objective, handle);
    EXPECT_EQ(removed->change, ObjectiveChange::removed);
    EXPECT_EQ(removed->before, ObjectiveState::inactive);
    EXPECT_EQ(removed->after, std::nullopt);
    EXPECT_TRUE(store.snapshot().empty());
    EXPECT_EQ(store.get(handle), nullptr);
    EXPECT_FALSE(store.remove(handle));
}

TEST(Objectives, MarkerChangesShareOneCanonicalViewAndDoNotChangeState) {
    ObjectiveStore store;
    const ObjectiveMarker first{{2, 4, 6}, "Checkpoint"};
    const ObjectiveMarker second{{-15, 9, 7}, "Destination"};
    const auto created = store.create("Route", ObjectiveState::inactive, first);
    ASSERT_TRUE(created);
    const auto handle = created->objective;
    ASSERT_EQ(store.snapshot().size(), 1U);
    EXPECT_EQ(&store.snapshot().front(), store.get(handle));
    EXPECT_EQ(store.get(handle)->marker, first);
    EXPECT_FALSE(store.set_marker(handle, first));

    const auto markerUpdate = store.set_marker(handle, second);
    ASSERT_TRUE(markerUpdate);
    EXPECT_EQ(markerUpdate->objective, handle);
    EXPECT_EQ(markerUpdate->change, ObjectiveChange::marker_changed);
    EXPECT_EQ(markerUpdate->before, ObjectiveState::inactive);
    EXPECT_EQ(markerUpdate->after, ObjectiveState::inactive);
    EXPECT_EQ(store.snapshot().front().marker, second);

    ASSERT_TRUE(store.set_marker(handle, std::nullopt));
    EXPECT_FALSE(store.snapshot().front().marker);
    EXPECT_FALSE(store.set_marker(handle, std::nullopt));
    EXPECT_EQ(store.get(handle)->state, ObjectiveState::inactive);
}

TEST(Objectives, SlotReuseRejectsStaleHandlesAndPreservesSnapshotOrder) {
    ObjectiveStore store;
    const auto a = store.create("A");
    const auto b = store.create("B");
    const auto c = store.create("C");
    ASSERT_TRUE(a && b && c);
    ASSERT_TRUE(store.remove(b->objective));

    const auto d = store.create("D");
    ASSERT_TRUE(d);
    EXPECT_EQ(b->objective.index, d->objective.index);
    EXPECT_NE(b->objective.generation, d->objective.generation);
    EXPECT_EQ(store.get(b->objective), nullptr);
    EXPECT_FALSE(store.set_state(b->objective, ObjectiveState::completed));
    EXPECT_FALSE(store.set_marker(b->objective, ObjectiveMarker{{}, "Nowhere"}));
    EXPECT_FALSE(store.remove(b->objective));
    EXPECT_FALSE(store.remove({}));
    ASSERT_EQ(store.snapshot().size(), 3U);
    EXPECT_EQ(store.snapshot()[0].handle, a->objective);
    EXPECT_EQ(store.snapshot()[1].handle, c->objective);
    EXPECT_EQ(store.snapshot()[2].handle, d->objective);
    ASSERT_TRUE(store.get(c->objective));
    EXPECT_EQ(store.get(c->objective)->title, "C");
    ASSERT_TRUE(store.set_state(c->objective, ObjectiveState::completed));
    EXPECT_EQ(store.snapshot()[1].state, ObjectiveState::completed);
}

TEST(Objectives, InvalidInputsAndCapacityDoNotEvictOrChangeLiveEntries) {
    ObjectiveStore store;
    const auto invalidState = static_cast<ObjectiveState>(999);
    const ObjectiveMarker invalidPosition{{0, std::numeric_limits<float>::infinity(), 0}, "X"};
    const std::string longest(ObjectiveStore::max_text_bytes, 'x');
    const std::string tooLong(ObjectiveStore::max_text_bytes + 1, 'x');
    EXPECT_FALSE(store.create(""));
    EXPECT_FALSE(store.create(tooLong));
    EXPECT_FALSE(store.create("Bad state", invalidState));
    EXPECT_FALSE(store.create("Bad marker", ObjectiveState::active, invalidPosition));
    EXPECT_FALSE(store.create("Bad caption", ObjectiveState::active, ObjectiveMarker{{}, tooLong}));
    EXPECT_TRUE(store.snapshot().empty());

    const ObjectiveMarker validMarker{{}, longest};
    const auto first = store.create(longest, ObjectiveState::active, validMarker);
    ASSERT_TRUE(first);
    EXPECT_FALSE(store.set_state(first->objective, invalidState));
    EXPECT_FALSE(store.set_marker(first->objective, invalidPosition));
    EXPECT_FALSE(store.set_marker(first->objective, ObjectiveMarker{{}, tooLong}));
    for (std::size_t i = 1; i < ObjectiveStore::capacity; ++i)
        ASSERT_TRUE(store.create("Another objective"));
    EXPECT_FALSE(store.create("Overflow"));
    ASSERT_EQ(store.snapshot().size(), ObjectiveStore::capacity);
    EXPECT_EQ(store.snapshot().front().title, longest);
    EXPECT_EQ(store.snapshot().front().marker, validMarker);
    EXPECT_EQ(store.snapshot().front().state, ObjectiveState::active);

    ASSERT_TRUE(store.remove(first->objective));
    ASSERT_TRUE(store.create("Space reused"));
    EXPECT_EQ(store.snapshot().size(), ObjectiveStore::capacity);
    EXPECT_EQ(store.get(first->objective), nullptr);
}
