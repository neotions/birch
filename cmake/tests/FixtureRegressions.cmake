# These binaries use sample worlds to test engine mechanics. Only run the
# scenario-specific cases when asked for the legacy suite. The two selections
# are complements so a new shared assertion runs by default.
set(player_scenarios "LaboratoryBuffs.HallAndPhysicalPads*:PlayerUiRelease.LaboratorySample*:GameplayEvents.LaboratoryLever*:LaboratoryEnvironment.*")
set(animation_scenarios "Animation.NightShade*:Behavior.LabUsesLua*")
if(check_engine)
  set(player_scenarios "-${player_scenarios}")
  set(animation_scenarios "-${animation_scenarios}")
endif()
birch_regression(player_release_tests DISCOVERY_MODE PRE_TEST TEST_FILTER "${player_scenarios}")
birch_regression(animation_tests DISCOVERY_MODE PRE_TEST TEST_FILTER "${animation_scenarios}")
target_link_libraries(animation_tests PRIVATE birch_render birch_content)
target_compile_definitions(animation_tests PRIVATE BIRCH_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
birch_target_options(animation_tests)
target_sources(player_release_tests PRIVATE tests/terrain_tool_input_tests.cpp tests/minimap_tests.cpp)
target_link_libraries(player_release_tests PRIVATE birch_preferences birch_sqlite birch_content birch_render SDL3::SDL3)
target_compile_definitions(player_release_tests PRIVATE BIRCH_HUD_VERSION="${BIRCH_HUD_VERSION}" BIRCH_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
  BIRCH_BINARY_DIR="${CMAKE_CURRENT_BINARY_DIR}")
birch_target_options(player_release_tests)
