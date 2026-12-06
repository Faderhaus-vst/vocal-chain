// Prüfung der Zweisprachigkeit einer App ("keine fehlende Übersetzung"). Vorbild: der I18n-Test des Plugin-Kits,
// angepasst an L ("Deutsch", "English") aus Source/Lang.h (wie die Faderhaus-App).
//
//   1. Sprachwahl: System Deutsch -> Deutsch, sonst Englisch; fest Englisch/Deutsch; Umlaute bleiben.
//   2. Quelltext (Source/): jeder Text in Anführungszeichen, der deutsch aussieht (Umlaute, ß, „, typische
//      deutsche Wörter), steht als erstes Argument in L (...); das zweite Argument (Englisch) ist nicht deutsch.
//      Kommentare, Präprozessorzeilen und Anweisungen mit DBG/jassert/Logger:: werden übersprungen.
//
// Aufruf ohne Argumente prüft den beim Konfigurieren eingetragenen Ordner (I18N_SOURCE_DIR), sonst <Ordner>.
// Exit-Code 0 = grün.

#include "../Source/Lang.h"
#include <iostream>
#include <regex>

using namespace juce;

namespace
{
    int errors = 0;

    void fail (const String& where, const String& what)
    {
        ++errors;
        std::cout << "FEHLER  " << where.toStdString() << ": " << what.toStdString() << "\n";
    }

    void check (bool ok, const String& what)
    {
        if (ok) std::cout << "[ OK ] " << what.toStdString() << "\n";
        else    fail ("Sprache", what);
    }

    bool hasGermanCharacters (const String& s)
    {
        for (auto c : { 0xe4, 0xf6, 0xfc, 0xc4, 0xd6, 0xdc, 0xdf, 0x201e })   // ä ö ü Ä Ö Ü ß „
            if (s.containsChar ((juce_wchar) c))
                return true;
        return s.containsIgnoreCase ("\\xc3\\xa4") || s.containsIgnoreCase ("\\xc3\\xb6") || s.containsIgnoreCase ("\\xc3\\xbc")
            || s.containsIgnoreCase ("\\xc3\\x9f") || s.containsIgnoreCase ("\\u00e4") || s.containsIgnoreCase ("\\u00fc");
    }

    /** Eindeutig deutsche Wörter (ganze Wörter, ohne Groß-/Kleinschreibung). Heuristik wie im Plugin-Kit. */
    String germanWord (const String& s)
    {
        static const StringArray words {
            "und", "oder", "mit", "für", "nicht", "nur", "bei", "nach", "über", "unter", "vom", "zum", "zur", "im", "zu",
            "der", "das", "dem", "des", "eine", "einen", "kein", "keine", "ist", "sind", "wird", "werden", "beim", "auf",
            "aus", "ein", "jetzt", "noch", "schon", "wurde", "konnte", "kann", "auch", "alle", "ohne", "hier", "dich",
            "du", "dein", "deine", "bitte", "gleich", "neue", "neu", "wählen", "Datei", "Ordner", "Gerät", "Geräte",
            "Fehler", "Kette", "Einstellungen", "Einstellung", "Sprache", "Speichern", "Laden", "Löschen", "Abbrechen",
            "Entfernen", "Ausblenden", "Beenden", "Öffnen", "Aktualisieren", "Abhören", "Hauptausgang", "Zusatzausgang",
            "Eingang", "Ausgang", "Pegel", "Latenz", "Puffer", "Allgemein", "Aufnahme", "Aufnehmen", "Bearbeiten",
            "Stimmlage", "Tonart", "Tempo", "Takt", "Takte", "Schlag", "Schläge", "Halbton", "Oktave", "Stimme",
            "Vorzähler", "Einzählen", "Raster", "Noten", "Note", "Lautstärke", "Kanal", "Kanäle", "Quelle", "Ziel",
            "Klick", "Doppelklick", "Mausrad", "Tiefe", "Hoch", "Mittel", "Tief", "Zeit", "Wert", "Werte", "Hören",
            "Instrumente", "suchen", "ziehen", "Hell", "Dunkel", "Wie", "Weiter", "Zurück", "Fertig", "Programm",
            "Fenster", "Symbol", "Infobereich", "starten", "Start", "Version", "verfügbar", "Lade", "Installiere",
            "Unbekannt", "Unbekanntes", "Exklusiv", "Mein", "Meine", "Probleme", "Sicherung", "Kopfhörer", "Taste"
        };
        // Wörter, die es genauso im Englischen gibt, zählen allein nicht (der Rest des Textes muss es zeigen)
        static const StringArray alsoEnglish { "Tempo", "Version", "Start", "Note", "Symbol", "Hoch", "Wie", "Ziel",
                                               "Hell", "Fertig", "Mittel" };
        const auto isLetter = [] (juce_wchar c) { return CharacterFunctions::isLetter (c); };
        for (auto& w : words)
        {
            int from = 0;
            for (;;)
            {
                const int i = s.indexOfIgnoreCase (from, w);
                if (i < 0)
                    break;
                const bool startOk = i == 0 || ! isLetter (s[i - 1]);
                const bool endOk = i + w.length() >= s.length() || ! isLetter (s[i + w.length()]);
                if (startOk && endOk)
                    if (! alsoEnglish.contains (w))
                        return w;
                from = i + 1;
            }
        }
        return {};
    }

