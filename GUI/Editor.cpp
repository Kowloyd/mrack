#include "Editor.h"
namespace ui
{
using namespace juce;
using mfr::Patch;
float RandomPanel::intensity = 0.5f;
bool RandomPanel::useMod = true, RandomPanel::useSeq = true, RandomPanel::useFb = true;
RandomPanel::RandomPanel (Processor& p) : proc (p)
{
    amount.def = 0.5f;
    amount.get = [] { return intensity; };
    amount.set = [] (float v) { intensity = v; };
    amount.toText = [] (float v) { return String (roundToInt (v * 100)) + " %"; };
    auto go = [this] (mfr::RandomMode m)
    {
        mfr::RandomOptions o;
        o.mode = m;
        o.intensity = intensity;
        o.modulation = useMod;
        o.sequencer = useSeq;
        o.feedback = useFb;
        proc.randomise (o);
    };
    params.onClick = [go] { go (mfr::RandomMode::Params); };
    routing.onClick = [go] { go (mfr::RandomMode::Routing); };
    full.onClick = [go] { go (mfr::RandomMode::Full); };
    undo.onClick = [this] { proc.undo(); };
    auto toggle = [] (TextButton& b, bool& v)
    {
        b.litColour = petrol;
        b.setLit (v);
        b.onClick = [&b, &v]
        {
            v = ! v;
            b.setLit (v);
        };
    };
    toggle (mod, useMod);
    toggle (seq, useSeq);
    toggle (fb, useFb);
    mod.setTooltip ("Include CV cables and LFOs");
    seq.setTooltip ("Include the sequencer");
    fb.setTooltip ("Allow feedback loops");
    for (Component* c : std::initializer_list<Component*>{&amount, &params, &routing, &full, &undo, &mod, &seq, &fb})
        addAndMakeVisible (c);
    setSize (330, 118);
}
void RandomPanel::resized()
{
    auto r = getLocalBounds().reduced (8);
    amount.setBounds (r.removeFromLeft (66).withHeight (70));
    r.removeFromLeft (8);
    auto a = r.removeFromTop (28);
    params.setBounds (a.removeFromLeft (118));
    a.removeFromLeft (6);
    routing.setBounds (a);
    r.removeFromTop (6);
    auto b = r.removeFromTop (28);
    full.setBounds (b.removeFromLeft (118));
    b.removeFromLeft (6);
    undo.setBounds (b);
    r.removeFromTop (10);
    auto c = r.removeFromTop (24);
    mod.setBounds (c.removeFromLeft (48));
    c.removeFromLeft (6);
    seq.setBounds (c.removeFromLeft (90));
    c.removeFromLeft (6);
    fb.setBounds (c);
}

Main::Main (Processor& p)
    : dock (p), cables (p, *this), browser (p), proc (p), rack (p, *this), strip (p, *this),
      meter (p.engine.masterOut[0], p.engine.masterOut[1])
{
    addAndMakeVisible (view);
    view.setViewedComponent (&rack, false);
    view.setScrollBarsShown (true, false);
    view.setScrollBarThickness (10);
    view.moved = [this] { cables.repaint(); };
    addAndMakeVisible (strip);
    addAndMakeVisible (dock);
    addAndMakeVisible (cables);
    addChildComponent (browser);
    for (auto* b : {&prev, &next, &name, &save, &random, &undo, &redo, &cab, &zoom, &kill, &bypass})
        addAndMakeVisible (b);
    addAndMakeVisible (meter);
    prev.onClick = [this] { browser.stepPreset (-1); };
    next.onClick = [this] { browser.stepPreset (1); };
    name.onClick = [this] { showBrowser (! browser.isVisible()); };
    name.setTooltip ("Open the preset browser");
    save.onClick = [this] { browser.savePrompt(); };
    undo.onClick = [this] { proc.undo(); };
    redo.onClick = [this] { proc.redo(); };
    random.onClick = [this]
    {
        auto* top = getTopLevelComponent();
        CallOutBox::launchAsynchronously (std::make_unique<RandomPanel> (proc),
                                          top->getLocalArea (&random, random.getLocalBounds()), top);
    };
    cab.setTooltip ("Cables: full, dimmed, hidden");
    cab.onClick = [this]
    {
        proc.cableView = (proc.cableView + 1) % 3;
        cables.view = proc.cableView;
        cables.repaint();
    };
    cables.view = proc.cableView;
    zoom.onClick = [this]
    {
        PopupMenu m;
        for (int z : {75, 100, 125, 150})
            m.addItem (z, String (z) + " %", true, z == proc.uiScale);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&zoom).withParentComponent (getTopLevelComponent()),
                         [this] (int z)
                         {
                             if (z > 0 && onScale)
                                 onScale (z);
                         });
    };
    auto flip = [this] (int idx)
    {
        auto* h = proc.param (idx);
        h->beginChangeGesture();
        h->setValueNotifyingHost (h->getValue() > 0.5f ? 0.0f : 1.0f);
        h->endChangeGesture();
    };
    kill.litColour = red;
    kill.setTooltip ("Mute all feedback cables. The dot shows feedback activity.");
    kill.onClick = [flip] { flip (mfr::g::fb (mfr::g::fKill)); };
    bypass.onClick = [flip] { flip (mfr::g::master (mfr::g::mBypass)); };
    browser.onClose = [this] { showBrowser (false); };
    dock.onToggle = [this]
    {
        resized();
        cables.repaint();
    };
    setWantsKeyboardFocus (true);
    refresh();
    startTimerHz (30);
}
Main::~Main()
{
    stopTimer();
}
void Main::showBrowser (bool b)
{
    if (b)
        browser.refresh();
    browser.setVisible (b);
    name.setLit (b);
    if (b)
        browser.toFront (true);
}
void Main::refresh()
{
    seen = proc.revision();
    const auto p = proc.snapshot();
    rack.rebuild (p);
    rack.layout (view.getMaximumVisibleWidth(), view.getMaximumVisibleHeight());
    dock.rebuild (p);
    cables.collect (p);
    name.setLabel (String (CharPointer_UTF8 (p.name.c_str())));
    undo.setEnabled (proc.canUndo());
    redo.setEnabled (proc.canRedo());
    undo.repaint();
    redo.repaint();
    if (from != nullptr)
        cables.setDrag (from, cables.getLocalPoint (nullptr, Desktop::getMousePosition().toFloat()), lifted);
}
void Main::timerCallback()
{
    if (seen != proc.revision())
        refresh();
    if (undo.isEnabled() != proc.canUndo() || redo.isEnabled() != proc.canRedo())
    {
        undo.setEnabled (proc.canUndo());
        redo.setEnabled (proc.canRedo());
        undo.repaint();
        redo.repaint();
    }
    if (! browser.isVisible())
        rack.tick();
    strip.tick();
    dock.tick();
    meter.repaint();
    kill.setLit (proc.param (mfr::g::fb (mfr::g::fKill))->getValue() > 0.5f);
    bypass.setLit (proc.param (mfr::g::master (mfr::g::mBypass))->getValue() > 0.5f);
    zoom.setLabel (String (proc.uiScale.load()) + "%");
    repaint (kill.getX() - 14, 0, 14, 44);
}
void Main::paint (Graphics& g)
{
    g.fillAll (bg);
    g.setColour (rail);
    g.fillRect (0, 0, getWidth(), 44);
    g.setColour (line);
    g.fillRect (0, 43, getWidth(), 1);
    g.setColour (text);
    g.setFont (font (14, true));
    g.drawText ("MF MODULAR RACK", 14, 0, 150, 44, Justification::centredLeft);
    const float a = jlimit (0.0f, 1.0f, proc.engine.fbActivity.load() * 3);
    g.setColour (a > 0.01f ? amber.withAlpha (0.3f + 0.7f * a) : track);
    g.fillEllipse (Rectangle<float> (7, 7).withCentre ({(float)kill.getX() - 8, 22}));
}
void Main::resized()
{
    auto r = getLocalBounds();
    auto t = r.removeFromTop (44).reduced (12, 9);
    t.removeFromLeft (152);
    prev.setBounds (t.removeFromLeft (26));
    t.removeFromLeft (4);
    name.setBounds (t.removeFromLeft (jlimit (130, 240, getWidth() / 5)));
    t.removeFromLeft (4);
    next.setBounds (t.removeFromLeft (26));
    t.removeFromLeft (4);
    save.setBounds (t.removeFromLeft (52));
    t.removeFromLeft (18);
    random.setBounds (t.removeFromLeft (78));
    t.removeFromLeft (6);
    undo.setBounds (t.removeFromLeft (52));
    t.removeFromLeft (4);
    redo.setBounds (t.removeFromLeft (52));
    meter.setBounds (t.removeFromRight (16));
    t.removeFromRight (8);
    bypass.setBounds (t.removeFromRight (66));
    t.removeFromRight (6);
    kill.setBounds (t.removeFromRight (66));
    t.removeFromRight (20);
    zoom.setBounds (t.removeFromRight (52));
    t.removeFromRight (6);
    cab.setBounds (t.removeFromRight (66));
    dock.setBounds (r.removeFromBottom (dock.open ? Dock::kOpenH : Dock::kClosedH));
    strip.setBounds (r.removeFromBottom (58));
    view.setBounds (r);
    browser.setBounds (getLocalBounds().withTrimmedTop (44));
    rack.layout (view.getMaximumVisibleWidth(), view.getMaximumVisibleHeight());
    cables.setBounds (getLocalBounds());
    cables.area = getLocalBounds().withTrimmedTop (44);
    cables.repaint();
}
bool Main::keyPressed (const KeyPress& k)
{
    if (k == KeyPress ('z', ModifierKeys::commandModifier, 0))
    {
        proc.undo();
        return true;
    }
    if (k == KeyPress ('z', ModifierKeys::commandModifier | ModifierKeys::shiftModifier, 0) ||
        k == KeyPress ('y', ModifierKeys::commandModifier, 0))
    {
        proc.redo();
        return true;
    }
    return false;
}

