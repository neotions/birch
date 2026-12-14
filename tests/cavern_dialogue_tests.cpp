#include "../games/dangerous_cavern/dialogue_panel.hpp"
#include "../games/dangerous_cavern/conversation.hpp"
#include "../games/dangerous_cavern/loot_window.hpp"

#include <gtest/gtest.h>

#include <utility>

namespace {
using dangerous_cavern::DialoguePanel;

TEST(CavernDialogue, TheFullOfferWrapsAboveTheRepliesAtShortAndWideResolutions) {
    constexpr DialoguePanel offer{
        "Nell", "High Water",
        "Past the Wood Troll on the Old Cut trail. Bring me the manifest from that crate and I'll take a coin off every potion.",
        "Accept quest", "Not now"};
    for (const auto &[w, h] : {std::pair{390.F, 844.F}, std::pair{800.F, 450.F}, std::pair{1051.F, 495.F},
                               std::pair{1280.F, 800.F}, std::pair{2560.F, 1369.F}}) {
        SCOPED_TRACE(::testing::Message() << w << " x " << h);
        const auto page = offer.layout(w, h);
        EXPECT_GE(page.em, 15.F);
        EXPECT_NEAR(page.card.x + page.card.width * .5F, w * .5F, .51F);
        EXPECT_GT(page.card.y, h * .45F);
        EXPECT_LT(page.card.y + page.card.height, h);
        EXPECT_GE(page.lines.size(), 2U);
        birch::DrawList ui;
        ui.text_style = birch::DrawList::TextStyle::modern;
        std::string joined;
        for (const auto words : page.lines) {
            if (!joined.empty()) joined += ' ';
            joined += words;
            EXPECT_LE(ui.text_width(words, 1.1F * page.em / 8.F), page.card.width - 2.F * page.em);
        }
        EXPECT_EQ(joined, offer.line);
        ui.text_style = birch::DrawList::TextStyle::legacy;
        offer.draw(ui, w, h);
        EXPECT_EQ(ui.text_style, birch::DrawList::TextStyle::legacy);
        ASSERT_FALSE(ui.vertices.empty());
        for (const auto &v : ui.vertices) {
            ASSERT_GE(v.position.x, page.card.x - .01F);
            ASSERT_GE(v.position.y, page.card.y - .01F);
            ASSERT_LE(v.position.x, page.card.x + page.card.width + .01F);
            ASSERT_LE(v.position.y, page.card.y + page.card.height + .01F);
        }
    }
}

TEST(CavernDialogue, ClicksFollowRepliesAcrossRebindingsStackedRowsAndSingleAnswers) {
    using Button = DialoguePanel::Button;
    DialoguePanel page{"Nell", "High Water", "You found it?", "Hand over the manifest", "Not yet", "Left Shift", "Esc"};
    for (float width : {326.F, 1280.F}) {
        const auto box = page.layout(width, 495.F);
        const auto &yes = box.primary;
        const auto &no = box.secondary;
        EXPECT_EQ(no.y > yes.y, width < 640.F);
        EXPECT_EQ(page.hit(width, 495.F, yes.x + 3.F, yes.y + yes.height * .5F), Button::primary);
        EXPECT_EQ(page.hit(width, 495.F, no.x + no.width - 2.F, no.y + no.height * .5F), Button::secondary);
        EXPECT_EQ(page.hit(width, 495.F, yes.x + yes.width, yes.y), Button::none);
        EXPECT_EQ(page.hit(width, 495.F, yes.x, yes.y - 1.F), Button::none);
        EXPECT_EQ(page.hit(width, 495.F, width, 495.F), Button::none);
    }
    page.confirmKey = "A";
    page.secondary = {};
    const auto single = page.layout(1280, 720);
    EXPECT_EQ(single.secondary.width, 0.F);
    EXPECT_EQ(page.hit(1280, 720, single.primary.x + 6.F, single.primary.y + 4.F), Button::primary);
    EXPECT_EQ(page.hit(1280, 720, single.primary.x + single.primary.width + 25.F, single.primary.y + 4.F),
              Button::none);
}
using namespace dangerous_cavern;

TEST(CavernLoot, OneDecisionPerSnapshotAndNoAutomaticPickupOnReopen) {
    LootWindow window;
    Provisions owner;
    window.sync(owner, false, nullptr);
    const auto rows = static_cast<std::uint8_t>(loot_bit(LootItem::coins) | loot_bit(LootItem::healing));
    owner.begin_loot({}, 1, 2, rows);
    window.sync(owner, false, nullptr);
    ASSERT_TRUE(window.active());
    EXPECT_FALSE(window.take_request());
    window.input(SDL_SCANCODE_DOWN, {});
    window.input(SDL_SCANCODE_F, {});
    const auto take = window.take_request();
    ASSERT_TRUE(take);
    EXPECT_EQ(take->row, static_cast<unsigned>(LootItem::healing));
    EXPECT_EQ(take->serial, owner.loot.serial);
    window.input(SDL_SCANCODE_R, {});
    EXPECT_FALSE(window.take_request());
    window.rejected(take->serial, "Make room in your bag");
    window.input(SDL_SCANCODE_ESCAPE, {});
    const auto close = window.take_request();
    ASSERT_TRUE(close);
    EXPECT_EQ(close->row, LootView::closed);
    window.sync(owner, false, nullptr);
    EXPECT_FALSE(window.active());
    owner.begin_loot({}, 1, 2, rows);
    window.sync(owner, false, nullptr);
    ASSERT_TRUE(window.active());
    EXPECT_FALSE(window.take_request());
    window.input(SDL_SCANCODE_R, {});
    const auto all = window.take_request();
    ASSERT_TRUE(all);
    EXPECT_NE(all->serial, take->serial);
    EXPECT_EQ(all->row, 0U);
    owner.collected(LootItem::coins);
    window.sync(owner, false, nullptr);
    EXPECT_TRUE(window.active());
    birch::DrawList ui;
    window.draw(ui, {1051, 495}, {}, {}, {});
    window.input(SDL_SCANCODE_RETURN, {});
    const auto remaining = window.take_request();
    ASSERT_TRUE(remaining);
    EXPECT_EQ(remaining->row, static_cast<unsigned>(LootItem::healing));
    owner.collected(LootItem::healing);
    window.sync(owner, false, nullptr);
    EXPECT_FALSE(window.active());
    EXPECT_FALSE(window.take_request());

    owner.begin_loot({}, 2, 3, rows);
    window.sync(owner, false, nullptr);
    window.input(SDL_SCANCODE_R, {});
    window.sync(owner, true, nullptr);
    EXPECT_FALSE(window.active());
    EXPECT_FALSE(window.take_request());
    window.sync(owner, false, nullptr);
    EXPECT_FALSE(window.active());
}

struct ConversationFixture : testing::Test {
    Conversation page;
    FieldBag bag;
    Provisions facts;
    knockwater::ExpeditionView cave;

