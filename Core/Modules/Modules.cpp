#include "MF101_Lowpass.h"
#include "MF102_Ring.h"
#include "MF103_Phaser.h"
#include "MF104_Delay.h"
#include "MF105_Murf.h"
#include "MF107_FreqBox.h"
#include "MF108_ClusterFlux.h"
#include "MF109_Saturator.h"
namespace mfr
{
std::unique_ptr<Module> createModule (int t)
{
    switch (t)
    {
    case tLowpass: return std::make_unique<Lowpass101>();
    case tRing: return std::make_unique<Ring102>();
    case tPhaser: return std::make_unique<Phaser103>();
    case tDelay: return std::make_unique<Delay104>();
    case tMurf: return std::make_unique<Murf105>();
    case tFreqBox: return std::make_unique<FreqBox107>();
    case tFlux: return std::make_unique<Flux108>();
    default: return std::make_unique<Sat109>();
    }
}
} // namespace mfr
