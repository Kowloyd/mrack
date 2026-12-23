#include "Patch.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <locale>
#include <set>
#include <sstream>

namespace mfr
{
static const char* const kGlobals[cvGlobalCount]{"lfo1", "lfo2",   "lfo3", "lfo4", "env1", "env2", "env3", "env4",
                                                 "rnd",  "smooth", "sh",   "seq1", "seq2", "seq3", "seq4", "in"};
static const char* const kGlobalNames[cvGlobalCount]{"LFO 1",  "LFO 2",  "LFO 3", "LFO 4", "ENV 1", "ENV 2", "ENV 3", "ENV 4",
                                                     "RANDOM", "SMOOTH", "S&H",   "SEQ 1", "SEQ 2", "SEQ 3", "SEQ 4", "INPUT"};

std::string cvSourceKey (int s)
{
    if (s < cvGlobalCount)
        return kGlobals[s];
    return s < cvModAudio ? slotKey (s - cvModCv) + ".cv" : slotKey (s - cvModAudio) + ".out";
}
int cvSourceFromKey (const std::string& k)
{
    for (int i = 0; i < cvGlobalCount; ++i)
        if (k == kGlobals[i])
            return i;
    const auto d = k.find ('.');
    if (d == std::string::npos)
        return -1;
    const int s = slotFromKey (k.substr (0, d));
    const auto t = k.substr (d + 1);
    return s < 0 ? -1 : (t == "cv" ? cvModCv + s : (t == "out" ? cvModAudio + s : -1));
}
std::string cvSourceName (int s)
{
    if (s < cvGlobalCount)
        return kGlobalNames[s];
    const int slot = s < cvModAudio ? s - cvModCv : s - cvModAudio;
    return std::string (moduleDef (slotType (slot)).code) + "-" + std::to_string (slotInstance (slot) + 1) +
           (s < cvModAudio ? " CV" : " AUDIO");
}
std::string nodeKey (int n)
{
    if (n == kNodeIn)
        return "in";
    return n >= kNodeBus ? std::string (1, (char)('a' + n - kNodeBus)) : slotKey (n);
}
int nodeFromKey (const std::string& k)
{
    if (k == "in")
        return kNodeIn;
    if (k.size() == 1 && k[0] >= 'a' && k[0] < 'a' + kNumBuses)
        return kNodeBus + k[0] - 'a';
    return slotFromKey (k);
}

Patch::Patch()
{
    values.reserve (params().size());
    for (auto& p : params())
        values.push_back (p.def.def);
    midiCc.fill (-1);
}
Patch Patch::init()
{
    Patch p;
    p.connect (kNodeIn, kNodeBus);
    return p;
}
int Patch::find (int slot) const
{
    for (size_t i = 0; i < modules.size(); ++i)
        if (modules[i].slot == slot)
            return (int)i;
    return -1;
}
int Patch::freeSlot (int type) const
{
    for (int i = 0; i < kInstances; ++i)
        if (find (type * kInstances + i) < 0)
            return type * kInstances + i;
    return -1;
}
void Patch::resetSlot (int slot)
{
    auto& d = moduleDef (slotType (slot));
    for (int i = 0; i < d.count; ++i)
        values[(size_t)slotParam (slot, i)] = d.params[i].def;
}
int Patch::addModule (int type)
{
    const int s = freeSlot (type);
    if (s >= 0)
    {
        modules.push_back ({s, "", false});
        resetSlot (s);
    }
    return s;
}
void Patch::removeModule (int slot)
{
    const int i = find (slot);
    if (i < 0)
        return;
    modules.erase (modules.begin() + i);
    sanitise();
}
int Patch::duplicateModule (int slot)
{
    const int i = find (slot), s = freeSlot (slotType (slot));
    if (i < 0 || s < 0)
        return -1;
    auto m = modules[(size_t)i];
    m.slot = s;
    m.locked = false;
    modules.insert (modules.begin() + i + 1, m);
    for (int k = 0; k < moduleDef (slotType (slot)).count; ++k)
        values[(size_t)slotParam (s, k)] = values[(size_t)slotParam (slot, k)];
    return s;
}
bool Patch::canConnect (int s, int d) const
{
    if (s < 0 || d < 0 || s >= kNumNodes || d >= kNodeIn)
        return false; // nothing feeds the input
    if (s >= kNodeBus && s != kNodeIn)
        return false; // buses only feed the master
    if (s < kNumSlots && find (s) < 0)
        return false;
    if (d < kNumSlots && find (d) < 0)
        return false;
    for (auto& c : audio)
        if (c.src == s && c.dst == d)
            return false; // one cable per pair
    return (int)audio.size() < kMaxAudioCables;
}
bool Patch::connect (int s, int d, float gain)
{
    if (! canConnect (s, d))
        return false;
    audio.push_back ({s, d, gain, 0, true});
    const auto o = computeOrder (*this);
    if (std::count (o.feedback.begin(), o.feedback.end(), true) > kMaxFeedback)
    {
        audio.pop_back();
        return false;
    }
    return true;
}
static bool cvOk (const Patch& p, int src, int dst)
{
    if (src < 0 || src >= kNumCvSources || dst < 0 || dst >= (int)params().size() || ! params()[(size_t)dst].modulatable)
        return false;
    if (src >= cvModCv && p.find ((src - cvModCv) % kNumSlots) < 0)
        return false;
    const int ds = params()[(size_t)dst].slot;
    return ds < 0 || p.find (ds) >= 0;
}
bool Patch::connectCv (int src, int dst, float amount)
{
    if (! cvOk (*this, src, dst) || (int)cv.size() >= kMaxCvCables)
        return false;
    for (auto& c : cv)
        if (c.src == src && c.dst == dst)
            return false;
    CvCable c;
    c.src = src;
    c.dst = dst;
    c.amount = amount;
    cv.push_back (c);
    return true;
}
void Patch::sanitise()
{
    auto fin = [] (float& v, float lo, float hi, float def)
    {
        if (! std::isfinite (v))
            v = def;
        v = std::min (hi, std::max (lo, v));
    };
    std::set<int> seen;
    std::vector<ModuleInst> keep;
    for (auto& m : modules)
        if (m.slot >= 0 && m.slot < kNumSlots && seen.insert (m.slot).second)
            keep.push_back (m);
    modules = keep;
    auto a = std::move (audio);
    audio.clear();
    for (auto& c : a)
    {
        fin (c.gain, -2, 2, 1);
        fin (c.delayMs, 0, kMaxFbDelayMs, 0);
        if (connect (c.src, c.dst, c.gain))
        {
            audio.back().delayMs = c.delayMs;
            audio.back().on = c.on;
            audio.back().locked = c.locked;
        }
    }
    auto v = std::move (cv);
    cv.clear();
    for (auto& c : v)
    {
        fin (c.amount, -1, 1, 0);
        fin (c.offset, -1, 1, 0);
        fin (c.lo, -2, 2, -1);
        fin (c.hi, -2, 2, 1);
        fin (c.slewMs, 0, 5000, 0);
        if (c.lo > c.hi)
            std::swap (c.lo, c.hi);
        if (connectCv (c.src, c.dst, c.amount))
            cv.back() = c;
    }
    values.resize (params().size());
    for (size_t i = 0; i < values.size(); ++i)
    {
        auto& d = params()[i].def;
        fin (values[i], d.min, d.max, d.def);
        if (d.scale == Scale::Choice)
            values[i] = std::round (values[i]);
    }
    std::sort (locks.begin(), locks.end());
    locks.erase (std::unique (locks.begin(), locks.end()), locks.end());
    locks.erase (std::remove_if (locks.begin(), locks.end(),
                                 [this] (int i)
                                 {
                                     if (i < 0 || i >= (int)params().size())
                                         return true;
                                     const int s = params()[(size_t)i].slot;
                                     return s >= 0 && find (s) < 0;
                                 }),
                 locks.end());
    for (auto& m : midiCc)
        if (m >= (int)params().size())
            m = -1;
}
float Patch::get (const std::string& id) const
{
    const int i = paramIndex (id);
    return i < 0 ? 0 : values[(size_t)i];
}
void Patch::set (const std::string& id, float v)
{
    const int i = paramIndex (id);
    if (i >= 0)
        values[(size_t)i] = v;
}

// ---- execution order: depth-first from the input, edges that reach a node still being visited are feedback.
NodeOrder computeOrder (const Patch& p)
{
    NodeOrder r;
    r.feedback.assign (p.audio.size(), false);
    std::vector<std::vector<int>> outEdges ((size_t)kNumNodes);
    for (size_t i = 0; i < p.audio.size(); ++i)
        outEdges[(size_t)p.audio[i].src].push_back ((int)i);
    std::vector<char> state ((size_t)kNumNodes, 0);
    std::vector<int> post;
    std::function<void (int)> visit = [&] (int n) // depth is bounded by the node count
    {
        state[(size_t)n] = 1;
        for (int e : outEdges[(size_t)n])
        {
            const int d = p.audio[(size_t)e].dst;
            if (state[(size_t)d] == 1)
                r.feedback[(size_t)e] = true;
            else if (state[(size_t)d] == 0)
                visit (d);
        }
        state[(size_t)n] = 2;
        post.push_back (n);
    };
    visit (kNodeIn);
    for (auto& m : p.modules)
        if (! state[(size_t)m.slot])
            visit (m.slot);
    for (auto it = post.rbegin(); it != post.rend(); ++it)
        if (*it < kNumSlots)
            r.order.push_back (*it);
    return r;
}

// ---- text format. Locale-independent: hosts may run with a decimal comma.
static std::string num (float v)
{
    std::ostringstream o;
    o.imbue (std::locale::classic());
    o.precision (9);
    o << v;
    return o.str();
}
static std::string clean (std::string s)
{
    for (auto& c : s)
        if (c == '\n' || c == '\r')
            c = ' ';
    return s;
}
std::string Patch::serialise() const
{
    std::ostringstream o;
    o.imbue (std::locale::classic());
    o.precision (9);
    o << "MFRACK 1\nname " << clean (name) << "\ncategory " << clean (category) << "\nseed " << seed << "\n";
    for (auto& m : modules)
        o << "module " << slotKey (m.slot) << ' ' << (m.locked ? 1 : 0) << ' ' << clean (m.name) << "\n";
    for (auto& c : audio)
        o << "audio " << nodeKey (c.src) << ' ' << nodeKey (c.dst) << ' ' << c.gain << ' ' << c.delayMs << ' ' << c.on << ' '
          << c.locked << "\n";
    for (auto& c : cv)
        o << "cv " << cvSourceKey (c.src) << ' ' << params()[(size_t)c.dst].id << ' ' << c.amount << ' ' << c.offset << ' '
          << c.lo << ' ' << c.hi << ' ' << c.slewMs << ' ' << c.on << ' ' << c.locked << "\n";
    for (size_t i = 0; i < values.size(); ++i)
    {
        auto& p = params()[i];
        if (values[i] != p.def.def && (p.slot < 0 || find (p.slot) >= 0))
            o << "p " << p.id << ' ' << values[i] << "\n";
    }
    for (int i = 0; i < 128; ++i)
        if (midiCc[(size_t)i] >= 0)
            o << "midi " << i << ' ' << params()[(size_t)midiCc[(size_t)i]].id << "\n";
    for (int i : locks)
        o << "lock " << params()[(size_t)i].id << "\n";
    return o.str();
}
bool Patch::parse (const std::string& text, Patch& out)
{
    std::istringstream in (text);
    std::string line;
    int version = 0;
    if (! std::getline (in, line) || std::sscanf (line.c_str(), "MFRACK %d", &version) != 1 || version < 1 || version > 1)
        return false;
    Patch p;
    int cc;
    while (std::getline (in, line))
    {
        if (! line.empty() && line.back() == '\r')
            line.pop_back();
        std::istringstream l (line);
        l.imbue (std::locale::classic());
        std::string k, a, b;
        l >> k;
        auto rest = [&]
        {
            std::string s;
            std::getline (l, s);
            if (! s.empty() && s[0] == ' ')
                s.erase (0, 1);
            return s;
        };
        if (k == "name")
            p.name = rest();
        else if (k == "category")
            p.category = rest();
        else if (k == "seed")
            l >> p.seed;
        else if (k == "module")
        {
            ModuleInst m;
            int lock = 0;
            l >> a >> lock;
            m.slot = slotFromKey (a);
            m.locked = lock != 0;
            m.name = rest();
            p.modules.push_back (m);
        }
        else if (k == "audio")
        {
            AudioCable c;
            int on = 1, lock = 0;
            l >> a >> b >> c.gain >> c.delayMs >> on >> lock;
            c.locked = lock != 0;
            c.src = nodeFromKey (a);
            c.dst = nodeFromKey (b);
            c.on = on != 0;
            p.audio.push_back (c);
        }
        else if (k == "cv")
        {
            CvCable c;
            int on = 1, lock = 0;
            l >> a >> b >> c.amount >> c.offset >> c.lo >> c.hi >> c.slewMs >> on >> lock;
            c.locked = lock != 0;
            c.src = cvSourceFromKey (a);
            c.dst = paramIndex (b);
            c.on = on != 0;
            p.cv.push_back (c);
        }
        else if (k == "p")
        {
            float v = 0;
            if (l >> a >> v)
                p.set (a, v);
        }
        else if (k == "midi")
        {
            if (l >> cc >> a && cc >= 0 && cc < 128)
                p.midiCc[(size_t)cc] = paramIndex (a);
        }
        else if (k == "lock")
        {
            if (l >> a)
                p.locks.push_back (paramIndex (a));
        }
        // unknown keys are ignored so that newer files still load
    }
    p.sanitise();
    out = std::move (p);
    return true;
}
std::string Patch::serialiseModule (int slot) const
{
    auto& d = moduleDef (slotType (slot));
    std::string s = std::string ("MFMODULE 1 ") + d.key + "\n";
    for (int i = 0; i < d.count; ++i)
        s += std::string (d.params[i].key) + " " + num (values[(size_t)slotParam (slot, i)]) + "\n";
    return s;
}
bool Patch::applyModule (int slot, const std::string& text)
{
    auto& d = moduleDef (slotType (slot));
    std::istringstream in (text);
    in.imbue (std::locale::classic());
    std::string tag, key;
    int v = 0;
    if (! (in >> tag >> v >> key) || tag != "MFMODULE" || v != 1 || key != d.key)
        return false;
    float f;
    while (in >> key >> f)
        for (int i = 0; i < d.count; ++i)
            if (key == d.params[i].key)
                values[(size_t)slotParam (slot, i)] = f;
    sanitise();
    return true;
}

// ---- compact factory syntax:  Name|Category|in>lpf1>a; in>a:0.3|lpf1.cutoff=400 lpf1.res=6|lfo1>lpf1.cutoff=0.4
// Modules are created from the chains, so a preset is one readable line. ":g" sets the gain of the cable before it, "@ms" its
// delay.
bool parseCompact (const std::string& line, Patch& out, std::string* error)
{
    auto fail = [&] (const std::string& e)
    {
        if (error)
            *error = e;
        return false;
    };
    std::vector<std::string> f;
    {
        std::string s;
        for (char c : line)
        {
            if (c == '|')
            {
                f.push_back (s);
                s.clear();
            }
            else
                s += c;
        }
        f.push_back (s);
    }
    if (f.size() < 4)
        return fail ("needs 4 fields");
    f.resize (5);
    Patch p;
    p.name = f[0];
    p.category = f[1];
    auto number = [] (const std::string& s, float& v)
    {
        std::istringstream i (s);
        i.imbue (std::locale::classic());
        return (bool)(i >> v);
    };
    std::istringstream chains (f[2]);
    std::string ch;
    while (std::getline (chains, ch, ';'))
    {
        ch.erase (std::remove (ch.begin(), ch.end(), ' '), ch.end());
        std::istringstream nodes (ch);
        std::string tok;
        int prev = -1;
        while (std::getline (nodes, tok, '>'))
        {
            float gain = 1, ms = 0;
            auto at = tok.find ('@');
            if (at != std::string::npos)
            {
                if (! number (tok.substr (at + 1), ms))
                    return fail (tok);
                tok.resize (at);
            }
            auto co = tok.find (':');
            if (co != std::string::npos)
            {
                if (! number (tok.substr (co + 1), gain))
                    return fail (tok);
                tok.resize (co);
            }
            const int n = nodeFromKey (tok);
            if (n < 0)
                return fail ("node " + tok);
            if (n < kNumSlots && p.find (n) < 0)
                p.modules.push_back ({n, "", false});
            if (prev >= 0)
            {
                if (! p.connect (prev, n, gain))
                    return fail ("connect " + ch);
                p.audio.back().delayMs = ms;
            }
            prev = n;
        }
    }
    std::istringstream ps (f[3]);
    std::string t;
    while (ps >> t)
    {
        const auto e = t.find ('=');
        if (e == std::string::npos)
            return fail (t);
        const auto id = t.substr (0, e), v = t.substr (e + 1);
        if (id.size() == 10 && id.substr (4) == ".steps") // seq1.steps=0,50,-20,...
        {
            std::istringstream l (v);
            std::string x;
            int s = 0;
            float val;
            while (std::getline (l, x, ',') && s < kNumSteps)
            {
                char b[16];
                std::snprintf (b, 16, "%s.%c%02d", id.substr (0, 4).c_str(), x == "." ? 'g' : 's', ++s);
                if (x != "." && ! number (x, val))
                    return fail (t);
                p.set (b, x == "." ? 0 : val);
            }
            p.set (id.substr (0, 4) + ".len", (float)s);
            continue;
        }
        float val;
        const int i = paramIndex (id);
        if (i < 0 || ! number (v, val))
            return fail (t);
        auto& d = params()[(size_t)i].def;
        if (val < d.min || val > d.max)
            return fail ("range " + t);
        p.values[(size_t)i] = val;
    }
    std::istringstream cs (f[4]);
    while (cs >> t)
    {
        const auto a = t.find ('>'), e = t.find ('=');
        if (a == std::string::npos || e == std::string::npos)
            return fail (t);
        float val;
        if (! number (t.substr (e + 1), val) ||
            ! p.connectCv (cvSourceFromKey (t.substr (0, a)), paramIndex (t.substr (a + 1, e - a - 1)), val))
            return fail ("cv " + t);
    }
    p.sanitise();
    out = std::move (p);
    return true;
}
Patch factoryPreset (int i)
{
    Patch p;
    const auto& f = factorySource();
    if (i >= 0 && i < (int)f.size())
        parseCompact (f[(size_t)i], p);
    return p;
}
} // namespace mfr