// ---- patching
void Main::target (Point<float> s, Jack*& j, ParamDial*& d)
{
    j = nullptr;
    d = nullptr;
    cables.setVisible (false);
    auto* c = getComponentAt (getLocalPoint (nullptr, s).toInt());
    cables.setVisible (true);
    for (; c != nullptr && c != this; c = c->getParentComponent())
    {
        if ((j = dynamic_cast<Jack*> (c)))
            return;
        if ((d = dynamic_cast<ParamDial*> (c)))
            return;
    }
}
bool Main::accepts (const Jack& f, Jack* j, ParamDial* d) const
{
    if (d != nullptr)
        return f.kind != Jack::Kind::AudioIn && mfr::params()[(size_t)d->index].modulatable;
    if (j == nullptr)
        return false;
    if (f.kind == Jack::Kind::AudioOut)
        return j->kind == Jack::Kind::AudioIn;
    if (f.kind == Jack::Kind::AudioIn)
        return j->kind == Jack::Kind::AudioOut;
    return false;
}
void Main::highlight (Jack* j, ParamDial* d)
{
    if (hotJack != nullptr && hotJack != j)
    {
        hotJack->dropTarget = false;
        hotJack->repaint();
    }
    if (hotDial != nullptr && hotDial != d)
    {
        hotDial->dropTarget = false;
        hotDial->repaint();
    }
    hotJack = j;
    hotDial = d;
    if (j)
    {
        j->dropTarget = true;
        j->repaint();
    }
    if (d)
    {
        d->dropTarget = true;
        d->repaint();
    }
}
void Main::cableStart (Jack& j, Point<float> s)
{
    lifted = {};
    from = &j;
    if (j.kind == Jack::Kind::AudioIn)
    {
        const auto p = proc.snapshot();
        for (auto& c : p.audio)
            if (c.dst == j.id && cables.outs.count (c.src))
            {
                lifted = {false, c.src, c.dst};
                from = cables.outs[c.src];
            }
    } // pick up the newest cable in this input
    cables.setDrag (from, cables.getLocalPoint (nullptr, s), lifted);
}
void Main::cableMove (Point<float> s)
{
    if (from == nullptr)
        return;
    Jack* j;
    ParamDial* d;
    target (s, j, d);
    if (! accepts (*from, j, d))
    {
        j = nullptr;
        d = nullptr;
    }
    highlight (j, d);
    cables.setDrag (from, cables.getLocalPoint (nullptr, s), lifted);
}
void Main::cableEnd (Point<float> s)
{
    if (from == nullptr)
        return;
    auto& f = *from;
    Jack* j;
    ParamDial* d;
    target (s, j, d);
    const bool ok = accepts (f, j, d);
    highlight (nullptr, nullptr);
    const auto lift = lifted;
    from = nullptr;
    lifted = {};
    cables.setDrag (nullptr, {}, {});
    if (lift.src >= 0 && j != nullptr && j->kind == Jack::Kind::AudioIn && j->id == lift.dst)
        return; // dropped back where it was
    if (! ok && lift.src < 0)
        return;
    proc.edit (
        [&] (Patch& p)
        {
            mfr::AudioCable old;
            bool had = false;
            if (lift.src >= 0)
                for (size_t i = 0; i < p.audio.size(); ++i)
                    if (p.audio[i].src == lift.src && p.audio[i].dst == lift.dst)
                    {
                        old = p.audio[i];
                        had = true;
                        p.audio.erase (p.audio.begin() + (long)i);
                        break;
                    }
            if (! ok)
                return;
            if (d != nullptr)
            {
                const int src =
                    f.kind == Jack::Kind::CvOut ? f.id : (f.id == mfr::kNodeIn ? (int)mfr::cvInput : mfr::cvModAudio + f.id);
                p.connectCv (src, d->index, 0.3f);
            }
            else
            {
                const int a = f.kind == Jack::Kind::AudioOut ? f.id : j->id, b = f.kind == Jack::Kind::AudioOut ? j->id : f.id;
                if (p.connect (a, b, had ? old.gain : 1.0f) && had)
                {
                    p.audio.back().delayMs = old.delayMs;
                    p.audio.back().on = old.on;
                }
            }
        });
}
} // namespace ui

