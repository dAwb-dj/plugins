#pragma once

namespace luette::id
{
inline constexpr auto input = "input",
                      cleanOn = "cleanOn", cut = "cutHz", gate = "noiseDb", depth = "gateDepth", denoise = "denoise",
                      sib = "sib", sibHz = "sibHz",
                      compOn = "compOn", comp = "comp", attack = "attack", compStyle = "compStyle",
                      toneOn = "toneOn", warm = "warm", warmType = "warmType",
                      shineOn = "shineOn", impact = "impact", bright = "bright", air = "air", twin = "twin",
                      output = "output",
                      // Réglages avancés, derrière l'engrenage
                      gateLook = "gateLook", gateAttack = "gateAttack", gateHold = "gateHold", gateRelease = "gateRelease", gateHyst = "gateHyst",
                      peakRelease = "peakRelease", parallel = "parallel", ceiling = "ceiling";
// Points de l'égaliseur : corps, boue, présence, aigus.
inline constexpr const char* eqHz[] { "lowHz", "mudHz", "presenceHz", "airHz" };
inline constexpr const char* eqDb[] { "lowDb", "mudDb", "presenceDb", "airDb" };
}
