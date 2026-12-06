#pragma once

/*
    Bausteine von Vocal Chain im Faderhaus-Look (Handoff „Faderhaus-Apps“ §2, §3):
    Auswahlfeld, Segment, Ausgangs-Fader, Stereo-Display mit Clip-LEDs, Skala, Abhören-Knopf, Statuszeile.

    Farben aus FaderhausTheme / FaderhausApps (fh::T(), fh::A()), Maße aus fh::AM.
*/

#include <juce_audio_basics/juce_audio_basics.h>
#include "FhKit.h"
#include "../Lang.h"

namespace vc
{
namespace AM = fh::apps::metrics;
namespace M = fh::faderhausMetrics;
using fh::T;

/** Zahl mit Nachkommastellen, auf Deutsch mit Komma. */
juce::String decimal (double value, int places);
/** "0,0 dB", "−4,5 dB", "+1,5 dB", "−∞ dB" (echtes Minus U+2212). */
juce::String formatDb (double db, double minusInfinityBelow = -59.95);
/** Echtes Minus statt Bindestrich. */
juce::String realMinus (const juce::String&);

/** Pegel (linear) -> Anteil 0..1 für die Zeilenpegel (−60 … 0 dB). */
float levelFraction (float linear);

/** Skala der Ausgangsanzeige, linear in dB: Anteil von oben (0 = +6 dB, 1 = −48 dB). */
float meterFractionFromTop (float db);

/** Glättung für Anzeigen: schnell hoch, 24 dB/s runter, Peak hält 1,5 s. */
struct LevelFollower
{
    float level = 0.0f, peak = 0.0f;
    double holdTime = 0.0;

    void push (float value, double dt);
    void reset() { level = peak = 0.0f; holdTime = 0.0; }
};

//==============================================================================
namespace draw
{
    /** Statuszeile: Punkt 7 + Teile mit " · " getrennt (13, textLabel). Gibt die rechte Kante zurück. */
    float statusLine (juce::Graphics&, juce::Rectangle<float>, juce::Colour dot, const juce::StringArray& parts, juce::Colour textColour);
}

//==============================================================================
/** Auswahlfeld (Handoff §2): gefüllt, Radius 9, 34 hoch (Titelleiste 32). "Wert" fett, " · Zusatz" textLabel. */
class SelectField : public juce::Component,
                    public juce::SettableTooltipClient
{
public:
    SelectField();

    void clear();
    void addItem (int id, const juce::String& value, const juce::String& extra = {}, bool enabled = true);
    void addSectionHeader (const juce::String&);
    void addSeparator();

    void setSelectedId (int id, juce::NotificationType = juce::dontSendNotification);
    int getSelectedId() const noexcept { return selectedId; }

    /** Text, wenn nichts gewählt ist. */
    void setPlaceholder (const juce::String& value, const juce::String& extra = {});
    /** Feste Anzeige unabhängig von der Auswahl (z. B. Preset "Kein Preset · ungespeicherte Kette"). */
    void setDisplay (const juce::String& value, const juce::String& extra);

    void setError (bool b)  { error = b; repaint(); }

    std::function<void()> onBeforeOpen;
    std::function<void (int id)> onChange;

    void showMenu();

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { repaint(); }
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override   { repaint(); }

private:
    struct Item { int id = 0; juce::String value, extra; bool header = false, separator = false, enabled = true; };
    std::vector<Item> items;
    int selectedId = 0;
    juce::String placeholderValue, placeholderExtra, fixedValue, fixedExtra;
    bool hasFixed = false, error = false, menuOpen = false;
};

//==============================================================================
/** Segment (wie in der Faderhaus-App): Spur fill 34, gewählt segSelected, Text textTitle 500 / gewählt 600. */
class Segment : public juce::Component
{
public:
    Segment();

    void setOptions (const juce::StringArray&);
    void setSelected (int index, juce::NotificationType = juce::dontSendNotification);
    int getSelected() const noexcept { return selected; }

    int idealWidth() const;

    std::function<void (int)> onChange;

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override   { repaint(); }

private:
    juce::Rectangle<float> tabArea (int index) const;
    int tabAt (juce::Point<float>) const;
    float tabWidth (int index) const;

    juce::StringArray options;
    int selected = 0, hover = -1;
};

//==============================================================================
/** Ausgangs-Fader: Spur 4, Griff 26 × 12. Doppelklick = 0 dB. Skala wie das Display (+6 … −48 linear). */
class Fader : public juce::Component,
              public juce::SettableTooltipClient
{
public:
    Fader();

    void setRange (double minDb, double maxDb) { lo = minDb; hi = maxDb; }
    void setValue (double db, juce::NotificationType = juce::sendNotificationSync);
    double getValue() const noexcept { return value; }

    /** y (lokal) für +6 dB und −48 dB, damit 0 dB auf der Skala liegt. */
    void setScale (float yAtPlus6, float yAtMinus48) { yTop = yAtPlus6; yBottom = yAtMinus48; repaint(); }

    std::function<void()> onValueChange;

    float thumbCentreY (double db) const;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override   { repaint(); }

private:
    double dbForY (float y) const;

    double lo = -60.0, hi = 12.0, value = 0.0;
    float yTop = 20.0f, yBottom = 300.0f;
    float dragOffset = 0.0f;
};

//==============================================================================
/** Stereo-Display (24 breit, in beiden Modi dunkel): Clip-LEDs, zwei Balken, Peak-Strich. Klick setzt zurück. */
class StereoMeter : public juce::Component,
                    public juce::SettableTooltipClient
{
public:
    void setLevels (float leftLinear, float rightLinear, double secondsSinceLast);
    /** Nur für Seitenbilder: Pegel/Peak in dB direkt setzen. */
    void setDemo (float leftDb, float rightDb, float leftPeakDb, float rightPeakDb, bool clipLeft = false, bool clipRight = false);

    /** Bereich der Balken (+6 oben, −48 unten). */
    juce::Rectangle<float> barsArea() const;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    std::array<LevelFollower, 2> ch;
    std::array<bool, 2> clipped {};
};

/** dB-Skala neben dem Display: +6, 0, −6, −12, −24, −36, −48 (12, textLabel, rechtsbündig). */
class MeterScale : public juce::Component
{
public:
    explicit MeterScale (StereoMeter& m) : meter (m) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;

private:
    StereoMeter& meter;
};

//==============================================================================
/** Abhören (Pille 36): aus = fill "Abhören aus", an = primary "Abhören an". */
class MonitorButton : public juce::Button
{
public:
    MonitorButton();
    void paintButton (juce::Graphics&, bool over, bool down) override;
};
}
