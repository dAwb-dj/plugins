#!/bin/zsh
# Tests des moteurs audio. N'a besoin que du compilateur d'Apple.
set -e
cd "${0:A:h}/.."
mkdir -p build/tests
for t in */*/*/tests/*Tests.cpp; do
    out="build/tests/${t:t:r}"
    clang++ -std=c++17 -O2 -Wall -Wextra -I shared "$t" -o "$out"
    echo "== $t"; "$out"
done
