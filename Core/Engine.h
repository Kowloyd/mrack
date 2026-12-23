// Real-time engine. One audio thread calls process(); one control thread at a time calls setPatch()/collectGarbage().
// No locks and no allocation in process().
#pragma once
#include "Modules/Module.h"
#include "Patch.h"
#include <atomic>
#include <memory>
#include <vector>

namespace mfr
{
struct Transport
{
    double bpm = 120;
    double ppq = 0;
    bool playing = false;
    bool valid = false;
};

class Engine
{
public:
    Engine();
    ~Engine();
    void prepare (double sampleRate); // not during process(); allocates
    void setParamNorm (int index, float norm) { target[(size_t)index].store (norm, std::memory_order_relaxed); }
    void setPatch (const Patch&);     // structure and parameters
    void setStructure (const Patch&); // cables and modules only
    void collectGarbage () { delete trash.exchange (nullptr); }
    void process (const float* const* in, float* const* out, int numSamples, const Transport&); // in and out may alias
    void midiClockTick (double secondsNow);   // 24 ppqn, used when the host has no tempo
    void panic () { panicFlag.store (true); } // clears all module and feedback state

    // Meters and indicators for the GUI (peak since last read is the reader's job: plain decaying peaks).
    std::atomic<float> slotLevel[kNumSlots], busIn[kNumBuses][2], busOut[kNumBuses][2], masterOut[2], inLevel[2],
        cvLevel[kNumCvSources];
    std::atomic<float> fbActivity{0}, limiterGain{1};
    std::atomic<int> laneStep[kNumLanes];
    std::atomic<int> recovered{0}; // times a module produced a non-finite value and was reset

private:
    struct Edge
    {
        int src, dst;
        float gain, delay;
        int fb;
        uint32_t key;
        float cur;
    };
    struct CvEdge
    {
        int src, dst;
        float amount, offset, lo, hi, slewMs;
        float cur, state;
        int next;
    };
    struct Graph
    {
        int order[kNumSlots], numOrder = 0, numEdges = 0, numCv = 0;
        bool present[kNumSlots]{};
        Edge edges[kMaxAudioCables];
        CvEdge cv[kMaxCvCables];
        std::vector<int16_t> cvHead;
        uint32_t topology = 0;
    };
    struct FbPath
    {
        std::vector<float> mem[2];
        int w = 0, mask = 0;
        OnePole lp[2], hp[2];
        float env = 0, delay = kChunk;
        uint32_t key = 0;
    };

    void chunk (const float* const* in, float* const* out, int n);
    PBuf eval (int index, int n, float* buf);
    float global (int index) const
    {
        return info[(size_t)index].toValue (target[(size_t)index].load (std::memory_order_relaxed));
    }
    void readCv (int src, float* dst, int n, bool ready) const;
    void swapIn (Graph*);
    void clearAll ();
    void runModulators (const float* const* in, int n);

    const std::vector<ParamInfo>& info;
    std::vector<std::atomic<float>> target;
    std::vector<float> smooth;
    std::unique_ptr<Module> modules[kNumSlots];
    Graph* current = nullptr;
    std::atomic<Graph*> pending{nullptr}, trash{nullptr};
    uint32_t fbOwner[kMaxFeedback]{}; // control thread: which cable owns which path
    FbPath fb[kMaxFeedback];

    float sr = 48000;
    Ctx ctx;
    double freeBeat = 0;
    bool wasPlaying = false;
    float nodeOut[kNumSlots + 1][2][kChunk]{}, busBuf[kNumBuses][2][kChunk]{};
    static constexpr int kHist = 128; // CV history, for modulation that closes a loop
    float cvHist[kNumCvSources][kHist]{};
    int histPos = 0;
    float onGain[kNumSlots]{};
    bool wasPresent[kNumSlots]{};
    Lfo lfo[kNumLfos];
    EnvFollower env[kNumEnvs];
    Lfo rnd;
    float lfoGlide[kNumLfos]{};
    long long lfoBar[kNumLfos]{};
    float laneVal[kNumLanes]{}, laneTarget[kNumLanes]{};
    long long laneCount[kNumLanes]{};
    float shVal = 0;
    bool modDone[kNumSlots]{};
    float dip = 1, killGain = 1, limGain = 1, bypassGain = 1, busGate[kNumBuses]{1, 1, 1, 1};
    std::atomic<bool> panicFlag{false};
    std::atomic<double> clockBpm{0};
    double lastClock = 0, clockAvg = 0;
};
} // namespace mfr
