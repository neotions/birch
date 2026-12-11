#include "discord_oauth.hpp"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <iomanip>
#include <random>
#include <sstream>

namespace birch::identity {
namespace {

constexpr std::array<std::uint32_t, 64> kSha256K{
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U,
};

constexpr std::uint32_t rotr32(std::uint32_t x, unsigned n) noexcept { return (x >> n) | (x << (32U - n)); }

std::string random_base64url(std::size_t byteCount, std::string_view deterministicSeed) {
    std::vector<std::uint8_t> bytes(byteCount);
    if (!deterministicSeed.empty()) {
        std::uint64_t state = 0x9E3779B97F4A7C15ULL;
        for (unsigned char c : deterministicSeed)
            state = (state ^ c) * 0xBF58476D1CE4E5B9ULL;
        for (auto &b : bytes) {
            state += 0x9E3779B97F4A7C15ULL;
            std::uint64_t z = (state ^ (state >> 30)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
            b = static_cast<std::uint8_t>((z ^ (z >> 31)) & 0xFFU);
        }
    } else {
        std::random_device rd;
        for (auto &b : bytes)
            b = static_cast<std::uint8_t>(rd() & 0xFFU);
    }
    return base64url_encode(bytes);
}

std::string query_param(std::string_view query, std::string_view key) {
    std::size_t pos = 0;
    while (pos < query.size()) {
        const auto amp = query.find('&', pos);
        const auto pair = query.substr(pos, amp == std::string_view::npos ? query.size() - pos : amp - pos);
        const auto eq = pair.find('=');
        if (eq != std::string_view::npos && pair.substr(0, eq) == key)
            return std::string(pair.substr(eq + 1));
        if (amp == std::string_view::npos)
            break;
        pos = amp + 1;
    }
    return {};
}

} // namespace

std::string encode_opaque_invite(const OpaqueInviteRef &ref) {
    if (ref.host.empty() || ref.port == 0 || ref.inviteToken == 0)
        return {};
    std::ostringstream oss;
    oss << "birch-invite://v1/" << ref.host << ":" << ref.port << "/" << std::hex << ref.inviteToken;
    return oss.str();
}

std::optional<OpaqueInviteRef> decode_opaque_invite(std::string_view encoded) {
    constexpr std::string_view prefix = "birch-invite://v1/";
    if (!encoded.starts_with(prefix))
        return std::nullopt;
    const auto rest = encoded.substr(prefix.size());
    const auto slash = rest.find('/');
    if (slash == std::string_view::npos || slash == 0 || slash + 1 >= rest.size())
        return std::nullopt;
    const auto hostPort = rest.substr(0, slash);
    const auto tokenHex = rest.substr(slash + 1);
    const auto colon = hostPort.rfind(':');
    if (colon == std::string_view::npos || colon == 0 || colon + 1 >= hostPort.size())
        return std::nullopt;
    std::uint16_t port = 0;
    const auto portStr = hostPort.substr(colon + 1);
    const auto pRes = std::from_chars(portStr.data(), portStr.data() + portStr.size(), port);
    if (pRes.ec != std::errc{} || pRes.ptr != portStr.data() + portStr.size() || port == 0)
        return std::nullopt;
    std::uint64_t token = 0;
    const auto tRes = std::from_chars(tokenHex.data(), tokenHex.data() + tokenHex.size(), token, 16);
    if (tRes.ec != std::errc{} || tRes.ptr != tokenHex.data() + tokenHex.size() || token == 0)
        return std::nullopt;
    return OpaqueInviteRef{std::string(hostPort.substr(0, colon)), port, token};
}

std::array<std::uint8_t, 32> sha256_bytes(std::span<const std::uint8_t> data) noexcept {
    std::array<std::uint32_t, 8> h{
        0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
        0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U,
    };

    const std::uint64_t bitLen = static_cast<std::uint64_t>(data.size()) * 8ULL;
    const std::size_t paddedLen = ((data.size() + 9 + 63) / 64) * 64;
    std::vector<std::uint8_t> buf(paddedLen, 0);
    std::copy(data.begin(), data.end(), buf.begin());
    buf[data.size()] = 0x80U;
    for (int i = 0; i < 8; ++i)
        buf[paddedLen - 1 - i] = static_cast<std::uint8_t>((bitLen >> (i * 8)) & 0xFFU);

    for (std::size_t off = 0; off < paddedLen; off += 64) {
        std::array<std::uint32_t, 64> w{};
        for (int i = 0; i < 16; ++i) {
            w[i] = (static_cast<std::uint32_t>(buf[off + i * 4]) << 24) |
                   (static_cast<std::uint32_t>(buf[off + i * 4 + 1]) << 16) |
                   (static_cast<std::uint32_t>(buf[off + i * 4 + 2]) << 8) |
                   static_cast<std::uint32_t>(buf[off + i * 4 + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        auto [a, b, c, d, e, f, g, hh] = h;
        for (int i = 0; i < 64; ++i) {
            const std::uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
            const std::uint32_t ch = (e & f) ^ ((~e) & g);
            const std::uint32_t temp1 = hh + S1 + ch + kSha256K[i] + w[i];
            const std::uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
            const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t temp2 = S0 + maj;
            hh = g;
            g = f;
            f = e;
            e = d + temp1;
            d = c;
            c = b;
            b = a;
            a = temp1 + temp2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
        h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }

    std::array<std::uint8_t, 32> out{};
    for (int i = 0; i < 8; ++i) {
        out[i * 4] = static_cast<std::uint8_t>((h[i] >> 24) & 0xFFU);
        out[i * 4 + 1] = static_cast<std::uint8_t>((h[i] >> 16) & 0xFFU);
        out[i * 4 + 2] = static_cast<std::uint8_t>((h[i] >> 8) & 0xFFU);
        out[i * 4 + 3] = static_cast<std::uint8_t>(h[i] & 0xFFU);
    }
    return out;
}

std::string base64url_encode(std::span<const std::uint8_t> data) {
    static constexpr char kTable[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;
    out.reserve(((data.size() + 2) / 3) * 4);
    for (std::size_t i = 0; i < data.size(); i += 3) {
        const std::uint32_t b0 = data[i];
        const bool has1 = i + 1 < data.size();
        const bool has2 = i + 2 < data.size();
        const std::uint32_t b1 = has1 ? data[i + 1] : 0U;
        const std::uint32_t b2 = has2 ? data[i + 2] : 0U;
        const std::uint32_t triple = (b0 << 16) | (b1 << 8) | b2;
        out.push_back(kTable[(triple >> 18) & 0x3FU]);
        out.push_back(kTable[(triple >> 12) & 0x3FU]);
        if (has1) out.push_back(kTable[(triple >> 6) & 0x3FU]);
        if (has2) out.push_back(kTable[triple & 0x3FU]);
    }
    return out;
}

std::string pkce_s256_challenge(std::string_view codeVerifier) {
    std::vector<std::uint8_t> bytes(codeVerifier.size());
    for (std::size_t i = 0; i < codeVerifier.size(); ++i)
        bytes[i] = static_cast<std::uint8_t>(static_cast<unsigned char>(codeVerifier[i]));
    const auto digest = sha256_bytes(bytes);
    return base64url_encode(digest);
}

std::string url_encode(std::string_view raw) {
    std::ostringstream oss;
    oss << std::uppercase << std::hex;
    for (unsigned char c : raw) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            oss << static_cast<char>(c);
        } else {
            oss << '%' << std::setw(2) << std::setfill('0') << static_cast<int>(c);
        }
    }
    return oss.str();
}

std::optional<std::string> read_env_var(const char *name) {
#ifdef _MSC_VER
    char *value = nullptr;
    std::size_t len = 0;
    if (_dupenv_s(&value, &len, name) != 0 || !value)
        return std::nullopt;
    std::string out(value);
    std::free(value);
    return out.empty() ? std::nullopt : std::optional{std::move(out)};
#else
    if (const char *v = std::getenv(name); v && *v)
        return std::string(v);
    return std::nullopt;
#endif
}

DiscordOAuthConfig DiscordOAuthConfig::from_env() {
    DiscordOAuthConfig cfg;
    if (const auto id = read_env_var("BIRCH_DISCORD_CLIENT_ID"))
        cfg.clientId = *id;
    if (const auto port = read_env_var("BIRCH_DISCORD_REDIRECT_PORT")) {
        std::uint16_t p = 0;
        const std::string_view sv(*port);
        const auto res = std::from_chars(sv.data(), sv.data() + sv.size(), p);
        if (res.ec == std::errc{} && res.ptr == sv.data() + sv.size())
            cfg.redirectPort = p;
    }
    return cfg;
}

DiscordOAuthProvider::DiscordOAuthProvider(DiscordOAuthConfig config) : config_(std::move(config)) {}

std::optional<DiscordAuthAttempt> DiscordOAuthProvider::begin_authorization(std::uint16_t boundLoopbackPort,
                                                                            std::string_view entropySeed) const {
    if (!config_.valid() || boundLoopbackPort == 0)
        return std::nullopt;
    DiscordAuthAttempt attempt;
    attempt.codeVerifier = random_base64url(32, entropySeed.empty() ? std::string_view{} : std::string_view(std::string(entropySeed) + ":v"));
    attempt.state = random_base64url(16, entropySeed.empty() ? std::string_view{} : std::string_view(std::string(entropySeed) + ":s"));
    attempt.codeChallenge = pkce_s256_challenge(attempt.codeVerifier);
    attempt.redirectUri = "http://127.0.0.1:" + std::to_string(boundLoopbackPort) + "/callback";
    attempt.authorizeUrl = "https://discord.com/oauth2/authorize?response_type=code&client_id=" +
                           url_encode(config_.clientId) + "&scope=" + url_encode(config_.scope) +
                           "&redirect_uri=" + url_encode(attempt.redirectUri) +
                           "&state=" + url_encode(attempt.state) +
                           "&code_challenge=" + url_encode(attempt.codeChallenge) +
                           "&code_challenge_method=S256";
    return attempt;
}

DiscordCallbackResult DiscordOAuthProvider::parse_loopback_callback(std::string_view httpRequest,
                                                                    std::string_view expectedState) {
    const auto lineEnd = httpRequest.find("\r\n");
    const auto firstLine = httpRequest.substr(0, lineEnd);
    if (!firstLine.starts_with("GET "))
        return {false, {}, "invalid_method"};
    const auto pathStart = 4U;
    const auto pathEnd = firstLine.find(' ', pathStart);
    if (pathEnd == std::string_view::npos)
        return {false, {}, "malformed_request_line"};
    const auto target = firstLine.substr(pathStart, pathEnd - pathStart);
    const auto qPos = target.find('?');
    if (qPos == std::string_view::npos || target.substr(0, qPos) != "/callback")
        return {false, {}, "unexpected_path"};
    const auto query = target.substr(qPos + 1);
    const auto err = query_param(query, "error");
    if (!err.empty())
        return {false, {}, err};
    const auto state = query_param(query, "state");
    if (state.empty() || state != expectedState)
        return {false, {}, "state_mismatch"};
    const auto code = query_param(query, "code");
    if (code.empty())
        return {false, {}, "missing_code"};
    return {true, code, {}};
}

bool DiscordOAuthProvider::complete_verified_identity(std::string discordUserId, std::string displayName) {
    if (!config_.valid() || discordUserId.empty() || displayName.empty())
        return false;
    identity_ = AuthenticatedIdentity{"discord", std::move(discordUserId), std::move(displayName), true};
    return true;
}

} // namespace birch::identity
