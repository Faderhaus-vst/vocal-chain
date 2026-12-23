#include "FaderhausLink.h"
#include "Lang.h"

using namespace juce;

namespace Faderhaus
{
    namespace
    {
        File settingsFile() { return dataFolder().getChildFile ("PluginLauncher.settings"); }

        String settingsValue (const String& key)
        {
            if (auto xml = XmlDocument::parse (settingsFile()))
                for (auto* v : xml->getChildWithTagNameIterator ("VALUE"))
                    if (v->getStringAttribute ("name") == key)
                        return v->getStringAttribute ("val");
            return {};
        }
    }

    File dataFolder()
    {
        return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile (lang::isLinux ? "Faderhaus" : "PluginLauncher");
    }

    File exe()
    {
        // Faderhaus trägt seinen eigenen Pfad ein; sonst die üblichen Installationsorte
        if (const File stored (settingsValue ("exePath")); stored.existsAsFile())
            return stored;

       #if JUCE_LINUX
        const auto programs = File::getSpecialLocation (File::userHomeDirectory).getChildFile (".local/opt");
        for (auto* path : { "Faderhaus/Faderhaus" })
       #else
        const auto programs = File::getSpecialLocation (File::windowsLocalAppData).getChildFile ("Programs");
        for (auto* path : { "Faderhaus/Faderhaus.exe", "Plugin Launcher/Plugin Launcher.exe" })
       #endif
            if (const auto f = programs.getChildFile (path); f.existsAsFile())
                return f;

        return {};
    }

    bool isInstalled()
    {
        return settingsFile().existsAsFile() && exe().existsAsFile();
    }

    Array<File> pluginFiles()
    {
        Array<File> files;
        StringArray lines;
        lines.addLines (dataFolder().getChildFile ("plugins.txt").loadFileAsString());

        for (auto& line : lines)
            if (const auto path = line.trim(); path.isNotEmpty() && File::isAbsolutePath (path))
                if (const File f (path); f.exists())
                    files.add (f);

        return files;
    }

    bool openSettings()
    {
        const auto program = exe();
        return program.existsAsFile() && program.startAsProcess ("--page settings");
    }

    bool openProducts()
    {
        const auto program = exe();
        return program.existsAsFile() && program.startAsProcess ("--page products");
    }
}
