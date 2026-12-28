#include "campaign_host.hpp"
#include "campaign_name.hpp"
#include "../shared/identity/identity_provider.hpp"
#include "birch/net_tick_pacer.hpp"
#include "birch/net_loopback.hpp"
#include "birch/path.hpp"
#include "birch/weather.hpp"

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
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>

namespace {

using Clock = std::chrono::steady_clock;

template <class Int> Int read_number(std::string_view argument) {
    Int value{};
    const auto parsed = std::from_chars(argument.data(), argument.data() + argument.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != argument.data() + argument.size())
        throw std::invalid_argument("Invalid campaign host number");
    return value;
}

std::filesystem::path executable_directory() {
#ifdef _WIN32
    std::wstring executable(32768, L'\0');
    const auto length = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
    if (!length || length >= executable.size())
        throw std::runtime_error("Could not locate the campaign host executable");
    executable.resize(length);
    return std::filesystem::path{executable}.parent_path();
#else
    return std::filesystem::read_symlink("/proc/self/exe").parent_path();
#endif
}

std::filesystem::path asset_root(const std::filesystem::path &directory) {
    std::ifstream marker(directory / "birch-development-root.txt", std::ios::binary);
    if (!marker) return directory;
    std::string line;
    std::getline(marker, line);
    if (!line.empty() && line.back() == '\r')
        line.pop_back();
    const auto source = birch::path_from_utf8(line);
    if (!source.is_absolute())
        throw std::runtime_error("Invalid World development asset root");
    return source;
}

using dangerous_cavern::campaign::LocalHost;

// Only the launcher owns the other ends of these anonymous pipes. They
// carry one request/reply at a time plus host-authored progress events.
class AccountPipe {
  public:
    [[nodiscard]] bool attached() const {
#ifdef _WIN32
        return GetFileType(input_) == FILE_TYPE_PIPE && GetFileType(output_) == FILE_TYPE_PIPE;
#else
        const auto private_pipe = [](int fd) {
            struct stat info{};
            return fstat(fd, &info) == 0 && S_ISFIFO(info.st_mode) &&
                   fcntl(fd, F_SETFL, O_NONBLOCK) == 0;
        };
        // EOF or a closed reader is a protocol event, including after a parent crash.
        return std::signal(SIGPIPE, SIG_IGN) != SIG_ERR &&
               private_pipe(STDIN_FILENO) && private_pipe(STDOUT_FILENO);
#endif
    }

    [[nodiscard]] bool ready(std::uint16_t port) const {
        return write("READY " + std::to_string(port) + "\n");
    }

    [[nodiscard]] bool publish_metrics(const LocalHost &host, bool minute, bool runtimeStats) const {
        const auto metrics = host.metrics();
        const auto p95 = static_cast<std::uint64_t>(metrics.p95TickMicros);
        const auto p99 = static_cast<std::uint64_t>(metrics.p99TickMicros);
        if (minute && !write("METRICS " + std::to_string(metrics.ticksProcessed) + " " +
                             std::to_string(p95) + " " + std::to_string(p99) + " " +
                             std::to_string(metrics.oldestQueueAgeTicks) + "\n"))
            return false;
        if (!runtimeStats) return true;

        // The supervisor consumes only these aggregate numbers. Never forward
        // account, progress or command records to the runtime monitor.
        const auto state = host.runtime_state();
        const std::array<std::uint64_t, 16> fields{
            metrics.ticksProcessed, p95, p99, metrics.oldestQueueAgeTicks,
            state.brook, state.cave, state.generation, state.attempt, state.openings, state.phase, state.complete,
            metrics.commandsAdmitted, metrics.commandsCommitted, metrics.commandsRejected,
            metrics.receiptsReplayed, static_cast<std::uint64_t>(metrics.p99ConfirmMicros)};
        char line[512] = "RUNTIME";
        static_assert(sizeof("RUNTIME") + fields.size() * 21 <= sizeof(line));
        auto *cursor = line + sizeof("RUNTIME") - 1;
        for (const auto value : fields) {
            *cursor++ = ' ';
            cursor = std::to_chars(cursor, cursor + 20, value).ptr;
        }
        *cursor++ = '\n';
        if (write({line, static_cast<std::size_t>(cursor - line)})) return true;
#ifndef _WIN32
        // A non-blocking pipe can reject this entire optional sample. Keep
        // ordinary progress writes strict even if this sample was dropped.
        if (errno == EAGAIN || errno == EWOULDBLOCK) return true;
#endif
        return false;
    }

