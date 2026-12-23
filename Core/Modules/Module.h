#pragma once
#include "../Dsp.h"
#include "../Params.h"
#include <memory>

namespace mfr
{
struct Ctx
{
    float sr = 48000;
    int quality = 1;
    double beat = 0, beatInc = 0;
}; // beatInc = quarter notes per sample

// A processor. Parameters arrive already smoothed and modulated, in real units, one PBuf per ParamDef.
// Module 0-index "on" is handled by the engine. cv receives this module's control output.
struct Module
{
    virtual ~Module() = default;
    virtual void prepare (float sampleRate)
    {
        sr = sampleRate;
        reset();
    }                          // may allocate
    virtual void reset () = 0; // must not allocate
    virtual void process (const float* const* in, float* const* out, float* cv, int n, const PBuf* p, const Ctx&) = 0;
    float sr = 48000;
};
std::unique_ptr<Module> createModule (int type);
} // namespace mfr
