#!/bin/zsh
# Builds, installs to ~/Library/Audio/Plug-Ins, then validates the AUs.
# Runs at low priority on half the cores so the Mac stays cool and usable.
set -e
cd "${0:A:h}/.."
command -v cmake >/dev/null || { echo "CMake is missing: brew install cmake"; exit 1; }
jobs=$(( $(sysctl -n hw.ncpu) / 2 )); (( jobs < 1 )) && jobs=1
nice -n 15 scripts/test.sh
cmake -S . -B build/cmake -DCMAKE_BUILD_TYPE=Release
nice -n 15 cmake --build build/cmake --parallel $jobs
auval -v aufx Rss1 Leop
auval -v aumf Rsm1 Leop
auval -v aufx Lmn1 Leop
auval -v aufx Vrn1 Leop
auval -v aufx Lut1 Leop
auval -v aumu Lim1 Leop
