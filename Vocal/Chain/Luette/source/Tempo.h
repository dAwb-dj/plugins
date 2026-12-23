#pragma once
#include <algorithm>
#include <array>

namespace luette
{
/** Temps de réverbe et d'écho calés sur le tempo, à recopier dans les effets des bus. Luette ne contient elle-même ni réverbe ni écho.
    Méthode courante : la queue (pré-délai compris) dure une valeur de note ; le pré-délai est une petite valeur de note,
    et le decay est ce qui reste. Ainsi la réverbe s'éteint pile sur un temps ou une mesure. */
struct Tempo
{
    double bpm = 120;
    int beats = 4, unit = 4; // signature : 4/4, 6/8…

    double quarterMs() const { return 60000.0 / std::clamp (bpm, 20.0, 400.0); }
    double barMs() const { return quarterMs() * beats * 4.0 / std::max (1, unit); }
    /** Durée d'une note : 1/4 → note (4), dotted : pointée, triplet : triolet. */
    double noteMs (int division, bool dotted = false, bool triplet = false) const
    {
        auto ms = quarterMs() * 4.0 / division;
        if (dotted) ms *= 1.5;
        if (triplet) ms *= 2.0 / 3.0;
        return ms;
    }

    struct Space { const char* name; const char* use; double preDelayMs, decayMs; const char* length; };
    /** Quatre tailles, de la plus serrée à la plus large. Plus l'espace est grand, plus le pré-délai l'est aussi :
        la voix garde son attaque avant que la queue arrive. */
    std::array<Space, 4> spaces() const
    {
        const auto make = [] (const char* n, const char* u, double pre, double total, const char* l) { return Space { n, u, pre, std::max (0.0, total - pre), l }; };
        return { make ("Room", "tight, dies before the next beat", noteMs (128), noteMs (4), "1 beat"),
                 make ("Plate", "classic vocal, ends on the half note", noteMs (64), noteMs (2), "2 beats"),
                 make ("Hall", "ballads and pads, ends on the bar", noteMs (32), barMs(), "1 bar"),
                 make ("Huge", "big breakdowns, fills two bars", noteMs (16), 2 * barMs(), "2 bars") };
    }

    struct Echo { const char* name; double ms; };
    std::array<Echo, 6> echoes() const
    {
        return { Echo { "1/4", noteMs (4) }, { "1/8 dotted", noteMs (8, true) }, { "1/8", noteMs (8) },
                 { "1/8 triplet", noteMs (8, false, true) }, { "1/16", noteMs (16) }, { "1/2", noteMs (2) } };
    }
};
}
