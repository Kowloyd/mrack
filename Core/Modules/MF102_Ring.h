// 102 RING MOD - ideal four-quadrant multiplier with a phase-continuous carrier, 2x oversampled so that
// sum frequencies do not fold back. "Carr Lvl" adds the carrier bleed that real balanced modulators have.
#pragma once
#include "Module.h"
namespace mfr
{
inline float polyBlep (float t, float dt) // residual of a +2 step at t = 0
{
    if (t < dt)
    {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt)
    {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}
struct Ring102 final : Module
{
    enum
    {
        ON,
        DRIVE,
        FREQ,
        WAVE,
        LFOAMT,
        LFORATE,
        LFOWAVE,
        LEAK,
        MIX,
        LEVEL
    };
    Oversampler os[2];
    Lfo lfo;
    double ph = 0;
    OnePole slew;
    void reset () override
    {
        for (auto& o : os)
            o.reset();
        lfo.reset (102);
        ph = 0;
        slew.s = 0;
    }
    void process (const float* const* in, float* const* out, float* cv, int n, const PBuf* p, const Ctx& c) override
    {
        const int F = c.quality == 0 ? 1 : 2;
        const float osr = sr * (float)F;
        const DbBuf drive (p[DRIVE]), level (p[LEVEL]);
        const int wave = (int)p[WAVE][0], lw = p[LFOWAVE][0] > 0.5f ? kSquare : kSine;
        const float cs = OnePole::coef (400.0f, sr);
        for (int i = 0; i < n; ++i)
        {
            const float mod = slew.lp (lfo.value (lw), cs);
            lfo.advance (p[LFORATE][i] / sr);
            cv[i] = mod;
            const float f = std::min (p[FREQ][i] * std::exp2 (mod * p[LFOAMT][i] * 0.15f), 20000.0f); // full amount = 3 octaves
            const float dt = f / osr, m = p[MIX][i] * 0.01f, leak = p[LEAK][i] * 0.005f, d = drive[i], lv = level[i];
            float x[2][Oversampler::kMax];
            os[0].up (in[0][i], x[0], F);
            os[1].up (in[1][i], x[1], F);
            for (int j = 0; j < F; ++j)
            {
                const float t = (float)ph;
                float w;
                switch (wave)
                {
                case 1: w = t < 0.5f ? 4 * t - 1 : 3 - 4 * t; break;
                case 2:
                {
                    float t2 = t + 0.5f;
                    if (t2 >= 1)
                        t2 -= 1;
                    w = (t < 0.5f ? 1.0f : -1.0f) + polyBlep (t, dt) - polyBlep (t2, dt);
                    break;
                }
                case 3: w = 2 * t - 1 - polyBlep (t, dt); break;
                default: w = std::sin (kTwoPi * t);
                }
                ph += dt;
                if (ph >= 1.0)
                    ph -= 1.0;
                for (auto& ch : x)
                {
                    const float s = 2.0f * softClip (0.5f * d * ch[j]);
                    ch[j] = lerpf (s, s * w + leak * w, m);
                }
            }
            out[0][i] = os[0].down (x[0], F) * lv;
            out[1][i] = os[1].down (x[1], F) * lv;
        }
    }
};
} // namespace mfr
