#pragma once
#include "Widgets.h"
namespace ui
{
constexpr int kModuleH = 236, kCellW = 58, kCellH = 56, kHeaderH = 26, kFooterH = 38;

class ModulePanel final : public juce::Component
{
public:
    ModulePanel (Processor&, PatchHost&, int slot);
    void paint (juce::Graphics&) override;
    void resized () override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void tick ();
    void setInfo (const mfr::ModuleInst&);
    static int widthFor (int type);
    void menu ();
    const int slot;

private:
    void rename ();
    Processor& proc;
    PatchHost& host;
    std::vector<std::unique_ptr<ParamDial>> dials;
    Jack in, cv, out;
    TextButton power{""}, more{"..."};
    juce::String name;
    bool locked = false, moving = false, onShown = true;
    float lvl = 0;
};
class RackView final : public juce::Component // flowing rows of modules
{
public:
    RackView (Processor&, PatchHost&);
    void rebuild (const mfr::Patch&);
    void layout (int width, int minHeight);
    void paint (juce::Graphics&) override;
    void tick ();
    int indexAt (juce::Point<int>) const;
    void showMove (int index);
    void addMenu (juce::Component& target);
    ModulePanel* find (int slot) const;

private:
    Processor& proc;
    PatchHost& host;
    std::vector<std::unique_ptr<ModulePanel>> panels;
    TextButton add{"+  ADD MODULE"};
    int insertAt = -1, rows = 1;
};
class Strip final : public juce::Component // input, modulation sources and buses, always visible between rack and dock
{
public:
    Strip (Processor&, PatchHost&);
    void paint (juce::Graphics&) override;
    void resized () override;
    void tick ();

private:
    struct Group
    {
        juce::String name;
        int first, count, x = 0, w = 0;
    };
    Processor& proc;
    std::vector<std::unique_ptr<Jack>> jacks;
    std::vector<Group> groups;
};
struct CableKey
{
    bool cv = false;
    int src = -1, dst = -1;
    bool operator== (const CableKey& o) const { return cv == o.cv && src == o.src && dst == o.dst; }
};
class CableEditor final : public juce::Component // settings of one cable; used in the pop-over and in the Cables list
{
public:
    CableEditor (Processor&, CableKey, bool showTitle);
    void resized () override;
    void paint (juce::Graphics&) override;
    void tick ();
    const CableKey key;
    static juce::String title (const CableKey&);

private:
    void dial (const juce::String& n, float lo, float hi, float def, std::function<float&(mfr::Patch&)> field,
               const juce::String& unit, bool bip);
    template <class F>
    void change (F&&);
    Processor& proc;
    std::vector<std::unique_ptr<Dial>> dials;
    TextButton on{"ON"}, lock{"LOCK"}, del{"DELETE"};
    bool titled, feedback = false;
};
class CableLayer final : public juce::Component
{
public:
    CableLayer (Processor&, juce::Component& main);
    void paint (juce::Graphics&) override;
    bool hitTest (int, int) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void collect (const mfr::Patch&); // re-reads jacks, dials and cables
    void setDrag (Jack*, juce::Point<float>, CableKey hidden);
    juce::Rectangle<int> area;
    int view = 0;
    std::map<int, ParamDial*> dials;
    std::map<int, Jack*> ins, outs, cvs;

private:
    struct Cable
    {
        CableKey key;
        bool fb, on;
        float amount;
    };
    bool ends (const CableKey&, juce::Point<float>&, juce::Point<float>&) const;
    static juce::Path shape (juce::Point<float>, juce::Point<float>);
    int nearest (juce::Point<float>) const;
    void walk (juce::Component&);
    Processor& proc;
    juce::Component& root;
    std::vector<Cable> cables;
    int hover = -1;
    juce::Component::SafePointer<Jack> dragFrom;
    juce::Point<float> dragTo;
    CableKey hidden;
};
} // namespace ui
