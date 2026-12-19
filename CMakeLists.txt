cmake_minimum_required(VERSION 3.22)

# macOS: universal binary (Apple Silicon + Intel). Must be set before project().
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")

project(ZujkaSint VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

option(ZUJKA_BUILD_TOOLS "Build the offline render/snapshot tool" OFF)

# ---- JUCE ---------------------------------------------------------------
# Use a local checkout with -DJUCE_DIR=/path/to/JUCE, otherwise download it.
if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.15
        GIT_SHALLOW    ON)
    FetchContent_MakeAvailable(JUCE)
endif()

# ---- Resources (fonts) --------------------------------------------------
set(ZUJKA_RESOURCES
    Resources/Fonts/Montserrat-ExtraBold.ttf
    Resources/Fonts/Montserrat-Medium.ttf
    Resources/Fonts/Syne-Regular.ttf
    Resources/Fonts/Syne-ExtraBold.ttf
    Resources/logo.png)
juce_add_binary_data(ZujkaData NAMESPACE ZujkaBinary SOURCES ${ZUJKA_RESOURCES})
set_target_properties(ZujkaData PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(ZUJKA_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND ZUJKA_FORMATS AU)
endif()

juce_add_plugin(ZujkaSint
    COMPANY_NAME                "fiftyONE3"
    COMPANY_WEBSITE             ""
    BUNDLE_ID                   "com.fiftyone3.zujkasint"
    PRODUCT_NAME                "ZUJKA SINT"
    PLUGIN_MANUFACTURER_CODE    Ft51
    PLUGIN_CODE                 Zjks
    FORMATS                     ${ZUJKA_FORMATS}
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           TRUE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Instrument Synth
    AU_MAIN_TYPE                kAudioUnitType_MusicDevice
    DESCRIPTION                 "Analog-flavoured noise instrument")

set(ZUJKA_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/gui/ZujkaLookAndFeel.cpp)

target_sources(ZujkaSint PRIVATE ${ZUJKA_SOURCES})
target_include_directories(ZujkaSint PRIVATE Source)

set(ZUJKA_DEFINES
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_definitions(ZujkaSint PUBLIC ${ZUJKA_DEFINES})

target_link_libraries(ZujkaSint
    PRIVATE
        ZujkaData
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---- Offline tool: renders GUI snapshots and audio to verify the build ----
if(ZUJKA_BUILD_TOOLS)
    juce_add_console_app(ZujkaRender PRODUCT_NAME "ZujkaRender")
    target_sources(ZujkaRender PRIVATE tools/Render.cpp ${ZUJKA_SOURCES})
    target_include_directories(ZujkaRender PRIVATE Source)
    target_compile_definitions(ZujkaRender PRIVATE ${ZUJKA_DEFINES} ZUJKA_OFFLINE_TOOL=1)
    target_link_libraries(ZujkaRender PRIVATE
        ZujkaData juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

    # full validation: every parameter GUI/DSP/automation/MIDI learn/state + functional tests
    juce_add_console_app(ZujkaValidate PRODUCT_NAME "ZujkaValidate")
    target_sources(ZujkaValidate PRIVATE tools/Validate.cpp ${ZUJKA_SOURCES})
    target_include_directories(ZujkaValidate PRIVATE Source)
    target_compile_definitions(ZujkaValidate PRIVATE ${ZUJKA_DEFINES} ZUJKA_OFFLINE_TOOL=1)
    target_link_libraries(ZujkaValidate PRIVATE
        ZujkaData juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

    # scripted audio demo through the real plugin code
    juce_add_console_app(ZujkaDemo PRODUCT_NAME "ZujkaDemo")
    target_sources(ZujkaDemo PRIVATE tools/Demo.cpp ${ZUJKA_SOURCES})
    target_include_directories(ZujkaDemo PRIVATE Source)
    target_compile_definitions(ZujkaDemo PRIVATE ${ZUJKA_DEFINES} ZUJKA_OFFLINE_TOOL=1)
    target_link_libraries(ZujkaDemo PRIVATE
        ZujkaData juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
