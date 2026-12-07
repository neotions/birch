#include "alpha_console.hpp"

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

} // namespace birch::app
