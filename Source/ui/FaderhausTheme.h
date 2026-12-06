// FaderhausTheme.h – Basis-Tokens der Faderhaus-App (Handoff von Claude Design, unverändert übernommen)
// Neuer Look: kein Alu, keine Bürstung, keine Gravur. Flach, ruhig, Apple-artig.
// Nur vier Markenfarben: Graphit #232528, Graphit hell #4A4D53, Kappe #E6E8EB, Tinte #25282C.
// Alle übrigen Werte sind Abstufungen (Deckkraft) dieser vier. Einzige echte Farben: Produktfarben und Status.
// Hell und Dunkel haben identische Geometrie, nur get (isDark) wechselt.
#pragma once
#include <juce_graphics/juce_graphics.h>

namespace fh
{
struct FaderhausTheme
{
    // Marke (fest)
    static constexpr juce::uint32 graphit = 0x232528, graphitHell = 0x4A4D53, kappe = 0xE6E8EB, tinte = 0x25282C;

    // Rahmen: Leiste links eigene Fläche, Kopfzeile + Inhalt sind EINE Fläche
    juce::Colour sidebarBg, sidebarLine, contentBg;

    // Text
    juce::Colour textTitle, textBody, textLabel;            // textLabel = leise Schrift, Labels, Metadaten, Icons

    // Karten und Linien
    juce::Colour cardBg, line, lineStrong;

    // Bedienelemente (alle ohne Rahmen und ohne Schatten, Form nur durch Füllung)
    juce::Colour fill, fillHover, fillPress, fillSoft;      // Zweitknopf, Pille, Chip, Icon-Knopf, Umschalter, Suche, Eingabe, Wertfeld
    juce::Colour navSelected;                               // gewählter Leisteneintrag
    juce::Colour segSelected, segSelectedShadow;            // gewählter Teil im Segment-Umschalter
    juce::Colour primary, primaryHover, primaryPress, onPrimary;   // Hauptaktion, Chip an, Umschalter an, Fokusring, Zähler
    juce::Colour dangerInk;                                 // gefährliche Aktion (nur Schrift)

    // Schwebende Flächen: Menüs, Glocken-Fenster, Dialog
    juce::Colour surface, surfaceRing, surfaceShadow, scrim;
    juce::Colour noticeBg, hintBg;                          // Update-Banner, Hinweisbox

    // Dunkle Displays (Produktbilder, Kacheln, Hero, Collage) – in BEIDEN Modi dunkel
    juce::Colour wellTop, wellBottom;
    juce::Colour readout { 0xFFDDE2E7 }, placeholderOnWell { 0xFF8C949E };

    // Status-Punkte (6 px) – gleich in beiden Modi
    juce::Colour statusOk  { 0xFF4CC98A };   // installiert, aktuell
    juce::Colour statusUpd { 0xFFF2C94C };   // Update verfügbar
    juce::Colour statusErr { 0xFFFF5B4F };   // Fehler

    // Fenster
    juce::Colour windowRing { juce::Colour (0x40000000) }, windowShadow { juce::Colour (0x4D000000) };

    static const FaderhausTheme& get (bool isDark)
    {
        static const FaderhausTheme light = makeLight(), dark = makeDark();
        return isDark ? dark : light;
    }

private:
    static juce::Colour c (juce::uint32 rgb)              { return juce::Colour (0xFF000000 | rgb); }
    static juce::Colour a (juce::uint32 rgb, float alpha) { return juce::Colour (0xFF000000 | rgb).withAlpha (alpha); }

    static FaderhausTheme makeLight()
    {
        FaderhausTheme t;
        t.sidebarBg = c (0xEFF0F2);       t.sidebarLine = a (tinte, 0.09f);   t.contentBg = c (0xFFFFFF);
        t.textTitle = c (tinte);          t.textBody = c (0x33363B);          t.textLabel = c (0x6B6E74);
        t.cardBg = c (0xF5F6F7);          t.line = a (tinte, 0.09f);          t.lineStrong = a (tinte, 0.14f);
        t.fill = a (tinte, 0.065f);       t.fillHover = a (tinte, 0.10f);     t.fillPress = a (tinte, 0.14f);   t.fillSoft = a (tinte, 0.04f);
        t.navSelected = a (tinte, 0.085f);
        t.segSelected = c (0xFFFFFF);     t.segSelectedShadow = a (0x000000, 0.12f);
        t.primary = c (tinte);            t.primaryHover = c (0x33363B);      t.primaryPress = c (0x1A1C1F);    t.onPrimary = c (0xFFFFFF);
        t.dangerInk = c (0xC4352A);
        t.surface = c (0xFFFFFF);         t.surfaceRing = a (tinte, 0.14f);   t.surfaceShadow = a (0x000000, 0.18f); t.scrim = a (tinte, 0.38f);
        t.noticeBg = c (0xFFFFFF);        t.hintBg = a (tinte, 0.05f);
        t.wellTop = c (0x101215);         t.wellBottom = c (0x1B1E22);
        return t;
    }

