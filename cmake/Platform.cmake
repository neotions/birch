include_guard(GLOBAL)

# Keep every statically linked dependency on the same CRT. A Release Windows
# package must not silently depend on a separately installed VC redistributable.
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  set(USE_STATIC_MSVC_RUNTIME_LIBRARY ON CACHE BOOL "" FORCE)
  set(YAML_MSVC_SHARED_RT OFF CACHE BOOL "" FORCE)
endif()

option(BIRCH_SANITIZE "Enable address and undefined behavior sanitizers" OFF)
option(BIRCH_GPU_TESTS "Register graphics tests (requires a working GPU and display backend)" OFF)
if(BIRCH_SANITIZE AND (WIN32 OR NOT CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$"))
  message(FATAL_ERROR "BIRCH_SANITIZE requires GCC/Clang on Linux or macOS; use windows-debug on Windows")
endif()

function(birch_target_options target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /WX /permissive- /Zc:__cplusplus /utf-8)
    target_compile_definitions(${target} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror)
  endif()
  if(BIRCH_SANITIZE)
    target_compile_options(${target} PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
    target_link_options(${target} PUBLIC -fsanitize=address,undefined)
  endif()
endfunction()