    [[nodiscard]] bool publish_progress(LocalHost &host) {
        const auto connected = host.connected_peers();
        if (connected != online_) {
            if (!write("ONLINE " + std::to_string(connected) + "\n")) return false;
            online_ = connected;
        }
        for (const auto &event : host.take_progress_events()) {
            char xp[32]{};
            const auto value = std::to_chars(xp, xp + sizeof(xp), event.progress.experience);
            if (value.ec != std::errc{} ||
                !write("SAVE6 " + std::to_string(event.discordId) + " " +
                       std::to_string(event.progress.discipline) + " " + std::string(xp, value.ptr) + " " +
                       std::to_string(event.progress.rewards.coins) + " " +
                       std::to_string(event.progress.rewards.unlocks) + " " +
                       std::to_string(event.progress.rewards.feastUntil) + " " +
                       std::to_string(event.progress.rewards.layout) + " " +
                       std::to_string(event.progress.rewards.skills.bits) + " " +
                       std::to_string(event.progress.rewards.returnUntil) + " " +
                       std::to_string(event.progress.rewards.matterUntil) + " " +
                       (event.progress.place.area ? encode_place(event.progress.place) : "0") + "\n"))
                return false;
        }
        return true;
    }

    // At most one bounded read and one reply per simulation tick. Never
    // wait for the remainder of an incomplete line. Closing stdin ends the
    // child, including when the parent disappears without a clean shutdown.
    [[nodiscard]] bool pump(LocalHost &host) {
        if (cursor_ == count_) {
#ifdef _WIN32
            DWORD available{};
            if (!PeekNamedPipe(input_, nullptr, 0, nullptr, &available, nullptr)) return false;
            if (!available) return true;
            const auto bytes = std::min(available, static_cast<DWORD>(buffer_.size()));
            DWORD received{};
            if (!ReadFile(input_, buffer_.data(), bytes, &received, nullptr) || !received) return false;
            count_ = received;
#else
            const auto received = read(STDIN_FILENO, buffer_.data(), buffer_.size());
            if (received <= 0)
                return received < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR);
            count_ = static_cast<std::size_t>(received);
#endif
            cursor_ = 0;
        }
        while (cursor_ < count_) {
            const char c = buffer_[cursor_++];
            if (c == '\n') {
                if (!line_.empty() && line_.back() == '\r') line_.pop_back();
                if (!overlong_ && line_ == "STOP") {
                    stopping_ = true;
                    return true;
                }
                const auto ok = overlong_ ? write("ERROR\n") : issue(host, line_);
                line_.clear();
                overlong_ = false;
                return ok;
            }
            if (line_.size() < 512) line_.push_back(c);
            else overlong_ = true;
        }
        return true;
    }

    [[nodiscard]] bool stopping() const noexcept { return stopping_; }
    [[nodiscard]] bool finish(LocalHost &host) {
        host.flush_progress();
        return publish_progress(host) && write("STOPPED\n");
    }

