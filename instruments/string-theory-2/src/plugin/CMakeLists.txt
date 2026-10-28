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
    COPY_PLUGIN_AFTER_BUILD FALSE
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
