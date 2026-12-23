// Deterministic patch generator. Works inside musical limits and only ever produces valid graphs
// (every connection goes through Patch::connect). Locked modules keep their settings and cables.
#include "Patch.h"
#include "Dsp.h"
#include <algorithm>
namespace mfr
{
static void randomParams (Patch& p, Rng& r, float k, const RandomOptions& o)
{
    for (auto& m : p.modules)
    {
        if (m.locked)
            continue;
        auto& d = moduleDef (slotType (m.slot));
        for (int i = 0; i < d.count; ++i)
        {
            auto& def = d.params[i];
            const std::string key = def.key;
            const int idx = slotParam (m.slot, i);
            float lo = 0, hi = 1;
            if (key == "on" || key == "level" || key == "sens" || key == "input")
                continue;
            if (key == "drive")
            {
                lo = 0.2f;
                hi = 0.6f;
            }
            if (key == "mix")
            {
                lo = 0.35f;
                hi = 1;
            }
            if (key == "res")
                hi = 0.78f;
            if (key == "fb")
            {
                lo = def.min < 0 ? 0.15f : 0.1f;
                hi = def.min < 0 ? 0.85f : 0.75f;
            }
            if (key == "lforate")
            {
                lo = 0.1f;
                hi = 0.7f;
            }
            if (key == "cutoff")
            {
                lo = 0.35f;
                hi = 0.95f;
            }
            if (key == "track")
                continue;
            auto& info = params()[(size_t)idx];
            auto& v = p.values[(size_t)idx];
            const float t = lerpf (lo, hi, r.uni());
            if (def.scale == Scale::Choice)
            {
                if (r.uni() < k)
                    v = info.toValue (t);
            }
            else
                v = info.toValue (lerpf (info.toNorm (v), t, k));
        }
    }
    if (o.modulation)
        for (int i = 0; i < kNumLfos; ++i)
        {
            auto& ri = params()[(size_t)g::lfo (i, g::lRate)];
            auto& v = p.values[(size_t)g::lfo (i, g::lRate)];
            v = ri.toValue (lerpf (ri.toNorm (v), lerpf (0.15f, 0.7f, r.uni()), k));
            if (r.uni() < k)
                p.values[(size_t)g::lfo (i, g::lWave)] = (float)r.below (8);
            if (r.uni() < k)
                p.values[(size_t)g::lfo (i, g::lSync)] = r.uni() < 0.5f ? 0.0f : (float)(1 + r.below (12));
        }
    if (o.sequencer)
        for (int l = 0; l < kNumLanes; ++l)
        {
            for (int s = 0; s < kNumSteps; ++s)
            {
                auto& v = p.values[(size_t)g::seq (l, g::sSteps + s)];
                v = lerpf (v, std::round (r.bi() * 20) * 5, k);
                if (r.uni() < k)
                    p.values[(size_t)g::seq (l, g::sGates + s)] = r.uni() < 0.8f ? 1.0f : 0.0f;
            }
            if (r.uni() < k)
            {
                static const float lens[]{16, 8, 12, 7, 5, 3};
                p.values[(size_t)g::seq (l, g::sLen)] = lens[r.below (6)];
            }
            if (r.uni() < k)
                p.values[(size_t)g::seq (l, g::sDiv)] = (float)(5 + r.below (7));
            if (r.uni() < k)
                p.values[(size_t)g::seq (l, g::sDir)] = (float)r.below (4);
        }
}
static void randomRouting (Patch& p, Rng& r, float k, const RandomOptions& o)
{
    auto locked = [&] (int n)
    {
        const int i = n < kNumSlots ? p.find (n) : -1;
        return i >= 0 && p.modules[(size_t)i].locked;
    };
    p.audio.erase (std::remove_if (p.audio.begin(), p.audio.end(),
                                   [&] (const AudioCable& c) { return ! c.locked && ! locked (c.src) && ! locked (c.dst); }),
                   p.audio.end());
    if (o.modulation)
        p.cv.erase (std::remove_if (p.cv.begin(), p.cv.end(),
                                    [&] (const CvCable& c)
                                    {
                                        const int s = params()[(size_t)c.dst].slot;
                                        return ! c.locked && (s < 0 || ! locked (s));
                                    }),
                    p.cv.end());
    std::vector<int> free;
    for (auto& m : p.modules)
        if (! m.locked)
            free.push_back (m.slot);
    for (size_t i = free.size(); i > 1; --i)
        std::swap (free[i - 1], free[(size_t)r.below ((int)i)]);
    const int chains = free.size() < 2 ? 1 : 1 + r.below (std::min (3, (int)free.size()));
    std::vector<int> tail ((size_t)chains, kNodeIn), head ((size_t)chains, -1);
    for (size_t i = 0; i < free.size(); ++i)
    {
        const size_t c = i < (size_t)chains ? i : (size_t)r.below (chains);
        p.connect (tail[c], free[i]);
        if (head[c] < 0)
            head[c] = free[i];
        if (o.feedback && head[c] != free[i] && r.uni() < 0.35f * k)
        {
            if (p.connect (free[i], head[c], lerpf (0.25f, 0.65f, r.uni()) * (r.uni() < 0.3f ? -1.0f : 1.0f)))
                p.audio.back().delayMs = r.uni() < 0.5f ? 0 : lerpf (5, 250, r.uni());
        }
        tail[c] = free[i];
    }
    const float trim = 1.0f / std::sqrt ((float)chains); // keep parallel paths from piling up
    for (int c = 0; c < chains; ++c)
        p.connect (tail[(size_t)c], kNodeBus + c % kNumBuses, trim);
    if (chains > 1 && r.uni() < k)
        p.connect (tail[0], head[1], 0.5f); // cross-feed
    if (p.audio.empty())
        p.connect (kNodeIn, kNodeBus);
    if (! o.modulation)
        return;
    std::vector<int> dst;
    for (auto& m : p.modules)
        if (! m.locked)
        {
            auto& d = moduleDef (slotType (m.slot));
            for (int i = 1; i < d.count; ++i)
            {
                const std::string key = d.params[i].key;
                const int idx = slotParam (m.slot, i);
                if (params()[(size_t)idx].modulatable && key != "level" && key != "drive" && key != "mix" && key != "fb" &&
                    key != "input" && key != "seed" && key != "length" && key != "attack" && key != "release" && key != "sens")
                    dst.push_back (idx);
            }
        }
    if (dst.empty())
        return;
    for (int i = 0, n = 1 + (int)std::lround (k * 7 * r.uni()); i < n; ++i)
    {
        int src = r.below (cvInput);
        if (! o.sequencer && src >= cvSeq)
            src = r.below (kNumLfos);
        if (r.uni() < 0.2f)
            src = cvModCv + p.modules[(size_t)r.below ((int)p.modules.size())].slot;
        if (p.connectCv (src, dst[(size_t)r.below ((int)dst.size())],
                         lerpf (0.08f, 0.5f, r.uni()) * (r.uni() < 0.35f ? -1.0f : 1.0f)))
            p.cv.back().slewMs = r.uni() < 0.4f ? lerpf (2, 120, r.uni()) : 0;
    }
}
Patch randomise (const Patch& in, const RandomOptions& o, uint32_t seed)
{
    // A module that owns a locked control or carries a locked cable has to stay in the rack.
    const auto pinned = [&in] (int slot)
    {
        for (int i : in.locks)
            if (params()[(size_t)i].slot == slot)
                return true;
        for (auto& c : in.audio)
            if (c.locked && (c.src == slot || c.dst == slot))
                return true;
        for (auto& c : in.cv)
            if (c.locked && (params()[(size_t)c.dst].slot == slot || (c.src >= cvModCv && (c.src - cvModCv) % kNumSlots == slot)))
                return true;
        return false;
    };
    Patch p = in;
    p.seed = seed;
    Rng r;
    r.seed (seed);
    const float k = clampf (o.intensity, 0, 1);
    if (o.mode == RandomMode::Full)
    {
        std::vector<int> drop;
        for (auto& m : p.modules)
            if (! m.locked && ! pinned (m.slot))
                drop.push_back (m.slot);
        for (int s : drop)
            p.removeModule (s);
        for (int i = 0, n = 2 + r.below (2 + (int)std::lround (4 * k)); i < n; ++i)
            p.addModule (r.below (kNumTypes));
        if (! o.feedback)
        {
        }
        else
            p.values[(size_t)g::fb (g::fTone)] = lerpf (2500, 9000, r.uni());
    }
    if (o.mode != RandomMode::Routing)
        randomParams (p, r, o.mode == RandomMode::Full ? std::max (k, 0.6f) : k, o);
    if (o.mode != RandomMode::Params)
        randomRouting (p, r, std::max (k, 0.2f), o);
    for (int i : in.locks)
        p.values[(size_t)i] = in.values[(size_t)i];
    p.sanitise();
    return p;
}
} // namespace mfr
