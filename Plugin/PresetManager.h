#pragma once
#include "../Core/Patch.h"
#include <juce_core/juce_core.h>

// Factory presets live in the binary; user presets are .mfrack text files in a folder. Message thread only.
class PresetManager
{
public:
    struct Item
    {
        juce::String name, category;
        int factory = -1;
        juce::File file;
        bool favourite = false;
        juce::String key () const { return factory >= 0 ? "f:" + name : "u:" + file.getFileName(); }
    };
    PresetManager();
    void refresh ();
    const std::vector<Item>& items () const { return list; }
    bool read (const Item&, mfr::Patch&) const;
    juce::Result save (const mfr::Patch&, bool overwrite); // file name comes from the patch name
    juce::Result rename (const Item&, const juce::String& newName);
    bool remove (const Item&); // moves the file to the system trash
    juce::Result importFile (const juce::File&);
    void toggleFavourite (const Item&);
    juce::File folder () const;
    static juce::File& folderOverride (); // tests
private:
    juce::File favouritesFile () const { return folder().getSiblingFile ("favourites.txt"); }
    std::vector<Item> list;
    juce::StringArray favourites;
};
