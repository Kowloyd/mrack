#include "Processor.h"
#include "../GUI/Editor.h"
using namespace mfr;

HostParam::HostParam (Engine& e, int idx)
    : AudioProcessorParameterWithID (juce::ParameterID{params()[(size_t)idx].id, 1}, params()[(size_t)idx].name,
                                     juce::AudioProcessorParameterWithIDAttributes().withLabel (
                                         params()[(size_t)idx].isChoice() ? "" : params()[(size_t)idx].def.unit)),
      info (params()[(size_t)idx]), index (idx), engine (e), value (params()[(size_t)idx].defNorm())
{
}

Processor::Processor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    juce::AudioProcessorParameterGroup tree ("root", "Root", "|");
    std::unique_ptr<juce::AudioProcessorParameterGroup> group;
    std::string current;
    for (int i = 0; i < (int)params().size(); ++i)
    {
        const auto& id = params()[(size_t)i].id;
        const auto g = id.substr (0, id.find ('.'));
        if (g != current)
        {
            if (group)
                tree.addChild (std::move (group));
            const auto& p = params()[(size_t)i];
            const std::string title = p.name.substr (0, p.name.size() - std::string (p.def.label).size() - 1);
            group = std::make_unique<juce::AudioProcessorParameterGroup> (g, title, "|");
            current = g;
        }
        auto hp = std::make_unique<HostParam> (engine, i);
        hostParams.push_back (hp.get());
        group->addChild (std::move (hp));
    }
    tree.addChild (std::move (group));
    setParameterTree (std::move (tree));
    for (auto& c : ccIn)
        c.store (-1);
    load (Patch::init(), false, false);
    startTimerHz (60);
}
Processor::~Processor()
{
    stopTimer();
}

void Processor::prepareToPlay (double rate, int)
{
    engine.prepare (rate);
    scratch.setSize (2, 1024);
    samplesSeen = 0;
}
bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    const auto m = juce::AudioChannelSet::mono(), s = juce::AudioChannelSet::stereo();
    return (in == s && out == s) || (in == m && (out == s || out == m));
}
void Processor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& midi)
{
    const juce::ScopedNoDenormals noDenormals;
    const int num = b.getNumSamples(), ins = getTotalNumInputChannels(), outs = getTotalNumOutputChannels();
    if (num == 0 || outs == 0)
        return;
    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        if (msg.isController())
            ccIn[(size_t)msg.getControllerNumber()].store (msg.getControllerValue(), std::memory_order_relaxed);
        else if (msg.isMidiClock())
            engine.midiClockTick ((samplesSeen + m.samplePosition) / getSampleRate());
    }
    Transport t;
    if (auto* ph = getPlayHead())
        if (const auto pos = ph->getPosition())
        {
            if (const auto bpm = pos->getBpm())
            {
                t.bpm = *bpm;
                t.valid = true;
            }
            if (const auto ppq = pos->getPpqPosition())
                t.ppq = *ppq;
            else
                t.valid = false;
            t.playing = pos->getIsPlaying();
        }
    const double perSample = t.bpm / 60.0 / getSampleRate();
    for (int pos = 0; pos < num;)
    {
        const int n = juce::jmin (num - pos, scratch.getNumSamples());
        if (n <= 0)
            break;
        const float* in[2]{b.getReadPointer (0, pos), b.getReadPointer (ins > 1 ? 1 : 0, pos)};
        float* out[2]{scratch.getWritePointer (0), scratch.getWritePointer (1)};
        engine.process (in, out, n, t);
        t.ppq += perSample * n;
        if (outs > 1)
        {
            b.copyFrom (0, pos, scratch, 0, 0, n);
            b.copyFrom (1, pos, scratch, 1, 0, n);
        }
        else
        {
            b.copyFrom (0, pos, scratch, 0, 0, n);
            b.applyGain (0, pos, n, 0.5f);
            b.addFrom (0, pos, scratch, 1, 0, n, 0.5f);
        }
        pos += n;
    }
    samplesSeen += num;
}

