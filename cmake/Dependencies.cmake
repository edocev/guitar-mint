# Pinned third-party sources, verified by SHA-256 and shared by every preset in .deps/.
# To upgrade: change commit + hash here, note it in docs/decisions/, update THIRD_PARTY.md.
function(rig_fetch name url sha256 out)
  string(SUBSTRING "${sha256}" 0 12 short)
  set(dir "${PROJECT_SOURCE_DIR}/.deps/${name}-${short}")
  if(NOT EXISTS "${dir}/.complete")
    file(MAKE_DIRECTORY "${PROJECT_SOURCE_DIR}/.deps")
    file(LOCK "${PROJECT_SOURCE_DIR}/.deps/lock" GUARD FUNCTION TIMEOUT 300)
    if(NOT EXISTS "${dir}/.complete")
      set(archive "${PROJECT_SOURCE_DIR}/.deps/${name}-${short}.tar.gz")
      message(STATUS "Fetching ${name}")
      file(DOWNLOAD "${url}" "${archive}" EXPECTED_HASH SHA256=${sha256} TLS_VERIFY ON)
      file(REMOVE_RECURSE "${dir}" "${dir}.tmp")
      file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${dir}.tmp")
      file(GLOB inner "${dir}.tmp/*")
      file(RENAME "${inner}" "${dir}")
      file(REMOVE_RECURSE "${dir}.tmp")
      file(REMOVE "${archive}")
      file(TOUCH "${dir}/.complete")
    endif()
  endif()
  set(${out} "${dir}" PARENT_SCOPE)
endfunction()

if(RIG_BUILD_APP)
  # JUCE 9.0.7
  rig_fetch(juce
    https://github.com/juce-framework/JUCE/archive/ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a.tar.gz
    3c9aff1431b167a504db8d1723a535eb6a8179058505eaa619f6043a715a3235 juce_dir)
  # JUCE builds its helper tool in a separate CMake run, which would otherwise pick the system default compiler
  # (GCC 9 on Ubuntu 20.04, too old for JUCE 9).
  set(ENV{CC} "${CMAKE_C_COMPILER}")
  set(ENV{CXX} "${CMAKE_CXX_COMPILER}")
  if(NOT DEFINED ENV{CMAKE_BUILD_PARALLEL_LEVEL})
    set(ENV{CMAKE_BUILD_PARALLEL_LEVEL} 4)
  endif()
  add_subdirectory("${juce_dir}" "${PROJECT_BINARY_DIR}/juce" EXCLUDE_FROM_ALL SYSTEM)
endif()

if(BUILD_TESTING)
  # Catch2 3.16.1
  rig_fetch(catch2
    https://github.com/catchorg/Catch2/archive/08092139210881f01a34e60c5f2fd6afa0ea4024.tar.gz
    c66daf9f31712f673ebdffb074c90b5d7e61ea50adc6a1d2db95e798af027940 catch2_dir)
  add_subdirectory("${catch2_dir}" "${PROJECT_BINARY_DIR}/catch2" EXCLUDE_FROM_ALL SYSTEM)
  list(APPEND CMAKE_MODULE_PATH "${catch2_dir}/extras")
endif()
