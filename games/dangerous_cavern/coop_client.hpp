#pragma once

#include "coop_session.hpp"
#include "launch.hpp"
#include "dungeon_world.hpp"
#include "../../app/terrain_visuals.hpp"
#include "../../app/world_figures.hpp"
#include "../../app/lab_night_shade_visual.hpp"
#include "../../app/dangerous_item_visual.hpp"
#include "../../app/player_panels.hpp"
#include "dungeon_visual.hpp"
#include "progression.hpp"
#include "birch/weather.hpp"
#include "title_menu.hpp"
#include "birch/net_loopback.hpp"
#include "birch/render.hpp"
#include "../shared/identity/identity_provider.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef near
#undef far
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace dangerous_cavern {

#ifdef _WIN32
// Owns one local headless `--coop-host` child process when the player chooses Host Local.
class LocalCoopHostProcess {
  public:
    LocalCoopHostProcess() = default;
    ~LocalCoopHostProcess() { stop(); }

    LocalCoopHostProcess(const LocalCoopHostProcess &) = delete;
    LocalCoopHostProcess &operator=(const LocalCoopHostProcess &) = delete;

    [[nodiscard]] bool start(const std::filesystem::path &exePath, std::string &outInviteUri,
                             std::string &outError) {
        stop();
        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;
        HANDLE readPipe = nullptr, writePipe = nullptr;
        if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) {
            outError = "Could not create host output pipe.";
            return false;
        }
        SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

        std::string cmd = "\"" + exePath.string() + "\" --coop-host 0 0";
        STARTUPINFOA si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = writePipe;
        si.hStdError = writePipe;
        PROCESS_INFORMATION pi{};
        const BOOL ok = CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                       nullptr, nullptr, &si, &pi);
        CloseHandle(writePipe);
        if (!ok) {
            CloseHandle(readPipe);
            outError = "Failed to launch local co-op host process.";
            return false;
        }
        proc_ = pi.hProcess;
        thr_ = pi.hThread;

        // Read first stdout line containing `invite=birch-invite://...` with bounded timeout.
        std::string line;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(12);
        while (std::chrono::steady_clock::now() < deadline) {
            DWORD avail = 0;
            if (PeekNamedPipe(readPipe, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
                char buf[256];
                DWORD got = 0;
                if (ReadFile(readPipe, buf, sizeof(buf) - 1, &got, nullptr) && got > 0) {
                    buf[got] = '\0';
                    line += buf;
                    if (const auto pos = line.find("invite="); pos != std::string::npos) {
                        const auto start = pos + 7;
                        const auto end = line.find_first_of(" \r\n", start);
                        if (end != std::string::npos) {
                            outInviteUri = line.substr(start, end - start);
                            CloseHandle(readPipe);
                            return true;
                        }
                    }
                }
            }
            if (WaitForSingleObject(proc_, 10) == WAIT_OBJECT_0)
                break;
        }
        CloseHandle(readPipe);
        stop();
        outError = "Local co-op host did not publish an invite URI before timeout.";
        return false;
    }

    [[nodiscard]] bool running() const noexcept {
        return proc_ && WaitForSingleObject(proc_, 0) == WAIT_TIMEOUT;
    }

    void stop() {
        if (proc_) {
            TerminateProcess(proc_, 0);
            WaitForSingleObject(proc_, 2000);
            CloseHandle(proc_);
            CloseHandle(thr_);
            proc_ = nullptr;
            thr_ = nullptr;
        }
    }

  private:
    HANDLE proc_{nullptr};
    HANDLE thr_{nullptr};
};
#endif

struct CoopClientLaunch {
    std::string inviteUri{};
    std::string displayName{"Adventurer"};
    std::string gameVersion{"0.2.0"};
    int maxFrames{0}; // 0 = interactive until player leaves
    std::filesystem::path capturePath{};
    bool ownsLocalHost{false};
};

struct CoopClientExit {
    bool stopLocalHost{false};
    std::string returnError{};
};

namespace coop_client_detail {

struct MountedView {
    CoopZone zone;
    birch::app::TerrainVisuals visuals;
    birch::WorldPlay play;
    birch::TerrainViews terrain;

