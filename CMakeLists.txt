cmake_minimum_required(VERSION 3.22)

project(KILN VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Apple Silicon by default; pass -DKILN_UNIVERSAL=ON for an arm64 + x86_64 build.
if(APPLE)
    option(KILN_UNIVERSAL "Build a universal (arm64 + x86_64) binary" OFF)
    if(KILN_UNIVERSAL)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    elseif(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}" CACHE STRING "" FORCE)
    endif()
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
endif()

# JUCE: use a local checkout if given (-DKILN_JUCE_PATH=/path/to/JUCE), otherwise fetch it.
set(KILN_JUCE_PATH "" CACHE PATH "Path to a local JUCE checkout")
if(KILN_JUCE_PATH AND EXISTS "${KILN_JUCE_PATH}/CMakeLists.txt")
    add_subdirectory("${KILN_JUCE_PATH}" JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.7
        GIT_SHALLOW TRUE
        # adds HostProvidedContextMenu::addPluginItem ("Type value" in the DAW's right-click menu)
        PATCH_COMMAND git apply --ignore-whitespace "${CMAKE_CURRENT_SOURCE_DIR}/packaging/juce-patches/host-menu-plugin-items.patch"
        UPDATE_DISCONNECTED TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(KILN_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND KILN_FORMATS AU)
endif()
# Off by default: build_mac.sh installs the plug-ins itself (and fixes folder permissions),
# so a locked plug-in folder can never fail the build.
option(KILN_COPY_AFTER_BUILD "Copy plug-ins into the user plug-in folders after building" OFF)

# Side-by-side build: a separate plug-in identity ("KILN Update") so a test build can sit
# next to the released Kiln in a DAW without the host treating them as the same plug-in.
option(KILN_SIDE_BY_SIDE "Build as 'KILN Update' with its own plug-in ID" OFF)
if(KILN_SIDE_BY_SIDE)
    set(KILN_PRODUCT_NAME "KILN Update")
    set(KILN_PLUGIN_CODE Kiup)
    set(KILN_BUNDLE_ID "art.velvetripple.kiln.update")
else()
    set(KILN_PRODUCT_NAME "Kiln")
    set(KILN_PLUGIN_CODE Kiln)
    set(KILN_BUNDLE_ID "art.velvetripple.kiln")
endif()

juce_add_plugin(Kiln
    COMPANY_NAME "Velvet Ripple"
    COMPANY_WEBSITE "https://velvetripple.art"
    COMPANY_COPYRIGHT "Copyright (C) 2026 Vrishabh Gupta (Velvet Ripple). AGPLv3."
    BUNDLE_ID "${KILN_BUNDLE_ID}"
    PLUGIN_MANUFACTURER_CODE Vrip
    PLUGIN_CODE ${KILN_PLUGIN_CODE}
    FORMATS ${KILN_FORMATS}
    PRODUCT_NAME "${KILN_PRODUCT_NAME}"
    DESCRIPTION "Five-circuit analog saturator by Velvet Ripple"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Distortion
    COPY_PLUGIN_AFTER_BUILD ${KILN_COPY_AFTER_BUILD}
    HARDENED_RUNTIME_ENABLED FALSE)

# The four Velvet Ripple typefaces (SIL OFL 1.1), embedded so the UI looks the same everywhere.
juce_add_binary_data(KilnBinaryData SOURCES
    resources/fonts/Gloock-Regular.ttf
    resources/fonts/Boldonse-Regular.ttf
    resources/fonts/InstrumentSans-Regular.ttf
    resources/fonts/InstrumentSans-Medium.ttf
    resources/fonts/GeistMono-Regular.ttf)

target_sources(Kiln PRIVATE
    source/PluginProcessor.cpp
    source/PluginEditor.cpp
    source/ui/VRComponents.cpp)

target_include_directories(Kiln PRIVATE source source/dsp)

target_compile_definitions(Kiln PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Kiln
    PRIVATE
        KilnBinaryData
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Dev only: headless GUI snapshot tool (renders the editor to a PNG).
option(KILN_BUILD_SNAPSHOT "Build the headless GUI snapshot tool" OFF)
if(KILN_BUILD_SNAPSHOT)
    juce_add_console_app(KilnSnapshot PRODUCT_NAME "KilnSnapshot")
    target_sources(KilnSnapshot PRIVATE tools/snapshot/main.cpp source/PluginProcessor.cpp source/PluginEditor.cpp source/ui/VRComponents.cpp)
    target_include_directories(KilnSnapshot PRIVATE source source/dsp)
    target_compile_definitions(KilnSnapshot PRIVATE JucePlugin_Name="Kiln" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(KilnSnapshot PRIVATE KilnBinaryData juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
