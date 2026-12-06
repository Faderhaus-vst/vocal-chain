#pragma once

#include "AudioEngine.h"
#include "UiCommon.h"
#include "UpdateChecker.h"

/**
    Einstellungen im selben Fenster (Handoff „Faderhaus-Apps“ §3): Titelleiste mit Zurück-Pfeil, links die
    Navigation (Audio, Plugins, Fenster, Darstellung, Update), rechts Titel und Zeilen des gewählten Bereichs.
    Zeilen: Label + Beschreibung, Bedienelement darunter (Schalter rechts daneben), Trennlinien; der Inhalt scrollt.
*/
class SettingsComponent : public juce::Component
{
public:
    enum class Section { audio, plugins, window, appearance, language, update };

    SettingsComponent (AudioEngine&, juce::PropertiesFile&, UpdateChecker&, const juce::File& deadMansPedalFile,
                       const juce::String& demoScenario = {});
    ~SettingsComponent() override;

    void showSection (Section);
    Section getCurrentSection() const;

    /** Mit Faderhaus: dessen Plugins übernehmen. Ohne: die üblichen VST3- und VST2-Ordner einlesen. */
    void startPluginScan();

    /** Für die Titelleiste des Fensters: liegt hier ein Bedienelement (sonst kann man das Fenster ziehen)? */
    bool isTitleBarControlAt (juce::Point<int>) const;

    std::function<void (bool)> onAlwaysOnTopChanged;
    /** Sprache umgestellt (schon gespeichert und gesetzt): Fenster neu beschriften. */
    std::function<void()> onLanguageChanged;
    /** "Jetzt aktualisieren" gedrückt (Fehler danach anzeigen). */
    std::function<void()> onUpdateStarted;
    /** Zurück-Pfeil oder Esc: zurück zur Kette. */
    std::function<void()> onBack;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    class Content;

private:
    class Nav;

    std::unique_ptr<Content> content;
    std::unique_ptr<Nav> nav;
    juce::Viewport viewport;
    IconButton backButton { {}, ds::Icon::chevronLeft, false };
    Section current = Section::audio;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsComponent)
};
