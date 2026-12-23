#pragma once
#include "Rack.h"
namespace ui
{
class Dock final : public juce::Component // Modulation | Sequencer | Mixer | Cables
{
public:
    explicit Dock (Processor&);
    ~Dock() override;
    void paint (juce::Graphics&) override;
    void resized () override;
    void tick ();
    void rebuild (const mfr::Patch&);
    void show (int tab);
    std::function<void()> onToggle;
    bool open = true;
    int tab = 0;
    static constexpr int kOpenH = 190, kClosedH = 28;

private:
    struct Page;
    struct ModPage;
    struct SeqPage;
    struct MixPage;
    struct CablePage;
    std::vector<std::unique_ptr<TextButton>> tabs;
    TextButton fold{"HIDE"};
    std::vector<std::unique_ptr<Page>> pages;
};
} // namespace ui
