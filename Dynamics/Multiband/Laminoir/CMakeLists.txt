# Version shown in the plugin header and reported to the host.
set(PLUGIN_VERSION 0.3.0)

juce_add_plugin(Laminoir
    VERSION ${PLUGIN_VERSION}
    COMPANY_NAME "Leo"
    BUNDLE_ID "com.leoplugins.Laminoir"
    PLUGIN_MANUFACTURER_CODE Leop
    PLUGIN_CODE Lmn1
    FORMATS AU VST3
    PRODUCT_NAME "Laminoir"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Dynamics
    COPY_PLUGIN_AFTER_BUILD TRUE)
target_sources(Laminoir PRIVATE source/Processor.cpp source/Editor.cpp)
apply_plugin_defaults(Laminoir)
target_link_libraries(Laminoir PRIVATE juce::juce_dsp)

# Vérification hors hôte : traitement, sauvegarde des réglages et image de l'interface.
juce_add_console_app(LaminoirSnapshot)
target_sources(LaminoirSnapshot PRIVATE tests/Snapshot.cpp source/Processor.cpp source/Editor.cpp)
target_compile_definitions(LaminoirSnapshot PRIVATE JucePlugin_Name="Laminoir" JucePlugin_VersionString="${PLUGIN_VERSION}")
apply_plugin_defaults(LaminoirSnapshot)
target_link_libraries(LaminoirSnapshot PRIVATE juce::juce_dsp)
