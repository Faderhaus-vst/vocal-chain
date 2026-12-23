#pragma once

#include <juce_core/juce_core.h>

/**
    Sprache der App: Deutsch oder Englisch (wie die Faderhaus-App).

    Gespeichert wird sie in der gemeinsamen Datei der Faderhaus-Produkte, %APPDATA%\Faderhaus\settings.json,
    Schlüssel "appLanguage" (system|en|de) - so folgen Vocal Chain und Audio Splitter derselben Wahl, und ein
    Wechsel in der einen App kommt in der anderen nach ein bis zwei Sekunden an. Gibt es die Datei noch nicht,
    wird die Datei aus dem früheren Ordner einmal übernommen (wie im Plugin-Kit), sonst gilt die bisherige
    Einstellung der App ("language" in VocalChainHost.settings).

    Standard ist "system": ein deutsches Windows ergibt Deutsch, jede andere Systemsprache Englisch.
    Texte im Quelltext stehen als L ("Deutsch", "English") nebeneinander; Tests/VocalChainI18nTest prüft,
    dass kein deutscher Text ohne Übersetzung übrig ist.
*/
namespace lang
{
    enum class Mode { system, english, german };

    Mode getMode();
    void setMode (Mode);

    juce::String modeToString (Mode);           // "system" | "en" | "de"
    Mode modeFromString (const juce::String&);

    /** Systemsprache (ISO 639, z. B. "de" oder "en"). Test-Override: setSystemLanguageOverride. */
    juce::String systemLanguage();
    /** Nur für Tests/Bilder (--syslang): tut so, als wäre das System auf diese Sprache gestellt. */
    void setSystemLanguageOverride (const juce::String&);

    /** Gerade wirksame Sprache. */
    bool isGerman();
   #if ! JUCE_LINUX
    constexpr bool isLinux = false;
   #else
    constexpr bool isLinux = true;
    /** Text, der unter Linux anders lautet (LinuxTexts.inc), in der wirksamen Sprache; sonst nullptr. */
    const char* linuxText (const char* german);
   #endif
    inline bool isEnglish() { return ! isGerman(); }
    inline juce::String code() { return isGerman() ? "de" : "en"; }

    //==============================================================================
    /** Gemeinsame Datei %APPDATA%\Faderhaus\settings.json (Tests: setSharedSettingsFileOverride). */
    juce::File sharedSettingsFile();
    /** Datei aus dem früheren Ordner (nur für die einmalige Übernahme). */
    juce::File legacySharedSettingsFile();
    void setSharedSettingsFileOverride (const juce::File&);

    /** Übernimmt einmalig die alte Datei, wenn es die neue noch nicht gibt. True, wenn kopiert wurde. */
    bool migrateSharedSettings();

    /** Sprache aus der gemeinsamen Datei ("appLanguage"); fehlt sie, gilt 'fallback'. */
    Mode loadSharedMode (const juce::String& fallback);
    /** Schreibt "appLanguage" (andere Schlüssel bleiben erhalten). */
    bool saveSharedMode (Mode);
    /** True, wenn sich die gemeinsame Datei seit dem letzten Lesen geändert hat (für das Nachziehen im Betrieb). */
    bool sharedSettingsChanged();

    //==============================================================================
    /** Release-Text von GitHub: zuerst Englisch, dann eine Zeile, die mit "**Deutsch:**" beginnt, dahinter Deutsch.
        Liefert den Teil der gewünschten Sprache als schlichten Text (ohne **, Aufzählungen als "•").
        Ohne deutschen Teil gilt auch auf Deutsch der englische Text. */
    juce::String releaseNotesFor (const juce::String& body, bool german);
}

/** Text in beiden Sprachen (Quelltext ist UTF-8). */
inline juce::String L (const char* german, const char* english)
{
   #if JUCE_LINUX
    if (const auto* other = lang::linuxText (german))
        return juce::String::fromUTF8 (other);
   #endif
    return juce::String::fromUTF8 (lang::isGerman() ? german : english);
}
