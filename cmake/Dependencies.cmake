# Immutable source pins live in third_party/dependencies.lock.json. Local archives
# are verified by FetchContent before extraction; downloads use exactly the same
# upstream bytes and hashes. No dependency has to be installed globally.
include_guard(GLOBAL)
include(FetchContent)
include("${CMAKE_CURRENT_LIST_DIR}/Platform.cmake")

get_filename_component(BIRCH_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
file(READ "${BIRCH_SOURCE_ROOT}/third_party/dependencies.lock.json" _birch_lock)

# A rootless Linux development prefix is optional. System installations remain
# usable on ordinary machines; scripts/bootstrap.py --linux-tools creates this.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND
   EXISTS "${BIRCH_SOURCE_ROOT}/.tools/sysroot/usr/include/X11/Xlib.h")
  list(PREPEND CMAKE_PREFIX_PATH "${BIRCH_SOURCE_ROOT}/.tools/sysroot/usr")
  list(PREPEND CMAKE_INCLUDE_PATH "${BIRCH_SOURCE_ROOT}/.tools/sysroot/usr/include")
  list(PREPEND CMAKE_LIBRARY_PATH "${BIRCH_SOURCE_ROOT}/.tools/sysroot/usr/lib/x86_64-linux-gnu")
endif()

function(birch_declare_dependency name source_subdir)
  string(JSON archive GET "${_birch_lock}" sources ${name} archive)
  string(JSON remote GET "${_birch_lock}" sources ${name} url)
  string(JSON hash GET "${_birch_lock}" sources ${name} sha256)
  set(local "${BIRCH_SOURCE_ROOT}/third_party/archives/${archive}")
  if(EXISTS "${local}")
    set(location "${local}")
  else()
    set(location "${remote}")
  endif()
  FetchContent_Declare(${name}
    URL "${location}"
    URL_HASH "SHA256=${hash}"
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR "${source_subdir}"
    SYSTEM)
endfunction()

# Conservative x86 baseline avoids binaries requiring the builder's AVX2 CPU.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(OVERRIDE_CXX_FLAGS OFF CACHE BOOL "" FORCE)
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
set(GENERATE_DEBUG_SYMBOLS OFF CACHE BOOL "" FORCE)
set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
set(ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(DOUBLE_PRECISION OFF CACHE BOOL "" FORCE)
set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
foreach(feature SSE4_1 SSE4_2 AVX AVX2 AVX512 LZCNT TZCNT F16C FMADD)
  set(USE_${feature} OFF CACHE BOOL "" FORCE)
endforeach()
birch_declare_dependency(jolt "Build")
FetchContent_MakeAvailable(jolt)

if(EMSCRIPTEN)
  # The World browser adapter owns WebGL and only needs Jolt from this file.
  return()
endif()

if(NOT BIRCH_DEDICATED_SERVER)
# SDL uses native Metal on macOS and Vulkan on Windows/Linux. Optional Linux backends are
# detected normally; absent development packages are not fabricated as features.
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
set(SDL_GPU ON CACHE BOOL "" FORCE)
if(APPLE)
  set(SDL_METAL ON CACHE BOOL "" FORCE)
  set(SDL_VULKAN OFF CACHE BOOL "" FORCE)
else()
  set(SDL_VULKAN ON CACHE BOOL "" FORCE)
endif()
birch_declare_dependency(sdl ".")
FetchContent_MakeAvailable(sdl)
endif()

# Upstream Lua is intentionally built from its C sources, excluding interpreter
# and compiler entry points. Keep it private to the bridge at the project level.
birch_declare_dependency(lua "birch-no-upstream-cmake")
FetchContent_MakeAvailable(lua)
file(GLOB _birch_lua_sources CONFIGURE_DEPENDS "${lua_SOURCE_DIR}/src/*.c")
list(REMOVE_ITEM _birch_lua_sources "${lua_SOURCE_DIR}/src/lua.c" "${lua_SOURCE_DIR}/src/luac.c")
add_library(birch_lua STATIC ${_birch_lua_sources})
add_library(Lua::Lua ALIAS birch_lua)
target_include_directories(birch_lua SYSTEM PUBLIC "${lua_SOURCE_DIR}/src")
set_target_properties(birch_lua PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(WIN32)
  # Lua's luaconf.h enables LUA_USE_WINDOWS from _WIN32. Do not define
  # LUA_BUILD_AS_DLL: Lua is embedded statically, including its public C ABI.
  if(MSVC)
    target_compile_definitions(birch_lua PRIVATE _CRT_SECURE_NO_WARNINGS)
  endif()
elseif(APPLE)
  target_compile_definitions(birch_lua PRIVATE LUA_USE_MACOSX)
elseif(UNIX)
  target_compile_definitions(birch_lua PRIVATE LUA_USE_POSIX LUA_USE_DLOPEN)
  target_link_libraries(birch_lua PUBLIC m ${CMAKE_DL_LIBS})
endif()

# sol2 is header-only. Avoid its upstream CMake's own Lua fetching and global
# CMAKE_PROJECT_INCLUDE hook; only the exact pinned headers are consumed.
birch_declare_dependency(sol2 "birch-no-upstream-cmake")
FetchContent_MakeAvailable(sol2)
add_library(birch_sol2 INTERFACE)
add_library(sol2::sol2 ALIAS birch_sol2)
target_include_directories(birch_sol2 SYSTEM INTERFACE "${sol2_SOURCE_DIR}/include")
target_link_libraries(birch_sol2 INTERFACE Lua::Lua)
target_compile_definitions(birch_sol2 INTERFACE SOL_ALL_SAFETIES_ON=1)

set(YAML_CPP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(YAML_CPP_BUILD_CONTRIB OFF CACHE BOOL "" FORCE)
set(YAML_CPP_INSTALL OFF CACHE BOOL "" FORCE)
set(YAML_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
birch_declare_dependency(yaml ".")
block()
  # yaml-cpp 0.8 declares 3.4, below the oldest policy level accepted by CMake 4.
  if(CMAKE_VERSION VERSION_GREATER_EQUAL 4 AND NOT DEFINED CMAKE_POLICY_VERSION_MINIMUM)
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
  endif()
  FetchContent_MakeAvailable(yaml)
endblock()

# Fail early if an upstream update changes CRT selection behind our back.
if(MSVC)
  foreach(dependency SDL3::SDL3 Jolt::Jolt Lua::Lua yaml-cpp::yaml-cpp)
    get_target_property(runtime ${dependency} MSVC_RUNTIME_LIBRARY)
    if(NOT runtime STREQUAL CMAKE_MSVC_RUNTIME_LIBRARY)
      message(FATAL_ERROR "${dependency} uses '${runtime}' instead of Birch's static MSVC runtime '${CMAKE_MSVC_RUNTIME_LIBRARY}'")
    endif()
  endforeach()
endif()

find_program(BIRCH_GLSLANG_VALIDATOR NAMES glslangValidator
  HINTS "${BIRCH_SOURCE_ROOT}/.tools/bin"
  DOC "Offline GLSL to SPIR-V shader compiler")
