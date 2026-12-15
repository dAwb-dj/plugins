#pragma once

namespace vernis
{
inline constexpr int numModes = 10;
}

namespace vernis::id
{
inline constexpr auto mode = "mode", input = "input",
                      eqOn = "eqOn", cut = "cutHz",
                      glueOn = "glueOn", threshold = "threshold", ratio = "ratio", attack = "attack", release = "release", glueStyle = "glueStyle",
                      imageOn = "imageOn", mono = "monoHz", widthMid = "widthMid", widthHigh = "widthHigh", open = "open",
                      // « warmOn » et « warm » gardent leur nom d'avant l'EQ à lampe, pour les morceaux déjà enregistrés.
                      tubeOn = "warmOn", dose = "tubeDose", weight = "weight", weightHz = "weightHz", dip = "dip",
                      forward = "forward", forwardHz = "forwardHz", tubeAir = "tubeAir", tubeAirHz = "tubeAirHz", drive = "warm",
                      clip = "clip", tape = "tape",
                      push = "push", ceiling = "ceiling", limitRelease = "limitRelease", target = "target";
/** Modes : ce que vise le réglage auto et la couleur de l'interface. */
inline constexpr const char* modeNames[] { "Standard", "Pop", "Trap", "Rage", "Drill", "R&B", "Com / WGM", "Mainstage", "House", "Techno" };
/** Famille de chaque mode, pour ranger le menu. */
inline constexpr const char* modeFamilies[] { "General", "Pop", "Rap", "Rap", "Rap", "Rap", "Electro", "Electro", "Electro", "Electro" };
// Points de l'égaliseur : graves, boue, présence, air.
inline constexpr const char* eqHz[] { "lowHz", "mudHz", "presenceHz", "airHz" };
inline constexpr const char* eqDb[] { "lowDb", "mudDb", "presenceDb", "airDb" };
}
