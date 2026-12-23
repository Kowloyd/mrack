// 101 LOWPASS - circuit-informed transistor-ladder model.
// Each stage obeys dy/dt = w (tanh(x) - tanh(y)). Trapezoidal integration; the tanh terms are replaced by their
// secant gain at the last state, which makes the global feedback loop solvable without a unit delay, so
// tuning stays put near self-oscillation. Runs oversampled because the tanh stages create harmonics.
#pragma once
#include "Module.h"
namespace mfr
{
struct Ladder
{
    float s[4]{};
    void reset () { s[0] = s[1] = s[2] = s[3] = 0; }
    float tick (float in, float g, float k, bool fourPole, bool wild)
    {
        in += 1.0e-6f; // thermal floor: lets oscillation start from silence
        const float fbState = wild ? 1.6f * std::sin (1.3f * s[3]) : s[3];
        const float t0 = softClipGain (in - k * fbState);
        float t[4];
        for (int i = 0; i < 4; ++i)
            t[i] = softClipGain (s[i]);
        // y4 = A*u + B, u = in - k*y4
        float A = t0, B = 0, d[4];
        for (int i = 0; i < 4; ++i)
        {
            d[i] = 1.0f / (1.0f + g * t[i]);
            A = g * A * d[i];
            B = (g * B + s[i]) * d[i];
            if (i < 3)
            {
                A *= t[i];
                B *= t[i];
            }
        }
        float y4 = (A * in + B) / (1.0f + k * A);
        float x = t0 * (in - k * (wild ? 0.5f * (y4 + 1.6f * std::sin (1.3f * y4)) : y4)), y[4];
        for (int i = 0; i < 4; ++i)
        {
            y[i] = (s[i] + g * x) * d[i];
            const float ty = t[i] * y[i];
            s[i] = clampf (s[i] + 2.0f * g * (x - ty), -8.0f, 8.0f);
            x = ty;
        }
        return fourPole ? y[3] : y[1];
    }
};
struct Lowpass101 final : Module
{
    enum
    {
        ON,
        DRIVE,
        CUTOFF,
        RES,
        ENV,
        ATT,
        REL,
        SENS,
        SPEED,
        POLES,
        MODE,
        MIX,
        LEVEL
    };
    Ladder lad[2];
    Oversampler os[2];
    EnvFollower env, smooth;
    void reset () override
    {
        for (auto& l : lad)
            l.reset();
        for (auto& o : os)
            o.reset();
        env = {};
        smooth = {};
    }
    void process (const float* const* in, float* const* out, float* cv, int n, const PBuf* p, const Ctx& c) override
    {
        const int F = 1 << c.quality;
        const float osr = sr * (float)F;
        const DbBuf drive (p[DRIVE]), sens (p[SENS]), level (p[LEVEL]);
        const bool slow = p[SPEED][0] > 0.5f, four = p[POLES][0] > 0.5f, wild = p[MODE][0] > 0.5f;
        const float cs = EnvFollower::coefMs (60.0f, sr);
        for (int i = 0; i < n; ++i)
        {
            const float d = drive[i], l = in[0][i] * d, r = in[1][i] * d;
            const float rect = std::max (std::abs (l), std::abs (r)) * sens[i] * 1.4f;
            float e = env.tick (std::min (rect, 2.0f), EnvFollower::coefMs (p[ATT][i], sr), EnvFollower::coefMs (p[REL][i], sr));
            const float es = smooth.tick (e, cs, cs);
            if (slow)
                e = es;
            cv[i] = std::min (e, 1.0f);
            const float fc = p[CUTOFF][i] * std::exp2 (0.5f * p[ENV][i] * e);
            const float g = std::tan (kPi * clampf (fc, 5.0f, std::min (22000.0f, osr * 0.42f)) / osr);
            const float res = p[RES][i], k = res * (wild ? 0.62f : 0.515f); // k = 4 is the oscillation threshold (~7.8)
            const float comp = 1.0f + 0.3f * k;                             // partial make-up for the ladder's bass loss
            const float m = p[MIX][i] * 0.01f, lv = level[i];
            for (int ch = 0; ch < 2; ++ch)
            {
                float b[Oversampler::kMax];
                os[ch].up (ch ? r : l, b, F);
                for (int j = 0; j < F; ++j)
                    b[j] = lerpf (b[j], 2.2f * lad[ch].tick (b[j] * 0.4545f * comp, g, k, four, wild), m);
                out[ch][i] = os[ch].down (b, F) * lv;
            }
        }
    }
};
} // namespace mfr
