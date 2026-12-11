return {
    player_health = { minimum = 0, maximum = 100, initial = 100 },
    effects = {
        { id = "lab_leap", name = "Leap", attribute = "jump", multiplier = 2.45, duration_seconds = 24 },
        { id = "lab_breath", name = "Air Reserve", attribute = "breath", multiplier = 2.0, duration_seconds = 38 },
        { id = "lab_pace", name = "Stride", attribute = "move", multiplier = 1.25, duration_seconds = 25 },
        { id = "lab_surge", name = "Surge", attribute = "move", multiplier = 1.65, duration_seconds = 8 },
    },
    items = {
        { id = "birchberry", name = "Birchberry", restore_health = 26,
          move_multiplier = 1.18, duration_seconds = 8 },
        { id = "cloudberry", name = "Cloudberry", restore_health = 12,
          move_multiplier = 1.0, duration_seconds = 0 },
        { id = "shovel", name = "Shovel",
          terrain_tool = { durability = 20, reach_metres = 3.5,
            durability_attribute = "birch_demo:durability",
            lifts_materials = { "world:earth", "world:ground", "world:tilled-soil" } } },
    },
}