Editor::Editor (Processor& p) : AudioProcessorEditor (p), proc (p), main (p)
{
    setLookAndFeel (&look);
    addAndMakeVisible (main);
    main.onScale = [this] (int z) { setScale (z); };
    const float s = (float)p.uiScale.load() / 100.0f;
    const int w = p.uiWidth, h = p.uiHeight;
    setResizable (true, true);
    setResizeLimits (juce::roundToInt (900 * s), juce::roundToInt (600 * s), 4000, 3000);
    setSize (juce::roundToInt ((float)w * s), juce::roundToInt ((float)h * s));
    ready = true;
    resized();
}
Editor::~Editor()
{
    setLookAndFeel (nullptr);
}
void Editor::resized()
{
    if (! ready)
        return;
    const float s = (float)proc.uiScale.load() / 100.0f;
    const int w = juce::roundToInt ((float)getWidth() / s), h = juce::roundToInt ((float)getHeight() / s);
    main.setTransform (juce::AffineTransform::scale (s));
    main.setBounds (0, 0, w, h);
    proc.uiWidth = w;
    proc.uiHeight = h;
}
void Editor::setScale (int z)
{
    const int w = proc.uiWidth, h = proc.uiHeight;
    proc.uiScale = z;
    const float s = (float)z / 100.0f;
    ready = false;
    setResizeLimits (juce::roundToInt (900 * s), juce::roundToInt (600 * s), 4000, 3000);
    setSize (juce::roundToInt ((float)w * s), juce::roundToInt ((float)h * s));
    ready = true;
    resized();
}
