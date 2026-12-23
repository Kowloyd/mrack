#pragma once
#include "Browser.h"
#include "Dock.h"
namespace ui
{
class RandomPanel final : public juce::Component
{
public:
    explicit RandomPanel (Processor&);
    void resized () override;

private:
    Processor& proc;
    Dial amount{"Intensity", Dial::Style::Knob};
    TextButton params{"PARAMETERS"}, routing{"ROUTING"}, full{"FULL RANDOM"}, undo{"UNDO LAST"}, mod{"CV"}, seq{"SEQUENCER"},
        fb{"FEEDBACK"};
    static float intensity;
    static bool useMod, useSeq, useFb;
};
class Main final : public juce::Component, public PatchHost, private juce::Timer
{
public:
    explicit Main (Processor&);
    ~Main() override;
    void paint (juce::Graphics&) override;
    void resized () override;
    bool keyPressed (const juce::KeyPress&) override;
    void cableStart (Jack&, juce::Point<float>) override;
    void cableMove (juce::Point<float>) override;
    void cableEnd (juce::Point<float>) override;
    juce::Component& popupParent () override { return *getTopLevelComponent(); }
    void refresh ();
    void showBrowser (bool);
    Dock dock;
    std::function<void (int)> onScale;
    CableLayer cables;
    Browser browser;

private:
    void timerCallback () override;
    void target (juce::Point<float> screen, Jack*&, ParamDial*&);
    void highlight (Jack*, ParamDial*);
    bool accepts (const Jack& from, Jack*, ParamDial*) const;
    struct View final : juce::Viewport
    {
        std::function<void()> moved;
        void visibleAreaChanged (const juce::Rectangle<int>&) override
        {
            if (moved)
                moved();
        }
    };
    Processor& proc;
    RackView rack;
    View view;
    Strip strip;
    int seen = -1;
    juce::Component::SafePointer<Jack> from;
    CableKey lifted;
    juce::Component::SafePointer<Jack> hotJack;
    juce::Component::SafePointer<ParamDial> hotDial;
    TextButton prev{"<"}, next{">"}, name{""}, save{"SAVE"}, random{"RANDOM"}, undo{"UNDO"}, redo{"REDO"}, cab{"CABLES"},
        zoom{"100%"}, kill{"KILL FB"}, bypass{"BYPASS"};
    Meter meter;
    juce::TooltipWindow tips{this, 900};
};
} // namespace ui
class Editor final : public juce::AudioProcessorEditor
{
public:
    explicit Editor (Processor&);
    ~Editor() override;
    void resized () override;
    void paint (juce::Graphics& g) override { g.fillAll (ui::bg); }
    ui::Main& content () { return main; }

private:
    void setScale (int percent);
    ui::Look look;
    Processor& proc;
    ui::Main main;
    bool ready = false;
};
