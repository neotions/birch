# Opt-in game. The existing release targets and install components stay independent.
add_executable(bittitan EXCLUDE_FROM_ALL main.cpp basin.cpp arena.cpp game.cpp visuals.cpp game_checks.cpp capture.cpp sound.cpp)
set_target_properties(bittitan PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
target_compile_definitions(bittitan PRIVATE BITTITAN_VERSION="0.7.1" BIRCH_HUD_VERSION="${BIRCH_HUD_VERSION}" BIRCH_VERSION="${BIRCH_RELEASE_VERSION}")
target_link_libraries(bittitan PRIVATE birch_physics birch_render birch_audio_device birch_preferences birch_sqlite birch_net birch_identity)
birch_target_options(bittitan)

# Keep run-from-anywhere assets next to this game's executable, in its own folder.
find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(bittitan_assets "${CMAKE_BINARY_DIR}/$<CONFIG>/bittitan-foundry-assets")
set(bittitan_audio)
foreach(cue ar smg sniper lmg dmr rocket wisp rivet bastion kestrel incoming
            rupture armor stomp boot pulse reload confirm advance winch score)
  list(APPEND bittitan_audio "${bittitan_assets}/${cue}.wav")
endforeach()
add_custom_command(OUTPUT ${bittitan_audio}
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/audio.py" "${bittitan_assets}"
  DEPENDS audio.py VERBATIM)
set(bittitan_shaders)
foreach(shader IN LISTS BIRCH_SHADERS)
  get_filename_component(name "${shader}" NAME)
  set(copy "${bittitan_assets}/${name}")
  add_custom_command(OUTPUT "${copy}" COMMAND ${CMAKE_COMMAND} -E make_directory "${bittitan_assets}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${shader}" "${copy}" DEPENDS "${shader}" VERBATIM)
  list(APPEND bittitan_shaders "${copy}")
endforeach()
set(bittitan_tiles)
foreach(tile concrete paint steel floor oxide petrol)
  set(copy "${bittitan_assets}/${tile}.png")
  add_custom_command(OUTPUT "${copy}" COMMAND ${CMAKE_COMMAND} -E make_directory "${bittitan_assets}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/materials/${tile}.png" "${copy}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/materials/${tile}.png" VERBATIM)
  list(APPEND bittitan_tiles "${copy}")
endforeach()
add_custom_target(bittitan_assets DEPENDS ${bittitan_tiles} ${bittitan_shaders} ${bittitan_audio})
add_dependencies(bittitan_assets birch_shaders)
add_dependencies(bittitan bittitan_assets)
