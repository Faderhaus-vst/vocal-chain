// FaderhausApps.h – Zusätze für Vocal Chain und Audio Splitter
// Baut auf FaderhausTheme.h auf (gleiche Farben, gleiche Pillen-Regel). Hier stehen nur die Werte,
// die es in der Faderhaus-App nicht gibt: Pegel, Fader, Zeitleiste, Zeilen, Fenstergrößen.
// Alle Maße in logischen Pixeln bei 100 % Windows-Skalierung.
#pragma once
#include "FaderhausTheme.h"

namespace fh::apps
{
// ── App-Farben (nur für die optionale farbige Icon-Variante; UI bleibt einfarbig) ──
inline const juce::Colour vocalChainColour   { 0xFF4FC3F7 };
inline const juce::Colour audioSplitterColour{ 0xFF36D6C3 };

// ── Zusatzfarben je Modus ───────────────────────────────────────────────
struct AppColours
{
    juce::Colour warnBg, errBg;          // Fläche für Plugin fehlt / startet nicht, Hinweise
    juce::Colour thumb, thumbRing;       // Regler- und Fader-Griff
    juce::Colour segText;                // Text im Segment (nicht gewählt) = textTitle, Gewicht 500

    static const AppColours& get (bool isDark)
    {
        static const AppColours light {
            juce::Colour (0xFFF2C94C).withAlpha (0.16f), juce::Colour (0xFFFF5B4F).withAlpha (0.09f),
            juce::Colour (0xFFFFFFFF), juce::Colour (0xFF25282C).withAlpha (0.18f), juce::Colour (0xFF25282C) };
        static const AppColours dark {
            juce::Colour (0xFFF2C94C).withAlpha (0.10f), juce::Colour (0xFFFF5B4F).withAlpha (0.10f),
            juce::Colour (0xFFE6E8EB), juce::Colour (0xFF000000).withAlpha (0.40f), juce::Colour (0xFFE6E8EB) };
        return isDark ? dark : light;
    }
};

// Pegel (in beiden Modi gleich). Display-Hintergrund = FaderhausTheme::wellTop → wellBottom.
inline const juce::Colour meterGreen  { 0xFF4CC98A };   // bis −12 dBFS
inline const juce::Colour meterYellow { 0xFFF2C94C };   // −12 … −3 dBFS
inline const juce::Colour meterRed    { 0xFFFF5B4F };   // ab −3 dBFS und Clip-LED
inline const juce::Colour meterOff    { juce::Colour (0xFFFFFFFF).withAlpha (0.06f) };   // leere Spur im Display
inline const juce::Colour peakTick    { 0xFFDDE2E7 };
inline const juce::Colour markerInk   { 0xFF10241A };   // Zahl auf grüner/gelber Marke in der Zeitleiste

namespace metrics
{
    // Fenster (Windows 11: Ecken 8, eigene Titelleiste)
    constexpr int vcW = 600, vcH = 560, vcMinH = 480;        // Vocal Chain, Höhe frei ziehbar
    constexpr int asW = 600, asH = 720, asMinH = 560;        // Audio Splitter, Höhe frei ziehbar
    constexpr int titleH = 52, winBtnW = 40, winBtnH = 32, appIconTitle = 28, appIconHeader = 36;
    constexpr int padX = 14;                                 // Seitenrand Vocal Chain
    constexpr int asPadX = 16;                               // Seitenrand Audio Splitter
    constexpr int statusBarH = 36;

    // Kette (Vocal Chain)
    constexpr int chainPad = 6, rowGap = 2;
    constexpr int pluginRowH = 46, inputRowH = 52, addRowH = 40;  constexpr float rowRadius = 10.0f;
    constexpr int gripW = 16, nodeW = 22, colGap = 8;
    constexpr int flowLineW = 2;                             // Signallinie, Farbe = lineStrong
    constexpr int nodeDot = 9, nodeRing = 3;                 // Statuspunkt auf der Linie, Ring in cardBg
    constexpr int inputNode = 22, addNode = 22;
    constexpr int rowMeterW = 64, rowMeterH = 6;
    constexpr int insertLineH = 2, insertDot = 8;
    constexpr int dragOffsetX = 4, dragOffsetY = -2;         // gezogene Zeile: Fläche surface + Schatten 0/10/24

    // Ausgang (Vocal Chain, rechte Spalte)
    constexpr int outColW = 112, outGap = 14;
    constexpr float dbText = 20.0f;
    constexpr int faderW = 26, faderTrackW = 4, faderThumbW = 26, faderThumbH = 12;
    constexpr int meterW = 24, meterPadTop = 14, meterPadX = 4, meterChGap = 3, clipLedW = 6, clipLedH = 5;
    constexpr float meterTopDb = 6.0f, meterBottomDb = -48.0f;   // linear in dB
    constexpr int scaleW = 22;
    constexpr int monitorBtnH = 36;

    // Geräte (Audio Splitter)
    constexpr int deviceRowH = 52;
    constexpr int switchW = 34, switchH = 20, switchKnob = 16;
    constexpr int miniMeterW = 12, miniMeterH = 26;
    constexpr int volumeW = 100, sliderTrack = 4, sliderThumb = 16;
    constexpr int dbColW = 52;
    constexpr int offsetPanelInset = 60;                     // Versatz-Fläche beginnt unter dem Namen
    constexpr int timelineH = 54;  constexpr float timelineFromMs = 28.0f, timelineToMs = 52.0f;
    constexpr int markerD = 18, markerStep = 9;              // Marke, je weiteres Gerät +9 breiter
    constexpr int footerH = 84;

    // Einstellungen (Vocal Chain)
    constexpr int navW = 150, navItemH = 32;  constexpr float navRadius = 7.0f;
    constexpr int settingsRowPadY = 12;

    // Schrift (Source Sans 3)
    constexpr float appTitle = 16.0f, h2 = 18.0f, h3 = 15.0f, rowTitle = 13.5f, small = 12.0f, button = 13.0f, buttonSmall = 12.5f;
}
} // namespace fh::apps
