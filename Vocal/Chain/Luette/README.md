# Luette

Chaîne complète pour une piste de voix, dans l'ordre : nettoyage, sifflantes, compression, tonalité, couleur. S'adapte à la voix, au micro et à la pièce en un clic.

## Utilisation dans Logic

Ordre conseillé : **Gain**, **Pitch Correction**, **Luette**, puis envois vers les bus d'écho et de réverbération.

1. Sur une piste mono, choisir **Mono → Stéréo** si le doublage est utilisé.
2. Cliquer sur **Mode auto**, puis lancer la lecture sur un passage chanté qui contient au moins une vraie pause. Il faut environ 8 secondes de voix ; la pause apprend le bruit de fond. Un plugin AU ne peut pas lancer la lecture de Logic lui-même.
3. Ajuster à l'oreille, et doser la Couleur : c'est le seul bloc que le mode auto ne touche pas.
4. Comparer avec **Écouter l'original**, au même volume perçu.

Pour partir d'un preset à la place : le choisir, puis cliquer sur **Caler seulement**, qui règle uniquement le niveau, le coupe-bas, la hauteur des S, la gate et le débruitage. Les presets ne modifient jamais ces réglages-là ; ils remplacent en revanche l'EQ, la compression et le de-ess du mode auto.

Refaire l'écoute si le chanteur, le micro, la pièce ou le plugin Gain changent.

Le mode auto compare le timbre de la voix à l'équilibre habituel d'une voix mixée et corrige les deux tiers de l'écart, dans des limites prudentes. La compression suit l'écart entre passages forts et faibles, le de-ess la force des S. Voir `mixVoice` dans `VoiceAnalysis.h`.

## Réglages

| Bloc | Réglage | Rôle |
|---|---|---|
| Compression | Dosage, Attaque | deux compresseurs, un rapide puis un lent ; le volume perdu est rendu, le cadran montre la réduction |
| Tonalité | Corps, Boue, Présence, Aigus | par les boutons ou en glissant les points ; double-clic pour remettre à zéro ; les points blancs sont fixes, le point jaune règle le de-esser et la zone jaune montre ce qu'il retire en direct |
| Nettoyage | Coupe-bas | grondements sous la voix |
| | Gate, Profondeur | ferme entre les phrases, jusqu'à -60 dB |
| | Débruitage | retire le bruit appris jusque sous la voix ; au-delà de 80 %, le timbre peut devenir métallique |
| | De-ess, Hauteur S | creuse une bande autour des S et CH sans toucher l'air au-dessus, pareil sur un mot murmuré ou crié |
| Couleur | Chaleur | harmoniques du corps de la voix seulement, même dose à tout niveau |
| | Impact | trois bandes tassées par le haut et relevées par le bas : dense et devant |
| | Brillance, Air | relèvent l'aigu quand il est faible, épargnent les S, sans ajouter d'harmoniques |
| | Doublage | une copie désaccordée de chaque côté |
| En bas | Entrée, Sortie | la voix doit entrer entre les deux repères (environ -18 LUFS) |

Les presets ne touchent ni à Entrée et Sortie, ni à la gate, au débruitage, au coupe-bas et à la hauteur des S.
La couleur n'est jamais appliquée quand la gate est fermée : elle ne remonte pas le bruit.
La sortie ne dépasse jamais -1 dB : un limiteur à anticipation baisse le gain avant les pointes, sans les écrêter.
« Écouter l'original » ne sert qu'à l'écoute : un bounce hors ligne contient toujours la voix traitée.

Latence : environ 3 ms sans débruitage, 24 ms avec, compensée par Logic. Pour enregistrer au casque, mettre Débruitage à 0.

Le test « Propreté » mesure ce qui, dans le son, n'est pas un simple changement de volume : il échoue dès qu'un réglage fait grésiller la voix.

## Code

`VoiceEngine.h` la chaîne audio ; `Denoiser.h`, `Dynamics.h`, `Shine.h` et `Twin.h` ses briques ; `VoiceAnalysis.h` l'analyse de la voix et du bruit ; toutes sans JUCE. `Assistant` le calage, `Presets.h` les presets, `Processor` le lien avec l'hôte, `Views` et `Editor` l'interface.

`tests/Snapshot.cpp` passe des phrases dans tous les presets : `say -v Jacques -o voix.aiff "…"`, puis `LuetteSnapshot image.png voix.aiff`.
