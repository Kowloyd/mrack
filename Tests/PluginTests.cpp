// Loads the built VST3 through JUCE's own host code, then exercises the processor and draws the editor.
// Usage: mfr_plugin_tests <plugin.vst3> [folder for screenshots]
#include "../GUI/Editor.h"
#include <iostream>
static int fails = 0;
static void check (bool ok, const juce::String& s)
{
    std::cout << (ok ? "  ok   " : " FAIL  ") << s << "\n" << std::flush;
    fails += ! ok;
}
static void pump (int ms)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);
}
static void noise (juce::AudioBuffer<float>& b, juce::Random& r)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample (c, i, 0.3f * (r.nextFloat() * 2 - 1));
}
static bool sane (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (c, i)) || std::abs (b.getSample (c, i)) > 4.1f)
                return false;
    return true;
}
static mfr::Patch named (const juce::String& n)
{
    for (size_t i = 0; i < mfr::factorySource().size(); ++i)
    {
        auto p = mfr::factoryPreset ((int)i);
        if (n == juce::String (p.name))
            return p;
    }
    std::cout << "no preset " << n << "\n";
    std::exit (2);
}
static void shot (Editor& e, const juce::File& dir, const juce::String& n, float scale = 1)
{
    pump (120);
    if (dir == juce::File())
        return;
    auto img = e.createComponentSnapshot (e.getLocalBounds(), true, scale);
    auto f = dir.getChildFile (n + ".png");
    f.deleteFile();
    juce::FileOutputStream o (f);
    juce::PNGImageFormat().writeImageToStream (img, o);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::Random rng (4);
    const juce::File shots = argc > 2 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]) : juce::File();
    if (argc > 2)
        shots.createDirectory();
    PresetManager::folderOverride() = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                          .getNonexistentChildFile ("mfr_test", "")
                                          .getChildFile ("Presets");
    if (argc > 1)
    {
        juce::VST3PluginFormat fmt;
        juce::OwnedArray<juce::PluginDescription> d;
        const juce::String path = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]).getFullPathName();
        fmt.findAllTypesForFile (d, path);
        check (d.size() == 1, "VST3 is found by a host: " + (d.isEmpty() ? path : d[0]->name));
        if (d.size())
        {
            juce::String err;
            auto p = fmt.createInstanceFromDescription (*d[0], 48000, 512, err);
            check (p != nullptr, "VST3 instantiates " + err);
            if (p)
            {
                check (p->getParameters().size() >= (int)mfr::params().size(),
                       "host sees " + juce::String (p->getParameters().size()) + " parameters");
                juce::MidiBuffer m;
                bool ok = true;
                for (double sr : {44100.0, 192000.0})
                    for (int n : {1, 37, 512, 2048})
                    {
                        p->releaseResources();
                        p->prepareToPlay (sr, n);
                        for (int k = 0; k < 20; ++k)
                        {
                            juce::AudioBuffer<float> b (juce::jmax (2, p->getTotalNumInputChannels()), n);
                            noise (b, rng);
                            p->processBlock (b, m);
                            ok &= sane (b);
                        }
                    }
                check (ok, "audio through the VST3 at 44.1 / 192 kHz, blocks 1 to 2048");
                for (auto* q : p->getParameters())
                    if (q->getName (64) == "Master Output")
                        q->setValueNotifyingHost (0.25f);
                pump (50);
                {
                    juce::AudioBuffer<float> b (2, 512);
                    p->processBlock (b, m);
                }
                pump (50);
                juce::MemoryBlock s;
                p->getStateInformation (s);
                auto p2 = fmt.createInstanceFromDescription (*d[0], 48000, 512, err);
                p2->setStateInformation (s.getData(), (int)s.getSize());
                pump (50);
                float v = -1;
                for (auto* q : p2->getParameters())
                    if (q->getName (64) == "Master Output")
                        v = q->getValue();
                check (std::abs (v - 0.25f) < 1e-3f, "VST3 state restores in a second instance (" + juce::String (v) + ")");
            }
        }
    }
    {
        Processor a, b;
        std::set<juce::String> ids;
        for (auto* q : a.getParameters())
            ids.insert (dynamic_cast<juce::AudioProcessorParameterWithID*> (q)->getParameterID());
        check (ids.size() == mfr::params().size() && ids.count ("lpf1.cutoff") && ids.count ("sat4.level"),
               "parameter IDs are unique (" + juce::String ((int)ids.size()) + ")");
        a.load (named ("Three Way Loop"), false);
        a.edit (
            [] (mfr::Patch& p)
            {
                p.modules[0].name = "Moj \xc5\xa1um";
                p.midiCc[74] = mfr::paramIndex ("lpf1.cutoff");
            });
        juce::MemoryBlock m;
        a.getStateInformation (m);
        b.setStateInformation (m.getData(), (int)m.getSize());
        check (a.snapshot().serialise() == b.snapshot().serialise(),
               "project state restores modules, cables, names, MIDI map exactly");
        const auto before = a.snapshot().serialise();
        a.randomise ({mfr::RandomMode::Full});
        const auto after = a.snapshot().serialise();
        a.undo();
        check (before != after && a.snapshot().serialise() == before, "undo reverts a randomization exactly");
        a.redo();
        check (a.snapshot().serialise() == after, "redo restores it");
        b.load (mfr::factoryPreset (0), false);
        b.prepareToPlay (48000, 256);
        b.beginLearn (mfr::paramIndex ("lpf1.res"));
        auto send = [&] (int v)
        {
            juce::AudioBuffer<float> x (2, 256);
            x.clear();
            juce::MidiBuffer mm;
            mm.addEvent (juce::MidiMessage::controllerEvent (1, 20, v), 0);
            b.processBlock (x, mm);
            pump (60);
        };
        send (10);
        send (127);
        check (b.snapshot().midiCc[20] == mfr::paramIndex ("lpf1.res") && b.snapshot().get ("lpf1.res") > 9.9f,
               "MIDI Learn maps CC 20 and moves the knob");
        auto p = b.snapshot();
        p.name = "Test A";
        check (b.presets.save (p, false).wasOk() && b.presets.save (p, false).failed(),
               "user preset saves; overwriting needs confirmation");
        PresetManager::Item it;
        for (auto& i : b.presets.items())
            if (i.name == "Test A")
                it = i;
        mfr::Patch r;
        check (b.presets.read (it, r) && r.values == p.values, "user preset reads back");
        check (b.presets.rename (it, "Test B").wasOk(), "rename");
        const auto f = b.presets.folder().getChildFile ("Test B.mfrack");
        check (f.existsAsFile() && ! b.presets.folder().getChildFile ("Test A.mfrack").exists() &&
                   b.presets.importFile (f).wasOk(),
               "import makes a copy");
        juce::AudioProcessor::BusesLayout mono;
        mono.inputBuses.add (juce::AudioChannelSet::mono());
        mono.outputBuses.add (juce::AudioChannelSet::stereo());
        check (b.setBusesLayout (mono), "mono in, stereo out is accepted");
        b.prepareToPlay (48000, 5000);
        juce::AudioBuffer<float> x (2, 5000);
        noise (x, rng);
        juce::MidiBuffer mm;
        b.processBlock (x, mm);
        check (sane (x), "mono input, block 5000");
    }
    {
        Processor p;
        p.prepareToPlay (48000, 512);
        p.load (named ("Three Way Loop"), false);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto& e = *dynamic_cast<Editor*> (ed.get());
        e.addToDesktop (0);
        e.setVisible (true);
        juce::MidiBuffer m;
        auto run = [&]
        {
            for (int k = 0; k < 60; ++k)
            {
                juce::AudioBuffer<float> b (2, 512);
                noise (b, rng);
                p.processBlock (b, m);
            }
        };
        pump (150);
        run();
        shot (e, shots, "1_rack");
        check (e.getWidth() == 1200 && e.getHeight() == 800, "editor opens at 1200 x 800");
        // patch by simulated drag: sequencer 1 onto a knob, then bus cable unplugged
        auto& c = e.content();
        auto centre = [] (ui::Jack* j) { return j->localPointToGlobal (j->centre()); };
        const auto cut = mfr::paramIndex ("delay1.time");
        const size_t cv0 = p.snapshot().cv.size();
        auto* dial = c.cables.dials[cut];
        c.cableStart (*c.cables.cvs[mfr::cvSeq], centre (c.cables.cvs[mfr::cvSeq]));
        c.cableMove (dial->localPointToGlobal (dial->getLocalBounds().getCentre().toFloat()));
        c.cableEnd (dial->localPointToGlobal (dial->getLocalBounds().getCentre().toFloat()));
        pump (80);
        check (p.snapshot().cv.size() == cv0 + 1, "dragging a source onto a knob makes a CV cable");
        const size_t a0 = p.snapshot().audio.size();
        auto* bus = c.cables.ins[mfr::kNodeBus];
        c.cableStart (*bus, centre (bus));
        c.cableEnd ({5, 5});
        pump (80);
        check (p.snapshot().audio.size() == a0 - 1, "pulling a cable out of a jack removes it");
        p.undo();
        pump (80);
        check (p.snapshot().audio.size() == a0, "undo plugs it back");
        p.load (named ("Four Lane Machine"), false);
        run();
        c.dock.show (1);
        shot (e, shots, "2_sequencer");
        p.load (named ("Parallel Universe"), false);
        run();
        c.dock.show (2);
        shot (e, shots, "3_mixer");
        c.dock.show (3);
        shot (e, shots, "4_cables");
        c.showBrowser (true);
        shot (e, shots, "5_presets");
        c.showBrowser (false);
        c.onScale (150);
        pump (50);
        check (e.getWidth() == 1800 && e.getHeight() == 1200, "150 % scale");
        c.onScale (75);
        pump (50);
        shot (e, shots, "6_scale75");
        check (e.getWidth() == 900, "75 % scale");
        c.onScale (100);
        for (int i = 0; i < 40; ++i)
        {
            p.randomise ({mfr::RandomMode::Full, 1.0f});
            run();
            pump (40);
        }
        shot (e, shots, "7_random");
        check (p.engine.recovered == 0, "40 full randomizations with the editor open");
        e.setSize (1700, 1000);
        shot (e, shots, "8_large");
    }
    PresetManager::folderOverride().getParentDirectory().deleteRecursively();
    std::cout << (fails ? "FAILED " : "all passed ") << fails << "\n";
    return fails;
}
