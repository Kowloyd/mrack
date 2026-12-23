// Single source of truth for every parameter: ranges, defaults, IDs, text.
// Host automation IDs are strings built from (type, instance, key) and never change when modules move.
#pragma once
#include <string>
#include <vector>

namespace mfr
{

constexpr int kNumTypes = 8;
constexpr int kInstances = 4; // capacity per type; raise it here and nowhere else
constexpr int kNumSlots = kNumTypes * kInstances;
constexpr int kMaxModuleParams = 24;
constexpr int kNumBuses = 4, kNumLfos = 4, kNumEnvs = 4, kNumLanes = 4, kNumSteps = 16;

enum ModuleType
{
    tLowpass,
    tRing,
    tPhaser,
    tDelay,
    tMurf,
    tFreqBox,
    tFlux,
    tSat
};
enum class Scale
{
    Lin,
    Log,
    Choice
};

struct ParamDef
{
    const char* key;
    const char* label;
    float min, max, def;
    Scale scale;
    const char* unit;              // "" | Hz | dB | ms | % | /s | x
    const char* choices = nullptr; // "A|B|C"
};
struct ModuleDef
{
    const char* key;
    const char* code;
    const char* name;
    const ParamDef* params;
    int count;
};
const ModuleDef& moduleDef (int type);

struct ParamInfo // one registered parameter
{
    std::string id, name;
    ParamDef def;
    int slot = -1, local = -1;
    bool modulatable = false;
    std::vector<std::string> choices;
    float toValue (float norm) const;
    float toNorm (float value) const;
    float defNorm () const { return toNorm (def.def); }
    bool isChoice () const { return def.scale == Scale::Choice; }
    std::string text (float value) const;
    float parse (const std::string&) const;
};

const std::vector<ParamInfo>& params ();
int paramIndex (const std::string& id); // -1 if unknown
int slotParam (int slot, int local);    // global index
inline int slotType (int slot)
{
    return slot / kInstances;
}
inline int slotInstance (int slot)
{
    return slot % kInstances;
}
std::string slotKey (int slot); // "lpf1"
int slotFromKey (const std::string&);

// Indices of the global (non-module) parameters.
namespace g
{
enum Master
{
    mIn,
    mOut,
    mMix,
    mWidth,
    mLimiter,
    mBypass,
    mQuality,
    mTempo,
    mCount
};
enum Fb
{
    fMode,
    fLevel,
    fLow,
    fTone,
    fDrive,
    fKill,
    fCount
};
enum Bus
{
    bVol,
    bPan,
    bWidth,
    bMix,
    bMute,
    bSolo,
    bPol,
    bCount
};
enum LfoP
{
    lRate,
    lSync,
    lWave,
    lDepth,
    lPhase,
    lOffset,
    lGlide,
    lReset,
    lCount
};
enum EnvP
{
    eSource,
    eAttack,
    eRelease,
    eSens,
    eCount
};
enum RndP
{
    rRate,
    rSync,
    rSource,
    rCount
};
enum SeqP
{
    sOn,
    sDiv,
    sLen,
    sDir,
    sProb,
    sSwing,
    sGlide,
    sSteps,
    sGates = sSteps + kNumSteps,
    sProbs = sGates + kNumSteps,
    sCount = sProbs + kNumSteps
};
int master (int p);
int fb (int p);
int bus (int b, int p);
int lfo (int i, int p);
int env (int i, int p);
int rnd (int p);
int seq (int lane, int p);
} // namespace g
double syncBeats (int choice); // length in quarter notes of a sync choice, 0 = free
extern const char* const kSyncChoices;
} // namespace mfr
