#!/bin/zsh
# Tests des moteurs audio. N'a besoin que du compilateur d'Apple.
set -e
cd "${0:A:h}/.."
mkdir -p build/tests
# Compiler ne doit jamais installer : seul scripts/install.sh copie un plugin.
if grep -n "COPY_PLUGIN_AFTER_BUILD TRUE" */*/*/CMakeLists.txt; then echo "Un plugin s'installerait en compilant"; exit 1; fi
for t in */*/*/tests/*Tests.cpp; do
    out="build/tests/${t:t:r}"
    clang++ -std=c++17 -O2 -Wall -Wextra -I shared "$t" -o "$out"
    echo "== $t"; "$out"
done
