#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace limaille
{
/** Petite calculatrice pour dessiner une onde. Quatre lettres : x (0 à 1 le long du cycle), t (0 à 1 le long de la table),
    h (rang de l'harmonique), w (l'onde actuelle). Compilée une fois, puis évaluée sans allocation. */
class Formula
{
public:
    std::string problem; // vide si la formule est comprise

    explicit Formula (std::string source) : text (std::move (source))
    {
        if (text.size() > 400) { problem = "Too long"; return; }
        sum(); space(); if (problem.empty() && at < text.size()) problem = std::string ("Unexpected \"") + text[at] + "\""; if (! problem.empty()) code.clear();
    }
    double value (double x, double t, double h, double w) const
    {
        double s[70]; auto n = 0; const double turn = 6.283185307179586;
        for (const auto& o : code)
        {
            if (o.op == 'n') { s[n++] = o.value; continue; } if (o.op == 'x') { s[n++] = x; continue; } if (o.op == 't') { s[n++] = t; continue; } if (o.op == 'h') { s[n++] = h; continue; } if (o.op == 'w') { s[n++] = w; continue; }
            if (o.op == 'f') { auto& v = s[n - 1]; const auto cycle = v - std::floor (v); switch (o.which) { case 0: v = std::sin (v); break; case 1: v = std::cos (v); break; case 2: v = std::tan (v); break; case 3: v = std::abs (v); break; case 4: v = std::sqrt (std::max (0.0, v)); break; case 5: v = std::exp (std::min (v, 60.0)); break; case 6: v = std::log (std::max (1.0e-12, v)); break; case 7: v = std::tanh (v); break;
                case 8: v = std::floor (v); break; case 9: v = v > 0 ? 1 : v < 0 ? -1 : 0; break; case 10: v = 2 * cycle - 1; break; case 11: v = 1 - 4 * std::abs (cycle - 0.5); break; case 12: v = cycle < 0.5 ? 1 : -1; break; case 13: v = std::sin (turn * v); break; default: { auto k = (uint32_t) (int64_t) std::floor (std::clamp (v, -1.0e9, 1.0e9) * 4096) * 2654435761u; k ^= k >> 15; k *= 2246822519u; k ^= k >> 13; v = k / 2147483648.0 - 1; break; } } continue; }
            if (o.op == '~') { s[n - 1] = -s[n - 1]; continue; }
            const auto b = s[--n]; auto& a = s[n - 1];
            switch (o.op) { case '+': a += b; break; case '-': a -= b; break; case '*': a *= b; break; case '/': a = b == 0 ? 0 : a / b; break; case '%': a = b == 0 ? 0 : a - b * std::floor (a / b); break; case '^': a = std::pow (a, b); break; case '<': a = std::min (a, b); break; case '>': a = std::max (a, b); break; default: break; }
            if (! std::isfinite (a)) a = 0;
        }
        const auto v = n > 0 ? s[0] : 0.0; return std::isfinite (v) ? std::clamp (v, -1.0e6, 1.0e6) : 0.0;
    }

private:
    struct Op { char op; double value; int which; };
    void space() { while (at < text.size() && std::isspace ((unsigned char) text[at])) ++at; }
    bool take (char c) { space(); if (at < text.size() && text[at] == c) { ++at; return true; } return false; }
    void put (char c, double v = 0, int which = 0) { code.push_back ({ c, v, which }); }
    void fail (const std::string& s) { if (problem.empty()) problem = s; at = text.size(); }
    /** Profondeur bornée : la pile de calcul a une taille fixe. */
    bool deeper() { if (++depth > 30) { fail ("Too many brackets"); return false; } return true; }
    void sum() { if (! deeper()) return; product(); for (;;) { if (take ('+')) { product(); put ('+'); } else if (take ('-')) { product(); put ('-'); } else break; } --depth; }
    void product() { sign(); for (;;) { if (take ('*')) { sign(); put ('*'); } else if (take ('/')) { sign(); put ('/'); } else if (take ('%')) { sign(); put ('%'); } else break; } }
    void sign() { auto minus = false; for (;;) { if (take ('-')) minus = ! minus; else if (! take ('+')) break; } power(); if (minus) put ('~'); }
    void power() { atom(); if (take ('^')) { if (! deeper()) return; sign(); put ('^'); --depth; } }
    void atom()
    {
        space(); if (at >= text.size()) { fail ("Something is missing at the end"); return; } const auto c = text[at];
        if (take ('(')) { sum(); if (! take (')')) fail ("Missing )"); return; }
        if (std::isdigit ((unsigned char) c) || c == '.') { const auto* from = text.c_str() + at; char* end = nullptr; const auto v = std::strtod (from, &end); if (end == from) { fail ("Unexpected \".\""); return; } at += (size_t) (end - from); put ('n', v); return; }
        std::string name; while (at < text.size() && std::isalpha ((unsigned char) text[at])) name += (char) std::tolower ((unsigned char) text[at++]);
        if (name == "x" || name == "t" || name == "h" || name == "w") { put (name[0]); return; } if (name == "pi") { put ('n', 3.141592653589793); return; } if (name == "tau") { put ('n', 6.283185307179586); return; }
        static const char* const names[] { "sin", "cos", "tan", "abs", "sqrt", "exp", "log", "tanh", "floor", "sign", "saw", "tri", "square", "sine", "noise" };
        for (int i = 0; i < 15; ++i) if (name == names[i]) { if (! take ('(')) { fail (name + " needs ( )"); return; } sum(); if (! take (')')) fail ("Missing )"); put ('f', 0, i); return; }
        if (name == "min" || name == "max") { if (! take ('(')) { fail (name + " needs ( )"); return; } sum(); if (! take (',')) { fail (name + " needs two values"); return; } sum(); if (! take (')')) fail ("Missing )"); put (name == "min" ? '<' : '>'); return; }
        fail (name.empty() ? std::string ("Unexpected \"") + c + "\"" : "Unknown word \"" + name + "\"");
    }
    const std::string text; size_t at = 0; int depth = 0; std::vector<Op> code;
};
}
