#pragma once

#ifdef _WIN32

#include "../shared/identity/identity_provider.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef near
#undef far

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace dangerous_cavern {

class LocalCoopHostProcess {
  public:
    ~LocalCoopHostProcess() { cancel_start(); }
    LocalCoopHostProcess() = default;
    LocalCoopHostProcess(const LocalCoopHostProcess &) = delete;
    LocalCoopHostProcess &operator=(const LocalCoopHostProcess &) = delete;

    [[nodiscard]] bool start(std::string &error) {
        std::wstring executable(32768, L'\0');
        const auto length = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
        if (length == 0 || length >= executable.size()) {
            error = "Could not find the Dangerous Cavern executable.";
            return false;
        }
        executable.resize(length);
        auto host = std::filesystem::path(executable);
        host.replace_filename(L"dangerous_cavern_host.exe");
        executable = host.native();
        auto command = L"\"" + executable + L"\"";

        SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        HANDLE read{}, write{};
        if (!CreatePipe(&read, &write, &inherit, 0)) {
            error = "Could not open the local host readiness pipe.";
            return false;
        }
        Handle reader(read, CloseHandle), writer(write, CloseHandle);
        if (!SetHandleInformation(reader.get(), HANDLE_FLAG_INHERIT, 0)) {
            error = "Could not isolate the local host readiness pipe.";
            return false;
        }
        const auto nullInput = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                           &inherit, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (nullInput == INVALID_HANDLE_VALUE) {
            error = "Could not open local host input.";
            return false;
        }
        Handle input(nullInput, CloseHandle);
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = input.get();
        startup.hStdOutput = startup.hStdError = writer.get();
        PROCESS_INFORMATION child{};
        if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                            nullptr, nullptr, &startup, &child)) {
            error = "Could not start dangerous_cavern_host.exe beside the game.";
            return false;
        }
        CloseHandle(child.hThread);
        process_.reset(child.hProcess);
        startupOutput_ = std::move(reader);
        startupText_.clear();
        started_ = Clock::now();
        return true;
    }

    // Both result strings stay empty while the child loads its packed worlds.
    void poll_start(std::string &invite, std::string &error) {
        if (!startupOutput_)
            return;
        DWORD available{};
        if (PeekNamedPipe(startupOutput_.get(), nullptr, 0, nullptr, &available, nullptr) && available != 0) {
            std::array<char, 512> chunk{};
            DWORD count{};
            if (ReadFile(startupOutput_.get(), chunk.data(), std::min(available, static_cast<DWORD>(chunk.size())),
                         &count, nullptr)) {
                startupText_.append(chunk.data(), count);
                const auto start = startupText_.find(" invite=");
                const auto end = start == std::string::npos ? start : startupText_.find_first_of(" \r\n", start + 8);
                if (end != std::string::npos) {
                    auto candidate = startupText_.substr(start + 8, end - start - 8);
                    const auto address = birch::identity::decode_opaque_invite(candidate);
                    if (address && address->host == "127.0.0.1") {
                        invite = std::move(candidate);
                        // A published server outlives this launcher. Only Stop Local Host ends it.
                        startupOutput_.reset();
                        return;
                    }
                    error = "The local host published an invalid invite.";
                }
            }
        }
        if (startupText_.size() > 4096 || Clock::now() - started_ > std::chrono::seconds(40))
            error = "Timed out while preparing the local host.";
        else if (!running())
            error = "The local host exited before either world was ready.";
        if (!error.empty())
            cancel_start();
    }

    [[nodiscard]] bool running() const noexcept {
        return process_ && WaitForSingleObject(process_.get(), 0) == WAIT_TIMEOUT;
    }

    [[nodiscard]] std::uint32_t process_id() const noexcept {
        return process_ ? GetProcessId(process_.get()) : 0U;
    }

    void cancel_start() noexcept {
        if (startupOutput_)
            stop();
    }

    void stop() noexcept {
        if (running()) {
            TerminateProcess(process_.get(), 0);
            WaitForSingleObject(process_.get(), 2000);
        }
        startupOutput_.reset();
        process_.reset();
    }

  private:
    using Clock = std::chrono::steady_clock;
    using Handle = std::unique_ptr<void, decltype(&CloseHandle)>;
    Handle process_{nullptr, CloseHandle};
    Handle startupOutput_{nullptr, CloseHandle};
    Clock::time_point started_{};
    std::string startupText_;
};

} // namespace dangerous_cavern
#endif
