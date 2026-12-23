#include "Rack.h"
namespace ui
{
using namespace juce;
using mfr::Patch;
static int bandCount (int type)
{
    return type == mfr::tMurf ? 8 : 0;
}
int ModulePanel::widthFor (int type)
{
    const int b = bandCount (type), n = mfr::moduleDef (type).count - 1 - b;
    return (n + 2) / 3 * kCellW + b * 24 + 16;
}

ModulePanel::ModulePanel (Processor& p, PatchHost& h, int s)
    : slot (s), proc (p), host (h), in (h, Jack::Kind::AudioIn, s, "IN"), cv (h, Jack::Kind::CvOut, mfr::cvModCv + s, "CV"),
      out (h, Jack::Kind::AudioOut, s, "OUT")
{
    const int type = mfr::slotType (s);
    const auto& d = mfr::moduleDef (type);
    for (int i = 1; i < d.count; ++i)
    {
        const int idx = mfr::slotParam (s, i);
        dials.push_back (
            std::make_unique<ParamDial> (p, idx, i <= bandCount (type) ? Dial::Style::Bar : ParamDial::styleFor (idx)));
        addAndMakeVisible (*dials.back());
    }
    for (auto* j : {&in, &cv, &out})
        addAndMakeVisible (j);
    static const char* const cvNames[mfr::kNumTypes]{"ENV", "LFO", "LFO", "LFO", "ENV", "ENV", "LFO", "LEVEL"};
    cv.label = cvNames[type];
    in.setTooltip ("Audio input. Drag a connected cable away to unplug it.");
    out.setTooltip ("Audio output. Drag to an input, or to a knob for audio-rate modulation.");
    cv.setTooltip ("Control output of this module. Drag to any knob.");
    addAndMakeVisible (power);
    addAndMakeVisible (more);
    power.framed = more.framed = false;
    power.setTooltip ("Module on / bypass");
    power.setAlpha (0); // drawn by the panel
    power.onClick = [this]
    {
        proc.pushUndo();
        auto* a = proc.param (mfr::slotParam (slot, 0));
        a->beginChangeGesture();
        a->setValueNotifyingHost (a->getValue() > 0.5f ? 0.0f : 1.0f);
        a->endChangeGesture();
        repaint();
    };
    more.onClick = [this] { menu(); };
    setSize (widthFor (type), kModuleH);
}
void ModulePanel::setInfo (const mfr::ModuleInst& m)
{
    const String n (CharPointer_UTF8 (m.name.c_str()));
    if (n != name || m.locked != locked)
    {
        name = n;
        locked = m.locked;
        repaint();
    }
}
void ModulePanel::resized()
{
    auto r = getLocalBounds();
    auto head = r.removeFromTop (kHeaderH);
    power.setBounds (head.removeFromLeft (24));
    more.setBounds (head.removeFromRight (28));
    auto foot = r.removeFromBottom (kFooterH);
    const int w = 46;
    in.setBounds (foot.removeFromLeft (w));
    out.setBounds (foot.removeFromRight (w));
    cv.setBounds (foot.withSizeKeepingCentre (w, foot.getHeight()));
    r.reduce (8, 0);
    const int bands = bandCount (mfr::slotType (slot));
    size_t i = 0;
    for (; i < (size_t)bands; ++i)
        dials[i]->setBounds (r.removeFromLeft (24).withTrimmedTop (2));
    const int n = (int)dials.size() - bands, cols = (n + 2) / 3;
    for (int k = 0; k < n; ++k)
        dials[i + (size_t)k]->setBounds (r.getX() + k % cols * kCellW, r.getY() + k / cols * kCellH + 1, kCellW, kCellH - 1);
}
void ModulePanel::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.5f);
    const auto& d = mfr::moduleDef (mfr::slotType (slot));
    g.setColour (panel);
    g.fillRoundedRectangle (r, 4);
    g.setColour (moving ? amber : line);
    g.drawRoundedRectangle (r, 4, 1);
    g.setColour (line);
    g.fillRect (r.getX(), (float)kHeaderH, r.getWidth(), 1.0f);
    const auto led = Rectangle<float> (8, 8).withCentre ({14, 13});
    g.setColour (onShown ? amber.withAlpha (0.45f + 0.55f * jmin (1.0f, lvl * 2)) : track);
    if (onShown)
        g.fillEllipse (led);
    else
        g.drawEllipse (led, 1.4f);
    auto t = Rectangle<int> (26, 0, getWidth() - 54, kHeaderH);
    const String code = String (d.code) + "-" + String (mfr::slotInstance (slot) + 1);
    g.setFont (font (11.5f));
    g.setColour (dim);
    const int cw = 38;
    g.drawText (code, t.removeFromLeft (cw), Justification::centredLeft);
    g.setColour (onShown ? text : dim);
    g.setFont (font (12.5f, true));
    g.drawText ((name.isEmpty() ? String (d.name) : name) + (locked ? "  [locked]" : ""), t, Justification::centredLeft, true);
}
void ModulePanel::tick()
{
    const bool on = proc.param (mfr::slotParam (slot, 0))->getValue() > 0.5f;
    const float l = proc.engine.slotLevel[slot].load();
    if (on != onShown || std::abs (l - lvl) > 0.02f)
    {
        onShown = on;
        lvl = l;
        for (auto& d : dials)
            d->setAlpha (on ? 1.0f : 0.45f);
        repaint (0, 0, getWidth(), kHeaderH);
    }
    for (auto& d : dials)
    {
        d->tick();
        const bool glow = proc.learning() == d->index;
        if (glow != d->learnGlow)
        {
            d->learnGlow = glow;
            d->repaint();
        }
    }
    auto lvlTo = [] (Jack& j, float v)
    {
        if (std::abs (j.level - v) > 0.02f)
        {
            j.level = v;
            j.repaint();
        }
    };
    lvlTo (out, l);
    lvlTo (cv, proc.engine.cvLevel[mfr::cvModCv + slot].load());
}
void ModulePanel::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        menu();
}
void ModulePanel::mouseDoubleClick (const MouseEvent& e)
{
    if (e.y < kHeaderH)
        rename();
}
void ModulePanel::mouseDrag (const MouseEvent& e)
{
    if (e.mods.isPopupMenu() || (! moving && (e.getMouseDownY() > kHeaderH || e.getDistanceFromDragStart() < 8)))
        return;
    if (! moving)
    {
        moving = true;
        repaint();
    }
    if (auto* r = dynamic_cast<RackView*> (getParentComponent()))
        r->showMove (r->indexAt (e.getEventRelativeTo (r).getPosition()));
}
void ModulePanel::mouseUp (const MouseEvent& e)
{
    if (! moving)
        return;
    moving = false;
    repaint();
    auto* r = dynamic_cast<RackView*> (getParentComponent());
    if (r == nullptr)
        return;
    const int to = r->indexAt (e.getEventRelativeTo (r).getPosition());
    r->showMove (-1);
    proc.edit (
        [this, to] (Patch& p)
        {
            const int from = p.find (slot);
            if (from < 0)
                return;
            auto m = p.modules[(size_t)from];
            p.modules.erase (p.modules.begin() + from);
            const int t = jlimit (0, (int)p.modules.size(), to > from ? to - 1 : to);
            p.modules.insert (p.modules.begin() + t, m);
        });
}
void ModulePanel::rename()
{
    askText ("Rename module", name.isEmpty() ? mfr::moduleDef (mfr::slotType (slot)).name : name, host.popupParent(),
             [&pr = proc, s = slot] (String t)
             {
                 pr.edit (
                     [&] (Patch& p)
                     {
                         const int i = p.find (s);
                         if (i >= 0)
                             p.modules[(size_t)i].name = t.trim().toStdString();
                     });
             });
}
void ModulePanel::menu()
{
    PopupMenu m;
    const bool room = proc.snapshot().freeSlot (mfr::slotType (slot)) >= 0;
    const bool clip = SystemClipboard::getTextFromClipboard().startsWith (
        "MFMODULE 1 " + String (mfr::moduleDef (mfr::slotType (slot)).key) + "\n");
    m.addItem (1, "Rename...");
    m.addItem (2, room ? "Duplicate" : "Duplicate (all instances in use)", room);
    m.addSeparator();
    m.addItem (3, "Copy settings");
    m.addItem (4, "Paste settings", clip);
    m.addItem (5, "Save settings to file...");
    m.addItem (6, "Load settings from file...");
    m.addItem (7, "Reset settings");
    m.addSeparator();
    m.addItem (8, "Lock against Randomize", true, locked);
    m.addSeparator();
    m.addItem (9, "Disconnect all cables");
    m.addItem (10, "Remove module");
    m.showMenuAsync (
        PopupMenu::Options().withTargetComponent (&more).withParentComponent (&host.popupParent()),
        [safe = SafePointer<ModulePanel> (this)] (int r)
        {
            if (safe == nullptr || r == 0)
                return;
            auto& P = safe->proc;
            const int s = safe->slot;
            if (r == 1)
                safe->rename();
            if (r == 2)
                P.edit ([s] (Patch& p) { p.duplicateModule (s); });
            if (r == 3)
                SystemClipboard::copyTextToClipboard (P.snapshot().serialiseModule (s));
            if (r == 4)
                P.edit ([s] (Patch& p) { p.applyModule (s, SystemClipboard::getTextFromClipboard().toStdString()); });
            if (r == 5 || r == 6)
            {
                auto fc = std::make_shared<FileChooser> (r == 5 ? "Save module settings" : "Load module settings",
                                                         P.presets.folder().getParentDirectory(), "*.mfmodule");
                fc->launchAsync (r == 5 ? FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting
                                        : FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                                 [fc, r, s, &P, safe] (const FileChooser& c)
                                 {
                                     const auto f = c.getResult();
                                     if (f == File() || safe == nullptr)
                                         return;
                                     if (r == 5)
                                         f.withFileExtension ("mfmodule").replaceWithText (P.snapshot().serialiseModule (s));
                                     else
                                     {
                                         bool ok = false;
                                         P.edit ([&] (Patch& p) { ok = p.applyModule (s, f.loadFileAsString().toStdString()); });
                                         if (! ok)
                                             showError ("This file is not for this module type.", *safe);
                                     }
                                 });
            }
            if (r == 7)
                P.edit ([s] (Patch& p) { p.resetSlot (s); });
            if (r == 8)
                P.edit (
                    [s] (Patch& p)
                    {
                        auto& m2 = p.modules[(size_t)p.find (s)];
                        m2.locked = ! m2.locked;
                    });
            if (r == 9)
                P.edit (
                    [s] (Patch& p)
                    {
                        p.audio.erase (std::remove_if (p.audio.begin(), p.audio.end(),
                                                       [s] (const mfr::AudioCable& c) { return c.src == s || c.dst == s; }),
                                       p.audio.end());
                        p.cv.erase (std::remove_if (p.cv.begin(), p.cv.end(),
                                                    [s] (const mfr::CvCable& c) {
                                                        return mfr::params()[(size_t)c.dst].slot == s ||
                                                               (c.src >= mfr::cvModCv &&
                                                                (c.src - mfr::cvModCv) % mfr::kNumSlots == s);
                                                    }),
                                    p.cv.end());
                    });
            if (r == 10)
                P.edit ([s] (Patch& p) { p.removeModule (s); });
        });
}

