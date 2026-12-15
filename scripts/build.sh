#!/bin/zsh
# Compile, installe dans ~/Library/Audio/Plug-Ins, puis valide les AU.
set -e
cd "${0:A:h}/.."
command -v cmake >/dev/null || { echo "CMake manque : brew install cmake"; exit 1; }
[[ -f external/JUCE/CMakeLists.txt ]] || { echo "JUCE manque dans external/JUCE"; exit 1; }
scripts/test.sh
cmake -S . -B build/cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build/cmake --parallel
auval -v aufx Rss1 Leop
auval -v aumf Rsm1 Leop
auval -v aufx Lmn1 Leop
auval -v aufx Vrn1 Leop
auval -v aufx Lut1 Leop
