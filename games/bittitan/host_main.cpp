#include "basin.hpp"
#include "birch/net_tick_pacer.hpp"

#include <windows.h>

#include <array>
#include <charconv>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
using bittitan::BasinHost;

// Only the relay's temporary number crosses the diagnostic pipe. Never print
// a player name, account, invite, session proof or the contents of a packet.
void report_peer(const birch::net::ConnectionObservation &event,
                 const bittitan::SquadMember *slot, std::uint32_t receivedSequence) {
    using namespace birch::net;
    const auto reason = [&]() -> std::string_view {
        switch (event.event) {
        case ConnectionEvent::admitted:
            return "admitted";
        case ConnectionEvent::resumed:
            return "resumed";
        case ConnectionEvent::join_rejected:
            return "join_rejected";
        case ConnectionEvent::resume_rejected:
            return "resume_rejected";
        case ConnectionEvent::closed:
            break;
        }
        switch (event.close) {
        case ConnectionClose::eof:
            return "eof";
        case ConnectionClose::read:
            return "read_error";
        case ConnectionClose::write:
            return "write_error";
        case ConnectionClose::protocol:
            return "protocol";
        case ConnectionClose::timeout:
            return "handshake_timeout";
        case ConnectionClose::replaced:
            return "replaced";
        default:
            return "unknown";
        }
    }();
    const auto deployment = slot ? 1 + static_cast<int>(slot->player.chassis) : 0;
    const bool flying =
        slot && bittitan::is_aircraft(slot->player.chassis) && !slot->player.flight.grounded;
    std::cout << "RUNTIME peer " << event.number << ' ' << reason << ' '
              << unsigned(event.rejection) << ' ' << deployment << ' ' << flying << ' '
              << receivedSequence << ' ' << event.queuedBytes << ' '
              << event.backpressureDrops << std::endl;
}

void issue(BasinHost &host, std::string_view line) {
    if (line.starts_with("ISSUE ")) {
        line.remove_prefix(6);
        const auto space = line.find(' ');
        if (space > 0 && space <= 20 && line.front() != '0') {
            std::uint64_t account{};
            const auto end = line.data() + space;
            const auto parsed = std::from_chars(line.data(), end, account);
            if (parsed.ec == std::errc{} && parsed.ptr == end) {
                if (auto token = host.issue_ticket(account, line.substr(space + 1))) {
                    std::cout << "TICKET " << std::hex << *token << std::dec << std::endl;
                    return;
                }
            }
        }
    }
    std::cout << "ERROR" << std::endl;
}

// Poll anonymous pipes without ever waiting for a partially written request.
// An orphaned child exits as soon as its parent's input pipe closes.
int serve(bool runtime, bittitan::HarborTime time, bool domination, bool eden, bool playlist) {
    const auto input = GetStdHandle(STD_INPUT_HANDLE);
    if (GetFileType(input) != FILE_TYPE_PIPE ||
        GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) != FILE_TYPE_PIPE)
        throw std::runtime_error("Start the server with bittitan_accounts.exe server.");
    BasinHost host(time, runtime ? report_peer : nullptr, domination,
                   eden ? std::optional{bittitan::DominationMatch::Map::eden} : std::nullopt,
                   playlist);
    std::cout << "READY " << host.port() << std::endl;
    birch::net::HostTickPacer clock(120);
    std::string line;
    std::size_t online{};
    for (std::uint64_t tick = 1; std::cout; ++tick) {
        clock.wait();
        DWORD available{};
        if (!PeekNamedPipe(input, nullptr, 0, nullptr, &available, nullptr))
            return 1;
        if (available) {
            std::array<char, 128> buffer{};
            DWORD received{};
            if (!ReadFile(input, buffer.data(),
                          std::min(available, static_cast<DWORD>(buffer.size())), &received,
                          nullptr) ||
                !received)
                return 1;
            for (char c : std::string_view(buffer.data(), received)) {
                if (c == '\n') {
                    if (!line.empty() && line.back() == '\r')
                        line.pop_back();
                    if (line == "STOP") {
                        std::cout << "STOPPED" << std::endl;
                        return 0;
                    }
                    issue(host, line);
                    line.clear();
                } else if (line.size() < 512) {
                    line += c;
                } else {
                    return 1;
                }
            }
        }
        host.pump();
        if (online != host.online()) {
            online = host.online();
            std::cout << "ONLINE " << online << std::endl;
        }
        if (tick % 7200 == 0 || (runtime && tick % 120 == 0)) {
            const auto stats = host.metrics();
            const auto sample = std::to_string(tick) + " " +
                                std::to_string(static_cast<std::uint64_t>(stats.p95TickMicros)) +
                                " " +
                                std::to_string(static_cast<std::uint64_t>(stats.p99TickMicros)) +
                                " " + std::to_string(stats.oldestQueueAgeTicks);
            if (tick % 7200 == 0)
                std::cout << "METRICS " << sample << std::endl;
            if (runtime)
                // Only the four common timing counters apply to City Roam.
                std::cout << "RUNTIME " << sample << " 0 0 0 0 0 0 0 0 0 0 0 0" << std::endl;
        }
    }
    return 1;
}
} // namespace

int main(int argc, char **argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--turn-check") {
            BasinHost::check_turns();
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--eden-check") {
            bittitan::check_eden();
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--transport-check") {
            bittitan::check_transports();
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--pilot-check") {
            bittitan::Arena arena(bittitan::Arena::Layout::downtownHost);
            bittitan::check_pilot_timing(arena);
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--domination-check") {
            // Release the 24-client fixture before building the New Eden rooms.
            bittitan::check_domination();
            bittitan::check_eden();
            std::cout << "PASS Domination" << std::endl;
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--version") {
            std::cout << BITTITAN_VERSION << '\n';
            return 0;
        }
        if (argc >= 2 && std::string_view(argv[1]) == "--account-pipe") {
            bool runtime = false, domination = false, eden = false, playlist = false;
            auto time = bittitan::HarborTime::day;
            for (int i = 2; i < argc; ++i) {
                std::string_view option = argv[i];
                if (option == "--new-eden")
                    eden = true;
                else if (option == "--eden-playlist")
                    playlist = domination = true;
                else if (option == "--domination")
                    domination = true;
                else if (option == "--runtime-stats")
                    runtime = true;
                else if (option == "--time" && i + 1 < argc)
                    time = bittitan::parse_harbor_time(argv[++i]);
                else
                    return 2;
            }
            return serve(runtime, time, domination, eden, playlist);
        }
        std::cerr << "Start the server with bittitan_accounts.exe server.\n";
        return 2;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
