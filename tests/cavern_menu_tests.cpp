#include "../games/dangerous_cavern/activity.hpp"
#include "../games/dangerous_cavern/feedback.hpp"
#include "../games/dangerous_cavern/launch.hpp"
#include <gtest/gtest.h>

namespace {
using namespace dangerous_cavern;
using campaign::Feedback;

TEST(CavernMenu, FeedbackIsSingleLineAndRetainedUntilAcknowledged) {
    Feedback form;
    EXPECT_TRUE(form.submit().empty());
    form.edit(" \t");
    EXPECT_TRUE(form.submit().empty());
    form.selected = true;
    form.edit("Found\nthis");
    EXPECT_EQ(form.submit(), "suggestion\nFound this\n");
    form.choose(Feedback::bug);
    form.edit("another");
    EXPECT_TRUE(form.submit().empty());
    EXPECT_EQ(form.category, Feedback::suggestion);
    form.finish("OFFLINE");
    for (auto reply : {"INVALID", "LIMIT", "UNKNOWN", "UNAVAILABLE"}) {
        EXPECT_EQ(form.submit(), "suggestion\nFound this\n");
        form.finish(reply);
        EXPECT_FALSE(form.delivered);
        EXPECT_EQ(form.draft, "Found this");
    }
    form.choose(Feedback::bug);
    EXPECT_EQ(form.submit(), "bug\nFound this\n");
    form.finish("SENT");
    EXPECT_TRUE(form.delivered);
    EXPECT_TRUE(form.draft.empty());
    EXPECT_EQ(form.caret, 0U);
}

TEST(CavernMenu, InputRejectsUnreviewablePasteAndPreservesTheCaret) {
    Feedback form;
    form.edit("wheel");
    form.edit(std::string_view("a\0b", 3));
    EXPECT_EQ(form.draft, "wheel");
    form.caret = 1;
    form.edit("x");
    EXPECT_EQ(form.draft, "wxheel");
    form.erase(false);
    EXPECT_EQ(form.draft, "wheel");
    form.selected = true;
    form.edit(std::string(Feedback::limit, 's'));
    form.edit("X");
    EXPECT_EQ(form.draft.size(), Feedback::limit);
    EXPECT_EQ(form.caret, Feedback::limit);
    EXPECT_FALSE(form.notice.empty());
    form.selected = true;
    form.erase(false);
    EXPECT_TRUE(form.draft.empty());
}

TEST(CavernMenu, PublicActivityUsesOnlyGameFactsAndTracksBothModes) {
    CavernActivity view{};
    EXPECT_EQ(view.details(), "At the main menu");
    view = {Discipline::ranged, 5, 0, Work::bite};
    EXPECT_EQ(view.state(), "Solo  /  Ranger  /  Level 5");
    EXPECT_EQ(view.details(), "Fishing in Birch Brook");
    view.work = Work::pan;
    EXPECT_EQ(view.details(), "Cooking in Birch Brook");
    view.work = Work::split;
    EXPECT_EQ(view.details(), "Woodcutting in Birch Brook");
    view = {Discipline::magic, 9, 5, Work::idle, true, false};
    EXPECT_EQ(view.state(), "Co-op  /  Mage  /  Level 9");
    EXPECT_EQ(view.details(), "Exploring Knockwater Cave");
    view.hart = true;
    EXPECT_EQ(view.details(), "Facing the Hollow Hart");
}

TEST(CavernMenu, LoadingUsesDestinationAndCaptionsFitTheNativeAtlas) {
    EXPECT_EQ(brookLabels.destination, "Birch Brook");
    EXPECT_EQ(caveLabels.destination, "Knockwater Cave");
    EXPECT_EQ(realmLabels.destination, "Strange Dimension");
    for (const auto labels : {brookLabels, caveLabels, realmLabels}) {
        EXPECT_TRUE(labels.caption.ends_with(labels.destination));
        for (const auto ch : labels.caption)
            EXPECT_TRUE(ch >= ' ' && ch <= '~' && ch != '?');
    }
}

TEST(CavernMenu, ArrivalPreviewsStayAtTheTownSpawn) {
    const Session session;
    for (const auto shot : {"arrival-wheel", "arrival-hill", "arrival-dock"})
        EXPECT_FALSE(session.preview(shot));
}
} // namespace
