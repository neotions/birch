#include "games/shared/identity/discord_oauth.hpp"

#include <gtest/gtest.h>

namespace {

using namespace birch::identity;

TEST(BirchIdentity, Rfc7636PkceS256TestVectorMatchesExactly) {
    // Official RFC 7636 Appendix B test vector:
    // code_verifier = "dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk"
    // expected S256 = "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM"
    const auto challenge = pkce_s256_challenge("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk");
    EXPECT_EQ(challenge, "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM");
}

TEST(BirchIdentity, DiscordOAuthBuildsRfc8252LoopbackUrlAndValidatesCallback) {
    DiscordOAuthProvider unconfigured(DiscordOAuthConfig{});
    EXPECT_FALSE(unconfigured.configured());
    EXPECT_FALSE(unconfigured.begin_authorization(51234).has_value());

    DiscordOAuthProvider discord(DiscordOAuthConfig{"123456789012345678", 51234, "identify"});
    EXPECT_TRUE(discord.configured());
    const auto attempt = discord.begin_authorization(51234, "seed-42");
    ASSERT_TRUE(attempt.has_value());
    EXPECT_EQ(attempt->redirectUri, "http://127.0.0.1:51234/callback");
    EXPECT_EQ(attempt->codeChallenge, pkce_s256_challenge(attempt->codeVerifier));
    EXPECT_NE(attempt->authorizeUrl.find("code_challenge_method=S256"), std::string::npos);
    EXPECT_NE(attempt->authorizeUrl.find("client_id=123456789012345678"), std::string::npos);

    // Valid loopback callback accepted.
    const std::string validHttp =
        "GET /callback?code=auth_code_xyz&state=" + attempt->state + " HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
    const auto ok = DiscordOAuthProvider::parse_loopback_callback(validHttp, attempt->state);
    EXPECT_TRUE(ok.ok);
    EXPECT_EQ(ok.authorizationCode, "auth_code_xyz");

    // Mismatched state rejected.
    const auto badState = DiscordOAuthProvider::parse_loopback_callback(
        "GET /callback?code=auth_code_xyz&state=wrong HTTP/1.1\r\n\r\n", attempt->state);
    EXPECT_FALSE(badState.ok);
    EXPECT_EQ(badState.error, "state_mismatch");

    // User cancellation / error param rejected.
    const auto denied = DiscordOAuthProvider::parse_loopback_callback(
        "GET /callback?error=access_denied&state=" + attempt->state + " HTTP/1.1\r\n\r\n", attempt->state);
    EXPECT_FALSE(denied.ok);
    EXPECT_EQ(denied.error, "access_denied");

    ASSERT_TRUE(discord.complete_verified_identity("987654321", "John"));
    const auto id = discord.current_identity();
    ASSERT_TRUE(id.has_value());
    EXPECT_EQ(id->provider, "discord");
    EXPECT_TRUE(id->verified);
    discord.sign_out();
    EXPECT_FALSE(discord.current_identity().has_value());
}

TEST(BirchIdentity, GuestFallbackAndOpaqueInviteRoundTrip) {
    GuestIdentityProvider guest("Scout", 77);
    EXPECT_TRUE(guest.configured());
    const auto id = guest.current_identity();
    ASSERT_TRUE(id.has_value());
    EXPECT_EQ(id->provider, "guest");
    EXPECT_FALSE(id->verified);
    EXPECT_EQ(id->displayName, "Scout");

    const OpaqueInviteRef ref{"127.0.0.1", 49152, 0xCAFEBABE1234ULL};
    const auto encoded = encode_opaque_invite(ref);
    const auto decoded = decode_opaque_invite(encoded);
    ASSERT_TRUE(decoded.has_value());
    EXPECT_EQ(decoded->host, "127.0.0.1");
    EXPECT_EQ(decoded->port, 49152U);
    EXPECT_EQ(decoded->inviteToken, 0xCAFEBABE1234ULL);
    EXPECT_FALSE(decode_opaque_invite("https://evil.example/invite").has_value());
}

} // namespace
