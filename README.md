# Plugins

Un dossier par famille, un sous-dossier par fonction, un dossier par plugin.

```
Plugins/
├── Dynamics/Sidechain/Ressac/   ducking synchronisé au tempo
├── Dynamics/Multiband/Laminoir/ compresseur 3 bandes façon OTT
├── Mastering/Chain/Vernis/      chaîne de mastering complète, calage du volume en LUFS
├── Vocal/Chain/Luette/          chaîne voix : gate, débruitage, dynamique, éclat, calée sur la voix
├── shared/dsp/                  briques audio réutilisables (sans dépendance)
├── shared/ui/                   interface réutilisable (barre de presets)
├── cmake/                       réglages de compilation communs
├── external/                    bibliothèques tierces (JUCE), non modifiées
├── scripts/                     construire, installer, valider
└── build/                       fichiers générés, supprimable à tout moment
```

Les familles à venir (EQ, Saturation, Reverb, Delay, Instruments…) sont créées avec leur premier plugin.

## Ajouter un plugin

1. Créer `Famille/Fonction/Nom/` avec `source/`, `tests/`, `CMakeLists.txt` et `README.md`.
2. Ajouter une ligne `add_subdirectory` dans le `CMakeLists.txt` racine.
3. Fournir des presets d'usine classés par usage (`source/Presets.h`, affichés par `shared/ui/Presets.h`).
4. Mettre dans `shared/` uniquement ce qui sert à plusieurs plugins.

## Commandes

```
scripts/test.sh     tests du moteur audio (aucune dépendance)
scripts/build.sh    compile, installe en AU et VST3, puis lance auval
```

Prérequis : Command Line Tools d'Apple, CMake 3.22 ou plus, JUCE 9.0.7 dans `external/JUCE`.
JUCE est sous double licence AGPLv3 / commerciale : à trancher avant toute distribution.
