// The complete, versioned description of an instrument state: modules, cables, parameters, MIDI map.
// Plain text, readable in any editor; also the undo snapshot and the preset file format.
#pragma once
#include "Params.h"
#include <array>
#include <cstdint>

namespace mfr
{
// Audio node numbering: 0..31 module slots, 32..35 buses A-D, 36 plug-in input.
constexpr int kNodeBus = kNumSlots, kNodeIn = kNumSlots + kNumBuses, kNumNodes = kNodeIn + 1;
constexpr int kMaxAudioCables = 128, kMaxCvCables = 128, kMaxFeedback = 16;
constexpr float kMaxFbDelayMs = 500.0f;

// CV source numbering.
enum CvSource
{
    cvLfo = 0,
    cvEnv = 4,
    cvRandom = 8,
    cvSmooth,
    cvSH,
    cvSeq,
    cvInput = cvSeq + kNumLanes,
    cvGlobalCount,
    cvModCv = cvGlobalCount,
    cvModAudio = cvModCv + kNumSlots,
    kNumCvSources = cvModAudio + kNumSlots
};
std::string cvSourceKey (int src);
int cvSourceFromKey (const std::string&);
std::string cvSourceName (int src);
std::string nodeKey (int node);
int nodeFromKey (const std::string&);

struct ModuleInst
{
    int slot = 0;
    std::string name;
    bool locked = false;
};
struct AudioCable
{
    int src = 0, dst = 0;
    float gain = 1;
    float delayMs = 0;
    bool on = true, locked = false;
}; // gain < 0 inverts polarity
struct CvCable
{
    int src = 0, dst = 0;
    float amount = 0.3f, offset = 0, lo = -1, hi = 1, slewMs = 0;
    bool on = true, locked = false;
};

struct Patch
{
    std::string name = "Init", category = "User";
    std::vector<ModuleInst> modules; // rack order
    std::vector<AudioCable> audio;
    std::vector<CvCable> cv;
    std::vector<float> values;   // one per params(), real units
    std::array<int, 128> midiCc; // CC -> parameter index or -1
    std::vector<int> locks;      // parameters that Randomize must not touch
    uint32_t seed = 1;

    Patch();
    static Patch init ();      // input straight to bus A
    int find (int slot) const; // position in modules or -1
    int freeSlot (int type) const;
    int addModule (int type); // returns slot or -1 when all instances are in use
    void removeModule (int slot);
    int duplicateModule (int slot);
    void resetSlot (int slot);
    bool canConnect (int src, int dst) const;
    bool connect (int src, int dst, float gain = 1);
    bool connectCv (int src, int dstParam, float amount);
    void sanitise (); // drops anything invalid; every load path ends here

    float get (const std::string& id) const;
    void set (const std::string& id, float v);

    std::string serialise () const;
    static bool parse (const std::string& text, Patch& out);
    std::string serialiseModule (int slot) const;    // one module's settings
    bool applyModule (int slot, const std::string&); // same type only
};

struct NodeOrder
{
    std::vector<int> order;
    std::vector<bool> feedback;
}; // feedback[i] : audio[i] closes a cycle
NodeOrder computeOrder (const Patch&);

enum class RandomMode
{
    Params,
    Routing,
    Full
};
struct RandomOptions
{
    RandomMode mode = RandomMode::Params;
    float intensity = 0.5f;
    bool modulation = true, sequencer = true, feedback = true;
};
Patch randomise (const Patch& in, const RandomOptions&, uint32_t seed); // same inputs, same result

const std::vector<std::string>& factorySource (); // compact one-line definitions
Patch factoryPreset (int index);
bool parseCompact (const std::string& line, Patch& out, std::string* error = nullptr);
} // namespace mfr
