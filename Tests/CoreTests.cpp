// Measures the DSP core against the numbers in the owner's manuals and checks engine behaviour. No framework, no JUCE.
#include "../Core/Engine.h"
#include "../Core/Modules/MF105_Murf.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <set>
#include <string>
#if defined(__SSE__) || defined(_M_X64)
#include <xmmintrin.h>
#endif
using namespace mfr;
static std::atomic<long> gAllocs{0};
static thread_local bool gWatch = false;
void* operator new (std::size_t n)
{
    if (gWatch)
        ++gAllocs;
    if (void* p = std::malloc (n ? n : 1))
        return p;
    throw std::bad_alloc();
}
void operator delete (void* p) noexcept
{
    if (gWatch)
        ++gAllocs;
    std::free (p);
}
void operator delete (void* p, std::size_t) noexcept
{
    if (gWatch)
        ++gAllocs;
    std::free (p);
}

static int fails = 0, checks = 0;
static void check (bool ok, const std::string& what, double v = 0)
{
    ++checks;
    if (! ok)
        ++fails;
    std::printf ("%s %-66s %g\n", ok ? "  ok  " : " FAIL ", what.c_str(), v);
}
using Buf = std::vector<float>;
static double amp (const Buf& x, double f, double sr, size_t from = 0) // Hann-windowed single-bin level
{
    double re = 0, im = 0, w = 0;
    const size_t n = x.size() - from;
    for (size_t i = 0; i < n; ++i)
    {
        const double h = 0.5 - 0.5 * std::cos (2 * M_PI * (double)i / (double)n), p = 2 * M_PI * f * (double)i / sr;
        re += h * x[from + i] * std::cos (p);
        im += h * x[from + i] * std::sin (p);
        w += h;
    }
    return 2 * std::sqrt (re * re + im * im) / w;
}
static double dB (double a)
{
    return 20 * std::log10 (std::max (a, 1e-12));
}
static double rms (const Buf& x, size_t from = 0)
{
    double s = 0;
    for (size_t i = from; i < x.size(); ++i)
        s += x[i] * x[i];
    return std::sqrt (s / (double)(x.size() - from));
}
static double peak (const Buf& x, size_t from = 0)
{
    double p = 0;
    for (size_t i = from; i < x.size(); ++i)
        p = std::max (p, (double)std::abs (x[i]));
    return p;
}
static bool finite (const Buf& x)
{
    for (float v : x)
        if (! std::isfinite (v))
            return false;
    return true;
}
static Buf sine (double f, double a, double sec, double sr)
{
    Buf b ((size_t)(sec * sr));
    for (size_t i = 0; i < b.size(); ++i)
        b[i] = (float)(a * std::sin (2 * M_PI * f * (double)i / sr));
    return b;
}
static Buf noise (double a, double sec, double sr)
{
    Rng r;
    r.seed (5);
    Buf b ((size_t)(sec * sr));
    for (auto& v : b)
        v = (float)a * r.bi();
    return b;
}

// Runs one module directly.
static Buf run (int type, const std::string& settings, const Buf& in, double sr, int quality = 1, Buf* right = nullptr,
                Buf* cvOut = nullptr)
{
    auto m = createModule (type);
    m->prepare ((float)sr);
    auto& d = moduleDef (type);
    std::vector<float> v;
    for (int i = 0; i < d.count; ++i)
        v.push_back (d.params[i].def);
    std::string id, s = settings + " ";
    size_t pos = 0, e;
    while ((e = s.find (' ', pos)) != std::string::npos)
    {
        auto t = s.substr (pos, e - pos);
        pos = e + 1;
        auto q = t.find ('=');
        if (q == std::string::npos)
            continue;
        bool ok = false;
        for (int i = 0; i < d.count; ++i)
            if (t.substr (0, q) == d.params[i].key)
            {
                v[(size_t)i] = std::stof (t.substr (q + 1));
                ok = true;
            }
        if (! ok)
        {
            std::printf ("bad key %s\n", t.c_str());
            std::exit (2);
        }
    }
    PBuf p[kMaxModuleParams];
    for (int i = 0; i < d.count; ++i)
        p[i] = {&v[(size_t)i], true};
    Ctx c;
    c.sr = (float)sr;
    c.quality = quality;
    c.beatInc = 2.0 / sr;
    Buf l (in.size()), r (in.size()), cv (in.size());
    for (size_t i = 0; i < in.size(); i += kChunk)
    {
        const int n = (int)std::min ((size_t)kChunk, in.size() - i);
        const float* ii[2]{&in[i], &in[i]};
        float* oo[2]{&l[i], &r[i]};
        m->process (ii, oo, &cv[i], n, p, c);
        c.beat += c.beatInc * n;
    }
    if (right)
        *right = r;
    if (cvOut)
        *cvOut = cv;
    return l;
}
static double findPeak (const Buf& x, double lo, double hi, double sr, size_t from, double step)
{
    double best = 0, bf = lo;
    for (double f = lo; f <= hi; f += step)
    {
        const double a = amp (x, f, sr, from);
        if (a > best)
        {
            best = a;
            bf = f;
        }
    }
    return bf;
}
static double response (int type, const std::string& s, double f, double sr)
{
    return dB (amp (run (type, s, sine (f, 0.02, 0.6, sr), sr), f, sr, (size_t)(0.3 * sr)) / 0.02);
}

