#pragma once

/*
    Faderhaus-Bausteine für die kleinen Apps (Vocal Chain, Audio Splitter), nach dem Handoff
    „Faderhaus-Apps“ von Claude Design: flach, Pillen ohne Rahmen, Karten nur als Flächen, kein Alu.

    T() = Basis-Tokens (FaderhausTheme.h), A() = Zusatzfarben (FaderhausApps.h), beide für den aktuellen Modus.
    M = Maße der Faderhaus-App (Knöpfe, Segment, Menüs), AM = Maße der kleinen Apps.
*/

#include <juce_gui_basics/juce_gui_basics.h>
#include "DesignSystem.h"
#include "FaderhausApps.h"

namespace fh
{
namespace M = faderhausMetrics;
namespace AM = apps::metrics;

/** Basis-Tokens des aktuellen Modus. */
inline const FaderhausTheme& T() { return FaderhausTheme::get (ds::isDark()); }
/** Zusatzfarben (Hinweise, Griffe) des aktuellen Modus. */
inline const apps::AppColours& A() { return apps::AppColours::get (ds::isDark()); }

/** Source Sans 3 in einem Gewicht, Tabellenziffern auf Wunsch. */
juce::FontOptions sans (float size, ds::Weight weight = ds::Weight::regular, bool tabular = false);

/** Breite eines Textes in einer Schrift. */
float textWidth (const juce::FontOptions&, const juce::String&);

/** Mehrzeilig mit Zeilenhöhe; höchstens maxLines Zeilen, die letzte endet mit "…". Gibt die Höhe zurück. */
float drawWrapped (juce::Graphics&, const juce::String&, const juce::FontOptions&, juce::Colour, juce::Rectangle<float>,
                   int maxLines = 0, float lineHeight = 1.4f, juce::Justification = juce::Justification::topLeft);
/** Höhe, die drawWrapped bräuchte. */
float wrappedHeight (const juce::String&, const juce::FontOptions&, float width, int maxLines = 0, float lineHeight = 1.4f);

/** "Fett. Rest" als ein umbrechender Absatz (Hinweise). Gibt die Höhe zurück. */
float drawBoldLead (juce::Graphics&, const juce::String& bold, const juce::String& rest, float size, juce::Colour boldColour,
                    juce::Colour restColour, juce::Rectangle<float>, juce::Justification = juce::Justification::topLeft);
float boldLeadHeight (const juce::String& bold, const juce::String& rest, float size, float width);

/** Mittelpunkt " · " zwischen Teilen. */
inline juce::String dotSep() { return juce::String::fromUTF8 (" \xc2\xb7 "); }

namespace paint
{
    enum class State { normal, hover, pressed };

    /** Gefüllte Fläche (Zweitknopf, Auswahl, Icon-Knopf): fill / fillHover / fillPress. Kein Rahmen, kein Schatten. */
    void fill (juce::Graphics&, juce::Rectangle<float>, float radius, State);

    /** Hauptaktion: primary / primaryHover / primaryPress. */
    void primary (juce::Graphics&, juce::Rectangle<float>, float radius, State);

    /** Karte: cardBg, Radius 14 (nur Fläche). */
    void card (juce::Graphics&, juce::Rectangle<float>, float radius = 14.0f);

    /** Dunkles Display (Pegel, Zeitleiste): wellTop → wellBottom, in beiden Modi dunkel. */
    void display (juce::Graphics&, juce::Rectangle<float>, float radius);

    /** Statuspunkt (7 px), flach. */
    void statusDot (juce::Graphics&, juce::Point<float> centre, juce::Colour, float size = 7.0f);

    /** Spinner (Status „startet“): Kreisbogen, dreht sich mit der Uhrzeit. */
    void spinner (juce::Graphics&, juce::Point<float> centre, float size, juce::Colour);

    /** Hinweis (Radius 10) mit Punkt links bzw. Icon: neutral hintBg, Warnung warnBg, Fehler errBg. */
    enum class Tone { neutral, warning, error };
    juce::Colour hintBackground (Tone);
    juce::Colour toneColour (Tone);

    /** 1 px Trennlinie (line). */
    void line (juce::Graphics&, float x0, float x1, float y);

