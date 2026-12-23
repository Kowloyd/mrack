#include "PresetManager.h"
juce::File& PresetManager::folderOverride()
{
    static juce::File f;
    return f;
}
juce::File PresetManager::folder() const
{
    if (folderOverride() != juce::File())
        return folderOverride();
#if JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Application Support/MF Modular Rack/Presets");
#else
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("MF Modular Rack/Presets");
#endif
}
PresetManager::PresetManager()
{
    refresh();
}
void PresetManager::refresh()
{
    list.clear();
    favourites.clear();
    favourites.addLines (favouritesFile().loadFileAsString());
    const auto& f = mfr::factorySource();
    for (size_t i = 0; i < f.size(); ++i)
    {
        const juce::String s (f[i]);
        Item it;
        it.name = s.upToFirstOccurrenceOf ("|", false, false);
        it.category = s.fromFirstOccurrenceOf ("|", false, false).upToFirstOccurrenceOf ("|", false, false);
        it.factory = (int)i;
        list.push_back (it);
    }
    auto files = folder().findChildFiles (juce::File::findFiles, false, "*.mfrack");
    files.sort();
    for (auto& file : files)
    {
        mfr::Patch p;
        if (! mfr::Patch::parse (file.loadFileAsString().toStdString(), p))
            continue;
        Item it;
        it.name = juce::String (juce::CharPointer_UTF8 (p.name.c_str()));
        it.category = "User";
        it.file = file;
        list.push_back (it);
    }
    for (auto& it : list)
        it.favourite = favourites.contains (it.key());
}
bool PresetManager::read (const Item& it, mfr::Patch& p) const
{
    if (it.factory >= 0)
    {
        p = mfr::factoryPreset (it.factory);
        return true;
    }
    return mfr::Patch::parse (it.file.loadFileAsString().toStdString(), p);
}
juce::Result PresetManager::save (const mfr::Patch& patch, bool overwrite)
{
    mfr::Patch p = patch;
    p.category = "User";
    const auto name = juce::File::createLegalFileName (juce::String (juce::CharPointer_UTF8 (p.name.c_str())).trim());
    if (name.isEmpty())
        return juce::Result::fail ("The preset needs a name.");
    if (const auto r = folder().createDirectory(); r.failed())
        return r;
    const auto f = folder().getChildFile (name + ".mfrack");
    if (f.exists() && ! overwrite)
        return juce::Result::fail ("exists");
    if (! f.replaceWithText (juce::String (juce::CharPointer_UTF8 (p.serialise().c_str()))))
        return juce::Result::fail ("Could not write " + f.getFullPathName());
    refresh();
    return juce::Result::ok();
}
juce::Result PresetManager::rename (const Item& it, const juce::String& n)
{
    mfr::Patch p;
    if (it.factory >= 0 || ! read (it, p))
        return juce::Result::fail ("Only user presets can be renamed.");
    p.name = n.trim().toStdString();
    const auto old = it.file;
    const auto target = juce::File::createLegalFileName (n.trim()) + ".mfrack";
    const bool same = old.getFileName() == target;
    const auto r = save (p, same);
    if (r.wasOk() && ! same)
        old.deleteFile();
    refresh();
    return r;
}
bool PresetManager::remove (const Item& it)
{
    if (it.factory >= 0)
        return false;
    const bool ok = it.file.moveToTrash();
    refresh();
    return ok;
}
juce::Result PresetManager::importFile (const juce::File& f)
{
    mfr::Patch p;
    if (! mfr::Patch::parse (f.loadFileAsString().toStdString(), p))
        return juce::Result::fail ("This is not a valid rack preset.");
    const auto base = p.name;
    for (int i = 2; i < 100; ++i)
    {
        const auto r = save (p, false);
        if (r.getErrorMessage() != "exists")
            return r;
        p.name = base + " " + std::to_string (i);
    }
    return juce::Result::fail ("Too many presets with this name.");
}
void PresetManager::toggleFavourite (const Item& it)
{
    const auto k = it.key();
    if (favourites.contains (k))
        favourites.removeString (k);
    else
        favourites.add (k);
    favouritesFile().getParentDirectory().createDirectory();
    favouritesFile().replaceWithText (favourites.joinIntoString ("\n"));
    refresh();
}