struct Rig
{
    std::unique_ptr<Engine> owner = std::make_unique<Engine>(); // on the heap: Windows gives main() only 1 MB of stack
    Engine& e = *owner;
    double sr;
    Rig (const Patch& p, double rate = 48000) : sr (rate)
    {
        e.setPatch (p);
        e.prepare (rate);
    }
    Buf operator() (const Buf& in, int block = 256, const Buf* inR = nullptr, Buf* outR = nullptr, bool playing = false)
    {
        Buf l (in.size()), r (in.size());
        double ppq = 0;
        for (size_t i = 0; i < in.size();)
        {
            const int n = (int)std::min ((size_t)block, in.size() - i);
            const float* ii[2]{&in[i], inR ? &(*inR)[i] : &in[i]};
            float* oo[2]{&l[i], &r[i]};
            Transport t;
            t.valid = playing;
            t.playing = playing;
            t.ppq = ppq;
            e.process (ii, oo, n, t);
            ppq += n * 2.0 / sr;
            i += (size_t)n;
        }
        if (outR)
            *outR = r;
        return l;
    }
};

int main ()
{
    std::setvbuf (stdout, nullptr, _IONBF, 0); // so a crash still shows how far it got
    std::printf ("engine object: %zu bytes\n", sizeof (Engine));
#if defined(__SSE__) || defined(_M_X64)
    _mm_setcsr (_mm_getcsr() | 0x8040);
#endif
    const double sr = 48000;
    const std::string wet = " mix=100";
    std::puts ("--- oversampler");
    {
        Oversampler o;
        Buf x = sine (18000, 1, .2, sr), y (x.size());
        for (size_t i = 0; i < x.size(); ++i)
        {
            float b[8];
            o.up (x[i], b, 4);
            y[i] = o.down (b, 4);
        }
        check (std::abs (dB (amp (y, 18000, sr, 2000))) < 0.05, "4x round trip is flat at 18 kHz (dB)",
               dB (amp (y, 18000, sr, 2000)));
    }
    std::puts ("--- 101 lowpass");
    {
        const std::string s = "cutoff=1000 res=0 env=0";
        const double a4 = response (tLowpass, s, 4000, sr) - response (tLowpass, s, 8000, sr),
                     a2 = response (tLowpass, s + " poles=0", 4000, sr) - response (tLowpass, s + " poles=0", 8000, sr);
        check (a4 > 21 && a4 < 26, "4-pole slope 4-8 kHz (dB/oct)", a4);
        check (a2 > 9.5 && a2 < 13.5, "2-pole slope 4-8 kHz (dB/oct)", a2);
        for (double r : {44100., 48000., 88200., 96000., 176400., 192000.})
        {
            Buf y = run (tLowpass, "cutoff=1000 res=9 env=0", Buf ((size_t)(1.2 * r), 0.f), r);
            const size_t fr = (size_t)(0.8 * r);
            const double f = findPeak (y, 850, 1150, r, fr, 5);
            check (std::abs (f - 1000) < 40 && rms (y, fr) > 0.05 && peak (y) < 4,
                   "self-oscillates near cutoff 1000 Hz at " + std::to_string ((int)r), f);
        }
        check (rms (run (tLowpass, "cutoff=1000 res=7 env=0", Buf (48000, 0.f), sr), 40000) < 1e-3,
               "no oscillation at resonance 7");
        Buf y = run (tLowpass, "cutoff=12000 res=10 env=10 drive=36 mode=1", noise (1, 1, sr), sr);
        check (finite (y) && peak (y) < 20, "bounded at extreme settings (peak)", peak (y));
        Buf lo = run (tLowpass, "cutoff=200 env=8 res=0", sine (1500, .02, .5, sr), sr),
            hi = run (tLowpass, "cutoff=200 env=8 res=0", sine (1500, .6, .5, sr), sr);
        check (dB (rms (hi, 12000) / .6) - dB (rms (lo, 12000) / .02) > 15, "envelope opens the filter with level (dB)",
               dB (rms (hi, 12000) / .6) - dB (rms (lo, 12000) / .02));
    }
    std::puts ("--- 102 ring modulator (manual: 500 Hz x 100 Hz gives 400 + 600 only)");
    {
        Buf y = run (tRing, "freq=100", sine (500, .1, 1, sr), sr);
        const double a = dB (amp (y, 400, sr) / .1), b = dB (amp (y, 600, sr) / .1);
        check (std::abs (a + 6) < .3 && std::abs (b + 6) < .3, "sidebands 400/600 Hz at -6 dB", a);
        check (dB (amp (y, 500, sr) / .1) < -70 && dB (amp (y, 100, sr) / .1) < -70, "500 and 100 Hz suppressed (dB)",
               std::max (dB (amp (y, 500, sr) / .1), dB (amp (y, 100, sr) / .1)));
        Buf z = run (tRing, "freq=4000", sine (21000, .3, .5, sr), sr);
        check (dB (amp (z, 23000, sr, 4000) / .3) < -50, "25 kHz sum product does not fold to 23 kHz (dB)",
               dB (amp (z, 23000, sr, 4000) / .3));
    }
    std::puts ("--- 103 phaser");
    {
        auto notch = [&] (const std::string& s, double lo, double hi)
        {
            double best = 99, bf = 0;
            for (double f = lo; f < hi; f *= 1.03)
            {
                const double r = response (tPhaser, s, f, sr);
                if (r < best)
                {
                    best = r;
                    bf = f;
                }
            }
            return bf;
        };
        const std::string s = "lfoamt=0 res=0";
        const double n1 = notch (s, 200, 600), n2 = notch (s, 800, 1800), n3 = notch (s, 3000, 8000);
        check (std::abs (n2 / 1200 - 1) < .06, "6-stage mid-shift notch near 1.2 kHz", n2);
        check (std::log2 (n2 / n1) > 1.7 && std::log2 (n3 / n2) < 2.1, "notches about two octaves apart (oct)",
               std::log2 (n2 / n1));
        const double t1 = notch (s + " stages=1", 700, 1190), t2 = notch (s + " stages=1", 1210, 2200);
        check (std::log2 (t2 / t1) < 1, "12-stage spacing is about half (oct)", std::log2 (t2 / t1));
        check (response (tPhaser, s, 1200, sr) < -30 && response (tPhaser, s + " out=1", 1200, sr) > -1,
               "Aux output is the complement of Main");
        Buf y = run (tPhaser, "res=10 lfoamt=10 lforate=250 stages=1 drive=36", noise (1, 1, sr), sr);
        check (finite (y) && peak (y) < 30, "bounded at extreme settings (peak)", peak (y));
    }
    std::puts ("--- 104 analog delay");
    {
        for (double r : {44100., 96000., 192000.})
        {
            Buf x ((size_t)(0.6 * r), 0.f);
            for (size_t i = 0; i < (size_t)(0.004 * r); ++i)
                x[i] = .5f * (float)std::sin (M_PI * (double)i / (0.004 * r));
            Buf y = run (tDelay, "time=200 fb=0" + wet, x, r);
            size_t pk = 0;
            for (size_t i = 0; i < y.size(); ++i)
                if (std::abs (y[i]) > std::abs (y[pk]))
                    pk = i;
            const double ms = 1000 * ((double)pk / r) - 2;
            check (std::abs (ms - 200) < 1.5, "200 ms echo arrives on time at " + std::to_string ((int)r) + " (ms)", ms);
        }
        const double a = response (tDelay, "tone=5 fb=0 time=100" + wet, 3000, sr),
                     b = response (tDelay, "tone=5 fb=0 time=100 range=1" + wet, 1700, sr);
        check (a < -3 && a > -9, "short range -6 dB near 3.0 kHz (dB)", a);
        check (b < -3 && b > -9, "long range -6 dB near 1.7 kHz (dB)", b);
        Buf burst ((size_t)sr * 8, 0.f);
        for (size_t i = 0; i < 9600; ++i)
            burst[i] = (float)(.3 * std::sin (2 * M_PI * 300 * (double)i / sr));
        Buf d = run (tDelay, "time=100 fb=6.5" + wet, burst, sr), o = run (tDelay, "time=100 fb=9.5" + wet, burst, sr);
        check (rms (d, (size_t)(7 * sr)) < 1e-3, "feedback 6.5 decays");
        check (rms (o, (size_t)(7 * sr)) > .1 && peak (o) < 2, "feedback 9.5 sustains and stays bounded (peak)", peak (o));
        Buf s = run (tDelay, "time=200 fb=0 lfoamt=3 lfowave=2 lforate=2" + wet, sine (400, .3, 2, sr), sr);
        double jump = 0;
        for (size_t i = 24000; i + 1 < s.size(); ++i)
            jump = std::max (jump, (double)std::abs (s[i + 1] - s[i]));
        check (jump < .3 * 2 * M_PI * 3000 / sr, "square-wave clock modulation has no clicks (max step)", jump);
    }
    std::puts ("--- 105 filter array");
    {
        const double mids[8]{200, 300, 450, 675, 1000, 1500, 2200, 3400};
        bool ok = true;
        double worst = 0;
        for (int b = 0; b < 8; ++b)
        {
            std::string s = "pattern=0";
            for (int k = 0; k < 8; ++k)
                s += " b" + std::to_string (k + 1) + (k == b ? "=10" : "=0");
            double best = -99, bf = 0;
            for (double f = mids[b] * .7; f < mids[b] * 1.4; f *= 1.02)
            {
                const double r = response (tMurf, s, f, sr);
                if (r > best)
                {
                    best = r;
                    bf = f;
                }
            }
            worst = std::max (worst, std::abs (bf / mids[b] - 1));
            ok &= std::abs (bf / mids[b] - 1) < .03;
        }
        check (ok, "all eight Mids bands peak at the manual's frequencies (max error)", worst);
        bool fired = true;
        for (int st = 0; st < 8; ++st)
            fired &= murfPattern (1, st, 0) == 1 << st;
        check (fired, "pattern 2 climbs the bands one step at a time");
        Buf x = noise (.3, 2, sr), y1 = run (tMurf, "pattern=1 rate=4 env=1", x, sr);
        double lo = 9, hi = 0;
        for (size_t w = 0; w + 1200 < y1.size(); w += 1200)
        {
            Buf q (y1.begin() + (long)w, y1.begin() + (long)w + 1200);
            lo = std::min (lo, rms (q));
            hi = std::max (hi, rms (q));
        }
        check (dB (hi / lo) > 20, "animation gates the sound (dB)", dB (hi / lo));
    }
    std::puts ("--- 107 freq box");
    {
        for (double r : {44100., 192000.})
        {
            Buf y = run (tFreqBox, "freq=440 sync=0 track=1 wave=0" + wet, Buf ((size_t)r, 0.f), r);
            check (std::abs (findPeak (y, 430, 450, r, 0, .25) - 440) < .5, "oscillator frequency (Hz)",
                   findPeak (y, 430, 450, r, 0, .25));
        }
        Buf y = run (tFreqBox, "freq=1234 sync=0 track=1 wave=1" + wet, Buf (48000, 0.f), sr);
        double worst = -200;
        for (int h = 20; h < 150; ++h)
        {
            double f = std::fmod (1234.0 * h, sr);
            if (f > sr / 2)
                f = sr - f;
            const double off = std::fmod (f, 1234.0);
            if (off > 40 && off < 1194)
                worst = std::max (worst, dB (amp (y, f, sr, 4800)));
        }
        check (worst < -60 && worst > -199, "saw 1234 Hz: loudest alias of harmonics 20-149 (dB)", worst);
        Buf z = run (tFreqBox, "freq=700 wave=1 sync=1 drive=6" + wet, sine (220, .5, 1, sr), sr);
        check (amp (z, 220, sr) > .02 && dB (amp (z, 700, sr, 4800)) < dB (amp (z, 660, sr, 4800)) - 20,
               "hard sync locks 700 Hz to harmonics of 220 Hz (dB)", dB (amp (z, 700, sr, 4800)) - dB (amp (z, 660, sr, 4800)));
        Buf q = run (tFreqBox, "freq=400 sync=0" + wet, Buf (48000, 0.f), sr);
        check (peak (q) < 1e-4, "VCA is closed without input");
    }
    std::puts ("--- 108 cluster flux (manual: 10 ms = 100 Hz comb, negative feedback = odd multiples of 50 Hz)");
    {
        const std::string s = "time=10 lfoamt=0 mix=50 ";
        const double p1 = response (tFlux, s + "fb=5", 300, sr), p2 = response (tFlux, s + "fb=5", 350, sr),
                     n1 = response (tFlux, "time=10 lfoamt=0 mix=100 fb=-5", 300, sr),
                     n2 = response (tFlux, "time=10 lfoamt=0 mix=100 fb=-5", 350, sr);
        check (p1 - p2 > 8, "positive: 300 Hz over 350 Hz (dB)", p1 - p2);
        check (n2 - n1 > 8, "negative: 350 Hz over 300 Hz (dB)", n2 - n1);
        Buf y = run (tFlux, "fb=10 lfoamt=10 lforate=50 drive=28", noise (1, 2, sr), sr);
        check (finite (y) && peak (y) < 8, "bounded at extreme settings (peak)", peak (y));
    }
    std::puts ("--- 109 saturator");
    {
        Buf y = run (tSat, "drive=24", sine (500, .5, .5, sr), sr);
        check (dB (amp (y, 1500, sr, 4800) / amp (y, 500, sr, 4800)) > -20, "third harmonic (dB)",
               dB (amp (y, 1500, sr, 4800) / amp (y, 500, sr, 4800)));
        check (dB (amp (y, 1000, sr, 4800)) < -60, "no even harmonics without bias (dB)", dB (amp (y, 1000, sr, 4800)));
        Buf b = run (tSat, "drive=24 bias=6", sine (500, .5, .5, sr), sr);
        check (dB (amp (b, 1000, sr, 4800)) > -40, "bias adds the second harmonic (dB)", dB (amp (b, 1000, sr, 4800)));
        Buf a = run (tSat, "drive=24", sine (7000, .5, .5, sr), sr, 1),
            a2 = run (tSat, "drive=24", sine (7000, .5, .5, sr), sr, 2);
        check (dB (amp (a, 13000, sr, 4800) / amp (a, 7000, sr, 4800)) < -40, "5th harmonic alias, Normal (dB)",
               dB (amp (a, 13000, sr, 4800) / amp (a, 7000, sr, 4800)));
        check (dB (amp (a2, 13000, sr, 4800) / amp (a2, 7000, sr, 4800)) < -60, "5th harmonic alias, High (dB)",
               dB (amp (a2, 13000, sr, 4800) / amp (a2, 7000, sr, 4800)));
    }

    std::puts ("--- graph");
    const Buf x = noise (.3, 1, sr);
    {
        Patch p = Patch::init();
        Rig r (p);
        Buf y = r (x);
        double e = 0;
        for (size_t i = 4800; i < x.size(); ++i)
            e = std::max (e, (double)std::abs (x[i] - y[i]));
        check (e < 1e-5, "input > bus A > output is transparent (error)", e);
    }
    {
        Patch p;
        p.connect (kNodeIn, kNodeBus, .5f);
        p.connect (kNodeIn, kNodeBus + 1, .5f);
        Rig r (p);
        Buf y = r (x);
        double e = 0;
        for (size_t i = 4800; i < x.size(); ++i)
            e = std::max (e, (double)std::abs (x[i] - y[i]));
        check (e < 1e-5, "split and merge sums exactly (error)", e);
        p.set ("busB.pol", 1);
        Rig q (p);
        y = q (x);
        check (peak (y, 9600) < 1e-5, "polarity invert nulls the parallel path", peak (y, 9600));
    }
    {
        Patch p;
        int s = p.addModule (tSat);
        p.connect (kNodeIn, s);
        p.connect (s, kNodeBus);
        p.values[(size_t)slotParam (s, 0)] = 0;
        Rig r (p);
        Buf y = r (x);
        double e = 0;
        for (size_t i = 4800; i < x.size(); ++i)
            e = std::max (e, (double)std::abs (x[i] - y[i]));
        check (e < 1e-5, "bypassed module passes audio untouched (error)", e);
    }
    {
        Patch p = Patch::init();
        Buf rr = sine (300, .2, 1, sr), l0 (rr.size(), 0.f), outR;
        Rig r (p);
        Buf y = r (l0, 256, &rr, &outR);
        check (peak (y) < 1e-6 && peak (outR) > .15, "left and right stay separate");
    }
    {
        Patch p;
        const int a = p.addModule (tLowpass), b = p.addModule (tDelay);
        check (! p.connect (a, kNodeIn) && ! p.connect (kNodeBus, a) && ! p.connect (a, 31) && p.connect (a, b) &&
                   ! p.connect (a, b),
               "invalid and duplicate connections are refused");
        p.connect (b, a);
        auto o = computeOrder (p);
        check (o.order.size() == 2 && o.feedback[1] && ! o.feedback[0], "cycle is detected and one edge becomes feedback");
        check (! p.connectCv (cvLfo, slotParam (a, 10), .5f), "switches refuse CV");
    }
    {
        Patch p;
        for (int i = 0; i < 6; ++i)
            p.addModule (tLowpass);
        check (p.modules.size() == (size_t)kInstances, "instance limit per type holds", (double)p.modules.size());
    }
    {
        Patch p;
        parseCompact ("t|t|in>ring1>lpf1>delay1>a; delay1>ring1:0.8@37|ring1.freq=30 delay1.fb=3|lfo1>lpf1.cutoff=0.3 "
                      "delay1.out>ring1.freq=0.1",
                      p);
        Rig a (p), b (p);
        Buf y1 = a (x, 512), y2 = b (x, 17);
        double e = 0;
        for (size_t i = 0; i < x.size(); ++i)
            e = std::max (e, (double)std::abs (y1[i] - y2[i]));
        check (rms (y1) > .01 && e < .05, "host block size 512 vs 17 gives the same patch (max diff)", e);
    }
    std::puts ("--- feedback protection");
    for (const char* loop : {"in>ring1>lpf1>delay1>a; delay1>ring1:2", "in>delay1>flux1>phase1>a; phase1>delay1:2",
                             "in>fbox1>ring1>delay1>a; delay1>fbox1:2", "in>sat1>a; sat1>sat1:2"})
        for (int mode = 0; mode < 2; ++mode)
        {
            Patch p;
            parseCompact (std::string ("t|t|") + loop + "|fb.level=150|", p);
            p.set ("fb.mode", (float)mode);
            p.set ("master.limiter", 0);
            Rig r (p);
            Buf in = noise (.5, 6, sr);
            std::fill (in.begin() + 24000, in.end(), 0.f);
            Buf y = r (in);
            check (finite (y) && peak (y) <= 4 && r.e.recovered == 0, std::string (mode ? "advanced " : "control  ") + loop,
                   peak (y, 48000 * 4));
        }
    {
        Patch p;
        parseCompact ("t|t|in>sat1>a; sat1>sat1:1.5@20|fb.level=150 fb.mode=1 sat1.drive=20|", p);
        Rig r (p);
        Buf in = noise (.5, 1, sr);
        Buf y = r (in);
        std::fill (in.begin(), in.end(), 0.f);
        y = r (in);
        const double loud = rms (y, 24000);
        r.e.setParamNorm (g::fb (g::fKill), 1);
        y = r (in);
        check (loud > .05 && rms (y, 24000) < 1e-3, "advanced mode self-sustains, Kill silences it (rms before)", loud);
    }
    std::puts ("--- live changes");
    {
        Patch p = Patch::init();
        Rig r (p);
        Buf s = sine (200, .3, .2, sr);
        Buf y;
        double step = 0, allocs = 0;
        float last = 0;
        gAllocs = 0;
        Rng rng;
        for (int k = 0; k < 60; ++k)
        {
            const int t = rng.below (8);
            if (p.freeSlot (t) >= 0 && rng.uni() < .7f)
            {
                const int m = p.addModule (t);
                p.connect (kNodeIn, m);
                p.connect (m, kNodeBus, .3f);
            }
            else if (! p.modules.empty())
                p.removeModule (p.modules[(size_t)rng.below ((int)p.modules.size())].slot);
            r.e.setPatch (p);
            Buf l (2048), rb (2048);
            for (size_t i = 0; i < 2048; i += 128)
            {
                const float* ii[2]{&s[i], &s[i]};
                float* oo[2]{&l[i], &rb[i]};
                gWatch = true;
                r.e.process (ii, oo, 128, {});
                gWatch = false;
            }
            (void)last;
            (void)step;
            y.insert (y.end(), l.begin(), l.end());
        }
        allocs = (double)gAllocs;
        check (allocs == 0, "no allocation in process() over 60 graph changes", allocs);
        check (finite (y) && peak (y) < 1, "output stays finite and limited (peak)", peak (y));
    }
    {
        Patch p = Patch::init();
        Rig r (p);
        Buf s = sine (100, .5, 1, sr);
        Buf y = r (s);
        double base = .5 * 2 * M_PI * 100 / sr;
        for (int b = 0; b < 3; ++b)
        {
            p.addModule (b);
            r.e.setStructure (p);
            Buf z = r (s);
            double j = 0;
            for (size_t i = 1; i < z.size(); ++i)
                j = std::max (j, (double)std::abs (z[i] - z[i - 1]));
            check (j < base * 1.6, "graph swap does not click (max step / sine step)", j / base);
        }
    }
    {
        Patch p = factoryPreset (60);
        auto owner = std::make_unique<Engine>();
        Engine& e = *owner;
        for (double r : {44100., 192000., 48000., 88200., 176400., 96000.})
        {
            e.setPatch (p);
            e.prepare (r);
            Buf in = noise (.3, .3, r), l (in.size()), rr (in.size());
            const float* ii[2]{in.data(), in.data()};
            float* oo[2]{l.data(), rr.data()};
            e.process (ii, oo, (int)in.size(), {});
            check (finite (l) && rms (l) > 1e-3, "sample-rate change to " + std::to_string ((int)r), rms (l));
        }
    }
    std::puts ("--- modulation");
    {
        Patch p;
        parseCompact ("t|t|in>ring1>a|ring1.freq=100 ring1.wave=0 lfo1.wave=2 lfo1.rate=0.01|lfo1>ring1.freq=0.25", p);
        Rig r (p);
        Buf y = r (sine (3000, .2, 1, sr));
        const double want = 100 * std::pow (4000 / .6, .25);
        check (amp (y, 3000 + want, sr, 9600) > .05, "CV 0.25 moves Freq by a quarter of its range (Hz)", want);
        p.cv[0].hi = .1f;
        Rig q (p);
        y = q (sine (3000, .2, 1, sr));
        const double w2 = 100 * std::pow (4000 / .6, .1);
        check (amp (y, 3000 + w2, sr, 9600) > .05, "CV maximum clamps it (Hz)", w2);
        p.connectCv (cvInput, slotParam (4, 1), 0);
        check (p.cv.size() == 2, "several sources on one destination");
    }
    {
        Patch p;
        parseCompact ("t|t|in>a|busA.vol=-20 seq1.steps=100,0,100,0 seq1.div=8|seq1>busA.vol=0.2", p);
        Rig r (p);
        Buf y = r (sine (1000, .3, 2, sr), 256, nullptr, nullptr, true);
        auto win = [&] (double t)
        {
            Buf q (y.begin() + (long)(t * sr), y.begin() + (long)((t + .1) * sr));
            return dB (rms (q));
        };
        check (win (1.1) - win (1.35) > 10 && win (1.6) - win (1.85) > 10, "sequencer follows host position, 1/8 at 120 bpm (dB)",
               win (1.1) - win (1.35));
    }
    {
        Patch p;
        parseCompact ("t|t|in>a|busA.vol=-20 seq1.steps=100,100,100,100 seq1.div=8|seq1>busA.vol=0.2", p);
        for (int i = 1; i < kNumSteps; i += 2)
            p.values[(size_t)g::seq (0, g::sGates + i)] = 0;
        auto levels = [&] (const Patch& q)
        {
            Rig r (q);
            Buf y = r (sine (1000, .3, 8, sr), 256, nullptr, nullptr, true);
            int high = 0;
            for (int k = 1; k < 32; ++k)
            {
                Buf w (y.begin() + (long)((k * .25 + .1) * sr), y.begin() + (long)((k * .25 + .2) * sr));
                high += dB (rms (w)) > -28;
            }
            return high;
        };
        const int plain = levels (p);
        for (int i = 1; i < kNumSteps; i += 2)
            p.values[(size_t)g::seq (0, g::sProbs + i)] = 0;
        const int held = levels (p);
        check (plain > 13 && plain < 18 && held == 31, "a step with 0 % chance keeps the previous value", held);
    }
    {
        Patch p;
        parseCompact ("t|t|in>ring1>a|ring1.freq=100 lfo1.depth=0 lfo1.offset=50|lfo1>ring1.freq=0.4", p);
        Rig r (p);
        Buf y = r (sine (3000, .2, 1, sr));
        const double w = 100 * std::pow (4000 / .6, .2);
        check (amp (y, 3000 + w, sr, 9600) > .05, "LFO offset shifts the destination (Hz)", w);
        parseCompact ("t|t|in>ring1>a|ring1.freq=100 seq1.steps=50,50,50,50 lfo1.wave=7|lfo1>ring1.freq=0.4", p);
        Rig q (p);
        y = q (sine (3000, .2, 1, sr));
        check (amp (y, 3000 + w, sr, 9600) > .05, "LFO wave Lane plays the drawn steps (Hz)", w);
    }
    {
        Patch p;
        p.addModule (tSat);
        p.connect (0 + tSat * kInstances, kNodeBus);
        p.set ("sat1.level", -48);
        p.set ("busA.mix", 0);
        Rig r (p);
        Buf y = r (x);
        double e = 0;
        for (size_t i = 4800; i < x.size(); ++i)
            e = std::max (e, (double)std::abs (x[i] - y[i]));
        check (e < 1e-5, "bus Dry/Wet at 0 % passes the dry input (error)", e);
    }
    std::puts ("--- state, random, presets");
    {
        Patch p = factoryPreset (13);
        p.audio[0].locked = true;
        p.cv[0].locked = true;
        const int cut = paramIndex ("lpf1.cutoff");
        p.locks.push_back (cut);
        const float was = p.values[(size_t)cut];
        const auto a0 = p.audio[0];
        const auto c0 = p.cv[0];
        bool kept = true;
        for (uint32_t s = 1; s < 60; ++s)
        {
            RandomOptions o;
            o.mode = (RandomMode)(s % 3);
            o.intensity = 1;
            const Patch q = randomise (p, o, s);
            bool a = false, c = false;
            for (auto& k : q.audio)
                a |= k.src == a0.src && k.dst == a0.dst && k.locked;
            for (auto& k : q.cv)
                c |= k.src == c0.src && k.dst == c0.dst && k.locked && k.amount == c0.amount;
            Patch z;
            kept &= a && c && q.values[(size_t)cut] == was && Patch::parse (q.serialise(), z) && z.serialise() == q.serialise();
        }
        check (kept, "locked cables and controls survive every random mode");
    }
    {
        bool same = true, valid = true, bounded = true;
        int fbN = 0;
        for (uint32_t s = 1; s <= 300; ++s)
        {
            RandomOptions o;
            o.mode = (RandomMode)(s % 3);
            o.intensity = .3f + .7f * (float)(s % 7) / 6;
            Patch base = factoryPreset ((int)s % 100), a = randomise (base, o, s), b = randomise (base, o, s), c;
            same &= a.serialise() == b.serialise();
            valid &= Patch::parse (a.serialise(), c) && c.serialise() == a.serialise();
            for (bool f : computeOrder (a).feedback)
                fbN += f;
            if (s % 6 == 0)
            {
                Rig r (a);
                Buf y = r (noise (.3, .5, sr));
                bounded &= finite (y) && peak (y) <= 1 && r.e.recovered == 0;
            }
        }
        check (same, "300 random patches reproduce from their seed");
        check (valid, "300 random patches are valid and survive save/load exactly");
        check (bounded, "random patches stay finite and under 0 dBFS");
        check (fbN > 20, "randomiser creates feedback loops (count)", fbN);
        Patch p = factoryPreset (5);
        p.modules[0].locked = true;
        const auto before = p.serialiseModule (p.modules[0].slot);
        RandomOptions o;
        o.mode = RandomMode::Full;
        Patch q = randomise (p, o, 9);
        check (q.find (p.modules[0].slot) >= 0 && q.serialiseModule (p.modules[0].slot) == before,
               "locked module survives Full Random");
        Patch bad;
        check (! Patch::parse ("garbage", bad) &&
                   Patch::parse ("MFRACK 1\nmodule zzz\naudio a b x\np nope 3\ncv 1 2\nmidi 999 x", bad),
               "damaged files are rejected or cleaned");
    }
    {
        std::set<std::string> names, bodies;
        std::vector<int> cats;
        std::set<std::string> cat;
        bool ok = true;
        double loud = -99, quiet = 99;
        std::string lq;
        int silent = 0;
        const auto& f = factorySource();
        check (f.size() == 100, "factory presets", (double)f.size());
        Buf in = noise (.12, 3, sr);
        {
            Buf t = sine (110, .25, 3, sr), t2 = sine (277, .15, 3, sr);
            for (size_t i = 0; i < in.size(); ++i)
            {
                const float e = std::exp (-(float)(i % 24000) / 9000.f);
                in[i] = e * (in[i] + t[i] + t2[i]);
            }
        }
        std::vector<Buf> prints;
        for (size_t i = 0; i < f.size(); ++i)
        {
            Patch p;
            std::string err;
            if (! parseCompact (f[i], p, &err))
            {
                std::printf ("   preset %zu: %s\n", i, err.c_str());
                ok = false;
                continue;
            }
            names.insert (p.name);
            cat.insert (p.category);
            Rig r (p);
            Buf y = r (in);
            const double l = dB (rms (y, 24000));
            if (! finite (y) || r.e.recovered)
            {
                ok = false;
                std::printf ("   not finite: %s\n", p.name.c_str());
            }
            if (l < -45)
            {
                ++silent;
                std::printf ("   quiet: %s %.1f\n", p.name.c_str(), l);
            }
            loud = std::max (loud, l);
            quiet = std::min (quiet, l);
            prints.push_back (y);
        }
        check (ok && names.size() == f.size() && cat.size() == 8, "all parse, unique names, 8 categories");
        check (silent == 0, "all audible; quietest (dB rms)", quiet);
        check (loud < -3, "loudest (dB rms)", loud);
        if (std::getenv ("TRIM"))
            for (size_t i = 0; i < prints.size(); ++i)
                std::printf ("TRIM %zu %.1f\n", i, dB (rms (prints[i], 24000)));
        double most = 0;
        std::string pair;
        for (size_t a = 0; a < prints.size(); ++a)
            for (size_t b = a + 1; b < prints.size(); ++b)
            {
                double ab = 0, aa = 1e-9, bb = 1e-9;
                for (size_t i = 24000; i < 96000; i += 2)
                {
                    ab += prints[a][i] * prints[b][i];
                    aa += prints[a][i] * prints[a][i];
                    bb += prints[b][i] * prints[b][i];
                }
                const double c = std::abs (ab) / std::sqrt (aa * bb);
                if (c > .9 && std::getenv ("TRIM"))
                    std::printf ("SIM %.3f %s / %s\n", c, f[a].substr (0, 24).c_str(), f[b].substr (0, 24).c_str());
                if (c > most)
                {
                    most = c;
                    pair = f[a].substr (0, f[a].find ('|')) + " / " + f[b].substr (0, f[b].find ('|'));
                }
            }
        check (most < .985, "most similar pair by waveform correlation: " + pair, most);
    }
    std::puts ("--- cpu (one core, 48 kHz, stereo, Normal quality; % of real time)");
    {
        const Buf in = noise (.3, 2, sr);
        auto cost = [&] (const Patch& p)
        {
            Rig r (p);
            const auto t = std::chrono::steady_clock::now();
            r (in);
            return std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count() / 2 * 100;
        };
        const double idle = cost (Patch::init());
        std::printf ("   engine idle %.2f\n", idle);
        for (int t = 0; t < 8; ++t)
        {
            Patch p;
            int s = p.addModule (t);
            p.connect (kNodeIn, s);
            p.connect (s, kNodeBus);
            std::printf ("   %-14s %.2f\n", moduleDef (t).name, cost (p) - idle);
        }
        Patch p;
        for (int t = 0; t < 8; ++t)
            for (int i = 0; i < 4; ++i)
            {
                int s = p.addModule (t);
                p.connect (kNodeIn, s, .3f);
                p.connect (s, kNodeBus, .2f);
            }
        std::printf ("   all 32 modules %.1f\n", cost (p));
    }
    std::printf ("\n%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
