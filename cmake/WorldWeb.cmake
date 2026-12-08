# Configure with emcmake cmake -S . -B build/web -G Ninja -DCMAKE_BUILD_TYPE=Release
# and build with cmake --build build/web --target birch_world_web.
add_executable(birch_world_web app/web_main.cpp engine/src/draw_box.cpp)
target_link_libraries(birch_world_web PRIVATE birch_demo_worlds birch_world_play)
birch_target_options(birch_world_web)
foreach(target birch_world birch_physics birch_world_play birch_demo_worlds birch_world_web)
  target_compile_options(${target} PRIVATE -fexceptions)
endforeach()
set_target_properties(birch_world_web PROPERTIES OUTPUT_NAME birch SUFFIX ".js")
# Match the two native column workers. Reserve room for Jolt's scratch arena,
# column staging, and colliders. JS heap views can be refreshed after growth.
target_link_options(birch_world_web PRIVATE
  --no-entry -pthread -fexceptions -sPTHREAD_POOL_SIZE=2
  -sSTACK_SIZE=1048576 -sDEFAULT_PTHREAD_STACK_SIZE=1048576
  -sINITIAL_MEMORY=134217728 -sALLOW_MEMORY_GROWTH=1
  -sMODULARIZE=1 -sEXPORT_ES6=1 -sEXPORT_NAME=createBirch -sENVIRONMENT=web,worker
  -sFORCE_FILESYSTEM=1 -sEXPORTED_RUNTIME_METHODS=FS)

configure_file(web/index.html "${CMAKE_CURRENT_BINARY_DIR}/index.html" @ONLY)
foreach(asset web/play.js web/graphics.js web/game.css web/fonts/atkinson-hyperlegible-next.ttf
              third_party/licenses/AtkinsonHyperlegibleNext.txt
              engine/shaders/scene.frag third_party/licenses/Jolt.txt LICENSE)
  get_filename_component(name "${asset}" NAME)
  set(output "${CMAKE_CURRENT_BINARY_DIR}/${name}")
  add_custom_command(OUTPUT "${output}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/${asset}" "${output}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${asset}" VERBATIM)
  list(APPEND web_assets "${output}")
endforeach()
add_custom_target(birch_web_assets DEPENDS ${web_assets})
add_dependencies(birch_world_web birch_web_assets)

# The browser module embeds the SDK runtime and C/C++ libraries. Collect their
# notices from the same toolchain that supplies the linked objects.
set(web_notices "")
foreach(notice LICENSE system/lib/libc/musl/COPYRIGHT system/lib/libcxx/LICENSE.TXT
               system/lib/libcxxabi/LICENSE.TXT system/lib/compiler-rt/LICENSE.TXT
               system/lib/llvm-libc/LICENSE.TXT)
  set(source "${EMSCRIPTEN_ROOT_PATH}/${notice}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
  file(READ "${source}" notice_text)
  string(APPEND web_notices "Emscripten SDK • ${notice}\n\n${notice_text}\n\n")
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/WebRuntimeNotices.txt" CONTENT "${web_notices}")
