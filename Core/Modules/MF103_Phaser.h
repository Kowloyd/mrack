// 103 PHASER - 6 or 12 identical first-order all-pass stages with zero-delay resonance feedback.
// Identical stages put the six-stage notches ~1.9 octaves apart, which is what the manual's plots describe.
// Main = dry + shifted, Aux = dry - shifted (complementary response).
#pragma once
#include "Module.h"
namespace mfr
{
struct Phaser103 final : Module
{
    enum
    {
        ON,
        DRIVE,
        SWEEP,
        RES,
        STAGES,
        LFOAMT,
        LFORATE,
        SPREAD,
        OUT,
        MIX,
        LEVEL
    };
    float s[2][12]{};
    Lfo lfo;
    float x12 = 0;
    void reset () override
    {
        std::memset (s, 0, sizeof s);
        lfo.reset (103);
        x12 = 0;
    }
    float chain (int ch, float x, float g, float r, int stages)
    {
        const float a = (g - 1) / (g + 1), b = 2 / (1 + g), G = g / (1 + g); // y = a x + b s
        float aN = 1, S = 0;
        for (int i = 0; i < stages; ++i)
        {
            S = a * S + b * s[ch][i];
            aN *= a;
        }
        const float y = (aN * x + S) / (1 - r * aN);
        float u = x + r * 2.0f * softClip (0.5f * y);
        for (int i = 0; i < stages; ++i)
        {
            const float v = G * (u - s[ch][i]), lp = v + s[ch][i];
            s[ch][i] = lp + v;
            u = 2 * lp - u;
        }
        return u;
    }
    void process (const float* const* in, float* const* out, float* cv, int n, const PBuf* p, const Ctx&) override
    {
        const DbBuf drive (p[DRIVE]), level (p[LEVEL]);
        const int stages = p[STAGES][0] > 0.5f ? 12 : 6, mode = (int)p[OUT][0];
        const float ct = OnePole::coef (60, sr);
        for (int i = 0; i < n; ++i)
        {
            const float oct = (p[SWEEP][i] - 5) * 0.6f, amt = p[LFOAMT][i] * 0.3f, r = p[RES][i] * 0.092f;
            const float m = p[MIX][i] * 0.01f, off = p[SPREAD][i] / 360.0f;
            cv[i] = lfo.value (kSine);
            x12 += ct * ((stages == 12 ? 1.0f : 0.0f) - x12);
            float dry[2], wet[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                const float f = 1200.0f * std::exp2 (clampf (oct + amt * (ch ? lfo.value (kSine, off) : cv[i]), -4.0f, 4.0f));
                dry[ch] = 2.0f * softClip (0.5f * in[ch][i] * drive[i]);
                wet[ch] = chain (ch, dry[ch], tanCoef (f, sr), r, stages);
            }
            const float sg0 = mode == 1 ? -1.0f : 1.0f, sg1 = mode >= 1 ? -1.0f : 1.0f;
            const float w0 = 0.5f * (dry[0] + sg0 * wet[0]), w1 = 0.5f * (dry[1] + sg1 * wet[1]);
            out[0][i] = lerpf (dry[0], w0, m) * level[i];
            out[1][i] = lerpf (dry[1], w1, m) * level[i];
            lfo.advance (p[LFORATE][i] / sr);
        }
    }
};
} // namespace mfr
