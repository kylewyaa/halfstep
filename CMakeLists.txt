cmake_minimum_required (VERSION 3.22)
set (CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Oldest macOS supported")
project (Halfstep VERSION 1.0.0 LANGUAGES C CXX)

set (CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")     # no separate runtime to install
set (CMAKE_CXX_STANDARD 20)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

# Set this to a local JUCE folder to skip the download
set (JUCE_DIR "" CACHE PATH "Path to an existing JUCE checkout")
option (HALFSTEP_TESTS "Build the test tools" OFF)

if (JUCE_DIR)
    add_subdirectory (${JUCE_DIR} JUCE)
else()
    include (FetchContent)
    FetchContent_Declare (JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.7
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable (JUCE)
endif()

set (formats VST3)
if (APPLE)
    list (APPEND formats AU)      # Logic and GarageBand
endif()

juce_add_plugin (Halfstep
    PRODUCT_NAME "Halfstep"
    COMPANY_NAME "Halfstep"
    BUNDLE_ID com.halfstep.halfstep
    PLUGIN_MANUFACTURER_CODE Hfst
    PLUGIN_CODE Hlf1
    FORMATS ${formats}
    VST3_CATEGORIES Fx Analyzer
    AU_MAIN_TYPE kAudioUnitType_Effect
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data (HalfstepAssets SOURCES
    Assets/SchibstedGrotesk-Regular.ttf
    Assets/SchibstedGrotesk-SemiBold.ttf)

target_sources (Halfstep PRIVATE
    Source/Analyser.cpp
    Source/Listener.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions (Halfstep PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries (Halfstep
    PRIVATE
        HalfstepAssets
        juce::juce_audio_formats
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if (HALFSTEP_TESTS)
    add_executable (detect Tests/detect.cpp Source/Analyser.cpp)

    juce_add_console_app (session_test)
    target_sources (session_test PRIVATE Tests/session.cpp)
    target_include_directories (session_test PRIVATE $<TARGET_PROPERTY:Halfstep,INCLUDE_DIRECTORIES>)
    target_compile_definitions (session_test PRIVATE $<TARGET_PROPERTY:Halfstep,COMPILE_DEFINITIONS>)
    target_link_libraries (session_test PRIVATE Halfstep HalfstepAssets juce::juce_audio_formats juce::juce_audio_utils)
endif()
