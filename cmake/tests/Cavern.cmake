birch_cavern_network_tests()
birch_service_test(cavern "${BIRCH_CAVERN_VERSION}")
add_executable(dangerous_cavern_tests tests/dangerous_cavern_tests.cpp tests/cavern_encounter_tests.cpp tests/cavern_dungeon_reward_tests.cpp tests/cavern_layout_tests.cpp
  tests/cavern_skilling_tests.cpp tests/cavern_landing_tests.cpp tests/cavern_camera_tests.cpp
  tests/cavern_dialogue_tests.cpp
  tests/cavern_menu_tests.cpp)
target_sources(dangerous_cavern_tests PRIVATE tests/cavern_component_tests.cpp)
target_compile_definitions(dangerous_cavern_tests PRIVATE
  BIRCH_SOURCE_DIR="${CMAKE_SOURCE_DIR}" BIRCH_BINARY_DIR="${CMAKE_BINARY_DIR}")
target_link_libraries(dangerous_cavern_tests PRIVATE birch_cavern_world birch_shared_dangerous
  birch_preferences birch_audio birch_sqlite
  birch_save birch_render birch_demo_realms GTest::gtest_main)
target_compile_definitions(dangerous_cavern_tests PRIVATE BIRCH_HUD_VERSION="${BIRCH_HUD_VERSION}"
  BIRCH_CAVERN_TEST_PACK="${cavern_pack}" BIRCH_CAVERN_DUNGEON_TEST_PACK="${cavern_dungeon_pack}")
add_dependencies(dangerous_cavern_tests dangerous_cavern_pack cavern_dungeon_pack)
birch_target_options(dangerous_cavern_tests)
gtest_discover_tests(dangerous_cavern_tests)
if(BIRCH_GPU_TESTS)
  add_test(NAME cavern_trail-walk COMMAND dangerous_cavern --frames 1 --terrain-quality standard
    --cavern-preview trail-walk --audio-off)
  set_tests_properties(cavern_trail-walk PROPERTIES LABELS "gpu" TIMEOUT 120
    PASS_REGULAR_EXPRESSION "Preview walk complete")
  foreach(view fishery-walk ned-north ned-south fishery-shelf)
    add_test(NAME cavern_${view} COMMAND dangerous_cavern --frames 15 --cavern-preview ${view} --audio-off)
    set_tests_properties(cavern_${view} PROPERTIES LABELS "gpu" TIMEOUT 90)
  endforeach()
  foreach(view flux-bomb flux-burst)
    add_test(NAME cavern_${view} COMMAND dangerous_cavern --frames 1 --cavern-preview ${view} --audio-off)
    set_tests_properties(cavern_${view} PROPERTIES LABELS "gpu" TIMEOUT 90
      PASS_REGULAR_EXPRESSION "Flux Bomb landed with cooldown active")
  endforeach()
  foreach(view nell nell-offer nell-accept nell-journal)
    add_test(NAME cavern_${view} COMMAND dangerous_cavern --frames 15 --cavern-preview ${view}
      --preview-size 1051x495 --audio-off)
    set_tests_properties(cavern_${view} PROPERTIES LABELS "gpu" TIMEOUT 90
      PASS_REGULAR_EXPRESSION "High Water decision confirmed ${view}")
  endforeach()
  foreach(view loot loot-coins loot-all loot-bag loot-delete)
    add_test(NAME cavern_${view} COMMAND dangerous_cavern --frames 15 --cavern-preview ${view}
      --preview-size 1051x495 --audio-off)
    set_tests_properties(cavern_${view} PROPERTIES LABELS "gpu" TIMEOUT 90
      PASS_REGULAR_EXPRESSION "Chest selection confirmed ${view}")
  endforeach()
  add_test(NAME cavern_warm-iron COMMAND dangerous_cavern --frames 15 --cavern-preview warm-iron --audio-off)
  set_tests_properties(cavern_warm-iron PROPERTIES LABELS "gpu" TIMEOUT 90
    PASS_REGULAR_EXPRESSION "Rail interaction confirmed warm-iron")
endif()
if(WIN32 AND TARGET birch_cavern_campaign_client)
  # Solo and co-op must share one presentation; see scripts/check_cavern_presentation.py.
  add_test(NAME cavern_presentation_unity
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_cavern_presentation.py")
  add_test(NAME cavern_campaign_bootstrap
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tests/cavern_campaign_bootstrap.py"
      $<TARGET_FILE:dangerous_cavern>)
  set_tests_properties(cavern_campaign_bootstrap PROPERTIES TIMEOUT 150)
endif()
