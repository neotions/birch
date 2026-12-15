#pragma once
#include "title_menu.hpp"
#include "collection_art.hpp"
#include "launch.hpp"

namespace dangerous_cavern {
inline void arrival(birch::Renderer &renderer,std::string_view name,std::string_view status) {
    using namespace birch;
    DrawList ui;
    const float w=float(renderer.width()),h=float(renderer.height());
    const float time=float(SDL_GetTicks()%20000)*.001F;
    const bool dimension = name == realmLabels.destination;
    ui.backdrop = dimension ? 2 : 1;
    if (dimension)
        ui.rect(0, 0, w, h, {.015F, .01F, .045F, .13F});
    title_art::gradient(ui,0,h*.42F,w,h*.58F,{0,0,0,0},{0,0,0,0},
                        {.015F,.03F,.05F,1},{.015F,.03F,.05F,1});
    ui.text_style=DrawList::TextStyle::modern;
    const float s=std::clamp(w/1100.F,.55F,1.65F);
    ui.text(w*.07F,h*.76F,std::string(name),3*s,{.96F,.95F,.89F,1});
    ui.text(w*.07F,h*.85F,std::string(status),1.65F*s,{.74F,.81F,.83F,1});
    for(int i=0;i<5;++i)
        ui.rect(w*.86F+i*13*s,h*.85F-4*s*std::sin(6.28318F*time-i),7*s,7*s,{.98F,.73F,.41F,1});
    renderer.draw({{0,0,0},{0,0,1},78.F,48.F},{},ui);
}

// Co-op does not have a solo TravelSession. Bind the same location label
// for both the initial terrain pass and subsequent loading updates.
inline auto campaign_arrival(std::string_view destination) {
    return [destination](birch::Renderer &renderer, std::string_view, std::string_view status) {
        arrival(renderer, destination, status);
    };
}
} // namespace dangerous_cavern
