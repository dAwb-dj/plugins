#!/bin/zsh
# Builds the plugins you name, installs those only, then validates them.
#   scripts/install.sh Limaille          one plugin
#   scripts/install.sh Vernis Luette     several
#   scripts/install.sh all               every plugin
# Compiling never installs anything: this script is the only way in. The replaced copies are kept in build/replaced.
set -e
cd "${0:A:h}/.."
typeset -A product=(Ressac "Ressac" RessacMidi "Ressac MIDI" Laminoir "Laminoir" Vernis "Vernis" Luette "Luette" Limaille "Limaille")
typeset -A folder=(Ressac Dynamics/Sidechain/Ressac RessacMidi Dynamics/Sidechain/Ressac Laminoir Dynamics/Multiband/Laminoir Vernis Mastering/Chain/Vernis Luette Vocal/Chain/Luette Limaille Synths/Hybrid/Limaille)
typeset -A code=(Ressac "aufx Rss1" RessacMidi "aumf Rsm1" Laminoir "aufx Lmn1" Vernis "aufx Vrn1" Luette "aufx Lut1" Limaille "aumu Lim1")
names=("$@"); [[ $1 == all ]] && names=(${(ko)product})
usage() { echo "Usage: scripts/install.sh <plugin>...   (${(j:, :)${(ko)product}}, or all)"; exit 1; }
(( $#names )) || usage
for n in $names; do [[ -n $product[$n] ]] || { echo "Unknown plugin: $n"; usage; }; done

jobs=$(( $(sysctl -n hw.ncpu) / 2 )); (( jobs < 1 )) && jobs=1; (( jobs > 6 )) && jobs=6
cmake -S . -B build/cmake -DCMAKE_BUILD_TYPE=Release >/dev/null
targets=(); for n in $names; do targets+=(${n}_AU ${n}_VST3); done
nice -n 15 cmake --build build/cmake --parallel $jobs --target $targets

into=${PLUGIN_DIR:-~/Library/Audio/Plug-Ins}; kept=build/replaced/$(date +%Y-%m-%d-%H%M%S)
for n in $names; do
    for kind in AU:component:Components VST3:vst3:VST3; do
        parts=(${(s.:.)kind}); file="$product[$n].$parts[2]"
        new="build/cmake/$folder[$n]/${n}_artefacts/Release/$parts[1]/$file"; old="$into/$parts[3]/$file"
        # Signed and checked on a copy of its own, before anything installed is touched.
        ready="build/ready/$parts[1]/$file"; rm -rf "$ready"; mkdir -p "$ready:h"; ditto "$new" "$ready"
        codesign --force --sign - "$ready" 2>/dev/null; codesign --verify --deep --strict "$ready"
        mkdir -p "$into/$parts[3]"
        # The new copy is complete before the old one moves away.
        rm -rf "$old.new"; ditto "$ready" "$old.new"
        if [[ -e $old ]]; then mkdir -p "$kept/$parts[1]"; mv "$old" "$kept/$parts[1]/"; fi
        mv "$old.new" "$old"
        touch "$old" # macOS notices a new version by its date
        echo "Installed $old"
    done
done
[[ -d $kept ]] && echo "Replaced copies: $kept"
[[ -n $PLUGIN_DIR ]] && exit 0
for n in $names; do auval -v ${=code[$n]} Leop; done
