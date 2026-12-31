# Opt-in game. The existing release targets and install components stay independent.
set(BITTITAN_VERSION "0.23.4")
include(basin_sources.cmake)
add_library(bittitan_basin STATIC EXCLUDE_FROM_ALL ${BITTITAN_BASIN_SOURCES})
set_target_properties(bittitan_basin PROPERTIES ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
target_link_libraries(bittitan_basin PUBLIC birch_physics birch_net birch_identity)
if(BIRCH_DEDICATED_SERVER)
  # Arena geometry uses DrawList::box, independent of the SDL renderer.
  target_sources(bittitan_basin PRIVATE "${CMAKE_SOURCE_DIR}/engine/src/draw_box.cpp")
else()
  target_link_libraries(bittitan_basin PUBLIC birch_render)
endif()
birch_target_options(bittitan_basin)
if(BIRCH_DEDICATED_SERVER AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  # The shared maps and simulation implicitly convert many integer coordinates
  # and ticks to float. Keep these diagnostics visible on the Linux host.
  set_source_files_properties(${BITTITAN_BASIN_SOURCES}
    PROPERTIES COMPILE_OPTIONS -Wno-error=conversion)
endif()

add_executable(bittitan_host EXCLUDE_FROM_ALL host_main.cpp)
set_target_properties(bittitan_host PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
target_compile_definitions(bittitan_host PRIVATE BITTITAN_VERSION="${BITTITAN_VERSION}")
target_link_libraries(bittitan_host PRIVATE bittitan_basin)
birch_target_options(bittitan_host)
install(TARGETS bittitan_host RUNTIME DESTINATION . COMPONENT BitTitanHost EXCLUDE_FROM_ALL)
install(FILES HOSTING.md DESTINATION . COMPONENT BitTitanHost EXCLUDE_FROM_ALL)
if(WIN32 AND BUILD_TESTING)
  birch_service_test(bittitan "${BITTITAN_VERSION}")
endif()
if(BIRCH_GO_EXECUTABLE)
  if(BIRCH_DEDICATED_SERVER)
    set(helper "${CMAKE_BINARY_DIR}/bittitan_accounts")
    set(helper_target bittitan_dedicated_accounts)
    set(helper_component BitTitanHost)
  else()
    set(helper "${CMAKE_BINARY_DIR}/$<CONFIG>/bittitan_accounts.exe")
    set(helper_target bittitan_accounts)
    set(helper_component BitTitan)
  endif()
  set(account_vendor "${account_dir}/vendor")
  file(GLOB_RECURSE account_dependencies CONFIGURE_DEPENDS "${account_vendor}/*")
  add_custom_command(OUTPUT "${helper}"
    COMMAND ${CMAKE_COMMAND} -E env "CGO_ENABLED=0" "GOWORK=off" "GOPROXY=off" "GOTOOLCHAIN=local"
      "GOCACHE=${CMAKE_BINARY_DIR}/../go-cache"
      "${BIRCH_GO_EXECUTABLE}" build -mod=vendor -tags bittitan -trimpath -buildvcs=false
      "-ldflags=-X main.gameVersion=${BITTITAN_VERSION}" -o "${helper}" .
    WORKING_DIRECTORY "${account_dir}"
    DEPENDS ${account_sources} ${account_dependencies} "${account_dir}/go.mod" "${account_dir}/go.sum" CMakeLists.txt
    COMMENT "Building BitTitan's account service" VERBATIM)
  # Ninja reserves the output filename as a target in a single-config build.
  add_custom_target(${helper_target} DEPENDS "${helper}")
  add_dependencies(bittitan_host ${helper_target})
  install(PROGRAMS "${helper}" DESTINATION . COMPONENT ${helper_component} EXCLUDE_FROM_ALL)
  install(FILES "${account_dir}/GO-LICENSE.txt" DESTINATION third_party/go COMPONENT ${helper_component} EXCLUDE_FROM_ALL)
  install(DIRECTORY "${account_vendor}/" DESTINATION third_party/go COMPONENT ${helper_component}
    EXCLUDE_FROM_ALL FILES_MATCHING PATTERN "LICENSE" PATTERN "NOTICE")
endif()

if(BIRCH_DEDICATED_SERVER)
  install(FILES "${CMAKE_SOURCE_DIR}/LICENSE" "${CMAKE_SOURCE_DIR}/docs/THIRD_PARTY_NOTICES.md"
    DESTINATION . COMPONENT BitTitanHost EXCLUDE_FROM_ALL)
  install(DIRECTORY "${CMAKE_SOURCE_DIR}/third_party/licenses" DESTINATION third_party
    COMPONENT BitTitanHost EXCLUDE_FROM_ALL)
  return()
endif()

add_executable(bittitan EXCLUDE_FROM_ALL
  main.cpp play.cpp controls.cpp menu_pages.cpp visuals.cpp capture.cpp sound.cpp loadout.cpp
  game_checks.cpp control_replay.cpp controls_checks.cpp course_checks.cpp
  domination_controls_check.cpp)
set_target_properties(bittitan PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
target_compile_definitions(bittitan PRIVATE BITTITAN_VERSION="${BITTITAN_VERSION}" BIRCH_HUD_VERSION="${BIRCH_HUD_VERSION}" BIRCH_VERSION="${BIRCH_RELEASE_VERSION}")
target_link_libraries(bittitan PRIVATE bittitan_basin birch_audio_device birch_preferences birch_sqlite)
birch_target_options(bittitan)

# Keep run-from-anywhere assets next to this game's executable, in its own folder.
find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(discord_icon "${CMAKE_CURRENT_BINARY_DIR}/discord_icon.inc")
add_custom_command(OUTPUT "${discord_icon}"
  COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/art/discord_icon.py" "${discord_icon}"
  DEPENDS art/discord.svg art/discord_icon.py "${CMAKE_SOURCE_DIR}/scripts/generate_ui_icons.py"
  VERBATIM)
target_sources(bittitan PRIVATE "${discord_icon}")
target_include_directories(bittitan PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
set(bittitan_assets "${CMAKE_BINARY_DIR}/$<CONFIG>/bittitan-foundry-assets")
set(bittitan_audio)
foreach(cue ar ar2 ar3 smg smg2 smg3 sniper lmg lmg2 lmg3 dmr rocket vector orion sledge dart incoming
            rupture armor stomp boot boot2 boot3 tread tread2 tread3 pulse reload confirm advance winch score lurch boom
            sparrow rattler rattler2 rattler3 rundown hammer colossus thunder longbow
            acquire locked tracked urgent optics thermal expire spinup
            vector2 vector3 orion2 orion3 sledge2 sledge3 longbow2 longbow3 cab cabHeavy chip strike sniper2 sniper3
            shield-break pilot-hit pilot-kill pilot-headshot heavy-ar heavy-ar2 heavy-ar3 discharge capacitor capacitor2 capacitor3
            pistol pistol2 pistol3 geiger siren emp mortar napalm
            light-ar light-ar2 light-ar3 ion ion2 ion3 laser-core dive xm64 xm64-2 xm64-3
            model2097 model2097-2 model2097-3 f303b f303b-2 f303b-3 magnum magnum-2 magnum-3)
  list(APPEND bittitan_audio "${bittitan_assets}/${cue}.wav")
endforeach()
add_custom_command(OUTPUT ${bittitan_audio}
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/audio.py" "${bittitan_assets}"
  DEPENDS audio.py VERBATIM)
foreach(line recall bridge freight hold retreat eject grapple news1 news2 news3 launch debris)
  set(copy "${bittitan_assets}/hf-${line}.wav")
  set(source "${CMAKE_CURRENT_SOURCE_DIR}/radio/${line}.wav")
  add_custom_command(OUTPUT "${copy}" COMMAND ${CMAKE_COMMAND} -E make_directory "${bittitan_assets}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${source}" "${copy}" DEPENDS "${source}" VERBATIM)
  list(APPEND bittitan_audio "${copy}")
endforeach()
set(bittitan_shaders)
foreach(shader IN LISTS BIRCH_SHADERS)
  get_filename_component(name "${shader}" NAME)
  set(copy "${bittitan_assets}/${name}")
  add_custom_command(OUTPUT "${copy}" COMMAND ${CMAKE_COMMAND} -E make_directory "${bittitan_assets}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${shader}" "${copy}" DEPENDS "${shader}" VERBATIM)
  list(APPEND bittitan_shaders "${copy}")
endforeach()
set(bittitan_tiles)
foreach(tile concrete paint steel floor oxide petrol regolith basalt map-eden map-downtown map-basin map-range map-gauntlet map-heavenfall map-fissure map-olympus
             map-downtown-day map-roam map-uplink map-breakers)
  set(copy "${bittitan_assets}/${tile}.png")
  add_custom_command(OUTPUT "${copy}" COMMAND ${CMAKE_COMMAND} -E make_directory "${bittitan_assets}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/materials/${tile}.png" "${copy}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/materials/${tile}.png" VERBATIM)
  list(APPEND bittitan_tiles "${copy}")
endforeach()
add_custom_target(bittitan_assets DEPENDS ${bittitan_tiles} ${bittitan_shaders} ${bittitan_audio})
add_dependencies(bittitan_assets birch_shaders)
add_dependencies(bittitan bittitan_assets bittitan_host)

add_executable(bittitan_audio_study EXCLUDE_FROM_ALL "${CMAKE_SOURCE_DIR}/docs/research/bittitan/mix.cpp")
set_target_properties(bittitan_audio_study PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
target_link_libraries(bittitan_audio_study PRIVATE birch_audio)
birch_target_options(bittitan_audio_study)
add_dependencies(bittitan_audio_study bittitan_assets)

if(WIN32)
  # SDL uses the executable's first icon for the window as well as Explorer.
  target_sources(bittitan PRIVATE titan.rc)
  install(TARGETS bittitan RUNTIME DESTINATION . COMPONENT BitTitan EXCLUDE_FROM_ALL)
  install(FILES ${bittitan_tiles} ${bittitan_shaders} ${bittitan_audio}
    DESTINATION bittitan-foundry-assets COMPONENT BitTitan EXCLUDE_FROM_ALL)
  install(FILES README.md "${CMAKE_SOURCE_DIR}/LICENSE" "${CMAKE_SOURCE_DIR}/docs/THIRD_PARTY_NOTICES.md"
    DESTINATION . COMPONENT BitTitan EXCLUDE_FROM_ALL)
  install(DIRECTORY "${CMAKE_SOURCE_DIR}/third_party/licenses" DESTINATION third_party
    COMPONENT BitTitan EXCLUDE_FROM_ALL)
  install(FILES "${CMAKE_SOURCE_DIR}/third_party/dependencies.lock.json" DESTINATION third_party
    COMPONENT BitTitan EXCLUDE_FROM_ALL)
endif()
