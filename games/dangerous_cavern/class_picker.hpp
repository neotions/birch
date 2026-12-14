#pragma once

#include "../../app/choice_form_screen.hpp"
#include "class_equipment_specs.hpp"
#include "controls.hpp"
#include "item_portraits.hpp"
#include "progression.hpp"
#include "title_menu.hpp"

namespace dangerous_cavern::picker {

using birch::Color;
using birch::DrawList;
using birch::ui::ChoiceForm;
using Rect = birch::ui::ChoiceFormRect;
inline constexpr std::size_t back=disciplineChoices.size(), confirm=back+1;

struct Layout {
    float width, height, scale, left, top;
    Layout(float w, float h) : width(w), height(h), scale(std::min(w/1130.F,h/706.F)),
        left((w-1060.F*scale)*.5F), top((h-636.F*scale)*.5F) {}
    [[nodiscard]] Rect region(float x,float y,float w,float h) const {
        return {left+x*scale,top+y*scale,w*scale,h*scale};
    }
    [[nodiscard]] Rect card(std::size_t i) const {
        return region(360.F*static_cast<float>(i),260,340,300);
    }
    [[nodiscard]] Rect control(std::size_t i) const {
        if (i==back) return region(0,586,120,48);
        if (i==confirm) return region(405,586,250,48);
        return region(360.F*static_cast<float>(i),85,340,475);
    }
    [[nodiscard]] std::optional<std::size_t> hit(float x,float y) const {
        for (std::size_t i=0;i<=confirm;++i)
            if (control(i).contains(x,y)) return i;
        return {};
    }
};

inline ChoiceForm form() {
    ChoiceForm result({"Choose your class", "Every class can use any weapon.", disciplineChoices});
    result.pick(1);
    return result;
}
inline void key(ChoiceForm &choice,SDL_Scancode input,SDL_Keymod modifiers) {
    const bool next=input==SDL_SCANCODE_RIGHT || input==SDL_SCANCODE_DOWN ||
        (input==SDL_SCANCODE_TAB && !(modifiers&SDL_KMOD_SHIFT));
    if (next || input==SDL_SCANCODE_LEFT || input==SDL_SCANCODE_UP || input==SDL_SCANCODE_TAB)
        choice.pick((choice.selection().value_or(0)+ (next?1:back-1))%back);
    else birch::app::handle_form_key(choice,input,modifiers);
}

// Broken bands of water drifting upwards on either side of the screen.
// The opaque card faces are drawn after this pass.
inline void upfall(DrawList &ui,float w,float h,float time) {
    using title_art::gradient;
    gradient(ui,0,0,w,h,{.088F,.089F,.176F,1},{.027F,.059F,.105F,1},
             {.035F,.155F,.186F,1},{.018F,.046F,.087F,1});
    const auto random=[](unsigned k) {
        k=(k^(k>>16U))*0x7feb352dU;
        k=(k^(k>>15U))*0x846ca68bU;
        return static_cast<float>((k^(k>>16U))&65535U)/65535.F;
    };
    const float drift=.027F*std::sin(time*.17F);
    const float dy=h/94.F;
    for (unsigned side=0;side<2;++side) {
        const Color tint=side?Color{.18F,.65F,.84F,1}:Color{.52F,.35F,.94F,1};
        const Color clear{tint.r,tint.g,tint.b,0};
        for (unsigned i=0;i<102;++i) {
            const float f=static_cast<float>(i)/94.F-.04F;
            const float v=f+drift, y=v*h;
            const float ripple=.038F*std::sin(f*9.F)+.018F*std::sin(f*23.F+static_cast<float>(side));
            const float u=(side?.96F-.18F*f:.26F-.235F*f)+ripple+.032F*(random(i)-.5F);
            const float x=w*u;
            Color light=tint;
            light.a=(.04F+.124F*random(i+102))*(.7F+.3F*std::sin(5.F*f+time*.08F));
            gradient(ui,x-.29F*w,y,.29F*w,dy,clear,light,light,clear);
            gradient(ui,x,y,.24F*w,dy,light,clear,clear,light);
            const float glint=x+.1F*w*(random(i+222)-.5F);
            light.a*=.6F;
            gradient(ui,glint-.052F*w,y,.052F*w,dy,clear,light,light,clear);
            gradient(ui,glint,y,.044F*w,dy,light,clear,clear,light);
            const float size=dy*(.10F+.28F*random(i+42));
            ui.rect(x+(.23F*random(i+330)-.12F)*w,y,size,size,{.78F,.85F,1,.13F*random(i+200)});
        }
    }
}

inline void draw(DrawList &ui,const Layout &layout,std::size_t selected,std::optional<std::size_t> hover,
                 birch::AttributeRange base,unsigned level,const Controls &controls,float time) {
    constexpr Color bright{.95F,.965F,.98F,1}, soft{.73F,.79F,.82F,1}, panel{.067F,.125F,.153F,1};
    constexpr Color line{.22F,.30F,.33F,1};
    const auto old=ui.text_style;
    ui.text_style=DrawList::TextStyle::modern;
    const auto [w,h,s,left,top]=layout;
    if (s<=0) {ui.text_style=old;return;}
    upfall(ui,w,h,time);
    const auto box=[&](Rect r,Color color,float inset=0.F,float rad=6.F) {
        const float d=inset*s;
        birch::ui::hud_rounded_fill(ui,r.x+d,r.y+d,r.width-2*d,r.height-2*d,(rad-inset)*s,color);
    };
    const auto label=[&](float x,float y,std::string_view copy,float size,Color tint,float maxWidth=0.F,bool center=false) {
        const float width=ui.text_width(copy,size*s);
        const float fit=maxWidth>0 && width>maxWidth*s ? maxWidth*s/width : 1.F;
        ui.text(x-(center?width*fit*.5F:0.F),y,std::string(copy),size*s*fit,tint);
    };
    label(w*.5F,top,"Choose your class",5.6F,bright,720,true);
    label(w*.5F,top+58*s,level>=classEquipmentLevel?
        "Dungeon Test starts at level 5. Every class can use any weapon.":
        "Your class sets your abilities. Every class can use any weapon.",2.2F,soft,850,true);
    constexpr std::array weapons{"SHORTBOW","WAND","SWORD"};
    constexpr std::array rText{"Fire a swift, straight arrow for a\nguaranteed critical hit.",
                               "Block a hit and stun the attacker\nfor one second.",
                               "Charge your next sword hit. More\nStamina makes it hit harder."};
    constexpr std::array eText{"Burst on contact and damage\nnearby enemies.",
                               "Land a glowing orb that bursts\nin a circle of magic.",
                               "Stop ordinary enemies in their\ntracks for two seconds."};
    const auto binding=[&](SDL_Scancode normal) {
        const auto *name=SDL_GetScancodeName(controls.key(normal));
        return name && *name ? name : "Unbound";
    };
    for (std::size_t i=0;i<disciplineSpecs.size();++i) {
        const auto &spec=disciplineSpecs[i];
        const auto &bomb=class_equipment(spec.id);
        const auto color=portraits::classColors[i];
        const auto r=layout.card(i);
        const bool picked=i==selected;
        const auto cx=r.x+r.width*.5F;
        const float lift=std::sin(time*1.4F+static_cast<float>(i))*(picked?3.F:1.8F);
        const auto cy=top+(171.F-lift)*s;
        if (picked) {
            // Soft light stays behind the weapon, above the card.
            const float d=88.F*s;
            const Color clear{color.r,color.g,color.b,0},lit{color.r,color.g,color.b,.15F};
            for (int j=0;j<24;++j) {
                const float a=static_cast<float>(j)*.2617994F;
                title_art::vertex(ui,{cx,cy},lit);
                for (float angle:{a,a+.2617994F})
                    title_art::vertex(ui,{cx+std::cos(angle)*1.25F*d,cy+std::sin(angle)*d},clear);
            }
        }
        portraits::draw(ui,portraits::starterSlots[i],cx,cy,(picked?151.F:137.F)*s);
        Color edge=color;
        if(!picked && hover!=i) edge.a=.62F;
        box(r,edge);
        box(r,panel,picked?2.3F:1.F);
        const auto tick=layout.region(360.F*static_cast<float>(i)+300,279,21,21);
        box(tick,picked?color:line,0.F,10.F);
        box(tick,picked?color:panel,1.F,10.F);
        if (picked)
            for (int j=0;j<11;++j)
                ui.rect(tick.x+(4.F+static_cast<float>(j))*s,
                        tick.y+(12.F-static_cast<float>(std::abs(j-3)))*s,2.4F*s,2.6F*s,panel);
        label(cx,r.y+13*s,disciplineChoices[i].label,3.55F,bright,238,true);
        const auto hp=level_maximum_health(discipline_health(base,spec.id),level);
        const auto kit=std::string(weapons[i])+"    /    "+std::to_string(static_cast<unsigned>(std::round(hp)))+
            " HP    /    "+std::to_string(starting_resource(spec.id))+" "+std::string(spec.resourceName);
        label(cx,r.y+54*s,kit,1.75F,color,290,true);
        const auto rule=[&](float dy,std::string_view hotkey,std::string_view name,std::string_view info,
                            std::string_view cost) {
            const auto y=r.y+dy*s;
            ui.rect(r.x+21*s,y,298*s,s,line);
            const Rect cap{r.x+21*s,y+17*s,31*s,30*s};
            box(cap,{.43F,.52F,.54F,1.F},0,4);
            box(cap,{.054F,.104F,.125F,1.F},1,4);
            label(cap.x+cap.width*.5F,cap.y+7*s,hotkey,1.84F,bright,27,true);
            const float tx=r.x+64*s;
            label(tx,y+14*s,name,2.22F,bright,250);
            label(tx,y+40*s,info,1.92F,soft,250);
            label(tx,y+82*s,cost,1.59F,color,250);
        };
        rule(83,binding(SDL_SCANCODE_R),spec.ability,rText[i],
             std::to_string(spec.cost)+" "+std::string(spec.resourceName)+"    /    "+
             std::to_string(spec.cooldown/second)+" s cooldown");
        rule(190,binding(SDL_SCANCODE_E),bomb.name,eText[i],
             (level>=classEquipmentLevel?std::string("Ready"):"Level "+std::to_string(classEquipmentLevel))+
             "    /    "+std::to_string(bomb.cooldown/second)+" s cooldown");
    }
    const auto action=layout.control(confirm);
    box(action,{1.F,.91F,.74F,1.F});
    box(action,hover==confirm?Color{1.F,.90F,.70F,1}:Color{.94F,.795F,.53F,1.F},1.5F);
    label(action.x+action.width*.5F,action.y+13*s,
          "Choose "+std::string(disciplineChoices[selected].label),2.25F,{.12F,.10F,.08F,1},215,true);
    const auto cancel=layout.control(back);
    if (hover==back) box(cancel,line);
    label(left+13*s,cancel.y+14*s,"Esc    Back",1.90F,bright);
    const auto hint="Arrows to compare    /    Enter to choose";
    label(left+1060*s-ui.text_width(hint,1.70F*s),cancel.y+14*s,hint,1.70F,soft);
    ui.text_style=old;
}

inline std::optional<birch::ui::ChoiceId> choose(birch::Renderer &renderer,birch::app::WorldGamepad &gamepad,
         birch::AttributeRange health,unsigned level,std::string_view bindings,bool &closed,
         const std::function<bool()> &poll={}) {
    auto choice=form();
    const Controls controls(bindings);
    return birch::app::run_choice_form(renderer,gamepad,choice,
        [](float width,float height){return Layout(width,height);},
        [&](DrawList &ui,const Layout &layout,auto hover) {
            draw(ui,layout,*choice.selection(),hover,health,level,controls,static_cast<float>(SDL_GetTicks())*.001F);
        },key,poll,&closed);
}
} // namespace dangerous_cavern::picker