RackView::RackView (Processor& p, PatchHost& h) : proc (p), host (h)
{
    addAndMakeVisible (add);
    add.onClick = [this] { addMenu (add); };
    add.framed = false;
}
ModulePanel* RackView::find (int s) const
{
    for (auto& p : panels)
        if (p->slot == s)
            return p.get();
    return nullptr;
}
void RackView::rebuild (const Patch& p)
{
    std::vector<std::unique_ptr<ModulePanel>> next;
    for (auto& m : p.modules)
    {
        std::unique_ptr<ModulePanel> x;
        for (auto& o : panels)
            if (o && o->slot == m.slot)
                x = std::move (o);
        if (! x)
        {
            x = std::make_unique<ModulePanel> (proc, host, m.slot);
            addAndMakeVisible (*x);
        }
        x->setInfo (m);
        next.push_back (std::move (x));
    }
    panels = std::move (next);
}
void RackView::layout (int width, int minH)
{
    int x = 12, y = 8;
    rows = 1;
    auto place = [&] (Component& c, int w)
    {
        if (x > 12 && x + w > width - 12)
        {
            x = 12;
            y += kModuleH + 10;
            ++rows;
        }
        c.setBounds (x, y, w, kModuleH);
        x += w + 4;
    };
    for (auto& p : panels)
        place (*p, ModulePanel::widthFor (mfr::slotType (p->slot)));
    place (add, 150);
    setSize (width, jmax (minH, y + kModuleH + 10));
    repaint();
}
void RackView::paint (Graphics& g)
{
    g.fillAll (bg);
    for (int y = 8; y < getHeight(); y += kModuleH + 10)
    {
        g.setColour (rail);
        g.fillRect (0, y - 3, getWidth(), kModuleH + 6);
        g.setColour (line);
        g.fillRect (0, y - 4, getWidth(), 1);
        g.fillRect (0, y + kModuleH + 3, getWidth(), 1);
        g.setColour (track.withAlpha (0.5f));
        for (int x = 6; x < getWidth(); x += 40)
        {
            g.fillEllipse ((float)x, (float)y - 1, 3, 3);
            g.fillEllipse ((float)x, (float)(y + kModuleH - 2), 3, 3);
        }
    }
    auto r = add.getBounds().toFloat().reduced (4, 6);
    Path p, d;
    p.addRoundedRectangle (r, 5);
    const float dash[]{5, 5};
    PathStrokeType (1).createDashedStroke (d, p, dash, 2);
    g.setColour (track);
    g.fillPath (d);
    if (insertAt >= 0)
    {
        Rectangle<int> b = insertAt < (int)panels.size() ? panels[(size_t)insertAt]->getBounds() : add.getBounds();
        g.setColour (amber);
        g.fillRect (b.getX() - 4, b.getY(), 3, b.getHeight());
    }
}
void RackView::tick()
{
    for (auto& p : panels)
        p->tick();
}
int RackView::indexAt (Point<int> pt) const
{
    for (size_t i = 0; i < panels.size(); ++i)
    {
        auto b = panels[i]->getBounds();
        if (pt.y < b.getBottom() + 5 && pt.x < b.getCentreX())
            return (int)i;
        if (pt.y < b.getY() - 5)
            return (int)i;
    }
    return (int)panels.size();
}
void RackView::showMove (int i)
{
    if (insertAt != i)
    {
        insertAt = i;
        repaint();
    }
}
void RackView::addMenu (Component& target)
{
    PopupMenu m;
    const auto p = proc.snapshot();
    for (int t = 0; t < mfr::kNumTypes; ++t)
    {
        int used = 0;
        for (auto& x : p.modules)
            used += mfr::slotType (x.slot) == t;
        auto& d = mfr::moduleDef (t);
        m.addItem (t + 1, String (d.code) + "   " + d.name + "   (" + String (used) + "/" + String (mfr::kInstances) + ")",
                   used < mfr::kInstances);
    }
    m.addSeparator();
    m.addItem (100, "Clear rack");
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&target).withParentComponent (&host.popupParent()),
                     [&P = proc] (int r)
                     {
                         if (r == 100)
                             P.load (Patch::init(), true);
                         else if (r > 0)
                             P.edit ([r] (Patch& q) { q.addModule (r - 1); });
                     });
}

