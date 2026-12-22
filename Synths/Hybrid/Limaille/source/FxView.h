#pragma once
#include "Views.h"

namespace limaille
{
/** Petit dessin d'un effet, tiré de ses réglages : il ne se refait que s'ils bougent. */
class FxView final : public View
{
public:
    FxView (Processor& p, int u) : View (p), unit (u) {}
    void paint (juce::Graphics&) override;
private:
    juce::int64 state() const override { juce::int64 k = 0; for (int i = 0; i < fx::count; ++i) k = shared::style::keyOf (k, plugin.plain (fxParam (unit, i))); return k; }
    Canvas canvas; std::vector<float> heights; const int unit;
};
}
