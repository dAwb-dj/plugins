# Laminoir

Compresseur 3 bandes vers le haut et vers le bas, dans l'esprit des « OTT » : ce qui est trop fort est écrasé, ce qui est trop faible est remonté. Sans latence.

| Réglage | Rôle |
|---|---|
| Force | dose l'effet entier, de 0 (dynamique intacte) à 100 % |
| Temps | vitesse de réaction : sous 100 % plus nerveux, au-dessus plus souple |
| Entrée / Sortie | gains avant et après traitement |
| Séparations | les deux limites entre bandes : glisser sur le spectre, ou double-cliquer sur la fréquence pour la taper (graves 40 à 600 Hz, aigus 1 à 12 kHz) |
| Solo | par bande, pour n'entendre qu'elle ; n'est pas enregistré avec le projet |
| Remonte | par bande, quantité de compression vers le haut (passages faibles) |
| Écrase | par bande, quantité de compression vers le bas (passages forts) |
| Gain | par bande, volume après traitement |
| Plancher / Plafond | les deux repères du niveau de chaque bande, à glisser ; double-clic pour revenir à l'origine |

Sur le spectre, la surface colorée est le son de sortie, le trait gris l'entrée, et la courbe colorée le gain appliqué en ce moment (au-dessus de 0 dB, la bande est remontée). Dans chaque carte, les segments sont le niveau d'entrée de la bande et le trait blanc son niveau après compression. En bas, les crêtes d'entrée et de sortie : le rouge commence à 0 dB.

## Presets

Le menu en haut propose des réglages classés par usage, définis dans `Presets.h`. Pour enregistrer les tiens, utilise le menu de presets de Logic, en haut de la fenêtre du plugin.

## Code

`PressEngine.h` le traitement audio (sans JUCE), `Spectrum.h` l'analyse du spectre, `Presets.h` les presets, `Processor` le lien avec l'hôte, `Editor` l'interface, dans le style commun de `shared/ui/Style.h`.
