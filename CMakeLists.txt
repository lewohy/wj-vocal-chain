cmake_minimum_required(VERSION 3.22)

# macOS는 유니버설 바이너리로 빌드함. project()보다 먼저 정해야 적용됨.
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")

# 릴리스 워크플로우가 태그(v1.2.3)에서 뽑은 값을 넘김. 로컬 빌드는 기본값을 씀.
set(REFVOX_VERSION "0.0.0" CACHE STRING "Plug-in version")
project(RefVox VERSION ${REFVOX_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

option(REFVOX_BUILD_TESTS "Build DSP and analysis tests" ON)
option(REFVOX_BUILD_TOOLS "Build the refvox-analyze command line tool" ON)
option(REFVOX_COPY_PLUGIN "Copy the VST3 to the user plug-in folder after building" OFF)
option(REFVOX_LTO "Use link-time optimisation for the plug-in in Release builds" ON)
set(REFVOX_JUCE_PATH "" CACHE PATH "Local JUCE checkout. Empty = download with FetchContent")

set(REFVOX_JUCE_TAG 9.0.7)

if(REFVOX_JUCE_PATH)
    add_subdirectory("${REFVOX_JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG ${REFVOX_JUCE_TAG}
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

# ---------------------------------------------------------------------------
# 분석 코드는 GUI 없이 CLI와 플러그인이 같이 씀.
add_library(RefVoxAnalysis INTERFACE)
target_sources(RefVoxAnalysis INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/source/analysis/AudioDecoder.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/analysis/ReferenceAnalyzer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/analysis/ReferenceProfile.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/analysis/VocalIsolator.cpp)
target_include_directories(RefVoxAnalysis INTERFACE source)
target_compile_features(RefVoxAnalysis INTERFACE cxx_std_20)
target_compile_definitions(RefVoxAnalysis INTERFACE
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)
target_link_libraries(RefVoxAnalysis INTERFACE
    juce::juce_core
    juce::juce_audio_basics
    juce::juce_audio_formats
    juce::juce_dsp)
# 소스에 한글 문자열이 있어 MSVC에서는 UTF-8을 명시해야 함.
target_compile_options(RefVoxAnalysis INTERFACE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

add_library(RefVoxCore INTERFACE)
target_sources(RefVoxCore INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/source/PluginEditor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/PluginProcessor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/analysis/MatchMapper.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/analysis/ReferenceMatchEngine.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/dsp/LinearPhaseEq.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/dsp/Stages.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/dsp/SpaceStage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/dsp/VocalChain.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/params/Parameters.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/presets/FactoryPresets.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/ui/Panels.cpp)
target_link_libraries(RefVoxCore INTERFACE
    RefVoxAnalysis
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_gui_basics
    juce::juce_recommended_config_flags)

# ---------------------------------------------------------------------------
juce_add_plugin(RefVox
    PRODUCT_NAME "RefVox"
    COMPANY_NAME "RefVox Audio"
    BUNDLE_ID com.refvoxaudio.refvox
    PLUGIN_MANUFACTURER_CODE Rvxa
    PLUGIN_CODE Rfv1
    FORMATS VST3
    VST3_CATEGORIES Fx Dynamics EQ
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD ${REFVOX_COPY_PLUGIN})
target_compile_definitions(RefVox PUBLIC
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(RefVox
    PRIVATE RefVoxCore
    PUBLIC juce::juce_recommended_warning_flags)
if(REFVOX_LTO)
    target_link_libraries(RefVox PUBLIC juce::juce_recommended_lto_flags)
endif()

if(REFVOX_BUILD_TOOLS)
    juce_add_console_app(refvox-analyze PRODUCT_NAME "refvox-analyze")
    target_sources(refvox-analyze PRIVATE tools/analyze/Main.cpp)
    target_link_libraries(refvox-analyze PRIVATE
        RefVoxAnalysis juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()

if(REFVOX_BUILD_TESTS)
    enable_testing()
    juce_add_console_app(RefVoxTests PRODUCT_NAME "RefVoxTests")
    target_sources(RefVoxTests PRIVATE
        tests/AnalysisTests.cpp
        tests/ChainTests.cpp
        tests/DspTests.cpp
        tests/Main.cpp)
    target_compile_definitions(RefVoxTests PRIVATE
        JucePlugin_Name="RefVox"
        JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(RefVoxTests PRIVATE RefVoxCore juce::juce_recommended_warning_flags)
    foreach(category dsp chain analysis)
        add_test(NAME refvox-${category} COMMAND RefVoxTests ${category})
    endforeach()
endif()