    void refresh(bool interrupted = false, bool camera = false) {
        bag.sync(facts,cave,false,false,std::vector<std::string>{},[](BagIntent,unsigned){});
        page.sync(bag,facts,cave,false,interrupted,camera,nullptr);
    }
    void SetUp() override { refresh(); }
};

TEST_F(ConversationFixture, FirstTalkRequiresTwoDistinctRepliesAndTheHostResult) {
    facts.begin_talk({},Talk::nell,Reply::highWater);
    refresh();
    ASSERT_TRUE(page.active());
    EXPECT_EQ(page.panel().speaker,"Nell");
    page.input(SDL_SCANCODE_F,{});
    refresh();
    EXPECT_EQ(page.panel().primary,"Accept quest");
    EXPECT_FALSE(page.take_answer());
    page.input(SDL_SCANCODE_ESCAPE,{});
    ASSERT_FALSE(page.active());
    const auto declined = page.take_answer();
    ASSERT_TRUE(declined);
    EXPECT_EQ(declined->choice,Reply::leave);
    refresh();
    EXPECT_FALSE(page.active());
    facts.begin_talk({},Talk::nell,Reply::highWater);
    refresh();
    page.input(SDL_SCANCODE_RETURN,{});
    birch::DrawList draw;
    page.draw(draw,{1051,495},{}, {}, {});
    const auto box = page.panel().layout(1051,495).primary;
    page.input(SDL_SCANCODE_UNKNOWN,birch::Vec3{box.x+1,box.y+1,0});
    const auto replyIntent = page.take_answer();
    ASSERT_TRUE(replyIntent);
    EXPECT_EQ(replyIntent->serial, facts.talkSerial);
    EXPECT_EQ(replyIntent->choice,Reply::highWater);
    EXPECT_FALSE(page.take_answer());
    refresh();
    EXPECT_TRUE(page.active());
    EXPECT_EQ(facts.highWater,0);
    facts.end_talk();
    facts.highWater=1;
    refresh();
    EXPECT_FALSE(page.active());
    birch::DrawList hud;
    bag.hud(hud,1051,495);
    EXPECT_FALSE(hud.vertices.empty());
}

TEST_F(ConversationFixture, OnlyConfirmedManifestShowsTheDiscountAndDamageClosesSpeech) {
    facts.claimed = 8;
    facts.begin_talk({},Talk::nell,Reply::manifest);
    refresh();
    EXPECT_EQ(page.panel().primary,"Hand it over");
    page.input(SDL_SCANCODE_F,{});
    const auto answer = page.take_answer();
    ASSERT_TRUE(answer);
    page.rejected(answer->serial);
    EXPECT_EQ(page.panel().speaker,"Conversation ended");
    EXPECT_FALSE(facts.saved.unlocks & Rewards::discount);
    facts.begin_talk({},Talk::nell,Reply::manifest);
    refresh();
    page.input(SDL_SCANCODE_F,{});
    EXPECT_TRUE(page.take_answer());
    facts.end_talk();
    facts.saved.unlocks |= Rewards::discount;
    refresh();
    EXPECT_EQ(page.panel().topic,"High Water complete");
    refresh(true);
    refresh();
    EXPECT_FALSE(page.active());
}

TEST_F(ConversationFixture, NedChangesHisAdviceAndTheRailWaitsForTheShot) {
    facts.begin_talk({},Talk::ned,Reply::fishery);
    refresh();
    EXPECT_EQ(page.panel().primary,"What's down there?");
    page.input(SDL_SCANCODE_RETURN,{});
    EXPECT_EQ(page.panel().topic,"The Fishery");
    refresh(true);
    EXPECT_FALSE(page.active());
    cave.fishery=2;
    cave.snags=1;
    facts.begin_talk({},Talk::ned,Reply::leave);
    refresh();
    EXPECT_NE(page.panel().line.find("east bank"),std::string_view::npos);
    page.dismiss();
    (void)page.take_answer();
    flecks::touch(facts,flecks::Site::wood);
    facts.begin_talk({},Talk::rail,Reply::leave);
    refresh();
    refresh(false,true);
    EXPECT_FALSE(page.active());
    refresh();
    ASSERT_TRUE(page.active());
    EXPECT_EQ(page.panel().speaker,"Warm iron");
    EXPECT_EQ(page.panel().primary,"Read journal");
    page.input(SDL_SCANCODE_J,{});
    EXPECT_TRUE(bag.requestOpen);
    EXPECT_FALSE(page.active());
}
} // namespace
