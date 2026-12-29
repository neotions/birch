add_executable(render_tests tests/render_tests.cpp tests/terrain_visual_stage_tests.cpp)
target_link_libraries(render_tests PRIVATE birch_demo_worlds birch_render birch_world_play)
target_compile_definitions(render_tests PRIVATE BIRCH_HUD_VERSION="${BIRCH_HUD_VERSION}")
add_dependencies(render_tests birch_shaders)
if(check_engine)
  add_test(NAME render COMMAND render_tests "${CMAKE_CURRENT_SOURCE_DIR}/engine/shaders"
    "${CMAKE_CURRENT_BINARY_DIR}/render-captures/$<CONFIG>")
  add_test(NAME terrain_visual_stage COMMAND render_tests "${CMAKE_CURRENT_SOURCE_DIR}/engine/shaders"
    "${CMAKE_CURRENT_BINARY_DIR}/render-captures/$<CONFIG>" --terrain-replacement)
  add_test(NAME render_lighting COMMAND render_tests "${CMAKE_CURRENT_SOURCE_DIR}/engine/shaders"
    "${CMAKE_CURRENT_BINARY_DIR}/render-captures/$<CONFIG>" --lighting)
  add_test(NAME render_antialiasing COMMAND render_tests "${CMAKE_CURRENT_SOURCE_DIR}/engine/shaders"
    "${CMAKE_CURRENT_BINARY_DIR}/render-captures/$<CONFIG>" --antialiasing)
  add_test(NAME render_graphics COMMAND render_tests "${CMAKE_CURRENT_SOURCE_DIR}/engine/shaders"
    "${CMAKE_CURRENT_BINARY_DIR}/render-captures/$<CONFIG>" --graphics)
  set_tests_properties(render terrain_visual_stage render_lighting render_antialiasing render_graphics
    PROPERTIES LABELS "gpu")
endif()
if(check_dc)
  target_compile_definitions(render_tests PRIVATE BIRCH_CAVERN_RENDER)
  add_test(NAME cavern_held_items COMMAND render_tests "${CMAKE_CURRENT_SOURCE_DIR}/engine/shaders"
    "${CMAKE_CURRENT_BINARY_DIR}/render-captures/$<CONFIG>" --held-items)
  set_tests_properties(cavern_held_items PROPERTIES LABELS gpu)
endif()
if(check_legacy)
  add_test(NAME mountain_vista_render COMMAND render_tests "${CMAKE_CURRENT_SOURCE_DIR}/engine/shaders"
    "${CMAKE_CURRENT_BINARY_DIR}/render-captures/$<CONFIG>" --vista)
  set_tests_properties(mountain_vista_render PROPERTIES LABELS gpu)
endif()
