#pragma once
#include "../shared/identity/party_protocol.hpp"
#include "pause.hpp"
#include <sstream>

namespace bittitan {
// Only this process owns the Discord challenge. A new UI action closes the
// old pipe so a late restore, sign-in or avatar can never complete that action.
template <class Process> class ProfileClient {
    using Step = PauseMenu::ProfileStep;
    Process &process;
    std::string pending;
    std::uint64_t generation{};
    Uint64 next{}, sent{}, nameDeadline{};
    bool connected{}, checkOwner{true}, opened{}, visitedClasses{};
    int saving{-1};
    Preset submitted;

    bool apply(PauseMenu &m, const std::string &line) {
        std::istringstream in(line);
        std::string state, id, name;
        // The retired AI allowance still occupies its original wire field.
        std::int64_t xp{}, used{};
        auto guns = m.weaponXP;
        if (!(in >> state >> id >> name >> xp >> used) || state != "STATE" ||
            !birch::identity::party_protocol::valid_owner(id) || name.size() < 3 ||
            !birch::identity::valid_player_name(name) ||
            xp < 0 || used < 0 || used > 3000)
            return false;
        if ((saving >= 0 || m.profileStep == Step::rename) && id != m.presets.owner)
            return false;
        for (auto &x : guns)
            if (!(in >> x) || x < 0)
                return false;
        std::array<Preset, 5> slots;
        for (auto &a : slots) {
            int packed{};
            if (!(in >> a.revision >> packed) || in.get() != ' ' ||
                !std::getline(in, a.name, '|') || !birch::identity::valid_player_name(a.name) ||
                a.revision < 0 || packed < 0 || packed >= Loadout::limit)
                return false;
            a.kit = Loadout::unpack(packed);
            if (!a.kit.valid())
                return false;
        }
        auto &p = m.presets;
        bool changed = p.owner != id;
        if (changed) {
            auto guest = p.slots;
            const bool offer =
                p.owner == "guest" && std::ranges::any_of(guest, [](auto &a) { return a.dirty; });
            if (!p.select_owner(id))
                return false;
            m.accountAvatar.reset();
            p.remember(id);
            m.importGuest = offer;
            m.resolveBeforeClasses = false;
            if (offer)
                m.guestClasses = guest;
        }
        for (int i = 0; i < 5; ++i) {
            auto &a = p.slots[i];
            auto &remote = slots[i];
            if (a.revision == remote.revision && !a.dirty && !changed)
                continue;
            if (i == saving && submitted.revision < remote.revision &&
                submitted.revision == remote.revision - 1 && submitted.name == remote.name &&
                submitted.kit.packed() == remote.kit.packed())
                a.revision = remote.revision;
            changed |= a.revision != remote.revision ||
                       (a.dirty && a.name == remote.name && a.kit.packed() == remote.kit.packed());
            p.merge(i, remote);
        }
        if (changed && !p.persist())
            m.feedback("Could not save classes locally");
        // A missing thumbnail is normal on the first response.
        std::string field;
        if (in >> field && field == "AVATAR" && in >> field)
            m.accountAvatar = ProfileAvatar::decode(field);
        m.accountName = name;
        m.careerXP = xp;
        m.weaponXP = guns;
        return true;
    }

    void stop() {
        process.stop();
        pending.clear();
        saving = -1;
        opened = false;
        nameDeadline = 0;
    }
    void fail(PauseMenu &m, SDL_Window *window, std::string message) {
        stop();
        if (m.profile_busy()) {
            m.finish_profile(window, false);
            m.feedback(std::move(message));
        } else if (m.page == Screen::career)
            m.feedback("Account offline. Progress paused.");
        connected = false;
        next = SDL_GetTicks() + 5000;
    }
    static void clear_account(PauseMenu &m) {
        if (m.presets.owner != "guest") {
            m.presets.remember("guest");
            if (!m.presets.select_owner("guest")) {
                Presets guest;
                guest.db = m.presets.db;
                m.presets = std::move(guest);
            }
        }
        m.accountName.clear();
        m.accountAvatar.reset();
        m.importGuest = m.resolveBeforeClasses = false;
        m.weaponXP = {};
        m.careerXP = 0;
    }
    void receive(PauseMenu &m, SDL_Window *window, const std::string &reply, Uint64 now) {
        if (pending == "LOGIN" && !opened && reply.starts_with("OPEN ") &&
            birch::identity::party_protocol::discord_url(reply.substr(5))) {
            opened = true;
            if (!SDL_OpenURL(reply.c_str() + 5))
                fail(m, window, "Could not open Discord in your browser.");
            else
                m.feedback("Waiting for Discord...");
            return;
        }
        if (pending == "LOGIN" && reply == "NAME_REQUIRED") {
            nameDeadline = now + 150000;
            m.edit_pilot(window, false);
        } else if (m.submittingName && (reply == "NAME_TAKEN" || reply == "NAME_INVALID")) {
            m.edit_pilot(window, m.profileStep == Step::rename);
            m.feedback(reply == "NAME_TAKEN" ? "That name is taken. Try another."
                                             : "Choose a different pilot name.");
        } else if (pending == "OWNER" && reply == "UNKNOWN") {
            next = 0;
        } else if (pending == "OWNER" && reply.starts_with("OWNER ") &&
                   birch::identity::party_protocol::valid_owner(std::string_view(reply).substr(6))) {
            // The helper binds the cached owner to the saved credential and server.
            // Never replace a class edited during this launch. Prior guest edits
            // remain on disk after the user imports or declines them.
            if (!visitedClasses && !m.presets.restore(std::string_view(reply).substr(6)))
                m.feedback("Could not restore local classes.");
            next = 0;
        } else if (reply == "SIGNEDOUT" || reply == "CHANGED") {
            const auto step = m.profileStep;
            if (m.profile_busy())
                m.finish_profile(window, false);
            clear_account(m);
            if (step != Step::idle && step != Step::signOut)
                m.feedback("Discord sign-in expired. Try again.");
            connected = false;
            next = now + (reply == "CHANGED" ? 0 : 30000);
        } else if (pending != "OWNER" && pending != "LOGOUT" && apply(m, reply)) {
            if (m.profile_busy()) {
                const bool rename = m.profileStep == Step::rename;
                m.finish_profile(window, true);
                generation = m.profileGeneration;
                nameDeadline = 0;
                m.feedback(rename ? "Pilot name saved" : "Signed in");
            }
            connected = true;
            next = now + 3000;
        } else {
            fail(m, window, reply.starts_with("FAIL ") ? reply.substr(5)
                            : pending == "LOGOUT" ? "Sign out failed. Reconnect and try again."
                                                  : "Account unavailable. Try again later.");
            return;
        }
        pending.clear();
        saving = -1;
    }

  public:
    explicit ProfileClient(Process &pipe) : process(pipe) {}
    void refresh() {
        next = 0;
    }
    void expire(PauseMenu &m) {
        stop();
        clear_account(m);
        connected = false;
        next = 0;
    }
    void poll(PauseMenu &m, SDL_Window *window) {
        const auto now = SDL_GetTicks();
        visitedClasses |= m.page == Screen::classes || m.page == Screen::loadout;
        if (generation != m.profileGeneration) {
            stop();
            generation = m.profileGeneration;
            checkOwner = false;
            next = std::max(next, now + 3000);
        }
        if (nameDeadline && !m.submittingName && now >= nameDeadline) {
            fail(m, window, "Name selection expired. Sign in again.");
            return;
        }
        // Only the title and account pages may change class ownership.
        if (!m.profile_busy() && !m.at_start() && m.page != Screen::queue &&
            m.page != Screen::career)
            return;
        if (!pending.empty()) {
            std::string error;
            const auto reply = process.read_line(error);
            if (reply)
                receive(m, window, *reply, now);
            else if (!error.empty() || now - sent >= (pending == "LOGIN" ? 180000u : 10000u))
                fail(m, window, "Account request timed out. Try again.");
            return;
        }
        if (!m.profileRequest.empty())
            pending = std::exchange(m.profileRequest, {});
        else if (m.profile_busy())
            return;
        else if (std::exchange(checkOwner, false))
            pending = "OWNER";
        else if (connected && !m.importGuest) {
            for (int i = 0; i < 5; ++i) {
                const auto &a = m.presets.slots[i];
                if (!a.dirty || m.presets.conflicts[i])
                    continue;
                saving = i;
                submitted = a;
                pending = "SAVE " + std::to_string(i) + " " + std::to_string(a.revision) + " " +
                          std::to_string(a.kit.packed()) + " " + a.name;
                break;
            }
        }
        if (pending.empty()) {
            if (now < next)
                return;
            pending = "GET";
        }
        sent = now;
        const bool scoped = saving >= 0 || pending == "LOGOUT" || pending.starts_with("RENAME ");
        const auto command = scoped ? "ACCOUNT " + m.presets.owner + " " + pending : pending;
        if ((!process.active() && !process.launch(Process::Command::profile)) ||
            !process.write_request(command + "\n"))
            fail(m, window, "Account service unavailable. Try again later.");
    }
};
} // namespace bittitan
