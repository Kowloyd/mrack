#include "Params.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>

namespace mfr
{
const char* const kSyncChoices = "Free|4/1|2/1|1/1|1/2|1/4D|1/4|1/4T|1/8D|1/8|1/8T|1/16|1/16T|1/32";
double syncBeats (int c)
{
    static const double b[]{0, 16, 8, 4, 2, 1.5, 1, 2.0 / 3, 0.75, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125};
    return c >= 0 && c < 14 ? b[c] : 0;
}
#define L Scale::Lin
#define X Scale::Log
#define C Scale::Choice
#define ON                                                                                                                       \
    {                                                                                                                            \
        "on", "On", 0, 1, 1, C, "", "Off|On"                                                                                     \
    }
#define TAIL(mix)                                                                                                                \
    {"mix", "Mix", 0, 100, mix, L, "%"},                                                                                         \
    {                                                                                                                            \
        "level", "Level", -48, 12, 0, L, "dB"                                                                                    \
    }
#define WAVES6 "Sine|Tri|Square|Saw|Ramp|S&H"

// Ranges marked (m) are taken from the original owner's manuals.
static const ParamDef pLow[]{ON,
                             {"drive", "Drive", -12, 36, 0, L, "dB"},
                             {"cutoff", "Cutoff", 15, 12000, 1200, X, "Hz"}, // (m) 15 Hz .. 12 kHz
                             {"res", "Reson", 0, 10, 3, L, ""},              // (m) oscillates past 8
                             {"env", "Env Amt", -10, 10, 3, L, ""},          // (m) up to five octaves
                             {"attack", "Attack", 0.2f, 200, 3, X, "ms"},
                             {"release", "Release", 10, 2000, 150, X, "ms"},
                             {"sens", "Sens", -24, 24, 0, L, "dB"},
                             {"speed", "Env", 0, 1, 0, C, "", "Fast|Smooth"},
                             {"poles", "Poles", 0, 1, 1, C, "", "2-Pole|4-Pole"},
                             {"mode", "Mode", 0, 1, 0, C, "", "Classic|Wild"},
                             TAIL (100)};
static const ParamDef pRing[]{ON,
                              {"drive", "Drive", -12, 36, 0, L, "dB"},
                              {"freq", "Freq", 0.6f, 4000, 220, X, "Hz"}, // (m) LO 0.6-80, HI 30-4k in one sweep
                              {"wave", "Carrier", 0, 3, 0, C, "", "Sine|Tri|Square|Saw"},
                              {"lfoamt", "LFO Amt", 0, 10, 0, L, ""},
                              {"lforate", "LFO Rate", 0.1f, 25, 2, X, "Hz"},     // (m)
                              {"lfowave", "LFO", 0, 1, 0, C, "", "Sine|Square"}, // (m)
                              {"leak", "Carr Lvl", 0, 100, 0, L, "%"},
                              TAIL (100)};
static const ParamDef pPhase[]{ON,
                               {"drive", "Drive", -12, 36, 0, L, "dB"},
                               {"sweep", "Sweep", 0, 10, 5, L, ""}, // (m) six octaves
                               {"res", "Reson", 0, 10, 3, L, ""},
                               {"stages", "Stages", 0, 1, 0, C, "", "6|12"}, // (m)
                               {"lfoamt", "LFO Amt", 0, 10, 4, L, ""},
                               {"lforate", "LFO Rate", 0.01f, 250, 0.3f, X, "Hz"}, // (m)
                               {"spread", "Spread", 0, 180, 0, L, "deg"},
                               {"out", "Output", 0, 2, 0, C, "", "Main|Aux|Stereo"},
                               TAIL (100)};
static const ParamDef pDelay[]{ON,
                               {"drive", "Drive", -12, 35, 0, L, "dB"},
                               {"time", "Time", 40, 400, 180, X, "ms"},             // (m)
                               {"range", "Range", 0, 1, 0, C, "", "Short|Long x2"}, // (m) 3.0 kHz / 1.7 kHz filters
                               {"fb", "Feedback", 0, 10, 4, L, ""},                 // (m) oscillates past 8
                               {"tone", "Tone", 0, 10, 5, L, ""},
                               {"lfoamt", "LFO Amt", 0, 10, 0, L, ""},
                               {"lforate", "LFO Rate", 0.05f, 50, 0.5f, X, "Hz"}, // (m)
                               {"lfowave", "LFO", 0, 5, 0, C, "", WAVES6},
                               TAIL (50)}; // (m)
#define BAND(n)                                                                                                                  \
    {                                                                                                                            \
        "b" #n, #n, 0, 10, 7, L, ""                                                                                              \
    }
static const ParamDef pMurf[]{
    ON,
    BAND (1),
    BAND (2),
    BAND (3),
    BAND (4),
    BAND (5),
    BAND (6),
    BAND (7),
    BAND (8),
    {"drive", "Drive", -12, 36, 0, L, "dB"},
    {"pattern", "Pattern", 0, 11, 1, C, "", "1 Off|2|3|4|5|6|7|8|9|10|11|12 Rnd"},
    {"seed", "Seed", 0, 99, 1, L, ""},
    {"length", "Length", 1, 16, 16, L, "st"},
    {"rate", "Rate", 0.25f, 24, 6, X, "/s"},
    {"sync", "Sync", 0, 13, 0, C, "", "Free|4/1|2/1|1/1|1/2|1/4D|1/4|1/4T|1/8D|1/8|1/8T|1/16|1/16T|1/32"},
    {"env", "Envelope", 0, 10, 2, L, ""},           // (m) morphing AD shape
    {"voice", "Freq", 0, 1, 1, C, "", "Bass|Mids"}, // (m)
    {"shift", "Shift", -12, 12, 0, L, "st"},
    {"lfoamt", "LFO Amt", 0, 10, 0, L, ""},
    {"lforate", "LFO Rate", 0.08f, 20, 0.5f, X, "Hz"},
    TAIL (100)}; // (m)
static const ParamDef pFreq[]{ON,
                              {"drive", "Drive", -12, 36, 0, L, "dB"},
                              {"freq", "Freq", 25, 1600, 110, X, "Hz"},     // (m)
                              {"wave", "Wave", 0, 3, 1, L, ""},             // (m) tri > saw > square > pulse
                              {"sync", "Sync", 0, 1, 1, C, "", "Off|Hard"}, // (m)
                              {"env", "Env Amt", 0, 10, 0, L, ""},          // (m) up to eight octaves
                              {"fm", "FM Amt", 0, 10, 0, L, ""},
                              {"track", "VCA", 0, 1, 0, C, "", "Follow|Drone"},
                              TAIL (50)};
static const ParamDef pFlux[]{ON,
                              {"drive", "Drive", -7, 28, 0, L, "dB"}, // (m)
                              {"time", "Time", 0, 10, 4, L, ""},
                              {"range", "Range", 0, 1, 0, C, "", "Flange|Chorus"}, // (m) 0.6-10 ms / 5-50 ms
                              {"fb", "Feedback", -10, 10, 0, L, ""},               // (m) bipolar, oscillates at the ends
                              {"lfoamt", "LFO Amt", 0, 10, 4, L, ""},
                              {"lforate", "LFO Rate", 0.05f, 50, 0.4f, X, "Hz"}, // (m)
                              {"lfowave", "LFO", 0, 5, 0, C, "", WAVES6},        // (m)
                              {"spread", "Spread", 0, 180, 90, L, "deg"},
                              TAIL (50)};
static const ParamDef pSat[]{ON,
                             {"input", "Input", -24, 24, 0, L, "dB"},
                             {"drive", "Drive", 0, 48, 12, L, "dB"},
                             {"curve", "Curve", 0, 3, 0, C, "", "Tape|Tube|Diode|Fold"},
                             {"bias", "Bias", -10, 10, 0, L, ""},
                             {"tone", "Tone", -10, 10, 0, L, ""},
                             TAIL (100)};

#define DEF(key, code, name, arr)                                                                                                \
    {                                                                                                                            \
        key, code, name, arr, (int)(sizeof (arr) / sizeof (arr[0]))                                                              \
    }
static const ModuleDef defs[kNumTypes]{DEF ("lpf", "101", "LOWPASS", pLow),        DEF ("ring", "102", "RING MOD", pRing),
                                       DEF ("phase", "103", "PHASER", pPhase),     DEF ("delay", "104", "ANALOG DELAY", pDelay),
                                       DEF ("murf", "105", "FILTER ARRAY", pMurf), DEF ("fbox", "107", "FREQ BOX", pFreq),
                                       DEF ("flux", "108", "CLUSTER FLUX", pFlux), DEF ("sat", "109", "SATURATOR", pSat)};
const ModuleDef& moduleDef (int t)
{
    return defs[t];
}

static const ParamDef gMaster[]{{"in", "Input", -24, 24, 0, L, "dB"},
                                {"out", "Output", -48, 12, 0, L, "dB"},
                                {"mix", "Mix", 0, 100, 100, L, "%"},
                                {"width", "Width", 0, 200, 100, L, "%"},
                                {"limiter", "Limiter", 0, 1, 1, C, "", "Off|On"},
                                {"bypass", "Bypass", 0, 1, 0, C, "", "Off|On"},
                                {"quality", "Quality", 0, 2, 1, C, "", "Eco|Normal|High"},
                                {"tempo", "Tempo", 30, 300, 120, L, "bpm"}};
static const ParamDef gFb[]{{"mode", "Mode", 0, 1, 0, C, "", "Control|Advanced"},
                            {"level", "Level", 0, 150, 100, L, "%"},
                            {"low", "Low Cut", 10, 1000, 30, X, "Hz"},
                            {"tone", "Tone", 200, 18000, 9000, X, "Hz"},
                            {"drive", "Drive", 0, 24, 0, L, "dB"},
                            {"kill", "Kill", 0, 1, 0, C, "", "Off|On"}};
static const ParamDef gBus[]{{"vol", "Volume", -60, 12, 0, L, "dB"},     {"pan", "Pan", -100, 100, 0, L, ""},
                             {"width", "Width", 0, 200, 100, L, "%"},    {"mix", "Dry/Wet", 0, 100, 100, L, "%"},
                             {"mute", "Mute", 0, 1, 0, C, "", "Off|On"}, {"solo", "Solo", 0, 1, 0, C, "", "Off|On"},
                             {"pol", "Polarity", 0, 1, 0, C, "", "+|-"}};
static const ParamDef gLfo[]{
    {"rate", "Rate", 0.01f, 200, 1, X, "Hz"},
    {"sync", "Sync", 0, 13, 0, C, "", "Free|4/1|2/1|1/1|1/2|1/4D|1/4|1/4T|1/8D|1/8|1/8T|1/16|1/16T|1/32"},
    {"wave", "Wave", 0, 7, 0, C, "", "Sine|Tri|Square|Saw|Ramp|S&H|Smooth|Lane"},
    {"depth", "Depth", 0, 100, 100, L, "%"},
    {"phase", "Phase", 0, 360, 0, L, "deg"},
    {"offset", "Offset", -100, 100, 0, L, "%"},
    {"glide", "Glide", 0, 100, 0, L, "%"},
    {"reset", "Reset", 0, 2, 1, C, "", "Off|Start|Bar"}};
static const ParamDef gEnv[]{{"source", "Source", 0, 4, 0, C, "", "Input|Bus A|Bus B|Bus C|Bus D"},
                             {"attack", "Attack", 0.2f, 500, 5, X, "ms"},
                             {"release", "Release", 5, 5000, 200, X, "ms"},
                             {"sens", "Sens", -24, 36, 6, L, "dB"}};
static const ParamDef gRnd[]{
    {"rate", "Rate", 0.05f, 50, 4, X, "Hz"},
    {"sync", "Sync", 0, 13, 0, C, "", "Free|4/1|2/1|1/1|1/2|1/4D|1/4|1/4T|1/8D|1/8|1/8T|1/16|1/16T|1/32"},
    {"source", "S&H In", 0, 2, 0, C, "", "Noise|Input|LFO 1"}};
static const ParamDef gSeq[]{{"on", "Lane", 0, 1, 1, C, "", "Off|On"},
                             {"div", "Rate", 0, 12, 10, C, "", "4/1|2/1|1/1|1/2|1/4D|1/4|1/4T|1/8D|1/8|1/8T|1/16|1/16T|1/32"},
                             {"len", "Length", 1, 16, 16, L, "st"},
                             {"dir", "Dir", 0, 3, 0, C, "", "Fwd|Rev|Ping|Rnd"},
                             {"prob", "Prob", 0, 100, 100, L, "%"},
                             {"swing", "Swing", 0, 75, 0, L, "%"},
                             {"glide", "Glide", 0, 100, 0, L, "%"}};
#undef L
#undef X
#undef C

struct Table
{
    std::vector<ParamInfo> v;
    std::unordered_map<std::string, int> map;
    int slotBase[kNumSlots], master, fb, bus, lfo, env, rnd, seq;

