-- API 1 test fixture for order, timing, restart and respawn.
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
    state.hud_status = state.valid and "" or "TRAINING"
    return state
end

return game
