
cmake_minimum_required(VERSION 3.16)

project(
    Eisenpuls_Synth
    VERSION 1.0
    LANGUAGES CXX C
)

OPTION (WEBKIT2_GTK_VERSION "Which version of webkit to use")
option (NJOHRR_NATIVE_UI "Use the native JUCE C++ editor (native_ui/) instead of the WebView UI (patch/index.js)" ON)

# Link-time optimisation made the Windows and macOS builds run for hours (and time out): the DSP is one huge translation unit, there is nothing to gain across files
option (NJOHRR_LTO "Link-time optimisation for Release builds (very slow with the generated DSP)" OFF)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ${NJOHRR_LTO})
set(JUCE_ENABLE_MODULE_SOURCE_GROUPS ON)



if (JUCE_PATH)
    add_subdirectory(${JUCE_PATH} juce)
else()
    message (FATAL_ERROR "You must define the JUCE_PATH variable to point to your local JUCE folder")
endif()

if (${CMAKE_SYSTEM_NAME} MATCHES "Darwin")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15")
endif()

if (MSVC)
    add_compile_options (/Zc:__cplusplus)
endif()

if (${CMAKE_SYSTEM_NAME} MATCHES "Linux")
    if (NOT WEBKIT2_GTK_VERSION)
        find_package (PkgConfig REQUIRED)

        pkg_check_modules (package_to_be_found webkit2gtk-4.1 QUIET)

        if(package_to_be_found_FOUND)
            set (WEBKIT2_GTK_VERSION "webkit2gtk-4.1")
        else()
            set (WEBKIT2_GTK_VERSION "webkit2gtk-4.0")
        endif()
    endif()

    message ("Using webkit ${WEBKIT2_GTK_VERSION}")
endif()

juce_add_plugin(Njohrr
    FORMATS VST3
    DESCRIPTION "Njohrr synthesizer"
    PRODUCT_NAME "Njohrr"
    PLUGIN_NAME "Njohrr"
    BUNDLE_ID "dev.njohrr.synth"
    PLUGIN_CODE "Njsy"
    PLUGIN_MANUFACTURER_CODE "Njhr"
    COMPANY_NAME "Njohrr"
    COMPANY_WEBSITE ""
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    MICROPHONE_PERMISSION_ENABLED FALSE
    IS_SYNTH TRUE
    
)

juce_generate_juce_header(Njohrr)

add_compile_definitions (
    $<$<CONFIG:Debug>:DEBUG=1>
    $<$<CONFIG:Debug>:CMAJ_ENABLE_ALLOCATION_CHECKER=1>
    CMAJ_ENABLE_WEBVIEW_DEV_TOOLS=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_CURL=0
    CMAJOR_DLL=1
)

