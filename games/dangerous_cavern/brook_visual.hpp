#pragma once
#include "brook_skills.hpp"
#include "world.hpp"
#include "knockwater_visual.hpp"
#include "birch/ui_components.hpp"

namespace dangerous_cavern::brook {
using knockwater::art::cube;
using knockwater::art::lamp;
using knockwater::art::warm;
constexpr Color walnut{.31F,.16F,.075F,1}, honey{.82F,.47F,.18F,1}, foam{.67F,.94F,1,1},
    thread{.85F,.89F,.83F,1}, ember{1,.31F,.045F,1};
inline void stick(DrawList &draw,Vec3 a,Vec3 b,float width,Color tint) {
    const auto axis=normalized(b-a);
    if(axis==Vec3{}) return;
    auto right=normalized(cross({0,1,0},axis));
    if(right==Vec3{}) right={1,0,0};
    const auto up=cross(axis,right);
    const auto basis=[&](Vec3 p){return right*p.x+up*p.y+axis*p.z;};
    const auto first=draw.vertices.size();
    draw.box({-width*.5F,-width*.5F,0},{width,width,length(b-a)},tint);
    for(auto &v:std::span{draw.vertices}.subspan(first)) {
        v.position=a+basis(v.position);v.normal=basis(v.normal);
    }
}
inline void ripple(DrawList &draw,Vec3 p,float radius) {
    for(int i=0;i<18;++i) {
        const float a=i*.349066F;
        cube(draw,p+Vec3{std::cos(a)*radius,0,std::sin(a)*radius},{.035F,.016F,.035F},foam,0,true);
    }
}
inline void tackle(DrawList &draw,Vec3 eye,Vec3 aim,Work mode,Vec3 bob,float time,bool cork=false,
                   const Workshop *work=nullptr) {
    const auto side=normalized(cross({0,1,0},aim));
    const auto hand=eye+side*.33F+aim*.53F+Vec3{0,-.37F,0};
    if(mode==Work::idle) return;
    if(mode==Work::rod && work && work->turned && work->age<75) {
        constexpr std::array scales{Color{.47F,.67F,.56F,1.F},Color{.69F,.83F,.88F,1.F},
            Color{.46F,.54F,.58F,1.F}};
        const auto fish=hand+Vec3{0,.08F,0};
        cube(draw,fish,{.18F,.38F,.19F},scales[work->species],0);
        cube(draw,fish+Vec3{0,-.22F,0},{.26F,.11F,.09F},thread,0);
        cube(draw,fish+Vec3{0,.12F,-.096F},{.055F,.041F,.017F},walnut,0);
        return;
    }
    if(!running_rod(mode)) {
        const auto end=hand+aim*.45F+Vec3{0,.32F,0};
        stick(draw,hand-Vec3{0,.35F,0},end,.058F,walnut);
        if(mode==Work::pan) {
            cube(draw,end,{.48F,.055F,.4F},{.18F,.2F,.23F,1},0);
            const auto doneness=work?work->heat:0.F;
            const Color flesh{.83F-.32F*doneness,.72F-.38F*doneness,.58F-.39F*doneness,1.F};
            cube(draw,end+Vec3{0,.044F,0},{.29F,.049F,.13F},flesh,0);
            for(int i=0;i<3;++i) {
                const float rise=std::fmod(time*2+i*.33F,1.F);
                if(doneness>.21F)
                    cube(draw,end+Vec3{.14F*std::sin(time+i), .09F+rise*.38F,0},
                         {.04F,.042F,.047F},thread,0);
            }
        } else cube(draw,end,{.25F,.18F,.06F},thread,0);
        return;
    }
    Vec3 rodAim = aim;
    if (is_line(mode)) {
        const Vec3 toward{bob.x-eye.x,0,bob.z-eye.z};
        const auto flat = normalized(toward);
        if (flat!=Vec3{}) rodAim=flat;
    }
    const float bend=mode==Work::fight?(work?.15F+.52F*work->tension:.39F)+.05F*std::sin(time*12):
        mode==Work::bite?.34F:mode==Work::casting?-.26F:0.F;
    auto joint=hand-aim*.34F-Vec3{0,.13F,0};
    for(int i=1;i<=6;++i) {
        const float u=i/6.F;
        const auto next=hand+rodAim*(1.7F*u)+Vec3{0,.83F*u-bend*u*u,0};
        stick(draw,joint,next,.045F-.029F*u,i==1?walnut:honey);
        cube(draw,next,{.038F,.038F,.038F},walnut,0);
        joint=next;
    }
    if(!is_line(mode)) return;
    const Vec3 water=bob;
    bob.y+=.07F+.032F*std::sin(time*4)-(mode==Work::bite?.18F:0);
    if(mode==Work::fight) stick(draw,joint,bob,.010F,thread);
    else {
        const auto sag=(joint+bob)*.5F-Vec3{0,.15F,0};
        stick(draw,joint,sag,.008F,thread);
        stick(draw,sag,bob,.008F,thread);
    }
    cube(draw,bob,cork?Vec3{.11F,.20F,.11F}:Vec3{.13F,.12F,.13F},cork?honey:ember,0,true);
    cube(draw,bob+Vec3{0,.09F,0},{.055F,.11F,.055F},thread,0);
    if(mode==Work::fight || mode==Work::bite) {
        ripple(draw,water+Vec3{0,.027F,0},.17F+std::fmod(time,.51F));
        if(mode==Work::fight) {
            // A swimming shape and a broken wake show which way the line pulls.
            const auto swim=rodAim*-.22F+side*.29F*std::sin(time*9);
            const auto fish=water+swim+Vec3{0,.008F+.069F*std::sin(time*12),0};
            stick(draw,fish-rodAim*.23F,fish+rodAim*.23F,.105F,foam);
            cube(draw,fish-rodAim*.28F,{.096F,.14F,.093F},thread,0);
            if(!work || rush(*work))
                for(int i=1;i<=3;++i){
                    const float lag=i*.09F;
                    const auto floam=water-swim*(.8F+lag)+Vec3{lag,.04F+lag*.33F,0};
                    cube(draw,floam,{.053F,.044F,.069F},foam,0,true);
                }
        }
    }
}
inline void active(DrawList &draw,Vec3 eye,Vec3 direction,float time,const Provisions &p,
                   const WorldPlay *play=nullptr) {
    const auto &w=p.work;
    tackle(draw,eye,direction,w.mode,float_at(w),time,(p.saved.skills.bits&SkillProgress::floatKit)!=0,&w);
    if(w.mode==Work::casting && play) {
        if(const auto mark=cast_target(play->terrain(),w,eye,direction,p.saved.skills.level(Skill::fishing)))
            ripple(draw,mark->point+Vec3{0,.027F,0},.22F);
    }
    if(w.site<stations.size() && (w.mode==Work::cutting || w.mode==Work::split)) {
        const auto pos=stations[w.site].feet+Vec3{0,1.15F,0};
        const bool trueCut=std::abs(grain(w)-.5F)<grain_window(w,p.saved.skills.level(Skill::cutting));
        cube(draw,pos+Vec3{(grain(w)-.5F)*1.12F,0,0},{.031F,.021F,.36F},trueCut?foam:honey,0,true);
        cube(draw,pos+Vec3{0,-.015F,0},{.06F,.028F,.35F},thread,0);
    }
}
inline void fixtures(DrawList &draw,Vec3 eye,float time,const Provisions &p) {
    for(unsigned i=0;i<stations.size();++i) {
        const auto pos=stations[i].feet;
        if(lengthSquared(eye-pos)>900) continue;
        if(i==0 || i==8) {
            const auto tip=pos+Vec3{-.66F,1.67F,.38F};
            stick(draw,pos,tip,.065F,honey);
            stick(draw,pos,pos+Vec3{-.17F,.75F,.07F},.105F,walnut);
            stick(draw,tip,pos+Vec3{-.38F,1.1F,0},.012F,thread);
            cube(draw,pos+Vec3{-.38F,1.1F,0},{.09F,.16F,.09F},ember,0);
        } else if(i==1) {
            for(int k=0;k<8;++k) cube(draw,pos+Vec3{0,.055F+k*.073F,0},
                {.59F+.019F*k,.073F,.49F+.017F*k},k%2?honey:walnut,0);
            for(float sign:{-1.F,1.F}) stick(draw,pos+Vec3{sign*.26F,.54F,0},pos+Vec3{0,.93F,0},.05F,honey);
            if(p.work.basket==1) cube(draw,pos+Vec3{0,.73F,0},{.59F,.16F,.15F},foam,.2F);
        } else {
            cube(draw,pos+Vec3{0,.35F,0},{.66F,.7F,.65F},walnut,0);
            cube(draw,pos+Vec3{0,.73F,0},{.87F,.11F,.78F},honey,0);
            if(i==2 || i==7 || i==3) {
                cube(draw,pos+Vec3{0,.96F,0},{1.18F,.32F,.34F},walnut,0);
                for(int k=-2;k<=2;++k) cube(draw,pos+Vec3{k*.17F,1.13F,0},{.028F,.018F,.31F},honey,0);
            }
            if(i==5 || i==6) {
                for(int k=-2;k<=2;++k) cube(draw,pos+Vec3{k*.14F,.81F,0},{.12F,.11F,.5F},k%2?warm:ember,0,true);
                cube(draw,pos+Vec3{0,.95F,0},{.81F,.09F,.62F},{.19F,.17F,.15F,1},0);
                if(i==6 && p.work.smoker)
                    for(int k=0;k<4;++k) cube(draw,pos+Vec3{.12F*std::sin(time+k),1.1F+std::fmod(time*.6F+k*.5F,2.F),0},
                        {.14F,.14F,.14F},p.work.smoker==1?thread:walnut,0);
            }
        }
    }
    if (lengthSquared(eye-at(1400,135,802))<52.F*52.F) {
        for (int i=0; i<6; ++i) {
            const float age=std::fmod(time*.31F+i*.17F,1.F);
            const float size=.16F+age*.26F;
            const Vec3 drift{1.24F*age*age,.18F+age*2.8F,.25F*age};
            cube(draw,at(1394,158,791)+drift,{size,size,size},{.76F,.755F,.686F,1},age*.4F);
        }
    }
    for (const auto &lantern:town_lanterns()) {
        const auto pos=lantern.light.position;
        if (lengthSquared(eye-pos)>86.F*86.F) continue;
        const float height=pos.y-lantern.anchor.y;
        if (height<0.F) stick(draw,pos+Vec3{0,.19F,0},lantern.anchor,.036F,walnut);
        else if (height>.22F) {
            stick(draw,lantern.anchor,pos-Vec3{0,.19F,0},.125F,walnut);
            cube(draw,pos-Vec3{0,.29F,0},{.16F,.07F,.16F},honey,0);
            if (height>1.4F)
                cube(draw,lantern.anchor+Vec3{0,.13F,0},{.22F,.26F,.22F},walnut,0);
        }
        lamp(draw,pos,warm);
    }
    if(lengthSquared(eye-at(1293,113,910))>2500) return;
    const auto hub=at(1285,117,925);
    const auto radial=[&](int i,float r) {
        const float a=.24F*time+i*.39269908F;
        return hub+Vec3{r*std::cos(a),r*std::sin(a),0};
    };
    for(int i=0;i<16;++i) {
        for(float dz:{-.4F,.4F}) {
            const Vec3 offset{0,0,dz};
            stick(draw,radial(i,2.35F)+offset,radial(i+1,2.35F)+offset,.23F,walnut);
            if(i%2==0) stick(draw,hub+offset,radial(i,2.3F)+offset,.16F,honey);
        }
        stick(draw,radial(i,2.4F)-Vec3{0,0,.6F},radial(i,2.4F)+Vec3{0,0,.6F},.26F,honey);
    }
    cube(draw,hub,{.73F,.73F,2.1F},walnut,0);
    // Saddles hold the axle on both sides. Padlock-sized dark iron blocks
    // are easy to read against the wet wood as the wheel turns.
    for (const float dz : {-.78F,.78F}) {
        cube(draw,hub+Vec3{0,0,dz},{.48F,.46F,.18F},{.22F,.24F,.25F,1},0);
        cube(draw,hub+Vec3{0,0,dz*1.27F},{.22F,.23F,.12F},thread,0);
    }
    for(int i=0;i<27;++i) {
        const float u=std::fmod(time*1.2F+i*.37F,1.F);
        const Vec3 pos=at(1276+i%8,111,931)+Vec3{0,.39F*std::sin(u*3.14F),-1.7F*u};
        cube(draw,pos,{.1F,.11F,.12F},foam,0,true);
    }
    // A silverfin catch starts a shared run. Others can see the wake from the bridge.
    for (int i=0; i<(p.shoalActive?9:2); ++i) {
        const float phase=std::fmod(time*(p.shoalActive?.27F:.13F)+i*.351F,1.F);
        const float leap=std::max(0.F,std::sin(phase*6.283185F-.42F));
        const Vec3 surface=at(1277+i%6,111,911)+Vec3{.32F*std::sin(phase*6.28F),0,5.3F*phase};
        const auto body=surface+Vec3{0,leap*leap*.61F-.14F,0};
        cube(draw,body,{.105F,.11F,.36F},{.58F,.79F,.86F,1},0);
        cube(draw,body+Vec3{0,0,-.22F},{.05F,.172F,.12F},honey,0);
        if(phase>.47F && phase<.62F) ripple(draw,surface,(phase-.47F)*3.F);
    }
    // Drying nets and the pale underside of two cured fish frame the dock.
    const auto rack=at(1283,119,887);
    stick(draw,rack+Vec3{0,.08F,-.35F},rack+Vec3{1.16F,.08F,-.35F},.064F,honey);
    for(const float across:{.28F,.71F}) {
        const Vec3 fish=rack+Vec3{across,-.32F,-.35F};
        stick(draw,fish+Vec3{0,.25F,0},fish+Vec3{0,.43F,0},.015F,thread);
        cube(draw,fish,{.18F,.37F,.075F},thread,0);
        cube(draw,fish+Vec3{0,.19F,0},{.12F,.03F,.075F},honey,0);
        cube(draw,fish-Vec3{0,.19F,0},{.265F,.08F,.065F},thread,0);
        cube(draw,fish+Vec3{-.055F,.11F,-.042F},{.032F,.03F,.031F},walnut,0);
    }
    const Color green{.29F,.49F,.19F,1}, marigold{.99F,.61F,.11F,1}, petal{.68F,.50F,.78F,1};
    for (const auto bed : {at(1281,113,889),at(1299,113,885),at(1273,113,917),at(1305,113,906),
                           at(1306,113,914),at(1308,123,903),at(1319,123,903),
                           at(1291,113,927),at(1304,141,950),at(1310,145,957)}) {
        const bool planter=bed.y>39.F && bed.z<305.F;
        if(planter) cube(draw,bed+Vec3{0,.36F,0},{1.15F,.48F,.55F},walnut,0);
        for(int i=0;i<6;++i) {
            const Vec3 base=bed+Vec3{(.21F*i)-.52F,planter?.56F:0,(i%2)*.18F};
            const Vec3 tip=base+Vec3{(i%3-1)*.115F,.33F+.115F*(i%3),.11F*(i%2)};
            stick(draw,base,tip,.065F,green);
            cube(draw,tip-Vec3{0,.16F,0},{.26F,.11F,.13F},green,.4F);
            cube(draw,tip,{.26F,.096F,.22F},i%4==0?petal:marigold,.25F);
            cube(draw,tip+Vec3{0,.059F,0},{.09F,.05F,.09F},warm,0);
        }
    }
    // Forge, apothecary and kitchen decorations sit on the same authored
    // surfaces as the fixtures. Keep movable smoke away from walking volumes.
    const auto hoist=at(1262,155,946);
    const Vec3 cargo=hoist+Vec3{0,-1.3F-1.1F*(.5F+.5F*std::sin(time*.36F)),0};
    stick(draw,hoist,cargo,.085F,honey);
    cube(draw,cargo,{.76F,.66F,.69F},{.44F,.49F,.54F,1},0);
    for(const auto chimney:{at(1262,158,949),at(1319,143,923),at(1295,135,939)}) {
        for(int i=0;i<5;++i) {
            const float age=std::fmod(time*.38F+.21F*i,1.F);
            const Vec3 drift{.82F*age,2.F*age,.36F*age};
            const float size=.14F+.25F*age;
            cube(draw,chimney+drift,{size,size,size},{.68F,.69F,.65F,1},0);
        }
    }
    for(int i=0;i<5;++i) {
        const Vec3 sprig=at(1296+i,146,950);
        stick(draw,sprig,sprig+Vec3{-.06F,-.51F,.08F},.057F,green);
        cube(draw,sprig+Vec3{-.03F,-.34F,.055F},{.22F,.32F,.18F},i%2?green:petal,0);
    }
    for(int i=0;i<3;++i) {
        const float age=std::fmod(time*.39F+i*.32F,1.F);
        if(age>.30F) continue;
        const auto rise=at(1289+3*i,111,898+4*i);
        ripple(draw,rise,.12F+age*2.2F);
    }
}
inline void hud(DrawList &ui,float width,float height,const Provisions &p) {
    const auto &w=p.work;
    if(!running(w))return;
    const char *hint="Hold to cast";
    const char *footer="Secondary   Put away";
    float value=0;
    switch(w.mode) {
    case Work::casting:hint="Release over the water";value=cast_power(w,p.saved.skills.level(Skill::fishing));break;
    case Work::drift:hint="Watch the float";break;
    case Work::bite:hint="Hook now!";value=1;break;
    case Work::fight:
        hint=w.cool?(rush(w)?"Easing the line":"Reeling"):(rush(w)?"Ease off":"Hold to reel");
        footer=w.cool?"Secondary   Manual reeling":"Secondary   Assist reeling";
        value=w.tension;
        break;
    case Work::cutting:hint="Cut at the straight grain";value=grain(w);break;
    case Work::split:hint="Split at the center";value=grain(w);break;
    case Work::pan:
        hint=w.held ? "Pan fish ready" : w.turned ? "Side 2: Primary in gold to collect"
                                                   : "Side 1: Primary in gold to turn";
        footer=w.held ? "Make room in Bag, then press Primary"
                      : w.cool ? "Secondary   Move to hot edge" : "Secondary   Move to cool edge";
        value=w.heat;
        break;
    default:break;
    }
    // Keep the 68 px work prompt above the vitals and hotbar on short screens.
    const float x = width * .5F - 145.F;
    const float y = std::min(height * .70F, std::max(height * .5F + 16.F, height - 216.F));
    ui::hud_card(ui,x,y,290,68);
    ui.text(x+14,y+9,hint,1.45F,thread);ui.text(x+14,y+47,footer,1.12F,thread);
    ui.rect(x+14,y+32,262,6,walnut);
    if(w.mode==Work::pan || w.mode==Work::split || w.mode==Work::cutting) {
        const float window=w.mode==Work::pan?panWindow:grain_window(w,p.saved.skills.level(Skill::cutting));
        const float center=w.mode==Work::pan?panGold:.5F;
        ui.rect(x+14+262*(center-window),y+30,524*window,10,{1,.67F,.1F,.68F});
        ui.rect(x+14+259*std::clamp(value,0.F,1.F),y+28,3,14,foam);
    } else ui.rect(x+14,y+32,262*std::clamp(value,0.F,1.F),6,value>.85F?ember:foam);
    if(w.mode==Work::fight) ui.rect(x+14,y+41,262*w.progress,2,honey);
}
} // namespace dangerous_cavern::brook
