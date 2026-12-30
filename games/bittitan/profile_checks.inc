// Replay the native menu and helper protocol using an in-memory class DB.
// The transport is scripted so the test never opens a browser or a real session.
void ControlReplay::check_profile() {
    struct ProfilePipe {
        enum class Command { profile };
        bool running{};
        std::string wrote;
        std::optional<std::string> reply;
        bool active() const { return running; }
        bool launch(Command) { return running = true; }
        void stop() {
            running = false;
            reply.reset();
        }
        bool write_request(std::string_view text) {
            wrote = text;
            return true;
        }
        std::optional<std::string> read_line(std::string &) {
            return std::exchange(reply, std::nullopt);
        }
    } pipe;
    ProfileClient profile(pipe);
    ClassDatabase db({});
    auto &menu = keys.menu;
    menu.presets.db = db.db;
    const auto prefix = std::string(43, 'A') + ".";
    const auto id = prefix + "42";
    const auto old = std::string(43, 'B') + ".42";
    const auto state = [&](std::string name, int revision = 1, int kit = 5) {
        auto response = "STATE " + id + " " + name + " 6750 1025";
        for (int i = 0; i < pilotSlots; ++i)
            response += " " + std::to_string(100 + i);
        for (int i = 0; i < 5; ++i)
            response += " " + std::to_string(revision) + " " + std::to_string(kit) +
                        " Class " + std::to_string(i + 1) + "|";
        return response;
    };
    const auto sent = [&](const std::string &command) {
        pipe.wrote.clear();
        profile.poll(menu, nullptr);
        expect(pipe.wrote == command + "\n", "unexpected native account command");
    };
    const auto respond = [&](std::string reply) {
        pipe.reply = std::move(reply);
        profile.poll(menu, nullptr);
    };
    expect(menu.presets.select_owner(old), "select previous installation");
    menu.presets.slots[3].dirty = true;
    menu.presets.slots[3].name = "Previous";
    expect(menu.presets.persist(), "save previous installation");
    menu.presets.remember(old);
    expect(menu.presets.select_owner("guest"), "initial guest profile");
    sent("OWNER");
    using birch::identity::party_protocol::valid_owner;
    expect(valid_owner(id) && !valid_owner(id + "\n") && !valid_owner(prefix + "0") &&
               !valid_owner(prefix + "00042") && !valid_owner("42"),
           "invalid account owner accepted for join");
    respond("OWNER " + id);
    expect(menu.presets.owner == "guest" && !menu.presets.slots[3].dirty,
           "wrong server restored an offline class");
    sent("GET");
#ifdef _WIN32
    using Step = PauseMenu::ProfileStep;
    const auto enter = [&](const char *name) {
        const auto length = menu.draft.size();
        for (size_t i = 0; i < length; ++i)
            tap(SDL_SCANCODE_BACKSPACE);
        SDL_Event input{};
        input.type = SDL_EVENT_TEXT_INPUT;
        input.text.text = name;
        expect(SDL_PushEvent(&input), "pilot name input");
        tap(SDL_SCANCODE_RETURN);
        tick();
    };
    pipe.reply = state("Late");
    tap(SDL_SCANCODE_RETURN);
    tick();
    sent("LOGIN");
    expect(!pipe.reply && menu.accountName.empty() && menu.joinAfterLogin == true,
           "late restore committed a stale join");
    respond("NAME_REQUIRED");
    expect(menu.editing_pilot() && menu.draft.empty(), "new pilot needs a blank name");
    enter("AB");
    expect(menu.editing_pilot() && menu.profileRequest.empty(), "short name reached helper");
    enter("Falcon");
    sent("NAME Falcon");
    respond("NAME_TAKEN");
    expect(!menu.submittingName && menu.draft == "Falcon" && menu.accountName.empty(),
           "name rejection lost the draft or signed in");
    snap("pilot-name-taken");
    enter("Scout");
    sent("NAME Scout");
    respond(state("Scout"));
    menu.resume_join();
    expect(menu.accountName == "Scout" && menu.onlineAssault &&
               menu.request == PauseMenu::Request::discord && !menu.joinAfterLogin,
           "new pilot did not resume Assault room");
    menu.request = {};
    menu.onlineAssault = menu.downtown = false;
    menu.open(Screen::career);
    tap(SDL_SCANCODE_RETURN);
    tick();
    expect(menu.profileStep == Step::rename && menu.draft == "Scout", "open rename from Level");
    snap("rename-pilot");
    enter("Falcon");
    sent("ACCOUNT " + id + " RENAME Falcon");
    respond("NAME_TAKEN");
    expect(menu.profileStep == Step::rename && menu.draft == "Falcon" &&
               menu.accountName == "Scout", "failed rename changed active account");
    menu.presets.slots[1].name = "Pending";
    menu.presets.slots[1].dirty = true;
    enter("Nova");
    sent("ACCOUNT " + id + " RENAME Nova");
    respond(state("Nova"));
    expect(!menu.profile_busy() && menu.accountName == "Nova" &&
               menu.presets.slots[1].name == "Pending" && menu.presets.slots[1].dirty &&
               menu.presets.owner == id, "rename lost a pending class");
    sent("ACCOUNT " + id + " SAVE 1 1 5 Pending");
    auto saved = state("Nova");
    saved.replace(saved.find("1 5 Class 2"), 11, "2 5 Pending");
    respond(saved);
    expect(!menu.presets.slots[1].dirty && menu.presets.slots[1].revision == 2,
           "class acknowledgement after rename");
    tap(SDL_SCANCODE_DOWN);
    tap(SDL_SCANCODE_RETURN);
    tick();
    sent("ACCOUNT " + id + " LOGOUT");
    respond("SIGNEDOUT");
    expect(menu.accountName.empty() && menu.presets.owner == "guest" && !menu.accountAvatar,
           "sign out left the pilot selected");
    menu.open_start();
    menu.join_public(false);
    sent("LOGIN");
    pipe.reply = state("Canceled");
    tap(SDL_SCANCODE_ESCAPE);
    tick();
    profile.poll(menu, nullptr);
    menu.resume_join();
    expect(!pipe.reply && !menu.profile_busy() && !menu.joinAfterLogin && menu.accountName.empty() &&
               menu.request == PauseMenu::Request::none, "cancel opened a late profile or match");
    menu.sign_in();
    sent("LOGIN");
    respond(state("Nova", 3));
    expect(menu.accountName == "Nova" && !menu.profile_busy() && !menu.editing_pilot() &&
               menu.request == PauseMenu::Request::none, "returning pilot was prompted for a name");
#else
    respond(state("Nova", 3));
#endif
    expect(menu.weaponXP.front() == 100 && menu.weaponXP.back() == 100 + magnumSlot &&
               menu.careerXP == 6750 && menu.presets.slots.back().name == "Class 5",
           "weapon XP or class fields shifted after AI removal");
    int legal{};
    for (int code = 0; code < Loadout::limit; ++code) {
        auto kit = Loadout::unpack(code);
        if (!kit.valid())
            continue;
        ++legal;
        profile.refresh();
        sent("GET");
        respond(state("Nova", 3 + legal, code));
        expect(menu.presets.slots[4].kit.packed() == code, "profile kit round trip");
    }
    expect(legal == 1920, "unexpected number of valid hero codes");
    profile.refresh();
    sent("GET");
    respond(state("Nova", 2000) + " AVATAR " + std::string(3457, '0'));
    expect(!menu.accountAvatar && menu.presets.slots[0].revision == 2000,
           "oversized thumbnail prevented profile refresh");
    profile.refresh();
    sent("GET");
    respond(state("Invalid", 2001, Loadout::limit));
    expect(menu.accountName == "Nova" && menu.presets.slots[0].revision == 2000,
           "invalid loadout mutated the profile");
    profile.expire(menu);
    expect(menu.presets.select_owner(old) && menu.presets.slots[3].name == "Previous" &&
               menu.presets.slots[3].dirty, "fresh server erased previous classes");
    menu.presets = {};
    menu.open_start();
    std::cout << "PASS native profile isolation, XP, five classes and 1920 loadouts\n";
}
