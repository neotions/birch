#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace birch::identity {

// Cosmetic/account identity returned by a modular outside-engine IdentityProvider.
// Display names never grant authority inside Birch's simulation; authoritative
// session control is always bound by the host's SessionScheduler.
struct AuthenticatedIdentity {
    std::string provider{};    // e.g. "guest", "discord"
    std::string subjectId{};   // Provider-scoped stable subject ID
    std::string displayName{}; // Cosmetic player-facing label
    bool verified{false};      // True only when backed by a verified OAuth/OIDC flow
};

// Opaque join reference that can be shared manually or delivered through an
// optional invite adapter (such as Discord game invites) without making the
// provider a source of trusted game state.
struct OpaqueInviteRef {
    std::string host{"127.0.0.1"};
    std::uint16_t port{0};
    std::uint64_t inviteToken{0};
};

[[nodiscard]] std::string encode_opaque_invite(const OpaqueInviteRef &ref);
[[nodiscard]] std::optional<OpaqueInviteRef> decode_opaque_invite(std::string_view encoded);

class IdentityProvider {
  public:
    virtual ~IdentityProvider() = default;
    [[nodiscard]] virtual std::string_view provider_name() const noexcept = 0;
    [[nodiscard]] virtual bool configured() const noexcept = 0;
    [[nodiscard]] virtual std::optional<AuthenticatedIdentity> current_identity() const = 0;
    virtual void sign_out() = 0;
};

// Zero-configuration local guest identity provider (always available offline/LAN).
class GuestIdentityProvider final : public IdentityProvider {
  public:
    explicit GuestIdentityProvider(std::string displayName = "Guest", std::uint64_t sessionNonce = 1)
        : identity_(AuthenticatedIdentity{"guest", "guest-" + std::to_string(sessionNonce), std::move(displayName),
                                          false}) {}

    [[nodiscard]] std::string_view provider_name() const noexcept override { return "guest"; }
    [[nodiscard]] bool configured() const noexcept override { return true; }
    [[nodiscard]] std::optional<AuthenticatedIdentity> current_identity() const override { return identity_; }
    void sign_out() override { identity_.reset(); }

    void set_display_name(std::string name) {
        if (!identity_)
            identity_ = AuthenticatedIdentity{"guest", "guest-1", std::move(name), false};
        else
            identity_->displayName = std::move(name);
    }

  private:
    std::optional<AuthenticatedIdentity> identity_{};
};

} // namespace birch::identity
