-- Fabric rules. API 1: all engine inputs are copied values; no native handles.
-- Rules own the run, timing, ordered checkpoints, restart, respawn and pearl score.
local config
local state
local game = {}

local function reset()
    state = {
        started = false, finished = false, valid = true, elapsed = 0,
        checkpoint = 0, score = 0, respawns = 0, collected = {},
        hud_title = config.title, hud_status = "", invalid_reason = ""
    }
    for i = 1, #config.pickups do state.collected[i] = false end
end

function game.on_start(values)
    config = values
    reset()
end

function game.on_restart()
    reset()
end

function game.on_tick(dt, moving, checkpoint_hit, pickup_hit)
    if state.finished then return end
    if moving then state.started = true end
    if not state.started then return end
    state.elapsed = state.elapsed + dt
    if pickup_hit > 0 and not state.collected[pickup_hit] then
        state.collected[pickup_hit] = true
        state.score = state.score + config.pickups[pickup_hit].score
    end
    if checkpoint_hit == state.checkpoint + 1 then
        state.checkpoint = checkpoint_hit
        if state.checkpoint == #config.checkpoints then state.finished = true end
    end
end

function game.on_respawn()
    state.respawns = state.respawns + 1
    if state.checkpoint == 0 then return config.spawn end
    return config.checkpoints[state.checkpoint]
end

function game.on_invalidate(reason)
    state.valid = false
    state.invalid_reason = reason
end

function game.snapshot()
    if state.finished then
        state.hud_title = "REEF RUN COMPLETE"
        state.hud_status = string.format("%.2fs | %d pearls | Backspace to run again", state.elapsed, state.score)
    elseif not state.started then
        state.hud_title = config.title
        state.hud_status = "Follow the golden trail. Move to start."
    else
        state.hud_title = "REEF RUN"
        state.hud_status = string.format("Gate %d / %d | %d pearls | %.2fs", state.checkpoint, #config.checkpoints, state.score, state.elapsed)
    end
    if not state.valid then state.hud_status = "TRAINING | " .. state.hud_status end
    return state
end

return game
