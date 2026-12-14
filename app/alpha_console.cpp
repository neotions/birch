#include "alpha_console.hpp"
#include "playtest_diagnostics.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

#include <windows.h>
#include <shellapi.h>
#include <conio.h>

#include <array>
#include <bit>
#include <cwchar>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

namespace birch::app {
namespace {
using Handle = std::unique_ptr<void, decltype(&CloseHandle)>;
constexpr std::size_t logLimit = 128 * 1024;
constexpr std::string_view alphaSwitch = "--diagnostic-console";

[[noreturn]] void windows_error(const char *action) {
    const auto code = GetLastError();
    throw std::runtime_error(std::string(action) + " (Windows error " + std::to_string(code) + ")");
}

std::wstring quoted_argument(std::wstring_view argument) {
    // Match the Windows CRT's backslash and double-quote parsing.
    std::wstring quoted{L'"'};
    std::size_t slashes = 0;
    for (const auto character : argument) {
        if (character == L'\\') {
            ++slashes;
            continue;
        }
        quoted.append(character == L'"' ? 2 * slashes + 1 : slashes, L'\\');
        slashes = 0;
        quoted += character;
    }
    quoted.append(2 * slashes, L'\\');
    quoted += L'"';
    return quoted;
}

DWORD supervise(bool explicitConsole, std::string &log) {
    std::wstring image(32768, L'\0');
    const auto length = GetModuleFileNameW(nullptr, image.data(), static_cast<DWORD>(image.size()));
    if (length == 0 || length >= image.size())
        windows_error("Could not resolve the Birch executable");
    image.resize(length);
    auto command = quoted_argument(image);
    if (explicitConsole) {
        int count = 0;
        const std::unique_ptr<wchar_t *, decltype(&LocalFree)> args(
            CommandLineToArgvW(GetCommandLineW(), &count), LocalFree);
        if (!args)
            windows_error("Could not read the Birch arguments");
        for (int index = 2; index < count; ++index)
            command += L" " + quoted_argument(args.get()[index]);
    }

    SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE inputPipe{}, outputPipe{};
    if (!CreatePipe(&inputPipe, &outputPipe, &inherit, 0))
        windows_error("Could not open the Birch diagnostics pipe");
    const Handle read(inputPipe, CloseHandle);
    Handle write(outputPipe, CloseHandle);
    if (!SetHandleInformation(read.get(), HANDLE_FLAG_INHERIT, 0))
        windows_error("Could not isolate the Birch diagnostics reader");
    const auto nullInput = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                       &inherit, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (nullInput == INVALID_HANDLE_VALUE)
        windows_error("Could not open Birch input");
    const Handle input(nullInput, CloseHandle);

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = input.get();
    startup.hStdOutput = startup.hStdError = write.get();
    PROCESS_INFORMATION child{};
    // Keep native Windows crash status available even if the child cannot log.
    const auto previousMode = SetErrorMode(GetErrorMode() | SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    const auto started = CreateProcessW(image.c_str(), command.data(), nullptr, nullptr, TRUE, 0,
                                        nullptr, nullptr, &startup, &child);
    const auto startError = GetLastError();
    SetErrorMode(previousMode);
    if (!started) {
        SetLastError(startError);
        windows_error("Could not start Birch");
    }
    const Handle process(child.hProcess, CloseHandle);
    CloseHandle(child.hThread);
    write.reset(); // Only the child owns a writer now.
    std::array<char, 4096> buffer{};
    DWORD bytes = 0;
    while (ReadFile(read.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &bytes, nullptr) &&
           bytes > 0) {
        std::cout.write(buffer.data(), bytes).flush();
        log.append(buffer.data(), bytes);
        if (log.size() > logLimit)
            log.erase(0, log.size() - logLimit);
    }
    if (WaitForSingleObject(process.get(), INFINITE) != WAIT_OBJECT_0)
        windows_error("Could not wait for Birch");
    DWORD status = 1;
    if (!GetExitCodeProcess(process.get(), &status))
        windows_error("Could not read the Birch exit status");
    return status;
}

bool copy_diagnostics(const std::string &log) {
    const int inputSize = static_cast<int>(log.size() + 1);
    const int size = MultiByteToWideChar(CP_UTF8, 0, log.c_str(), inputSize, nullptr, 0);
    if (size == 0)
        return false;
    auto memory = GlobalAlloc(GMEM_MOVEABLE, static_cast<SIZE_T>(size) * sizeof(wchar_t));
    if (!memory)
        return false;
    const auto data = static_cast<wchar_t *>(GlobalLock(memory));
    if (!data) {
        GlobalFree(memory);
        return false;
    }
    const auto converted = MultiByteToWideChar(CP_UTF8, 0, log.c_str(), inputSize, data, size);
    GlobalUnlock(memory);
    const auto owner = CreateWindowExW(0, L"STATIC", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE,
                                       nullptr, GetModuleHandleW(nullptr), nullptr);
    bool copied = false;
    if (converted && owner && OpenClipboard(owner)) {
        copied = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory);
        CloseClipboard();
    }
    if (owner)
        DestroyWindow(owner);
    if (!copied)
        GlobalFree(memory);
    return copied;
}
} // namespace

std::optional<int> alpha_console(int argc, char *argv[]) {
    const bool explicitConsole = argc >= 2 && std::string_view(argv[1]) == alphaSwitch;
    if (argc != 1 && !explicitConsole)
        return std::nullopt;
    DWORD processId{}, inputMode{}, outputMode{};
    const bool dedicated = GetConsoleProcessList(&processId, 1) == 1;
    const bool interactive = GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &inputMode) &&
                             GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &outputMode);
    // Preserve normal CLI behavior in a terminal or when streams are redirected.
    if (!explicitConsole && (!dedicated || !interactive))
        return std::nullopt;
    if (dedicated && interactive) {
        SetConsoleTitleW(L"Birch Alpha Diagnostics");
        SetConsoleOutputCP(CP_UTF8);
    }
    const std::string banner = "Birch " BIRCH_VERSION " diagnostics\n";
    std::cout << banner << std::flush;
    std::string log;
    DWORD status = 1;
    try {
        status = supervise(explicitConsole, log);
    } catch (const std::exception &error) {
        log += std::string("\n") + error.what() + "\n";
        std::cerr << error.what() << '\n';
    }
    if (status != 0) {
        constexpr char digits[] = "0123456789ABCDEF";
        std::string hex(8, '0');
        for (std::size_t i = 0; i < hex.size(); ++i)
            hex[hex.size() - 1 - i] = digits[(status >> (4 * i)) & 0xFU];
        const auto summary = "\nBirch exited with code " + std::to_string(status) + " (0x" + hex + ").\n";
        std::cout << summary << std::flush;
        if (interactive) {
            if (log.size() >= logLimit)
                log.insert(0, "[Only the most recent output is included.]\n");
            log = banner + log + summary;
            std::cout << "Press C to copy diagnostics, or Q or Esc to close.\n" << std::flush;
            for (int key = _getwch(); key != WEOF; key = _getwch()) {
                if (key == 0 || key == 0xE0) {
                    _getwch(); // Ignore the scan code of an extended key.
                    continue;
                }
                if (key == L'q' || key == L'Q' || key == 27)
                    break;
                if (key == L'c' || key == L'C')
                    std::cout << (copy_diagnostics(log) ? "Diagnostics copied.\n"
                                                       : "Clipboard unavailable. Press C to retry.\n")
                              << std::flush;
            }
        }
    }
    static_assert(sizeof(int) == sizeof(DWORD));
    return std::bit_cast<int>(status);
}


