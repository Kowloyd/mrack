#include "Widgets.h"
namespace ui
{
using namespace juce;
Font font (float s, bool b)
{
    return Font (FontOptions (s, b ? Font::bold : Font::plain));
}
Look::Look()
{
    setColour (PopupMenu::backgroundColourId, panelHi);
    setColour (PopupMenu::textColourId, text);
    setColour (PopupMenu::highlightedBackgroundColourId, petrol.withAlpha (0.35f));
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (PopupMenu::headerTextColourId, dim);
    setColour (TextEditor::backgroundColourId, bg);
    setColour (TextEditor::textColourId, text);
    setColour (TextEditor::outlineColourId, line);
    setColour (TextEditor::focusedOutlineColourId, petrol);
    setColour (TextEditor::highlightColourId, petrol.withAlpha (0.4f));
    setColour (CaretComponent::caretColourId, amber);
    setColour (AlertWindow::backgroundColourId, panelHi);
    setColour (AlertWindow::textColourId, text);
    setColour (AlertWindow::outlineColourId, line);
    setColour (juce::TextButton::buttonColourId, panel);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (ListBox::backgroundColourId, Colours::transparentBlack);
    setColour (TooltipWindow::backgroundColourId, panelHi);
    setColour (TooltipWindow::textColourId, text);
    setColour (TooltipWindow::outlineColourId, line);
    setColour (ResizableWindow::backgroundColourId, bg);
}
void Look::drawPopupMenuBackgroundWithOptions (Graphics& g, int w, int h, const PopupMenu::Options&)
{
    g.fillAll (panelHi);
    g.setColour (line);
    g.drawRect (0, 0, w, h);
}
void Look::drawCallOutBoxBackground (CallOutBox&, Graphics& g, const Path& p, Image&)
{
    g.setColour (panelHi);
    g.fillPath (p);
    g.setColour (track);
    g.strokePath (p, PathStrokeType (1));
}
void Look::drawScrollbar (Graphics& g, ScrollBar&, int x, int y, int w, int h, bool vert, int start, int size, bool over, bool)
{
    g.setColour (track.withAlpha (over ? 1.0f : 0.7f));
    auto r = vert ? Rectangle<int> (x + w / 2 - 2, start, 4, size) : Rectangle<int> (start, y + h / 2 - 2, size, 4);
    g.fillRoundedRectangle (r.toFloat(), 2);
}

void TextButton::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool over = isMouseOver() && isEnabled();
    if (framed)
    {
        g.setColour (lit ? litColour.withAlpha (0.18f) : (over ? panelHi : panel));
        g.fillRoundedRectangle (r, 3);
        g.setColour (lit ? litColour.withAlpha (0.8f) : line);
        g.drawRoundedRectangle (r, 3, 1);
    }
    g.setColour ((lit ? litColour : (over ? Colours::white : text)).withMultipliedAlpha (isEnabled() ? 1.0f : 0.35f));
    g.setFont (font (12.5f, lit));
    g.drawText (label, getLocalBounds().reduced (6, 0), just, true);
}

