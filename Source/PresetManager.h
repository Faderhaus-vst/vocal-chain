#pragma once

#include <juce_core/juce_core.h>

/** Speichert Ketten als .vchain-Dateien (XML) in einem Preset-Ordner. */
class PresetManager
{
public:
    static constexpr const char* extension = ".vchain";

    explicit PresetManager (juce::File folder) : dir (std::move (folder))
    {
        dir.createDirectory();
    }

    const juce::File& getFolder() const noexcept { return dir; }

    juce::StringArray getPresetNames() const
    {
        juce::StringArray names;

        for (auto& f : dir.findChildFiles (juce::File::findFiles, false, juce::String ("*") + extension))
            names.add (f.getFileNameWithoutExtension());

        names.sortNatural();
        return names;
    }

    juce::File getFile (const juce::String& name) const
    {
        return dir.getChildFile (juce::File::createLegalFileName (name.trim()) + extension);
    }

    bool exists (const juce::String& name) const { return name.isNotEmpty() && getFile (name).existsAsFile(); }

    bool save (const juce::String& name, const juce::XmlElement& xml) const
    {
        return xml.writeTo (getFile (name));
    }

    std::unique_ptr<juce::XmlElement> load (const juce::String& name) const
    {
        return juce::XmlDocument::parse (getFile (name));
    }

    bool remove (const juce::String& name) const
    {
        return getFile (name).deleteFile();
    }

private:
    juce::File dir;
};
