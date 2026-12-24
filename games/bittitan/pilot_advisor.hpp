#pragma once

#include "game.hpp"
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace bittitan {
// Dedicated Linux host only. One connected, nonblocking datagram socket per
// sample. Closing it discards late replies, including across round changes.
class PilotAdvisor {
    const char *path_ = std::getenv("BITTITAN_PILOT_SOCKET");
    int fd_{-1}, sampled_{-300};
    unsigned round_{};

    void discard() {
        if (fd_ >= 0)
            close(fd_);
        fd_ = -1;
    }

  public:
    PilotAdvisor() = default;
    PilotAdvisor(const PilotAdvisor &) = delete;
    PilotAdvisor &operator=(const PilotAdvisor &) = delete;
    ~PilotAdvisor() {
        discard();
    }

    std::optional<PilotAdvice> poll(const DominationMatch &m, bool occupied) {
        if (!path_ || !*path_)
            return {};
        if (!occupied || !m.live() || m.deathmatch || m.station()) {
            discard();
            return {};
        }
        if (m.round != round_) {
            discard();
            round_ = m.round;
            sampled_ = -300;
        }
        if (fd_ >= 0) {
            if (m.elapsed - sampled_ >= 90) {
                discard();
            } else {
                char reply[3]{};
                const auto size = recv(fd_, reply, sizeof(reply), 0);
                if (size < 0)
                    return {};
                discard();
                if (size == 2 && reply[0] >= 'A' && reply[0] <= 'E' && reply[1] >= 'A' &&
                    reply[1] <= 'E')
                    return PilotAdvice{round_, sampled_, {reply[0] - 'A', reply[1] - 'A'}};
            }
        }
        if (m.elapsed - sampled_ < 300)
            return {};
        sampled_ = m.elapsed;
        bool reserve = false;
        for (int id = 19; id <= m.active_seats(); ++id)
            reserve |= !m.roster[id].human && !m.roster[id].owns();
        sockaddr_un peer{};
        if (!reserve || std::strlen(path_) >= sizeof(peer.sun_path))
            return {};
        peer.sun_family = AF_UNIX;
        std::strcpy(peer.sun_path, path_);
        fd_ = socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        // Linux assigns a unique abstract return address for a family-only bind.
        sockaddr_un local{};
        local.sun_family = AF_UNIX;
        if (fd_ < 0 || bind(fd_, reinterpret_cast<sockaddr *>(&local), sizeof(sa_family_t)) ||
            connect(fd_, reinterpret_cast<sockaddr *>(&peer), sizeof(peer))) {
            discard();
            return {};
        }
        std::string data = std::to_string(m.score[0]) + " " + std::to_string(m.score[1]);
        for (const auto &f : m.flags)
            data += " " + std::to_string(f.owner) + " " + std::to_string(f.progress) + " " +
                    std::to_string(f.contested);
        if (send(fd_, data.data(), data.size(), 0) < 0)
            discard();
        return {};
    }
};
} // namespace bittitan