// ---- patch
Patch Processor::snapshot() const
{
    const juce::ScopedLock sl (lock);
    Patch p = structure;
    for (size_t i = 0; i < hostParams.size(); ++i)
        p.values[i] = std::abs (hostParams[i]->getValue() - hostParams[i]->info.toNorm (structure.values[i])) < 1.0e-6f
                          ? structure.values[i]
                          : hostParams[i]->real();
    return p;
}
void Processor::load (const Patch& in, bool undoable, bool notifyHost)
{
    Patch p = in;
    p.sanitise();
    if (undoable)
        pushUndo();
    const juce::ScopedLock sl (lock);
    for (size_t i = 0; i < hostParams.size(); ++i)
    {
        const float n = hostParams[i]->info.toNorm (p.values[i]);
        if (std::abs (hostParams[i]->getValue() - n) > 1.0e-7f)
        {
            if (notifyHost)
                hostParams[i]->setValueNotifyingHost (n);
            else
                hostParams[i]->setValue (n);
        }
    }
    structure = p;
    engine.setStructure (p);
    ++rev;
}
void Processor::edit (const std::function<void (Patch&)>& f)
{
    Patch p = snapshot();
    const auto before = p.serialise();
    f (p);
    p.sanitise();
    if (p.serialise() != before)
        load (p, true);
}
void Processor::pushUndo()
{
    const auto s = snapshot().serialise();
    if (! undoStack.empty() && undoStack.back() == s)
        return;
    undoStack.push_back (s);
    if (undoStack.size() > 100)
        undoStack.erase (undoStack.begin());
    redoStack.clear();
}
bool Processor::step (std::vector<std::string>& from, std::vector<std::string>& to)
{
    Patch p;
    if (from.empty())
        return false;
    const auto text = from.back();
    from.pop_back();
    to.push_back (snapshot().serialise());
    if (Patch::parse (text, p))
        load (p, false);
    return true;
}
bool Processor::undo()
{
    return step (undoStack, redoStack);
}
bool Processor::redo()
{
    return step (redoStack, undoStack);
}
void Processor::randomise (RandomOptions o)
{
    Patch p = mfr::randomise (snapshot(), o, (uint32_t)juce::Random::getSystemRandom().nextInt (juce::Range<int> (1, 0x7ffffff)));
    if (o.mode == RandomMode::Full)
    {
        p.name = "Random " + std::to_string (p.seed);
        p.category = "User";
    }
    load (p, true);
}
void Processor::clearLearn (int index)
{
    edit (
        [index] (Patch& p)
        {
            for (auto& c : p.midiCc)
                if (c == index)
                    c = -1;
        });
}

void Processor::timerCallback()
{
    engine.collectGarbage();
    for (int cc = 0; cc < 128; ++cc)
    {
        const int v = ccIn[(size_t)cc].exchange (-1);
        if (v < 0)
            continue;
        if (const int target = learn.exchange (-1); target >= 0)
            edit (
                [=] (Patch& p)
                {
                    for (auto& c : p.midiCc)
                        if (c == target)
                            c = -1;
                    p.midiCc[(size_t)cc] = target;
                });
        int idx;
        {
            const juce::ScopedLock sl (lock);
            idx = structure.midiCc[(size_t)cc];
        }
        if (idx >= 0)
            param (idx)->setValueNotifyingHost ((float)v / 127.0f);
    }
}

// ---- host state: the preset text plus one line of editor settings, which the patch parser ignores
void Processor::getStateInformation (juce::MemoryBlock& m)
{
    const juce::String s = juce::String (juce::CharPointer_UTF8 (snapshot().serialise().c_str())) + "ui " +
                           juce::String (uiWidth.load()) + " " + juce::String (uiHeight.load()) + " " +
                           juce::String (uiScale.load()) + " " + juce::String (cableView.load()) + "\n";
    m.replaceAll (s.toRawUTF8(), s.getNumBytesAsUTF8());
}
void Processor::setStateInformation (const void* d, int size)
{
    const std::string s (static_cast<const char*> (d), (size_t)juce::jmax (0, size));
    Patch p;
    if (! Patch::parse (s, p))
        return;
    const auto at = s.rfind ("\nui ");
    int w = 0, h = 0, z = 0, c = 0;
    if (at != std::string::npos && std::sscanf (s.c_str() + at, "\nui %d %d %d %d", &w, &h, &z, &c) >= 3)
    {
        uiWidth = juce::jlimit (900, 4000, w);
        uiHeight = juce::jlimit (600, 3000, h);
        uiScale = juce::jlimit (75, 150, z);
        cableView = juce::jlimit (0, 2, c);
    }
    load (p, false, false);
    undoStack.clear();
    redoStack.clear();
}
juce::AudioProcessorEditor* Processor::createEditor()
{
    return new Editor (*this);
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter ()
{
    return new Processor();
}