    /** Zeilenpegel 64 × 6: Spur fill, Füllung grün, Peak-Strich. */
    void levelBar (juce::Graphics&, juce::Rectangle<float>, float fraction, float peakFraction);

    /** Fokusring: 2 px primary, 2 px Abstand nach außen. */
    void focusRing (juce::Graphics&, juce::Rectangle<float> shape, float radius);

    /** Icon aus dem Designsystem (Raster 20). */
    void icon (juce::Graphics&, ds::Icon, juce::Rectangle<float> area, juce::Colour);

    /** Icon aus SVG-Pfaddaten (viewBox 20, Strich 1,5). */
    void svgIcon (juce::Graphics&, const char* pathData, juce::Rectangle<float> area, juce::Colour, float stroke = 1.5f);

    /** Schwebende Fläche (Menü, Popover, Dialog): surface, Ring 0,5 px, Schatten. */
    void surface (juce::Graphics&, juce::Rectangle<float>, float radius);

    /** Schalter 34 × 20 (Knopf 16): aus fillPress + thumb, an primary + onPrimary. */
    void switchControl (juce::Graphics&, juce::Rectangle<float> area, bool on, State);

    /** Schieberegler: Spur 4, Füllung bis zum Wert, Griff 16 (thumb + Ring). zeroTick: Strich bei 0 dB (0..1, <0 = keiner). */
    void slider (juce::Graphics&, juce::Rectangle<float> area, float fraction, float zeroTick, bool enabled, bool focused);

    /** App-Icon (Kachel in den Farben des Faderhaus-Logos, Zeichen in Kappenweiß). */
    enum class App { vocalChain, audioSplitter };
    void appIcon (juce::Graphics&, juce::Rectangle<float>, App);

    /** Fensterknöpfe Minimieren + Schließen (je 40 × 32) oben rechts. hover/down: Index 0/1 oder -1. */
    void windowButtons (juce::Graphics&, juce::Rectangle<int> bounds, int hover = -1, bool down = false);
}

//==============================================================================
// Eigenschaften für TextButtons (Variante über ds::variantProperty: primary / secondary / quiet / negative / link)

inline const juce::Identifier iconProperty     { "fh-icon" };        // int (ds::Icon) vor dem Text
inline const juce::Identifier svgIconProperty  { "fh-svg-icon" };    // String (SVG-Pfad, viewBox 20) vor dem Text
inline const juce::Identifier smallProperty    { "fh-small" };       // 28 hoch, 12,5 px
inline const juce::Identifier progressProperty { "fh-progress" };    // float 0..1: Download läuft (ersetzt den Knopf)

inline void setIcon (juce::Button& b, ds::Icon i)           { b.getProperties().set (iconProperty, (int) i); b.repaint(); }
inline void setSvgIcon (juce::Button& b, const char* d)     { b.getProperties().set (svgIconProperty, juce::String (d)); b.repaint(); }
inline void clearIcon (juce::Button& b)                     { b.getProperties().remove (iconProperty); b.getProperties().remove (svgIconProperty); b.repaint(); }
inline void makeSmall (juce::Button& b, bool small = true)  { b.getProperties().set (smallProperty, small); b.repaint(); }
inline void makeLink (juce::Button& b)                      { b.getProperties().set (ds::variantProperty, "link"); b.repaint(); }
inline void setProgress (juce::Button& b, float p)          { if (p < 0.0f) b.getProperties().remove (progressProperty);
                                                              else b.getProperties().set (progressProperty, p); b.repaint(); }

/** Ideale Breite eines Knopfs nach Text, Icon und Padding. */
int idealButtonWidth (juce::Button&);

/** Knopfhöhe nach Größe (32 bzw. 28). */
inline int buttonHeight (const juce::Button& b) { return (bool) b.getProperties()[smallProperty] ? M::ctlSmallH : M::ctlH; }

//==============================================================================
/** Runder Icon-Knopf (32 / 28 / 24): "filled" mit Fläche fill, sonst "clear" (ohne Fläche, hover fillSoft). */
class IconButton : public juce::Button
{
public:
    IconButton (const juce::String& tooltip, ds::Icon icon, bool filled = true);

