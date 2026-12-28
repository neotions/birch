#pragma once

#ifdef _WIN32
#include "party_protocol.hpp"
#include "../shared/identity/account_join.hpp"

namespace dangerous_cavern::campaign {
struct CavernAccounts {
    static constexpr auto gameId = L"dangerous_cavern";
    static constexpr auto helper = L"dangerous_cavern_accounts.exe";
    static constexpr auto version = BIRCH_CAVERN_VERSION;
};
using birch::identity::valid_party_invite;
using AccountProcess = birch::identity::AccountProcess<CavernAccounts>;
using AccountJoin = birch::identity::AccountJoin<CavernAccounts>;
using ServerStatusProbe = birch::identity::ServerStatusProbe<CavernAccounts>;
} // namespace dangerous_cavern::campaign
#endif
