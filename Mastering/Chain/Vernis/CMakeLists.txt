juce_add_plugin(Vernis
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
target_compile_definitions(VernisSnapshot PRIVATE JucePlugin_Name="Vernis")
target_link_libraries(VernisSnapshot PRIVATE juce::juce_dsp)
apply_plugin_defaults(VernisSnapshot)
