#pragma once

#include <juce_core/juce_core.h>

/**
    Zusammenarbeit mit der Faderhaus-App (früher „Plugin Launcher“), falls sie auf diesem PC installiert ist:

      - Plugins: Faderhaus scannt VST3 und VST2 und legt die gefundenen Dateien in plugins.txt ab -
        Vocal Chain übernimmt genau diese Dateien („Aus Faderhaus übernehmen“).
      - „In Faderhaus öffnen“ startet Faderhaus direkt auf seiner Einstellungsseite,
        „In Faderhaus installieren“ auf der Produktseite.

    Faderhaus speichert unter %APPDATA%\PluginLauncher (der interne Name ist geblieben).
*/
namespace Faderhaus
{
    juce::File dataFolder();

    /** True, wenn Faderhaus hier eingerichtet ist (Einstellungen vorhanden und Programm gefunden). */
    bool isInstalled();

    /** Programmdatei von Faderhaus (leer, wenn nicht gefunden). */
    juce::File exe();

    /** Plugin-Dateien aus dem letzten Scan von Faderhaus (.vst3-Bundles und VST2-.dll). */
    juce::Array<juce::File> pluginFiles();

    /** Faderhaus öffnen und die Einstellungen zeigen (läuft es schon, springt das offene Fenster dorthin). */
    bool openSettings();

    /** Faderhaus auf der Produktseite öffnen (dort ein fehlendes Plugin installieren). */
    bool openProducts();
}
