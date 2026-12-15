# Version shown in the plugin header and reported to the host.
set(PLUGIN_VERSION 0.3.0)

juce_add_plugin(Luette
    VERSION ${PLUGIN_VERSION}
    COMPANY_NAME "Leo"
    BUNDLE_ID "com.leoplugins.Luette"
    PLUGIN_MANUFACTURER_CODE Leop
    PLUGIN_CODE Lut1
    FORMATS AU VST3
    PRODUCT_NAME "Luette"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Dynamics EQ
    COPY_PLUGIN_AFTER_BUILD TRUE)
target_sources(Luette PRIVATE source/Processor.cpp source/Assistant.cpp source/Editor.cpp source/Views.cpp)
target_link_libraries(Luette PRIVATE juce::juce_dsp)
apply_plugin_defaults(Luette)

# Vérification hors hôte : presets, calage de la voix, écoute, sauvegarde et image de l'interface.
juce_add_console_app(LuetteSnapshot)
target_sources(LuetteSnapshot PRIVATE tests/Snapshot.cpp source/Processor.cpp source/Assistant.cpp source/Editor.cpp source/Views.cpp)
target_compile_definitions(LuetteSnapshot PRIVATE JucePlugin_Name="Luette" JucePlugin_VersionString="${PLUGIN_VERSION}")
target_link_libraries(LuetteSnapshot PRIVATE juce::juce_dsp)
apply_plugin_defaults(LuetteSnapshot)