file(GLOB_RECURSE HEADERS
    include/*.h
)

target_sources(Njohrr PRIVATE
    cmajor_plugin.cpp
    ${HEADERS}
)

if (NJOHRR_NATIVE_UI)
    file(GLOB NJO_UI_SOURCES CONFIGURE_DEPENDS native_ui/*.cpp native_ui/pages/*.cpp)
    file(GLOB NJO_SF_SOURCES CONFIGURE_DEPENDS native_ui/sfdata/*.cpp native_ui/recdata/*.cpp)   # the factory SoundFonts and recorded samples (28 MB of data), only in the synth
    target_sources(Njohrr PRIVATE ${NJO_UI_SOURCES} ${NJO_SF_SOURCES})
    target_compile_definitions(Njohrr PRIVATE NJOHRR_NATIVE_UI=1)
    target_include_directories(Njohrr PRIVATE native_ui)
else()
    target_compile_definitions(Njohrr PRIVATE NJOHRR_NATIVE_UI=0)
endif()

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}/" FILES ${HEADERS})

target_compile_features(Njohrr PRIVATE cxx_std_17)

target_include_directories(Njohrr PRIVATE include include/choc)

target_link_libraries(Njohrr
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_formats
        $<$<AND:$<CXX_COMPILER_ID:GNU>,$<VERSION_LESS:$<CXX_COMPILER_VERSION>,9.0>>:stdc++fs>
)

if (${CMAKE_SYSTEM_NAME} MATCHES "Linux")
    find_package(PkgConfig REQUIRED)
    pkg_check_modules (GTK3 REQUIRED gtk+-3.0 IMPORTED_TARGET)
    pkg_check_modules (WEBKIT2 REQUIRED ${WEBKIT2_GTK_VERSION} IMPORTED_TARGET)
    target_link_libraries (Njohrr PUBLIC ${GTK3_LIBRARIES} ${WEBKIT2_LIBRARIES})
    target_include_directories(Njohrr PRIVATE ${GTK3_INCLUDE_DIRS} ${WEBKIT2_INCLUDE_DIRS})
endif()

# ---- Njohrr FX: the effects-only plugin (audio input, the three FX racks, native editor with only the FX page) ----
# The DSP comes from patch_fx/ (tools/fx/build_fxplugin.py) through tools/regen_plugin.sh -> cmajor_plugin_fx.cpp.
option (NJOHRR_BUILD_FX "Also build the effects-only plugin Njohrr FX" ON)

if (NJOHRR_BUILD_FX)
    juce_add_plugin(NjohrrFX
        FORMATS VST3
        DESCRIPTION "Njohrr effects"
        PRODUCT_NAME "Njohrr FX"
        PLUGIN_NAME "Njohrr FX"
        BUNDLE_ID "dev.njohrr.fx"
        PLUGIN_CODE "NjFX"
        PLUGIN_MANUFACTURER_CODE "Njhr"
        COMPANY_NAME "Njohrr"
        COMPANY_WEBSITE ""
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        MICROPHONE_PERMISSION_ENABLED FALSE
        IS_SYNTH FALSE
    )

    juce_generate_juce_header(NjohrrFX)

    file(GLOB NJO_FX_UI_SOURCES CONFIGURE_DEPENDS native_ui/*.cpp native_ui/pages/*.cpp)
    target_sources(NjohrrFX PRIVATE cmajor_plugin_fx.cpp ${HEADERS} ${NJO_FX_UI_SOURCES})
    target_compile_definitions(NjohrrFX PRIVATE NJOHRR_NATIVE_UI=1 NJOHRR_FX_ONLY=1 NJO_NO_SFDATA=1)
    target_compile_features(NjohrrFX PRIVATE cxx_std_17)
    target_include_directories(NjohrrFX PRIVATE include include/choc native_ui)

    target_link_libraries(NjohrrFX
        PRIVATE
            juce::juce_audio_utils
            juce::juce_audio_formats
            $<$<AND:$<CXX_COMPILER_ID:GNU>,$<VERSION_LESS:$<CXX_COMPILER_VERSION>,9.0>>:stdc++fs>
    )

    if (${CMAKE_SYSTEM_NAME} MATCHES "Linux")
        target_link_libraries (NjohrrFX PUBLIC ${GTK3_LIBRARIES} ${WEBKIT2_LIBRARIES})
        target_include_directories(NjohrrFX PRIVATE ${GTK3_INCLUDE_DIRS} ${WEBKIT2_INCLUDE_DIRS})
    endif()
endif()


# ---- Njohrr Modular: the synth with a patch matrix (Synth, Audio In, 16 effect modules, Out) instead of the fixed Main rack ----
# The DSP comes from patch_mod/ (tools/modular/build_modplugin.py) through tools/regen_plugin.sh -> cmajor_plugin_mod.cpp.
option (NJOHRR_BUILD_MODULAR "Also build the third plugin Njohrr Modular" ON)

if (NJOHRR_BUILD_MODULAR)
    juce_add_plugin(NjohrrModular
        FORMATS VST3
        DESCRIPTION "Njohrr modular"
        PRODUCT_NAME "Njohrr Modular"
        PLUGIN_NAME "Njohrr Modular"
        BUNDLE_ID "dev.njohrr.modular"
        PLUGIN_CODE "NjMD"
        PLUGIN_MANUFACTURER_CODE "Njhr"
        COMPANY_NAME "Njohrr"
        COMPANY_WEBSITE ""
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        MICROPHONE_PERMISSION_ENABLED FALSE
        IS_SYNTH TRUE
    )

    juce_generate_juce_header(NjohrrModular)

    file(GLOB NJO_MOD_UI_SOURCES CONFIGURE_DEPENDS native_ui/*.cpp native_ui/pages/*.cpp)
    target_sources(NjohrrModular PRIVATE cmajor_plugin_mod.cpp ${HEADERS} ${NJO_MOD_UI_SOURCES})
    target_compile_definitions(NjohrrModular PRIVATE NJOHRR_NATIVE_UI=1 NJOHRR_MODULAR=1 NJO_NO_SFDATA=1)
    target_compile_features(NjohrrModular PRIVATE cxx_std_17)
    target_include_directories(NjohrrModular PRIVATE include include/choc native_ui)

    target_link_libraries(NjohrrModular
        PRIVATE
            juce::juce_audio_utils
            juce::juce_audio_formats
            $<$<AND:$<CXX_COMPILER_ID:GNU>,$<VERSION_LESS:$<CXX_COMPILER_VERSION>,9.0>>:stdc++fs>
    )

    if (${CMAKE_SYSTEM_NAME} MATCHES "Linux")
        target_link_libraries (NjohrrModular PUBLIC ${GTK3_LIBRARIES} ${WEBKIT2_LIBRARIES})
        target_include_directories(NjohrrModular PRIVATE ${GTK3_INCLUDE_DIRS} ${WEBKIT2_INCLUDE_DIRS})
    endif()
endif()
