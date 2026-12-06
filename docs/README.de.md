# Vocal Chain – kleiner VST3-Host für die Stimme

Mikrofon → VST3-Plugins (Kette) → Ausgang, den Discord, OBS usw. als Mikrofon benutzen können.

**Programm:** `build\VocalChainHost_artefacts\Release\Vocal Chain.exe`
(Die .exe läuft eigenständig und kann an einen beliebigen Ort kopiert werden.)

## Bedienung

| Element | Funktion |
|---|---|
| Preset-Liste (oben) | Gespeicherte Ketten laden |
| Disketten-Symbol | Speichern, Speichern unter …, Überschreiben, Löschen (Neue leere Kette, Preset laden …, Preset-Ordner öffnen stehen in der Preset-Auswahl) |
| Regler-Symbol | Einstellungen im selben Fenster (Zurück-Pfeil oder Esc): Audio, Plugins, Fenster, Darstellung, Update |
| **Plugin hinzufügen** (letzte Zeile, „+“) | Plugin aus den gescannten Ordnern in die Kette laden |
| Klick auf eine Zeile | Plugin-Oberfläche öffnen |
| Power / ✕ | Plugin umgehen (Bypass) / entfernen; Hover zeigt ▲ ▼ zum Verschieben |
| Griff (6 Punkte) | Zeile ziehen = Reihenfolge ändern; alternativ Alt + ↑/↓ auf der fokussierten Zeile |
| Pegel-Balken | Pegel nach jedem Plugin, oben in der Mikrofon-Zeile der Eingangspegel |
| Fader | Ausgangslautstärke (Doppelklick = 0 dB) |
| Pegelanzeige | Ausgangspegel, rote LED = Übersteuerung (Klick setzt zurück) |
| Abhören-Knopf | Abhören: du hörst dich selbst (an = Knopf gefüllt + Hinweis oben in der Kette mit „Aus“) |

Die aktuelle Kette wird automatisch gespeichert (beim Beenden und alle 30 Sekunden) und beim nächsten Start wieder geladen.

## Einrichtung für Discord / OBS (VB-CABLE)

Damit andere Programme den bearbeiteten Sound als Mikrofon sehen, brauchst du ein virtuelles Audiokabel:

1. **VB-CABLE** installieren (kostenlos): <https://vb-audio.com/Cable/> → danach neu starten.
2. In Vocal Chain → Einstellungen → Audio → **Für andere Programme**: `CABLE Input (VB-Audio Virtual Cable)` wählen
   (beim ersten Start passiert das automatisch). „Exklusiv – nicht im Desktop-Ton“ eingeschaltet lassen.
3. In Discord/OBS als Mikrofon **„CABLE Output“** wählen.
4. **Abhören über**: das Windows-Standardgerät (Standard bei neuen Installationen, folgt Änderungen in Windows)
   oder ein beliebiges Wiedergabegerät (Kopfhörer, Boxen) – hörbar nur, wenn „Abhören“ an ist.

Wege des Signals:

| Ausgang | bekommt die Stimme |
|---|---|
| Für andere Programme (VB-CABLE) | immer |
| Abhören über (Kopfhörer/Boxen) | nur mit „Abhören an“ |
| Ausgang des Treibers (nur ASIO, wenn als „Abhören über“ gewählt) | nur mit „Abhören an“ |

**Warum die Stimme früher im Stream doppelt war:** Programme, die beim Streamen den Ton aller Apps aufnehmen
(Discord-Bildschirmübertragung mit Ton, OBS-Anwendungsaudio, Xbox Game Bar), schneiden alles mit, was ein Programm
normal (geteilt) ausgibt – auch auf ein virtuelles Kabel. So kam die Stimme einmal als Mikrofon und einmal als App-Ton an.
Exklusiv ausgegeben kann sie kein anderes Programm mitschneiden. Vocal Chain warnt in den Einstellungen und in der
Statuszeile, wenn der Ausgang geteilt läuft oder ein hörbares Gerät als Mikrofon-Ausgang gewählt ist.

## Latenz so klein wie möglich

Die App fügt **keine** eigene Latenz hinzu: Die Plugins laufen direkt im Audio-Callback des Geräts, ohne
Zwischenpuffer. Die Latenz kommt nur vom Audiotreiber (Puffergröße) und von Plugins mit Lookahead.
Beides steht unten in der Statuszeile.

- **Beste Wahl: ASIO** (Treiber des Audio-Interfaces, z. B. „Yamaha Steinberg USB Driver“).
  Danach unter Einstellungen → Audio den Typ **ASIO** wählen und die Puffergröße auf 64–128 Samples
  stellen (≈ 3–6 ms).
- Ohne ASIO: „Windows Audio (Exclusive Mode)“ ist meist schneller als „Low Latency Mode“.
- Hinweis: Der Weg zu VB-CABLE und zum Abhör-Gerät hat einen kleinen Puffer (1 Block), damit zwei Geräte
  mit unterschiedlichen Taktgebern zusammen laufen. Abhören über den ASIO-Treiber-Ausgang hat diesen Puffer nicht.

## Plugins

- Unterstützt werden **VST3** (`.vst3`) und **VST2** (`.dll`, nur 64-Bit). Gibt es ein Plugin in beiden
  Formaten, steht im Menü „(VST)“ bzw. „(VST3)“ dahinter; in der Kette steht bei VST2 „VST2“ neben dem Hersteller.
