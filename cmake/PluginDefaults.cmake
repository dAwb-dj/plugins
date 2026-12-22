# Réglages partagés par tous les plugins.
# Aucun plugin ne s'installe en compilant (COPY_PLUGIN_AFTER_BUILD FALSE) : seul scripts/install.sh le fait, plugin par plugin.
function(apply_plugin_defaults target)
    target_include_directories(${target} PRIVATE ${CMAKE_SOURCE_DIR}/shared)
    target_compile_definitions(${target} PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(${target}
        PRIVATE juce::juce_audio_utils
        PUBLIC juce::juce_recommended_config_flags
               juce::juce_recommended_lto_flags
               juce::juce_recommended_warning_flags)
endfunction()
