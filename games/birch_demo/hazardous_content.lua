return {
    player_health = { minimum = 0, maximum = 100, initial = 100 },
    effects = {
        { id = "hazard.sting", name = "Sting", attribute = "health", multiplier = 1.0,
          duration_seconds = 12, periodic_delta = -2, period_ticks = 120 },
    },
    items = {
        { id = "moonberry", name = "Moonberry", restore_health = 0,
          move_multiplier = 1.0, duration_seconds = 0, cure_effect = "hazard.sting" },
    },
}
