# Identité du synthé, définie ici seulement : le code lit JucePlugin_Name, JucePlugin_VersionString et le reste.
set(SYNTH_NAME "Limaille")
set(SYNTH_ROLE "Hybrid synthesizer")
set(SYNTH_CODE Lim1)
set(PLUGIN_VERSION 0.9.1)

juce_add_plugin(${SYNTH_NAME}
    VERSION ${PLUGIN_VERSION}
    COMPANY_NAME "dAwb"
    BUNDLE_ID "com.dawb.${SYNTH_NAME}"
    PLUGIN_MANUFACTURER_CODE Leop
    PLUGIN_CODE ${SYNTH_CODE}
    FORMATS AU VST3
    PRODUCT_NAME "${SYNTH_NAME}"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Instrument Synth
    COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(${SYNTH_NAME} PRIVATE source/Processor.cpp source/Import.cpp source/Editor.cpp source/Views.cpp source/FxView.cpp source/SoundView.cpp source/PlayView.cpp source/TableEditor.cpp source/BrowseView.cpp source/SearchMenu.cpp)
target_compile_definitions(${SYNTH_NAME} PRIVATE SYNTH_ROLE="${SYNTH_ROLE}")
apply_plugin_defaults(${SYNTH_NAME})
# Le piano enregistré voyage dans chaque format, avec sa licence.
foreach(format AU VST3)
    add_custom_command(TARGET ${SYNTH_NAME}_${format} POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets/piano" "$<TARGET_BUNDLE_CONTENT_DIR:${SYNTH_NAME}_${format}>/Resources/Piano")
endforeach()

# Vérification hors hôte : presets, sauvegarde, et images de l'interface.
juce_add_console_app(${SYNTH_NAME}Snapshot)
target_sources(${SYNTH_NAME}Snapshot PRIVATE tests/Snapshot.cpp source/Processor.cpp source/Import.cpp source/Editor.cpp source/Views.cpp source/FxView.cpp source/SoundView.cpp source/PlayView.cpp source/TableEditor.cpp source/BrowseView.cpp source/SearchMenu.cpp)
target_compile_definitions(${SYNTH_NAME}Snapshot PRIVATE JucePlugin_Name="${SYNTH_NAME}" JucePlugin_VersionString="${PLUGIN_VERSION}" SYNTH_ROLE="${SYNTH_ROLE}" LIMAILLE_PIANO="${CMAKE_CURRENT_SOURCE_DIR}/assets/piano")
apply_plugin_defaults(${SYNTH_NAME}Snapshot)

# Les choix du moteur (déformations, filtres) ont un cas par défaut voulu, et zéro exact y veut dire « éteint ».
# Posé sur les fichiers : ces options passent ainsi après les avertissements recommandés de JUCE.
set_source_files_properties(source/Processor.cpp source/Import.cpp source/Editor.cpp source/Views.cpp source/FxView.cpp source/SoundView.cpp source/PlayView.cpp source/TableEditor.cpp source/BrowseView.cpp source/SearchMenu.cpp tests/Snapshot.cpp
    PROPERTIES COMPILE_OPTIONS "-Wno-switch-enum;-Wno-float-equal")
