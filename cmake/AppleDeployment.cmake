# Registered before project() through CMAKE_PROJECT_TOP_LEVEL_INCLUDES. CMake
# executes this after loading a supplied toolchain, but before enabling languages.
# That ordering preserves toolchain/cache/environment choices while ensuring the
# deployment target is available when Apple compiler checks initialize.
if(CMAKE_SYSTEM_NAME STREQUAL "Darwin" OR
   (NOT CMAKE_SYSTEM_NAME AND CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin"))
  if(NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET)
    if(DEFINED ENV{MACOSX_DEPLOYMENT_TARGET})
      set(CMAKE_OSX_DEPLOYMENT_TARGET "$ENV{MACOSX_DEPLOYMENT_TARGET}" CACHE STRING
        "Minimum macOS runtime version")
    else()
      # SDL GPU Metal itself supports 10.14; Birch's C++20 baseline is macOS 11.
      set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS runtime version")
    endif()
  endif()
endif()
