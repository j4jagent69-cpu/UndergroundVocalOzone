cmake_minimum_required(VERSION 3.22)

# ---------------------------------------------------------------------------
# Impostazioni di piattaforma (DEVONO stare prima di project())
# ---------------------------------------------------------------------------
# macOS: binario universale (Apple Silicon + Intel) e target minimo
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Architetture macOS")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Versione minima macOS")

# Windows: runtime MSVC statico (nessuna dipendenza da vcruntime.dll)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(UndergroundVocalOzone VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Tipo di build" FORCE)
endif()

# ---------------------------------------------------------------------------
# Opzioni
# ---------------------------------------------------------------------------
option(UVO_BUILD_STANDALONE "Compila anche l'app Standalone (utile per test)" OFF)
option(UVO_COPY_AFTER_BUILD "Copia il VST3 nella cartella di sistema dopo la build" OFF)
set(UVO_JUCE_TAG "8.0.10" CACHE STRING "Tag di JUCE da scaricare")

# ---------------------------------------------------------------------------
# JUCE 8 tramite FetchContent
# ---------------------------------------------------------------------------
include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        ${UVO_JUCE_TAG}
    GIT_SHALLOW    ON
    GIT_PROGRESS   ON
)
FetchContent_MakeAvailable(JUCE)

# ---------------------------------------------------------------------------
# Plugin
# ---------------------------------------------------------------------------
set(UVO_FORMATS VST3)
if(UVO_BUILD_STANDALONE)
    list(APPEND UVO_FORMATS Standalone)
endif()

juce_add_plugin(UndergroundVocalOzone
    COMPANY_NAME                "Underground Audio"
    BUNDLE_ID                   "com.undergroundaudio.undergroundvocalozone"
    PLUGIN_MANUFACTURER_CODE    Ugnd
    PLUGIN_CODE                 Uvoz
    FORMATS                     ${UVO_FORMATS}
    PRODUCT_NAME                "UndergroundVocalOzone"
    VST3_CATEGORIES             Fx Dynamics EQ
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     ${UVO_COPY_AFTER_BUILD}
)

# ---------------------------------------------------------------------------
# Sorgenti (tutti i .cpp/.h dentro Source/, anche nelle sottocartelle)
# ---------------------------------------------------------------------------
file(GLOB_RECURSE UVO_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h"
)

if(NOT UVO_SOURCES)
    message(FATAL_ERROR "Nessun file trovato in Source/. Aggiungi PluginProcessor.cpp e PluginEditor.cpp.")
endif()

target_sources(UndergroundVocalOzone PRIVATE ${UVO_SOURCES})

target_include_directories(UndergroundVocalOzone PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/Source"
)

# ---------------------------------------------------------------------------
# Definizioni JUCE
# ---------------------------------------------------------------------------
target_compile_definitions(UndergroundVocalOzone PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_MODAL_LOOPS_PERMITTED=0
)

# ---------------------------------------------------------------------------
# Moduli JUCE
# ---------------------------------------------------------------------------
target_link_libraries(UndergroundVocalOzone
    PRIVATE
        juce::juce_audio_utils      # include audio_processors, audio_basics, gui_basics...
        juce::juce_dsp              # filtri, FFT, oversampling, limiter, reverb
        juce::juce_graphics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# LTO solo in Release (juce_recommended_lto_flags) - disattivato in Debug
target_link_libraries(UndergroundVocalOzone PUBLIC
    $<$<CONFIG:Release>:juce::juce_recommended_lto_flags>
)

# Warning aggiuntivi in modo portabile
if(MSVC)
    target_compile_options(UndergroundVocalOzone PRIVATE /MP /permissive-)
endif()
