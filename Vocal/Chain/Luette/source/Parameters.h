#pragma once

namespace luette::id
{
inline constexpr auto input = "input",
                      cleanOn = "cleanOn", cut = "cutHz", gate = "noiseDb", depth = "gateDepth", denoise = "denoise",
                      sib = "sib", sibHz = "sibHz",
                      compOn = "compOn", comp = "comp", attack = "attack",
                      toneOn = "toneOn", warm = "warm",
                      shineOn = "shineOn", impact = "impact", bright = "bright", air = "air", twin = "twin",
                      output = "output";
// Points de l'égaliseur : corps, boue, présence, aigus.
inline constexpr const char* eqHz[] { "lowHz", "mudHz", "presenceHz", "airHz" };
inline constexpr const char* eqDb[] { "lowDb", "mudDb", "presenceDb", "airDb" };
}
