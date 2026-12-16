# Independent desktop demo. Reuse Birch's shipped shaders unchanged.
add_executable(exclusive_casino EXCLUDE_FROM_ALL main.cpp game.cpp floor.cpp patrons.cpp scene.cpp ui.cpp settings.cpp brawl.cpp)
set_target_properties(exclusive_casino PROPERTIES OUTPUT_NAME "Exclusive Casino"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
target_compile_definitions(exclusive_casino PRIVATE BIRCH_HUD_VERSION="${BIRCH_HUD_VERSION}" BIRCH_VERSION="${BIRCH_RELEASE_VERSION}")
target_link_libraries(exclusive_casino PRIVATE birch_render birch_physics birch_audio_device birch_preferences)
birch_target_options(exclusive_casino)
find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(assets "${CMAKE_BINARY_DIR}/$<CONFIG>/exclusive-casino-assets")
set(clips)
foreach(clip click reel wheel card win loss push stamp dice bell swish thump)
  list(APPEND clips "${assets}/${clip}.wav")
endforeach()
add_custom_command(OUTPUT ${clips}
  COMMAND ${CMAKE_COMMAND} -E make_directory "${assets}"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/sounds.py" "${assets}"
  DEPENDS sounds.py VERBATIM)
add_custom_target(exclusive_casino_assets
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${BIRCH_SHADERS} "${assets}"
  DEPENDS ${clips} birch_shaders VERBATIM)
add_dependencies(exclusive_casino exclusive_casino_assets)

if(BUILD_TESTING)
  add_executable(exclusive_casino_tests checks.cpp game.cpp floor.cpp patrons.cpp brawl.cpp)
  set_target_properties(exclusive_casino_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
  target_link_libraries(exclusive_casino_tests PRIVATE birch_physics GTest::gtest_main)
  birch_target_options(exclusive_casino_tests)
  add_test(NAME exclusive_casino_rules COMMAND exclusive_casino_tests)
endif()
