// 105 FILTER ARRAY - eight resonant bands at the manual's centre frequencies, each with its own AD envelope
// triggered by a 16-step pattern. "Envelope" morphs the shape: 0 choppy, 2 plucked, 5 tremolo, 6+ blurred, 8+ reversed.
// Patterns are original. Pattern 12 is generated from Seed.
#pragma once
#include "Module.h"
namespace mfr
{
inline uint8_t murfPattern (int pattern, int step, int seed) // bit b = band b fires
{
    static const uint8_t P[10][16]{
        {1, 2, 4, 8, 16, 32, 64, 128, 1, 2, 4, 8, 16, 32, 64, 128},                     // 2 staircase up
        {1, 2, 4, 8, 16, 32, 64, 128, 128, 64, 32, 16, 8, 4, 2, 1},                     // 3 up and down
        {0x81, 0, 0x18, 0, 0x42, 0, 0x24, 0, 0x81, 0, 0x18, 0x18, 0x42, 0, 0x24, 0x24}, // 4 mirrored pairs
        {0x0F, 0, 0, 0x10, 0xF0, 0, 0x04, 0, 0x0F, 0, 0x20, 0, 0xF0, 0, 0x80, 0x40},    // 5 low/high call and response
        {0x11, 0x22, 0x44, 0x88, 0x11, 0x22, 0x44, 0x88, 0x44, 0x22, 0x11, 0x22, 0x44, 0x88, 0x44, 0x22}, // 6 parallel fourths
        {0x03, 0x40, 0, 0x20, 0x0C, 0x80, 0, 0x10, 0x03, 0, 0x40, 0x20, 0x0C, 0, 0x80, 0x80}, // 7 bass pulse with hats
        {0x55, 0, 0xAA, 0, 0x55, 0, 0xAA, 0xAA, 0x55, 0x55, 0xAA, 0, 0x55, 0, 0xAA, 0x55},    // 8 odd / even
        {0x01, 0, 0, 0x08, 0, 0, 0x40, 0, 0, 0x02, 0, 0, 0x20, 0, 0x80, 0},                   // 9 sparse threes
        {0xFF, 0, 0, 0, 0x7E, 0, 0, 0, 0x3C, 0, 0, 0, 0x18, 0, 0x18, 0},                      // 10 closing iris
        {0x21, 0x84, 0x10, 0x42, 0x08, 0x81, 0x24, 0x10, 0x42, 0x09, 0x80, 0x24, 0x12, 0x40, 0x89, 0x20}}; // 11 scatter
    step &= 15;
    if (pattern == 11)
    {
        uint8_t m = 0;
        for (int b = 0; b < 8; ++b)
            if (hash01 ((uint32_t)(seed * 131 + step), (uint32_t)b) < 0.24f)
                m |= (uint8_t)(1 << b);
        return m;
    }
    return pattern <= 0 ? 0 : P[pattern - 1][step];
}
struct Murf105 final : Module
{
    enum
    {
        ON,
        B1,
        DRIVE = B1 + 8,
        PATTERN,
        SEED,
        LENGTH,
        RATE,
        SYNC,
        ENV,
        VOICE,
        SHIFT,
        LFOAMT,
        LFORATE,
        MIX,
        LEVEL
    };
    Svf f[2][8];
    float e[8]{};
    bool rising[8]{};
    Lfo lfo;
    double pos = 0;
    long long last = -1;
    float open = 0;
    void reset () override
    {
        for (auto& c : f)
            for (auto& b : c)
                b.reset();
        for (int i = 0; i < 8; ++i)
        {
            e[i] = 0;
            rising[i] = false;
        }
        lfo.reset (105);
        pos = 0;
        last = -1;
        open = 0;
    }
    static void shape (float x, float& a, float& d) // attack / decay in units of one step
    {
        static const float t[6][3]{{0, 0, 0.3f}, {2, 0, 1.4f}, {5, 1, 1}, {6.5f, 2.2f, 2.2f}, {8, 1, 0.06f}, {10, 0.45f, 0.02f}};
        int i = 0;
        while (i < 4 && x > t[i + 1][0])
            ++i;
        const float k = clampf ((x - t[i][0]) / (t[i + 1][0] - t[i][0]), 0, 1);
        a = lerpf (t[i][1], t[i + 1][1], k);
        d = lerpf (t[i][2], t[i + 1][2], k);
    }
    void process (const float* const* in, float* const* out, float* cv, int n, const PBuf* p, const Ctx& c) override
    {
        static const float mids[8]{200, 300, 450, 675, 1000, 1500, 2200, 3400}, bass[8]{110, 160, 240, 350, 525, 775, 1200, 1800};
        const DbBuf drive (p[DRIVE]), level (p[LEVEL]);
        const int pat = (int)p[PATTERN][0], seed = (int)p[SEED][0], len = std::max (1, (int)std::lround (p[LENGTH][0]));
        const double beats = syncBeats ((int)p[SYNC][0]);
        const bool isBass = p[VOICE][0] < 0.5f;
        const float* fr = isBass ? bass : mids;
        const float co = 1.0f - std::exp (-1.0f / (0.01f * sr));
        for (int i = 0; i < n; ++i)
        {
            double stepsPerSample;
            long long step;
            if (beats > 0)
            {
                stepsPerSample = c.beatInc / beats;
                step = (long long)std::floor ((c.beat + c.beatInc * i) / beats);
            }
            else
            {
                stepsPerSample = p[RATE][i] / sr;
                pos += stepsPerSample;
                if (pos >= 1.0e6)
                    pos -= 960000.0;
                step = (long long)pos;
            }
            if (step != last)
            {
                last = step;
                long long m = step % len;
                if (m < 0)
                    m += len;
                const int bits = murfPattern (pat, (int)m, seed);
                for (int b = 0; b < 8; ++b)
                    if (bits >> b & 1)
                        rising[b] = true;
            }
            float a, d;
            shape (p[ENV][i], a, d);
            const float minT = 0.003f * sr, stepT = (float)(1.0 / std::max (stepsPerSample, 1.0e-7));
            const float ua = 1 / std::max (a * stepT, minT), ud = 1 / std::max (d * stepT, minT);
            open += co * ((pat == 0 ? 1.0f : 0.0f) - open);
            const float shift = std::exp2 (p[SHIFT][i] / 12.0f + 0.1f * p[LFOAMT][i] * lfo.value (kSine));
            lfo.advance (p[LFORATE][i] / sr);
            const float x[2]{2 * softClip (0.5f * in[0][i] * drive[i]), 2 * softClip (0.5f * in[1][i] * drive[i])};
            float y[2]{}, sum = 0;
            for (int b = 0; b < 8; ++b)
            {
                if (rising[b])
                {
                    e[b] += ua;
                    if (e[b] >= 1)
                    {
                        e[b] = 1;
                        rising[b] = false;
                    }
                }
                else
                    e[b] = std::max (0.0f, e[b] - ud);
                const float env = e[b] * e[b] * (3 - 2 * e[b]), amp = std::max (env, open) * p[B1 + b][i] * 0.1f;
                sum += env;
                const float g = tanCoef (fr[b] * shift, sr);
                for (int ch = 0; ch < 2; ++ch)
                {
                    const auto o = f[ch][b].tick (x[ch], g, 0.22f);
                    y[ch] += amp * (isBass && b == 0 ? o.lp * 0.3f : o.bp);
                }
            }
            cv[i] = std::min (sum * 0.5f, 1.0f);
            const float m = p[MIX][i] * 0.01f;
            for (int ch = 0; ch < 2; ++ch)
                out[ch][i] = lerpf (x[ch], 2.6f * y[ch], m) * level[i];
        }
    }
};
} // namespace mfr
