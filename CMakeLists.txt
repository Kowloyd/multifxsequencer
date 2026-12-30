cmake_minimum_required(VERSION 3.22)
project(SequencedMultiFX VERSION 0.1.0 LANGUAGES C CXX)

option(SMFX_BUILD_PLUGIN "Build VST3 / AU / Standalone with JUCE" ON)
option(SMFX_BUILD_TESTS "Build the test runner" ON)
option(SMFX_BUILD_TOOLS "Build the offline WAV renderer" ON)
set(SMFX_JUCE_PATH "" CACHE PATH "Local JUCE checkout (empty: download the pinned version)")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# ---- Core: plain C++20, no third-party code ----
add_library(smfx_core STATIC
  core/src/Engine.cpp core/src/Factory.cpp core/src/PresetLibrary.cpp core/src/Project.cpp
  core/src/Randomizer.cpp core/src/Sequencer.cpp core/src/State.cpp core/src/Voice.cpp
  core/src/dsp/Catalog.cpp
  core/src/dsp/engines/Bitcrusher.cpp core/src/dsp/engines/Compressor.cpp core/src/dsp/engines/Delay.cpp
  core/src/dsp/engines/Distortion.cpp core/src/dsp/engines/Dynamics.cpp core/src/dsp/engines/Experimental.cpp
  core/src/dsp/engines/Filter.cpp core/src/dsp/engines/Freeze.cpp core/src/dsp/engines/Granular.cpp
  core/src/dsp/engines/Modulation.cpp core/src/dsp/engines/Pitch.cpp core/src/dsp/engines/Reverb.cpp
  core/src/dsp/engines/RingMod.cpp core/src/dsp/engines/Spectral.cpp core/src/dsp/engines/Stutter.cpp
  core/src/dsp/engines/Tape.cpp)
target_include_directories(smfx_core PUBLIC core/include)
if(MSVC)
  target_compile_options(smfx_core PRIVATE /W4 /utf-8 /wd4458 /wd4244)
else()
  target_compile_options(smfx_core PRIVATE -Wall -Wextra)
endif()

if(SMFX_BUILD_TESTS)
  enable_testing()
  find_package(Threads REQUIRED)
  add_executable(smfx_tests tests/tests.cpp)
  target_link_libraries(smfx_tests PRIVATE smfx_core Threads::Threads)
  add_test(NAME smfx_tests COMMAND smfx_tests)
endif()
if(SMFX_BUILD_TOOLS)
  add_executable(smfx_render tools/render.cpp)
  target_link_libraries(smfx_render PRIVATE smfx_core)
endif()
if(SMFX_BUILD_PLUGIN)
  add_subdirectory(plugin)
  if(SMFX_BUILD_TESTS)
    juce_add_console_app(smfx_plugin_test PRODUCT_NAME smfx_plugin_test)
    target_sources(smfx_plugin_test PRIVATE tests/plugin_test.cpp plugin/src/PluginProcessor.cpp plugin/src/PluginEditor.cpp plugin/src/SequencerView.cpp plugin/src/Panels.cpp)
    target_compile_definitions(smfx_plugin_test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(smfx_plugin_test PRIVATE smfx_core juce::juce_audio_utils juce::juce_gui_basics juce::juce_recommended_config_flags)
    add_dependencies(smfx_plugin_test SequencedMultiFX_VST3)
    add_test(NAME smfx_plugin_test COMMAND smfx_plugin_test "$<GENEX_EVAL:$<TARGET_PROPERTY:SequencedMultiFX_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>")
  endif()
endif()
