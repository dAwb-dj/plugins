# Version shown in the plugin header and reported to the host.
set(PLUGIN_VERSION 0.4.0)

juce_add_plugin(Vernis
    VERSION ${PLUGIN_VERSION}
    COMPANY_NAME "Leo"
    BUNDLE_ID "com.leoplugins.Vernis"
    PLUGIN_MANUFACTURER_CODE Leop
    PLUGIN_CODE Vrn1
    FORMATS AU VST3
    PRODUCT_NAME "Vernis"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Mastering
    COPY_PLUGIN_AFTER_BUILD TRUE)
target_sources(Vernis PRIVATE source/Processor.cpp source/Reference.cpp source/Assistant.cpp source/Autopilot.cpp source/Editor.cpp source/Views.cpp)
target_link_libraries(Vernis PRIVATE juce::juce_dsp)
apply_plugin_defaults(Vernis)

# Vérification hors hôte : presets, assistant de volume, comparaison, sauvegarde et image de l'interface.
juce_add_console_app(VernisSnapshot)
target_sources(VernisSnapshot PRIVATE tests/Snapshot.cpp source/Processor.cpp source/Reference.cpp source/Assistant.cpp source/Autopilot.cpp source/Editor.cpp source/Views.cpp)
target_compile_definitions(VernisSnapshot PRIVATE JucePlugin_Name="Vernis" JucePlugin_VersionString="${PLUGIN_VERSION}")
target_link_libraries(VernisSnapshot PRIVATE juce::juce_dsp)
apply_plugin_defaults(VernisSnapshot)
