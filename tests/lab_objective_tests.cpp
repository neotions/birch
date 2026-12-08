#include "../games/birch_demo/demo_world_play.hpp"
#include "../games/birch_demo/lab_objective.hpp"
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;

bool ready(WorldPlay &play) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(12);
    do {
        play.pump();
        if (play.ready()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } while (std::chrono::steady_clock::now() < until);
    return false;
}

const ObjectiveChanged *objective_fact(const WorldPlay &play, ObjectiveHandle h) {
    for (const auto &fact : play.last_tick_facts())
        if (const auto *event = std::get_if<ObjectiveChanged>(&fact); event && event->objective == h)
            return event;
    return nullptr;
}

TEST(LabObjective, CommittedPartitionCompletesOnceAndLoweringReopens) {
    DemoWorldPlay play(WorldMode::laboratory);
    birch_demo::LabObjective objective(play);
    ASSERT_TRUE(objective.handle());
    const auto handle = *objective.handle();
    const auto room = play.definition().laboratory_partition();
    ASSERT_TRUE(room);
    const auto middle = (room->closed.min + room->closed.max) * .5F;
    play.teleport({middle.x + 1.4F, room->closed.min.y, middle.z});
    ASSERT_TRUE(ready(play));
    play.tick({});
    ASSERT_TRUE(objective_fact(play, handle));
    EXPECT_EQ(objective_fact(play, handle)->change, ObjectiveChange::added);
    const auto press = [&] {
        const auto aim = room->switches.front() + Vec3{0, .30F, 0} - play.eye();
        const auto target = play.hover(play.eye(), aim);
        ASSERT_TRUE(target);
        ASSERT_EQ(target->name, "Partition control");
        play.tick({}, aim);
    };
    press();
    EXPECT_EQ(play.objectives().get(handle)->state, ObjectiveState::active);
    play.tick({}); // Observe actual SolidMoved and commit one objective change.
    EXPECT_EQ(play.objectives().get(handle)->state, ObjectiveState::completed);
    EXPECT_EQ(objective_fact(play, handle), nullptr);
    play.tick({});
    ASSERT_TRUE(objective_fact(play, handle));
    EXPECT_EQ(objective_fact(play, handle)->after, ObjectiveState::completed);
    play.tick({});
    EXPECT_EQ(objective_fact(play, handle), nullptr);
    press();
    play.tick({});
    EXPECT_EQ(play.objectives().get(handle)->state, ObjectiveState::active);
    play.tick({});
    ASSERT_TRUE(objective_fact(play, handle));
    EXPECT_EQ(objective_fact(play, handle)->after, ObjectiveState::active);
}

TEST(LabObjective, CallbackCommandsPublishInANewBatchAndRemovalIsNotCompletion) {
    DemoWorldPlay play(WorldMode::laboratory);
    ASSERT_TRUE(ready(play));
    const auto first = play.create_objective("First");
    const auto next = play.create_objective("Next", ObjectiveState::inactive);
    ASSERT_TRUE(first && next);
    play.tick({});
    play.on_objective_changed([&](const EntityRegistry &, const ObjectiveChanged &fact,
                                  GameplayRules::Commands &commands) {
        if (fact.objective == first && fact.after == ObjectiveState::completed)
            commands.emplace_back([&](EntityRegistry &) {
                EXPECT_TRUE(play.set_objective_state(*next, ObjectiveState::active));
            });
    });
    ASSERT_TRUE(play.set_objective_state(*first, ObjectiveState::completed));
    EXPECT_FALSE(play.set_objective_state(*first, ObjectiveState::completed));
    play.tick({});
    ASSERT_TRUE(objective_fact(play, *first));
    EXPECT_EQ(objective_fact(play, *next), nullptr);
    EXPECT_EQ(play.objectives().get(*next)->state, ObjectiveState::active);
    ASSERT_TRUE(play.remove_objective(*first));
    play.tick({});
    ASSERT_TRUE(objective_fact(play, *next));
    ASSERT_TRUE(objective_fact(play, *first));
    EXPECT_FALSE(objective_fact(play, *first)->after);
    EXPECT_EQ(objective_fact(play, *first)->change, ObjectiveChange::removed);
}
} // namespace
