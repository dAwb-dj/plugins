# Version shown in the plugin header and reported to the host.
set(PLUGIN_VERSION 0.2.0)

# Deux variantes du même code, car Logic Pro range les effets pilotés en MIDI à part :
#   Ressac       effet audio classique   (modes Sync et Audio)
#   Ressac MIDI  effet contrôlé par MIDI (modes Sync et MIDI)
function(add_ressac target product code midi)
    juce_add_plugin(${target}
        VERSION ${PLUGIN_VERSION}
        COMPANY_NAME "Leo"
        BUNDLE_ID "com.leoplugins.${target}"
        PLUGIN_MANUFACTURER_CODE Leop
        PLUGIN_CODE ${code}
        FORMATS AU VST3
        PRODUCT_NAME "${product}"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT ${midi}
        NEEDS_MIDI_OUTPUT FALSE
        VST3_CATEGORIES Fx Dynamics
        COPY_PLUGIN_AFTER_BUILD TRUE)
    target_sources(${target} PRIVATE source/Processor.cpp source/Editor.cpp)
    apply_plugin_defaults(${target})
endfunction()

add_ressac(Ressac     "Ressac"      Rss1 FALSE)
add_ressac(RessacMidi "Ressac MIDI" Rsm1 TRUE)

# Vérification hors hôte : traitement, sauvegarde des réglages et image de l'interface.
juce_add_console_app(RessacSnapshot)
target_sources(RessacSnapshot PRIVATE tests/Snapshot.cpp source/Processor.cpp source/Editor.cpp)
target_compile_definitions(RessacSnapshot PRIVATE JucePlugin_WantsMidiInput=0 JucePlugin_Name="Ressac" JucePlugin_VersionString="${PLUGIN_VERSION}")
apply_plugin_defaults(RessacSnapshot)
