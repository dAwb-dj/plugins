# Vernis changelog

## 0.9.0
- **Window size**: the percentage button at the top gives seven sizes, from 50 to 200 %. The size is kept for this Mac. The sound does not change.

## 0.8.2
- **The clipper no longer crushes a loud master.** Measured on real mixes, it was the main source of distortion: the harder Push went, the more it shaved, up to 10 % distortion on a dense mix with the loud presets. A fast guard limiter now sits just before it and hands any excess to gain, so the clipper only ever trims transients, at most 3 dB at full Clipper. Distortion is 2 to 4 times lower (about -28 dB instead of -21 dB with Auto on two mixes, -38 dB instead of -22 dB with Balanced), for 0.3 to 0.8 dB less loudness at the same settings, which Auto wins back.
- The limiter meter includes the guard, so it shows the real gain reduction.

## 0.8.1
- **Much less distortion when pushed.** The tube stage saturated too early: at the default Drive it already added 1 % distortion at -18 dBFS, and 4 % near 0 dBFS. Drive now has a progressive course: the first quarter is only a trace (0.25 % at -18 dBFS), real saturation comes at the end of the knob. At the default setting, distortion is 12 dB lower at every level.
- Vari-Mu adds less tube heat as it compresses.
- Lighter interface: knobs are only redrawn when they move, screen backgrounds and the gain reduction dial are drawn once. While playing: 24 % to 16 % of one core.

## 0.8.0
- **Glue style**: VCA (precise and clean, like a console bus compressor) or Vari-Mu (like a tube compressor: the ratio grows with level, gentler on transients, with a touch of tube warmth as it compresses).
- **Tape**: a mastering tape stage after Push, before the clipper. Rounds off loud peaks, highs first, with a gentle low-end bump and a slight top roll-off. At 0 it is bypassed.
- Some presets now use Vari-Mu or Tape.

## 0.7.3
- Fixed: picking a preset sometimes loaded the previous one, so it took a second click.
- Fixed: picking a mode could select the next mode instead (the Mode parameter had more choices than the menu).

## 0.7.2
- Lighter menus: the Mode and Presets menus show only their families, each opening on hover. Menus open below their box with taller rows, so clicks land where you aim.

## 0.7.1
- The loudness target is easier to find: arrows on its marker and a tooltip. The target is always yours: modes never change it.

## 0.7.0
- **Electro modes**: Com / WGM, Mainstage, House and Techno, measured on 357 electronic tracks. Mainstage aims louder and wider, House and Techno keep more low end and more dynamics.

## 0.6.0
- **Rap modes**: Trap, Rage, Drill and R&B, measured on 363 tracks. Drill keeps more low end and more dynamics, R&B aims wider and darker.
- The Mode menu groups modes by family, and each mode has its own color.

## 0.5.0
- **Mode menu** at the bottom: Standard or Pop. The mode sets what Auto aims for and the color of the plugin.
- **Auto no longer makes the limiter pump**: it never pushes a mix denser than released tracks of the mode, keeps the limiter under 1.5 dB on average, and says how far it stopped from the target.
- **Auto tone and width**: they move 40 % (tone) and 50 % (width) of the way toward the mode's usual balance, the figures that scored best on `tests/Exam.cpp`.
- The EQ now compensates the tube EQ's effect on the balance: the tube adds texture, the balance stays the mode's.
