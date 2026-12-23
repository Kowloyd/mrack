#pragma once
#include "Widgets.h"
namespace ui
{
class Browser final : public juce::Component, private juce::ListBoxModel
{
public:
    explicit Browser (Processor&);
    ~Browser() override;
    void paint (juce::Graphics&) override;
    void resized () override;
    void refresh ();
    void stepPreset (int delta);
    void savePrompt ();
    std::function<void()> onClose;

private:
    struct Categories;
    int getNumRows () override;
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    void returnKeyPressed (int) override;
    void loadRow (int);
    const PresetManager::Item* current () const;
    bool keyPressed (const juce::KeyPress&) override;
    void overwriteOrSave (mfr::Patch);
    Processor& proc;
    std::vector<PresetManager::Item> shown;
    std::unique_ptr<Categories> cats;
    juce::ListBox catList, list;
    juce::TextEditor search;
    TextButton save{"SAVE AS"}, rename{"RENAME"}, remove{"DELETE"}, import{"IMPORT"}, exportB{"EXPORT"}, close{"CLOSE"};
    juce::String category = "All";
    std::unique_ptr<juce::FileChooser> chooser;
};
} // namespace ui
