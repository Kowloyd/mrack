// 104 ANALOG DELAY - bucket-brigade model. A fixed number of "buckets" is clocked at a variable rate:
// moving Time changes the clock, never the read position, so what is already in the line bends in pitch
// exactly like the hardware and there is nothing that could click. Filters: 3.0 kHz short / 1.7 kHz long at Tone 5.
#pragma once
#include "Module.h"
namespace mfr
{
struct Bbd
{
    static constexpr int N = 4096;
    float ring[N]{};
    int w = 0;
    double ph = 0;
    float prev = 0, o0 = 0, o1 = 0;
    void reset ()
    {
        std::memset (ring, 0, sizeof ring);
        w = 0;
        ph = 0;
        prev = o0 = o1 = 0;
    }
    float tick (float in, double inc) // inc = clock ticks per sample, bounded by the caller
    {
        const double e = ph + inc;
        const int k = (int)e;
        for (int j = 1; j <= k; ++j)
        {
            const float t = (float)(((double)j - ph) / inc);
            o0 = o1;
            o1 = ring[w];
            ring[w] = prev + (in - prev) * t;
            w = (w + 1) & (N - 1);
        }
        ph = e - k;
        prev = in;
        return o0 + (o1 - o0) * (float)ph;
    }
};
struct Delay104 final : Module
{
    enum
    {
        ON,
        DRIVE,
        TIME,
        RANGE,
        FB,
        TONE,
        LFOAMT,
        LFORATE,
        LFOWAVE,
        MIX,
        LEVEL
    };
    struct Ch
    {
        Bbd bbd;
        Svf pre[2], post[2];
        OnePole dc;
        float last = 0;
    } ch[2];
    Lfo lfo;
    OnePole slew;
    Rng rng;
    float range = 1;
    void reset () override
    {
        for (auto& c : ch)
        {
            c.bbd.reset();
            for (int i = 0; i < 2; ++i)
            {
                c.pre[i].reset();
                c.post[i].reset();
            }
            c.dc.s = 0;
            c.last = 0;
        }
        lfo.reset (104);
        slew.s = 0;
        rng.seed (7);
    }
    void process (const float* const* in, float* const* out, float* cv, int n, const PBuf* p, const Ctx&) override
    {
        const DbBuf drive (p[DRIVE]), level (p[LEVEL]);
        const bool lng = p[RANGE][0] > 0.5f;
        const int wave = (int)p[LFOWAVE][0];
        const float cs = OnePole::coef (200, sr), chp = OnePole::coef (25, sr), cr = OnePole::coef (30, sr);
        for (int i = 0; i < n; ++i)
        {
            const float mod = slew.lp (lfo.value (wave), cs);
            lfo.advance (p[LFORATE][i] / sr);
            cv[i] = mod;
            const float swing = p[LFOAMT][i] * 0.05f;             // like the unit: more LFO narrows the knob's range
            float t = std::log (p[TIME][i] / 40.0f) * 0.4342945f; // 0..1 over the 10:1 range
            t = clampf (t, swing, 1.0f - swing) + swing * mod;
            range += cr * ((lng ? 2.0f : 1.0f) - range);
            const float secs = 0.040f * std::pow (10.0f, t) * range;
            const double inc = std::min ((double)Bbd::N / ((double)secs * sr), 8.0);
            const float fc = std::min ((lng ? 1700.0f : 3000.0f) * std::exp2 ((p[TONE][i] - 5) * 0.4f), (float)(0.45 * inc * sr));
            const float g = tanCoef (fc, sr), fb = p[FB][i] * 0.125f, m = p[MIX][i] * 0.01f, hiss = rng.bi() * 1.5e-5f;
            for (int c = 0; c < 2; ++c)
            {
                auto& s = ch[c];
                const float dry = 2.0f * softClip (0.5f * in[c][i] * drive[i]);
                float x = 1.5f * softClip ((dry + fb * s.last + hiss) * 0.6667f);
                x = s.pre[1].tick (s.pre[0].tick (x, g, 1.848f).lp, g, 0.765f).lp;
                x = s.bbd.tick (x, inc);
                x = s.post[1].tick (s.post[0].tick (x, g, 1.848f).lp, g, 0.765f).lp;
                s.last = s.dc.hp (x, chp);
                out[c][i] = lerpf (dry, s.last, m) * level[i];
            }
        }
    }
};
} // namespace mfr
