#pragma once
#include "../Core/Engine.h"
#include "PresetManager.h"
#include <juce_audio_utils/juce_audio_utils.h>

// One host parameter. IDs are fixed for the life of the plug-in ("lpf1.cutoff"), whether or not the module is in the rack.
class HostParam final : public juce::AudioProcessorParameterWithID
{
public:
    HostParam (mfr::Engine& e, int idx);
    float getValue () const override { return value.load (std::memory_order_relaxed); }
    void setValue (float n) override
    {
        value.store (n, std::memory_order_relaxed);
        engine.setParamNorm (index, n);
    }
    float getDefaultValue () const override { return info.defNorm(); }
    juce::String getText (float n, int) const override { return info.text (info.toValue (n)); }
    float getValueForText (const juce::String& s) const override { return info.toNorm (info.parse (s.toStdString())); }
    int getNumSteps () const override
    {
        return info.isChoice() ? (int)info.choices.size() : AudioProcessorParameter::getNumSteps();
    }
    bool isDiscrete () const override { return info.isChoice(); }
    bool isBoolean () const override { return info.choices.size() == 2; }
    float real () const { return info.toValue (getValue()); }
    const mfr::ParamInfo& info;
    const int index;

private:
    mfr::Engine& engine;
    std::atomic<float> value;
};

class Processor final : public juce::AudioProcessor, private juce::Timer
{
public:
    Processor();
    ~Processor() override;
    void prepareToPlay (double, int) override;
    void releaseResources () override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using juce::AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor () override;
    bool hasEditor () const override { return true; }
    const juce::String getName () const override { return JucePlugin_Name; }
    bool acceptsMidi () const override { return true; }
    bool producesMidi () const override { return false; }
    double getTailLengthSeconds () const override { return 10.0; }
    int getNumPrograms () override { return 1; }
    int getCurrentProgram () override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    juce::AudioProcessorParameter* getBypassParameter () const override { return param (mfr::g::master (mfr::g::mBypass)); }
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- patch editing (control threads only)
    HostParam* param (int index) const { return hostParams[(size_t)index]; }
    mfr::Patch snapshot () const;                         // structure + current parameter values
    void edit (const std::function<void (mfr::Patch&)>&); // undoable
    void load (const mfr::Patch&, bool undoable, bool notifyHost = true);
    void pushUndo ();
    bool undo ();
    bool redo ();
    bool canUndo () const { return ! undoStack.empty(); }
    bool canRedo () const { return ! redoStack.empty(); }
    int revision () const { return rev.load(); } // bumps whenever the structure changes
    void randomise (mfr::RandomOptions);
    void beginLearn (int index) { learn.store (index); }
    int learning () const { return learn.load(); }
    void clearLearn (int index);

    mfr::Engine engine;
    PresetManager presets;
    std::atomic<int> uiWidth{1200}, uiHeight{800}, uiScale{100}, cableView{0};

private:
    void timerCallback () override;
    bool step (std::vector<std::string>& from, std::vector<std::string>& to);
    std::vector<HostParam*> hostParams;
    juce::CriticalSection lock;
    mfr::Patch structure; // never touched by the audio thread
    std::vector<std::string> undoStack, redoStack;
    std::atomic<int> rev{0};
    std::array<std::atomic<int>, 128> ccIn;
    std::atomic<int> learn{-1};
    juce::AudioBuffer<float> scratch;
    double samplesSeen = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};
