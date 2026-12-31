include(Catch)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_executable(rig_tests unit/SanitiseTest.cpp unit/CoreTest.cpp unit/ActiveChannelTest.cpp unit/RigModelTest.cpp
  unit/AudioTest.cpp audio/EffectsTest.cpp audio/AmpTest.cpp audio/BassTest.cpp audio/PitchTest.cpp audio/MicTest.cpp audio/MusicTest.cpp audio/CaptureTest.cpp audio/RackTest.cpp)
target_compile_definitions(rig_tests PRIVATE RIG_NAM_EXAMPLES="${nam_dir}/example_models")
target_include_directories(rig_tests PRIVATE audio)
target_link_libraries(rig_tests PRIVATE nam rig_audio rig_model rig_warnings Catch2::Catch2WithMain)
catch_discover_tests(rig_tests)

add_test(NAME layers COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/scripts/check_layers.py")
add_test(NAME private-data COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/scripts/check_private.py")

if(RIG_BUILD_APP)
  # Presses the real controls. Set RIG_SHOTS=<folder> to also save pictures of every screen.
  add_executable(rig_ui_tests ui/InterfaceTest.cpp)
  target_link_libraries(rig_ui_tests PRIVATE rig_ui rig_warnings Catch2::Catch2)
  catch_discover_tests(rig_ui_tests PROPERTIES LABELS gui TIMEOUT 60)
  add_test(NAME app-opens COMMAND guitar_mint --smoke-test)
  set_tests_properties(app-opens PROPERTIES TIMEOUT 20 LABELS gui)
endif()

# Each canary breaks a rule on purpose. The test passes only if the sanitizer reports that exact fault.
function(rig_canary name report)
  add_executable(canary_${name} canary/${name}.cpp)
  target_link_libraries(canary_${name} PRIVATE rig_dsp)
  add_test(NAME canary-${name} COMMAND canary_${name})
  set_tests_properties(canary-${name} PROPERTIES PASS_REGULAR_EXPRESSION "${report}")
endfunction()
if(RIG_SANITIZE MATCHES "address")
  rig_canary(address "AddressSanitizer: heap-use-after-free")
endif()
if(RIG_SANITIZE MATCHES "undefined")
  rig_canary(undefined "signed integer overflow")
endif()
if(RIG_SANITIZE MATCHES "realtime")
  rig_canary(realtime "RealtimeSanitizer: unsafe-library-call")
endif()
