// 109 SATURATOR - perceptually inspired. The MF-109S is a software effect, not one of the original pedals,
// so there is no circuit to model: four static curves, bias for even harmonics, tilt tone, oversampled.
#pragma once
#include "Module.h"
namespace mfr
{
struct Sat109 final : Module
{
    enum
    {
        ON,
        INPUT,
        DRIVE,
        CURVE,
        BIAS,
        TONE,
        MIX,
        LEVEL
    };
    Oversampler os[2];
    OnePole dc[2], tilt[2];
    void reset () override
    {
        for (int c = 0; c < 2; ++c)
        {
            os[c].reset();
            dc[c].s = tilt[c].s = 0;
        }
    }
    static float curve (int c, float x)
    {
        switch (c)
        {
        case 1: return x >= 0 ? 1 - std::exp (-x) : 1.4f * softClip (x / 1.4f);  // tube: soft top, longer bottom
        case 2: return x / (1 + std::abs (x)) + 0.25f * softClip (4 * x) * 0.6f; // diode pair: early knee
        case 3: return std::sin (1.5708f * x / (1 + 0.12f * std::abs (x)));      // folder
        default: return softClip (x);
        }
    }
    void process (const float* const* in, float* const* out, float* cv, int n, const PBuf* p, const Ctx& c) override
    {
        const int F = 2 << c.quality, cu = (int)p[CURVE][0];
        const DbBuf input (p[INPUT]), drive (p[DRIVE]), level (p[LEVEL]);
        const float cdc = OnePole::coef (8, sr), ct = OnePole::coef (900, sr);
        float g0 = -1, makeup = 1;
        for (int i = 0; i < n; ++i)
        {
            const float g = drive[i], b = p[BIAS][i] * 0.08f, off = curve (cu, b), m = p[MIX][i] * 0.01f,
                        tone = p[TONE][i] * 0.09f;
            float pk = 0;
            if (g != g0)
            {
                g0 = g;
                makeup = std::pow (g, -0.4f);
            }
            for (int ch = 0; ch < 2; ++ch)
            {
                float x[Oversampler::kMax];
                os[ch].up (in[ch][i] * input[i], x, F);
                for (int j = 0; j < F; ++j)
                {
                    const float w = (curve (cu, g * x[j] + b) - off) * makeup * 1.2f;
                    const float l = tilt[ch].lp (w, ct / (float)F), h = w - l;
                    x[j] = lerpf (x[j], l * (1 - std::max (tone, 0.0f)) + h * (1 + tone), m);
                }
                out[ch][i] = dc[ch].hp (os[ch].down (x, F), cdc) * level[i];
                pk = std::max (pk, std::abs (out[ch][i]));
            }
            cv[i] = std::min (pk, 1.0f);
        }
    }
};
} // namespace mfr
