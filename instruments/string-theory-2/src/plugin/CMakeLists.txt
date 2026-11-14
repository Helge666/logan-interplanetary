# Every build copies the VST3 to a deploy folder: on Windows <repo>/deploy, which the system VST3 folder
# links to (README, "Testing in a DAW"); on Linux JUCE's default ~/.vst3.
if(WIN32)
    set(LOGAN_VST3_COPY_DIR "${PROJECT_SOURCE_DIR}/deploy")
else()
    set(LOGAN_VST3_COPY_DIR "$ENV{HOME}/.vst3")
endif()

juce_add_plugin(StringTheory2
    PRODUCT_NAME "String Theory II"
    COMPANY_NAME "LOGAN Interplanetary"
    BUNDLE_ID "de.logan-interplanetary.string-theory-2"
    # The two codes make the VST3 class id: never change them, hosts and saved projects find the
    # plugin by it. LgIp is the maker code of all LOGAN Interplanetary plugins (as in Drumship One).
    PLUGIN_MANUFACTURER_CODE LgIp
    PLUGIN_CODE LSt2
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
    VST3_COPY_DIR "${LOGAN_VST3_COPY_DIR}"
    VST3_CATEGORIES Instrument Synth
    NEEDS_WEBVIEW2 ${LOGAN_WEB_UI}
    NEEDS_WEB_BROWSER ${LOGAN_WEB_UI})

target_sources(StringTheory2 PRIVATE
    PluginProcessor.cpp
    PluginEditor.cpp
    Parameters.cpp
    Presets.cpp)

if(LOGAN_WEB_UI)
    # The web GUI (ui/) and JUCE's JavaScript bridge, embedded and served by file name.
    file(GLOB_RECURSE LOGAN_UI_FILES CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/ui/*")
    juce_add_binary_data(LoganUiData NAMESPACE LoganUi HEADER_NAME LoganUiData.h SOURCES
        ${LOGAN_UI_FILES}
        "${juce_SOURCE_DIR}/modules/juce_gui_extra/native/javascript/index.js"
        "${juce_SOURCE_DIR}/modules/juce_gui_extra/native/javascript/check_native_interop.js")
    target_link_libraries(StringTheory2 PRIVATE LoganUiData)
    if(WIN32)
        target_compile_definitions(StringTheory2 PUBLIC JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1)
    endif()
endif()

target_compile_definitions(StringTheory2 PUBLIC
    JUCE_WEB_BROWSER=$<BOOL:${LOGAN_WEB_UI}>
    LOGAN_WEB_UI=$<BOOL:${LOGAN_WEB_UI}>
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(StringTheory2
    PRIVATE
        logan_dsp
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
