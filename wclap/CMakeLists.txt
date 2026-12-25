# QDelay as a WCLAP, see circuit-forge/cmake/circuit-forge.cmake for the two configurations. It needs no submodules.
cmake_minimum_required(VERSION 3.25)
project(qdelay-wclap VERSION 1.2.3 LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CIRCUIT_FORGE "${CMAKE_CURRENT_LIST_DIR}/../../circuit-forge" CACHE PATH "circuit-forge checkout")

set(CIRCUIT_FORGE_JUCE_DEFINITIONS
    JucePlugin_Name="QDelay" JucePlugin_Desc="QDelay" JucePlugin_Manufacturer="Tilr"
    JucePlugin_VersionString="${PROJECT_VERSION}" JucePlugin_IsSynth=0 JucePlugin_WantsMidiInput=0
    JucePlugin_ProducesMidiOutput=0 JucePlugin_IsMidiEffect=0 JucePlugin_EditorRequiresKeyboardFocus=0)
include("${CIRCUIT_FORGE}/cmake/circuit-forge-juce.cmake")

set(ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
set(SRC "${ROOT}/src")
set(BUNDLE "${CMAKE_BINARY_DIR}/qdelay.wclap")
file(GLOB PRESETS "${ROOT}/resources/presets/*.xml")
circuit_forge_binary_data(BINARY_DATA BinaryData "${ROOT}/resources/Ubuntu-Medium.ttf" ${PRESETS})

file(GLOB DSP_SOURCES "${SRC}/dsp/*.cpp")
add_library(qdelay_processor OBJECT "${SRC}/PluginProcessor.cpp" "${SRC}/PresetMgr.cpp" ${DSP_SOURCES} ${BINARY_DATA})
target_include_directories(qdelay_processor PUBLIC "${CMAKE_CURRENT_LIST_DIR}" "${CMAKE_CURRENT_LIST_DIR}/shim"
    "${CMAKE_CURRENT_BINARY_DIR}/generated" "${SRC}")
target_compile_definitions(qdelay_processor PUBLIC PROJECT_VERSION="${PROJECT_VERSION}"
    $<$<NOT:$<STREQUAL:${CIRCUIT_FORGE_VARIANT},editor>>:QDELAY_HEADLESS=1>)
target_compile_options(qdelay_processor PRIVATE -w)
target_link_libraries(qdelay_processor PUBLIC circuit_forge_juce)

if(CIRCUIT_FORGE_VARIANT STREQUAL "editor")
    file(GLOB UI_SOURCES "${SRC}/ui/*.cpp")
    set(FONTS "${CIRCUIT_FORGE}/.toolchains/fonts/DejaVuSans.ttf" "${CIRCUIT_FORGE}/.toolchains/fonts/DejaVuSans-Bold.ttf")
    circuit_forge_binary_data(WEB_FONTS WebFonts ${FONTS})
    add_executable(qdelay_editor editor.cpp "${SRC}/PluginEditor.cpp" ${UI_SOURCES} ${WEB_FONTS})
    target_compile_options(qdelay_editor PRIVATE -w)
    target_link_libraries(qdelay_editor PRIVATE qdelay_processor)
    circuit_forge_editor(qdelay_editor BUNDLE "${BUNDLE}" PAGE "${CMAKE_CURRENT_LIST_DIR}/index.html")
else()
    add_executable(qdelay_module module.cpp "${CIRCUIT_FORGE}/modules/wclap_juce/plugin.cpp")
    target_link_libraries(qdelay_module PRIVATE qdelay_processor)
    circuit_forge_module(qdelay_module BUNDLE "${BUNDLE}")
    add_custom_command(TARGET qdelay_module POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy "${ROOT}/LICENSE" "${BUNDLE}/LICENSE" VERBATIM)
endif()
