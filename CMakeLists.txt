cmake_minimum_required(VERSION 3.22)
project(LixerKeys VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(LixerKeys
  COMPANY_NAME "Lixer"
  PRODUCT_NAME "LIXER KEYS"
  PLUGIN_MANUFACTURER_CODE Lixr
  PLUGIN_CODE Lxky
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  VST3_CATEGORIES Instrument Synth
  FORMATS VST3 Standalone)
target_sources(LixerKeys PRIVATE LixerKeys.cpp)
target_compile_definitions(LixerKeys PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(LixerKeys PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
