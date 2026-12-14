#pragma once

#include "dialogue_panel.hpp"
#include "field_bag.hpp"

#include <optional>
#include <string>
#include <utility>

namespace dangerous_cavern {

// One instance per local presentation. A contact is an event, while quest
// progress and outcomes always come back from the simulation or the host.
class Conversation final : public birch::app::GameModal {
  public:
    struct Answer {
        Reply choice;
        std::uint32_t serial;
    };

    bool active() const override { return page_ != Page::closed; }
    std::optional<Answer> take_answer() { return std::exchange(outbox_, std::nullopt); }
    void rejected(std::uint32_t serial) {
        if (serial == serial_ && page_ == Page::waiting)
            read("Conversation ended", {}, "Something changed. Speak to them again when you're close enough.");
    }
    void dismiss() override {
        if (speaker_ != Talk::none && page_ != Page::waiting)
            outbox_ = Answer{Reply::leave, serial_};
        page_ = Page::closed;
        speaker_ = Talk::none;
        waitingForShot_ = false;
    }

    std::string_view inspect(const birch::WorldPlay &play, const birch::WorldAim &focus, bool open) override {
        if (focus.interactable || focus.detail.empty()) return {};
        for (const auto &person : play.definition().npcs()) {
            if (person.name != focus.name || person.animal != birch::Animal::human ||
                (person.greeting != focus.detail && person.eveningGreeting != focus.detail)) continue;
            if (inCombat_) return "Talk after combat";
            if (open && !active()) {
                const auto comma = person.name.find(',');
                read(person.name.substr(0, comma), comma == std::string_view::npos ? std::string_view{} :
                     person.name.substr(std::min(comma + 2, person.name.size())), focus.detail);
            }
            return "Talk";
        }
        return {};
    }

    // Call after the objective store has ingested this same snapshot. Older
    // contacts on first join or reconnect are baselines, never new requests.
    void sync(FieldBag &bag, const Provisions &facts, const knockwater::ExpeditionView &cave,
              bool supper, bool interrupted, bool cameraActive, const birch::app::GameControls *keys) {
        bag_ = &bag;
        inCombat_ = facts.work.lockout != 0;
        const auto use = keys ? keys->key(SDL_SCANCODE_F) : SDL_SCANCODE_F;
        const auto journal = keys ? keys->key(SDL_SCANCODE_J) : SDL_SCANCODE_J;
        bag.journal_keys(use, journal);
        useKey_ = use;
        journalKey_ = journal;
        const bool fresh = initialized_ && serial_ != facts.talkSerial;
        initialized_ = true;
        serial_ = facts.talkSerial;
        if (interrupted) {
            dismiss();
            outbox_.reset();
            return;
        }
        if (fresh) {
            speaker_ = facts.talk;
            page_ = Page::closed;
            waitingForShot_ = false;
            if (speaker_ == Talk::rail) {
                // Give the camera one frame to pick up the personal rail cue.
                waitingForShot_ = true;
                rail_ = facts.railCue;
                line_ = facts.message;
            } else if (speaker_ == Talk::nell) {
                visit_nell(facts);
            } else if (speaker_ == Talk::ned) {
                visit_ned(facts, cave, supper);
            }
            return;
        }
        if (waitingForShot_ && !cameraActive) {
            waitingForShot_ = false;
            const bool known = (facts.saved.unlocks & Rewards::touchedRail) != 0;
            if (rail_ == 1 && line_.starts_with("Between Two Flecks"))
                line_ = "You lift your hand. Five violet lights stay in the iron, one under each fingertip.";
            name_ = rail_ == 1 ? "Warm iron" : rail_ == 2 ? "Two flecks of rust" : "Wheelhouse rail";
            topic_ = rail_ == 1 ? "Hanging Wood" : rail_ == 2 ? "The Upfall" : "Birch Brook";
            page_ = known ? Page::rail : Page::read;
        }
        if (page_ == Page::waiting && facts.talk == Talk::none) {
            speaker_ = Talk::none;
            switch (choice_) {
            case Reply::highWater:
                if (facts.highWater) {
                    bag.track_accepted(FieldBag::Quest::highWater);
                    page_ = Page::closed;
                    return;
                }
                break;
            case Reply::fishery:
                if (facts.fisheryAccepted) {
                    bag.track_accepted(FieldBag::Quest::fishery);
                    page_ = Page::closed;
                    return;
                }
                break;
            case Reply::manifest:
                if (facts.saved.unlocks & Rewards::discount)
                    return read("Nell", "High Water complete",
                        "Six red, six green. A coin off every bottle, like I promised. That's three for healing and five for damage.");
                break;
            case Reply::supper:
                if (supper)
                    return read("Ned", "Fisher's Supper", cave.fishery == 3
                        ? "He knocked twice while we ate. I reckon that means thanks. That's 15% more damage for an hour."
                        : "Quiet under the boards tonight. I'll miss that knock. Supper gives you 15% more damage for an hour.");
                break;
            case Reply::leave: break;
            }
            rejected(serial_);
        }
    }

