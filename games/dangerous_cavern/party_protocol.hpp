#pragma once

#include "campaign_name.hpp"
#include "../shared/identity/party_protocol.hpp"

namespace dangerous_cavern::campaign {
using birch::identity::configuredServer;
using birch::identity::partyPrefix;
using birch::identity::PartyLogin;
using birch::identity::ServerStatus;
namespace party_protocol = birch::identity::party_protocol;
} // namespace dangerous_cavern::campaign
