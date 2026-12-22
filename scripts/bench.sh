#!/bin/zsh
# Mesure la charge CPU de chaque plugin, preset par preset, et garde les sorties pour un null test.
#   scripts/bench.sh <nom>            mesure et range les sorties dans build/bench/<nom>
#   scripts/bench.sh --compare a b    compare deux séries de sorties
set -e
cd "${0:A:h}/.."
jobs=$(( $(sysctl -n hw.ncpu) / 2 )); (( jobs < 1 )) && jobs=1
cmake -S . -B build/bench -DCMAKE_BUILD_TYPE=Release -DDAWB_BENCH=ON >/dev/null
nice -n 15 cmake --build build/bench --parallel $jobs --target RessacBench LaminoirBench VernisBench LuetteBench LimailleBench >/dev/null
app() { echo build/bench/bench/${1}_artefacts/Release/$1; }
for p in Ressac Laminoir Vernis Luette Limaille; do
    echo "== $p"
    if [[ $1 == --compare ]]; then $(app ${p}Bench) --compare build/bench/$2/$p build/bench/$3/$p
    else $(app ${p}Bench) build/bench/$1/$p; fi
done