    int add (const std::string& group, const std::string& title, const ParamDef& d, int slot, int local, bool mod)
    {
        ParamInfo p;
        p.id = group + "." + d.key;
        p.name = title + " " + d.label;
        p.def = d;
        p.slot = slot;
        p.local = local;
        p.modulatable = mod && d.scale != Scale::Choice;
        if (d.choices)
        {
            std::string s;
            for (const char* c = d.choices;; ++c)
            {
                if (*c == '|' || ! *c)
                {
                    p.choices.push_back (s);
                    s.clear();
                    if (! *c)
                        break;
                }
                else
                    s += *c;
            }
        }
        const int i = (int)v.size();
        map[p.id] = i;
        v.push_back (std::move (p));
        return i;
    }
    template <size_t N>
    int group (const std::string& key, const std::string& title, const ParamDef (&d)[N], bool mod = false)
    {
        const int b = (int)v.size();
        for (auto& x : d)
            add (key, title, x, -1, -1, mod);
        return b;
    }
    Table()
    {
        for (int s = 0; s < kNumSlots; ++s)
        {
            auto& d = defs[slotType (s)];
            const std::string n = std::to_string (slotInstance (s) + 1);
            slotBase[s] = (int)v.size();
            for (int i = 0; i < d.count; ++i)
                add (d.key + n, std::string (d.code) + "-" + n, d.params[i], s, i, true);
        }
        master = group ("master", "Master", gMaster);
        fb = group ("fb", "Feedback", gFb);
        v[(size_t)fb + g::fLevel].modulatable = true;
        for (int i = 0; i < kNumBuses; ++i)
        {
            std::string n (1, (char)('A' + i));
            int b = group ("bus" + n, "Bus " + n, gBus);
            if (! i)
                bus = b;
            v[(size_t)b + g::bVol].modulatable = v[(size_t)b + g::bPan].modulatable = true;
        }
        for (int i = 0; i < kNumLfos; ++i)
        {
            auto n = std::to_string (i + 1);
            int b = group ("lfo" + n, "LFO " + n, gLfo);
            if (! i)
                lfo = b;
        }
        for (int i = 0; i < kNumEnvs; ++i)
        {
            auto n = std::to_string (i + 1);
            int b = group ("env" + n, "Env " + n, gEnv);
            if (! i)
                env = b;
        }
        rnd = group ("rnd", "Random", gRnd);
        for (int i = 0; i < kNumLanes; ++i)
        {
            auto n = std::to_string (i + 1);
            int b = group ("seq" + n, "Seq " + n, gSeq);
            if (! i)
                seq = b;
            static char keys[3 * kNumSteps][4];
            static char labels[3 * kNumSteps][8];
            for (int s = 0; s < kNumSteps; ++s)
            {
                std::snprintf (keys[s], 4, "s%02d", (s + 1) % 100);
                std::snprintf (labels[s], 8, "Step %d", (s + 1) % 100);
                add ("seq" + n, "Seq " + n, {keys[s], labels[s], -100, 100, 0, Scale::Lin, "%"}, -1, -1, false);
            }
            for (int s = 0; s < kNumSteps; ++s)
            {
                int k = s + kNumSteps;
                std::snprintf (keys[k], 4, "g%02d", (s + 1) % 100);
                std::snprintf (labels[k], 8, "Gate %d", (s + 1) % 100);
                add ("seq" + n, "Seq " + n, {keys[k], labels[k], 0, 1, 1, Scale::Choice, "", "Off|On"}, -1, -1, false);
            }
            for (int s = 0; s < kNumSteps; ++s)
            {
                int k = s + 2 * kNumSteps;
                std::snprintf (keys[k], 4, "p%02d", (s + 1) % 100);
                std::snprintf (labels[k], 8, "Prob %d", (s + 1) % 100);
                add ("seq" + n, "Seq " + n, {keys[k], labels[k], 0, 100, 100, Scale::Lin, "%"}, -1, -1, false);
            }
        }
    }
};
static const Table& table ()
{
    static const Table t;
    return t;
}
const std::vector<ParamInfo>& params ()
{
    return table().v;
}
int paramIndex (const std::string& id)
{
    auto it = table().map.find (id);
    return it == table().map.end() ? -1 : it->second;
}
int slotParam (int s, int l)
{
    return table().slotBase[s] + l;
}
std::string slotKey (int s)
{
    return defs[slotType (s)].key + std::to_string (slotInstance (s) + 1);
}
int slotFromKey (const std::string& k)
{
    for (int s = 0; s < kNumSlots; ++s)
        if (slotKey (s) == k)
            return s;
    return -1;
}
namespace g
{
int master (int p)
{
    return table().master + p;
}
int fb (int p)
{
    return table().fb + p;
}
int bus (int b, int p)
{
    return table().bus + b * bCount + p;
}
int lfo (int i, int p)
{
    return table().lfo + i * lCount + p;
}
int env (int i, int p)
{
    return table().env + i * eCount + p;
}
int rnd (int p)
{
    return table().rnd + p;
}
int seq (int l, int p)
{
    return table().seq + l * sCount + p;
}
} // namespace g

float ParamInfo::toValue (float n) const
{
    n = n < 0 ? 0 : (n > 1 ? 1 : n);
    if (def.scale == Scale::Log)
        return def.min * std::pow (def.max / def.min, n);
    if (def.scale == Scale::Choice)
        return std::round (def.min + n * (def.max - def.min));
    return def.min + n * (def.max - def.min);
}
float ParamInfo::toNorm (float v) const
{
    if (! std::isfinite (v))
        v = def.def;
    v = v < def.min ? def.min : (v > def.max ? def.max : v);
    return def.scale == Scale::Log ? std::log (v / def.min) / std::log (def.max / def.min) : (v - def.min) / (def.max - def.min);
}
std::string ParamInfo::text (float v) const
{
    if (isChoice())
    {
        size_t i = (size_t)std::lround (v);
        return i < choices.size() ? choices[i] : "";
    }
    char b[32];
    const std::string u = def.unit;
    if (u == "Hz" && v >= 1000)
    {
        std::snprintf (b, 32, "%.2f kHz", v / 1000);
        return b;
    }
    if (u == "st")
    {
        std::snprintf (b, 32, "%.0f", v);
        return b;
    }
    const float a = std::abs (v);
    std::snprintf (b, 32, a >= 100 || u == "%" || u == "deg" ? "%.0f" : (a >= 10 ? "%.1f" : "%.2f"), v);
    return u.empty() ? b : std::string (b) + " " + u;
}
float ParamInfo::parse (const std::string& s) const
{
    for (size_t i = 0; i < choices.size(); ++i)
        if (choices[i] == s)
            return (float)i;
    float v = std::strtof (s.c_str(), nullptr);
    if (std::string (def.unit) == "Hz" && s.find ('k') != std::string::npos)
        v *= 1000;
    return v;
}
} // namespace mfr