namespace diagnostics {
namespace {
// Single writer on the client thread. The supervisor reads only after the
// client process exits. A native fault needn't allocate or do file I/O.
using Tag = std::array<char, 24>;
struct Record {
    Tag mode, room, target;
    std::array<Tag, 10> history;
    unsigned count;
    DWORD exception;
    ULONG_PTR offset;
    DWORD moduleStamp;
};
Record *live{};

bool put(Tag &dest, std::string_view value) noexcept {
    if (value.empty() || value.size() >= dest.size() ||
        value.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != value.npos)
        return false;
    if (std::string_view(dest.data()) == value) return false;
    dest.fill(0);
    std::copy(value.begin(), value.end(), dest.begin());
    return true;
}

LONG WINAPI fault(EXCEPTION_POINTERS *info) {
    if (live && info && info->ExceptionRecord) {
        const auto &record = *info->ExceptionRecord;
        live->exception = record.ExceptionCode;
        MEMORY_BASIC_INFORMATION region{};
        if (VirtualQuery(record.ExceptionAddress, &region, sizeof region) && region.Type == MEM_IMAGE) {
            live->offset = reinterpret_cast<ULONG_PTR>(record.ExceptionAddress) -
                           reinterpret_cast<ULONG_PTR>(region.AllocationBase);
            if (region.AllocationBase == GetModuleHandleW(nullptr))
                live->moduleStamp = 1;
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

std::string report(const Product &product, const Record &data, DWORD status) {
    const auto base = reinterpret_cast<const BYTE *>(GetModuleHandleW(nullptr));
    const auto header = reinterpret_cast<const IMAGE_NT_HEADERS *>(
        base + reinterpret_cast<const IMAGE_DOS_HEADER *>(base)->e_lfanew);
    SYSTEMTIME utc{};
    GetSystemTime(&utc);
    char date[40]{};
    std::snprintf(date, sizeof date, "%04d-%02d-%02dT%02d:%02d:%02dZ",
                  utc.wYear, utc.wMonth, utc.wDay, utc.wHour, utc.wMinute, utc.wSecond);
    std::ostringstream out;
    out << "product=" << product.name << "\nversion=" << product.version
        << "\nbirch=" BIRCH_VERSION "\npacks=" << product.packs
        << "\nutc=" << date << "\nbuild=" << std::hex << header->FileHeader.TimeDateStamp
        << "\nexit=" << status << "\nexception=" << data.exception
        << "\nmodule=" << (data.moduleStamp ? "client" : "unknown")
        << "\noffset=" << data.offset;
    auto read = [](const Tag &tag) {
        const std::string_view text(tag.data(), std::find(tag.begin(), tag.end(), '\0') - tag.begin());
        Tag check{};
        return put(check, text) ? text : std::string_view{"none"};
    };
    out << "\nmode=" << read(data.mode) << "\nroom=" << read(data.room)
        << "\nfocus=" << read(data.target) << "\nevents=";
    const auto n = std::min<std::size_t>(data.count, data.history.size());
    for (std::size_t i = 0; i < n; ++i)
        out << (i ? "," : "") << read(data.history[(data.count - n + i) % data.history.size()]);
    return out.str() + "\n";
}

using Path = std::filesystem::path;
Path folder(const Product &product) {
    std::array<wchar_t, 32768> path{};
    const auto size = GetEnvironmentVariableW(L"LOCALAPPDATA", path.data(), static_cast<DWORD>(path.size()));
    if (!size || size >= path.size()) return {};
    return Path(path.data()) / "Birch" / "Diagnostics" / product.name;
}

void review(const Path &dir, const Product &product) {
    std::error_code error;
    const auto pending = dir / "pending.txt";
    const auto bytes = std::filesystem::file_size(pending, error);
    if (error || !bytes || bytes > 1024) return;
    std::string text(static_cast<std::size_t>(bytes), '\0');
    if (!std::ifstream(pending, std::ios::binary).read(text.data(), static_cast<std::streamsize>(bytes)) ||
        text.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789=,-.:\n") != text.npos)
        return;
    const SDL_MessageBoxButtonData first[]{{0,1,"View report"}, {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT,0,"Continue"}};
    const SDL_MessageBoxData prompt{SDL_MESSAGEBOX_WARNING,nullptr,"Last session",
        "The game closed unexpectedly. A local diagnostic report is available. Nothing was sent.",2,first,nullptr};
    int choice{};
    if (!SDL_ShowMessageBox(&prompt, &choice)) return;
    while (choice == 1) {
        const SDL_MessageBoxButtonData actions[]{
            {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT,0,"Continue"}, {0,2,"Copy"}, {0,3,"Send report"}};
        const SDL_MessageBoxData box{SDL_MESSAGEBOX_INFORMATION,nullptr,"Playtest report",
            text.c_str(),product.send ? 3 : 2,actions,nullptr};
        if (!SDL_ShowMessageBox(&box, &choice) || choice <= 0) break;
        if (choice == 2) {
            const bool copied = copy_diagnostics(text);
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Playtest report",
                                      copied ? "Report copied." : "Clipboard unavailable.", nullptr);
        } else if (choice == 3 && product.send) {
            const auto id = product.send(text);
            const auto message = id.empty() ? std::string{"Delivery failed. The local copy is still available."}
                                            : "Sent. Report ID " + id;
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION,"Playtest report",message.c_str(),nullptr);
            if (!id.empty()) break;
        }
        choice = 1;
    }
    MoveFileExW(pending.c_str(), (dir / "last.txt").c_str(), MOVEFILE_REPLACE_EXISTING);
}

void save(const Path &dir, std::string_view text) {
    std::error_code error;
    std::filesystem::create_directories(dir, error);
    if (error) return;
    const auto temp = dir / ("write-" + std::to_string(GetCurrentProcessId()) + ".tmp");
    std::ofstream file(temp, std::ios::binary | std::ios::trunc);
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    file.close();
    if (file && MoveFileExW(temp.c_str(), (dir / "pending.txt").c_str(),
                           MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return;
    std::filesystem::remove(temp, error);
}

void show_failure(const std::string &text, Product product) {
    // The player may be running under itch, with no console and both streams
    // redirected. Open a fresh console in the still-healthy supervisor.
    FreeConsole();
    if (AllocConsole()) {
        SetConsoleTitleW(L"Birch playtest - unexpected exit");
        if (const auto window = GetConsoleWindow()) {
            ShowWindow(window, SW_SHOW);
            SetForegroundWindow(window);
        }
        const auto console = [](const wchar_t *device) {
            return CreateFileW(device, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, 0, nullptr);
        };
        const auto in = console(L"CONIN$"), out = console(L"CONOUT$");
        const Handle input(in == INVALID_HANDLE_VALUE ? nullptr : in, CloseHandle);
        const Handle output(out == INVALID_HANDLE_VALUE ? nullptr : out, CloseHandle);
        if (input && output) {
            const auto print = [out](std::string_view message) {
                DWORD written{};
                return WriteConsoleA(out, message.data(), static_cast<DWORD>(message.size()), &written, nullptr);
            };
            print("\n  The game closed unexpectedly.\n\n");
            if (text.find("gpu-budget") != text.npos)
                print("  Nearby terrain exceeded the graphics cache budget.\n\n");
            print(text);
            if (product.send) print("\nPress S to send the report shown above.");
            if (print("\nPress C to copy this report, or Q or Esc to close.\n")) {
                INPUT_RECORD record{};
                DWORD read{};
                while (ReadConsoleInputW(in, &record, 1, &read) && read) {
                    if (record.EventType != KEY_EVENT || !record.Event.KeyEvent.bKeyDown) continue;
                    const auto key = record.Event.KeyEvent.wVirtualKeyCode;
                    if (key == 'Q' || key == VK_ESCAPE) return;
                    if (key == 'C')
                        print(copy_diagnostics(text) ? "Copied. Press Q to close.\n" :
                                                       "Clipboard unavailable. Press C to retry.\n");
                    if (key == 'S' && product.send) {
                        const auto id = product.send(text);
                        if (id.empty()) print("Delivery failed. Press C to copy instead.\n");
                        else {
                            print("Sent. Report ID " + id + "\n");
                            product.send = nullptr;
                        }
                    }
                }
            }
        }
    }
    MessageBoxA(nullptr, text.c_str(), "Birch playtest - unexpected exit (Ctrl+C to copy)",
                MB_ICONERROR | MB_OK | MB_SETFOREGROUND);
}

std::wstring channel(DWORD parent) {
    return L"Local\\BirchPlaytest-" + std::to_wstring(parent);
}
} // namespace

void event(std::string_view tag) noexcept {
    if (!live) return;
    auto &record = *live;
    Tag next{};
    if (put(next, tag)) {
        record.history[record.count % record.history.size()] = next;
        ++record.count;
    }
}

void location(std::string_view mode, std::string_view room, std::string_view target) noexcept {
    if (!live) return;
    put(live->mode, mode);
    if (put(live->room, room)) event(room);
    if (put(live->target, target) && target != "none") event(target);
}

std::optional<int> launch(int &argc, char **&argv, Product product) {
    if (argc >= 3 && std::string_view(argv[1]) == "--birch-child") {
        const auto parent = std::strtoul(argv[2], nullptr, 10);
        const Handle map(OpenFileMappingW(FILE_MAP_WRITE, FALSE, channel(parent).c_str()), CloseHandle);
        if (!map) return 2;
        // Retain the view until process teardown, including faults in destructors.
        live = static_cast<Record *>(MapViewOfFile(map.get(), FILE_MAP_WRITE, 0, 0, sizeof(Record)));
        if (!live) return 2;
        SetUnhandledExceptionFilter(fault);
        SetErrorMode(GetErrorMode() | SEM_NOGPFAULTERRORBOX);
        event("start");
        // SDL frees every entry in its original argv after main returns.
        // Pass a separate pointer array to the client, including the sentinel.
        static std::vector<char *> arguments;
        arguments.assign(1, argv[0]);
        arguments.insert(arguments.end(), argv + 3, argv + argc);
        arguments.push_back(nullptr);
        argv = arguments.data();
        argc -= 2;
        return {};
    }
    const bool scripted = argc > 1 && std::string_view(argv[1]) == "--diagnostic-run";
    if (argc != 1 && !scripted)
        return alpha_console(argc, argv);
    const auto dir = folder(product);
    if (!scripted && !dir.empty()) review(dir, product);
    const auto pid = GetCurrentProcessId();
    const Handle map(CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                        sizeof(Record), channel(pid).c_str()), CloseHandle);
    if (!map || GetLastError() == ERROR_ALREADY_EXISTS) return {};
    const auto unmap = [](Record *p) { UnmapViewOfFile(p); };
    const std::unique_ptr<Record, decltype(unmap)> data(
        static_cast<Record *>(MapViewOfFile(map.get(), FILE_MAP_WRITE, 0, 0, sizeof(Record))), unmap);
    if (!data) return {};
    std::wstring image(32768, L'\0');
    const auto length = GetModuleFileNameW(nullptr, image.data(), static_cast<DWORD>(image.size()));
    if (!length || length >= image.size()) return {};
    image.resize(length);
    auto command = quoted_argument(image) + L" --birch-child " + std::to_wstring(pid);
    if (scripted) {
        int count{};
        const std::unique_ptr<wchar_t *, decltype(&LocalFree)> args(
            CommandLineToArgvW(GetCommandLineW(), &count), LocalFree);
        if (!args) return 2;
        for (int i = 2; i < count; ++i) command += L" " + quoted_argument(args.get()[i]);
    }
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    PROCESS_INFORMATION child{};
    if (!CreateProcessW(image.c_str(), command.data(), nullptr, nullptr, FALSE, 0,
                        nullptr, nullptr, &startup, &child)) {
        if (scripted) return 2;
        return {}; // Diagnostics should never prevent a normal launch.
    }
    CloseHandle(child.hThread);
    const Handle process(child.hProcess, CloseHandle);
    DWORD status{};
    if (WaitForSingleObject(process.get(), INFINITE) != WAIT_OBJECT_0 ||
        !GetExitCodeProcess(process.get(), &status)) return 1;
    if (status && status != 0xC000013AU) {
        const auto text = report(product, *data, status);
        std::cerr << text;
        if (!dir.empty()) save(dir, text);
        if (!scripted) show_failure(text, product);
    }
    return std::bit_cast<int>(status);
}
} // namespace diagnostics

} // namespace birch::app
