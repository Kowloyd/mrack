#include "Engine.h"

namespace mfr
{
static uint32_t edgeKey (int s, int d)
{
    return (uint32_t)(s * 64 + d + 1);
}
static void meter (std::atomic<float>& m, float peak, float decay)
{
    m.store (std::max (peak, m.load (std::memory_order_relaxed) * decay), std::memory_order_relaxed);
}

Engine::Engine() : info (params()), target (info.size()), smooth (info.size(), 0)
{
    for (size_t i = 0; i < info.size(); ++i)
    {
        const float n = info[i].defNorm();
        target[i].store (n);
        smooth[i] = n;
    }
    for (int s = 0; s < kNumSlots; ++s)
    {
        modules[s] = createModule (slotType (s));
        slotLevel[s] = 0;
    }
    for (int b = 0; b < kNumBuses; ++b)
        for (int c = 0; c < 2; ++c)
        {
            busIn[b][c] = 0;
            busOut[b][c] = 0;
        }
    for (int c = 0; c < 2; ++c)
    {
        masterOut[c] = 0;
        inLevel[c] = 0;
    }
    for (auto& c : cvLevel)
        c = 0;
    for (auto& l : laneStep)
        l = 0;
    setStructure (Patch::init());
    prepare (48000);
}
Engine::~Engine()
{
    delete current;
    delete pending.exchange (nullptr);
    delete trash.exchange (nullptr);
}

void Engine::prepare (double rate)
{
    sr = (float)rate;
    ctx.sr = sr;
    for (auto& m : modules)
        m->prepare (sr);
    int size = 1024;
    while ((float)size < kMaxFbDelayMs * 0.001f * sr + 4 * kChunk)
        size *= 2;
    for (auto& f : fb)
    {
        for (auto& m : f.mem)
            m.assign ((size_t)size, 0.0f);
        f.mask = size - 1;
        f.key = 0;
    }
    clearAll();
    freeBeat = 0;
    for (size_t i = 0; i < smooth.size(); ++i)
        smooth[i] = target[i].load();
    if (auto* g = pending.exchange (nullptr))
    {
        delete current;
        current = g;
        for (int s = 0; s < kNumSlots; ++s)
            wasPresent[s] = g->present[s];
    }
    if (current)
        for (int i = 0; i < current->numEdges; ++i)
            if (current->edges[i].fb >= 0)
            {
                auto& f = fb[current->edges[i].fb];
                f.key = current->edges[i].key;
                f.delay = std::max ((float)kChunk, current->edges[i].delay * 0.001f * sr);
            }
    dip = 0;
}
void Engine::clearAll()
{
    for (auto& m : modules)
        m->reset();
    for (auto& f : fb)
    {
        for (auto& m : f.mem)
            std::fill (m.begin(), m.end(), 0.0f);
        for (int c = 0; c < 2; ++c)
            f.lp[c].s = f.hp[c].s = 0;
        f.env = 0;
    }
    std::memset (nodeOut, 0, sizeof nodeOut);
    std::fill (laneCount, laneCount + kNumLanes, (long long)-1 << 60); // makes the very first step fire
    std::memset (cvHist, 0, sizeof cvHist);
    for (int i = 0; i < kNumLfos; ++i)
        lfo[i].reset ((uint32_t)(11 + i));
    rnd.reset (99);
    for (auto& e : env)
        e = {};
}

void Engine::setPatch (const Patch& p)
{
    for (size_t i = 0; i < info.size() && i < p.values.size(); ++i)
        setParamNorm ((int)i, info[i].toNorm (p.values[i]));
    setStructure (p);
}
void Engine::setStructure (const Patch& p)
{
    collectGarbage();
    auto* g = new Graph;
    const auto ord = computeOrder (p);
    g->cvHead.assign (info.size(), (int16_t)-1);
    for (auto& m : p.modules)
        g->present[m.slot] = true;
    for (int s : ord.order)
        g->order[g->numOrder++] = s;
    uint32_t h = 2166136261u;
    auto mix = [&h] (uint32_t v) { h = (h ^ v) * 16777619u; };
    for (int s : ord.order)
        mix ((uint32_t)s + 1000u);
    bool keep[kMaxFeedback]{};
    for (size_t i = 0; i < p.audio.size(); ++i)
        if (ord.feedback[i])
            for (int f = 0; f < kMaxFeedback; ++f)
                if (fbOwner[f] == edgeKey (p.audio[i].src, p.audio[i].dst))
                    keep[f] = true;
    for (int f = 0; f < kMaxFeedback; ++f)
        if (! keep[f])
            fbOwner[f] = 0;
    for (size_t i = 0; i < p.audio.size() && g->numEdges < kMaxAudioCables; ++i)
    {
        auto& c = p.audio[i];
        Edge e{c.src, c.dst, c.on ? c.gain : 0.0f, c.delayMs, -1, edgeKey (c.src, c.dst), 0.0f};
        if (ord.feedback[i])
        {
            for (int f = 0; f < kMaxFeedback && e.fb < 0; ++f)
                if (fbOwner[f] == e.key)
                    e.fb = f;
            for (int f = 0; f < kMaxFeedback && e.fb < 0; ++f)
                if (! fbOwner[f])
                {
                    fbOwner[f] = e.key;
                    e.fb = f;
                }
            if (e.fb < 0)
                continue; // Patch::connect already enforces the limit
        }
        mix (e.key);
        mix ((uint32_t)(e.fb + 1));
        g->edges[g->numEdges++] = e;
    }
    for (auto& c : p.cv)
    {
        if (g->numCv >= kMaxCvCables)
            break;
        g->cv[g->numCv] = {c.src, c.dst, c.on ? c.amount : 0.0f, c.offset, c.lo, c.hi, c.slewMs, 0, 0, g->cvHead[(size_t)c.dst]};
        if (! c.on)
            g->cv[g->numCv].offset = 0;
        g->cvHead[(size_t)c.dst] = (int16_t)g->numCv++;
    }
    g->topology = h;
    delete pending.exchange (g); // a graph nobody picked up yet is ours to free
}

void Engine::swapIn (Graph* g)
{
    if (current)
    {
        for (int i = 0; i < g->numEdges; ++i)
            for (int j = 0; j < current->numEdges; ++j)
                if (g->edges[i].key == current->edges[j].key)
                    g->edges[i].cur = current->edges[j].cur;
        for (int i = 0; i < g->numCv; ++i)
            for (int j = 0; j < current->numCv; ++j)
                if (g->cv[i].src == current->cv[j].src && g->cv[i].dst == current->cv[j].dst)
                {
                    g->cv[i].cur = current->cv[j].cur;
                    g->cv[i].state = current->cv[j].state;
                }
    }
    for (int i = 0; i < g->numEdges; ++i)
        if (g->edges[i].fb >= 0)
        {
            auto& f = fb[g->edges[i].fb];
            if (f.key != g->edges[i].key)
            {
                f.key = g->edges[i].key;
                for (auto& m : f.mem)
                    std::fill (m.begin(), m.end(), 0.0f);
                f.env = 0;
                f.lp[0].s = f.lp[1].s = f.hp[0].s = f.hp[1].s = 0;
                f.delay = std::max ((float)kChunk, g->edges[i].delay * 0.001f * sr);
            }
        }
    for (int s = 0; s < kNumSlots; ++s)
    {
        if (g->present[s] && ! wasPresent[s])
        {
            modules[s]->reset();
            const auto& d = moduleDef (slotType (s));
            for (int i = 0; i < d.count; ++i)
            {
                const auto k = (size_t)slotParam (s, i);
                smooth[k] = target[k].load (std::memory_order_relaxed);
            }
            onGain[s] = smooth[(size_t)slotParam (s, 0)] > 0.5f ? 1.0f : 0.0f;
        }
        if (! g->present[s])
        {
            std::memset (nodeOut[s], 0, sizeof nodeOut[s]);
            slotLevel[s] = 0;
        }
        wasPresent[s] = g->present[s];
    }
    trash.store (current);
    current = g;
}

void Engine::midiClockTick (double now)
{
    const double d = now - lastClock;
    lastClock = now;
    if (d > 0.004 && d < 0.1)
    {
        clockAvg = clockAvg > 0 ? clockAvg + 0.08 * (d - clockAvg) : d;
        clockBpm.store (60.0 / (clockAvg * 24.0));
    }
    else
        clockAvg = 0;
}

void Engine::process (const float* const* in, float* const* out, int num, const Transport& t)
{
    if (panicFlag.exchange (false))
    {
        clearAll();
        dip = 0;
    }
    const double cb = clockBpm.load();
    ctx.quality = (int)global (g::master (g::mQuality));
    const double bpm = t.valid && t.bpm > 1 ? t.bpm : (cb > 20 && cb < 400 ? cb : (double)global (g::master (g::mTempo)));
    ctx.beatInc = bpm / 60.0 / sr;
    if (t.valid && t.playing)
    {
        freeBeat = t.ppq;
        if (! wasPlaying)
            for (int i = 0; i < kNumLfos; ++i)
            {
                if (global (g::lfo (i, g::lReset)) > 0.5f)
                    lfo[i].ph = 0;
            }
    }
    wasPlaying = t.valid && t.playing;
    for (int pos = 0; pos < num;)
    {
        const int n = std::min (kChunk, num - pos);
        const float* i[2]{in[0] + pos, in[1] + pos};
        float* o[2]{out[0] + pos, out[1] + pos};
        chunk (i, o, n);
        pos += n;
    }
}

// Smoothed, modulated parameter in real units. Smoothing and modulation happen on the normalised 0..1 scale, so
// a CV amount of 0.5 is half the knob's travel whatever the unit, and pitch-like parameters respond exponentially.
PBuf Engine::eval (int idx, int n, float* buf)
{
    const auto k = (size_t)idx;
    const auto& pi = info[k];
    const float tgt = target[k].load (std::memory_order_relaxed);
    if (pi.isChoice())
    {
        smooth[k] = tgt;
        buf[0] = pi.toValue (tgt);
        return {buf, true};
    }
    const float a = smooth[k];
    float b = a + (tgt - a) * (1.0f - std::exp (-(float)n / (0.012f * sr)));
    if (std::abs (tgt - b) < 1.0e-5f)
        b = tgt;
    smooth[k] = b;
    int e = current->cvHead[k];
    if (e < 0 && a == b)
    {
        buf[0] = pi.toValue (b);
        return {buf, true};
    }
    for (int i = 0; i < n; ++i)
        buf[i] = a + (b - a) * (float)(i + 1) / (float)n;
    for (; e >= 0; e = current->cv[e].next)
    {
        auto& c = current->cv[e];
        float s[kChunk];
        const int slot = c.src < cvGlobalCount ? -1 : (c.src - cvGlobalCount) % kNumSlots;
        readCv (c.src, s, n, slot < 0 || modDone[slot]);
        const float ca = c.cur, cbv = ca + (c.amount - ca) * (1.0f - std::exp (-(float)n / (0.01f * sr)));
        c.cur = cbv;
        const float sl = c.slewMs > 0.05f ? EnvFollower::coefMs (c.slewMs, sr) : 1.0f;
        for (int i = 0; i < n; ++i)
        {
            const float x = clampf (s[i] * lerpf (ca, cbv, (float)(i + 1) / (float)n) + c.offset, c.lo, c.hi);
            c.state += sl * (x - c.state);
            buf[i] += c.state;
        }
    }
    const auto& d = pi.def;
    if (d.scale == Scale::Log)
    {
        const float lr = std::log2 (d.max / d.min);
        for (int i = 0; i < n; ++i)
            buf[i] = d.min * std::exp2 (lr * clampf (buf[i], 0, 1));
    }
    else
        for (int i = 0; i < n; ++i)
            buf[i] = d.min + (d.max - d.min) * clampf (buf[i], 0, 1);
    return {buf, false};
}
void Engine::readCv (int src, float* dst, int n, bool ready) const
{
    const int from = histPos - (ready ? 0 : kChunk); // not computed yet: constant 32-sample delay
    for (int i = 0; i < n; ++i)
        dst[i] = cvHist[src][(from + i) & (kHist - 1)];
}

void Engine::runModulators (const float* const* in, int n)
{
    auto put = [this] (int src, int i, float v) { cvHist[src][(histPos + i) & (kHist - 1)] = v; };
    for (int i = 0; i < n; ++i)
        put (cvInput, i, clampf (0.5f * (in[0][i] + in[1][i]), -2, 2));
    for (int l = 0; l < kNumLfos; ++l)
    {
        const double beats = syncBeats ((int)global (g::lfo (l, g::lSync)));
        const int wave = (int)global (g::lfo (l, g::lWave));
        const float depth = global (g::lfo (l, g::lDepth)) * 0.01f, off = global (g::lfo (l, g::lPhase)) / 360.0f;
        const double inc = beats > 0 ? ctx.beatInc / beats : (double)global (g::lfo (l, g::lRate)) / sr;
        const float offset = global (g::lfo (l, g::lOffset)) * 0.01f, gl = global (g::lfo (l, g::lGlide)) * 0.01f;
        const float gc = gl > 0.001f ? EnvFollower::coefMs (1000.0f * gl * gl, sr) : 1.0f;
        const int laneLen = std::max (1, (int)std::lround (global (g::seq (l, g::sLen))));
        const long long bar = (long long)std::floor (ctx.beat / 4.0);
        if (bar != lfoBar[l])
        {
            lfoBar[l] = bar;
            if (global (g::lfo (l, g::lReset)) > 1.5f)
                lfo[l].ph = 0;
        }
        if (beats > 0 && wasPlaying && (wave < kStep || wave == kLane))
        {
            double p = ctx.beat / beats;
            lfo[l].ph = p - std::floor (p);
        }
        for (int i = 0; i < n; ++i)
        {
            float v;
            if (wave == kLane) // the lane's steps, joined by straight lines, are one cycle
            {
                double ph = lfo[l].ph + off;
                ph -= std::floor (ph);
                const float at = (float)ph * (float)laneLen;
                const int a = std::min ((int)at, laneLen - 1), b = (a + 1) % laneLen;
                v = lerpf (global (g::seq (l, g::sSteps + a)), global (g::seq (l, g::sSteps + b)), at - (float)a) * 0.01f;
            }
            else
                v = lfo[l].value (wave, off);
            lfoGlide[l] += gc * (clampf (depth * v + offset, -1, 1) - lfoGlide[l]);
            put (cvLfo + l, i, lfoGlide[l]);
            lfo[l].advance (inc);
        }
    }
    for (int e = 0; e < kNumEnvs; ++e)
    {
        const int s = (int)global (g::env (e, g::eSource));
        const float sens = dbToLin (global (g::env (e, g::eSens)));
        const float a = EnvFollower::coefMs (global (g::env (e, g::eAttack)), sr),
                    r = EnvFollower::coefMs (global (g::env (e, g::eRelease)), sr);
        const float* l = s ? busBuf[s - 1][0] : in[0];
        const float* rr = s ? busBuf[s - 1][1] : in[1]; // buses: previous chunk
        for (int i = 0; i < n; ++i)
            put (cvEnv + e, i, env[e].tick (std::min (1.0f, sens * std::max (std::abs (l[i]), std::abs (rr[i]))), a, r));
    }
    {
        const double beats = syncBeats ((int)global (g::rnd (g::rSync)));
        const int source = (int)global (g::rnd (g::rSource));
        const double inc = beats > 0 ? ctx.beatInc / beats : (double)global (g::rnd (g::rRate)) / sr;
        for (int i = 0; i < n; ++i)
        {
            const double before = rnd.ph;
            rnd.advance (inc);
            if (rnd.ph < before)
                shVal = source == 0 ? rnd.rng.bi()
                                    : (source == 1 ? clampf (2 * cvHist[cvInput][(histPos + i) & (kHist - 1)], -1, 1)
                                                   : cvHist[cvLfo][(histPos + i) & (kHist - 1)]);
            put (cvRandom, i, rnd.r1);
            put (cvSmooth, i, rnd.value (kSmoothRnd));
            put (cvSH, i, shVal);
        }
    }
    for (int l = 0; l < kNumLanes; ++l)
    {
        const bool on = global (g::seq (l, g::sOn)) > 0.5f;
        const double beats = syncBeats ((int)global (g::seq (l, g::sDiv)) + 1);
        const int len = std::max (1, (int)std::lround (global (g::seq (l, g::sLen)))), dir = (int)global (g::seq (l, g::sDir));
        const float prob = global (g::seq (l, g::sProb)) * 0.01f, swing = global (g::seq (l, g::sSwing)) * 0.01f,
                    glide = global (g::seq (l, g::sGlide)) * 0.01f;
        const float gc = glide > 0.001f ? EnvFollower::coefMs ((float)(glide * 0.5 * beats / ctx.beatInc / sr * 1000.0), sr)
                                        : EnvFollower::coefMs (0.4f, sr);
        for (int i = 0; i < n; ++i)
        {
            const double p = (ctx.beat + ctx.beatInc * i) / beats, pair = std::floor (p * 0.5);
            const long long c = (long long)pair * 2 + (p - pair * 2 >= 1.0 + swing ? 1 : 0);
            if (c != laneCount[l] || ! on)
            {
                laneCount[l] = c;
                long long m = c % len;
                if (m < 0)
                    m += len;
                int step = (int)m;
                if (dir == 1)
                    step = len - 1 - step;
                if (dir == 2 && len > 1)
                {
                    const long long per = 2 * len - 2;
                    m = c % per;
                    if (m < 0)
                        m += per;
                    step = (int)(m < len ? m : per - m);
                }
                if (dir == 3)
                    step = std::min (len - 1, (int)(hash01 ((uint32_t)c, (uint32_t)l + 40u) * (float)len));
                if (! on)
                    laneTarget[l] = 0;
                else if (const float chance = prob * global (g::seq (l, g::sProbs + step)) * 0.01f;
                         chance >= 1.0f || hash01 ((uint32_t)c, (uint32_t)l) < chance) // a skipped step holds the previous value
                    laneTarget[l] =
                        global (g::seq (l, g::sGates + step)) > 0.5f ? global (g::seq (l, g::sSteps + step)) * 0.01f : 0.0f;
                laneStep[l].store (step, std::memory_order_relaxed);
            }
            laneVal[l] += gc * (laneTarget[l] - laneVal[l]);
            put (cvSeq + l, i, laneVal[l]);
        }
    }
    for (int s = 0; s < cvGlobalCount; ++s)
        cvLevel[s].store (cvHist[s][histPos & (kHist - 1)], std::memory_order_relaxed);
}

void Engine::chunk (const float* const* inRaw, float* const* out, int n)
{
    // Graph hand-over: fade to silence, swap, fade back. Skipped when only cable amounts changed.
    const float dipStep = (float)n / (0.005f * sr);
    float dipFrom = dip;
    if (auto* g = pending.load (std::memory_order_acquire); g && trash.load() == nullptr)
    {
        const bool same = current && g->topology == current->topology;
        if (same || dip <= 0.0f)
        {
            if ((g = pending.exchange (nullptr)))
                swapIn (g);
        }
        else
            dip = std::max (0.0f, dip - dipStep);
    }
    else
        dip = std::min (1.0f, dip + dipStep);

    ctx.beat = freeBeat;
    Graph& G = *current;
    const float decay = std::exp (-(float)n / (0.25f * sr));
    float pb[kMaxModuleParams][kChunk];
    PBuf ps[kMaxModuleParams];
    float inBuf[2][kChunk], dryIn[2][kChunk];
    const float inG = dbToLin (eval (g::master (g::mIn), n, pb[0])[n - 1]);
    for (int c = 0; c < 2; ++c)
    {
        float pk = 0;
        for (int i = 0; i < n; ++i)
        {
            float x = inRaw[c][i];
            if (! std::isfinite (x))
                x = 0;
            dryIn[c][i] = x;
            inBuf[c][i] = clampf (x * inG, -16, 16);
            pk = std::max (pk, std::abs (inBuf[c][i]));
        }
        meter (inLevel[c], pk, decay);
    }
    std::memcpy (nodeOut[kNumSlots], inBuf, sizeof inBuf);
    const float* inPtr[2]{inBuf[0], inBuf[1]};
    runModulators (inPtr, n);
    for (bool& d : modDone)
        d = false;

    // Feedback section settings.
    const bool advanced = global (g::fb (g::fMode)) > 0.5f;
    const float fbLevel = eval (g::fb (g::fLevel), n, pb[0])[n - 1] * 0.01f;
    const float cLow = OnePole::coef (global (g::fb (g::fLow)), sr), cTone = OnePole::coef (global (g::fb (g::fTone)), sr),
                fbDrive = dbToLin (global (g::fb (g::fDrive)));
    const float killTo = global (g::fb (g::fKill)) > 0.5f ? 0.0f : 1.0f;
    killGain += (killTo - killGain) * (1 - std::exp (-(float)n / (0.004f * sr)));
    const float fbAtt = EnvFollower::coefMs (1.5f, sr), fbRel = EnvFollower::coefMs (250, sr),
                edgeCoef = 1 - std::exp (-(float)n / (0.008f * sr));
    float fbPeak = 0;

    auto mixInto = [&] (int dst, float (*buf)[kChunk])
    {
        std::memset (buf, 0, sizeof (float) * 2 * kChunk);
        for (int k = 0; k < G.numEdges; ++k)
        {
            auto& e = G.edges[k];
            if (e.dst != dst)
                continue;
            const float g0 = e.cur, g1 = g0 + (e.gain - g0) * edgeCoef;
            e.cur = g1;
            if (e.fb < 0)
            {
                auto& s = nodeOut[e.src == kNodeIn ? kNumSlots : e.src];
                for (int i = 0; i < n; ++i)
                {
                    const float gg = lerpf (g0, g1, (float)(i + 1) / (float)n);
                    buf[0][i] += gg * s[0][i];
                    buf[1][i] += gg * s[1][i];
                }
            }
            else
            {
                auto& f = fb[e.fb];
                const float want = clampf (e.delay * 0.001f * sr, (float)kChunk, (float)f.mask - 2 * kChunk);
                for (int i = 0; i < n; ++i)
                {
                    f.delay += (want - f.delay) * 0.0006f;
                    const float d = std::max (f.delay, (float)kChunk);
                    const int di = (int)d;
                    const float fr = d - (float)di, gg = lerpf (g0, g1, (float)(i + 1) / (float)n) * killGain;
                    for (int c = 0; c < 2; ++c)
                    {
                        const float a = f.mem[c][(size_t)((f.w + i - di) & f.mask)],
                                    b = f.mem[c][(size_t)((f.w + i - di - 1) & f.mask)];
                        const float y = gg * (a + (b - a) * fr);
                        buf[c][i] += y;
                        fbPeak = std::max (fbPeak, std::abs (y));
                    }
                }
            }
        }
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
                buf[c][i] = clampf (buf[c][i], -16, 16);
    };

    for (int o = 0; o < G.numOrder; ++o)
    {
        const int s = G.order[o];
        auto& def = moduleDef (slotType (s));
        float x[2][kChunk], cv[kChunk];
        mixInto (s, x);
        auto& y = nodeOut[s];
        const float on = global (slotParam (s, 0)) > 0.5f ? 1.0f : 0.0f, g0 = onGain[s];
        float g1 = g0 + clampf (on - g0, -(float)n / (0.01f * sr), (float)n / (0.01f * sr));
        onGain[s] = g1;
        if (g0 > 0 || g1 > 0)
        {
            for (int i = 1; i < def.count; ++i)
                ps[i] = eval (slotParam (s, i), n, pb[i]);
            pb[0][0] = on;
            ps[0] = {pb[0], true};
            const float* xi[2]{x[0], x[1]};
            float* yo[2]{y[0], y[1]};
            modules[s]->process (xi, yo, cv, n, ps, ctx);
            float sum = 0;
            for (int i = 0; i < n; ++i)
                sum += y[0][i] + y[1][i] + cv[i];
            if (! std::isfinite (sum))
            {
                modules[s]->reset();
                std::memset (y, 0, sizeof nodeOut[s]);
                std::memset (cv, 0, sizeof cv);
                recovered.fetch_add (1);
            }
            if (g0 < 1 || g1 < 1)
                for (int i = 0; i < n; ++i)
                {
                    const float g = lerpf (g0, g1, (float)(i + 1) / (float)n);
                    y[0][i] = lerpf (x[0][i], y[0][i], g);
                    y[1][i] = lerpf (x[1][i], y[1][i], g);
                }
        }
        else
        {
            std::memcpy (y, x, sizeof x);
            std::memset (cv, 0, sizeof cv);
        }
        float pk = 0;
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c)
            {
                y[c][i] = clampf (y[c][i], -16, 16);
                pk = std::max (pk, std::abs (y[c][i]));
            }
            const int h = (histPos + i) & (kHist - 1);
            cvHist[cvModCv + s][h] = cv[i];
            cvHist[cvModAudio + s][h] = clampf (0.5f * (y[0][i] + y[1][i]), -2, 2);
        }
        modDone[s] = true;
        meter (slotLevel[s], pk, decay);
        cvLevel[cvModCv + s].store (cv[n - 1], std::memory_order_relaxed);
        cvLevel[cvModAudio + s].store (pk, std::memory_order_relaxed);

