# The game, dedicated host and standalone Linux tests build the same arena sources.
set(BITTITAN_BASIN_SOURCES
  arena.cpp
  basin.cpp
  game.cpp
  map_geometry.cpp
  breakers_map.cpp
  city.cpp
  city_props.cpp
  downtown.cpp
  eden_city.cpp
  first_light_map.cpp
  fissure.cpp
  heavenfall.cpp
  uplink.cpp)
list(TRANSFORM BITTITAN_BASIN_SOURCES PREPEND "${CMAKE_CURRENT_LIST_DIR}/")
