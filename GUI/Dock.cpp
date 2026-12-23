#include "Dock.h"
namespace ui
{
using namespace juce;
using mfr::Patch;
namespace g_ = mfr::g;
static void frame (Graphics& g, Rectangle<int> r, const String& t)
{
    g.setColour (panel);
    g.fillRoundedRectangle (r.toFloat(), 4);
    g.setColour (line);
    g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 4, 1);
    g.setColour (dim);
    g.setFont (font (11, true));
    g.drawText (t, r.reduced (8, 0).withHeight (18), Justification::centredLeft);
}
struct Dock::Page : Component
{
    explicit Page (Processor& p) : proc (p) {}
    virtual void tick ()
    {
        for (auto& d : dials)
        {
            d->tick();
            const bool gl = proc.learning() == d->index;
            if (gl != d->learnGlow)
            {
                d->learnGlow = gl;
                d->repaint();
            }
        }
    }
    virtual void rebuild (const Patch&) {}
    ParamDial& add (int idx, const String& n = {})
    {
        dials.push_back (std::make_unique<ParamDial> (proc, idx, ParamDial::styleFor (idx), n));
        addAndMakeVisible (*dials.back());
        return *dials.back();
    }
    Processor& proc;
    std::vector<std::unique_ptr<ParamDial>> dials;
};
// ---- LFOs, envelope followers, random
struct Dock::ModPage final : Page
{
    std::vector<std::pair<String, Rectangle<int>>> boxes;
    std::vector<int> counts;
    explicit ModPage (Processor& p) : Page (p)
    {
        for (int i = 0; i < 4; ++i)
        {
            for (int k = 0; k < g_::lCount; ++k)
                add (g_::lfo (i, k));
            boxes.push_back ({"LFO " + String (i + 1), {}});
            counts.push_back (g_::lCount);
        }
        for (int i = 0; i < 4; ++i)
        {
            for (int k = 0; k < g_::eCount; ++k)
                add (g_::env (i, k));
            boxes.push_back ({"ENV " + String (i + 1), {}});
            counts.push_back (g_::eCount);
        }
        for (int k = 0; k < g_::rCount; ++k)
            add (g_::rnd (k));
        boxes.push_back ({"RANDOM", {}});
        counts.push_back (g_::rCount);
    }
    void resized () override
    {
        size_t d = 0, b = 0;
        auto r = getLocalBounds().reduced (8, 3);
        for (int row = 0; row < 2; ++row)
        {
            auto line_ = r.removeFromTop (r.getHeight() / (2 - row)).reduced (0, 2);
            const size_t n = row ? 5 : 4;
            int cells = 0;
            for (size_t i = 0; i < n; ++i)
                cells += counts[b + i];
            const float cw = (float)(line_.getWidth() - (int)(n - 1) * 6) / (float)cells;
            for (size_t i = 0; i < n; ++i, ++b)
            {
                auto box = line_.removeFromLeft (i + 1 == n ? line_.getWidth() : roundToInt (cw * (float)counts[b]));
                line_.removeFromLeft (6);
                boxes[b].second = box;
                auto in = box.reduced (3, 0).withTrimmedTop (15);
                const int w = in.getWidth() / counts[b];
                for (int k = 0; k < counts[b]; ++k)
                    dials[d++]->setBounds (in.removeFromLeft (w));
            }
        }
    }
    void paint (Graphics& g) override
    {
        for (auto& b : boxes)
            frame (g, b.second, b.first);
    }
};
// ---- sequencer: four lanes to draw in, settings of the selected lane on the right
struct Dock::SeqPage final : Page
{
    struct Lane final : Component
    {
        Lane (SeqPage& p, int l) : page (p), lane (l) {}
        SeqPage& page;
        const int lane;
        int shownStep = -1, last = -1;
        bool gateValue = false, gating = false;
        float sum = 0;
        Rectangle<float> cell (int s) const
        {
            const float w = (float)(getWidth() - 58) / 16.0f;
            return {58 + w * (float)s, 1, w - 2, (float)getHeight() - 2};
        }
        void tick ()
        {
            const int s = page.proc.engine.laneStep[lane].load();
            float t = 0;
            for (int i = 0; i < 16; ++i)
                t += (float)(i + 1) * (page.val (lane, g_::sSteps + i) + 2 * page.val (lane, g_::sGates + i) +
                                       4 * page.val (lane, g_::sProbs + i));
            t += (page.probMode ? 1000.0f : 0.0f) + page.val (lane, g_::sLen) + 7 * page.val (lane, g_::sOn);
            if (s != shownStep || t != sum)
            {
                shownStep = s;
                sum = t;
                repaint();
            }
        }
        void paint (Graphics& g) override
        {
            const bool sel = page.selected == lane, on = page.val (lane, g_::sOn) > 0.5f;
            g.setColour (sel ? petrol.withAlpha (0.25f) : panel);
            g.fillRoundedRectangle (0, 1, 52, (float)getHeight() - 2, 3);
            g.setColour (on ? text : dim);
            g.setFont (font (12, sel));
            g.drawText ("SEQ " + String (lane + 1), 0, 0, 52, getHeight(), Justification::centred);
            const int len = roundToInt (page.proc.param (g_::seq (lane, g_::sLen))->real());
            for (int s = 0; s < 16; ++s)
            {
                auto c = cell (s);
                const bool used = s < len && on, gate = page.val (lane, g_::sGates + s) > 0.5f;
                g.setColour (s % 4 == 0 ? panelHi : panel);
                g.fillRect (c);
                auto gt = c.removeFromBottom (4);
                g.setColour (gate ? (used ? amber : track) : bg);
                g.fillRect (gt.withTrimmedTop (1));
                if (page.probMode)
                {
                    const float ch = page.val (lane, g_::sProbs + s);
                    g.setColour (text.withAlpha (used && gate ? 0.75f : 0.25f));
                    g.fillRect (c.withTop (c.getBottom() - jmax (1.5f, ch * c.getHeight())));
                    if (s == shownStep && used)
                    {
                        g.setColour (Colours::white);
                        g.drawRect (cell (s), 1);
                    }
                    continue;
                }
                const float v = page.val (lane, g_::sSteps + s) * 2 - 1, mid = c.getCentreY();
                g.setColour (line);
                g.fillRect (c.getX(), mid, c.getWidth(), 1.0f);
                g.setColour (petrol.withAlpha (used && gate ? 1.0f : 0.3f));
                const float y = mid - v * (c.getHeight() * 0.5f - 1);
                g.fillRect (c.getX(), jmin (y, mid), c.getWidth(), jmax (1.5f, std::abs (y - mid)));
                if (s == shownStep && used)
                {
                    g.setColour (Colours::white.withAlpha (0.55f));
                    g.drawRect (cell (s), 1);
                }
            }
        }
        void apply (const MouseEvent& e)
        {
            const int s = jlimit (0, 15, (int)((float)(e.x - 58) / ((float)(getWidth() - 58) / 16.0f)));
            if (gating)
            {
                if (s != last)
                    page.write (lane, g_::sGates + s, gateValue ? 1.0f : 0.0f);
            }
            else
            {
                auto c = cell (s).withTrimmedBottom (4);
                float v = jlimit (0.0f, 1.0f, (c.getBottom() - e.position.y) / c.getHeight());
                const int base = page.probMode ? g_::sProbs : g_::sSteps;
                if (! page.probMode && std::abs (v - 0.5f) < 0.04f)
                    v = 0.5f;
                page.write (lane, base + s, v);
                page.info = (page.probMode ? "Chance " : "") + page.proc.param (g_::seq (lane, base + s))->getText (v, 16);
            }
            last = s;
            repaint();
            page.repaint (page.infoArea);
        }
        void mouseDown (const MouseEvent& e) override
        {
            page.select (lane);
            if (e.x < 56)
                return;
            page.proc.pushUndo();
            last = -1;
            gating = e.mods.isPopupMenu() || e.y > getHeight() - 7;
            const int s = jlimit (0, 15, (int)((float)(e.x - 58) / ((float)(getWidth() - 58) / 16.0f)));
            gateValue = page.val (lane, g_::sGates + s) < 0.5f;
            apply (e);
        }
        void mouseDrag (const MouseEvent& e) override
        {
            if (e.getMouseDownX() >= 56)
                apply (e);
        }
        void mouseUp (const MouseEvent&) override
        {
            page.info.clear();
            page.repaint();
        }
    };
    std::vector<std::unique_ptr<Lane>> lanes;
    int selected = 0;
    String info;
    Rectangle<int> infoArea, box;
    TextButton rndLane{"RND"}, rndAll{"RND ALL"}, clear{"CLEAR"}, chance{"CHANCE"};
    bool probMode = false;
    explicit SeqPage (Processor& p) : Page (p)
    {
        for (int l = 0; l < 4; ++l)
        {
            lanes.push_back (std::make_unique<Lane> (*this, l));
            addAndMakeVisible (*lanes.back());
            for (int k = 0; k < g_::sSteps; ++k)
                add (g_::seq (l, k));
        }
        for (auto* b : {&rndLane, &rndAll, &clear, &chance})
            addAndMakeVisible (b);
        auto fill = [this] (bool all, bool zero)
        {
            proc.edit (
                [&] (Patch& q)
                {
                    auto& r = Random::getSystemRandom();
                    for (int l = 0; l < 4; ++l)
                        if (all || l == selected)
                            for (int s = 0; s < 16; ++s)
                            {
                                q.values[(size_t)g_::seq (l, g_::sSteps + s)] = zero ? 0.0f : (float)(r.nextInt (41) - 20) * 5;
                                if (zero)
                                    q.values[(size_t)g_::seq (l, g_::sProbs + s)] = 100.0f;
                                q.values[(size_t)g_::seq (l, g_::sGates + s)] = zero || r.nextFloat() < 0.8f ? 1.0f : 0.0f;
                            }
                });
        };
        rndLane.onClick = [fill] { fill (false, false); };
        rndAll.onClick = [fill] { fill (true, false); };
        clear.onClick = [fill] { fill (false, true); };
        chance.setTooltip ("Draw the probability of each step instead of its value");
        chance.onClick = [this]
        {
            probMode = ! probMode;
            chance.setLit (probMode);
            repaint();
        };
        select (0);
    }
    float val (int l, int p) const { return proc.param (g_::seq (l, p))->getValue(); }
    void write (int l, int p, float v)
    {
        auto* h = proc.param (g_::seq (l, p));
        if (h->getValue() != v)
        {
            h->beginChangeGesture();
            h->setValueNotifyingHost (v);
            h->endChangeGesture();
        }
    }
    void select (int l)
    {
        selected = l;
        for (size_t i = 0; i < dials.size(); ++i)
            dials[i]->setVisible ((int)i / g_::sSteps == l);
        repaint();
    }
    void resized () override
    {
        auto r = getLocalBounds().reduced (8, 4);
        box = r.removeFromRight (276);
        r.removeFromRight (8);
        const int h = r.getHeight() / 4;
        for (auto& l : lanes)
            l->setBounds (r.removeFromTop (h).reduced (0, 1));
        auto in = box.reduced (6, 0).withTrimmedTop (18);
        infoArea = box.withHeight (18);
        auto btn = in.removeFromBottom (28).withTrimmedBottom (6);
        const int bw = btn.getWidth() / 4;
        rndLane.setBounds (btn.removeFromLeft (bw).reduced (2, 0));
        rndAll.setBounds (btn.removeFromLeft (bw).reduced (2, 0));
        chance.setBounds (btn.removeFromLeft (bw).reduced (2, 0));
        clear.setBounds (btn.reduced (2, 0));
        const int cw = in.getWidth() / 4, ch = in.getHeight() / 2;
        for (size_t i = 0; i < dials.size(); ++i)
        {
            const int k = (int)i % g_::sSteps;
            dials[i]->setBounds (in.getX() + k % 4 * cw, in.getY() + k / 4 * ch, cw, ch);
        }
    }
    void paint (Graphics& g) override
    {
        frame (g, box, "SEQ " + String (selected + 1));
        if (info.isNotEmpty())
        {
            g.setColour (amber);
            g.drawText (info, infoArea.reduced (8, 0), Justification::centredRight);
        }
    }
    void tick () override
    {
        Page::tick();
        for (auto& l : lanes)
            l->tick();
    }
};
// ---- buses, feedback section, master
struct Dock::MixPage final : Page
{
    std::vector<std::unique_ptr<Meter>> meters;
    std::vector<std::pair<String, Rectangle<int>>> boxes;
    explicit MixPage (Processor& p) : Page (p)
    {
        for (int b = 0; b < 4; ++b)
        {
            for (int k = 0; k < g_::bCount; ++k)
                add (g_::bus (b, k));
            meters.push_back (std::make_unique<Meter> (p.engine.busIn[b][0], p.engine.busIn[b][1]));
            meters.push_back (std::make_unique<Meter> (p.engine.busOut[b][0], p.engine.busOut[b][1]));
            boxes.push_back ({"BUS " + String::charToString ((juce_wchar)('A' + b)), {}});
        }
        for (int k = 0; k < g_::fCount; ++k)
            add (g_::fb (k));
        boxes.push_back ({"FEEDBACK", {}});
        for (int k = 0; k < g_::mCount; ++k)
            add (g_::master (k));
        boxes.push_back ({"MASTER", {}});
        meters.push_back (std::make_unique<Meter> (p.engine.masterOut[0], p.engine.masterOut[1]));
        for (auto& m : meters)
            addAndMakeVisible (*m);
    }
    void resized () override
    {
        auto r = getLocalBounds().reduced (8, 4);
        const float u = (float)(r.getWidth() - 5 * 6) / (4 * 3.9f + 3 + 4.0f);
        size_t d = 0, m = 0;
        auto grid = [&] (Rectangle<int> a, int cols, int n)
        {
            const int cw = a.getWidth() / cols, ch = a.getHeight() / 2;
            for (int k = 0; k < n; ++k)
                dials[d++]->setBounds (a.getX() + k % cols * cw, a.getY() + k / cols * ch, cw, ch);
        };
        for (int b = 0; b < 4; ++b)
        {
            auto x = r.removeFromLeft (roundToInt (u * 3.9f));
            r.removeFromLeft (6);
            boxes[(size_t)b].second = x;
            auto in = x.reduced (4, 0).withTrimmedTop (18).withTrimmedBottom (3);
            auto ms = in.removeFromRight (30).withTrimmedBottom (4);
            meters[m++]->setBounds (ms.removeFromLeft (12));
            ms.removeFromLeft (4);
            meters[m++]->setBounds (ms.removeFromLeft (12));
            grid (in, 4, g_::bCount);
        }
        auto f = r.removeFromLeft (roundToInt (u * 3));
        r.removeFromLeft (6);
        boxes[4].second = f;
        grid (f.reduced (4, 0).withTrimmedTop (18).withTrimmedBottom (3), 3, 6);
        boxes[5].second = r;
        auto in = r.reduced (4, 0).withTrimmedTop (18).withTrimmedBottom (3);
        meters[m]->setBounds (in.removeFromRight (16).withTrimmedBottom (4));
        grid (in, 4, 8);
    }
    void paint (Graphics& g) override
    {
        for (auto& b : boxes)
            frame (g, b.second, b.first);
    }
    void tick () override
    {
        Page::tick();
        if (isShowing())
            for (auto& m : meters)
                m->repaint();
    }
};
// ---- every connection as a list (the CV matrix)
struct Dock::CablePage final : Page
{
    Viewport view;
    Component holder;
    std::vector<std::unique_ptr<CableEditor>> rows;
    explicit CablePage (Processor& p) : Page (p)
    {
        addAndMakeVisible (view);
        view.setViewedComponent (&holder, false);
        view.setScrollBarsShown (true, false);
    }
    ~CablePage() override { rows.clear(); }
    void rebuild (const Patch& p) override
    {
        std::vector<CableKey> keys;
        for (auto& c : p.cv)
            keys.push_back ({true, c.src, c.dst});
        for (auto& c : p.audio)
            keys.push_back ({false, c.src, c.dst});
        bool same = keys.size() == rows.size();
        for (size_t i = 0; same && i < keys.size(); ++i)
            same = rows[i]->key == keys[i];
        if (! same)
        {
            rows.clear();
            for (auto& k : keys)
            {
                rows.push_back (std::make_unique<CableEditor> (proc, k, false));
                holder.addAndMakeVisible (*rows.back());
            }
            resized();
        }
    }
    void resized () override
    {
        view.setBounds (getLocalBounds().reduced (8, 4));
        const int w = view.getWidth() - 12;
        holder.setSize (w, jmax (1, (int)rows.size() * 58));
        for (size_t i = 0; i < rows.size(); ++i)
            rows[i]->setBounds (0, (int)i * 58, w, 58);
    }
    void paint (Graphics& g) override
    {
        if (rows.empty())
        {
            g.setColour (dim);
            g.setFont (font (13));
            g.drawText ("No cables yet. Drag from an output jack to an input, or from a modulation source to any knob.",
                        getLocalBounds(), Justification::centred);
        }
    }
    void tick () override
    {
        for (auto& r : rows)
            if (view.getViewArea().intersects (r->getBounds()))
                r->tick();
    }
};
Dock::Dock (Processor& p)
{
    pages.push_back (std::make_unique<ModPage> (p));
    pages.push_back (std::make_unique<SeqPage> (p));
    pages.push_back (std::make_unique<MixPage> (p));
    pages.push_back (std::make_unique<CablePage> (p));
    const char* const n[]{"MODULATION", "SEQUENCER", "MIXER", "CABLES"};
    for (int i = 0; i < 4; ++i)
    {
        addChildComponent (*pages[(size_t)i]);
        tabs.push_back (std::make_unique<TextButton> (n[i],
                                                      [this, i]
                                                      {
                                                          if (! open && onToggle)
                                                          {
                                                              open = true;
                                                              onToggle();
                                                          }
                                                          show (i);
                                                      }));
        tabs.back()->framed = false;
        tabs.back()->litColour = Colours::white;
        addAndMakeVisible (*tabs.back());
    }
    addAndMakeVisible (fold);
    fold.framed = false;
    fold.onClick = [this]
    {
        open = ! open;
        show (tab);
        if (onToggle)
            onToggle();
    };
    show (0);
}
Dock::~Dock() = default;
void Dock::show (int t)
{
    tab = t;
    for (int i = 0; i < 4; ++i)
    {
        pages[(size_t)i]->setVisible (open && i == t);
        tabs[(size_t)i]->setLit (open && i == t);
    }
    fold.setLabel (open ? "HIDE" : "SHOW");
}
void Dock::resized()
{
    auto r = getLocalBounds();
    auto t = r.removeFromTop (kClosedH);
    fold.setBounds (t.removeFromRight (70));
    t.removeFromLeft (6);
    for (auto& b : tabs)
        b->setBounds (t.removeFromLeft (112));
    for (auto& p : pages)
        p->setBounds (r);
}
void Dock::paint (Graphics& g)
{
    g.fillAll (bg);
    g.setColour (line);
    g.fillRect (0, 0, getWidth(), 1);
    if (open)
    {
        g.setColour (petrol);
        g.fillRect (tabs[(size_t)tab]->getBounds().reduced (14, 0).removeFromBottom (2));
    }
}
void Dock::tick()
{
    if (open)
        pages[(size_t)tab]->tick();
}
void Dock::rebuild (const Patch& p)
{
    for (auto& x : pages)
        x->rebuild (p);
}
} // namespace ui
