# Independent client, like BitTitan. No changes to Fabric or the world host.
add_library(johnmon_game STATIC EXCLUDE_FROM_ALL world.cpp battle.cpp supplies.cpp save.cpp)
set_target_properties(johnmon_game PROPERTIES ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
target_link_libraries(johnmon_game PUBLIC birch_save)
birch_target_options(johnmon_game)
add_executable(johnmon EXCLUDE_FROM_ALL main.cpp visuals.cpp)
set_target_properties(johnmon PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
target_link_libraries(johnmon PRIVATE birch_render johnmon_game)
birch_target_options(johnmon)
set(assets "${CMAKE_BINARY_DIR}/$<CONFIG>/johnmon-assets")
foreach(shader IN LISTS BIRCH_SHADERS)
  get_filename_component(name "${shader}" NAME)
  add_custom_command(OUTPUT "${assets}/${name}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${assets}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${shader}" "${assets}/${name}"
    DEPENDS "${shader}" VERBATIM)
  list(APPEND johnmon_shaders "${assets}/${name}")
endforeach()
add_custom_target(johnmon_assets DEPENDS ${johnmon_shaders})
add_dependencies(johnmon_assets birch_shaders)
add_dependencies(johnmon johnmon_assets)

if(BUILD_TESTING)
  add_executable(johnmon_tests checks.cpp)
  set_target_properties(johnmon_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
  target_link_libraries(johnmon_tests PRIVATE johnmon_game GTest::gtest_main)
  birch_target_options(johnmon_tests)
  gtest_discover_tests(johnmon_tests)
endif()
