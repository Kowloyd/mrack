cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")
project(MFModularRack VERSION 1.1.0 LANGUAGES C CXX)

# ---- Names: change these to rename the plug-in ----
set(MFR_NAME    "MF Modular Rack")
set(MFR_COMPANY "Personal")
option(MFR_BUILD_PLUGIN "Build the plug-in (needs JUCE)" ON)
option(MFR_BUILD_TESTS  "Build the tests" ON)
option(MFR_INSTALL      "Copy the plug-in into the user's plug-in folders after building" OFF)
set(MFR_JUCE_DIR "" CACHE PATH "Existing JUCE checkout; empty = download the pinned version")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# ---- DSP and patch core: plain C++17, no dependencies ----
add_library(mfr_core STATIC
  Core/Params.cpp Core/Patch.cpp Core/Randomiser.cpp Core/FactoryPresets.cpp Core/Engine.cpp Core/Modules/Modules.cpp)
set_target_properties(mfr_core PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden)
if(MSVC)
  target_compile_options(mfr_core PRIVATE /W3 /utf-8)
  target_compile_definitions(mfr_core PUBLIC _CRT_SECURE_NO_WARNINGS)
endif()

enable_testing()
if(MFR_BUILD_TESTS)
  add_executable(mfr_core_tests Tests/CoreTests.cpp)
  target_link_libraries(mfr_core_tests PRIVATE mfr_core)
  target_compile_definitions(mfr_core_tests PRIVATE _USE_MATH_DEFINES)
  add_test(NAME core COMMAND mfr_core_tests)
  find_package(Threads REQUIRED)
  add_executable(mfr_thread_test Tests/ThreadTest.cpp)
  target_link_libraries(mfr_thread_test PRIVATE mfr_core Threads::Threads)
  add_test(NAME threads COMMAND mfr_thread_test)
endif()

if(MFR_BUILD_PLUGIN)
  if(MFR_JUCE_DIR)
    add_subdirectory(${MFR_JUCE_DIR} juce EXCLUDE_FROM_ALL)
  else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.7 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
  endif()

  set(formats VST3 Standalone)
  if(APPLE)
    list(APPEND formats AU)
  endif()
  juce_add_plugin(MFRack
    PRODUCT_NAME "${MFR_NAME}" COMPANY_NAME "${MFR_COMPANY}" BUNDLE_ID "com.personal.mfmodularrack"
    PLUGIN_MANUFACTURER_CODE Pers PLUGIN_CODE Mfr1 FORMATS ${formats}
    IS_SYNTH FALSE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Filter Delay Modulation AU_MAIN_TYPE kAudioUnitType_Effect
    MICROPHONE_PERMISSION_ENABLED TRUE MICROPHONE_PERMISSION_TEXT "Audio input for the effects rack"
    COPY_PLUGIN_AFTER_BUILD ${MFR_INSTALL})
  set(MFR_PLUGIN_SOURCES
    Plugin/Processor.cpp Plugin/PresetManager.cpp GUI/Widgets.cpp GUI/Rack.cpp GUI/Dock.cpp GUI/Browser.cpp GUI/Editor.cpp)
  target_sources(MFRack PRIVATE ${MFR_PLUGIN_SOURCES})
  target_compile_definitions(MFRack PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_REPORT_APP_USAGE=0)
  if(MSVC)
    target_compile_options(MFRack PRIVATE /utf-8)
  endif()
  if(UNIX AND NOT APPLE)
    include(CheckIncludeFile)
    check_include_file(X11/extensions/Xrandr.h HAVE_XRANDR)
    check_include_file(alsa/asoundlib.h HAVE_ALSA)
    if(NOT HAVE_XRANDR)
      target_compile_definitions(MFRack PUBLIC JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_USE_XINPUT=0)
    endif()
    if(NOT HAVE_ALSA)
      target_compile_definitions(MFRack PUBLIC JUCE_ALSA=0)
    endif()
  endif()
  target_link_libraries(MFRack PRIVATE mfr_core juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

  if(MFR_BUILD_TESTS)
    juce_add_console_app(mfr_plugin_tests PRODUCT_NAME "mfr_plugin_tests")
    target_sources(mfr_plugin_tests PRIVATE Tests/PluginTests.cpp)
    target_compile_definitions(mfr_plugin_tests PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
      $<TARGET_PROPERTY:juce::juce_audio_utils,INTERFACE_COMPILE_DEFINITIONS>)
    target_link_libraries(mfr_plugin_tests PRIVATE MFRack mfr_core juce::juce_audio_utils)
    target_include_directories(mfr_plugin_tests PRIVATE $<TARGET_PROPERTY:MFRack,INCLUDE_DIRECTORIES>)
    add_dependencies(mfr_plugin_tests MFRack_VST3)
    get_target_property(mfr_vst3 MFRack_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
    add_test(NAME plugin COMMAND mfr_plugin_tests "${mfr_vst3}")
  endif()
endif()
