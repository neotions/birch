#pragma once

#ifdef _WIN32

#include "party_protocol.hpp"
#include "birch/net_loopback.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef near
#undef far

#include <array>
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

namespace birch::identity {

[[nodiscard]] inline bool valid_party_invite(std::string_view invite) {
    return birch::net::valid_ipv4_endpoint(party_protocol::invite_host(invite));
}

// Each helper has its own pipes and kill-on-close job. The status process
// cannot inherit, read or close a live sign-in process's input.
template <class Game>
class AccountProcess {
  public:
    enum class Command { join, status, clientStatus, feedback, profile, presence };
    [[nodiscard]] static std::filesystem::path helper_path() {
        std::wstring path(32768, L'\0');
        const auto size = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (!size || size >= path.size())
            return {};
        path.resize(size);
        return std::filesystem::path(path).parent_path() / Game::helper;
    }

    AccountProcess() = default;
    AccountProcess(const AccountProcess &) = delete;
    AccountProcess &operator=(const AccountProcess &) = delete;
    ~AccountProcess() { stop(); }

    [[nodiscard]] bool running() const noexcept {
        return process_ && WaitForSingleObject(process_.get(), 0) == WAIT_TIMEOUT;
    }
    [[nodiscard]] bool active() const noexcept { return static_cast<bool>(process_); }

    void finish_input() noexcept { input_.reset(); }

    [[nodiscard]] bool write_request(std::string_view line) {
        DWORD written{};
        return WriteFile(input_.get(), line.data(), static_cast<DWORD>(line.size()), &written, nullptr) &&
               written == line.size();
    }

    // One bounded, nonblocking read per menu frame. A helper can split a line
    // across writes or return multiple lines together.
    [[nodiscard]] std::optional<std::string> read_line(std::string &error) {
        if (pending_.find('\n') == pending_.npos) {
            DWORD available{};
            if (!PeekNamedPipe(output_.get(), nullptr, 0, nullptr, &available, nullptr)) {
                error = "The account helper stopped before connecting.";
                return {};
            }
            if (!available)
                return {};
            std::array<char, 1024> buffer{};
            DWORD count{};
            if (!ReadFile(output_.get(), buffer.data(), std::min(available, static_cast<DWORD>(buffer.size())),
                          &count, nullptr) || !count) {
                error = "Could not read the account helper response.";
                return {};
            }
            pending_.append(buffer.data(), count);
        }
        const auto end = pending_.find('\n');
        if ((end == pending_.npos ? pending_.size() : end) > party_protocol::maxLine) {
            error = "The account helper sent an invalid response.";
            return {};
        }
        if (end == pending_.npos)
            return {};
        auto line = pending_.substr(0, end);
        pending_.erase(0, end + 1);
        if (line.ends_with('\r'))
            line.pop_back();
        return line;
    }

    void stop() noexcept {
        // A tunnel sees EOF before its job is closed. A status query has no
        // input, so leaving the menu never waits for a DNS or network check.
        if (input_) {
            input_.reset();
            if (process_)
                WaitForSingleObject(process_.get(), 150);
        }
        job_.reset();
        process_.reset();
        output_.reset();
        pending_.clear();
    }

