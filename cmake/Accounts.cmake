if(WIN32 OR BIRCH_DEDICATED_SERVER)
  # Go builds each game's service and is optional for Windows source builds.
  find_program(BIRCH_GO_EXECUTABLE go HINTS "C:/Program Files/Go/bin")
  if(BIRCH_DEDICATED_SERVER AND NOT BIRCH_GO_EXECUTABLE)
    message(FATAL_ERROR "The dedicated server requires Go 1.24 or later")
  endif()
  if(BIRCH_GO_EXECUTABLE)
    set(account_dir "${CMAKE_CURRENT_SOURCE_DIR}/services/dcaccounts")
    file(GLOB account_sources CONFIGURE_DEPENDS "${account_dir}/*.go")
    # Both helpers import the internal service packages. Avoid globbing vendor
    # into the Cavern build, which doesn't use the Bit Titans SQLite driver.
    file(GLOB_RECURSE account_internal CONFIGURE_DEPENDS "${account_dir}/internal/*.go")
    list(APPEND account_sources ${account_internal})
    list(FILTER account_sources EXCLUDE REGEX "_test[.]go$")
  endif()
endif()


function(birch_service_test game version)
  if(NOT BIRCH_GO_EXECUTABLE OR NOT WIN32)
    return()
  endif()
  if(game STREQUAL "bittitan")
    set(tags -tags bittitan)
    set(hosts "BITTITAN_TEST_NATIVE_HOST=$<TARGET_FILE:bittitan_host>")
  else()
    set(hosts "DC_TEST_NATIVE_HOST=$<TARGET_FILE:dangerous_cavern_host>"
      "DC_TEST_NATIVE_CLIENT=$<TARGET_FILE:cavern_campaign_network_tests>")
  endif()
  add_test(NAME ${game}_accounts COMMAND ${CMAKE_COMMAND} -E env
    "CGO_ENABLED=0" "GOWORK=off" "GOPROXY=off" "GOTOOLCHAIN=local"
    "GOCACHE=${CMAKE_BINARY_DIR}/../go-cache" ${hosts}
    "${BIRCH_GO_EXECUTABLE}" test -mod=vendor ${tags} -count=1 "-ldflags=-X main.gameVersion=${version}" ./...
    WORKING_DIRECTORY "${account_dir}")
  set_tests_properties(${game}_accounts PROPERTIES TIMEOUT 300)
endfunction()