    MountedView(birch::Renderer &renderer, CoopZone dest, const std::filesystem::path &packs)
        : zone(dest), visuals(renderer, birch::DistantLod::fine),
          play(dest == CoopZone::birch_brook ? load(packs / packName) : dungeon::load_pack(packs / dungeon::packName),
               &visuals, birch_demo::demo_streaming_config(birch_demo::WorldMode::mountainVista)),
          terrain(play.definition()) {}
};

} // namespace coop_client_detail

#ifdef _WIN32
// Interactive Dangerous Cavern 0.2.0 co-op client runtime driven by host snapshots
// over non-blocking SessionLoopbackClient. Never simulates a second authoritative world.
inline CoopClientExit run_coop_client(birch::Renderer &renderer, const CoopClientLaunch &launch,
                                     const std::filesystem::path &packs) {
    using namespace birch;
    using namespace birch::net;
    using namespace birch::ui;
    using Clock = std::chrono::steady_clock;

    const auto parsedInvite = birch::identity::decode_opaque_invite(launch.inviteUri);
    if (!parsedInvite)
        return {false, "Invalid invite URI (expected birch-invite://v1/host:port/token)."};

    auto *const window = renderer.window();
    const auto windowId = window ? SDL_GetWindowID(window) : 0U;

    enum class Phase { connecting, loading, inGame, reconnecting };
    Phase phase = Phase::connecting;
    std::optional<coop_client_detail::MountedView> view;
    birch::ui::ActionBar weaponBar{3};
    const std::array weaponSlots{ActionSlotView{"1","Cleaver",ActionId{1}}, ActionSlotView{"2","Ember Wand",ActionId{2}},
                                 ActionSlotView{"3","Longbow",ActionId{3}}};
    constexpr std::array weapons{CoopWeaponKind::cleaver,CoopWeaponKind::ember_wand,CoopWeaponKind::longbow};
    constexpr std::array heldKinds{birch_demo::DangerousItem::sword,birch_demo::DangerousItem::wand,birch_demo::DangerousItem::bow};
    Clock::time_point lastSwing{};
    SessionLoopbackClient client;
    std::optional<ControlGrant> grant;
    std::optional<CavernPublicProjection> pubSnap;
    std::optional<CavernPrivateProjection> privSnap;
    std::map<std::uint64_t, Vec3> interpActorPos;
    std::set<std::uint64_t> flashedReceipts;

    std::uint32_t inputSeq = 0;
    std::uint64_t nextReqId = 1;
    float localYaw = 0.F;
    bool initializedYaw = false;
    float localPitch = 0.02F;
    bool escMenuOpen = false;
    std::size_t escCursor = 0;
    bool windowFocused = !window || SDL_GetKeyboardFocus() == window;
    std::string feedbackBanner;
    Clock::time_point feedbackUntil{};
    Clock::time_point phaseStarted = Clock::now();
    Clock::time_point lastResumeAttempt{};
    std::map<std::uint64_t, Clock::time_point> pendingCmdSentAt{};
    double lastConfirmMs = 0.0;

    auto beginConnect = [&]() -> bool {
        // Non-blocking TCP connect so the SDL/Vulkan render loop & Esc/Cancel never freeze.
        if (!client.connect_nonblocking(parsedInvite->host, parsedInvite->port))
            return false;
        if (grant) {
            return client.enqueue_resume(grant->session, grant->resumeProof.token);
        }
        return client.enqueue_join(parsedInvite->inviteToken, launch.displayName);
    };

    if (!beginConnect())
        return {false, "Could not connect to co-op host at " + parsedInvite->host + ":" +
                           std::to_string(parsedInvite->port) + "."};

    int renderedFrames = 0;
    bool relativeMouse = false;
    auto setMouseGrab = [&](bool grab) {
        grab = grab && windowFocused;
        if (window && launch.maxFrames == 0 && relativeMouse != grab) {
            if (SDL_SetWindowRelativeMouseMode(window, grab)) relativeMouse = grab;
        }
    };

    const auto showFeedback = [&](std::string text) {
        feedbackBanner = std::move(text);
        feedbackUntil = Clock::now() + std::chrono::milliseconds(1600);
    };

    for (;;) {
        // 1. Poll SDL events (never blocks on network I/O).
        bool wantAttack = false;
        bool wantInteract = false;
        bool wantTravel = false;
        bool captureVisibleFrame = false;

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT ||
                (ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && ev.window.windowID == windowId)) {
                setMouseGrab(false);
                client.disconnect();
                return {false, {}};
            }
            if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST && ev.window.windowID == windowId) {
                windowFocused = false;
                setMouseGrab(false);
            } else if (ev.type == SDL_EVENT_WINDOW_FOCUS_GAINED && ev.window.windowID == windowId) {
                windowFocused = true;
                setMouseGrab(phase == Phase::inGame && !escMenuOpen);
            } else if (ev.type == SDL_EVENT_MOUSE_MOTION && phase == Phase::inGame && !escMenuOpen && relativeMouse) {
                localYaw += ev.motion.xrel * 0.0024F;
                localPitch = std::clamp(localPitch - ev.motion.yrel * 0.0022F, -1.2F, 1.2F);
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && phase == Phase::inGame && !escMenuOpen &&
                       ev.button.button == SDL_BUTTON_LEFT) {
                wantAttack = true;
            } else if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                const auto sc = ev.key.scancode;
                if (phase != Phase::inGame) {
                    if (sc == SDL_SCANCODE_ESCAPE) {
                        setMouseGrab(false);
                        client.disconnect();
                        return {false, {}};
                    }
                } else if (sc == SDL_SCANCODE_ESCAPE) {
                    escMenuOpen = !escMenuOpen;
                    escCursor = 0;
                    setMouseGrab(!escMenuOpen);
                } else if (escMenuOpen) {
                    const std::size_t menuCount = launch.ownsLocalHost ? 4U : 3U;
                    if (sc == SDL_SCANCODE_UP) escCursor = (escCursor + menuCount - 1U) % menuCount;
                    else if (sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_TAB) escCursor = (escCursor + 1U) % menuCount;
                    else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_SPACE) {
                        if (escCursor == 0U) {
                            escMenuOpen = false;
                            setMouseGrab(true);
                        } else if (escCursor == 1U) {
                            SDL_SetClipboardText(launch.inviteUri.c_str());
                            showFeedback("Invite URI copied to clipboard");
                            escMenuOpen = false;
                            setMouseGrab(true);
                        } else if (escCursor == 2U) {
                            setMouseGrab(false);
                            client.disconnect();
                            return {false, {}}; // Leave Session without stopping local host
                        } else if (launch.ownsLocalHost && escCursor == 3U) {
                            setMouseGrab(false);
                            client.disconnect();
                            return {true, {}}; // Explicitly Stop Local Host
                        }
                    }
                } else {
                    // Space is sampled as jump intent alongside the movement keys below.
                    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_3)
                        (void)weaponBar.activate(weaponSlots, static_cast<std::size_t>(sc-SDL_SCANCODE_1));
                    if (sc == SDL_SCANCODE_F12 && windowFocused && !launch.capturePath.empty()) captureVisibleFrame = true;
                    if (sc == SDL_SCANCODE_F) wantInteract = true;
                    else if (sc == SDL_SCANCODE_T) wantTravel = true;
                }
            }
        }

        // 2. Non-blocking network pump.
        client.pump_io();
        while (auto frame = client.poll_frame()) {
            if (frame->type == kMsgControlGrant) {
                if (const auto g = decode_control_grant(frame->body)) {
                    grant = *g;
                    if (phase == Phase::connecting || phase == Phase::reconnecting) {
                        phase = Phase::loading;
                        phaseStarted = Clock::now();
                    }
                }
            } else if (frame->type == kMsgSessionReject) {
                setMouseGrab(false);
                client.disconnect();
                return {false, phase == Phase::reconnecting
                                   ? "Reconnect grace expired or resume rejected by host."
                                   : "Host refused invite or session is full."};
            } else if (frame->type == kMsgGameSnapshot) {
                if (const auto wire = decode_game_snapshot(frame->body)) {
                    auto pub = decode_cavern_public(wire->publicPayload);
                    const auto priv = decode_cavern_private(wire->privatePayload);
                    if (pub && priv) {
                        pub->snapshotRevision = wire->revision;
                        pub->visit = wire->visit;
                        // On visit/zone transition, discard previous-zone interpolated actors & transient effects!
                        if (pubSnap && pubSnap->visit != pub->visit) {
                            initializedYaw = false;
                            interpActorPos.clear();
                            feedbackBanner.clear();
                        }
                        if (grant) grant->visit = wire->visit;
                        if (!initializedYaw && grant) {
                            for (const auto &a : pub->actors)
                                if (a.actorId == grant->actorId) {
                                    localYaw = a.yaw;
                                    initializedYaw = true;
                                }
                        }
                        pubSnap = std::move(*pub);
                        privSnap = *priv;
                        if (phase == Phase::loading) {
                            phase = Phase::inGame;
                            setMouseGrab(true);
                        }
                    }
                }
            } else if (frame->type == kMsgGameReceipt) {
                if (const auto r = decode_game_receipt(frame->body)) {
                    if (const auto sentIt = pendingCmdSentAt.find(r->requestId.value);
                        sentIt != pendingCmdSentAt.end()) {
                        lastConfirmMs = static_cast<double>(
                                            std::chrono::duration_cast<std::chrono::microseconds>(
                                                Clock::now() - sentIt->second)
                                                .count()) /
                                        1000.0;
                        pendingCmdSentAt.erase(sentIt);
                    }
                    // Never flash hit/loot confirmation twice when a receipt is replayed!
                    if (!r->replayed && flashedReceipts.insert(r->requestId.value).second) {
                        if (r->status == CommandStatus::committed) {
                            if (r->detail == "hit_applied") showFeedback("Confirmed hit!");
                            else if (r->detail == "chest_opened_key_granted") showFeedback("Chest opened (+1 Party Key)");
                            else if (r->detail == "party_traveled") showFeedback("Party traveled");
                            else if (r->detail == "travel_vote_recorded") showFeedback("Travel vote ready (waiting on partner)");
                            else if (!r->detail.empty()) showFeedback("Received: " + r->detail);
                        } else if (r->detail == "miss") {
                            showFeedback("Miss");
                        } else if (r->detail == "step_closer") {
                            showFeedback("Move closer to the chest");
                        } else if (r->detail == "bag_full") {
                            showFeedback("Bag full - bonus remains in chest");
                        }
                    }
                }
            }
        }

        // 3. Connection-loss detection -> Reconnecting state (never drops silently to single-player).
        if (!client.is_connected()) {
            if (phase == Phase::inGame || phase == Phase::loading) {
                phase = Phase::reconnecting;
                phaseStarted = Clock::now();
                lastResumeAttempt = Clock::time_point{};
                setMouseGrab(false);
            } else if (phase == Phase::connecting) {
                return {false, "Connection to co-op host closed during handshake."};
            }
        }
        if (phase == Phase::reconnecting) {
            if (Clock::now() - phaseStarted > std::chrono::seconds(6)) {
                setMouseGrab(false);
                return {false, "Lost connection to host and reconnect grace expired."};
            }
            if (Clock::now() - lastResumeAttempt > std::chrono::milliseconds(400)) {
                lastResumeAttempt = Clock::now();
                (void)beginConnect();
            }
        }

        // 4. Send supersedable movement + reliable gameplay commands when InGame.
        if (phase == Phase::inGame && grant && pubSnap && privSnap) {
            float fwd = 0.F, rgt = 0.F;
            const bool neutralize = escMenuOpen || !windowFocused;
            if (!neutralize) {
                const bool *keys = SDL_GetKeyboardState(nullptr);
                if (keys[SDL_SCANCODE_W]) fwd += 1.F;
                if (keys[SDL_SCANCODE_S]) fwd -= 1.F;
                if (keys[SDL_SCANCODE_D]) rgt += 1.F;
                if (keys[SDL_SCANCODE_A]) rgt -= 1.F;
                if (keys[SDL_SCANCODE_LEFT]) localYaw -= 0.03F;
                if (keys[SDL_SCANCODE_RIGHT]) localYaw += 0.03F;
            }
            (void)client.enqueue_actor_input({
                grant->controlGeneration,
                grant->visit,
                ++inputSeq,
                encode_cavern_move_input({fwd, rgt, localYaw, localPitch, neutralize,
                                          !neutralize && SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_SPACE]}),
            });

            if (wantAttack) lastSwing = Clock::now();
            if (wantAttack && pubSnap->zone == CoopZone::wrens_shelf && pubSnap->guardianAlive) {
                const auto rid = nextReqId++;
                pendingCmdSentAt[rid] = Clock::now();
                (void)client.enqueue_command({
                    static_cast<std::uint16_t>(CoopCommand::attack_guardian),
                    CommandRequestId{rid},
                    grant->controlGeneration,
                    grant->visit,
                    encode_attack_intent(weapons[weaponBar.selected_slot()], localYaw, localPitch),
                });
            }
            if (wantInteract && pubSnap->zone == CoopZone::wrens_shelf && pubSnap->roomClear) {
                const auto rid = nextReqId++;
                pendingCmdSentAt[rid] = Clock::now();
                const auto cmd = !pubSnap->chestOpened ? CoopCommand::open_chest : CoopCommand::claim_chest_bonus;
                (void)client.enqueue_command({
                    static_cast<std::uint16_t>(cmd),
                    CommandRequestId{rid},
                    grant->controlGeneration,
                    grant->visit,
                    encode_chest_payload(0),
                });
            }
            if (wantTravel) {
                const auto rid = nextReqId++;
                pendingCmdSentAt[rid] = Clock::now();
                const auto dest = pubSnap->zone == CoopZone::birch_brook ? CoopZone::wrens_shelf : CoopZone::birch_brook;
                (void)client.enqueue_command({
                    static_cast<std::uint16_t>(CoopCommand::opt_in_travel),
                    CommandRequestId{rid},
                    grant->controlGeneration,
                    grant->visit,
                    encode_travel_payload(dest),
                });
            }
            client.pump_io();
        }

        // 5. Render current phase.
        if (phase != Phase::inGame || !pubSnap || !privSnap || !grant) {
            const std::string_view heading =
                phase == Phase::connecting     ? "Connecting..."
                : phase == Phase::loading      ? "Loading Birch Brook..."
                                               : "Reconnecting...";
            const std::string detail =
                phase == Phase::reconnecting ? "Attempting to resume session within grace window..."
                                             : "Host: " + parsedInvite->host + ":" + std::to_string(parsedInvite->port);
            draw_coop_status_screen(renderer, heading, detail, "Press Esc to cancel", launch.gameVersion);
            SDL_Delay(16);
            if (Clock::now() - phaseStarted > std::chrono::seconds(10) && phase != Phase::reconnecting) {
                client.disconnect();
                return {false, "Timed out waiting for host snapshot."};
            }
            continue;
        }

        // Smooth remote player pose interpolation.
        Vec3 selfPos{};
        for (const auto &a : pubSnap->actors) {
            if (a.actorId == grant->actorId) {
                selfPos = a.position;
            } else {
                auto &cur = interpActorPos[a.actorId];
                if (cur.x == 0.F && cur.y == 0.F && cur.z == 0.F)
                    cur = a.position;
                else
                    cur = {cur.x + (a.position.x - cur.x) * 0.35F,
                           cur.y + (a.position.y - cur.y) * 0.35F,
                           cur.z + (a.position.z - cur.z) * 0.35F};
            }
        }

        DrawList world;
        if (!view || view->zone != pubSnap->zone)
            view.emplace(renderer, pubSnap->zone, packs);
        view->play.pump_view(selfPos);
        if (!view->play.ready()) {
            draw_coop_status_screen(renderer, "Loading terrain", pubSnap->zone == CoopZone::birch_brook ? "Birch Brook" : "Wren's Shelf", "", launch.gameVersion);
            SDL_Delay(4);
            continue;
        }
        const bool outdoors = pubSnap->zone == CoopZone::birch_brook;
        if (outdoors) {
            view->visuals.distant.update(view->terrain, selfPos, 320);
            const auto bridges = view->visuals.distant.detail_bridges(view->terrain);
            world.vertices.insert(world.vertices.end(), bridges.begin(), bridges.end());
        }
        birch::app::draw_figures(world, view->play.figures());

        // Render remote player figure(s) distinctly so both windows clearly see each other!
        for (const auto &a : pubSnap->actors) {
            if (a.actorId == grant->actorId) continue;
            const Vec3 rp = interpActorPos.contains(a.actorId) ? interpActorPos.at(a.actorId) : a.position;
            WorldFigure player{{rp - Vec3{.24F,0,.24F}, rp + Vec3{.24F,1.65F,.24F}},
                               {.24F,.64F,.88F,1.F}, a.displayName};
            player.facing = {std::sin(a.yaw), 0, -std::cos(a.yaw)};
            birch::app::draw_figures(world, std::span{&player, 1U});
        }

        DrawList shade;
        // Draw the same Shade and chest models as single-player; no local encounter simulation.
        if (pubSnap->zone == CoopZone::wrens_shelf) {
            if (pubSnap->guardianAlive) {
                const Vec3 gp = pubSnap->guardianPos;
                std::vector<birch_demo::DangerousPart> parts;
                birch_demo::append_shade_figure(parts,gp,-1.4F,static_cast<float>(SDL_GetTicks() * .001),0,0);
                birch::app::draw_animated_voxel_parts(shade,parts,selfPos + kWorldEyeOffset,true);
            }
            const Vec3 cp = pubSnap->chestPos;
            birch::app::draw_chest_model(world,cp-Vec3{.40F,0,.29F},pubSnap->chestOpened ? 1.F : 0.F,
                                        pubSnap->roomClear && !pubSnap->chestOpened);
        }

        // First-person camera from authoritative actor position + immediate local look.
        const Vec3 eye = selfPos + Vec3{0.F, 1.65F, 0.F};
        const Vec3 forward{std::sin(localYaw) * std::cos(localPitch), std::sin(localPitch),
                           -std::cos(localYaw) * std::cos(localPitch)};
        const CameraView cam{eye, eye + forward, 74.F, 320.F, 1.F,
            sample_atmosphere(10.F, 1.F, outdoors ? atmosphere_lighting(10.F) : view->play.definition().atmosphere_lighting()),
            outdoors ? cave_lighting(eye) : dungeon::lighting(eye)};

        // Owner-only HUD + public zone/party/chest prompts.
        const float w = static_cast<float>(renderer.width());
        const float h = static_cast<float>(renderer.height());
        DrawList ui;
        ui.text_style = DrawList::TextStyle::modern;
        constexpr Color ink{.95F, .94F, .91F, 1.F}, brass{.91F, .72F, .47F, 1.F}, quiet{.72F, .76F, .82F, 1.F};

        // Top-left zone + party status card.
        hud_rounded_fill(ui, 16.F, 16.F, 430.F, launch.ownsLocalHost ? 96.F : 74.F, 7.F, ui_neutral(.10F, .82F));
        const std::string zoneName = pubSnap->zone == CoopZone::birch_brook ? "Birch Brook" : "Wren's Shelf";
        ui.text(28.F, 26.F, "Co-op | " + zoneName + " | Party: " + std::to_string(pubSnap->actors.size()) +
                                " | Keys: " + std::to_string(pubSnap->partyKeys),
                1.65F, ink);
        if (pubSnap->zone == CoopZone::wrens_shelf) {
            ui.text(28.F, 52.F,
                    pubSnap->guardianAlive
                        ? ("Guardian HP: " + std::to_string(static_cast<int>(pubSnap->guardianHp)) + " / " +
                           std::to_string(static_cast<int>(pubSnap->guardianMaxHp)))
                        : (pubSnap->chestClaimed ? "Room Cleared | Chest Claimed"
                                                 : (pubSnap->chestOpened ? "Chest Open | Press F to Claim Bonus"
                                                                         : "Room Cleared | Press F to Open Chest")),
                    1.55F, brass);
        } else {
            ui.text(28.F, 52.F, "Press T to vote travel -> Wren's Shelf", 1.55F, quiet);
        }
        if (launch.ownsLocalHost)
            ui.text(28.F, 78.F, "Invite: " + launch.inviteUri, 1.25F, quiet);

        // Bottom-left owner-only HUD (HP, XP, Bag).
        hud_rounded_fill(ui, 16.F, h - 86.F, 440.F, 70.F, 7.F, ui_neutral(.10F, .84F));
        birch::app::draw_health_bar(ui,28.F,h-76.F,200.F,privSnap->hp,privSnap->maxHp,privSnap->hp<=0.F);
        ui.text(247.F,h-74.F,"Bag: " + std::to_string(privSnap->bagCount) + "/" + std::to_string(privSnap->bagCapacity),1.65F,ink);
        weaponBar.draw(ui,{w,h},weaponSlots,48.F);
        ExperienceBar{}.draw_below(ui,{w,h},weaponBar,48.F,progression(privSnap->xp));
        ui.text(28.F, h - 44.F, "WASD Move | Space Jump | LMB Attack | F Chest | T Travel | Esc Menu", 1.32F, quiet);

        // Center crosshair + contextual F prompt + deduplicated feedback banner.
        ui.rect(w * .5F - 6.F, h * .5F - 1.F, 12.F, 2.F, ink);
        ui.rect(w * .5F - 1.F, h * .5F - 6.F, 2.F, 12.F, ink);
        if (!feedbackBanner.empty() && Clock::now() < feedbackUntil)
            ui.text(w * .5F - 120.F, h * .5F + 26.F, feedbackBanner, 1.75F, brass);

        // Non-pausing Esc menu (host keeps running for the other player!).
        if (escMenuOpen) {
            hud_rounded_fill(ui, w * .5F - 160.F, h * .5F - 115.F, 320.F, 230.F, 9.F, ui_neutral(.08F, .94F));
            ui.text(w * .5F - 138.F, h * .5F - 96.F, "Co-op Menu (Host Active)", 1.9F, brass);
            const std::vector<std::string_view> labels =
                launch.ownsLocalHost
                    ? std::vector<std::string_view>{"Resume", "Copy Invite URI", "Leave Session", "Stop Local Host"}
                    : std::vector<std::string_view>{"Resume", "Copy Invite URI", "Leave Session"};
            for (std::size_t i = 0; i < labels.size(); ++i) {
                const float ry = h * .5F - 52.F + static_cast<float>(i) * 40.F;
                if (i == escCursor)
                    ui.rect(w * .5F - 144.F, ry, 4.F, 26.F, brass);
                ui.text(w * .5F - 130.F, ry + 4.F, std::string(labels[i]), 1.65F, i == escCursor ? ink : quiet);
            }
        }

        std::vector<DrawVertex> water;
        view->play.terrain().append_liquid_vertices(water, SDL_GetTicks() * .001);
        DrawList foreground, scratch;
        const auto kind = heldKinds[weaponBar.selected_slot()];
        const auto phaseTime = std::chrono::duration<float>(Clock::now()-lastSwing).count()/.42F;
        const auto hand = birch_demo::dangerous_item_detail::hand_frame(kind, phaseTime <= 1.F ? phaseTime : 0.F);
        birch_demo::DangerousHeldPose pose{kind,{},hand};
        if (kind == birch_demo::DangerousItem::sword) pose.accent = Color{.65F,.54F,.40F,1.F};
        birch::app::draw_held_dangerous_item(foreground,scratch,w,h,cam.fov_deg,pose);
        renderer.draw(cam, world, ui, water, {}, foreground.vertices, shade.vertices);
        ++renderedFrames;
        if (captureVisibleFrame) {
            renderer.capture(launch.capturePath);
            std::cout << "[Desktop capture] actor=" << grant->actorId << " party=" << pubSnap->actors.size()
                      << " frame=" << renderedFrames << " feet=" << selfPos.x << ',' << selfPos.y << ',' << selfPos.z
                      << " yaw=" << localYaw << " pitch=" << localPitch
                      << " relative_mouse=" << SDL_GetWindowRelativeMouseMode(window) << std::endl;
        }
        if (launch.maxFrames > 0 && renderedFrames >= launch.maxFrames) {
            if (!launch.capturePath.empty())
                renderer.capture(launch.capturePath);
            std::cout << "[Localhost Co-op Client] name=" << launch.displayName
                      << " frames=" << renderedFrames
                      << " tx_q_bytes=" << client.pending_tx_bytes()
                      << " rx_q_frames=" << client.pending_rx_frames()
                      << " last_confirm_ms=" << lastConfirmMs << '\n';
            setMouseGrab(false);
            client.disconnect();
            return {false, {}};
        }
        SDL_Delay(16);
    }
}
#endif

} // namespace dangerous_cavern