Strip::Strip (Processor& p, PatchHost& h) : proc (p)
{
    auto add = [&] (Jack::Kind k, int id, const String& l, const String& tip)
    {
        jacks.push_back (std::make_unique<Jack> (h, k, id, l));
        jacks.back()->setTooltip (tip);
        addAndMakeVisible (*jacks.back());
    };
    auto group = [&] (const String& n, int c) { groups.push_back ({n, (int)jacks.size(), c}); };
    const String cvTip = "Modulation source. Drag to any knob.";
    group ("INPUT", 1);
    add (Jack::Kind::AudioOut, mfr::kNodeIn, "IN",
         "Plug-in input. Drag to a module or bus, or to a knob for audio-rate modulation.");
    group ("LFO", 4);
    for (int i = 0; i < 4; ++i)
        add (Jack::Kind::CvOut, mfr::cvLfo + i, String (i + 1), cvTip);
    group ("ENVELOPE", 4);
    for (int i = 0; i < 4; ++i)
        add (Jack::Kind::CvOut, mfr::cvEnv + i, String (i + 1), cvTip);
    group ("RANDOM", 3);
    const char* const r[]{"STEP", "SMOOTH", "S&H"};
    for (int i = 0; i < 3; ++i)
        add (Jack::Kind::CvOut, mfr::cvRandom + i, r[i], cvTip);
    group ("SEQUENCER", 4);
    for (int i = 0; i < 4; ++i)
        add (Jack::Kind::CvOut, mfr::cvSeq + i, String (i + 1), cvTip);
    group ("BUS", 4);
    for (int i = 0; i < 4; ++i)
        add (Jack::Kind::AudioIn, mfr::kNodeBus + i, String::charToString ((juce_wchar)('A' + i)),
             "Mixer bus input. Only what reaches a bus is heard.");
}
void Strip::resized()
{
    const int total = (int)jacks.size(), gaps = (int)groups.size();
    const float w = jmin (56.0f, (float)(getWidth() - 16 - gaps * 14) / (float)total);
    float x = ((float)getWidth() - (w * (float)total + 14.0f * (float)(gaps - 1))) * 0.5f;
    for (auto& g : groups)
    {
        g.x = roundToInt (x);
        for (int i = 0; i < g.count; ++i)
        {
            jacks[(size_t)(g.first + i)]->setBounds (roundToInt (x), 19, roundToInt (w), 36);
            x += w;
        }
        g.w = roundToInt (x) - g.x;
        x += 14;
    }
}
void Strip::paint (Graphics& g)
{
    g.fillAll (rail);
    g.setColour (line);
    g.fillRect (0, 0, getWidth(), 1);
    g.setFont (font (10.5f));
    for (auto& x : groups)
    {
        g.setColour (dim);
        g.drawText (x.name, x.x, 3, x.w, 13, Justification::centred);
        g.setColour (line);
        if (x.x > 20 && &x != &groups.front())
            g.fillRect (x.x - 7, 8, 1, 42);
    }
}
void Strip::tick()
{
    for (auto& j : jacks)
    {
        float v = 0;
        if (j->kind == Jack::Kind::CvOut)
            v = proc.engine.cvLevel[j->id].load();
        else if (j->id == mfr::kNodeIn)
            v = jmax (proc.engine.inLevel[0].load(), proc.engine.inLevel[1].load());
        else
            v = proc.engine.busIn[j->id - mfr::kNodeBus][0].load();
        if (std::abs (v - j->level) > 0.02f)
        {
            j->level = v;
            j->repaint();
        }
    }
}

