// 107 FREQ BOX - a VCO driven by the input: hard sync, audio-rate exponential FM and an envelope that opens the
// VCO's amplifier and bends its pitch. Edges are band-limited with polyBLEP (including the sync reset) on top of oversampling.
#pragma once
#include "Module.h"
#include "MF102_Ring.h"
namespace mfr
{
struct FreqBox107 final : Module
{
    enum
    {
        ON,
        DRIVE,
        FREQ,
        WAVE,
        SYNC,
        ENV,
        FM,
        TRACK,
        MIX,
        LEVEL
    };
    struct Vco
    {
        float ph = 0, held = 0, prevIn = 0;
        bool armed = false;
        static float naive (float t, float wv)
        {
            const float w[4]{t < 0.5f ? 4 * t - 1 : 3 - 4 * t, 2 * t - 1, t < 0.5f ? 1.0f : -1.0f, t < 0.12f ? 1.0f : -1.0f};
            const int i = std::min ((int)wv, 2);
            return lerpf (w[i], w[i + 1], wv - (float)i);
        }
        static float edges (float t, float dt, float wv)
        {
            float t5 = t + 0.5f, t12 = t + 0.88f;
            if (t5 >= 1)
                t5 -= 1;
            if (t12 >= 1)
                t12 -= 1;
            const float b0 = polyBlep (t, dt), w[4]{0, -b0, b0 - polyBlep (t5, dt), b0 - polyBlep (t12, dt)};
            const int i = std::min ((int)wv, 2);
            return lerpf (w[i], w[i + 1], wv - (float)i);
        }
        float tick (float in, float dt, float wv, bool sync) // returns one sample late so an edge can be corrected on both sides
        {
            float cur;
            ph += dt;
            if (ph >= 1)
                ph -= 1;
            if (in < -0.01f)
                armed = true;
            if (sync && armed && in > 0 && prevIn <= 0)
            {
                armed = false;
                const float frac = clampf (in / std::max (in - prevIn, 1.0e-9f), 0, 1); // time since the crossing, in samples
                float before = ph - frac * dt;
                if (before < 0)
                    before += 1;
                const float jump = 0.5f * (naive (0, wv) - naive (before, wv));
                ph = frac * dt;
                cur = naive (ph, wv) + jump * (2 * frac - frac * frac - 1);
                held += jump * frac * frac;
            }
            else
                cur = naive (ph, wv) + edges (ph, dt, wv);
            prevIn = in;
            const float o = held;
            held = cur;
            return o;
        }
    } vco[2];
    Oversampler up[2], down[2];
    EnvFollower env[2];
    OnePole dc[2], fmLp[2];
    void reset () override
    {
        for (int c = 0; c < 2; ++c)
        {
            vco[c] = {};
            up[c].reset();
            down[c].reset();
            env[c] = {};
            dc[c].s = fmLp[c].s = 0;
        }
    }
    void process (const float* const* in, float* const* out, float* cv, int n, const PBuf* p, const Ctx& c) override
    {
        const int F = 2 << c.quality;
        const float osr = sr * (float)F;
        const DbBuf drive (p[DRIVE]), level (p[LEVEL]);
        const bool sync = p[SYNC][0] > 0.5f, drone = p[TRACK][0] > 0.5f;
        const float ca = EnvFollower::coefMs (2, sr), cr = EnvFollower::coefMs (120, sr), cdc = OnePole::coef (8, sr);
        for (int i = 0; i < n; ++i)
        {
            const float m = p[MIX][i] * 0.01f, wv = clampf (p[WAVE][i], 0, 3), fm = p[FM][i] * 0.4f;
            float ce = 0;
            for (int ch = 0; ch < 2; ++ch)
            {
                float x[Oversampler::kMax];
                up[ch].up (in[ch][i] * drive[i], x, F);
                const float e = env[ch].tick (std::min (std::abs (in[ch][i] * drive[i]), 1.0f), ca, cr);
                ce = std::max (ce, e);
                const float f0 = p[FREQ][i] * std::exp2 (0.8f * p[ENV][i] * e), amp = drone ? 0.7f : std::min (1.6f * e, 1.0f);
                for (int j = 0; j < F; ++j)
                {
                    const float s = 1.5f * softClip (x[j] * 0.6667f);
                    const float f = fm > 0.001f ? f0 * std::exp2 (fm * s) : f0;
                    x[j] = lerpf (s, amp * vco[ch].tick (s, clampf (f / osr, 1.0e-7f, 0.22f), wv, sync), m);
                }
                out[ch][i] = dc[ch].hp (down[ch].down (x, F), cdc) * level[i];
            }
            cv[i] = ce;
        }
    }
};
} // namespace mfr