  private:
    [[nodiscard]] bool issue(LocalHost &host, std::string_view line) const {
        const bool wandOwner = line.starts_with("WAND ");
        if (wandOwner) line.remove_prefix(5);
        const bool travel = line.starts_with("RESTORE6 ");
        const bool positioned = travel || line.starts_with("RESTORE5 ");
        const bool trades = positioned || line.starts_with("RESTORE4 ");
        const bool restore = trades || line.starts_with("RESTORE ");
        if (!restore && !line.starts_with("ISSUE ")) return write("ERROR\n");
        line.remove_prefix(trades ? 9 : restore ? 8 : 6);
        const auto separator = line.find(' ');
        if (separator == std::string_view::npos || !separator || (separator > 1 && line.front() == '0'))
            return write("ERROR\n");
        auto name = line.substr(separator + 1);
        std::uint64_t id{};
        const auto end = line.data() + separator;
        const auto parsed = std::from_chars(line.data(), end, id);
        if (parsed.ec != std::errc{} || parsed.ptr != end)
            return write("ERROR\n");
        std::optional<dangerous_cavern::campaign::AccountProgress> saved;
        if (restore) {
            if (!id || name.size() < 5 || name[0] < '1' || name[0] > '3' || name[1] != ' ')
                return write("ERROR\n");
            const auto discipline = static_cast<std::uint8_t>(name[0] - '0');
            name.remove_prefix(2);
            const auto space = name.find(' ');
            if (space == name.npos || !space) return write("ERROR\n");
            float xp{};
            const auto number = std::from_chars(name.data(), name.data() + space, xp);
            if (number.ec != std::errc{} || number.ptr != name.data() + space || !std::isfinite(xp))
                return write("ERROR\n");
            saved = dangerous_cavern::campaign::AccountProgress{discipline, xp};
            name.remove_prefix(space + 1);
            const auto take = [&name](auto &field) {
                const auto split = name.find(' ');
                if (split == name.npos || !split) return false;
                const auto value = std::from_chars(name.data(), name.data()+split, field);
                if (value.ec != std::errc{} || value.ptr != name.data()+split) return false;
                name.remove_prefix(split+1);
                return true;
            };
            if (!take(saved->rewards.coins) || !take(saved->rewards.unlocks) ||
                !take(saved->rewards.feastUntil) || !take(saved->rewards.layout) ||
                (trades && !take(saved->rewards.skills.bits)) ||
                (travel && (!take(saved->rewards.returnUntil) || !take(saved->rewards.matterUntil))) ||
                (!travel && saved->rewards.unlocks >= dangerous_cavern::Rewards::strangeMatter) ||
                !saved->rewards.valid()) return write("ERROR\n");
            if (travel && name.starts_with("0 ")) {
                name.remove_prefix(2);
            } else if (positioned) {
                auto place = dangerous_cavern::take_place(name);
                if (!place) return write("ERROR\n");
                saved->place = *place;
            }
        }
        if (!dangerous_cavern::campaign::valid_player_name(name)) return write("ERROR\n");
        const auto ticket = host.issue_account_ticket(id, name, saved, wandOwner);
        if (!ticket) return write("ERROR\n");
        char reply[24] = "TICKET ";
        const auto hex = std::to_chars(reply + 7, reply + 23, ticket->token, 16);
        if (hex.ec != std::errc{}) return write("ERROR\n");
        *hex.ptr = '\n';
        return write({reply, static_cast<std::size_t>(hex.ptr + 1 - reply)});
    }

    // Write directly so Windows CRT newline conversion and stdout
    // buffering cannot alter the private line protocol.
    [[nodiscard]] bool write(std::string_view text) const {
#ifdef _WIN32
        DWORD written{};
        return WriteFile(output_, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) &&
               written == text.size();
#else
        // Records fit in PIPE_BUF. A full pipe fails the private stream
        // instead of blocking the simulation behind a stalled disk writer.
        if (text.size() > 513)
            return false;
        ssize_t written;
        do {
            written = ::write(STDOUT_FILENO, text.data(), text.size());
        } while (written < 0 && errno == EINTR);
        return written == static_cast<ssize_t>(text.size());
#endif
    }

#ifdef _WIN32
    HANDLE input_ = GetStdHandle(STD_INPUT_HANDLE);
    HANDLE output_ = GetStdHandle(STD_OUTPUT_HANDLE);
#endif
    std::array<char, 128> buffer_{};
    std::size_t cursor_{}, count_{};
    std::string line_;
    std::size_t online_{};
    bool overlong_{};
    bool stopping_{};
};

} // namespace

