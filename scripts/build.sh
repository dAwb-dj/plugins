#!/bin/zsh
# Runs the engine tests, then builds every plugin. Installs nothing: see scripts/install.sh.
# Runs at low priority on half the cores so the Mac stays cool and usable.
set -e
cd "${0:A:h}/.."
command -v cmake >/dev/null || { echo "CMake is missing: brew install cmake"; exit 1; }
jobs=$(( $(sysctl -n hw.ncpu) / 2 )); (( jobs < 1 )) && jobs=1; (( jobs > 6 )) && jobs=6
nice -n 15 scripts/test.sh
cmake -S . -B build/cmake -DCMAKE_BUILD_TYPE=Release
nice -n 15 cmake --build build/cmake --parallel $jobs
echo "Built. To install one plugin: scripts/install.sh Limaille"
