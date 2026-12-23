// Shared DSP building blocks. Plain C++17, no JUCE.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace mfr
{

constexpr int kChunk = 32; // largest internal block; also the fixed latency of a graph cycle
constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline float clampf (float x, float lo, float hi)
{
    return x < lo ? lo : (x > hi ? hi : x);
}
inline float lerpf (float a, float b, float t)
{
    return a + (b - a) * t;
}
inline float dbToLin (float db)
{
    return std::pow (10.0f, db * 0.05f);
}

// tanh approximation, exact at 0 and +-1 beyond |x| = 3, C1 continuous.
inline float softClip (float x)
{
    x = clampf (x, -3.0f, 3.0f);
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}
// softClip(x)/x : the "gain" of the nonlinearity, used to linearise the ladder per sample.
inline float softClipGain (float x)
{
    const float a = std::abs (x);
    if (a > 3.0f)
        return 1.0f / a;
    return (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

struct Rng // xorshift32, deterministic
{
    uint32_t s = 0x9E3779B9u;
    void seed (uint32_t v)
    {
        s = v * 2654435761u ^ 0x5bd1e995u;
        if (! s)
            s = 1;
        next();
        next();
    }
    uint32_t next ()
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    float uni () { return (float)(next() >> 8) * (1.0f / 16777216.0f); }
    float bi () { return uni() * 2.0f - 1.0f; }
    int below (int n) { return n <= 0 ? 0 : (int)(next() % (uint32_t)n); }
};
inline float hash01 (uint32_t a, uint32_t b)
{
    uint32_t h = a * 0x85ebca6bu ^ (b + 0x9E3779B9u) * 0xc2b2ae35u;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    h ^= h >> 15;
    return (float)(h >> 8) * (1.0f / 16777216.0f);
}

// Parameter as seen by a module: per-sample buffer, or one value when it is settled.
struct PBuf
{
    const float* v = nullptr;
    bool constant = true;
    float operator[] (int i) const { return v[constant ? 0 : i]; }
};
struct DbBuf // same, converted from dB to linear gain
{
    PBuf p;
    float g;
    explicit DbBuf (PBuf b) : p (b), g (dbToLin (b.v[0])) {}
    float operator[] (int i) const { return p.constant ? g : dbToLin (p.v[i]); }
};

struct OnePole
{
    float s = 0.0f;
    static float coef (float hz, float sr) { return 1.0f - std::exp (-kTwoPi * std::min (hz, sr * 0.49f) / sr); }
    float lp (float x, float c)
    {
        s += c * (x - s);
        return s;
    }
    float hp (float x, float c)
    {
        s += c * (x - s);
        return x - s;
    }
};

struct Svf // trapezoidal state-variable filter
{
    float a = 0, b = 0;
    struct Out
    {
        float lp, bp;
    };
    Out tick (float x, float g, float k) // g = tan(pi f/sr), k = 1/Q ; bp is normalised to unity peak
    {
        const float h = 1.0f / (1.0f + g * (g + k));
        const float v3 = x - b;
        const float v1 = h * (a + g * v3);
        const float v2 = b + g * v1;
        a = 2.0f * v1 - a;
        b = 2.0f * v2 - b;
        return {v2, v1 * k};
    }
    void reset () { a = b = 0; }
};
inline float tanCoef (float hz, float sr)
{
    return std::tan (kPi * clampf (hz, 1.0f, sr * 0.47f) / sr);
}

struct EnvFollower
{
    float e = 0;
    float tick (float rect, float att, float rel)
    {
        e += (rect > e ? att : rel) * (rect - e);
        return e;
    }
    static float coefMs (float ms, float sr) { return 1.0f - std::exp (-1.0f / (std::max (ms, 0.05f) * 0.001f * sr)); }
};

// ---- Oversampling: cascaded half-band polyphase all-pass filters (minimum latency, safe in loops).
struct HalfBand
{
    static constexpr int N = 6;
    float ax[N]{}, ay[N]{}, bx[N]{}, by[N]{};
    static float path (float x, const float* c, float* xs, float* ys)
    {
        for (int i = 0; i < N; ++i)
        {
            const float y = xs[i] + (x - ys[i]) * c[i];
            xs[i] = x;
            ys[i] = y;
            x = y;
        }
        return x;
    }
    static const float* ca ()
    {
        static const float c[N]{0.0366815022f, 0.2746317594f, 0.5610989698f, 0.7697418339f, 0.8922608180f, 0.9620945484f};
        return c;
    }
    static const float* cb ()
    {
        static const float c[N]{0.1365476246f, 0.4231386174f, 0.6775400500f, 0.8398896248f, 0.9315419600f, 0.9878163707f};
        return c;
    }
    void up (float x, float& y0, float& y1)
    {
        y0 = path (x, ca(), ax, ay);
        y1 = path (x, cb(), bx, by);
    }
    float down (float x0, float x1)
    {
        const float a = path (x1, ca(), ax, ay), b = path (x0, cb(), bx, by);
        return 0.5f * (a + b);
    }
    void reset () { *this = HalfBand(); }
};
struct Oversampler // factor 1, 2, 4 or 8 ; one instance per channel
{
    static constexpr int kMax = 8;
    HalfBand u[3], d[3];
    void reset ()
    {
        for (auto& h : u)
            h.reset();
        for (auto& h : d)
            h.reset();
    }
    void up (float x, float* y, int factor)
    {
        y[0] = x;
        for (int stage = 0, n = 1; n < factor; ++stage, n *= 2)
        {
            float t[kMax];
            std::copy (y, y + n, t);
            for (int j = 0; j < n; ++j)
                u[stage].up (t[j], y[2 * j], y[2 * j + 1]);
        }
    }
    float down (float* y, int factor)
    {
        int stage = 0;
        for (int f = factor; f > 2; f /= 2)
            ++stage;
        for (int n = factor; n > 1; n /= 2, --stage)
            for (int j = 0; j < n / 2; ++j)
                y[j] = d[stage].down (y[2 * j], y[2 * j + 1]);
        return y[0];
    }
};

// ---- LFO shared by the modules that have one on the panel.
enum LfoWave
{
    kSine,
    kTri,
    kSquare,
    kSaw,
    kRamp,
    kStep,
    kSmoothRnd,
    kLane // drawn in the sequencer lane of the same number
};
struct Lfo
{
    double ph = 0;
    float r0 = 0, r1 = 0;
    Rng rng;
    void advance (double inc)
    {
        ph += inc;
        if (ph >= 1.0)
        {
            ph -= std::floor (ph);
            r0 = r1;
            r1 = rng.bi();
        }
    }
    float value (int wave, float offset = 0.0f) const
    {
        float p = (float)ph + offset;
        p -= std::floor (p);
        switch (wave)
        {
        case kTri: return p < 0.25f ? 4 * p : (p < 0.75f ? 2 - 4 * p : 4 * p - 4);
        case kSquare: return p < 0.5f ? 1.0f : -1.0f;
        case kSaw: return 1.0f - 2.0f * p;  // fast rise, slow fall
        case kRamp: return 2.0f * p - 1.0f; // slow rise, fast fall
        case kStep: return r1;
        case kSmoothRnd:
        {
            const float t = 0.5f - 0.5f * std::cos (kPi * (float)ph);
            return lerpf (r0, r1, t);
        }
        default: return std::sin (kTwoPi * p);
        }
    }
    void reset (uint32_t seed)
    {
        ph = 0;
        rng.seed (seed);
        r0 = 0;
        r1 = rng.bi();
    }
};

struct DelayLine // power-of-two ring, 4-point Hermite read
{
    float* d = nullptr;
    int mask = 0, w = 0;
    void attach (float* mem, int size)
    {
        d = mem;
        mask = size - 1;
        w = 0;
    }
    void push (float x)
    {
        d[w & mask] = x;
        ++w;
        w &= mask;
    }
    float read (float delay) const // delay in samples behind the newest one, >= 1
    {
        const int i = (int)delay;
        const float f = delay - (float)i;
        const int n = w - 1 - i;
        const float y0 = d[(n + 1) & mask], y1 = d[n & mask], y2 = d[(n - 1) & mask], y3 = d[(n - 2) & mask];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
};
} // namespace mfr