static void arc (Graphics& g, Point<float> c, float r, float a, float b, Colour col, float w)
{
    Path p;
    p.addCentredArc (c.x, c.y, r, r, 0, jmin (a, b), jmax (a, b), true);
    g.setColour (col);
    g.strokePath (p, PathStrokeType (w));
}
void Dial::tick()
{
    if (const float v = get ? get() : 0; std::abs (v - shown) > 1.0e-5f)
        repaint();
}
void Dial::paint (Graphics& g)
{
    auto r = getLocalBounds();
    const float v = shown = get ? get() : 0;
    const bool active = isMouseOverOrDragging() && isEnabled();
    if (! isEnabled())
        g.setOpacity (0.4f);
    const float k = isEnabled() ? 1.0f : 0.4f;
    auto lab = r.removeFromBottom (15);
    const auto glow = learnGlow ? amber : petrol;
    if (dropTarget || learnGlow)
    {
        g.setColour (glow.withAlpha (0.18f));
        g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1), 4);
        g.setColour (glow);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1), 4, 1);
    }
    if (lockMark)
    {
        g.setColour (amber);
        g.fillEllipse ((float)getWidth() - 9, 3, 4, 4);
    }
    if (style == Style::Choice)
    {
        auto b = r.toFloat().withSizeKeepingCentre ((float)jmin (r.getWidth() - 6, 74), 22);
        g.setColour (active ? panelHi : bg);
        g.fillRoundedRectangle (b, 3);
        g.setColour (active ? petrol : line);
        g.drawRoundedRectangle (b, 3, 1);
        g.setColour (text.withMultipliedAlpha (k));
        g.setFont (font (11.5f));
        g.drawFittedText (toText ? toText (v) : "", b.toNearestInt().reduced (2, 0), Justification::centred, 1, 0.75f);
        g.setColour (dim.withMultipliedAlpha (k));
        g.setFont (font (11));
        g.drawText (label, lab, Justification::centred, false);
        return;
    }
    if (style == Style::Bar)
    {
        auto b = r.toFloat().withSizeKeepingCentre (5, (float)r.getHeight() - 8);
        g.setColour (track);
        g.fillRoundedRectangle (b, 2.5f);
        const float y = b.getBottom() - v * b.getHeight();
        g.setColour ((active ? Colours::white : text).withMultipliedAlpha (k));
        g.fillRoundedRectangle (b.withTop (y), 2.5f);
        g.fillRoundedRectangle (b.getCentreX() - 8, y - 2.5f, 16, 5, 2);
        if (modHi > modLo)
        {
            const auto at = [&] (float x) { return b.getBottom() - jlimit (0.0f, 1.0f, x) * b.getHeight(); };
            g.setColour (petrol);
            g.fillRect (b.getCentreX() + 7, at (v + modHi), 2.0f, at (v + modLo) - at (v + modHi));
        }
    }
    else
    {
        const auto c = r.toFloat().getCentre().translated (0, 1);
        const float R = (float)jmin (r.getWidth(), r.getHeight()) * 0.5f - 3, a0 = -2.4f, a1 = 2.4f, a = a0 + (a1 - a0) * v;
        arc (g, c, R, a0, a1, track.withMultipliedAlpha (k), 2.4f);
        arc (g, c, R, bipolar ? 0.0f : a0, a, (active ? Colours::white : text).withMultipliedAlpha (k), 2.4f);
        if (modHi > modLo)
            arc (g, c, R + 3, a0 + (a1 - a0) * jlimit (0.0f, 1.0f, v + modLo), a0 + (a1 - a0) * jlimit (0.0f, 1.0f, v + modHi),
                 petrol, 2);
        g.setColour (panelHi.brighter (active ? 0.16f : 0.06f));
        g.fillEllipse (Rectangle<float> (2 * R - 8, 2 * R - 8).withCentre (c));
        g.setColour (text.withMultipliedAlpha (k));
        g.drawLine ({c.getPointOnCircumference (R * 0.25f, a), c.getPointOnCircumference (R - 6, a)}, 2);
    }
    g.setColour ((active ? amber : dim).withMultipliedAlpha (k));
    g.setFont (font (11));
    g.drawFittedText (active && toText ? toText (v) : label, lab, Justification::centred, 1, 0.7f);
}
void Dial::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        if (context)
            context();
        return;
    }
    if (style == Style::Choice)
    {
        const int n = choices.size(), cur = roundToInt (get() * (float)(n - 1));
        auto pick = [this, n] (int i)
        {
            if (begin)
                begin();
            set (n > 1 ? (float)i / (float)(n - 1) : 0);
            if (end)
                end();
            repaint();
        };
        if (n <= 3)
        {
            pick ((cur + 1) % n);
            return;
        }
        PopupMenu m;
        for (int i = 0; i < n; ++i)
            m.addItem (i + 1, choices[i], true, i == cur);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withParentComponent (getTopLevelComponent()),
                         [safe = SafePointer<Dial> (this), pick] (int i)
                         {
                             if (safe != nullptr && i > 0)
                                 pick (i - 1);
                         });
        return;
    }
    startV = get();
    dragging = true;
    if (begin)
        begin();
    e.source.enableUnboundedMouseMovement (true);
    repaint();
}
void Dial::mouseDrag (const MouseEvent& e)
{
    if (! dragging)
        return;
    const float range = e.mods.isShiftDown() ? 1400.0f : (style == Style::Bar ? jmax (60.0f, (float)getHeight() - 24) : 180.0f);
    set (jlimit (0.0f, 1.0f,
                 startV + (float)(e.getDistanceFromDragStartX() * (style == Style::Bar ? 0 : 1) - e.getDistanceFromDragStartY()) /
                              range));
    repaint();
}
void Dial::mouseUp (const MouseEvent&)
{
    if (dragging)
    {
        dragging = false;
        if (end)
            end();
        repaint();
    }
}
void Dial::mouseDoubleClick (const MouseEvent& e)
{
    if (style == Style::Choice || e.mods.isPopupMenu())
        return;
    if (begin)
        begin();
    set (def);
    if (end)
        end();
    startV = def;
    repaint();
}
void Dial::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (style == Style::Choice || ! e.mods.isAnyModifierKeyDown())
    {
        Component::mouseWheelMove (e, w);
        return;
    } // plain wheel scrolls the rack
    if (begin)
        begin();
    set (jlimit (0.0f, 1.0f, get() + w.deltaY * (e.mods.isShiftDown() ? 0.02f : 0.1f)));
    if (end)
        end();
    repaint();
}
void Dial::typeValue()
{
    askText (label, toText (get()), *getTopLevelComponent(),
             [safe = SafePointer<Dial> (this)] (String s)
             {
                 if (safe != nullptr && safe->fromText)
                 {
                     if (safe->begin)
                         safe->begin();
                     safe->set (safe->fromText (s));
                     if (safe->end)
                         safe->end();
                     safe->repaint();
                 }
             });
}

