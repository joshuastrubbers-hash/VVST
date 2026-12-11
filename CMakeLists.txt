cmake_minimum_required(VERSION 3.22)

if(APPLE)
    if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment version")
    endif()
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Build Universal Binary for Apple Silicon and Intel Macs")
    endif()
endif()

project(VVST VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Prefer local JUCE checkout in third_party/JUCE; fallback to FetchContent (JUCE 8.0.6 for macOS 15 / Xcode 16 & MSVC)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE/CMakeLists.txt")
    set(VVST_JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE")
    add_subdirectory("${VVST_JUCE_DIR}")
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.6
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(JUCE)
    set(VVST_JUCE_DIR "${juce_SOURCE_DIR}")
endif()

# Guard against JUCE 7.0.12 dead template constructor rejected by Clang 19+ / Apple Clang 16+
set(VVST_JUCE_API_HDR "${VVST_JUCE_DIR}/modules/juce_audio_processors/processors/juce_AudioPluginInstance.h")
if(EXISTS "${VVST_JUCE_API_HDR}")
    file(READ "${VVST_JUCE_API_HDR}" _juce_hdr_content)
    string(FIND "${_juce_hdr_content}" "AudioPluginInstance (const short channelLayoutList[numLayouts][2]) : AudioProcessor (channelLayoutList) {}" _bad_ctor_pos)
    if(NOT _bad_ctor_pos EQUAL -1)
        string(REPLACE
            "    template <size_t numLayouts>\n    AudioPluginInstance (const short channelLayoutList[numLayouts][2]) : AudioProcessor (channelLayoutList) {}"
            "    // Patched by VVST CMake for Clang 19+/Apple Clang 16+ strict two-phase lookup"
            _juce_hdr_patched "${_juce_hdr_content}")
        string(REPLACE
            "    template <size_t numLayouts>\r\n    AudioPluginInstance (const short channelLayoutList[numLayouts][2]) : AudioProcessor (channelLayoutList) {}"
            "    // Patched by VVST CMake for Clang 19+/Apple Clang 16+ strict two-phase lookup"
            _juce_hdr_patched "${_juce_hdr_patched}")
        file(WRITE "${VVST_JUCE_API_HDR}" "${_juce_hdr_patched}")
    endif()
endif()

# Shared source files for both VVST FX and VVST Synth
set(VVST_CORE_SOURCES
    Source/Common/PluginSpec.h
    Source/Common/PluginSpec.cpp
    Source/Common/ThemePresets.h
    Source/Common/ThemePresets.cpp
    Source/Common/StarterPresets.h
    Source/Common/StarterPresets.cpp
    Source/Common/GlobalConfig.h
    Source/Common/GlobalConfig.cpp
    Source/DSP/SafetyLimiter.h
    Source/DSP/AudioAnalysis.h
    Source/DSP/DspGraph.h
    Source/DSP/DspGraph.cpp
    Source/AI/GeminiClient.h
    Source/AI/GeminiClient.cpp
)

set(VVST_PLUGIN_SOURCES
    ${VVST_CORE_SOURCES}
    Source/Plugin/ParameterPool.h
    Source/Plugin/PluginProcessor.h
    Source/Plugin/PluginProcessor.cpp
    Source/Plugin/PluginEditor.h
    Source/Plugin/PluginEditor.cpp
    Source/UI/LookAndFeelVVST.h
    Source/UI/LookAndFeelVVST.cpp
    Source/UI/OscilloscopeComponent.h
    Source/UI/SpectrumComponent.h
    Source/UI/DynamicUiCanvas.h
    Source/UI/DynamicUiCanvas.cpp
    Source/UI/ChatSidebarComponent.h
    Source/UI/ChatSidebarComponent.cpp
    Source/UI/SettingsModalComponent.h
    Source/UI/InspectorModalComponent.h
)

if(APPLE)
    set(VVST_PLUGIN_FORMATS VST3 AU Standalone)
else()
    set(VVST_PLUGIN_FORMATS VST3 Standalone)
endif()

function(configure_vvst_target TARGET_NAME IS_SYNTH_FLAG PLUGIN_CODE_VAL PRODUCT_DISPLAY_NAME)
    juce_add_plugin(${TARGET_NAME}
        COMPANY_NAME "VVST Audio"
        BUNDLE_ID "com.vvstaudio.${TARGET_NAME}"
        IS_SYNTH ${IS_SYNTH_FLAG}
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE
        PLUGIN_MANUFACTURER_CODE Vvst
        PLUGIN_CODE ${PLUGIN_CODE_VAL}
        FORMATS ${VVST_PLUGIN_FORMATS}
        PRODUCT_NAME "${PRODUCT_DISPLAY_NAME}"
    )

    target_sources(${TARGET_NAME} PRIVATE ${VVST_PLUGIN_SOURCES})

    target_include_directories(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")

    target_compile_definitions(${TARGET_NAME}
        PUBLIC
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_VST3_CAN_REPLACE_VST2=0
            JUCE_DISPLAY_SPLASH_SCREEN=0
            JUCE_REPORT_APP_USAGE=0
            VVST_IS_SYNTH=$<IF:$<BOOL:${IS_SYNTH_FLAG}>,1,0>
            VVST_VERSION_STR="${PROJECT_VERSION}"
    )

    target_link_libraries(${TARGET_NAME}
        PRIVATE
            juce::juce_audio_utils
            juce::juce_audio_processors
            juce::juce_dsp
            juce::juce_gui_extra
        PUBLIC
            juce::juce_recommended_config_flags
    )

    if(NOT APPLE)
        target_link_libraries(${TARGET_NAME} PUBLIC juce::juce_recommended_lto_flags)
    endif()

    if(APPLE)
        target_compile_options(${TARGET_NAME} PRIVATE -include type_traits)
        foreach(SUB_TARGET ${TARGET_NAME}_VST3 ${TARGET_NAME}_AU ${TARGET_NAME}_Standalone)
            if(TARGET ${SUB_TARGET})
                target_compile_options(${SUB_TARGET} PRIVATE -include type_traits)
            endif()
        endforeach()
    endif()

    if(WIN32)
        target_link_libraries(${TARGET_NAME} PRIVATE winhttp)
        if(MINGW)
            # Statically link MinGW/libc++ runtime so VST3 DLLs load in FL Studio without extra DLLs
            target_link_options(${TARGET_NAME} PRIVATE -static -static-libgcc -static-libstdc++)
            target_compile_options(${TARGET_NAME} PRIVATE -include type_traits -Wno-unknown-pragmas -Wno-deprecated-declarations)
            # Apply static runtime flags to the VST3 and Standalone sub-targets as well
            foreach(SUB_TARGET ${TARGET_NAME}_VST3 ${TARGET_NAME}_Standalone)
                if(TARGET ${SUB_TARGET})
                    target_link_options(${SUB_TARGET} PRIVATE -static -static-libgcc -static-libstdc++)
                    target_compile_options(${SUB_TARGET} PRIVATE -include type_traits -Wno-unknown-pragmas -Wno-deprecated-declarations)
                    target_link_libraries(${SUB_TARGET} PRIVATE winhttp)
                endif()
            endforeach()
        endif()
    endif()
endfunction()

# 1) VVST FX (Audio Effect with MIDI input support for FL Studio Mixer)
configure_vvst_target(VVST_FX FALSE VvFx "VVST")

# 2) VVST Synth (Polyphonic MIDI Instrument for FL Studio Channel Rack)
configure_vvst_target(VVST_Synth TRUE VvSy "VVST Synth")

# 3) Unit Tests Executable (verifies DSP, 5-period oscilloscope, JSON persistence, manuals, presets)
juce_add_console_app(VVSTTests PRODUCT_NAME "VVSTTests")
target_sources(VVSTTests PRIVATE
    ${VVST_CORE_SOURCES}
    Tests/UnitTests.cpp
)
target_include_directories(VVSTTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")
target_compile_definitions(VVSTTests PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    VVST_IS_SYNTH=0
    VVST_VERSION_STR="${PROJECT_VERSION}"
)
target_link_libraries(VVSTTests
    PRIVATE
        juce::juce_core
        juce::juce_audio_basics
        juce::juce_dsp
        juce::juce_data_structures
        juce::juce_events
        juce::juce_graphics
)
if(APPLE)
    target_compile_options(VVSTTests PRIVATE -include type_traits)
endif()
if(WIN32)
    target_link_libraries(VVSTTests PRIVATE winhttp)
    if(MINGW)
        target_link_options(VVSTTests PRIVATE -static -static-libgcc -static-libstdc++)
        target_compile_options(VVSTTests PRIVATE -include type_traits -Wno-unknown-pragmas -Wno-deprecated-declarations)
    endif()
endif()
