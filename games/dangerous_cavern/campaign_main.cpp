#include "campaign_host.hpp"
#include "../shared/identity/identity_provider.hpp"
#include "birch/path.hpp"
#include "birch/weather.hpp"

#include <windows.h>

#include <charconv>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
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
    std::wstring executable(32768, L'\0');
    const auto length = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
    if (!length || length >= executable.size())
        throw std::runtime_error("Could not locate the campaign host executable");
    executable.resize(length);
    return std::filesystem::path{executable}.parent_path();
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

} // namespace

int main(int argc, char **argv) {
    try {
        std::uint16_t port{};
        std::uint64_t ticks{};
        for (int i = 1; i < argc; ++i) {
            const std::string_view arg = argv[i];
            if (arg == "--help" && argc == 2) {
                std::cout << "dangerous_cavern_host [--port PORT] [--ticks COUNT]\n";
                return 0;
            }
            if (arg == "--port" && i + 1 < argc)
                port = read_number<std::uint16_t>(argv[++i]);
            else if (arg == "--ticks" && i + 1 < argc)
                ticks = read_number<std::uint64_t>(argv[++i]);
            else
                throw std::invalid_argument("Usage: dangerous_cavern_host [--port PORT] [--ticks COUNT]");
        }
        const auto directory = executable_directory();
        dangerous_cavern::campaign::LocalHost host(directory / "world-packs", asset_root(directory));
        const auto deadline = Clock::now() + std::chrono::seconds(30);
        while (!host.ready() && Clock::now() < deadline) {
            host.pump_loading();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (!host.ready())
            throw std::runtime_error("Birch Brook and the Descent could not load");
        if (!host.listen(port))
            throw std::runtime_error("Could not open the loopback listener");
        const auto invite = host.issue_invite();
        const auto uri = birch::identity::encode_opaque_invite({"127.0.0.1", host.port(), invite.token});
        std::cout << "Dangerous Cavern campaign host listening=127.0.0.1:" << host.port()
                  << " invite=" << uri << std::endl;
        constexpr auto period = std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<double>{1.0 / birch::kWorldTicksPerSecond});
        auto next = Clock::now();
        for (std::uint64_t tick = 0; !ticks || tick < ticks; ++tick) {
            host.step();
            next += period;
            const auto now = Clock::now();
            if (now > next + period * 4)
                next = now;
            std::this_thread::sleep_until(next);
        }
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