// ---- cable settings
static mfr::AudioCable* findAudio (Patch& p, const CableKey& k)
{
    for (auto& c : p.audio)
        if (! k.cv && c.src == k.src && c.dst == k.dst)
            return &c;
    return nullptr;
}
static mfr::CvCable* findCv (Patch& p, const CableKey& k)
{
    for (auto& c : p.cv)
        if (k.cv && c.src == k.src && c.dst == k.dst)
            return &c;
    return nullptr;
}
static String nodeName (int n)
{
    if (n == mfr::kNodeIn)
        return "INPUT";
    if (n >= mfr::kNodeBus)
        return "BUS " + String::charToString ((juce_wchar)('A' + n - mfr::kNodeBus));
    auto& d = mfr::moduleDef (mfr::slotType (n));
    return String (d.code) + "-" + String (mfr::slotInstance (n) + 1) + " " + d.name;
}
String CableEditor::title (const CableKey& k)
{
    return k.cv ? String (mfr::cvSourceName (k.src)) + "  >  " + String (mfr::params()[(size_t)k.dst].name)
                : nodeName (k.src) + "  >  " + nodeName (k.dst);
}
template <class F>
void CableEditor::change (F&& f)
{
    Patch p = proc.snapshot();
    f (p);
    proc.load (p, false);
    repaint();
}
void CableEditor::dial (const String& n, float lo, float hi, float def, std::function<float&(Patch&)> field, const String& unit,
                        bool bip)
{
    auto d = std::make_unique<Dial> (n, Dial::Style::Knob);
    d->bipolar = bip;
    d->def = (def - lo) / (hi - lo);
    d->begin = [this] { proc.pushUndo(); };
    d->get = [this, field, lo, hi]
    {
        Patch p = proc.snapshot();
        if (! findAudio (p, key) && ! findCv (p, key))
            return 0.0f;
        return (field (p) - lo) / (hi - lo);
    };
    d->set = [this, field, lo, hi] (float v)
    {
        change (
            [&] (Patch& p)
            {
                if (findAudio (p, key) || findCv (p, key))
                    field (p) = lo + v * (hi - lo);
            });
    };
    d->toText = [lo, hi, unit] (float v)
    {
        const float x = lo + v * (hi - lo);
        return (unit == "%" ? String (roundToInt (x * 100)) : String (x, unit == "ms" ? 0 : 2)) +
               (unit.isEmpty() ? "" : " " + unit);
    };
    addAndMakeVisible (*d);
    dials.push_back (std::move (d));
}
CableEditor::CableEditor (Processor& p, CableKey k, bool t) : key (k), proc (p), titled (t)
{
    if (k.cv)
    {
        auto f = [k] (Patch& q) -> mfr::CvCable& { return *findCv (q, k); };
        dial ("Amount", -1, 1, 0.3f, [f] (Patch& q) -> float& { return f (q).amount; }, "%", true);
        dial ("Offset", -1, 1, 0, [f] (Patch& q) -> float& { return f (q).offset; }, "%", true);
        dial ("Min", -1, 1, -1, [f] (Patch& q) -> float& { return f (q).lo; }, "%", false);
        dial ("Max", -1, 1, 1, [f] (Patch& q) -> float& { return f (q).hi; }, "%", false);
        dial ("Slew", 0, 2000, 0, [f] (Patch& q) -> float& { return f (q).slewMs; }, "ms", false);
    }
    else
    {
        auto f = [k] (Patch& q) -> mfr::AudioCable& { return *findAudio (q, k); };
        dial ("Gain", -2, 2, 1, [f] (Patch& q) -> float& { return f (q).gain; }, "x", true);
        const auto s = p.snapshot();
        const auto o = mfr::computeOrder (s);
        for (size_t i = 0; i < s.audio.size(); ++i)
            if (s.audio[i].src == k.src && s.audio[i].dst == k.dst)
                feedback = o.feedback[i];
        if (feedback)
            dial ("Loop delay", 0, mfr::kMaxFbDelayMs, 0, [f] (Patch& q) -> float& { return f (q).delayMs; }, "ms", false);
    }
    addAndMakeVisible (on);
    addAndMakeVisible (lock);
    addAndMakeVisible (del);
    lock.setTooltip ("Keep this cable when randomizing");
    lock.onClick = [this]
    {
        proc.pushUndo();
        change (
            [this] (Patch& q)
            {
                if (auto* a = findAudio (q, key))
                    a->locked = ! a->locked;
                if (auto* c = findCv (q, key))
                    c->locked = ! c->locked;
            });
        tick();
    };
    on.onClick = [this]
    {
        proc.pushUndo();
        change (
            [this] (Patch& q)
            {
                if (auto* a = findAudio (q, key))
                    a->on = ! a->on;
                if (auto* c = findCv (q, key))
                    c->on = ! c->on;
            });
        tick();
    };
    del.onClick = [this]
    {
        proc.edit (
            [this] (Patch& q)
            {
                q.audio.erase (std::remove_if (q.audio.begin(), q.audio.end(), [this] (const mfr::AudioCable& c)
                                               { return ! key.cv && c.src == key.src && c.dst == key.dst; }),
                               q.audio.end());
                q.cv.erase (std::remove_if (q.cv.begin(), q.cv.end(), [this] (const mfr::CvCable& c)
                                            { return key.cv && c.src == key.src && c.dst == key.dst; }),
                            q.cv.end());
            });
        if (auto* b = findParentComponentOfClass<CallOutBox>())
            b->dismiss();
    };
    tick();
    setSize (jmax (264, (int)dials.size() * 52 + 184), titled ? 86 : 58);
}
void CableEditor::tick()
{
    Patch p = proc.snapshot();
    bool o = false, held = false;
    if (auto* a = findAudio (p, key))
    {
        o = a->on;
        held = a->locked;
    }
    if (auto* c = findCv (p, key))
    {
        o = c->on;
        held = c->locked;
    }
    lock.setLit (held);
    on.setLit (o);
    on.setLabel (o ? "ON" : "OFF");
    for (auto& d : dials)
        d->tick();
}
void CableEditor::resized()
{
    auto r = getLocalBounds().reduced (6, 2);
    if (titled)
        r.removeFromTop (24);
    else
        r.removeFromLeft (jmin (330, r.getWidth() / 3));
    for (auto& d : dials)
        d->setBounds (r.removeFromLeft (52).withHeight (54));
    r.removeFromLeft (10);
    auto b = r.withHeight (24).withY (r.getY() + 12);
    on.setBounds (b.removeFromLeft (40));
    b.removeFromLeft (6);
    lock.setBounds (b.removeFromLeft (48));
    b.removeFromLeft (6);
    del.setBounds (b.removeFromLeft (64));
}
void CableEditor::paint (Graphics& g)
{
    g.setColour (key.cv ? petrol : (feedback ? amber : audio));
    auto r = getLocalBounds().reduced (8, 0);
    if (titled)
        r = r.removeFromTop (26);
    else
    {
        g.fillRoundedRectangle (4, 20, 4, 18, 2);
        r = r.withTrimmedLeft (10).withWidth (jmin (330, r.getWidth() / 3) - 10);
    }
    g.setFont (font (12.5f));
    g.setColour (text);
    g.drawText (title (key) + (feedback ? "   (feedback)" : ""), r, Justification::centredLeft, true);
    if (! titled)
    {
        g.setColour (line);
        g.fillRect (0, getHeight() - 1, getWidth(), 1);
    }
}

