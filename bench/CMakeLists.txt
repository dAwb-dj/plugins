# Bancs d'essai de performance (désactivés par défaut) : cmake -DDAWB_BENCH=ON, puis scripts/bench.sh.
function(add_bench target flag dir)
    juce_add_console_app(${target})
    list(TRANSFORM ARGN PREPEND ${CMAKE_SOURCE_DIR}/${dir}/source/)
    target_sources(${target} PRIVATE Bench.cpp ${ARGN})
    target_include_directories(${target} PRIVATE ${CMAKE_SOURCE_DIR}/${dir}/source)
    target_compile_definitions(${target} PRIVATE ${flag}=1 JucePlugin_Name="${target}" JucePlugin_VersionString="bench"
                               JucePlugin_WantsMidiInput=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(${target} PRIVATE juce::juce_dsp)
    apply_plugin_defaults(${target})
endfunction()

add_bench(RessacBench   BENCH_PLUGIN_RESSAC   Dynamics/Sidechain/Ressac   Processor.cpp Editor.cpp)
add_bench(LaminoirBench BENCH_PLUGIN_LAMINOIR Dynamics/Multiband/Laminoir Processor.cpp Editor.cpp)
add_bench(VernisBench   BENCH_PLUGIN_VERNIS   Mastering/Chain/Vernis      Processor.cpp Reference.cpp Assistant.cpp Autopilot.cpp Editor.cpp Views.cpp)
add_bench(LimailleBench BENCH_PLUGIN_LIMAILLE Synths/Hybrid/Limaille     Processor.cpp Import.cpp Editor.cpp Views.cpp FxView.cpp SoundView.cpp PlayView.cpp TableEditor.cpp BrowseView.cpp SearchMenu.cpp)
target_compile_definitions(LimailleBench PRIVATE SYNTH_ROLE="bench" LIMAILLE_PIANO="${CMAKE_SOURCE_DIR}/Synths/Hybrid/Limaille/assets/piano")
add_bench(LuetteBench   BENCH_PLUGIN_LUETTE   Vocal/Chain/Luette          Processor.cpp Assistant.cpp Editor.cpp Views.cpp)
