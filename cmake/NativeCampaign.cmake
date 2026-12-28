# The engine and desktop adapters do not depend on either campaign executable.
add_library(birch_cavern_world games/dangerous_cavern/world.cpp games/dangerous_cavern/knockwater_scene.cpp)
target_link_libraries(birch_cavern_world PUBLIC birch_world)
birch_target_options(birch_cavern_world)

set(BIRCH_CAVERN_APPROVED_PACKS "" CACHE PATH "Directory of approved Birch Brook and Knockwater packs")
if(NOT BIRCH_CAVERN_APPROVED_PACKS)
  add_executable(birch_pack_cavern EXCLUDE_FROM_ALL games/dangerous_cavern/pack_main.cpp)
  target_link_libraries(birch_pack_cavern PRIVATE birch_cavern_world)
  birch_target_options(birch_pack_cavern)
  add_executable(birch_pack_dungeon EXCLUDE_FROM_ALL games/dangerous_cavern/pack_dungeon_main.cpp)
  target_link_libraries(birch_pack_dungeon PRIVATE birch_cavern_world)
  birch_target_options(birch_pack_dungeon)
endif()

if(WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_library(birch_cavern_campaign games/dangerous_cavern/campaign_host.cpp)
  target_link_libraries(birch_cavern_campaign PUBLIC birch_net
    PRIVATE birch_shared_dangerous birch_cavern_world birch_content)
  birch_target_options(birch_cavern_campaign)
  add_executable(dangerous_cavern_host games/dangerous_cavern/campaign_main.cpp)
  target_compile_definitions(dangerous_cavern_host PRIVATE BIRCH_CAVERN_VERSION="${BIRCH_CAVERN_VERSION}")
  target_link_libraries(dangerous_cavern_host PRIVATE birch_cavern_campaign birch_identity)
  birch_target_options(dangerous_cavern_host)
  add_library(birch_cavern_campaign_client games/dangerous_cavern/campaign_client.cpp)
  target_link_libraries(birch_cavern_campaign_client PUBLIC birch_net PRIVATE birch_identity)
  birch_target_options(birch_cavern_campaign_client)
endif()

if(WIN32 OR BIRCH_DEDICATED_SERVER)
  # Go ships one service and is optional for Windows source builds.
  find_program(BIRCH_GO_EXECUTABLE go HINTS "C:/Program Files/Go/bin")
  if(BIRCH_DEDICATED_SERVER AND NOT BIRCH_GO_EXECUTABLE)
    message(FATAL_ERROR "The dedicated server requires Go 1.24 or later")
  endif()
  if(BIRCH_GO_EXECUTABLE)
    set(account_dir "${CMAKE_CURRENT_SOURCE_DIR}/services/dcaccounts")
    set(account_exe "${CMAKE_CURRENT_BINARY_DIR}")
    if(CMAKE_CONFIGURATION_TYPES)
      string(APPEND account_exe "/$<CONFIG>")
    endif()
    string(APPEND account_exe "/dangerous_cavern_accounts${CMAKE_EXECUTABLE_SUFFIX}")
    file(GLOB account_sources CONFIGURE_DEPENDS "${account_dir}/*.go")
    # Both helpers import the internal service packages. Avoid globbing vendor
    # into the Cavern build, which doesn't use the Bit Titans SQLite driver.
    file(GLOB_RECURSE account_internal CONFIGURE_DEPENDS "${account_dir}/internal/*.go")
    list(APPEND account_sources ${account_internal})
    list(FILTER account_sources EXCLUDE REGEX "_test[.]go$")
    add_custom_command(OUTPUT "${account_exe}"
      COMMAND ${CMAKE_COMMAND} -E env "CGO_ENABLED=0" "GOWORK=off" "GOPROXY=off" "GOTOOLCHAIN=local"
        "GOCACHE=${CMAKE_CURRENT_BINARY_DIR}/../go-cache"
        "${BIRCH_GO_EXECUTABLE}" build -trimpath -buildvcs=false
        "-ldflags=-X main.gameVersion=${BIRCH_CAVERN_VERSION}" -o "${account_exe}" .
      WORKING_DIRECTORY "${account_dir}"
      DEPENDS ${account_sources} "${account_dir}/go.mod" "${CMAKE_CURRENT_SOURCE_DIR}/CMakeLists.txt"
      COMMENT "Building Dangerous Cavern's session account service" VERBATIM)
    if(BIRCH_DEDICATED_SERVER)
      # Single-config Ninja puts the executable in the build root. Use a
      # different phony name so it cannot collide with the file output.
      add_custom_target(birch_dedicated_accounts DEPENDS "${account_exe}")
      set(account_component DangerousCavernHost)
      add_dependencies(dangerous_cavern_host birch_dedicated_accounts)
    else()
      add_custom_target(dangerous_cavern_accounts DEPENDS "${account_exe}")
      set(account_component DangerousCavern)
    endif()
    install(PROGRAMS "${account_exe}" DESTINATION . COMPONENT ${account_component} EXCLUDE_FROM_ALL)
    install(FILES "${account_dir}/GO-LICENSE.txt" DESTINATION third_party/go
      COMPONENT ${account_component} EXCLUDE_FROM_ALL)
  endif()
endif()

function(birch_cavern_packs)
  if(TARGET dangerous_cavern_host)
    set(cavern_pack_dir "$<TARGET_FILE_DIR:dangerous_cavern_host>/world-packs")
  else()
    set(cavern_pack_dir "$<TARGET_FILE_DIR:dangerous_cavern>/world-packs")
  endif()
  set(cavern_pack "${cavern_pack_dir}/dangerous-cavern.birchpack")
  set(cavern_dungeon_pack "${cavern_pack_dir}/cavern-vertical.birchpack")
  foreach(kind cavern dungeon)
    if(kind STREQUAL "cavern")
      set(target dangerous_cavern_pack)
      set(destination "${cavern_pack}")
      set(source dangerous-cavern.birchpack)
      set(bake_args bake "${destination}")
    else()
      set(target cavern_dungeon_pack)
      set(destination "${cavern_dungeon_pack}")
      set(source cavern-vertical.birchpack)
      set(bake_args "${destination}")
    endif()
    if(BIRCH_CAVERN_APPROVED_PACKS)
      set(input "${BIRCH_CAVERN_APPROVED_PACKS}/${source}")
      if(NOT EXISTS "${input}")
        message(FATAL_ERROR "Missing approved pack ${input}")
      endif()
      set(command ${CMAKE_COMMAND} -E copy_if_different "${input}" "${destination}")
      set(dependency "${input}")
    else()
      set(command "$<TARGET_FILE:birch_pack_${kind}>" ${bake_args})
      set(dependency birch_pack_${kind})
    endif()
    set(stamp "${CMAKE_CURRENT_BINARY_DIR}/world-pack-${kind}-$<CONFIG>.stamp")
    add_custom_command(OUTPUT "${stamp}"
      COMMAND ${CMAKE_COMMAND} -E make_directory "${cavern_pack_dir}"
      COMMAND ${command}
      COMMAND ${CMAKE_COMMAND} -E touch "${stamp}"
      DEPENDS ${dependency}
      COMMENT "Staging Dangerous Cavern's ${kind} pack" VERBATIM)
    add_custom_target(${target} DEPENDS "${stamp}")
  endforeach()
  if(TARGET dangerous_cavern_host)
    add_dependencies(dangerous_cavern_host dangerous_cavern_pack cavern_dungeon_pack)
  endif()
  if(BIRCH_DEDICATED_SERVER)
    install(TARGETS dangerous_cavern_host RUNTIME DESTINATION . COMPONENT DangerousCavernHost EXCLUDE_FROM_ALL)
    install(FILES "${cavern_pack}" "${cavern_dungeon_pack}" DESTINATION world-packs
      COMPONENT DangerousCavernHost EXCLUDE_FROM_ALL)
    install(FILES engine/assets/world_items.lua DESTINATION engine/assets
      COMPONENT DangerousCavernHost EXCLUDE_FROM_ALL)
    install(FILES LICENSE docs/THIRD_PARTY_NOTICES.md games/dangerous_cavern/HOSTING_LINUX.md DESTINATION .
      COMPONENT DangerousCavernHost EXCLUDE_FROM_ALL)
    install(FILES games/dangerous_cavern/multiplayer.example.json DESTINATION .
      COMPONENT DangerousCavernHost EXCLUDE_FROM_ALL)
    install(DIRECTORY third_party/licenses DESTINATION third_party COMPONENT DangerousCavernHost EXCLUDE_FROM_ALL)
  endif()
  set(cavern_pack "${cavern_pack}" PARENT_SCOPE)
  set(cavern_dungeon_pack "${cavern_dungeon_pack}" PARENT_SCOPE)
endfunction()

function(birch_cavern_network_tests)
  if(TARGET birch_cavern_campaign)
    add_executable(cavern_campaign_network_tests tests/cavern_campaign_network_tests.cpp)
    target_link_libraries(cavern_campaign_network_tests PRIVATE birch_cavern_campaign
      birch_cavern_campaign_client birch_identity GTest::gtest_main)
    target_compile_definitions(cavern_campaign_network_tests PRIVATE
      CAVERN_CAMPAIGN_PACK_DIR="$<TARGET_FILE_DIR:dangerous_cavern_host>/world-packs"
      CAVERN_CAMPAIGN_ASSETS="${CMAKE_CURRENT_SOURCE_DIR}")
    add_dependencies(cavern_campaign_network_tests dangerous_cavern_pack cavern_dungeon_pack)
    if(WIN32)
      add_executable(cavern_input_probe EXCLUDE_FROM_ALL docs/research/cavern_input_probe.cpp)
      target_include_directories(cavern_input_probe PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
      target_link_libraries(cavern_input_probe PRIVATE birch_cavern_campaign birch_cavern_campaign_client birch_identity)
      add_dependencies(cavern_input_probe dangerous_cavern_pack cavern_dungeon_pack)
      birch_target_options(cavern_input_probe)
    endif()
    birch_target_options(cavern_campaign_network_tests)
    add_test(NAME cavern_campaign_network COMMAND cavern_campaign_network_tests)
    set_tests_properties(cavern_campaign_network PROPERTIES TIMEOUT 300)
  endif()
endfunction()
