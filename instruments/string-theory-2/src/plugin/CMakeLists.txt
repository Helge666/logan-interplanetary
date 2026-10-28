# Every build copies the VST3 to a deploy folder: on Windows <repo>/deploy, which the system VST3 folder
# links to (README, "Testing in a DAW"); on Linux JUCE's default ~/.vst3.
if(WIN32)
    set(LOGAN_VST3_COPY_DIR "${PROJECT_SOURCE_DIR}/deploy")
else()
    set(LOGAN_VST3_COPY_DIR "$ENV{HOME}/.vst3")
endif()

juce_add_plugin(LoganRuns
    PRODUCT_NAME "Logan Runs"
    COMPANY_NAME "Logan Runs"
    BUNDLE_ID "de.loganruns.plugin"
    PLUGIN_MANUFACTURER_CODE Lgrs
    PLUGIN_CODE Lgr1
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
    VST3_COPY_DIR "${LOGAN_VST3_COPY_DIR}"
    VST3_CATEGORIES Instrument Synth)

target_sources(LoganRuns PRIVATE
    PluginProcessor.cpp
    PluginEditor.cpp
    Parameters.cpp
    Presets.cpp)

target_compile_definitions(LoganRuns PUBLIC
    JUCE_WEB_BROWSER=0          # enabled later for the HTML/JS GUI
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(LoganRuns
    PRIVATE
        logan_dsp
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
