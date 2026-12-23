// Audio thread and control thread hammering the engine together; meant to be run under ThreadSanitizer.
#include "../Core/Engine.h"
#include <cmath>
#include <cstdio>
#include <thread>
int main()
{
    using namespace mfr;
    auto owner = std::make_unique<Engine>();
    Engine& e = *owner;
    e.prepare (48000);
    std::atomic<bool> stop {false};
    bool ok = true;
    std::thread audio ([&] {
        float l[256], r[256];
        Rng rng;
        while (! stop)
        {
            for (int i = 0; i < 256; ++i)
                l[i] = r[i] = 0.3f * rng.bi();
            float* io[2] {l, r};
            e.process (io, io, 256, {});
            for (float x : l)
                ok = ok && std::isfinite (x) && std::abs (x) <= 1.0f;
        }
    });
    Patch p = Patch::init();
    for (uint32_t s = 1; s <= 400; ++s)
    {
        RandomOptions o;
        o.mode = (RandomMode)(s % 3);
        p = randomise (p, o, s);
        e.setPatch (p);
        if (s % 50 == 0)
            e.panic();
        std::this_thread::sleep_for (std::chrono::milliseconds (s % 4));
        e.collectGarbage();
    }
    stop = true;
    audio.join();
    std::printf ("threads: %s, module resets %d\n", ok ? "ok" : "FAILED", e.recovered.load());
    return ok && e.recovered == 0 ? 0 : 1;
}