    bool launch(Command commandType, bool alternate = false) {
        const auto executable = helper_path();
        if (executable.empty())
            return false;
        const bool status = commandType == Command::status || commandType == Command::clientStatus;
        const auto argument = commandType == Command::join ? L"join" :
                              status ? L"status" : commandType == Command::profile ? L"profile" :
                              commandType == Command::feedback ? L"feedback" : L"presence";
        // The games share a release number. Check the intended helper before
        // it can read credentials, restore a profile or select a server.
        auto command = L"\"" + executable.native() + L"\" --for-game " + Game::gameId + L" ";
        if constexpr (requires { Game::alternateStatus; })
            command += alternate && status ? Game::alternateStatus : argument;
        else
            command += argument;
        if (commandType == Command::clientStatus) {
            command += L' ';
            for (char c : std::string_view{Game::version})
                command += static_cast<wchar_t>(c);
        }

        SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        HANDLE read{}, write{};
        if (!CreatePipe(&read, &write, &inherit, 4096))
            return false;
        Handle childInput(read, CloseHandle);
        input_.reset(write);
        if (!CreatePipe(&read, &write, &inherit, 8192))
            return false;
        output_.reset(read);
        Handle childOutput(write, CloseHandle);
        if (!SetHandleInformation(input_.get(), HANDLE_FLAG_INHERIT, 0) ||
            !SetHandleInformation(output_.get(), HANDLE_FLAG_INHERIT, 0))
            return false;
        const auto sink = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit,
                                      OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (sink == INVALID_HANDLE_VALUE)
            return false;
        Handle childError(sink, CloseHandle);

        // Only the three standard streams are inherited. In particular, the
        // helper must not inherit another session's socket or pipe endpoint.
        SIZE_T bytes{};
        InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
        if (!bytes)
            return false;
        auto storage = std::make_unique<std::byte[]>(bytes);
        auto *list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.get());
        if (!InitializeProcThreadAttributeList(list, 1, 0, &bytes))
            return false;
        std::unique_ptr<std::remove_pointer_t<LPPROC_THREAD_ATTRIBUTE_LIST>, decltype(&DeleteProcThreadAttributeList)>
            attributes(list, DeleteProcThreadAttributeList);
        std::array<HANDLE, 3> handles{childInput.get(), childOutput.get(), childError.get()};
        if (!UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles.data(),
                                       sizeof(handles), nullptr, nullptr))
            return false;
        job_.reset(CreateJobObjectW(nullptr, nullptr));
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!job_ || !SetInformationJobObject(job_.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
            return false;

        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof(startup);
        startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        startup.StartupInfo.hStdInput = childInput.get();
        startup.StartupInfo.hStdOutput = childOutput.get();
        startup.StartupInfo.hStdError = childError.get();
        startup.lpAttributeList = attributes.get();
        PROCESS_INFORMATION child{};
        if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, TRUE,
                            CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT,
                            nullptr, nullptr, &startup.StartupInfo, &child))
            return false;
        if (status)
            input_.reset();
        process_.reset(child.hProcess);
        Handle thread(child.hThread, CloseHandle);
        if (!AssignProcessToJobObject(job_.get(), process_.get()) ||
            ResumeThread(thread.get()) == static_cast<DWORD>(-1)) {
            TerminateProcess(process_.get(), 1);
            return false;
        }
        return true;
    }

  private:
    using Handle = std::unique_ptr<void, decltype(&CloseHandle)>;
    Handle process_{nullptr, CloseHandle}, job_{nullptr, CloseHandle};
    Handle input_{nullptr, CloseHandle}, output_{nullptr, CloseHandle};
    std::string pending_;
};

// The helper owns the TLS connection and its loopback endpoint. Its stdin
// stays open through play and reconnects. Only cancellation closes it.
template <class Game>
class AccountJoin {
    using AccountProcess = birch::identity::AccountProcess<Game>;
  public:
    [[nodiscard]] static std::filesystem::path helper_path() { return AccountProcess::helper_path(); }
    [[nodiscard]] bool running() const noexcept { return process_.running(); }
    [[nodiscard]] bool active() const noexcept { return process_.active(); }

