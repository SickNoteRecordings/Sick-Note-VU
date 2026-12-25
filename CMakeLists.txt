cmake_minimum_required(VERSION 3.22)
project(StudioVU VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(DEFINED JUCE_DIR_LOCAL)
  add_subdirectory(${JUCE_DIR_LOCAL} JUCE)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(StudioVU
  COMPANY_NAME "My Studio"
  PLUGIN_MANUFACTURER_CODE Msto
  PLUGIN_CODE Svu1
  FORMATS VST3 Standalone
  VST3_CATEGORIES Analyzer
  PRODUCT_NAME "Studio VU")

juce_add_binary_data(VuAssets SOURCES Source/logo.png Source/presents.png Source/Shrikhand-Regular.ttf)
set_target_properties(VuAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(StudioVU PRIVATE Source/Plugin.cpp)
target_compile_definitions(StudioVU PUBLIC
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(StudioVU
  PRIVATE VuAssets juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
