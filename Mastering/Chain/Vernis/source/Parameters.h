#pragma once

namespace vernis::id
{
inline constexpr auto input = "input",
                      eqOn = "eqOn", cut = "cutHz",
                      glueOn = "glueOn", threshold = "threshold", ratio = "ratio", attack = "attack", release = "release",
                      imageOn = "imageOn", mono = "monoHz", widthMid = "widthMid", widthHigh = "widthHigh", open = "open",
                      // « warmOn » et « warm » gardent leur nom d'avant l'EQ à lampe, pour les morceaux déjà enregistrés.
                      tubeOn = "warmOn", dose = "tubeDose", weight = "weight", weightHz = "weightHz", dip = "dip",
                      forward = "forward", forwardHz = "forwardHz", tubeAir = "tubeAir", tubeAirHz = "tubeAirHz", drive = "warm",
                      clip = "clip",
                      push = "push", ceiling = "ceiling", limitRelease = "limitRelease", target = "target";
// Points de l'égaliseur : graves, boue, présence, air.
inline constexpr const char* eqHz[] { "lowHz", "mudHz", "presenceHz", "airHz" };
inline constexpr const char* eqDb[] { "lowDb", "mudDb", "presenceDb", "airDb" };
}