    //==========================================================================
    enum class Role { none, german, english };

    struct Literal
    {
        String text;
        Role role = Role::none;
        bool devOnly = false;
        int line = 0;
    };

    /** String-Literale außerhalb von Kommentaren/Präprozessor, mit Rolle in L ("de", "en"). */
    std::vector<Literal> literalsIn (const String& source)
    {
        static const std::wregex lCall (L"(^|[^A-Za-z0-9_:.>])L\\s*\\(\\s*$");
        // Entwickler-Ausgaben (Logdatei, Selbsttest-Berichte) bleiben, wie sie sind
        static const std::wregex devOnlyRe (L"\\b(DBG|jassert|jassertfalse|Logger::|writeToLog|getEnvironmentVariable)\\b"
                                            L"|\\b(log|step|describe|writeWav)\\s*\\(|\\b(report|line)\\s*(<<|=)");

        std::vector<Literal> result;
        const auto chars = source.toUTF32();
        const auto* p = chars.getAddress();
        int line = 1;
        String lineCode, sinceLiteral, statement;
        Role lastRole = Role::none;
        bool haveLast = false;

        const auto addCode = [&] (juce_wchar c)
        {
            lineCode += c;
            sinceLiteral += c;
            if (c == ';' || c == '{' || c == '}')
                statement.clear();
            else
                statement += c;
        };

        const auto push = [&] (const String& text, int at)
        {
            Literal lit;
            lit.text = text;
            lit.line = at;
            const auto between = sinceLiteral.trim();
            if (haveLast && between.isEmpty())
                lit.role = lastRole;                                     // "a" "b" (zusammengesetzt)
            else if (haveLast && between == "," && lastRole == Role::german)
                lit.role = Role::english;
            else if (std::regex_search (sinceLiteral.toWideCharPointer(), lCall))
                lit.role = Role::german;
            lit.devOnly = std::regex_search (statement.toWideCharPointer(), devOnlyRe);
            result.push_back (lit);
            lastRole = lit.role;
            haveLast = true;
            sinceLiteral.clear();
            statement << "\"\"";
            lineCode << "\"\"";
        };

        while (*p != 0)
        {
            const auto c = *p;
            if (c == '\n') { ++line; lineCode.clear(); sinceLiteral << " "; statement << " "; ++p; continue; }

            if (c == '/' && p[1] == '/')   { while (*p != 0 && *p != '\n') ++p; continue; }
            if (c == '/' && p[1] == '*')
            {
                p += 2;
                while (*p != 0 && ! (*p == '*' && p[1] == '/')) { if (*p == '\n') ++line; ++p; }
                if (*p != 0) p += 2;
                continue;
            }
            if (c == '#' && lineCode.trim().isEmpty())
            {
                while (*p != 0 && *p != '\n') ++p;
                continue;
            }
            if (c == '\'')
            {
                ++p;
                while (*p != 0 && *p != '\'' && *p != '\n') { if (*p == '\\') ++p; ++p; }
                if (*p == '\'') ++p;
                addCode ('c');
                continue;
            }
            if (c == 'R' && p[1] == '"')
            {
                p += 2;
                String delim;
                while (*p != 0 && *p != '(') delim += (juce_wchar) *p++;
                const String end = ")" + delim + "\"";
                String text;
                const int startLine = line;
                ++p;
                while (*p != 0)
                {
                    if (*p == ')' && String (CharPointer_UTF32 (p)).startsWith (end)) { p += end.length(); break; }
                    if (*p == '\n') ++line;
                    text += (juce_wchar) *p++;
                }
                push (text, startLine);
                continue;
            }
            if (c == '"')
            {
                // u8"..." / L"..." Präfixe gehören zum Literal
                if (sinceLiteral.endsWith ("u8")) sinceLiteral = sinceLiteral.dropLastCharacters (2);
                ++p;
                String text;
                while (*p != 0 && *p != '"' && *p != '\n')
                {
                    if (*p == '\\' && p[1] != 0) { text += (juce_wchar) *p++; }
                    text += (juce_wchar) *p++;
                }
                if (*p == '"') ++p;
                push (text, line);
                continue;
            }
            addCode ((juce_wchar) c);
            ++p;
        }
        return result;
    }

