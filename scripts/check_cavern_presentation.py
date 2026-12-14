#!/usr/bin/env python3
"""Fail if solo and co-op Dangerous Cavern start drawing or deciding things separately.

Solo (CavernSessionRuntime) and co-op (CampaignPresentation) are the same game.
Anything the player sees or hears must come from the one CavernPresentation, so
each adapter hook either hands off to it in a line or two, or is listed below
with the reason it is allowed to differ. A hook implemented in both adapters that
is in neither list is a new copy of the game and fails this check.

Run from the repository root:  python scripts/check_cavern_presentation.py
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOLO = ROOT / "games/dangerous_cavern/session_runtime.hpp"
COOP = ROOT / "games/dangerous_cavern/campaign_presentation.cpp"

# Hooks that must be thin hand-offs to CavernPresentation in BOTH modes.
UNIFIED = {
    "on_focus", "on_interaction_input", "draw_aim_feedback", "arrow_glow",
    "show_clouds", "on_audio_update", "update_aim_fov", "update_sword_glow",
    "primary_mouse_button", "draw_offhand_held", "draw_ability_badge",
    "populate_player_vitals", "draw_death_overlay", "walking_camera_offset",
}

# These adapters feed the same camera, bindings, input and tool implementations
# with local or replicated facts. Check the hand-off in both directions.
SHARED_COMPONENTS = {
    "modal": "presentation_.modal()",
    "camera_pose": "camera_.sample(",
    "draw_camera_overlay": "camera_.draw_title(",
    "skip_camera": "camera_.skip(",
    "bindings": "controlsPage_.emplace(",
    "temporary_tool": "brook::running(",
    "on_gameplay_event": "equipmentInput_.event(",
    "cancel_gameplay_input": "equipmentInput_.cancel(",
}

# Game *rules*. In co-op the host runs them, so the client has nothing to show.
RULES_RUN_BY_HOST = {
    "on_world_created", "hit_boxes", "encounter_name", "encounter_light", "sync_encounters",
    "on_pre_world_tick", "on_post_world_tick", "on_post_tick_recover", "on_frame_before_sim",
    "run_dev_item_tick", "step_overworld_encounters", "on_first_travel_ready", "on_world_teardown",
    "on_r_key", "on_secondary_mouse_down", "on_gameplay_key_down",
    "should_stop_for_capture", "validate_capture_on_exit", "on_world_departure",
    "stow_tool", "tool_input",
}

# Input: each mode submits the player's intent its own way (a local command or a
# network command). The outcome is still decided by the same rules.
INPUT_TRANSLATION = {"on_panel_key", "inventory"}

# The co-op client's network protocol (StandaloneReplica). Solo has no equivalent
# because it has no host to talk to; none of these draw or decide anything shown.
CLIENT_PROTOCOL = {
    "poll", "controls", "move", "act", "predict", "replica", "trace_sample", "describe_slots",
    "draw_bag", "held", "on_replica_pause_key",
}

# Presentation that is STILL duplicated or missing in co-op. Each is real work
# owed, not a design decision. Remove an entry only by moving it into
# CavernPresentation; never add one without telling the owner.
OPEN = {
    "draw_encounter_fx": "enemy attack effects drawn separately per mode",
    "draw_figure_override": "starter mentor and stock figure suppression still differ per mode",
    "draw_hud_pre_panels": "regular enemy bars, cast bar and hit numbers still differ per mode",
    "draw_post_projectiles": "projectile drawing still differs per mode",
    "draw_world_fixtures": "remote players and pickups still differ per mode",
    "sample_encounters": "overworld enemies still sampled separately per mode",
    "draw_bag_overlays": "solo only: bag shield line and Dungeon Test help",
    "draw_held_item_panel": "solo only: held item stats panel",
    "enemy_statuses": "solo only: status effects on enemies",
}

SIGNATURE = re.compile(r"(\w+)\s*\([^;{}]*?\)\s*(?:const)?\s*(?:noexcept)?\s*override\s*\{")


def hooks(path):
    """Map hook name -> body text for every `override` in the file."""
    text = path.read_text(encoding="utf-8")
    # Comments can contain text shaped like a signature; only code counts.
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    text = re.sub(r"//[^\n]*", "", text)
    found = {}
    for match in SIGNATURE.finditer(text):
        depth, i = 1, match.end()
        while depth and i < len(text):
            depth += (text[i] == "{") - (text[i] == "}")
            i += 1
        found[match.group(1)] = text[match.end():i - 1]
    return found


def delegates(body):
    lines = [line for line in body.splitlines() if line.strip()]
    return "presentation_." in body and len(lines) <= 8


def main():
    solo, coop = hooks(SOLO), hooks(COOP)
    problems = []
    for name in sorted(UNIFIED):
        for mode, table in (("solo", solo), ("co-op", coop)):
            if name not in table:
                problems.append(f"{name}: missing in {mode}; it must delegate to CavernPresentation")
            elif not delegates(table[name]):
                problems.append(f"{name}: {mode} implements it itself; move it into CavernPresentation")
    for name, call in SHARED_COMPONENTS.items():
        for mode, table in (("solo", solo), ("co-op", coop)):
            if call not in table.get(name, ""):
                problems.append(f"{name}: {mode} must delegate to {call[:-1]}")
    # Solo receives engine projectiles one at a time. Co-op iterates the
    # replicated history. A projectile must go through the same visual either way.
    for mode, body in (("solo", solo.get("draw_game_projectile", "")),
                       ("co-op", coop.get("draw_post_projectiles", ""))):
        if "draw_equipment_projectile(" not in body:
            problems.append(f"{mode}: missing shared equipment projectile drawing")
    known = (UNIFIED | RULES_RUN_BY_HOST | INPUT_TRANSLATION | CLIENT_PROTOCOL | set(OPEN)
             | set(SHARED_COMPONENTS) | {"draw_game_projectile"})
    for name in sorted(set(solo) | set(coop)):
        if name not in known:
            where = "both modes" if name in solo and name in coop else ("solo only" if name in solo else "co-op only")
            problems.append(f"{name}: new hook in {where}, not classified in {Path(__file__).name}")
    print(f"unified into CavernPresentation: {len(UNIFIED)}")
    print(f"shared component hooks:           {len(SHARED_COMPONENTS)}")
    print(f"game rules (the host runs them):  {len(RULES_RUN_BY_HOST)}")
    print(f"input translation:                {len(INPUT_TRANSLATION)}")
    print(f"co-op network client protocol:    {len(CLIENT_PROTOCOL)}")
    print(f"still duplicated or missing:      {len(OPEN)}")
    for name, why in sorted(OPEN.items()):
        print(f"  OPEN  {name}: {why}")
    if problems:
        print()
        for problem in problems:
            print("FAIL " + problem)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
