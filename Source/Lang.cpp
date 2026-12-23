#include "Lang.h"
#include <map>
#include <string_view>

using namespace juce;

namespace lang
{
    namespace
    {
        Mode mode = Mode::system;
        String systemOverride;
    }

    Mode getMode()              { return mode; }
    void setMode (Mode m)       { mode = m; }

    String modeToString (Mode m)
    {
        switch (m)
        {
            case Mode::english: return "en";
            case Mode::german:  return "de";
            case Mode::system:  break;
        }
        return "system";
    }

    Mode modeFromString (const String& s)
    {
        if (s == "en") return Mode::english;
        if (s == "de") return Mode::german;
        return Mode::system;
    }

    void setSystemLanguageOverride (const String& s) { systemOverride = s.trim().toLowerCase(); }

    String systemLanguage()
    {
        if (systemOverride.isNotEmpty())
            return systemOverride;

        // Anzeigesprache von Windows ("de-DE", "en-US" ...), sonst die Sprache der Region; einmal gelesen
        static const String fromSystem = []
        {
            auto display = SystemStats::getDisplayLanguage();
            if (display.isEmpty())
                display = SystemStats::getUserLanguage();
            return display.upToFirstOccurrenceOf ("-", false, false).upToFirstOccurrenceOf ("_", false, false).toLowerCase();
        }();
        return fromSystem;
    }

    bool isGerman()
    {
        switch (mode)
        {
            case Mode::german:  return true;
            case Mode::english: return false;
            case Mode::system:  break;
        }
        return systemLanguage() == "de";
    }
}

//==============================================================================
namespace lang
{
    namespace
    {
        File sharedOverride;
        Time seenModification;
        int64 seenSize = -1;

        void remember (const File& f)
        {
            seenModification = f.getLastModificationTime();
            seenSize = f.existsAsFile() ? f.getSize() : -1;
        }
    }

   #if JUCE_LINUX
    const char* linuxText (const char* german)
    {
        #define LINUX_SOUND_BUTTON_DE "Soundeinstellungen öffnen"
        #define LINUX_SOUND_BUTTON_EN "Open sound settings"
        static const std::map<std::string_view, std::pair<const char*, const char*>> table = []
        {
            struct Entry { const char *original, *de, *en; };
            static const Entry entries[] {
               #include "LinuxTexts.inc"
            };
            std::map<std::string_view, std::pair<const char*, const char*>> m;
            for (auto& e : entries)
                m[e.original] = { e.de, e.en };
            return m;
        }();
        const auto it = table.find (german);
        return it == table.end() ? nullptr : isGerman() ? it->second.first : it->second.second;
    }
   #endif

    File sharedSettingsFile()
    {
        if (sharedOverride != File())
            return sharedOverride;
        return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Faderhaus").getChildFile ("settings.json");
    }

    File legacySharedSettingsFile()
    {
        // Früherer Name der Marke: nur noch für die einmalige Übernahme gelesen
        const auto base = sharedOverride != File() ? sharedOverride.getParentDirectory().getParentDirectory()
                                                   : File::getSpecialLocation (File::userApplicationDataDirectory);
        return base.getChildFile ("Patchbay").getChildFile ("settings.json");
    }

    void setSharedSettingsFileOverride (const File& f) { sharedOverride = f; }

    bool migrateSharedSettings()
    {
        const auto now = sharedSettingsFile(), old = legacySharedSettingsFile();
        if (now.existsAsFile() || ! old.existsAsFile())
            return false;
        return now.getParentDirectory().createDirectory().wasOk() && old.copyFileTo (now);
    }

    Mode loadSharedMode (const String& fallback)
    {
        migrateSharedSettings();
        const auto file = sharedSettingsFile();
        remember (file);
        const auto value = JSON::parse (file).getProperty ("appLanguage", var()).toString();
        return modeFromString (value.isNotEmpty() ? value : fallback);
    }

    bool saveSharedMode (Mode m)
    {
        migrateSharedSettings();
        const auto file = sharedSettingsFile();
        auto json = JSON::parse (file);
        if (json.getDynamicObject() == nullptr)
            json = var (new DynamicObject());
        json.getDynamicObject()->setProperty ("appLanguage", modeToString (m));
        const bool ok = file.getParentDirectory().createDirectory().wasOk() && file.replaceWithText (JSON::toString (json) + "\n");
        remember (file);
        return ok;
    }

    bool sharedSettingsChanged()
    {
        const auto file = sharedSettingsFile();
        return file.getLastModificationTime() != seenModification || (file.existsAsFile() ? file.getSize() : -1) != seenSize;
    }

    //==============================================================================
    namespace
    {
        bool isMarker (const String& line, const char* word)
        {
            const auto t = line.trimStart();
            return t.startsWithIgnoreCase ("**" + String (word) + ":**") || t.startsWithIgnoreCase ("**" + String (word) + "**:");
        }

        String afterMarker (const String& line)
        {
            return line.fromFirstOccurrenceOf (":", false, false).trimCharactersAtStart ("* ").trim();
        }

        String toPlainText (const StringArray& lines)
        {
            StringArray out;
            for (auto line : lines)
            {
                line = line.trimEnd();
                auto t = line.trimStart();
                if (t.startsWith ("#"))
                    t = t.trimCharactersAtStart ("#").trimStart();
                else if (t.startsWith ("- ") || t.startsWith ("* "))
                    t = String::fromUTF8 ("\xe2\x80\xa2 ") + t.substring (2).trimStart();
                t = t.replace ("**", "").replace ("__", "").replace ("`", "");
                if (t.isEmpty() && (out.isEmpty() || out[out.size() - 1].isEmpty()))
                    continue;
                out.add (t);
            }
            while (! out.isEmpty() && out[out.size() - 1].isEmpty())
                out.remove (out.size() - 1);
            return out.joinIntoString ("\n");
        }
    }

    String releaseNotesFor (const String& body, bool german)
    {
        StringArray lines;
        lines.addLines (body);   // trennt an \n und \r\n

        StringArray english, deutsch;
        bool inGerman = false;
        for (auto& line : lines)
        {
            if (! inGerman && isMarker (line, "Deutsch"))
            {
                inGerman = true;
                if (afterMarker (line).isNotEmpty())
                    deutsch.add (afterMarker (line));
                continue;
            }
            if (! inGerman && english.isEmpty() && isMarker (line, "English"))
            {
                if (afterMarker (line).isNotEmpty())
                    english.add (afterMarker (line));
                continue;
            }
            (inGerman ? deutsch : english).add (line);
        }

        const auto de = toPlainText (deutsch);
        return german && de.isNotEmpty() ? de : toPlainText (english);
    }
}
