cmake_minimum_required(VERSION 3.22)

# Statische MSVC-Runtime: die fertige .exe läuft ohne extra VC++-Redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Versionsnummer kommt aus der Datei VERSION (wird von release.ps1 hochgezählt)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" APP_VERSION LIMIT_COUNT 1)
string(STRIP "${APP_VERSION}" APP_VERSION)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")

project(VocalChainHost VERSION ${APP_VERSION})

# Öffentliches GitHub-Repo, in dem die App nach Updates sucht (ohne Token)
set(VC_GITHUB_OWNER "Faderhaus-vst" CACHE STRING "GitHub-Organisation für Updates")
set(VC_GITHUB_REPO  "vocal-chain"  CACHE STRING "GitHub-Repo für Updates")

add_subdirectory(libs/JUCE)
include(design/DesignSystem.cmake)

set(VC_LINUX FALSE)
if(UNIX AND NOT APPLE)
    set(VC_LINUX TRUE)
endif()

juce_add_gui_app(VocalChainHost
    PRODUCT_NAME "Vocal Chain"
    COMPANY_NAME "Faderhaus"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.svg"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon_small.svg"
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL ${VC_LINUX})

# Icon für das Symbol im Infobereich
juce_add_binary_data(VocalChainData SOURCES Resources/icon_small.svg)

# Gemeinsames Designsystem (Schrift, Farben, Formen, Icons) + Kontrast-Test
design_system_add(VocalChainHost)
design_system_add_test()

target_sources(VocalChainHost
    PRIVATE
        Source/Main.cpp
        Source/AudioEngine.cpp
        Source/MainComponent.cpp
        Source/SettingsComponent.cpp
        Source/UpdateChecker.cpp
        Source/FaderhausLink.cpp
        $<IF:$<BOOL:${WIN32}>,Source/Platform.cpp,Source/PlatformLinux.cpp>
        Source/Lang.cpp
        # Faderhaus-Look (Handoff "Faderhaus-Apps": flach, Pillen, Karten als Flächen)
        Source/ui/FhKit.cpp
        Source/ui/FhLookAndFeel.cpp
        Source/ui/AppWidgets.cpp)