    static FaderhausTheme makeDark()
    {
        FaderhausTheme t;
        t.sidebarBg = c (graphit);        t.sidebarLine = a (kappe, 0.08f);   t.contentBg = c (0x1C1D1F);
        t.textTitle = c (kappe);          t.textBody = c (0xD3D5D9);          t.textLabel = c (0x9C9FA5);
        t.cardBg = c (0x27292C);          t.line = a (kappe, 0.08f);          t.lineStrong = a (kappe, 0.13f);
        t.fill = a (kappe, 0.08f);        t.fillHover = a (kappe, 0.12f);     t.fillPress = a (kappe, 0.16f);   t.fillSoft = a (kappe, 0.05f);
        t.navSelected = a (kappe, 0.10f);
        t.segSelected = c (graphitHell);  t.segSelectedShadow = a (0x000000, 0.35f);
        t.primary = c (kappe);            t.primaryHover = c (0xF2F3F5);      t.primaryPress = c (0xD3D6DA);    t.onPrimary = c (graphit);
        t.dangerInk = c (0xFF7A70);
        t.surface = c (0x1C1D1F);         t.surfaceRing = a (kappe, 0.13f);   t.surfaceShadow = a (0x000000, 0.35f); t.scrim = a (0x000000, 0.55f);
        t.noticeBg = c (0x3A3D42);        t.hintBg = a (0x000000, 0.18f);
        t.wellTop = c (0x08090A);         t.wellBottom = c (0x121417);
        return t;
    }
};

// Maße in logischen Pixeln (bei 1280 × 860). Hell und Dunkel identisch.
// Maße der großen App; die kleinen Apps nutzen davon nur Knöpfe, Segment, Menüs und Schrift.
namespace faderhausMetrics
{
    // Fenster
    constexpr int   windowW = 1280, windowH = 860;          constexpr float windowRadius = 12.0f;
    constexpr int   sidebarW = 224, headerH = 56, winBtnW = 46, winBtnH = 32;
    constexpr int   sidebarPadX = 10, sidebarPadTop = 16, sidebarPadBottom = 16;
    constexpr int   logoBoxH = 44, logoH = 32, logoW = 149, logoPadX = 8, logoBottom = 14;   // Wortbildmarke als ein Pfad
    constexpr int   headerPadLeft = 8, headerPadRight = 156, headerGap = 10;
    constexpr int   pagePadTop = 18, pagePadX = 32, pagePadBottom = 32, sectionGap = 24;    // Inhalt OHNE Eckradius, keine Kante

    // Leiste
    constexpr int   sideLabelSize = 12;                     // „Bibliothek“: 12 px SemiBold, normale Schreibweise
    constexpr int   navH = 32, navPadX = 10, navIcon = 17, navGap = 10;  constexpr float navRadius = 7.0f;

    // Suche, Eingabe, Wertfeld (gefüllt, ohne Rahmen)
    constexpr int   searchH = 36, searchMaxW = 640, searchPadL = 14, searchPadR = 8;  constexpr float searchRadius = 9.0f, kbdRadius = 5.0f;
    constexpr int   inputH = 34, inputPadX = 12;                                      constexpr float inputRadius = 9.0f;
    constexpr float valueRadius = 6.0f;                                               // Pfade, Versionen in Feldern (Einstellungen)

    // Bedienelemente – EINE Form für alle: Pille, Radius = Höhe / 2, kein Rahmen, kein Schatten
    constexpr int   ctlH = 32, ctlSmallH = 28;
    constexpr int   btnPadX = 14, btnSmallPadX = 11, btnIcon = 14, btnGap = 8;
    constexpr int   iconBtn = 32, iconBtnSmall = 28;        // rund
    constexpr int   pillPadL = 11, pillPadR = 9;            // Filter-Pille, 32 hoch
    constexpr int   chipPadX = 12;                          // Chip, 28 hoch
    constexpr int   badgeH = 15, badgeMinW = 15;            // Zähler an der Glocke, gefüllt primary
    constexpr int   statusDot = 6;
    constexpr int   focusRing = 2, focusGap = 2;

    // Segment-Umschalter (Alle Produkte · Meine Produkte · Updates)
    constexpr int   segTrackH = 34, segPad = 2, segTabH = 30, segTabPadX = 14, segGap = 2;
    constexpr float segTrackRadius = 9.0f, segTabRadius = 7.0f;

    // Karten
    constexpr float cardRadius = 14.0f, displayRadius = 10.0f;
    constexpr int   productImageH = 116;

    // Schwebende Flächen
    constexpr float menuRadius = 12.0f, menuRowRadius = 6.0f;  constexpr int menuPad = 4, menuRowH = 30, menuMinW = 200;
    constexpr int   dialogW = 460;                          constexpr float dialogRadius = 12.0f;
    constexpr int   popoverW = 380;                         constexpr float popoverRadius = 12.0f;
    constexpr int   bannerH = 46;                           constexpr float bannerRadius = 9.0f;
    constexpr float hintRadius = 12.0f;

    // Schrift (Source Sans 3)
    constexpr float h1Size = 30.0f, h1Tracking = -0.6f;     // Bold 700
    constexpr float h2Size = 20.0f, h2Tracking = -0.2f;     // Bold 700
    constexpr float labelSize = 12.5f;                      // SemiBold 600, KEINE Großbuchstaben, keine Sperrung
    constexpr float navText = 14.0f, btnText = 13.0f, btnSmallText = 12.5f, segText = 13.5f, pillText = 13.0f;
}
} // namespace fh