    void setIcon (ds::Icon i)            { icon = i; svg = nullptr; repaint(); }
    void setSvgIcon (const char* d)      { svg = d; repaint(); }
    void setFilled (bool b)              { filled = b; repaint(); }
    void setIconSize (float s)           { iconSize = s; repaint(); }
    void setInk (juce::Colour c)         { ink = c; hasInk = true; repaint(); }
    void clearInk()                      { hasInk = false; repaint(); }
    /** Fläche dauerhaft wie hover (z. B. aufgeklappt). */
    void setActive (bool b)              { active = b; repaint(); }

    void paintButton (juce::Graphics&, bool over, bool down) override;

private:
    ds::Icon icon;
    const char* svg = nullptr;
    bool filled = true, hasInk = false, active = false;
    juce::Colour ink;
    float iconSize = 18.0f;
};

//==============================================================================
/** Icon für Menüzeilen (PopupMenu::Item::image): das LookAndFeel zeichnet es in der Zeilenfarbe. */
class MenuIcon : public juce::Drawable
{
public:
    explicit MenuIcon (ds::Icon i, bool dangerous = false) : icon (i), danger (dangerous) {}

    std::unique_ptr<juce::Drawable> createCopy() const override { return std::make_unique<MenuIcon> (icon, danger); }
    juce::Rectangle<float> getDrawableBoundsUntransformed() const override { return { 0.0f, 0.0f, 20.0f, 20.0f }; }
    juce::Path getOutlineAsPath() const override { return {}; }
    bool hitTest (juce::Point<float>) const override { return false; }
    void paint (juce::Graphics& g) const override { draw (g, getDrawableBoundsUntransformed(), juce::Colours::grey); }

    void draw (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour c) const { paint::icon (g, icon, area, c); }
    bool isDangerous() const { return danger; }

private:
    ds::Icon icon = ds::Icon::plus;
    bool danger = false;
};

/** Menüzeile mit Icon; extra = Wert rechts. */
void addMenuItem (juce::PopupMenu&, int id, const juce::String& text, ds::Icon, bool enabled = true, bool ticked = false,
                  const juce::String& extra = {}, bool danger = false);

/** Menü öffnen (als Kind von overlayHost, damit es mit ins Seitenbild kommt). */
void showMenu (juce::PopupMenu&, juce::Component* target, std::function<void (int)> done, int minWidth = M::menuMinW);

/** Hier öffnen Menüs (der Fensterinhalt). */
inline juce::Component* overlayHost = nullptr;

//==============================================================================
// Icons aus dem Handoff, die das Designsystem nicht hat (viewBox 20, Strich 1,5)
namespace icons
{
    inline constexpr const char* grip      = "M7.5 5h.01 M12.5 5h.01 M7.5 10h.01 M12.5 10h.01 M7.5 15h.01 M12.5 15h.01";
    inline constexpr const char* arrowLeft = "M16 10H4 M8 6l-4 4 4 4";
    inline constexpr const char* download  = "M10 3.5v9 M6.5 9L10 12.5 13.5 9 M4 16.5h12";
    inline constexpr const char* window    = "M3.5 4.5h13v11h-13z M3.5 8h13";
    inline constexpr const char* contrast  = "M10 3.5a6.5 6.5 0 1 0 0 13a6.5 6.5 0 1 0 0-13z M10 3.5v13";
    inline constexpr const char* grid      = "M4 4h4.5v4.5H4z M11.5 4H16v4.5h-4.5z M4 11.5h4.5V16H4z M11.5 11.5H16V16h-4.5z";
    inline constexpr const char* updateCircle = "M10 3.5a6.5 6.5 0 1 0 0 13a6.5 6.5 0 1 0 0-13z M10 6.5v6 M7.5 10L10 12.5 12.5 10";
    inline constexpr const char* folder    = "M3 6a1 1 0 0 1 1-1h3.5l1.5 1.5h6a1 1 0 0 1 1 1V14a1 1 0 0 1-1 1H4a1 1 0 0 1-1-1z";
    inline constexpr const char* mic       = "M10 3a2.5 2.5 0 0 0-2.5 2.5v4a2.5 2.5 0 0 0 5 0v-4A2.5 2.5 0 0 0 10 3z M5.5 9.5a4.5 4.5 0 0 0 9 0 M10 14v3";
    inline constexpr const char* info      = "M10 3.5a6.5 6.5 0 1 0 0 13a6.5 6.5 0 1 0 0-13z M10 9v4.5 M10 6.5h.01";
}
}