target_compile_definitions(VocalChainHost
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=$<BOOL:${VC_LINUX}>
        JUCE_LOAD_CURL_SYMBOLS_LAZILY=1
        JUCE_PLUGINHOST_VST3=1
        JUCE_PLUGINHOST_LADSPA=0
        JUCE_PLUGINHOST_VST=1
        JUCE_ASIO=$<BOOL:${WIN32}>
        JUCE_WASAPI=1
        JUCE_DIRECTSOUND=1
        VC_GITHUB_OWNER="${VC_GITHUB_OWNER}"
        VC_GITHUB_REPO="${VC_GITHUB_REPO}"
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:VocalChainHost,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:VocalChainHost,JUCE_VERSION>")

# VST2-Hosting (.dll-Plugins): JUCE braucht <pluginterfaces/vst2.x/aeffect(x).h>.
# Statt des nicht mehr erhältlichen Steinberg-SDKs nutzen wir FST (libs/FST, GPLv3),
# eingebunden über die Weiterleitungs-Header in Source/vst2.
#
# Zwei Korrekturen an FST, als Kopie im Build-Ordner (das Submodul bleibt unverändert):
#  1. MidiKeyName::keyName hat bei FST keine Größe ("char keyName[];"). JUCE legt die Struktur
#     auf dem Stack an, das braucht eine feste Größe (64 = kVstMaxNameLen).
#  2. PinProperties ist bei FST nur 80 Byte groß (Rest noch unbekannt). Echte Plugins löschen und
#     befüllen dort aber 128 Byte -> sie schreiben über JUCEs Stack-Puffer hinaus und die App
#     stürzt ab (0xC0000409). Darum 48 Byte Reserve anhängen.
#  3. SpeakerArrangement::speakers ist bei FST ein offenes Array ("speakers[]"). JUCE rechnet beim
#     Reservieren aber mit 8 bereits enthaltenen Lautsprechern -> zu kleiner Heap-Block, jedes
#     VST2-Plugin stürzt beim Laden ab (0xC0000374). Darum feste Größe 8.
set(FST_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libs/FST/fst")
set(FST_PATCHED_DIR "${CMAKE_CURRENT_BINARY_DIR}/fst-patched/fst")

if(NOT EXISTS "${FST_SOURCE_DIR}/fst.h")
    message(FATAL_ERROR "libs/FST fehlt. Bitte 'git submodule update --init' ausführen.")
endif()

file(READ "${FST_SOURCE_DIR}/fst.h" FST_HEADER)

function(fst_patch search replace)
    string(FIND "${FST_HEADER}" "${search}" pos)
    if(pos EQUAL -1)
        message(FATAL_ERROR "FST hat sich geändert: '${search}' nicht gefunden - Patch in CMakeLists.txt prüfen.")
    endif()
    string(REPLACE "${search}" "${replace}" patched "${FST_HEADER}")
    set(FST_HEADER "${patched}" PARENT_SCOPE)
endfunction()

fst_patch("char keyName[];" "char keyName[64];")
fst_patch("char shortLabel[8];" "char shortLabel[8]; char vocalChainReserved[48];")
fst_patch("t_fstSpeakerProperties speakers[];" "t_fstSpeakerProperties speakers[8];")
file(WRITE "${FST_PATCHED_DIR}/fst.h" "${FST_HEADER}")
configure_file("${FST_SOURCE_DIR}/aeffect.h"  "${FST_PATCHED_DIR}/aeffect.h"  COPYONLY)
configure_file("${FST_SOURCE_DIR}/aeffectx.h" "${FST_PATCHED_DIR}/aeffectx.h" COPYONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${FST_SOURCE_DIR}/fst.h")

target_include_directories(VocalChainHost
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Source/vst2"
        "${CMAKE_CURRENT_BINARY_DIR}/fst-patched")

# Quelltexte sind UTF-8 (Umlaute in der Oberfläche)
if(MSVC)
    target_compile_options(VocalChainHost PRIVATE /utf-8)
endif()

target_link_libraries(VocalChainHost
    PRIVATE
        VocalChainData
        juce::juce_audio_utils
        juce::juce_audio_processors
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# --- Routing-Test: bei "Abhören aus" kommt nichts auf hörbaren Ausgängen an (ohne echte Geräte) ---
juce_add_console_app(VocalChainRoutingTest PRODUCT_NAME "VocalChainRoutingTest")
target_sources(VocalChainRoutingTest PRIVATE Tests/RoutingTest.cpp Source/AudioEngine.cpp Source/Lang.cpp)
target_compile_definitions(VocalChainRoutingTest PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_PLUGINHOST_VST3=0
    JUCE_PLUGINHOST_VST=0
    JUCE_WASAPI=1)
if(MSVC)
    target_compile_options(VocalChainRoutingTest PRIVATE /utf-8)
endif()
target_link_libraries(VocalChainRoutingTest
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# Linux: Ton über PulseAudio/PipeWire (Source/PulseAudioDevices), HTTPS über libcurl
if(UNIX AND NOT APPLE)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(PULSE REQUIRED IMPORTED_TARGET libpulse)
    foreach(t VocalChainHost VocalChainRoutingTest)
        target_sources(${t} PRIVATE Source/PulseAudioDevices.cpp)
        target_link_libraries(${t} PRIVATE PkgConfig::PULSE)
    endforeach()
endif()

# --- Prüfung der Zweisprachigkeit ("keine fehlende Übersetzung"), läuft im Release-CI ---
juce_add_console_app(VocalChainI18nTest PRODUCT_NAME "VocalChainI18nTest")
target_sources(VocalChainI18nTest PRIVATE Tests/I18nTest.cpp Source/Lang.cpp)
target_compile_definitions(VocalChainI18nTest PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    I18N_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Source")
if(MSVC)
    target_compile_options(VocalChainI18nTest PRIVATE /utf-8)
endif()
target_link_libraries(VocalChainI18nTest
    PRIVATE
        juce::juce_core
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