int main(int argc, char **argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--game-id") {
            std::cout << "dangerous_cavern\n";
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--version") {
            std::cout << BIRCH_CAVERN_VERSION << '\n';
            return 0;
        }
        constexpr std::string_view usage =
            "dangerous_cavern_host [--port PORT] [--ticks COUNT] "
            "[--bind LOCAL_IPV4 --advertise FRIEND_FACING_IPV4 [--allow FRIEND_IPV4]]\n"
            "dangerous_cavern_host --account-pipe [--runtime-stats] [--ticks COUNT]";
        std::optional<std::string_view> bindAddress, advertised, allowed;
        std::optional<std::uint16_t> requestedPort;
        bool accountMode = false;
        bool runtimeStats = false;
        std::uint64_t ticks{};
        for (int i = 1; i < argc; ++i) {
            const std::string_view arg = argv[i];
            if (arg == "--help" && argc == 2) {
                std::cout << usage << "\nDefaults to loopback. Direct hosting uses TCP port 38120 unless specified.\n"
                             "Invite and play data travel in plaintext. Use a trusted network or VPN.\n";
                return 0;
            }
            if (arg == "--port" && i + 1 < argc && !requestedPort)
                requestedPort = read_number<std::uint16_t>(argv[++i]);
            else if (arg == "--ticks" && i + 1 < argc)
                ticks = read_number<std::uint64_t>(argv[++i]);
            else if (arg == "--bind" && i + 1 < argc && !bindAddress)
                bindAddress = argv[++i];
            else if (arg == "--advertise" && i + 1 < argc && !advertised)
                advertised = argv[++i];
            else if (arg == "--allow" && i + 1 < argc && !allowed)
                allowed = argv[++i];
            else if (arg == "--account-pipe" && !accountMode)
                accountMode = true;
            else if (arg == "--runtime-stats" && !runtimeStats)
                runtimeStats = true;
            else
                throw std::invalid_argument(std::string{usage});
        }
        AccountPipe pipe;
        if (runtimeStats && !accountMode)
            throw std::invalid_argument("--runtime-stats requires --account-pipe");
        if (accountMode && (requestedPort || bindAddress || advertised || allowed || !pipe.attached()))
            throw std::invalid_argument("Account mode requires private stdin/stdout pipes and automatic loopback binding");
        if (bindAddress.has_value() != advertised.has_value() || (allowed && !bindAddress))
            throw std::invalid_argument("Direct hosting requires both --bind and --advertise");
        const auto local = bindAddress.value_or("127.0.0.1");
        const auto remote = advertised.value_or(local);
        if (!birch::net::valid_ipv4_endpoint(local) || !birch::net::valid_ipv4_endpoint(remote) ||
            (allowed && !birch::net::valid_ipv4_endpoint(*allowed)))
            throw std::invalid_argument("Use numeric IPv4 addresses for --bind, --advertise and --allow");
        if (local.starts_with("127.") != remote.starts_with("127."))
            throw std::invalid_argument("The bind and advertised addresses must agree on loopback use");
        const auto port = requestedPort.value_or(bindAddress ? 38120U : 0U);
        const auto directory = executable_directory();
        using dangerous_cavern::campaign::AdmissionMode;
        LocalHost host(directory / "world-packs", asset_root(directory),
                       accountMode ? AdmissionMode::accountPipe : AdmissionMode::invites);
        const auto deadline = Clock::now() + std::chrono::seconds(30);
        while (!host.ready() && Clock::now() < deadline) {
            host.pump_loading();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (!host.ready())
            throw std::runtime_error("Birch Brook and Knockwater Cave could not load");
        if (!host.listen(port, local, allowed))
            throw std::runtime_error("Could not listen on this local IPv4 address and TCP port");
        if (accountMode) {
            if (!pipe.ready(host.port())) return 1;
        } else {
            const auto invite = host.issue_invite();
            const auto uri = [&](std::string_view address) {
                return birch::identity::encode_opaque_invite({std::string{address}, host.port(), invite.token});
            };
            std::cout << "Dangerous Cavern campaign host listening=" << local << ':' << host.port()
                      << " invite=" << uri(remote) << std::endl;
            if (bindAddress)
                std::cout << "local_invite=" << uri(local)
                          << "\nShare only the first invite with your friend. The connection is unencrypted."
                          << std::endl;
        }
        birch::net::HostTickPacer pacer(static_cast<std::uint32_t>(birch::kWorldTicksPerSecond));
        if (!pacer.high_resolution())
            std::cerr << "Dangerous Cavern campaign host: high-resolution timer unavailable; tick pacing may be uneven\n";
        for (std::uint64_t tick = 0; !ticks || tick < ticks; ++tick) {
            if (accountMode && !pipe.pump(host)) return 0;
            if (accountMode && pipe.stopping()) return pipe.finish(host) ? 0 : 1;
            host.step();
            if (accountMode && !pipe.publish_progress(host)) return 1;
            if (accountMode && (tick + 1) % birch::kWorldTicksPerSecond == 0) {
                const bool minute = (tick + 1) % (60 * birch::kWorldTicksPerSecond) == 0;
                if ((minute || runtimeStats) && !pipe.publish_metrics(host, minute, runtimeStats)) return 1;
            }
            pacer.wait();
        }
        if (accountMode) return 0;
        const auto metrics = host.metrics();
        std::cout << "ticks=" << metrics.ticksProcessed << " connected_peers=" << host.connected_peers()
                  << " p95_tick_us=" << metrics.p95TickMicros << " p99_tick_us=" << metrics.p99TickMicros
                  << " replayed=" << metrics.receiptsReplayed << '\n';
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "Dangerous Cavern campaign host: " << error.what() << '\n';
        return 1;
    }
}
