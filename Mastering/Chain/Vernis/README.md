# Vernis

Chaîne de mastering complète pour la sortie stéréo, dans l'ordre : égaliseur, colle (compresseur de bus), EQ à lampe, image stéréo, écrêteur, limiteur de crêtes vraies. Mesure le volume en LUFS et le cale sur une cible.

## Utilisation dans Logic

1. Insérer Vernis en dernier sur la tranche **Stereo Out**, et retirer les autres compresseurs et limiteurs de cette tranche. La tranche « Master » de Logic n'accepte pas d'effets.
2. Choisir un preset proche du genre : il donne le caractère et la cible de volume.
3. Cliquer sur **Réglage auto**, puis lancer la lecture dans Logic (un plugin ne peut pas la lancer lui-même), idéalement au passage le plus fort. Après 20 secondes, la chaîne est réglée.
4. Comparer avec **Original**, puis **Référence**, en activant « À volume égal ».
5. Bounce avec la normalisation désactivée, en WAV 24 bits.

## Réglage auto

Vernis garde les passages les plus forts de ce qu'il entend, puis règle l'entrée, l'égaliseur, le seuil de la colle, la largeur, l'écrêteur et la poussée. Le ratio, les temps, la lampe et la cible restent ceux du preset. Tant que la lecture continue, il recommence si un passage nettement plus fort arrive ; il s'efface dès qu'un réglage est touché. **Annuler le réglage auto** rend les réglages d'avant.

Le principe suit le Master Assistant d'Ozone (analyse du passage fort, timbre, largeur et volume comparés à des morceaux du commerce, ou à une référence).

- **Volume** : la cible vaut pour le morceau entier. Le passage fort est donc amené 1,9 dB au-dessus, écart médian du commerce. Le résultat n'est jamais plus faible que le morceau d'origine.
- **Timbre et largeur** : seul ce qui sort de la plage habituelle de 450 titres du commerce, mesurés avec `tests/RealTracks.cpp`, est corrigé. L'EQ ne dépasse pas 1,5 dB (2,5 avec une référence) et le coupe-bas reste à « Non ».
- **Lampe** : celle du preset, allégée seulement là où elle pousserait le morceau hors de cette plage (grave déjà lourd, aigu déjà brillant).
- **Référence chargée** : elle donne le timbre, la largeur et le volume à la place du commerce.

**Volume seul** ne règle que l'entrée et la poussée.

## Réglages

| Étape | Réglage | Rôle |
|---|---|---|
| Entrée | Entrée | niveau du mix avant la chaîne ; calé à -18 LUFS par l'assistant, jamais modifié par un preset |
| 1 Égaliseur | Coupe-bas, Graves, Boue, Présence, Air | corrections douces, par les boutons ou en glissant les points de la courbe (fréquence et gain) |
| 2 Colle | Seuil, Ratio, Attaque, Retour | compression de bus ; viser 1 à 3 dB. Le grave (< 100 Hz) la déclenche peu |
| 3 EQ à lampe | Dosage, Poids, Creux, Avant, Air, Lampe | couleur large façon Pultec, à volume perçu constant ; les fréquences se règlent en glissant les points |
| 4 Image | Basses mono, Médiums, Aigus, Ouverture | largeur ; la somme mono n'est jamais modifiée |
| 5 Volume | Écrêteur, Poussée, Plafond, Retour | part des crêtes rabotée avant le limiteur, puis volume final ; plafond à -1 dB en crête vraie |

La cible se glisse sur l'échelle LUFS. « Sur Spotify » indique de combien le morceau y serait baissé (normalisation à -14 LUFS).
« Original », « Référence » et « À volume égal » ne servent qu'à l'écoute : un bounce hors ligne contient toujours le master. Pour un bounce en temps réel, revenir sur « Master » et couper « À volume égal ».

## Pourquoi cet ordre

Corriger d'abord, pour que la compression réagisse à un son propre. La couleur vient après le compresseur : ses boosts ne le déclenchent pas. L'écrêteur passe juste avant le limiteur, pour raboter aussi les crêtes que la couleur recrée. Le limiteur ferme la chaîne.

Les courbes de l'EQ à lampe s'inspirent du comportement publié des égaliseurs passifs à lampe ; ce n'est la copie ni d'un appareil, ni du Vintage Tube EQ de Logic. Un morceau enregistré avant cet étage garde son ancien son.

Latence : environ 5 ms, compensée par Logic.

## Code

`MasterEngine.h` la chaîne audio, `TubeEq.h`, `Limiter.h`, `Oversampling.h`, `Loudness.h` (UIT-R BS.1770) et `Filters.h` ses briques, toutes sans JUCE. `Assistant` le calage du volume seul, `Portrait.h` l'analyse, `AutoMaster.h` le calcul des réglages et `Autopilot` l'écoute du réglage auto, `Reference` le morceau de comparaison, `Presets.h` les presets, `Processor` le lien avec l'hôte, `Views` et `Editor` l'interface.