- Einstellungen → Plugins → **Plugin-Ordner**: beliebig viele Ordner (VST3 und VST2, mit Unterordnern);
  „Ordner scannen“ liest alle ein, „Aus Faderhaus übernehmen“ nimmt die Plugins, die die Faderhaus-App gefunden hat.
  Beim ersten Start ohne Faderhaus werden die üblichen VST3- und VST2-Ordner gescannt.
- 32-Bit-Plugins (.dll) kann eine 64-Bit-App nicht laden; sie erscheinen nach dem Scan als „failed“.
- Plugins, die beim Scannen abstürzen, landen automatisch auf einer Sperrliste.
- Stürzt ein Plugin beim Laden der Kette ab, lädt die App die Kette beim nächsten Start nicht automatisch
  (Sicherung: `LastChain.backup.xml`).

Einstellungen, Presets (`*.vchain`) und Plugin-Liste liegen in `%APPDATA%\VocalChainHost`.

## Updates

Die App sucht beim Start (und alle 6 Stunden) im öffentlichen Repo
[Faderhaus-vst/vocal-chain](https://github.com/Faderhaus-vst/vocal-chain) nach einem neueren Release – ohne Token.
Ist eins da, erscheint unten in der Statuszeile **Update auf …** (und unter Einstellungen → Update „Jetzt aktualisieren“):
Die neue .exe wird geladen, gegen die alte getauscht und die App startet neu. Presets und Einstellungen bleiben erhalten.
Installiert und aktualisiert wird Vocal Chain auch über die Faderhaus-App (Release-Datei `VocalChain.exe`).

**Wichtig:** Die App muss in einem Ordner liegen, in den du schreiben darfst
(z. B. `%LOCALAPPDATA%\Programs\Vocal Chain`), nicht unter `C:\Program Files`.

### Neue Version veröffentlichen

```bash
.\release.ps1 1.0.1 "What is new" "Was ist neu"
```

Das Skript setzt die Nummer in `VERSION`, committet alle Änderungen, erstellt den Tag `v1.0.1` und pusht.
Gebaut wird lokal (Release-Build, Tests grün), das Release bekommt die Datei `VocalChain.exe`.

## Sprache / Language

Englisch und Deutsch. Standard wie in der Faderhaus-App: **folgt Windows** (deutsches Windows → Deutsch, sonst Englisch).
Unter Einstellungen → Darstellung → **Sprache** lässt sich fest **English** oder **Deutsch** wählen; der Wechsel gilt sofort, ohne Neustart.
Gespeichert wird die Wahl in der gemeinsamen Datei `%APPDATA%\Faderhaus\settings.json` (Schlüssel `appLanguage`) –
sie gilt damit auch für Audio Splitter. Eine Datei aus dem früheren Ordner wird beim ersten Start einmal übernommen.
Texte stehen im Quelltext als `L ("Deutsch", "English")` (`Source/Lang.h`). Prüfung „keine fehlende Übersetzung“:
`build\VocalChainI18nTest_artefacts\Release\VocalChainI18nTest.exe` (auch im Release-Workflow).
Für Bilder/Tests: `--syslang de|en` (tut so, als wäre Windows so eingestellt) und `--lang system|en|de` (nur dieser Start).

## Selbst bauen

Voraussetzungen: Visual Studio 2022 Build Tools (C++), CMake ≥ 3.22. JUCE ist ein Git-Submodul in `libs/JUCE`.

```bash
git clone --recurse-submodules https://github.com/Faderhaus-vst/vocal-chain.git
```

```bash
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Entwickler-Test: `"Vocal Chain.exe" --selftest "<Pfad zur .vst3>" --out "<Ordner>"` lädt ein Plugin,
prüft Speichern/Laden und schreibt `selftest.txt` + `selftest.png` (nutzt einen eigenen Einstellungsordner).

## Lizenz-Hinweis

Gebaut mit dem JUCE-Framework (AGPLv3 oder kommerzielle JUCE-Lizenz). Vocal Chain selbst steht unter der AGPLv3 (siehe `LICENSE`).

VST2-Unterstützung nutzt **FST** (`libs/FST`, https://git.iem.at/zmoelnig/FST), einen freien Nachbau der
VST2-Schnittstelle unter **GPLv3**, weil Steinberg das VST2-SDK nicht mehr herausgibt. Beim Konfigurieren
erzeugt CMake eine korrigierte Kopie von `fst.h` (drei Strukturgrößen, Details in `CMakeLists.txt`) – ohne
diese Korrekturen stürzen VST2-Plugins beim Laden ab. „VST“ ist eine Marke der Steinberg Media Technologies GmbH.

## Seitenbilder (Entwicklung)

`"Vocal Chain.exe" --theme light|dark --lang de|en --demo <zustand> --snapshot bild.png` zeigt einen Zustand ohne echte
Plugins und Geräte (`chain`, `monitor`, `missing`, `failed`, `empty`, `add`); mit `--settings audio|plugins|window|appearance|update`
die Einstellungen. Der Demo-Modus speichert nichts.

Die Oberfläche folgt dem Design-Handoff „Faderhaus-Apps“ (flach, wie die Faderhaus-App): Tokens in
`Source/ui/FaderhausTheme.h` und `Source/ui/FaderhausApps.h`, Zeichen-Helfer und LookAndFeel in `Source/ui/FhKit.*` und
`Source/ui/FhLookAndFeel.*` (gleiche Dateien wie in Audio Splitter), App-Bausteine in `Source/ui/AppWidgets.*`.
