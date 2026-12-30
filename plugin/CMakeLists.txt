if(SMFX_JUCE_PATH)
  add_subdirectory("${SMFX_JUCE_PATH}" "${CMAKE_BINARY_DIR}/juce")
else()
  include(FetchContent)
  FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.15 GIT_SHALLOW ON)
  FetchContent_MakeAvailable(juce)
endif()

set(SMFX_FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND SMFX_FORMATS AU)
endif()

juce_add_plugin(SequencedMultiFX
  PRODUCT_NAME "Sequenced Multi-FX"
  COMPANY_NAME "SMFX"
  BUNDLE_ID com.smfx.sequencedmultifx
  PLUGIN_MANUFACTURER_CODE Smfx
  PLUGIN_CODE Sqfx
  FORMATS ${SMFX_FORMATS}
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT FALSE
  VST3_CATEGORIES Fx
  AU_MAIN_TYPE kAudioUnitType_MusicEffect
  MICROPHONE_PERMISSION_ENABLED TRUE
  MICROPHONE_PERMISSION_TEXT "Sequenced Multi-FX processes live audio input."
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(SequencedMultiFX PRIVATE src/PluginProcessor.cpp src/PluginEditor.cpp src/SequencerView.cpp src/Panels.cpp)
target_compile_definitions(SequencedMultiFX PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(SequencedMultiFX
  PRIVATE smfx_core juce::juce_audio_utils juce::juce_gui_basics
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