    [[nodiscard]] bool start(PartyLogin login, std::string_view invite, std::string_view name,
                             std::string &error, bool alternate = false,
                             std::string_view expectedOwner = {}) {
        stop();
        const bool validDestination = invite == configuredServer ? login == PartyLogin::discord
                                                                 : valid_party_invite(invite);
        if (login == PartyLogin::none || !validDestination || !valid_player_name(name) ||
            (!expectedOwner.empty() &&
             (invite != configuredServer || !party_protocol::valid_owner(expectedOwner)))) {
            error = "Check the multiplayer server settings and player name.";
            return false;
        }
        if (!process_.launch(AccountProcess::Command::join)) {
            stop();
            error = "Could not start the account helper beside the game.";
            return false;
        }
        login_ = login;
        deadline_ = Clock::now() + std::chrono::seconds(login == PartyLogin::discord ? 180 : 30);
        std::string line = invite == configuredServer ? "discord@" + std::string(Game::version) + " " :
                           login == PartyLogin::discord ? "discord " : "guest ";
        if constexpr (requires { Game::alternateRoom; })
            if (alternate && invite == configuredServer)
                invite = Game::alternateRoom;
        line.append(invite).append(" ").append(name);
        if (!expectedOwner.empty())
            line.append(" ").append(expectedOwner);
        line.append("\n");
        if (!process_.write_request(line)) {
            stop();
            error = "Could not send the multiplayer connection request.";
            return false;
        }
        return true;
    }

    void poll(std::string &url, std::string &ticket, std::string &error) {
        if (Clock::now() >= deadline_) {
            error = "The server connection timed out. Please try joining again.";
            return;
        }
        const auto line = process_.read_line(error);
        if (!line)
            return;
        using party_protocol::Reply;
        switch (party_protocol::reply(*line, login_, opened_)) {
        case Reply::open:
            opened_ = true;
            url = line->substr(5);
            break;
        case Reply::ready:
            ticket = line->substr(6);
            break;
        case Reply::error:
            error = line->substr(6);
            break;
        case Reply::invalid:
            error = "The account helper sent an invalid response.";
            break;
        }
    }

    void stop() noexcept {
        process_.stop();
        opened_ = false;
        login_ = PartyLogin::none;
    }

  private:
    using Clock = std::chrono::steady_clock;
    AccountProcess process_;
    Clock::time_point deadline_{};
    PartyLogin login_{};
    bool opened_{};
};

template <class Game>
class ServerStatusProbe {
    using AccountProcess = birch::identity::AccountProcess<Game>;
  public:
    // Retain the last result during a refresh to avoid flicker. The menu
    // owns this probe and can close it at any time, including during launch.
    [[nodiscard]] const ServerStatus &poll(std::size_t maxPlayers, bool checkVersion = false,
                                           bool alternate = false) {
        const auto now = Clock::now();
        if (!process_.active() && now >= refresh_) {
            refresh_ = now + std::chrono::seconds(12);
            deadline_ = now + std::chrono::seconds(8);
            if (!process_.launch(checkVersion ? AccountProcess::Command::clientStatus
                                              : AccountProcess::Command::status,
                                 alternate)) {
                offline();
                return status_;
            }
        }
        if (process_.active()) {
            std::string error;
            if (const auto line = process_.read_line(error)) {
                std::string_view status = *line;
                std::string_view map;
                if constexpr (requires { Game::read_map(status); })
                    if (!alternate && status.starts_with("ONLINE "))
                        map = Game::read_map(status);
                if constexpr (requires { Game::read_alternate_map(status); })
                    if (alternate && status.starts_with("ONLINE "))
                        map = Game::read_alternate_map(status);
                if (const auto result = party_protocol::parse_status(status, maxPlayers)) {
                    status_ = *result;
                    status_.map = map;
                    process_.stop();
                } else {
                    offline();
                }
            } else if (!error.empty() && checkVersion) {
                process_.stop();
                status_ = {ServerStatus::State::helperMismatch, {}, 0, 0, "legacy"};
            } else if (!error.empty() || now >= deadline_) {
                offline();
            }
        }
        return status_;
    }

  private:
    using Clock = std::chrono::steady_clock;
    AccountProcess process_;
    Clock::time_point refresh_{}, deadline_{};
    ServerStatus status_;

    void offline() {
        process_.stop();
        status_.state = ServerStatus::State::offline;
        status_.players = status_.capacity = 0;
    }
};

} // namespace birch::identity
#endif
