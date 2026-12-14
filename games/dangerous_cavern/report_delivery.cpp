#include "report_delivery.hpp"

#include "../../app/playtest_diagnostics.hpp"

#include <windows.h>
#include <winhttp.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <memory>

namespace dangerous_cavern {
inline const std::wstring &report_host() {
    static const std::wstring host = []() -> std::wstring {
        std::array<wchar_t, 32768> exe{};
        const auto n = GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size()));
        if (!n || n >= exe.size()) return {};
        std::ifstream input(std::filesystem::path(exe.data()).parent_path() / "reports.host");
        std::array<char, 254> line{};
        if (!input.getline(line.data(), static_cast<std::streamsize>(line.size()))) return {};
        const std::string_view name(line.data());
        if (name.empty() || name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-") != name.npos)
            return {};
        return {name.begin(), name.end()};
    }();
    return host;
}

inline std::string send_report(std::string_view body) {
    using Http = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
    if (body.empty() || body.size() > 1024 || report_host().empty()) return {};
    const Http session(WinHttpOpen(L"DangerousCavern/Playtest", WINHTTP_ACCESS_TYPE_NO_PROXY,
                                   nullptr, nullptr, 0), WinHttpCloseHandle);
    if (!session || !WinHttpSetTimeouts(session.get(), 2500, 2500, 2500, 3500)) return {};
    const Http connection(WinHttpConnect(session.get(), report_host().c_str(),
                                         INTERNET_DEFAULT_HTTPS_PORT, 0), WinHttpCloseHandle);
    if (!connection) return {};
    const Http request(WinHttpOpenRequest(connection.get(), L"POST", L"/v1/reports", nullptr, nullptr,
                                          nullptr, WINHTTP_FLAG_SECURE), WinHttpCloseHandle);
    DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    const auto n = static_cast<DWORD>(body.size());
    if (!request || !WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof disabled) ||
        !WinHttpSendRequest(request.get(), L"Content-Type: text/plain\r\n", static_cast<DWORD>(-1),
                            const_cast<char *>(body.data()), n, n, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr)) return {};
    DWORD status{}, size = sizeof status;
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             nullptr, &status, &size, nullptr) || status != 201) return {};
    std::string id(24, '0');
    for (DWORD offset = 0; offset < 24;) {
        DWORD received{};
        if (!WinHttpReadData(request.get(), id.data()+offset, 24-offset, &received) || !received) return {};
        offset += received;
    }
    return id.find_first_not_of("0123456789abcdef") == id.npos ? id : std::string{};
}

birch::app::diagnostics::Sender report_sender() {
    return report_host().empty() ? nullptr : send_report;
}
} // namespace dangerous_cavern
