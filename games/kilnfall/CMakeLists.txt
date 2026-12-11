# Opt-in game. The existing release targets and install components stay independent.
add_executable(kilnfall EXCLUDE_FROM_ALL main.cpp arena.cpp game.cpp visuals.cpp game_checks.cpp capture.cpp sound.cpp)
set_target_properties(kilnfall PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
target_compile_definitions(kilnfall PRIVATE KILNFALL_VERSION="0.4.1" BIRCH_HUD_VERSION="${BIRCH_HUD_VERSION}" BIRCH_VERSION="${BIRCH_RELEASE_VERSION}")
target_link_libraries(kilnfall PRIVATE birch_physics birch_render birch_audio_device birch_preferences birch_sqlite)
birch_target_options(kilnfall)

# Keep run-from-anywhere assets next to this game's executable, in its own folder.
find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(kilnfall_assets "${CMAKE_BINARY_DIR}/$<CONFIG>/kilnfall-foundry-assets")
set(kilnfall_audio)
foreach(cue discharge rupture sniper confirm)
  list(APPEND kilnfall_audio "${kilnfall_assets}/${cue}.wav")
endforeach()
add_custom_command(OUTPUT ${kilnfall_audio}
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/audio.py" "${kilnfall_assets}"
  DEPENDS audio.py VERBATIM)
set(kilnfall_shaders)
foreach(shader IN LISTS BIRCH_SHADERS)
  get_filename_component(name "${shader}" NAME)
  set(copy "${kilnfall_assets}/${name}")
  add_custom_command(OUTPUT "${copy}" COMMAND ${CMAKE_COMMAND} -E make_directory "${kilnfall_assets}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${shader}" "${copy}" DEPENDS "${shader}" VERBATIM)
  list(APPEND kilnfall_shaders "${copy}")
endforeach()
set(kilnfall_tiles)
foreach(tile concrete paint steel floor oxide petrol)
  set(copy "${kilnfall_assets}/${tile}.png")
  add_custom_command(OUTPUT "${copy}" COMMAND ${CMAKE_COMMAND} -E make_directory "${kilnfall_assets}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/materials/${tile}.png" "${copy}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/materials/${tile}.png" VERBATIM)
  list(APPEND kilnfall_tiles "${copy}")
endforeach()
add_custom_target(kilnfall_assets DEPENDS ${kilnfall_tiles} ${kilnfall_shaders} ${kilnfall_audio})
add_dependencies(kilnfall_assets birch_shaders)
add_dependencies(kilnfall kilnfall_assets)
