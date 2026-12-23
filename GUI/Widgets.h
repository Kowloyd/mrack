// Look, dials, jacks and small buttons. Three signal colours only: light grey = audio, petrol = CV, amber = feedback / active.
#pragma once
#include "../Plugin/Processor.h"
namespace ui
{
const juce::Colour bg{0xff0e1012}, rail{0xff131619}, panel{0xff1b1f23}, panelHi{0xff23282d}, line{0xff2d333a}, track{0xff373e46},
    text{0xffd3d7dc}, dim{0xff8a939d}, petrol{0xff3fa3b3}, amber{0xffe5a34b}, audio{0xffbfc5cc}, red{0xffd9584a};
juce::Font font (float size, bool bold = false);

struct Look final : juce::LookAndFeel_V4
{
    Look();
    juce::Font getPopupMenuFont () override { return font (14); }
    void drawPopupMenuBackgroundWithOptions (juce::Graphics&, int, int, const juce::PopupMenu::Options&) override;
    void drawCallOutBoxBackground (juce::CallOutBox&, juce::Graphics&, const juce::Path&, juce::Image&) override;
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int, int, int, int, bool, int, int, bool, bool) override;
};

struct TextButton final : juce::Component, juce::SettableTooltipClient // flat text button, optional lit state
{
    TextButton (juce::String t, std::function<void()> f = {}) : label (std::move (t)), onClick (std::move (f)) {}
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (isEnabled() && getLocalBounds().contains (e.getPosition()) && onClick)
            onClick();
    }
    void setLit (bool b)
    {
        if (lit != b)
        {
            lit = b;
            repaint();
        }
    }
    void setLabel (const juce::String& s)
    {
        if (label != s)
        {
            label = s;
            repaint();
        }
    }
    juce::String label;
    std::function<void()> onClick;
    bool lit = false, framed = true;
    juce::Colour litColour = amber;
    juce::Justification just = juce::Justification::centred;
};

// Rotary, vertical bar or choice pill, bound to anything through callbacks. Values are normalised.
class Dial : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum class Style
    {
        Knob,
        Bar,
        Choice
    };
    Dial (juce::String name, Style s) : label (std::move (name)), style (s) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void tick (); // repaints when the value changed elsewhere
    std::function<float()> get;
    std::function<void (float)> set;
    std::function<juce::String (float)> toText;
    std::function<void()> begin, end, context;
    juce::StringArray choices;
    float def = 0;
    bool bipolar = false;
    float modLo = 0, modHi = 0;
    bool dropTarget = false, learnGlow = false, lockMark = false;
    juce::String label;
    Style style;

private:
    void typeValue ();
    float startV = 0, shown = -1;
    bool dragging = false;
    friend class ParamDial;
    std::function<float (const juce::String&)> fromText;
};
class ParamDial final : public Dial // Dial bound to a host parameter
{
public:
    ParamDial (Processor&, int index, Dial::Style, juce::String shortName = {});
    static Dial::Style styleFor (int index) { return mfr::params()[(size_t)index].isChoice() ? Style::Choice : Style::Knob; }
    const int index;
    Processor& proc;
};

struct Meter final : juce::Component
{
    Meter (std::atomic<float>& l, std::atomic<float>& r) : a (l), b (r) {}
    void paint (juce::Graphics&) override;
    std::atomic<float>&a, &b;
};

// Everything the cables need to know, implemented by the main content component.
struct Jack;
struct PatchHost
{
    virtual ~PatchHost() = default;
    virtual void cableStart (Jack&, juce::Point<float> screen) = 0;
    virtual void cableMove (juce::Point<float> screen) = 0;
    virtual void cableEnd (juce::Point<float> screen) = 0;
    virtual juce::Component& popupParent () = 0;
};
struct Jack final : juce::Component, juce::SettableTooltipClient
{
    enum class Kind
    {
        AudioIn,
        AudioOut,
        CvOut
    };
    Jack (PatchHost& h, Kind k, int i, juce::String l) : host (h), kind (k), id (i), label (std::move (l))
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { host.cableStart (*this, e.source.getScreenPosition()); }
    void mouseDrag (const juce::MouseEvent& e) override { host.cableMove (e.source.getScreenPosition()); }
    void mouseUp (const juce::MouseEvent& e) override { host.cableEnd (e.source.getScreenPosition()); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    juce::Point<float> centre () const { return {(float)getWidth() * 0.5f, 10.0f}; }
    PatchHost& host;
    Kind kind;
    int id;
    juce::String label;
    float level = 0;
    bool used = false, dropTarget = false; // id = graph node or CV source
};
void askText (const juce::String& title, const juce::String& initial, juce::Component& parent,
              std::function<void (juce::String)>);
void showError (const juce::String&, juce::Component& parent);
} // namespace ui