    void checkSources (const File& folder, const StringArray& skipFiles)
    {
        int files = 0, literals = 0, pairs = 0;
        for (const auto& f : folder.findChildFiles (File::findFiles, true, "*.h;*.cpp;*.hpp"))
        {
            if (skipFiles.contains (f.getFileName(), true))
                continue;
            ++files;
            for (auto& lit : literalsIn (f.loadFileAsString()))
            {
                const auto where = f.getRelativePathFrom (folder) + ":" + String (lit.line);
                const auto& s = lit.text;
                if (s.length() < 2 || lit.devOnly)
                    continue;
                ++literals;
                if (lit.role == Role::german)
                {
                    ++pairs;
                    continue;
                }
                const bool german = hasGermanCharacters (s);
                const auto word = german ? String() : germanWord (s);
                if (! german && word.isEmpty())
                    continue;
                if (lit.role == Role::english)
                    fail (where, "englischer Text ist deutsch" + (word.isNotEmpty() ? " (Wort \"" + word + "\")" : String()) + ": \"" + s + "\"");
                else
                    fail (where, "Uebersetzung fehlt" + (word.isNotEmpty() ? " (Wort \"" + word + "\")" : String()) + ": \"" + s + "\" -> L (\"...\", \"...\")");
            }
        }
        std::cout << files << " Dateien, " << literals << " Texte, " << pairs << " zweisprachig in "
                  << folder.getFullPathName().toStdString() << "\n";
    }
}

