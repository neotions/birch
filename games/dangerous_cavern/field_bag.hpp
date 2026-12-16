#pragma once
#include "../../app/world_host.hpp"
#include "brook_supply_art.hpp"
#include "between_flecks.hpp"
#include "class_equipment_specs.hpp"
#include "discard.hpp"
#include "field_stats.hpp"
#include "field_journal.hpp"
#include "knockwater_props.hpp"
#include "shield.hpp"
#include "trail_rewards.hpp"
#include "travel_orb_art.hpp"
#include "birch/objectives.hpp"
#include "birch/ui_icons.hpp"
#include "birch/ui_style.hpp"

#include <algorithm>

namespace dangerous_cavern {
enum class BagIntent { buy, drink, assign, shield, eat, share, accept, discard, ingredient, travel };

class FieldBag final : public birch::app::GameBag {
    using Color=birch::Color;
    using Draw=birch::DrawList;
    enum Page { bag, shop, journal, stats } page=bag;
    static constexpr auto ivory = birch::ui::ui_neutral(.98F, 1.F), dim = birch::ui::ui_neutral(.83F, 1.F),
        tile = birch::ui::ui_neutral(1.F, .065F), selected = birch::ui::ui_neutral(1.F, .16F),
        edge = birch::ui::ui_neutral(1.F, .18F), emptySlot = birch::ui::ui_neutral(0.F, .19F);
    static constexpr Color mint{.66F,.89F,.8F,1}, warning{1.F,.70F,.64F,1}, warningPanel{.92F,.24F,.16F,.17F};
    static constexpr std::array labels{"Ember Wand","Scimitar","Wand","Healing Potion","Sword",
        "Torch","Damage Potion","Shortbow","Longbow","Ice Wand"};
    static constexpr std::array detail{"A burning bolt","Hold attack to slash in an arc","Cast a bolt of flux",
        "Restore up to 42 health","Balanced close combat","Light the path ahead","+50% damage for 12 seconds",
        "Quick draw   /   400 ms","Heavy, fast arrows   /   600 ms","A chance to freeze for 2 seconds"};
    static constexpr auto goals=journal_ui::titles;
    static constexpr int goalCount=static_cast<int>(goals.size());
    birch::ObjectiveStore records;
    std::array<birch::ObjectiveHandle,goalCount> handles{};
    journal_ui::Rows entries{};
    journal_ui::Layout journalLayout{};
    SDL_Scancode interactBinding{SDL_SCANCODE_F}, journalBinding{SDL_SCANCODE_J};
    static constexpr int gearSlots = static_cast<int>(labels.size());
    // Personal relics occupy the last two cells, outside the hotbar and
    // stack inventory. A full inventory cannot block a Hart reward.
    static constexpr int homeSlot = gearSlots + static_cast<int>(brook::supplyCount);
    static constexpr int matterSlot = homeSlot + 1;
    static constexpr int itemSlots = matterSlot + 1;
    static_assert(itemSlots <= 5 * 4);
    static constexpr int offerFocus = itemSlots;
    static constexpr int gridX = 28, gridY = 77, gridStepX = 72, gridStepY = 64;
    static constexpr int tileWidth = 66, tileHeight = 57, hotbarY = 371;
    static constexpr int actionX=415, actionWidth=270, deleteY=286;
    std::array<unsigned, itemSlots> counts{};
    Provisions facts;
    FieldStats character;
    std::optional<ClassEquipmentBagView> equipment;
    int lastBag{},lastJournal{};
    int focus{}, dragged=-1, target=-1, tracked=-1, discardPending=-1;
    bool shield{}, initialized{}, hasMagicWand{}, strange{};
    float scale=1,x{},y{};
    std::function<void(BagIntent,unsigned)> send;
    void goal(journal_ui::Quest quest,bool known,bool done,journal_ui::Entry entry) {
        using enum birch::ObjectiveState;
        const auto i=static_cast<int>(quest);
        (void)records.set_state(handles[i],!known?inactive:done?completed:active);
        const auto state=records.get(handles[i])->state;
        entries[i]={state!=inactive,state==completed,entry};
        if (tracked==i && state!=active) tracked=-1;
    }
    [[nodiscard]] bool offer_ready() const {
        return facts.offerSerial && facts.offerItem < brook::supplyCount && !facts.offerFrom.empty();
    }
    [[nodiscard]] bool supply_selected() const { return focus >= gearSlots && focus < homeSlot; }
    [[nodiscard]] bool travel_selected() const { return focus == homeSlot || focus == matterSlot; }
    [[nodiscard]] std::uint64_t travel_remaining() const {
        const auto until = focus == matterSlot ? facts.saved.matterUntil : facts.saved.returnUntil;
        const auto now = character.now();
        return until > now ? until - now : 0;
    }
    [[nodiscard]] unsigned supply_focus() const { return static_cast<unsigned>(focus - gearSlots); }
    [[nodiscard]] bool available(int i) const {
        if (i < 0 || page == stats) return false;
        if (page == shop) return i < 2;
        if (page == journal) return i < goalCount && records.get(handles[i])->state != birch::ObjectiveState::inactive;
        if (i == offerFocus) return offer_ready();
        return i < itemSlots && counts[i] > 0;
    }
    [[nodiscard]] std::optional<unsigned> discard_index() const {
        if (page != bag || !available(focus) || focus >= homeSlot) return {};
        if (supply_selected()) return supply_focus();
        for (unsigned i = 0; i < discardGear.size(); ++i) {
            const auto rule = discardGear[i];
            const auto slot = birch_demo::firstDangerousItemSlot + static_cast<unsigned>(rule.kind);
            if (static_cast<unsigned>(focus) == slot && counts[focus] > rule.keep)
                return brook::supplyCount + i;
        }
        return {};
    }
    void toggle_discard() {
        if (!discard_index()) return;
        target = dragged = -1;
        discardPending = discardPending == focus ? -1 : focus;
    }
    void confirm_discard() {
        const auto item = discard_index();
        if (discardPending != focus || !item) return;
        discardPending = -1;
        send(BagIntent::discard, *item);
    }
    void step(int dir) {
        discardPending=-1;
        const int limit = page == bag ? itemSlots + 1 : page == journal ? goalCount : page == shop ? 2 : 1;
        for(int n=0;n<limit;++n) {
            focus=(focus+dir+limit)%limit;
            if(available(focus)) return;
        }
    }
    void confirm() {
        if (!available(focus)) return;
        if (page==journal) {
            if(records.get(handles[focus])->state==birch::ObjectiveState::active)
                tracked=tracked==focus?-1:focus;
        } else if (page==shop) send(BagIntent::buy,focus);
        else if (focus == offerFocus) send(BagIntent::accept, facts.offerItem);
        else if (travel_selected()) {
            if (travel_remaining()) return;
            send(BagIntent::travel, focus == matterSlot ? 1U : 0U);
            requestClose = true;
        } else if (supply_selected()) {
            const auto item = supply_focus();
            if (item < brook::fishCount) send(BagIntent::ingredient, item);
            else if (item >= brook::slot(brook::Supply::pan))
                send(BagIntent::eat, item - brook::slot(brook::Supply::pan));
        } else if (target>=0) {
            send(BagIntent::assign,gearSlots*focus+target);
            target=-1;
        } else if (focus==3 || focus==6) send(BagIntent::drink,focus==6);
        else equip=focus;
    }
    void icon(Draw &ui,int i,float u,float v,float size) const {
        if (i >= homeSlot)
            travel_art::draw(ui, i == matterSlot ? travel_art::matter : travel_art::returning, u, v, size);
        else if (i >= gearSlots)
            brook::draw_supply_icon(ui, static_cast<brook::Supply>(i - gearSlots), u, v, size);
        else
            portraits::draw(ui,static_cast<unsigned>(i),u+size*.5F,v+size*.5F,size,hasMagicWand,strange);
    }
    void remember_focus() {
        if (page==bag) lastBag=focus;
        if (page==journal) lastJournal=focus;
    }
    void show_stats() {
        remember_focus();
        page=stats;focus=0;dragged=target=discardPending=-1;
    }
  public:
    void set_strange_appearance(bool enabled) { strange = enabled; }
    using Quest=journal_ui::Quest;
    void journal_keys(SDL_Scancode interactKey,SDL_Scancode journalKey) {
        interactBinding=interactKey;
        journalBinding=journalKey;
    }
    bool track_accepted(Quest quest) {
        const auto i=static_cast<int>(quest);
        if (i<0 || i>=goalCount || !entries[i].visible || entries[i].complete) return false;
        tracked=lastJournal=i;
        if (page==journal) focus=i;
        return true;
    }
    bool show_quest(Quest quest) {
        const auto i=static_cast<int>(quest);
        if (i<0 || i>=goalCount || !entries[i].visible) return false;
        open(true);
        focus=lastJournal=i;
        requestClose=false;
        requestOpen=true;
        return true;
    }
    bool show_item(birch_demo::DangerousItem item) {
        const auto index=static_cast<int>(birch_demo::firstDangerousItemSlot)+static_cast<int>(item);
        if(index<0 || index>=gearSlots || !counts[index]) return false;
        open(false);
        focus=index;
        requestClose=false;
        requestOpen=true;
        return true;
    }
    FieldBag() {
        for(int i=0;i<goalCount;++i) handles[i]=records.create(goals[i],birch::ObjectiveState::inactive)->objective;
    }
    template<class Items,class Submit>
    FieldBag *sync(const Provisions &p,const knockwater::ExpeditionView &cave,
                   bool underground,bool supper,const Items &items,Submit submit,
                   std::optional<ClassEquipmentBagView> classItem = {}, const brook::Stock &stock = {},
                   const FieldStats &view = {}) {
        send=submit;
        character=view;
        equipment=classItem;
        counts.fill(0);
        std::copy(stock.begin(), stock.end(), counts.begin() + gearSlots);
        counts[homeSlot] = 1;
        counts[matterSlot] = (p.saved.unlocks & Rewards::strangeMatter) ? 1U : 0U;
        shield=false;
        hasMagicWand=false;
        for(const auto &entry:items) {
            const std::string_view id=[&]()->std::string_view {
                if constexpr(requires {entry.id;}) return entry.id;
                else return entry;
            }();
            if(id==StarterShield::id) shield=true;
            if (id == magicWand.id) {
                hasMagicWand = true;
                counts[0] = 1;
                continue;
            }
            if constexpr (requires { entry.quantity; })
                if (const auto supply = brook::supply_for_id(id)) {
                    counts[gearSlots + brook::slot(*supply)] = entry.quantity;
                    continue;
                }
            for(unsigned i=0;i<6;++i) if(id==birch_demo::dangerousItemSpecs[i].id) ++counts[i+2];
            for(const auto &w:dungeonWeaponVariants) if(id==w.id) ++counts[w.slot];
        }
        for(unsigned i=0;i<10;++i) order[i]=p.saved.binding(i);
        const bool changed=initialized && facts.browseSerial!=p.browseSerial;
        initialized=true;
        facts=p;
        if(changed && p.stall && !underground) {
            open(false);page=shop;focus=p.stall-1;requestOpen=true;
        }
        const bool discount=p.saved.unlocks&Rewards::discount;
        const bool ready=shield||underground||cave.cleared;
        goal(Quest::hearth,true,ready,{"Birch Brook",
             shield?"You picked up your shield at Birch Hearth.":ready?"You reached Knockwater Cave.":
             "Pick up the wooden shield at Birch Hearth.",ready?"":"The tables also hold a torch and potions."});
        goal(Quest::highWater,p.highWater||discount||(p.claimed&8),discount,journal_ui::high_water(p));
        goal(Quest::knockwater,underground||cave.openings||cave.cleared,cave.complete,
             journal_ui::passage(cave,counts[5]!=0));
        goal(Quest::fishery,p.fisheryAccepted||cave.fishery||supper,supper,journal_ui::fishery(cave,supper));
        const bool crossed = p.saved.unlocks & Rewards::crossedUpfall;
        goal(Quest::hart,crossed||cave.phase||cave.complete||(cave.openings&8),
             cave.complete||(crossed&&!cave.phase),journal_ui::hunt(cave,p.saved));
        goal(Quest::flecks,p.saved.unlocks&Rewards::touchedRail,p.saved.unlocks&Rewards::turnedRail,
             journal_ui::iron(p.saved));
        if (page!=stats && !available(focus)) {
            target=dragged=-1;
            step(1);
        }
        if (discardPending >= 0 && !discard_index()) discardPending = -1;
        return this;
    }
    void open(bool book) override {
        remember_focus();
        page=book?journal:bag; focus=book?lastJournal:lastBag; dragged=target=discardPending=-1;
        if (!book && offer_ready() && std::none_of(counts.begin(), counts.begin()+homeSlot,
                                                   [](unsigned count) { return count != 0; }))
            focus=offerFocus;
        if(!available(focus)) {focus=0;if(!available(focus)) step(1);}
    }
    void input(const SDL_Event &event,SDL_Scancode key,birch::Vec3 at) override {
        if (requestClose) return;
        if(key==SDL_SCANCODE_J){if(page==journal) requestClose=true;else open(true);return;}
        if(page==journal && key==SDL_SCANCODE_F){confirm();return;}
        if(key==SDL_SCANCODE_TAB){
            if(page==bag) show_stats();
            else open(page==stats);
            return;
        }
        if (key == SDL_SCANCODE_DELETE || key == SDL_SCANCODE_BACKSPACE) {
            toggle_discard();
            return;
        }
        const bool navigate = key == SDL_SCANCODE_UP || key == SDL_SCANCODE_LEFT ||
                              key == SDL_SCANCODE_DOWN || key == SDL_SCANCODE_RIGHT;
        if (discardPending >= 0 && key != SDL_SCANCODE_UNKNOWN) {
            if (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER) {
                confirm_discard();
                return;
            }
            // Shortcuts such as assigning a hotbar slot must never confirm deletion.
            discardPending = -1;
            if (!navigate) return;
        }
        if (page == bag && key == SDL_SCANCODE_Y && offer_ready()) {
            send(BagIntent::accept, facts.offerItem);
            return;
        }
        if(key==SDL_SCANCODE_G && page==bag && shield) send(BagIntent::shield,0);
        if (key == SDL_SCANCODE_X && page == bag && available(focus)) {
            if (supply_selected())
                send(BagIntent::share, supply_focus());
            else if (focus < gearSlots)
                target = target < 0 ? 0 : -1;
        }
        if(navigate) {
            const int delta=key==SDL_SCANCODE_UP || key==SDL_SCANCODE_LEFT ? -1:1;
            if(target>=0) target=(target+delta+10)%10;
            else step(delta);
        }
        if(key==SDL_SCANCODE_RETURN || key==SDL_SCANCODE_KP_ENTER || key==SDL_SCANCODE_Q) confirm();
        if(page==bag && focus<gearSlots && key>=SDL_SCANCODE_1 && key<=SDL_SCANCODE_0 && available(focus)) {
            target=key-SDL_SCANCODE_1;
            confirm();
        }
        if((event.type!=SDL_EVENT_MOUSE_BUTTON_DOWN && event.type!=SDL_EVENT_MOUSE_BUTTON_UP)
           || event.button.button!=SDL_BUTTON_LEFT) return;
        const auto u=(at.x-x)/scale,v=(at.y-y)/scale;
        const auto inside=[&](int a,int b,int w,int h){return u>=a&&u<a+w&&v>=b&&v<b+h;};
        if(event.type==SDL_EVENT_MOUSE_BUTTON_UP) {
            if(dragged>=0 && page==bag && inside(28,hotbarY,660,54)) {
                focus=dragged;target=int((u-28)/66);confirm();
            }
            dragged=-1;
            return;
        }
        if (page==journal) {
            if (journalLayout.close.contains(at)) requestClose=true;
            else if (journalLayout.toggle.contains(at)) confirm();
            else for (int i=0;i<goalCount;++i)
                if (available(i) && journalLayout.rows[i].contains(at)) focus=i;
            return;
        }
        if (inside(606,484,90,29)) {
            requestClose=true;
            return;
        }
        if (inside(22,484,149,29)) {
            if(page==bag) show_stats();
            else open(page==stats);
            return;
        }
        if (page!=stats && inside(180,484,111,29)) {
            if (discardPending>=0) confirm_discard();
            else confirm();
            return;
        }
        if(inside(22,10,110,45)) open(false);
        if(page!=shop && inside(140,10,135,45)) show_stats();
        if(inside(285,10,165,45)) open(true);
        if (page == bag) {
            if (discardPending >= 0) {
                if (inside(actionX,220,actionWidth,34)) {
                    confirm_discard();
                    return;
                }
                discardPending = -1;
                if (!inside(18,64,374,299)) return;
            }
            if (offer_ready() && inside(408,317,270,44)) {
                send(BagIntent::accept, facts.offerItem);
                return;
            }
            if (discard_index() && inside(actionX,deleteY,actionWidth,26)) {
                toggle_discard();
                return;
            }
            if (supply_selected() && available(focus)) {
                if (inside(actionX,259,actionWidth,25)) {
                    send(BagIntent::share, supply_focus());
                    return;
                }
            } else if (shield && inside(actionX,discard_index()?259:deleteY,actionWidth,25)) {
                send(BagIntent::shield,0);
                return;
            }
        }
        const int limit = page==bag ? itemSlots : page==shop ? 2 : 0;
        for (int i=0; i<limit; ++i) {
            const bool clicked = page==bag
                ? inside(gridX+gridStepX*(i%5),gridY+gridStepY*(i/5),tileWidth,tileHeight)
                : inside(28,74+i*49,350,42);
            if (!available(i) || !clicked) continue;
            if (focus!=i) discardPending=target=-1;
            focus=i;
            if (page==bag && i<gearSlots) dragged=i;
        }
        if(inside(actionX,220,actionWidth,34)) confirm();
    }
    void hud(Draw &ui,float width,float height) override {
        if(tracked<0) return;
        journal_ui::tracker(ui,width,height,goals[tracked],entries[tracked].content.task,
                            SDL_GetScancodeName(journalBinding));
    }
    void draw(Draw &ui,float width,float height) override {
        using namespace birch;
        if(page==journal) {
            journalLayout=journal_ui::book(ui,width,height,entries,focus,tracked,SDL_GetScancodeName(interactBinding));
            return;
        }
        scale=std::min({width/760.F,height/552.F,1.65F});x=width*.5F-360*scale;y=height*.5F-258*scale;
        const auto old=ui.text_style; ui.text_style=DrawList::TextStyle::modern;
        const auto box=[&](float a,float b,float w,float h,Color c) {
            ui::hud_rounded_fill(ui,x+a*scale,y+b*scale,w*scale,h*scale,4.F,c);
        };
        const auto line=[&](float a,float b,std::string_view t,Color c,float size=1.48F) {
            ui.text(std::round(x+a*scale),std::round(y+b*scale),std::string(t),size*scale,c);
        };
        const auto right=[&](float a,float b,std::string_view t,Color c,float size=1.48F) {
            line(a-ui.text_width(t,size*scale)/scale,b,t,c,size);
        };
        const auto centered=[&](float a,float b,std::string_view t,Color c,float size=1.48F,float maxWidth=262.F) {
            const auto measured=ui.text_width(t,size*scale)/scale;
            const auto fit=measured>maxWidth?maxWidth/measured:1.F;
            line(a-measured*fit*.5F,b,t,c,size*fit);
        };
        const auto rule=[&](float a,float b,float w) {
            ui.rect(x+a*scale,std::round(y+b*scale),w*scale,1.F,edge);
        };
        const auto divide=[&](float a,float b,float h) {
            ui.rect(std::round(x+a*scale),y+b*scale,1.F,h*scale,edge);
        };
        const auto shortcut=[&](float a,float b,std::string_view key,std::string_view label,
                                Color ink=ivory,bool center=false) {
            const float cap=std::max(20.F,ui.text_width(key,1.30F*scale)/scale+10.F);
            if(center) a-=(cap+7.F+ui.text_width(label,1.54F*scale)/scale)*.5F;
            box(a,b-10,cap,20,selected);
            centered(a+cap*.5F,b-6.F,key,ivory,1.30F);
            line(a+cap+7,b-7.F,label,ink,1.54F);
        };
        const auto ribbon=[&](float a,float b,float w,float fraction,Color color) {
            box(a,b,w,5,tile);
            const auto fill=w*std::clamp(fraction,0.F,1.F);
            if(fill>0)box(a,b,fill,5,color);
        };
        const auto level=progression(character.xp);
        const auto now=character.now();
        const auto identity=equipment?static_cast<unsigned>(equipment->discipline)-1U:0U;
        const Color accent=equipment?portraits::classColors[identity]:mint;
        const auto item_name=[&](unsigned id) -> std::string_view {
            if (const auto *look = strange ? strange_look(id) : nullptr) return look->name;
            return id==0 && hasMagicWand?"Magic Wand":labels.at(id);
        };
        ui::hud_card(ui,x,y,720*scale,516*scale);
        const auto tab=[&](float a,float w,std::string_view title,Page value,ui::UiIcon symbol) {
            if(page==value) box(a,13,w,38,selected);
            const float start=a+(w-ui.text_width(title,1.94F*scale)/scale-25)*.5F;
            ui::draw_icon(ui,symbol,x+start*scale,y+23*scale,18*scale);
            line(start+25,23,title,page==value?ivory:dim,1.94F);
        };
        tab(22,109,"Bag",bag,ui::UiIcon::bag);
        if(page==shop) tab(140,135,"Nell's shop",shop,ui::UiIcon::packageOpen);
        else tab(140,135,"Stats",stats,ui::UiIcon::chart);
        tab(285,165,"Objectives",journal,ui::UiIcon::scroll);
        rule(22,62,676);
        if(equipment)
            right(577,26,"Lv "+std::to_string(level.level)+"   "+std::string(disciplineChoices[identity].label),accent,1.52F);
        right(690,26,std::to_string(facts.saved.coins)+" coins",ivory,1.52F);
        if(page==stats) {
            divide(395,77,390);
            line(38,82,"Combat",ivory,2.48F);
            const bool maxed=level.level>=levelThresholds.size();
            right(370,87,maxed?"Maximum level":std::to_string(static_cast<unsigned>(std::ceil(level.next-level.current)))+
                  " XP to level "+std::to_string(level.level+1),accent,1.48F);
            ribbon(38,118,332,(level.current-level.minimum)/(level.next-level.minimum),accent);
            const auto row=[&](float b,std::string_view label,std::string_view value) {
                line(38,b,label,dim,1.67F);
                right(370,b,value,ivory,1.67F);
            };
            const auto num=FieldStats::number;
            row(137,"Experience",num(character.xp)+(maxed?" XP":" / "+num(level.next)+" XP"));
            row(165,"Health",num(character.health)+" / "+num(character.maximum));
            if(equipment && character.resource) {
                const auto pool=*character.resource;
                row(193,discipline_spec(equipment->discipline).resourceName,
                    std::to_string(pool.current)+" / "+std::to_string(pool.maximum));
                if(pool.maximum) ribbon(167,199,104,static_cast<float>(pool.current)/static_cast<float>(pool.maximum),accent);
            }
            row(221,"Level damage bonus","+"+num((level_scale(level.level)-1.F)*100.F)+"%");
            row(249,"In hand",character.heldSlot?item_name(*character.heldSlot):"Empty");
            if(character.heldSlot) {
                const auto damage=character.damage(*character.heldSlot,facts.saved,hasMagicWand);
                if(!damage.empty()) row(277,"Normal hit",damage);
            }
            rule(38,311,332);
            if (equipment) {
                const auto &spec=discipline_spec(equipment->discipline);
                const auto &bomb=class_equipment(equipment->discipline);
                line(38,327,"Class abilities",ivory,2.08F);
                const auto skillRow=[&](float b,std::string_view key,std::string_view name,
                                        const std::string &status,std::string_view cost) {
                    box(38,b,34,31,tile);
                    centered(55,b+8,key.empty()?"-":key,ivory,1.5F,30.F);
                    line(81,b,name,ivory,1.73F);
                    right(370,b,status,accent,1.52F);
                    line(81,b+21,cost,dim,1.32F);
                };
                skillRow(360,character.abilityKey,spec.ability,character.ability_status(spec.id),
                    std::to_string(spec.cost)+" "+std::string(spec.resourceName)+"   /   "+std::to_string(spec.cooldown/second)+" s cooldown");
                skillRow(413,equipment->key,bomb.name,equipment->unlocked?FieldStats::cooldown(character.equipmentCooldown):
                    "Level "+std::to_string(classEquipmentLevel),std::to_string(bomb.cooldown/second)+" s cooldown");
            }
            const auto &s=facts.saved.skills;
            line(419,82,"Skills",ivory,2.48F);
            for(unsigned i=0;i<3;++i) {
                const auto skill=static_cast<Skill>(i);
                const float v=122.F+40.F*static_cast<float>(i);
                const auto rank=s.level(skill);
                const auto lo=SkillProgress::thresholds[rank-1];
                const bool cap=rank>=SkillProgress::thresholds.size();
                const auto hi=cap?lo:SkillProgress::thresholds[rank];
                line(419,v,std::array{"Fishing","Woodcutting","Cooking"}[i],ivory,1.62F);
                right(682,v,"Lv "+std::to_string(rank)+"   /   "+std::to_string(s.xp(skill))+
                    (cap?" XP":" of "+std::to_string(hi)+" XP"),dim,1.38F);
                ribbon(419,v+22,263,cap?1.F:static_cast<float>(s.xp(skill)-lo)/static_cast<float>(hi-lo),mint);
            }
            line(419,246,"Best catches",ivory,1.64F);
            right(682,247,s.bits&SkillProgress::floatKit?"Cork float":"Willow rod",dim,1.30F);
            for(unsigned i=0;i<3;++i) {
                const auto px=420.F+89.F*static_cast<float>(i);
                line(px,270,brook::fishNames[i],dim,1.30F);
                line(px,287,s.record(i)?std::to_string(s.record(i))+" cm":"-",ivory,1.34F);
            }
            rule(419,310,263);
            line(419,322,"Effects and travel",ivory,1.95F);
            const auto timer=[&](float b,std::string_view label,std::uint64_t until,Color ink) {
                line(419,b,label,dim,1.48F);
                right(682,b,until>now?FieldStats::clock(until-now):"Ready",ink,1.54F);
            };
            float b=352.F;
            if (facts.saved.feasting(now)) {
                timer(b,"Fisher's Supper   +15%",facts.saved.feastUntil,mint);
                b+=26;
            }
            if (character.boostSeconds.value_or(0)>0) {
                timer(b,"Damage Potion   +50%",now+static_cast<unsigned>(std::ceil(*character.boostSeconds)),mint);
                b+=26;
            }
            timer(b,"Orb of Returning",facts.saved.returnUntil,travel_art::pigment('c'));
            if (facts.saved.unlocks&Rewards::strangeMatter)
                timer(b+26,"Strange Matter",facts.saved.matterUntil,travel_art::pigment('L'));
        } else if(page==bag) {
            divide(395,77,276);
            for(int i=0;i<itemSlots;++i) {
                const float a=static_cast<float>(gridX+gridStepX*(i%5)),b=static_cast<float>(gridY+gridStepY*(i/5));
                const bool chosen=i==focus && counts[i];
                box(a,b,tileWidth,tileHeight,chosen?selected:counts[i]?tile:emptySlot);
                if (chosen)
                    ui.rect(x+(a+6)*scale,y+(b+tileHeight-2)*scale,(tileWidth-12)*scale,2*scale,ivory);
                if(!counts[i]) continue;
                if (i >= homeSlot) {
                    icon(ui,i,x+(a+9)*scale,y+(b+5)*scale,48*scale);
                    continue;
                }
                icon(ui,i,x+(a+11)*scale,y+(b+6)*scale,44*scale);
                if(i>=gearSlots || counts[i]>1) right(a+59,b+39,std::to_string(counts[i]),ivory,1.38F);
                if(i<gearSlots && character.heldSlot==static_cast<unsigned>(i)) box(a+6,b+6,6,6,accent);
                if(i>=gearSlots && i-gearSlots<static_cast<int>(brook::fishCount) && i-gearSlots==facts.selectedFish)
                    box(a+6,b+6,5,5,mint);
            }
            for(int j=0;j<10;++j) {
                const int id=static_cast<int>(order[j]);
                box(28.F+66*j,hotbarY,60,54,target==j?selected:counts[id]?tile:emptySlot);
                line(33.F+j*66,hotbarY+4,std::to_string((j+1)%10),ivory,1.28F);
                if(counts[id]) icon(ui,id,x+(43.F+j*66)*scale,y+(hotbarY+12)*scale,32*scale);
                else if(id==3||id==6) line(54.F+j*66,hotbarY+22,"0",dim);
            }
            const bool canDelete = discard_index().has_value();
            if (discardPending >= 0) {
                centered(550,264,"Delete one? This cannot be undone.",warning,1.55F);
                shortcut(550,deleteY+13,gamepadHints?"R3":"Del","Cancel",ivory,true);
            } else {
                if (supply_selected() && available(focus)) {
                    shortcut(550,271,"X","Offer one at the counter",ivory,true);
                } else if (shield) {
                    const float row = canDelete ? 259.F : deleteY;
                    shortcut(550,row+12,"G","Toggle wooden shield",ivory,true);
                }
                if (canDelete) {
                    shortcut(550,deleteY+13,gamepadHints?"R3":"Del","Delete one",warning,true);
                }
            }
            if (offer_ready() && discardPending < 0) {
                box(408,317,270,44,focus==offerFocus?selected:tile);
                line(419,323,"Y    Accept "+std::string(brook::supplies[facts.offerItem].name),mint,1.22F);
                line(419,341,"From "+facts.offerFrom,ivory,1.06F);
            }
            if (facts.messageUntil > now)
                centered(205,341,facts.message,mint,1.23F,350);
            else if (focus < gearSlots && available(focus))
                shortcut(28,345,"X","Assign to hotbar or drag an item",dim);
            else if (travel_selected())
                line(28,341,"Personal item   /   Permanent",dim,1.33F);
            if (equipment) {
                const auto &spec = class_equipment(equipment->discipline);
                const auto &ability=discipline_spec(equipment->discipline);
                const auto key = equipment->key.empty() ? "Unbound" : std::string(equipment->key);
                divide(352,438,36);
                shortcut(33,446,character.abilityKey,ability.ability);
                right(337,439,character.ability_status(ability.id),accent,1.40F);
                centered(188,460,ability.detail,dim,1.18F,297);
                shortcut(363,446,key,spec.name);
                right(670,439,equipment->unlocked?FieldStats::cooldown(character.equipmentCooldown):
                    "Level "+std::to_string(classEquipmentLevel),accent,1.40F);
                centered(519,460,spec.detail,dim,1.18F,301);
            }
        } else if(page==shop) {
            divide(395,77,276);
            for(int i=0;i<2;++i) {
                const int id=i?6:3;
                box(28,74.F+i*49,350,42,i==focus?selected:tile);
                icon(ui,id,x+37*scale,y+(81.F+i*49)*scale,28*scale);
                line(78,87.F+i*49,labels[id],ivory);
                line(279,87.F+i*49,std::to_string(facts.saved.price(i!=0))+" coins",mint);
                line(30,208.F+i*30,std::string(labels[id])+"   x"+std::to_string(counts[id]),dim);
            }
            line(30,300,facts.saved.unlocks&Rewards::discount?"High Water discount applied":"Birch Brook   /   Mill counter",mint);
            if(facts.messageUntil>now) line(28,379,facts.message,ivory,1.48F);
        }
        if ((page==shop || (page==bag && focus!=offerFocus)) && available(focus)) {
            const int id=page==shop?(focus?6:3):focus;
            icon(ui,id,x+510*scale,y+75*scale,80*scale);
            if (id>=homeSlot) {
                const bool matter=id==matterSlot;
                const Color ink=matter?travel_art::pigment('L'):travel_art::pigment('c');
                centered(550,159,matter?"Strange Matter":"Orb of Returning",ink,2.25F);
                centered(550,184,matter?"The Upfall  /  Knockwater":"Birch Hearth  /  Birch Brook",dim,1.42F);
                centered(550,201,"Out of combat   /   20 min cooldown",dim,1.32F);
                centered(550,264,matter?"A forest hangs from the lake inside.":"A light in the window calls you home.",ivory,1.42F);
            } else if (id>=gearSlots) {
                const auto &s = brook::supplies[static_cast<std::size_t>(id - gearSlots)];
                centered(550,159,s.name,ivory,2.22F);
                const auto cooked = id==gearSlots+static_cast<int>(brook::slot(brook::Supply::smoked));
                centered(550,184,cooked && facts.saved.skills.level(Skill::cooking)>=7
                    ? "Eat to restore up to 42 health." : s.detail,dim,1.40F);
                centered(550,201,"In your bag   "+std::to_string(counts[id]),mint,1.34F);
            } else {
                centered(550,159,item_name(static_cast<unsigned>(id)),ivory,2.23F);
                centered(550,184,id==0 && hasMagicWand?"Teleport to the missile landing.":detail[id],dim,1.50F);
                const auto damage=character.damage(static_cast<unsigned>(id),facts.saved,hasMagicWand);
                centered(550,201,damage.empty()?"In your bag   "+std::to_string(counts[id]):damage,mint,1.32F);
                if (id==1) centered(550,264,"+15% damage    +12% reach    450 ms",dim,1.28F);
                if (id==8) centered(550,264,"+50% damage    +50% speed    +30% range",dim,1.28F);
            }
        }
        if(available(focus)) {
            std::string action;
            bool cooling=false;
            if (discardPending >= 0)
                action="Confirm deletion";
            else if (page==shop)
                action="Buy for "+std::to_string(facts.saved.price(focus!=0))+" coins";
            else if (focus==offerFocus)
                action="Accept offer";
            else if (travel_selected()) {
                if (const auto seconds=travel_remaining()) {
                    cooling=true;
                    action="Ready in "+FieldStats::clock(seconds);
                } else action=focus==matterSlot?"Travel to the portal":"Return to Birch Brook";
            } else if (supply_selected()) {
                const auto item = supply_focus();
                if (item>=brook::slot(brook::Supply::pan)) action="Eat";
                else if (item<brook::fishCount) action=item==facts.selectedFish?"Chosen for cooking":"Choose for cooking";
            } else
                action=target>=0?"Assign here":focus==3||focus==6?"Drink":"Equip";
            if (!action.empty()) {
                box(actionX,220,actionWidth,34,discardPending>=0?warningPanel:cooling?tile:selected);
                centered(actionX+actionWidth*.5F,229,action,discardPending>=0?warning:cooling?dim:ivory,1.82F);
            }
        }
        rule(22,482,676);
        shortcut(28,499,gamepadHints?"LB":"Tab","Switch page");
        if(page!=stats) shortcut(186,499,gamepadHints?"A":"Enter",discardPending>=0?"Confirm":"Select");
        shortcut(612,499,gamepadHints?"B":"Esc","Close");
        ui.text_style=old;
    }
};
} // namespace dangerous_cavern