        for (int k = 0; k < G.numEdges; ++k)
            if (G.edges[k].src == s && G.edges[k].fb >= 0) // condition and store the return signal
            {
                auto& f = fb[G.edges[k].fb];
                const float lg = std::abs (G.edges[k].gain);
                for (int i = 0; i < n; ++i)
                {
                    float v[2];
                    for (int c = 0; c < 2; ++c)
                    {
                        v[c] = f.lp[c].lp (f.hp[c].hp (y[c][i], cLow), cTone) * fbLevel;
                        if (fbDrive > 1.001f)
                            v[c] = softClip (v[c] * fbDrive) / std::sqrt (fbDrive);
                    }
                    const float a = std::max (std::abs (v[0]), std::abs (v[1])) * std::max (lg, 0.05f);
                    f.env += (a > f.env ? fbAtt : fbRel) * (a - f.env);
                    const float g =
                        advanced ? 1.0f
                                 : (f.env > 0.35f ? 0.35f / f.env
                                                  : 1.0f); // Control: holds the loop's energy; Advanced: only the ceiling below
                    for (int c = 0; c < 2; ++c)
                        f.mem[c][(size_t)((f.w + i) & f.mask)] = 2.0f * softClip (0.5f * g * v[c]);
                }
                f.w = (f.w + n) & f.mask;
            }
    }
    meter (fbActivity, fbPeak, decay);

    // Buses and master.
    float mixb[2][kChunk]{};
    bool solo = false;
    for (int b = 0; b < kNumBuses; ++b)
        solo |= global (g::bus (b, g::bSolo)) > 0.5f;
    for (int b = 0; b < kNumBuses; ++b)
    {
        auto& B = busBuf[b];
        mixInto (kNodeBus + b, B);
        const PBuf vol = eval (g::bus (b, g::bVol), n, pb[0]), pan = eval (g::bus (b, g::bPan), n, pb[1]),
                   wid = eval (g::bus (b, g::bWidth), n, pb[2]);
        const bool silent = global (g::bus (b, g::bMute)) > 0.5f || (solo && global (g::bus (b, g::bSolo)) < 0.5f);
        const float pol = global (g::bus (b, g::bPol)) > 0.5f ? -1.0f : 1.0f, c = 1 - std::exp (-1.0f / (0.004f * sr));
        const PBuf wetness = eval (g::bus (b, g::bMix), n, pb[3]);
        const DbBuf vg (vol);
        float pi[2]{}, po[2]{};
        for (int i = 0; i < n; ++i)
        {
            busGate[b] += c * ((silent ? 0.0f : pol) - busGate[b]);
            const float w = wetness[i] * 0.01f;
            float l = lerpf (inBuf[0][i], B[0][i], w), r = lerpf (inBuf[1][i], B[1][i], w);
            pi[0] = std::max (pi[0], std::abs (l));
            pi[1] = std::max (pi[1], std::abs (r));
            const float m = 0.5f * (l + r), sd = 0.5f * (l - r) * wid[i] * 0.01f, pn = pan[i] * 0.01f,
                        gg = (vol[i] <= -59.9f ? 0.0f : vg[i]) * busGate[b];
            l = (m + sd) * gg * std::min (1.0f, 1 - pn);
            r = (m - sd) * gg * std::min (1.0f, 1 + pn);
            mixb[0][i] += l;
            mixb[1][i] += r;
            po[0] = std::max (po[0], std::abs (l));
            po[1] = std::max (po[1], std::abs (r));
        }
        for (int k = 0; k < 2; ++k)
        {
            meter (busIn[b][k], pi[k], decay);
            meter (busOut[b][k], po[k], decay);
        }
    }
    const PBuf mx = eval (g::master (g::mMix), n, pb[0]), og = eval (g::master (g::mOut), n, pb[1]),
               wd = eval (g::master (g::mWidth), n, pb[2]);
    const DbBuf ov (og);
    const bool lim = global (g::master (g::mLimiter)) > 0.5f;
    const float by = global (g::master (g::mBypass)) > 0.5f ? 0.0f : 1.0f;
    const float la = EnvFollower::coefMs (0.3f, sr), lr = EnvFollower::coefMs (120, sr),
                cb = 1 - std::exp (-1.0f / (0.005f * sr));
    float pk[2]{};
    for (int i = 0; i < n; ++i)
    {
        const float d = lerpf (dipFrom, dip, (float)(i + 1) / (float)n), m = mx[i] * 0.01f;
        float l = lerpf (inBuf[0][i], mixb[0][i] * d, m), r = lerpf (inBuf[1][i], mixb[1][i] * d, m);
        const float mid = 0.5f * (l + r), sd = 0.5f * (l - r) * wd[i] * 0.01f;
        l = (mid + sd) * ov[i];
        r = (mid - sd) * ov[i];
        const float a = std::max (std::abs (l), std::abs (r));
        if (lim)
        {
            const float want = a > 0.94f ? 0.94f / a : 1.0f;
            limGain += (want < limGain ? la : lr) * (want - limGain);
            l = clampf (l * limGain, -0.99f, 0.99f);
            r = clampf (r * limGain, -0.99f, 0.99f);
        }
        else
        {
            limGain = 1;
            l = clampf (l, -4, 4);
            r = clampf (r, -4, 4);
        } // last-resort ceiling at +12 dBFS
        bypassGain += cb * (by - bypassGain);
        out[0][i] = lerpf (dryIn[0][i], l, bypassGain);
        out[1][i] = lerpf (dryIn[1][i], r, bypassGain);
        pk[0] = std::max (pk[0], std::abs (out[0][i]));
        pk[1] = std::max (pk[1], std::abs (out[1][i]));
    }
    meter (masterOut[0], pk[0], decay);
    meter (masterOut[1], pk[1], decay);
    limiterGain.store (limGain, std::memory_order_relaxed);
    histPos = (histPos + n) & (kHist - 1);
    freeBeat += ctx.beatInc * n;
}
} // namespace mfr
