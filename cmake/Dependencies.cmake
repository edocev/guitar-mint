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

# Neural Amp Modeler 98e6836 (2026-12-17) and the Eigen commit it is developed with.
rig_fetch(nam
  https://github.com/sdatkinson/NeuralAmpModelerCore/archive/98e6836298529c130241c3a54fc990a2c841f3ec.tar.gz
  78bb9200775b2db303b4e998d430bb576a0bfd6d47ef6e4c42fba203336914d5 nam_dir)
rig_fetch(eigen
  https://gitlab.com/libeigen/eigen/-/archive/bc3b39870ecb690a623a3f49149a358b95c5781d/eigen-bc3b39870ecb690a623a3f49149a358b95c5781d.tar.gz
  5f6557d1aca6e959a4b955c55f2935261fd30de59c0c79e35bc6d5cbe1de22d1 eigen_dir)
# RNNoise 0.2 with its trained model
rig_fetch(rnnoise
  https://github.com/xiph/rnnoise/releases/download/v0.2/rnnoise-0.2.tar.gz
  90fce4b00b9ff24c08dbfe31b82ffd43bae383d85c5535676d28b0a2b11c0d37 rnnoise_dir)

# Both are neural networks and several times faster with the wide instructions of processors since about 2013.
# Chosen by what the building computer can do. Turn off to build for older ones.
include(CheckCXXSourceRuns)
check_cxx_source_runs("int main() { return __builtin_cpu_supports(\"avx2\") && __builtin_cpu_supports(\"fma\") ? 0 : 1; }"
  RIG_CPU_HAS_AVX2)
option(RIG_AVX2 "Use AVX2 and FMA for amp captures and the noise filter" ${RIG_CPU_HAS_AVX2})
add_library(rig_fast INTERFACE)
target_compile_options(rig_fast INTERFACE -O3 -w $<$<BOOL:${RIG_AVX2}>:-mavx2 -mfma>)

file(GLOB_RECURSE nam_sources "${nam_dir}/NAM/*.cpp")
add_library(nam STATIC EXCLUDE_FROM_ALL ${nam_sources})
target_compile_definitions(nam PUBLIC NAM_SAMPLE_FLOAT PRIVATE NAM_ENABLE_A2_FAST)
target_include_directories(nam SYSTEM PUBLIC "${nam_dir}" "${eigen_dir}" "${nam_dir}/Dependencies/nlohmann")
target_link_libraries(nam PRIVATE rig_fast)
target_compile_options(nam PUBLIC "SHELL:-include \"${CMAKE_CURRENT_LIST_DIR}/json_assert.h\"")
# Each kind of capture registers itself at start. Nothing refers to that code, so the linker would leave it out.
target_link_options(nam INTERFACE "LINKER:--whole-archive,$<TARGET_FILE:nam>,--no-whole-archive")

set(rnnoise_src "${rnnoise_dir}/src")
add_library(rnnoise STATIC EXCLUDE_FROM_ALL
  "${rnnoise_src}/denoise.c" "${rnnoise_src}/rnn.c" "${rnnoise_src}/pitch.c" "${rnnoise_src}/kiss_fft.c"
  "${rnnoise_src}/celt_lpc.c" "${rnnoise_src}/nnet.c" "${rnnoise_src}/nnet_default.c"
  "${rnnoise_src}/parse_lpcnet_weights.c" "${rnnoise_src}/rnnoise_data.c" "${rnnoise_src}/rnnoise_tables.c")
target_include_directories(rnnoise SYSTEM PUBLIC "${rnnoise_dir}/include" PRIVATE "${rnnoise_src}")
target_link_libraries(rnnoise PRIVATE rig_fast)
