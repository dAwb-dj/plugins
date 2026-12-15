# Ressac

Ducking de volume rythmique : creuse le signal à chaque temps ou à chaque kick, sans compresseur.

| Réglage | Rôle |
|---|---|
| Déclenchement | Sync (tempo du morceau), Audio (entrée sidechain) ou MIDI (variante « Ressac MIDI ») |
| Courbe | 16 formes de remontée |
| Cycle | de 1/1 à 1/16, avec triolets et pointées |
| Longueur | part du cycle occupée par la courbe, aussi en glissant à l'horizontale sur la forme d'onde |
| Décalage | avance ou retarde le creux (mode Sync) |
| Attaque | durée de la descente avant chaque creux ; plus long = plus doux, à monter si un clic s'entend |
| Mix | profondeur du creux, aussi en glissant à la verticale sur la forme d'onde |
| Graves seulement / Coupure | ne creuse que sous la fréquence choisie |
| Seuil | niveau du kick qui déclenche (mode Audio) |

## Presets

Le menu en haut de la fenêtre propose les presets d'usine, classés par usage. Les flèches passent de l'un à l'autre.
Ils sont définis dans `Presets.h`. Pour enregistrer les tiens, utilise le menu de presets de Logic, en haut de la fenêtre du plugin.

## Dans Logic Pro

- **Ressac** : insert audio, sur n'importe quelle piste. En mode Audio, choisir la piste du kick dans le menu Side Chain en haut de la fenêtre.
- **Ressac MIDI** : sur une piste d'instrument logiciel, dans AU MIDI-controlled Effects. L'audio à traiter se choisit dans le menu Side Chain.

En mode Sync, l'effet ne creuse que pendant la lecture.

## Code

`Curves.h` les formes, `DuckEngine.h` le traitement audio (sans JUCE), `Processor` le lien avec l'hôte, `Editor` l'interface.
