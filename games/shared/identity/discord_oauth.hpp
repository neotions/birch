#pragma once

#include "identity_provider.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace birch::identity {

// RFC 7636 PKCE S256 primitives (self-contained C++20, zero external crypto deps).
[[nodiscard]] std::array<std::uint8_t, 32> sha256_bytes(std::span<const std::uint8_t> data) noexcept;
[[nodiscard]] std::string base64url_encode(std::span<const std::uint8_t> data);
[[nodiscard]] std::string pkce_s256_challenge(std::string_view codeVerifier);
[[nodiscard]] std::string url_encode(std::string_view raw);

struct DiscordOAuthConfig {
    std::string clientId{};
    std::uint16_t redirectPort{0}; // 0 = ephemeral loopback port on 127.0.0.1
    std::string scope{"identify"};

    [[nodiscard]] bool valid() const noexcept { return !clientId.empty(); }
    [[nodiscard]] static DiscordOAuthConfig from_env();
};

struct DiscordAuthAttempt {
    std::string state{};
    std::string codeVerifier{};
    std::string codeChallenge{};
    std::string redirectUri{};
    std::string authorizeUrl{};
};

struct DiscordCallbackResult {
    bool ok{false};
    std::string authorizationCode{};
    std::string error{};
};

// Modular outside-engine Discord OAuth2 Authorization Code + S256 PKCE loopback
// adapter following RFC 8252 (OAuth 2.0 for Native Apps). Never linked into engine/.
class DiscordOAuthProvider final : public IdentityProvider {
  public:
    explicit DiscordOAuthProvider(DiscordOAuthConfig config = DiscordOAuthConfig::from_env());

    [[nodiscard]] std::string_view provider_name() const noexcept override { return "discord"; }
    [[nodiscard]] bool configured() const noexcept override { return config_.valid(); }
    [[nodiscard]] std::optional<AuthenticatedIdentity> current_identity() const override { return identity_; }
    void sign_out() override { identity_.reset(); }

    // Begin an RFC 8252 native-app system-browser S256 PKCE login flow.
    [[nodiscard]] std::optional<DiscordAuthAttempt> begin_authorization(std::uint16_t boundLoopbackPort,
                                                                        std::string_view entropySeed = {}) const;

    // Validate the HTTP request line received on 127.0.0.1:<port>/callback.
    [[nodiscard]] static DiscordCallbackResult parse_loopback_callback(std::string_view httpRequest,
                                                                       std::string_view expectedState);

    // Record a verified identity returned by the token/userinfo exchange or trusted ticket broker.
    bool complete_verified_identity(std::string discordUserId, std::string displayName);

  private:
    DiscordOAuthConfig config_{};
    std::optional<AuthenticatedIdentity> identity_{};
};

} // namespace birch::identity