ParamDial::ParamDial (Processor& p, int i, Style s, String shortName)
    : Dial (shortName.isNotEmpty() ? shortName : String (mfr::params()[(size_t)i].def.label), s), index (i), proc (p)
{
    auto* hp = p.param (i);
    def = hp->info.defNorm();
    bipolar = hp->info.def.min < 0 && std::abs (hp->info.def.min) >= hp->info.def.max * 0.5f && hp->info.def.min > -40;
    if (hp->info.def.min <= -99)
        bipolar = true;
    for (auto& c : hp->info.choices)
        choices.add (c);
    get = [hp] { return hp->getValue(); };
    set = [hp] (float v)
    {
        if (v != hp->getValue())
            hp->setValueNotifyingHost (v);
    };
    toText = [hp] (float v) { return hp->getText (v, 32); };
    fromText = [hp] (const String& t) { return hp->getValueForText (t); };
    begin = [hp, &p]
    {
        p.pushUndo();
        hp->beginChangeGesture();
    };
    end = [hp] { hp->endChangeGesture(); };
    setTooltip (hp->info.name + (hp->info.modulatable ? "  -  drop a CV cable here to modulate" : ""));
    context = [this]
    {
        SafePointer<ParamDial> safe (this); // made here, not in the capture below: MSVC resolves "this" wrongly there
        PopupMenu m;
        const auto patch = proc.snapshot();
        int cc = -1;
        for (int c = 0; c < 128; ++c)
            if (patch.midiCc[(size_t)c] == index)
                cc = c;
        bool mod = false;
        for (auto& c : patch.cv)
            mod |= c.dst == index;
        m.addSectionHeader (mfr::params()[(size_t)index].name);
        if (style != Style::Choice)
            m.addItem (1, "Type value...");
        m.addItem (2, "Reset to default");
        m.addSeparator();
        m.addItem (3, proc.learning() == index ? "Cancel MIDI Learn" : "MIDI Learn");
        if (cc >= 0)
            m.addItem (4, "Remove MIDI CC " + String (cc));
        if (mod)
            m.addItem (5, "Disconnect all CV");
        m.addSeparator();
        m.addItem (6, "Lock against Randomize", true, std::count (patch.locks.begin(), patch.locks.end(), index) > 0);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withParentComponent (getTopLevelComponent()),
                         [safe] (int r)
                         {
                             if (safe == nullptr)
                                 return;
                             auto& d = *safe;
                             const int idx = d.index;
                             if (r == 1)
                                 d.typeValue();
                             if (r == 2)
                             {
                                 d.begin();
                                 d.set (d.def);
                                 d.end();
                             }
                             if (r == 3)
                                 d.proc.beginLearn (d.proc.learning() == idx ? -1 : idx);
                             if (r == 4)
                                 d.proc.clearLearn (idx);
                             if (r == 6)
                                 d.proc.edit (
                                     [idx] (mfr::Patch& q)
                                     {
                                         auto at = std::find (q.locks.begin(), q.locks.end(), idx);
                                         if (at == q.locks.end())
                                             q.locks.push_back (idx);
                                         else
                                             q.locks.erase (at);
                                     });
                             if (r == 5)
                                 d.proc.edit (
                                     [idx] (mfr::Patch& q) {
                                         q.cv.erase (std::remove_if (q.cv.begin(), q.cv.end(),
                                                                     [idx] (const mfr::CvCable& c) { return c.dst == idx; }),
                                                     q.cv.end());
                                     });
                         });
    };
}
void Meter::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const float w = (r.getWidth() - 2) * 0.5f;
    for (int i = 0; i < 2; ++i)
    {
        auto b = Rectangle<float> (r.getX() + (float)i * (w + 2), r.getY(), w, r.getHeight());
        g.setColour (bg);
        g.fillRect (b);
        const float db = Decibels::gainToDecibels ((i ? this->b.load() : this->a.load()), -60.0f),
                    t = jlimit (0.0f, 1.0f, (db + 60) / 63);
        g.setColour (db > -0.5f ? red : (db > -9 ? amber : petrol));
        g.fillRect (b.withTop (b.getBottom() - t * b.getHeight()));
    }
}
void Jack::paint (Graphics& g)
{
    const auto c = centre();
    const auto col = kind == Kind::CvOut ? petrol : audio;
    const bool over = isMouseOver() || dropTarget;
    if (dropTarget)
    {
        g.setColour (col.withAlpha (0.25f));
        g.fillEllipse (Rectangle<float> (20, 20).withCentre (c));
    }
    g.setColour (bg);
    g.fillEllipse (Rectangle<float> (15, 15).withCentre (c));
    g.setColour (col.withAlpha (over || used ? 1.0f : 0.55f));
    g.drawEllipse (Rectangle<float> (14, 14).withCentre (c), over ? 2.4f : 1.7f);
    const float l = jlimit (0.0f, 1.0f, std::abs (level));
    if (l > 0.003f)
    {
        g.setColour (col.withAlpha (0.25f + 0.75f * l));
        g.fillEllipse (Rectangle<float> (6, 6).withCentre (c));
    }
    g.setColour (over ? Colours::white : dim);
    g.setFont (font (10.5f));
    g.drawFittedText (label, getLocalBounds().withTop (20), Justification::centredTop, 1, 0.75f);
}
void askText (const String& title, const String& initial, Component& parent, std::function<void (String)> f)
{
    auto* w = new AlertWindow (title, {}, MessageBoxIconType::NoIcon, &parent);
    w->addTextEditor ("t", initial);
    w->addButton ("OK", 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    w->setLookAndFeel (&parent.getLookAndFeel());
    w->enterModalState (true,
                        ModalCallbackFunction::create (
                            [w, f] (int r)
                            {
                                const auto s = w->getTextEditorContents ("t");
                                w->setLookAndFeel (nullptr);
                                if (r == 1)
                                    f (s);
                            }),
                        true);
}
void showError (const String& s, Component& parent)
{
    AlertWindow::showAsync (
        MessageBoxOptions().withTitle ("MF Modular Rack").withMessage (s).withButton ("OK", 1).withAssociatedComponent (&parent),
        nullptr);
}
} // namespace ui