    [[nodiscard]] DialoguePanel panel() const {
        DialoguePanel result{name_, topic_, line_, "Done", {}, confirm_, cancel_};
        switch (page_) {
        case Page::opening:
            result.primary = speaker_ == Talk::nell ? "Where's his cabin?" : "What's down there?";
            result.secondary = "Leave";
            break;
        case Page::offer:
            result.primary = choice_ == Reply::manifest ? "Hand it over" :
                             choice_ == Reply::supper ? "Share supper" : "Accept quest";
            result.secondary = choice_ == Reply::manifest || choice_ == Reply::supper ? "Not yet" : "Not now";
            break;
        case Page::rail: result.primary = "Read journal"; result.secondary = "Step back"; break;
        case Page::waiting: result.primary = "Close"; break;
        default: break;
        }
        return result;
    }

    void input(SDL_Scancode key, std::optional<birch::Vec3> click) override {
        if (!active()) return;
        const auto hit = click ? panel().hit(size_.width, size_.height, click->x, click->y) : DialoguePanel::Button::none;
        if (key == SDL_SCANCODE_ESCAPE || hit == DialoguePanel::Button::secondary) return dismiss();
        if (key != SDL_SCANCODE_RETURN && key != SDL_SCANCODE_KP_ENTER &&
            key != (page_ == Page::rail ? SDL_SCANCODE_J : SDL_SCANCODE_F) && hit != DialoguePanel::Button::primary)
            return;
        switch (page_) {
        case Page::opening:
            page_ = Page::offer;
            if (speaker_ == Talk::nell) {
                topic_ = "High Water";
                line_ = "Past the Wood Troll on the Old Cut trail. Bring me the manifest from that crate and I'll take a coin off every potion.";
            } else {
                topic_ = "The Fishery";
                line_ = "Old Knock. My line's caught in his gills. Start the feed hammer for me, will you? The silverfin will show us where he is.";
            }
            break;
        case Page::offer:
            outbox_ = Answer{choice_, serial_};
            page_ = Page::waiting;
            line_ = "Waiting for a reply...";
            break;
        case Page::rail:
            if (bag_) bag_->show_quest(FieldBag::Quest::flecks);
            dismiss();
            break;
        default: dismiss(); break;
        }
    }

    void draw(birch::DrawList &ui, birch::ui::Viewport viewport, birch::Vec3 pointer,
              std::string_view padAccept, std::string_view padBack) override {
        if (!active()) return;
        size_ = viewport;
        confirm_ = padAccept.empty() ? SDL_GetScancodeName(page_ == Page::rail ? journalKey_ : useKey_) : padAccept;
        cancel_ = padBack.empty() ? "Esc" : padBack;
        const auto card = panel();
        card.draw(ui, viewport.width, viewport.height,
                  padAccept.empty() ? card.hit(viewport.width, viewport.height, pointer.x, pointer.y)
                                    : DialoguePanel::Button::none);
    }

  private:
    enum class Page { closed, opening, offer, read, rail, waiting };
    Page page_{};
    Talk speaker_{};
    Reply choice_{Reply::leave};
    FieldBag *bag_{};
    std::optional<Answer> outbox_;
    bool initialized_{}, waitingForShot_{}, inCombat_{};
    std::uint32_t serial_{};
    unsigned rail_{};
    birch::ui::Viewport size_{};
    SDL_Scancode useKey_{SDL_SCANCODE_F}, journalKey_{SDL_SCANCODE_J};
    std::string name_, topic_, line_, confirm_{"F"}, cancel_{"Esc"};

    void read(std::string_view name, std::string_view topic, std::string_view text) {
        name_ = name;
        topic_ = topic;
        line_ = text;
        page_ = Page::read;
    }
    void visit_nell(const Provisions &p) {
        choice_ = p.nell_offer();
        if (choice_ == Reply::manifest) {
            read("Nell", "High Water", "You found the manifest? Let me see which bottles went missing.");
            page_ = Page::offer;
        } else if (choice_ == Reply::highWater) {
            read("Nell", {}, "The brook took a crate of potions last night. The forester found a bottle by his door this morning.");
            page_ = Page::opening;
        } else {
            read("Nell", "High Water",
                p.saved.unlocks & Rewards::discount ? "Your discount still stands. Three coins for healing, five for damage." :
                p.claimed & 4U ? "Follow the water out of the flooded prospect. Have a look behind the falls." :
                p.claimed & 1U ? "The forester cut marks in the trees. Follow them down to the flooded prospect." :
                "Take the Old Cut trail past the Wood Troll. Check the strongbox inside the forester's cabin.");
        }
    }
    void visit_ned(const Provisions &p, const knockwater::ExpeditionView &cave, bool supper) {
        choice_ = p.ned_offer(cave.fishery, supper);
        if (choice_ == Reply::fishery) {
            read("Ned", {}, "Listen. I knock twice and he knocks twice back. Today I got one knock, and my line went tight.");
            page_ = Page::opening;
        } else if (choice_ == Reply::supper) {
            read("Ned", "Fisher's Supper", "Sit a while. A hot meal will give you 15% more damage for an hour.");
            page_ = Page::offer;
        } else {
            read("Ned", "The Fishery",
                supper ? "We've eaten the lot. Come back after the next hunt." :
                cave.fishery == 0 ? "Start the feed hammer beside the hut. Watch which way the silverfin turn." :
                cave.fishery == 1 ? "There they go! Divert the chute beside the hammer and follow them through the back door." :
                cave.snags == 1 ? "The west line is loose. Sound the east bank stone. Dodge his rush, then pull the line." :
                cave.snags == 2 ? "The east line is loose. Sound the west bank stone. Dodge his rush, then pull the line." :
                "Sound either bank stone. Step aside when he rushes, then pull the line while his gill is caught.");
        }
    }
};
} // namespace dangerous_cavern
