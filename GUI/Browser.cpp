#include "Browser.h"
namespace ui
{
using namespace juce;
struct Browser::Categories final : ListBoxModel
{
    explicit Categories (Browser& b) : owner (b) {}
    Browser& owner;
    StringArray names;
    int getNumRows () override { return names.size(); }
    void listBoxItemClicked (int r, const MouseEvent&) override
    {
        owner.category = names[r];
        owner.refresh();
    }
    void paintListBoxItem (int r, Graphics& g, int w, int h, bool sel) override
    {
        if (sel)
        {
            g.setColour (petrol.withAlpha (0.25f));
            g.fillRoundedRectangle (0, 1, (float)w, (float)h - 2, 3);
        }
        g.setColour (sel ? Colours::white : text);
        g.setFont (font (13.5f));
        g.drawText (names[r], 10, 0, w - 14, h, Justification::centredLeft);
    }
};
Browser::Browser (Processor& p) : proc (p), cats (std::make_unique<Categories> (*this))
{
    cats->names = {"All", "Favorites", "User"};
    for (auto& i : p.presets.items())
        if (i.factory >= 0)
            cats->names.addIfNotAlreadyThere (i.category);
    catList.setModel (cats.get());
    list.setModel (this);
    catList.setRowHeight (28);
    list.setRowHeight (28);
    for (Component* c :
         std::initializer_list<Component*>{&catList, &list, &search, &save, &rename, &remove, &import, &exportB, &close})
        addAndMakeVisible (c);
    search.setTextToShowWhenEmpty ("Search presets", dim);
    search.setFont (font (14));
    search.onTextChange = [this] { refresh(); };
    search.onEscapeKey = [this]
    {
        if (onClose)
            onClose();
    };
    catList.selectRow (0);
    close.onClick = [this]
    {
        if (onClose)
            onClose();
    };
    save.onClick = [this] { savePrompt(); };
    rename.onClick = [this]
    {
        if (auto* i = current())
            askText ("Rename preset", i->name, *getTopLevelComponent(),
                     [this, it = *i] (String n)
                     {
                         const auto r = proc.presets.rename (it, n);
                         if (r.failed())
                             showError (r.getErrorMessage() == "exists" ? "A preset with this name already exists."
                                                                        : r.getErrorMessage(),
                                        *this);
                         refresh();
                     });
    };
    remove.onClick = [this]
    {
        // MSVC resolves "this" wrongly in an init-capture of a nested lambda, so the pointer is made first.
        SafePointer<Browser> safe (this);
        if (auto* i = current())
            AlertWindow::showAsync (MessageBoxOptions()
                                        .withTitle ("Delete preset")
                                        .withMessage ("Move \"" + i->name + "\" to the trash?")
                                        .withButton ("Delete", 1)
                                        .withButton ("Cancel", 0)
                                        .withAssociatedComponent (this),
                                    [safe, it = *i] (int r)
                                    {
                                        if (r == 1 && safe != nullptr)
                                        {
                                            safe->proc.presets.remove (it);
                                            safe->refresh();
                                        }
                                    });
    };
    import.onClick = [this]
    {
        chooser =
            std::make_unique<FileChooser> ("Import presets", File::getSpecialLocation (File::userHomeDirectory), "*.mfrack");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles |
                                  FileBrowserComponent::canSelectMultipleItems,
                              [this] (const FileChooser& c)
                              {
                                  for (auto& f : c.getResults())
                                      if (const auto r = proc.presets.importFile (f); r.failed())
                                          showError (f.getFileName() + ": " + r.getErrorMessage(), *this);
                                  refresh();
                              });
    };
    exportB.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> ("Export current patch",
                                                 File::getSpecialLocation (File::userDocumentsDirectory)
                                                     .getChildFile (File::createLegalFileName (proc.snapshot().name) + ".mfrack"),
                                                 "*.mfrack");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting,
                              [this] (const FileChooser& c)
                              {
                                  const auto f = c.getResult();
                                  if (f != File() && ! f.withFileExtension ("mfrack").replaceWithText (
                                                         String (CharPointer_UTF8 (proc.snapshot().serialise().c_str()))))
                                      showError ("Could not write the file.", *this);
                              });
    };
    refresh();
}
Browser::~Browser()
{
    catList.setModel (nullptr);
    list.setModel (nullptr);
}
void Browser::overwriteOrSave (mfr::Patch p)
{
    const auto done = [this, p]
    {
        proc.edit (
            [&] (mfr::Patch& q)
            {
                q.name = p.name;
                q.category = "User";
            });
        refresh();
    };
    const auto r = proc.presets.save (p, false);
    if (r.wasOk())
    {
        done();
        return;
    }
    if (r.getErrorMessage() != "exists")
    {
        showError (r.getErrorMessage(), *getTopLevelComponent());
        return;
    }
    AlertWindow::showAsync (MessageBoxOptions()
                                .withTitle ("Replace preset")
                                .withMessage ("\"" + String (p.name) + "\" already exists. Replace it?")
                                .withButton ("Replace", 1)
                                .withButton ("Cancel", 0)
                                .withAssociatedComponent (this),
                            [safe = SafePointer<Browser> (this), p, done] (int x)
                            {
                                if (x == 1 && safe != nullptr)
                                {
                                    safe->proc.presets.save (p, true);
                                    done();
                                }
                            });
}
void Browser::savePrompt()
{
    const auto n = proc.snapshot().name;
    askText ("Save preset", n, *getTopLevelComponent(),
             [safe = SafePointer<Browser> (this)] (String s)
             {
                 if (safe == nullptr || s.trim().isEmpty())
                     return;
                 auto p = safe->proc.snapshot();
                 p.name = s.trim().toStdString();
                 safe->overwriteOrSave (p);
             });
}
const PresetManager::Item* Browser::current() const
{
    const int r = list.getSelectedRow();
    return r >= 0 && r < (int)shown.size() && shown[(size_t)r].factory < 0 ? &shown[(size_t)r] : nullptr;
}
void Browser::refresh()
{
    proc.presets.refresh();
    const String name (proc.snapshot().name);
    shown.clear();
    int sel = -1;
    const auto q = search.getText().trim();
    for (auto& i : proc.presets.items())
    {
        if (category == "Favorites" ? ! i.favourite : (category != "All" && i.category != category))
            continue;
        if (q.isNotEmpty() && ! i.name.containsIgnoreCase (q) && ! i.category.containsIgnoreCase (q))
            continue;
        if (i.name == name)
            sel = (int)shown.size();
        shown.push_back (i);
    }
    list.updateContent();
    if (sel >= 0)
        list.selectRow (sel);
    else
        list.deselectAllRows();
    list.repaint();
    repaint();
    const bool u = current() != nullptr;
    rename.setEnabled (u);
    remove.setEnabled (u);
    rename.repaint();
    remove.repaint();
}
int Browser::getNumRows()
{
    return (int)shown.size();
}
void Browser::paintListBoxItem (int r, Graphics& g, int w, int h, bool sel)
{
    if (r >= (int)shown.size())
        return;
    auto& i = shown[(size_t)r];
    if (sel)
    {
        g.setColour (petrol.withAlpha (0.25f));
        g.fillRoundedRectangle (0, 1, (float)w, (float)h - 2, 3);
    }
    Path s;
    s.addStar ({16, (float)h * 0.5f}, 5, 3, 6.5f);
    g.setColour (i.favourite ? amber : track);
    if (i.favourite)
        g.fillPath (s);
    else
        g.strokePath (s, PathStrokeType (1));
    g.setColour (sel ? Colours::white : text);
    g.setFont (font (13.5f));
    g.drawText (i.name, 34, 0, w - 200, h, Justification::centredLeft);
    g.setColour (dim);
    g.setFont (font (12));
    g.drawText (i.category, w - 170, 0, 158, h, Justification::centredRight);
}
void Browser::loadRow (int r)
{
    if (r < 0 || r >= (int)shown.size())
        return;
    mfr::Patch p;
    if (proc.presets.read (shown[(size_t)r], p))
        proc.load (p, true);
    else
        showError ("This preset file cannot be read.", *this);
    const bool u = current() != nullptr;
    rename.setEnabled (u);
    remove.setEnabled (u);
    rename.repaint();
    remove.repaint();
}
void Browser::listBoxItemClicked (int r, const MouseEvent& e)
{
    if (e.x < 30)
    {
        proc.presets.toggleFavourite (shown[(size_t)r]);
        refresh();
    }
    else
        loadRow (r);
}
void Browser::returnKeyPressed (int r)
{
    loadRow (r);
}
bool Browser::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::escapeKey)
    {
        if (onClose)
            onClose();
        return true;
    }
    return false;
}
void Browser::stepPreset (int d)
{
    auto& it = proc.presets.items();
    if (it.empty())
        return;
    const String n (proc.snapshot().name);
    int at = -1;
    for (int i = 0; i < (int)it.size(); ++i)
        if (it[(size_t)i].name == n)
            at = i;
    at = at < 0 ? (d > 0 ? 0 : (int)it.size() - 1) : (at + d + (int)it.size()) % (int)it.size();
    mfr::Patch p;
    if (proc.presets.read (it[(size_t)at], p))
        proc.load (p, true);
}
void Browser::paint (Graphics& g)
{
    g.fillAll (bg);
    g.setColour (line);
    g.fillRect (202, 0, 1, getHeight());
}
void Browser::resized()
{
    auto r = getLocalBounds().reduced (12, 10);
    auto l = r.removeFromLeft (180);
    catList.setBounds (l);
    r.removeFromLeft (22);
    auto t = r.removeFromTop (28);
    close.setBounds (t.removeFromRight (70));
    t.removeFromRight (8);
    search.setBounds (t);
    r.removeFromTop (8);
    auto b = r.removeFromBottom (28);
    r.removeFromBottom (8);
    for (auto* x : {&save, &rename, &remove, &import, &exportB})
    {
        x->setBounds (b.removeFromLeft (84));
        b.removeFromLeft (6);
    }
    list.setBounds (r);
}
} // namespace ui