int main (int argc, char** argv)
{
    // 1. Sprachwahl (System über den Override simuliert, Windows bleibt unberührt)
    lang::setMode (lang::Mode::system);
    lang::setSystemLanguageOverride ("de");
    check (lang::isGerman() && L ("Einstellungen", "Settings") == "Einstellungen", "System Deutsch -> Deutsch");
    lang::setSystemLanguageOverride ("en");
    check (lang::isEnglish() && L ("Einstellungen", "Settings") == "Settings", "System Englisch -> Englisch");
    lang::setSystemLanguageOverride ("fr");
    check (lang::isEnglish(), "System Franzoesisch -> Englisch");
    lang::setMode (lang::Mode::german);
    check (lang::isGerman(), "fest Deutsch auf englischem System");
    lang::setSystemLanguageOverride ("de");
    lang::setMode (lang::Mode::english);
    check (lang::isEnglish(), "fest Englisch auf deutschem System");
    lang::setMode (lang::Mode::german);
    check (L ("Schließen", "Close") == String::fromUTF8 ("Schlie\xc3\x9f" "en"), "Umlaute bleiben erhalten");
    for (auto m : { lang::Mode::system, lang::Mode::english, lang::Mode::german })
        check (lang::modeFromString (lang::modeToString (m)) == m, "Einstellung speichern/lesen: " + lang::modeToString (m));
    check (lang::modeFromString ("") == lang::Mode::system, "ohne gespeicherte Wahl: System");
    lang::setMode (lang::Mode::system);
    lang::setSystemLanguageOverride ({});

    // 1b. Gemeinsame Datei (in einem Testordner, nie die echte unter %APPDATA%)
    {
        const auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("I18nTest-Shared");
        dir.deleteRecursively();
        const auto shared = dir.getChildFile ("Faderhaus").getChildFile ("settings.json");
        lang::setSharedSettingsFileOverride (shared);
        const auto old = lang::legacySharedSettingsFile();
        old.getParentDirectory().createDirectory();
        old.replaceWithText (R"({ "pluginLanguage": "de", "appLanguage": "en" })");

        check (lang::loadSharedMode ("de") == lang::Mode::english, "gemeinsame Datei: alte Datei einmal übernommen");
        check (shared.existsAsFile() && old.existsAsFile(), "gemeinsame Datei: neue angelegt, alte bleibt");
        check (lang::saveSharedMode (lang::Mode::german) && lang::loadSharedMode ("en") == lang::Mode::german, "gemeinsame Datei: Wahl gespeichert");
        check (JSON::parse (shared).getProperty ("pluginLanguage", "").toString() == "de", "gemeinsame Datei: andere Schlüssel bleiben");
        old.replaceWithText (R"({ "appLanguage": "en" })");
        check (lang::loadSharedMode ("system") == lang::Mode::german, "gemeinsame Datei: alte Datei nur einmal");
        check (! lang::sharedSettingsChanged(), "gemeinsame Datei: unverändert erkannt");
        Thread::sleep (20);
        shared.replaceWithText (R"({ "appLanguage": "system", "x": 1 })");
        check (lang::sharedSettingsChanged() && lang::loadSharedMode ("de") == lang::Mode::system, "gemeinsame Datei: Änderung einer anderen App");
        shared.deleteFile();
        old.deleteFile();
        check (lang::loadSharedMode ("de") == lang::Mode::german, "ohne Datei: bisherige Einstellung der App");
        lang::setSharedSettingsFileOverride ({});
        dir.deleteRecursively();
    }

    // Release-Texte: Englisch, dann "**Deutsch:**" und der deutsche Teil
    {
        const String both ("## Changes\r\n- **New** look\r\n- Faster start\r\n\r\n**Deutsch:**\r\n- Neues Aussehen\r\n- Schnellerer Start\r\n");
        const String bullet = String::fromUTF8 ("\xe2\x80\xa2 ");
        check (lang::releaseNotesFor (both, false) == "Changes\n" + bullet + "New look\n" + bullet + "Faster start", "Versionshinweise: englischer Teil");
        check (lang::releaseNotesFor (both, true) == bullet + "Neues Aussehen\n" + bullet + "Schnellerer Start", "Versionshinweise: deutscher Teil");
        check (lang::releaseNotesFor ("Bug fixes", true) == "Bug fixes", "Versionshinweise: ohne deutschen Teil auch auf Deutsch Englisch");
        check (lang::releaseNotesFor ("**English:** Fixes\n**Deutsch:** Korrekturen", true) == "Korrekturen"
               && lang::releaseNotesFor ("**English:** Fixes\n**Deutsch:** Korrekturen", false) == "Fixes", "Versionshinweise: Text in der Marker-Zeile");
        check (lang::releaseNotesFor ("Fixes\n\n**Deutsch:**\n\n", true) == "Fixes", "Versionshinweise: leerer deutscher Teil");
    }

    // 2. Quelltext
   #ifdef I18N_SOURCE_DIR
    File folder (argc > 1 ? String (argv[1]) : String (I18N_SOURCE_DIR));
   #else
    if (argc < 2) { std::cout << "Aufruf: I18nTest <Source-Ordner>\n"; return 2; }
    File folder (argv[1]);
   #endif
    if (folder.isDirectory())
        checkSources (folder, { "Lang.h", "Lang.cpp" });
    else
        fail (folder.getFullPathName(), "Ordner nicht gefunden");

    std::cout << (errors == 0 ? "i18n: GRUEN - keine fehlende Uebersetzung\n"
                              : "i18n: ROT - " + std::to_string (errors) + " Fehler\n");
    return errors == 0 ? 0 : 1;
}
