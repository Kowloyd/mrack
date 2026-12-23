// 108 CLUSTER FLUX - one modulated line per side. Range + Mix give the three classic uses:
// Flange (0.6-10 ms, mix ~50 %), Chorus (5-50 ms, mix ~50 %), Vibrato (mix 100 %). Feedback is bipolar and self-oscillates.
#pragma once
#include "Module.h"
#include <vector>
namespace mfr
{
struct Flux108 final : Module
{
    enum
    {
        ON,
        DRIVE,
        TIME,
        RANGE,
        FB,
        LFOAMT,
        LFORATE,
        LFOWAVE,
        SPREAD,
        MIX,
        LEVEL
    };
    std::vector<float> mem;
    DelayLine dl[2];
    OnePole lp[2], dc[2], slew[2];
    Lfo lfo;
    float last[2]{};
    bool fresh = true;
    void prepare (float s) override
    {
        sr = s;
        int size = 1024;
        while ((float)size < 0.055f * s + 8)
            size *= 2;
        mem.assign ((size_t)size * 2, 0.0f);
        dl[0].attach (mem.data(), size);
        dl[1].attach (mem.data() + size, size);
        reset();
    }
    void reset () override
    {
        std::fill (mem.begin(), mem.end(), 0.0f);
        for (int c = 0; c < 2; ++c)
        {
            lp[c].s = dc[c].s = last[c] = 0;
        }
        lfo.reset (108);
        fresh = true;
    }
    void process (const float* const* in, float* const* out, float* cv, int n, const PBuf* p, const Ctx&) override
    {
        const DbBuf drive (p[DRIVE]), level (p[LEVEL]);
        const bool chorus = p[RANGE][0] > 0.5f;
        const int wave = (int)p[LFOWAVE][0];
        const float lo = chorus ? 5.0f : 0.6f, ratio = std::log2 ((chorus ? 50.0f : 10.0f) / lo);
        const float cs = OnePole::coef (90, sr), cl = OnePole::coef (chorus ? 9000.0f : 14000.0f, sr),
                    ch0 = OnePole::coef (15, sr);
        for (int i = 0; i < n; ++i)
        {
            const float sw = p[LFOAMT][i] * 0.05f, t = clampf (p[TIME][i] * 0.1f, sw, 1 - sw), fb = p[FB][i] * 0.125f,
                        m = p[MIX][i] * 0.01f;
            cv[i] = lfo.value (wave);
            for (int c = 0; c < 2; ++c)
            {
                const float mod = c ? lfo.value (wave, p[SPREAD][i] / 360.0f) : cv[i];
                const float target = lo * std::exp2 (ratio * (t + sw * mod)) * 0.001f * sr;
                if (fresh)
                    slew[c].s = target;
                const float d = slew[c].lp (target, cs), dry = 2.0f * softClip (0.5f * in[c][i] * drive[i]);
                dl[c].push (1.5f * softClip ((dry + fb * last[c] + 1.0e-6f) * 0.6667f));
                const float w = lp[c].lp (dl[c].read (std::max (d, 2.0f)), cl);
                last[c] = dc[c].hp (w, ch0);
                out[c][i] = lerpf (dry, last[c], m) * level[i];
            }
            fresh = false;
            lfo.advance (p[LFORATE][i] / sr);
        }
    }
};
} // namespace mfr