// ---- cables
CableLayer::CableLayer (Processor& p, Component& m) : proc (p), root (m)
{
    setRepaintsOnMouseActivity (false);
}
void CableLayer::walk (Component& c)
{
    for (auto* k : c.getChildren())
    {
        if (auto* j = dynamic_cast<Jack*> (k))
        {
            if (j->kind == Jack::Kind::AudioIn)
                ins[j->id] = j;
            else if (j->kind == Jack::Kind::AudioOut)
                outs[j->id] = j;
            else
                cvs[j->id] = j;
            j->used = false;
        }
        else if (auto* d = dynamic_cast<ParamDial*> (k))
        {
            dials[d->index] = d;
            d->modLo = d->modHi = 0;
        }
        else
            walk (*k);
    }
}
void CableLayer::collect (const Patch& p)
{
    dials.clear();
    ins.clear();
    outs.clear();
    cvs.clear();
    cables.clear();
    hover = -1;
    walk (root);
    const auto o = mfr::computeOrder (p);
    for (size_t i = 0; i < p.audio.size(); ++i)
    {
        auto& c = p.audio[i];
        cables.push_back ({{false, c.src, c.dst}, o.feedback[i], c.on, c.gain});
        if (outs.count (c.src))
            outs[c.src]->used = true;
        if (ins.count (c.dst))
            ins[c.dst]->used = true;
    }
    for (auto& c : p.cv)
    {
        cables.push_back ({{true, c.src, c.dst}, false, c.on, c.amount});
        if (c.src < mfr::cvModAudio && cvs.count (c.src))
            cvs[c.src]->used = true;
        if (dials.count (c.dst) && c.on)
        {
            auto& d = *dials[c.dst];
            const bool uni = (c.src >= mfr::cvEnv && c.src < mfr::cvRandom);
            const float a = c.amount * (uni ? 0.0f : -1.0f), b = c.amount, l = jlimit (c.lo, c.hi, jmin (a, b) + c.offset),
                        h = jlimit (c.lo, c.hi, jmax (a, b) + c.offset);
            d.modLo += l;
            d.modHi += h;
        }
    }
    for (auto& d : dials)
    {
        d.second->lockMark = std::binary_search (p.locks.begin(), p.locks.end(), d.first);
        d.second->repaint();
    }
    for (auto* m : {&ins, &outs, &cvs})
        for (auto& j : *m)
            j.second->repaint();
    repaint();
}
bool CableLayer::ends (const CableKey& k, Point<float>& a, Point<float>& b) const
{
    auto pos = [this] (const std::map<int, Jack*>& m, int id, Point<float>& pt)
    {
        auto it = m.find (id);
        if (it == m.end() || ! it->second->isShowing())
            return false;
        pt = getLocalPoint (it->second, it->second->centre());
        return true;
    };
    if (! k.cv)
        return pos (outs, k.src, a) && pos (ins, k.dst, b);
    if (k.src == mfr::cvInput ? ! pos (outs, mfr::kNodeIn, a)
                              : (k.src >= mfr::cvModAudio ? ! pos (outs, k.src - mfr::cvModAudio, a) : ! pos (cvs, k.src, a)))
        return false;
    auto it = dials.find (k.dst);
    if (it == dials.end() || ! it->second->isShowing())
        return false;
    auto* d = it->second;
    b = getLocalPoint (d, d->style == Dial::Style::Bar
                              ? Point<float> ((float)d->getWidth() * 0.5f, 5.0f)
                              : Point<float> ((float)d->getWidth() * 0.5f - 15, (float)d->getHeight() - 20));
    return true;
}
Path CableLayer::shape (Point<float> a, Point<float> b)
{
    // Both ends hang; when one end is much lower the cable arrives there from above instead of looping under it.
    const float sag = jmin (76.0f, 22 + a.getDistanceFrom (b) * 0.16f), dy = b.y - a.y;
    const float sa = jmax (-70.0f, sag - jmax (0.0f, -dy) * 0.8f), sb = jmax (-70.0f, sag - jmax (0.0f, dy) * 0.8f);
    Path p;
    p.startNewSubPath (a);
    p.cubicTo (a.translated ((b.x - a.x) * 0.2f, sa), b.translated ((a.x - b.x) * 0.2f, sb), b);
    return p;
}
void CableLayer::paint (Graphics& g)
{
    g.reduceClipRegion (area);
    const float base = view == 0 ? 0.75f : (view == 1 ? 0.28f : 0.0f);
    for (int i = 0; i < (int)cables.size(); ++i)
    {
        auto& c = cables[(size_t)i];
        Point<float> a, b;
        if (c.key == hidden || ! ends (c.key, a, b))
            continue;
        const bool h = i == hover;
        const float al = (h ? 1.0f : base) * (c.on ? 1.0f : 0.35f);
        if (al <= 0)
            continue;
        const auto col = c.key.cv ? petrol : (c.fb ? amber : audio);
        auto p = shape (a, b);
        const float w = c.key.cv ? 1.8f : 3.2f;
        g.setColour (bg.withAlpha (al * 0.6f));
        g.strokePath (p, PathStrokeType (w + 2.4f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour ((h ? col.brighter (0.5f) : col).withAlpha (al));
        if (c.fb)
        {
            Path d;
            const float dash[]{9, 6};
            PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded).createDashedStroke (d, p, dash, 2);
            g.fillPath (d);
        }
        else
            g.strokePath (p, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded));
        const float s = c.key.cv ? 6.0f : 8.0f;
        g.fillEllipse (Rectangle<float> (s, s).withCentre (a));
        g.fillEllipse (Rectangle<float> (s, s).withCentre (b));
    }
    if (dragFrom != nullptr)
    {
        const auto a = getLocalPoint (dragFrom.getComponent(), dragFrom->centre());
        g.setColour (dragFrom->kind == Jack::Kind::CvOut ? petrol : audio);
        g.strokePath (shape (a, dragTo), PathStrokeType (2.6f));
    }
}
int CableLayer::nearest (Point<float> pt) const
{
    if (view == 2 || ! area.toFloat().contains (pt))
        return -1;
    int best = -1;
    float bd = 5.5f;
    for (int i = 0; i < (int)cables.size(); ++i)
    {
        Point<float> a, b, n;
        if (! ends (cables[(size_t)i].key, a, b))
            continue;
        const auto p = shape (a, b);
        if (! p.getBounds().expanded (6).contains (pt))
            continue;
        p.getNearestPoint (pt, n);
        if (n.getDistanceFrom (pt) < bd)
        {
            bd = n.getDistanceFrom (pt);
            best = i;
        }
    }
    return best;
}
bool CableLayer::hitTest (int x, int y) // only the cables themselves take the mouse, never on top of a control
{
    if (dragFrom != nullptr || ModifierKeys::currentModifiers.isAnyMouseButtonDown())
        return false;
    const Point<float> pt ((float)x, (float)y);
    if (nearest (pt) < 0)
        return false;
    for (auto* m : {&ins, &outs, &cvs})
        for (auto& j : *m)
            if (j.second->isShowing() && j.second->getLocalBounds().toFloat().contains (j.second->getLocalPoint (this, pt)))
                return false;
    for (auto& d : dials)
        if (d.second->isShowing())
        {
            const auto q = d.second->getLocalPoint (this, pt);
            if (d.second->getLocalBounds().reduced (5, 0).toFloat().contains (q))
                return false;
        }
    return true;
}
void CableLayer::mouseMove (const MouseEvent& e)
{
    const int h = nearest (e.position);
    if (h != hover)
    {
        hover = h;
        repaint();
    }
    setMouseCursor (h >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
}
void CableLayer::mouseExit (const MouseEvent&)
{
    if (hover >= 0)
    {
        hover = -1;
        repaint();
    }
}
void CableLayer::mouseDown (const MouseEvent& e)
{
    const int i = nearest (e.position);
    if (i < 0)
        return;
    const auto k = cables[(size_t)i].key;
    auto* top = getTopLevelComponent();
    CallOutBox::launchAsynchronously (std::make_unique<CableEditor> (proc, k, true),
                                      top->getLocalArea (this, Rectangle<int> (e.x - 2, e.y - 2, 4, 4)), top);
}
void CableLayer::setDrag (Jack* j, Point<float> p, CableKey h)
{
    dragFrom = j;
    dragTo = p;
    hidden = h;
    repaint();
}
} // namespace ui
