#pragma once
#include "../shared/identity/account_join.hpp"
#include "pause.hpp"
#include <deque>
#include <mutex>
#include <sstream>

#ifdef _WIN32
namespace bittitan {
// A local host runs on a separate thread. Never wait for network I/O on that thread.
struct LocalEarnings {
    std::mutex lock;
    std::deque<std::string> changes;
    std::string round;
    unsigned sequence{};
    Uint64 validUntil{};
    void award(int gun, int kind) {
        std::lock_guard guard(lock);
        if (round.empty() || SDL_GetTicks() >= validUntil || changes.size() >= 256)
            return;
        changes.push_back("AI " + round + " " + std::to_string(++sequence) + " " +
                          std::to_string(gun) + " " + std::to_string(kind));
    }
};
template <class Endpoint> class ProfileClient {
    using Process = birch::identity::AccountProcess<Endpoint>;
    Process process;
    std::string pending;
    Uint64 next{}, sent{};
    bool connected{}, needRound{};
    std::shared_ptr<LocalEarnings> local;
    std::string owner;
    sqlite3 *db{};
    bool queued{true};
    bool journal(const std::string &account, const std::string &request, bool remove) {
        sqlite3_stmt *q{};
        if (!db || sqlite3_prepare_v2(db,
                                      remove ? "DELETE FROM pending_ai WHERE owner=? AND request=?"
                                             : "INSERT OR IGNORE INTO pending_ai VALUES(?,?)",
                                      -1, &q, nullptr) != SQLITE_OK)
            return false;
        sqlite3_bind_text(q, 1, account.c_str(), -1, SQLITE_STATIC);
        sqlite3_bind_text(q, 2, request.c_str(), -1, SQLITE_STATIC);
        bool ok = sqlite3_step(q) == SQLITE_DONE;
        sqlite3_finalize(q);
        queued = true;
        return ok;
    }
    bool oldest(const std::string &account) {
        sqlite3_stmt *q{};
        if (!db || !queued ||
            sqlite3_prepare_v2(
                db, "SELECT request FROM pending_ai WHERE owner=? ORDER BY rowid LIMIT 1", -1, &q,
                nullptr) != SQLITE_OK)
            return false;
        sqlite3_bind_text(q, 1, account.c_str(), -1, SQLITE_STATIC);
        if (sqlite3_step(q) == SQLITE_ROW && sqlite3_column_bytes(q, 0) > 0 &&
            sqlite3_column_bytes(q, 0) < 96) {
            std::string value = reinterpret_cast<const char *>(sqlite3_column_text(q, 0));
            if (value.starts_with("AI ") && value.find_first_of("\r\n") == value.npos)
                pending = value;
        }
        sqlite3_finalize(q);
        queued = !pending.empty();
        return queued;
    }
    int saving{-1};
    Preset submitted;
    bool apply(PauseMenu &m, const std::string &line) {
        std::istringstream in(line);
        std::string state, id, name;
        std::int64_t xp{}, used{};
        auto guns = m.weaponXP;
        if (!(in >> state >> id >> name >> xp >> used) || state != "STATE" || xp < 0 || used < 0 ||
            used > 3000)
            return false;
        for (auto &x : guns)
            if (!(in >> x) || x < 0)
                return false;
        std::array<Preset, 5> slots;
        for (auto &a : slots) {
            int packed{};
            if (!(in >> a.revision >> packed) || in.get() != ' ' ||
                !std::getline(in, a.name, '|') || !birch::identity::valid_player_name(a.name) ||
                a.revision < 0)
                return false;
            a.kit = Loadout::unpack(packed);
            if (!a.kit.valid())
                return false;
        }
        auto &p = m.presets;
        bool changed = p.owner != id;
        if (changed) {
            auto guest = p.slots;
            bool offer =
                p.owner == "guest" && std::ranges::any_of(guest, [](auto &a) { return a.dirty; });
            if (!p.select_owner(id))
                return false;
            m.accountAvatar.reset();
            p.remember(id);
            queued = true;
            if (offer) {
                m.guestClasses = guest;
                m.importGuest = true;
            }
        }
        for (int i = 0; i < 5; ++i) {
            auto &a = p.slots[i];
            auto &remote = slots[i];
            if (a.revision == remote.revision && !a.dirty && !changed)
                continue;
            if (i == saving && submitted.revision + 1 == remote.revision &&
                submitted.name == remote.name && submitted.kit.packed() == remote.kit.packed())
                a.revision = remote.revision;
            changed |= a.revision != remote.revision ||
                       (a.dirty && a.name == remote.name && a.kit.packed() == remote.kit.packed());
            p.merge(i, remote);
        }
        if (changed && !p.persist())
            m.feedback("Could not save classes locally");
        // The optional thumbnail can arrive on a later refresh than the account.
        std::string field;
        if (in >> field && field == "AVATAR" && in >> field)
            m.accountAvatar = ProfileAvatar::decode(field);
        m.accountName = name;
        m.pilotName = name;
        m.careerXP = xp;
        m.aiUsed = used;
        m.weaponXP = guns;
        if ((m.importGuest || m.conflict() >= 0) && m.at_start())
            m.open(Screen::career);
        return true;
    }
    void drain() {
        if (!local)
            return;
        std::deque<std::string> batch;
        {
            std::lock_guard guard(local->lock);
            if (local->changes.empty())
                return;
            batch.swap(local->changes);
        }
        while (!batch.empty()) {
            if (!journal(owner, batch.front(), false)) {
                std::lock_guard guard(local->lock);
                local->changes.insert(local->changes.begin(), batch.begin(), batch.end());
                return;
            }
            batch.pop_front();
        }
    }

  public:
    explicit ProfileClient(sqlite3 *store) : db(store) {}
    ~ProfileClient() {
        drain();
    }
    void attach(BasinHost &host, PauseMenu &m) {
        if (!connected || m.accountName.empty())
            return;
        owner = m.presets.owner;
        local = std::make_shared<LocalEarnings>();
        needRound = true;
        host.onReward = [state = local](std::uint64_t, unsigned, int gun, int kind) {
            state->award(gun, kind);
        };
    }
    void leave() {
        drain();
        local.reset();
        needRound = false;
        next = 0;
    }
    void poll(PauseMenu &m) {
        drain();
        auto now = SDL_GetTicks();
        if (std::exchange(m.cancelLogin, false) && pending.starts_with("LOGIN ")) {
            process.stop();
            pending.clear();
            next = now + 3000;
        }
        if (!pending.empty()) {
            std::string error;
            auto reply = process.read_line(error);
            if (!reply && error.empty() &&
                now - sent < (pending.starts_with("LOGIN ") ? 180000u : 8000u))
                return;
            if (reply && reply->starts_with("OPEN ") && pending.starts_with("LOGIN ") &&
                birch::identity::party_protocol::discord_url(reply->substr(5))) {
                const auto url = reply->substr(5);
                if (SDL_OpenURL(url.c_str())) {
                    m.feedback("Finish signing in through your browser.");
                    return;
                }
                process.stop();
                reply = "FAIL Could not open Discord in your browser.";
            }
            const bool login = pending.starts_with("LOGIN ");
            if (login)
                m.loginPending = false;
            auto response = reply.value_or("OFFLINE");
            if (!reply)
                process.stop();
            if (response == "SIGNEDOUT") {
                if (m.presets.owner != "guest") {
                    m.presets.remember("guest");
                    m.presets.select_owner("guest");
                }
                if (login)
                    m.feedback("Discord sign-in expired. Try again.");
                m.accountName.clear();
                m.accountAvatar.reset();
                m.pilotName = "Pilot";
                m.importGuest = false;
                m.weaponXP = {};
                m.aiUsed = m.careerXP = 0;
                connected = false;
                next = now + 30000;
            } else if (response.starts_with("ROUND ") && pending == "ROUND") {
                if (local && needRound) {
                    std::lock_guard guard(local->lock);
                    local->round = response.substr(6);
                    needRound = false;
                }
                connected = true;
            } else if (response == "EXPIRED" && pending.starts_with("AI ")) {
                journal(m.presets.owner, pending, true);
            } else if (apply(m, response)) {
                if (m.enteringAccount) {
                    m.enteringAccount = false;
                    m.profileRequest.clear();
                    if (auto *window = SDL_GetKeyboardFocus())
                        SDL_StopTextInput(window);
                }
                if (m.profileRequest.starts_with("LOGIN ")) {
                    m.profileRequest.clear();
                    m.loginPending = false;
                }
                if (pending.starts_with("AI "))
                    journal(m.presets.owner, pending, true);
                if (pending.starts_with("LOGIN "))
                    m.feedback("Signed in");
                connected = true;
                next = now + 3000;
            } else {
                connected = false;
                next = now + 5000;
                if (pending == "LOGOUT")
                    m.feedback("Sign out failed. Reconnect and try again.");
                else if (response.starts_with("FAIL "))
                    m.feedback(response.substr(5));
                else if (login || m.page == Screen::career)
                    m.feedback("Account offline. Progress paused.");
            }
            if (local) {
                std::lock_guard guard(local->lock);
                local->validUntil = connected && owner == m.presets.owner ? now + 6000 : 0;
            }
            saving = -1;
            pending.clear();
        }
        if (!m.profileRequest.empty())
            pending = std::exchange(m.profileRequest, {});
        else if (!connected && now < next)
            return;
        else if (!connected)
            pending = "GET";
        else if (needRound)
            pending = "ROUND";
        else if (!oldest(m.presets.owner)) {
            for (int i = 0; i < 5; ++i) {
                const auto &a = m.presets.slots[i];
                if (!a.dirty || m.presets.conflicts[i] || m.importGuest)
                    continue;
                saving = i;
                submitted = a;
                pending = "SAVE " + std::to_string(i) + " " + std::to_string(a.revision) + " " +
                          std::to_string(a.kit.packed()) + " " + a.name;
                break;
            }
            if (pending.empty() && now < next)
                return;
            if (pending.empty())
                pending = "GET";
        }
        sent = now;
        if ((!process.active() && !process.launch(Process::Command::profile)) ||
            !process.write_request((pending == "GET" || pending.starts_with("LOGIN ")
                                        ? pending
                                        : "ACCOUNT " + m.presets.owner + " " + pending) +
                                   "\n")) {
            if (pending.starts_with("LOGIN ")) {
                m.loginPending = false;
                m.feedback("Account service unavailable. Try again later.");
            }
            process.stop();
            pending.clear();
            next = now + 5000;
            connected = false;
        }
    }
};
} // namespace bittitan
#endif
