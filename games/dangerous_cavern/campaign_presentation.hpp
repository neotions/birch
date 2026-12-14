#pragma once

#include "../../app/world_host.hpp"

namespace dangerous_cavern {
class Soundtrack;
struct ActivitySink;
}

namespace dangerous_cavern::campaign {

class Client;

struct ClientWindowResult {
    bool closeWindow{};
    std::string error;
};

ClientWindowResult run_campaign_client(const birch::app::HostOptions &, birch::Renderer &,
    const birch::app::WorldPaths &, birch::app::PreferencesStore &, birch::app::WorldGamepad &,
    Client &, const birch::PlayerContent &, birch::AudioMixer *, std::uint64_t &audioSession,
    Soundtrack *soundtrack = nullptr, ActivitySink *activity = nullptr);

std::optional<std::string> verify_campaign_presentation(
    Client &, const birch::app::WorldPaths &, const birch::PlayerContent &);

} // namespace dangerous_cavern::campaign
