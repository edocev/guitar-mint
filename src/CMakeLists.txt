add_library(rig_dsp STATIC dsp/core/Limiter.cpp dsp/core/Pitch.cpp dsp/core/SampleFormat.cpp dsp/core/Sanitise.cpp
  dsp/amp/Amp.cpp dsp/amp/BassAmp.cpp dsp/amp/Cabinet.cpp dsp/effects/Dirt.cpp dsp/effects/Dynamics.cpp dsp/effects/Movement.cpp
  dsp/effects/Space.cpp dsp/voice/Voice.cpp)
target_include_directories(rig_dsp PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rig_dsp PRIVATE rnnoise rig_warnings)

add_library(rig_engine STATIC engine/ActiveChannel.cpp engine/GuitarEngine.cpp engine/MicEngine.cpp engine/Music.cpp engine/Output.cpp engine/Rack.cpp)
target_link_libraries(rig_engine PUBLIC rig_dsp PRIVATE rig_warnings)

# Settings, presets and undo. Free of JUCE, so it is tested with sanitizers too.
add_library(rig_model STATIC app/Catalogue.cpp app/RigModel.cpp app/SingleInstance.cpp)
target_include_directories(rig_model PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rig_model PRIVATE rig_warnings)

# Sound cards and the desktop's sound server. Also free of JUCE.
find_package(ALSA REQUIRED)
find_library(RIG_PULSE pulse REQUIRED)
find_package(Threads REQUIRED)
add_library(rig_audio STATIC app/audio/Cards.cpp app/audio/MicStream.cpp app/audio/MusicStream.cpp app/audio/Session.cpp app/audio/SoundServer.cpp app/audio/Stream.cpp app/audio/SystemBus.cpp
  app/audio/VirtualMic.cpp  app/Apply.cpp app/files/Capture.cpp app/files/CaptureCheck.cpp)
target_link_libraries(rig_audio PUBLIC rig_engine rig_model PRIVATE nam ALSA::ALSA ${RIG_PULSE} Threads::Threads ${CMAKE_DL_LIBS} rig_warnings)

add_executable(card_check "${PROJECT_SOURCE_DIR}/tools/card-check/main.cpp")
target_link_libraries(card_check PRIVATE rig_audio rig_warnings)

add_executable(render "${PROJECT_SOURCE_DIR}/tools/render/main.cpp")
target_include_directories(render PRIVATE "${PROJECT_SOURCE_DIR}/tests/audio")
target_link_libraries(render PRIVATE rig_audio rig_warnings)

if(NOT RIG_BUILD_APP)
  return()
endif()

# JUCE compiled once, apart from our warning flags. Other targets use its headers through this library.
add_library(rig_juce STATIC)
target_link_libraries(rig_juce PRIVATE juce::juce_audio_devices juce::juce_audio_formats juce::juce_gui_basics
  juce::juce_gui_extra
  PUBLIC juce::juce_recommended_config_flags)
target_compile_definitions(rig_juce
  PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_JACK=0
  INTERFACE $<TARGET_PROPERTY:rig_juce,COMPILE_DEFINITIONS>)
target_include_directories(rig_juce SYSTEM INTERFACE $<TARGET_PROPERTY:rig_juce,INCLUDE_DIRECTORIES>)

add_library(rig_app STATIC app/AppInfo.cpp app/Autostart.cpp app/Preferences.cpp app/Sound.cpp app/SoundsFile.cpp
  app/files/CabinetFile.cpp)
target_link_libraries(rig_app PUBLIC rig_audio rig_model rig_juce PRIVATE rig_warnings)
target_compile_definitions(rig_app PRIVATE RIG_VERSION="${PROJECT_VERSION}" RIG_PRODUCT_NAME="${RIG_PRODUCT_NAME}")

juce_add_binary_data(rig_fonts HEADER_NAME RigFonts.h NAMESPACE rig::ui::fonts SOURCES
  "${PROJECT_SOURCE_DIR}/assets/fonts/SofiaSans.ttf"
  "${PROJECT_SOURCE_DIR}/assets/fonts/SofiaSansCondensed.ttf"
  "${PROJECT_SOURCE_DIR}/assets/fonts/SofiaSansExtraCondensed.ttf")

add_library(rig_ui STATIC ui/Look.cpp ui/Controls.cpp ui/PedalBoard.cpp ui/MicDesk.cpp ui/Screens.cpp ui/MainView.cpp
  ui/MainWindow.cpp)
target_link_libraries(rig_ui PUBLIC rig_app PRIVATE rig_fonts rig_warnings)

# The executable is the outermost layer: ui, plus the entry point.
juce_add_gui_app(guitar_mint PRODUCT_NAME "${RIG_PRODUCT_NAME}")
target_sources(guitar_mint PRIVATE ui/Main.cpp)
target_link_libraries(guitar_mint PRIVATE rig_ui rig_warnings)
