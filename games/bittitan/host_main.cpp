#include "basin.hpp"
#include "../shared/identity/player_name.hpp"
#ifdef __linux__
#include "pilot_advisor.hpp"
#endif
#include "birch/net_tick_pacer.hpp"

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdlib>
#include <random>
#include <sstream>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
using bittitan::BasinHost;

#ifdef _WIN32
constexpr auto launchHint = "Start the server with bittitan_accounts.exe server.";
#else
constexpr auto launchHint = "Start the server with ./bittitan_accounts server.";

bool nonblocking_pipe(int fd) {
    struct stat info{};
    if (fstat(fd, &info) != 0 || !S_ISFIFO(info.st_mode))
        return false;
    const int flags = fcntl(fd, F_GETFL);
    return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}
#endif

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
    constexpr std::string_view query = "NAME_IN_USE ";
    if (line.starts_with(query) && birch::identity::valid_player_name(line.substr(query.size()))) {
        std::cout << (host.name_in_use(line.substr(query.size())) ? "IN_USE" : "FREE") << std::endl;
        return;
    }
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

// One aggregate record per input source and round. Keep diagnostics off
// the account protocol. No positions, player identifiers or replay inputs.
void report_pilots(const bittitan::Game &world) {
    const auto &m = world.match();
    for (int source : {0, 1}) {
        const auto &v = world.pilot_metrics()[source];
        std::ostringstream row;
        row << "PILOTS1 " << int(m.map) << ' ' << m.deathmatch << ' ' << source << ' '
            << bittitan::pilotProfile.burstTicks << ' ' << v.ticks << ' ' << v.moving << ' '
            << v.sprint << ' ' << v.strafe << ' ' << v.slide << ' ' << v.grapple << ' ' << v.firing;
        for (int count : v.holds)
            row << ' ' << count;
        std::cerr << row.str() + "\n";
    }
}

// Poll anonymous pipes without ever waiting for a partially written request.
// An orphaned child exits as soon as its parent's input pipe closes.
int serve(bool runtime, std::optional<bittitan::DominationMatch::Map> map, bool playlist,
          bool assaultRoom) {
#ifdef _WIN32
    const auto input = GetStdHandle(STD_INPUT_HANDLE);
    if (GetFileType(input) != FILE_TYPE_PIPE ||
        GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) != FILE_TYPE_PIPE)
#else
    if (std::signal(SIGPIPE, SIG_IGN) == SIG_ERR || !nonblocking_pipe(STDIN_FILENO) ||
        !nonblocking_pipe(STDOUT_FILENO))
#endif
        throw std::runtime_error(launchHint);
    auto observer = runtime ? report_peer : nullptr;
    auto room = assaultRoom ? std::make_unique<BasinHost>(BasinHost::AssaultRoom{}, observer)
                            : std::make_unique<BasinHost>(bittitan::HarborTime::day, observer, true,
                                                          map, playlist);
    auto &host = *room;
    // Bind reward sequences to the room process, independent of the Go pipe reader.
    std::random_device random;
    std::uniform_int_distribution<unsigned> hexDigit(0, 15);
    std::string instance(32, '0');
    for (char &digit : instance)
        digit = "0123456789abcdef"[hexDigit(random)];
    std::cout << "READY " << host.port() << "\nINSTANCE " << instance << std::endl;
    std::uint64_t sequence{};
    host.onReward = [&](std::uint64_t account, unsigned round, int gun, int kind) {
        std::cout << "REWARD " << account << ' ' << round << ' ' << ++sequence << ' ' << gun
                  << ' ' << kind << '\n';
    };
    birch::net::HostTickPacer clock(120);
    std::string line;
    std::size_t online{};
#ifdef _WIN32
    wchar_t metrics[2]{};
    const bool measure = GetEnvironmentVariableW(L"BITTITAN_PILOT_METRICS", metrics, 2) == 1 &&
                         metrics[0] == L'1';
#else
    const auto *metrics = std::getenv("BITTITAN_PILOT_METRICS");
    const bool measure = metrics && std::string_view(metrics) == "1";
#endif
    bool reported = false;
#ifdef __linux__
    bittitan::PilotAdvisor advisor;
#endif
    for (std::uint64_t tick = 1; std::cout; ++tick) {
        clock.wait();
        std::array<char, 128> buffer{};
#ifdef _WIN32
        DWORD available{};
        if (!PeekNamedPipe(input, nullptr, 0, nullptr, &available, nullptr))
            return 1;
        DWORD received{};
        if (available) {
            if (!ReadFile(input, buffer.data(),
                          std::min(available, static_cast<DWORD>(buffer.size())), &received,
                          nullptr) ||
                !received)
                return 1;
        }
#else
        const auto bytes = read(STDIN_FILENO, buffer.data(), buffer.size());
        if (bytes == 0 || (bytes < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR))
            return 1;
        const auto received = bytes > 0 ? static_cast<std::size_t>(bytes) : 0U;
#endif
        if (received) {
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
        const auto before = sequence;
        host.pump();
        if (sequence != before)
            std::cout.flush();
        if (measure) {
            const bool results = host.world().match().results();
            if (results && !reported)
                report_pilots(host.world());
            reported = results;
        }
#ifdef __linux__
        if (!assaultRoom)
            if (const auto advice = advisor.poll(host.world().match(), host.online() > 0))
                host.suggest_objectives(*advice);
#endif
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
                // Only the four common timing counters apply to Bit Titans.
                std::cout << "RUNTIME " << sample << " 0 0 0 0 0 0 0 0 0 0 0 0" << std::endl;
        }
    }
    return 1;
}
} // namespace

int main(int argc, char **argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--assault-network-check") {
            bittitan::check_assault_network();
            return 0;
        }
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
        if (argc == 2 && std::string_view(argv[1]) == "--capacity-check") {
            bittitan::check_domination(true);
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--domination-check") {
            // Release the 32-client fixture before building the New Eden rooms.
            bittitan::check_domination(false);
            bittitan::check_eden();
            std::cout << "PASS Domination" << std::endl;
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--game-id") {
            std::cout << "bittitan\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--version") {
            std::cout << BITTITAN_VERSION << '\n';
            return 0;
        }
        if (argc >= 2 && std::string_view(argv[1]) == "--account-pipe") {
            bool runtime = false, domination = false, playlist = false, assaultRoom = false;
            using Map = bittitan::DominationMatch::Map;
            std::optional<Map> map;
            for (int i = 2; i < argc; ++i) {
                std::string_view option = argv[i];
                if (option == "--featured" && i + 1 < argc) {
                    const std::string_view selected = argv[++i];
                    if (selected == "olympus")
                        map = Map::olympus;
                    else if (selected == "downtown")
                        map = Map::downtown;
                    else if (selected == "eden")
                        map = Map::eden;
                    else if (selected == "fissure")
                        map = Map::fissure;
                    else if (selected == "basin")
                        map = Map::mountain;
                    else
                        return 2;
                    playlist = domination = true;
                } else if (option == "--domination")
                    domination = true;
                else if (option == "--assault")
                    assaultRoom = true;
                else if (option == "--runtime-stats")
                    runtime = true;
                else
                    return 2;
            }
            return domination != assaultRoom ? serve(runtime, map, playlist, assaultRoom) : 2;
        }
        std::cerr << launchHint << '\n';
        return 2;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
