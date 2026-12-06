#include "AppWidgets.h"

using namespace juce;

namespace vc
{
//==============================================================================
String decimal (double v, int places)
{
    auto s = String (v, places);
    return lang::isGerman() ? s.replaceCharacter ('.', ',') : s;
}

String realMinus (const String& s)
{
    return s.replace ("-", String::fromUTF8 ("\xe2\x88\x92"));
}

String formatDb (double db, double minusInfinityBelow)
{
    const String minus = String::fromUTF8 ("\xe2\x88\x92");
    if (db <= minusInfinityBelow)
        return minus + String::fromUTF8 ("\xe2\x88\x9e dB");

    const double r = std::round (db * 10.0) / 10.0;
    if (std::abs (r) < 0.05)
        return decimal (0.0, 1) + " dB";
    return (r < 0.0 ? minus : String ("+")) + decimal (std::abs (r), 1) + " dB";
}

float levelFraction (float linear)
{
    const auto db = Decibels::gainToDecibels (linear, -60.0f);
    return jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
}

float meterFractionFromTop (float db)
{
    return (AM::meterTopDb - db) / (AM::meterTopDb - AM::meterBottomDb);
}

void LevelFollower::push (float v, double dt)
{
    const float fall = (float) std::pow (10.0, -24.0 * dt / 20.0);
    level = jmax (v, level * fall);
    if (v >= peak) { peak = v; holdTime = 0.0; }
    else if ((holdTime += dt) > 1.5) peak *= fall;
}

//==============================================================================
namespace draw
{
    float statusLine (Graphics& g, Rectangle<float> r, Colour dot, const StringArray& parts, Colour textColour)
    {
        fh::paint::statusDot (g, { r.getX() + 3.5f, r.getCentreY() }, dot);
        float x = r.getX() + 7.0f + 8.0f;
        const auto f = fh::sans (12.0f);
        g.setFont (Font (f));

        for (int i = 0; i < parts.size(); ++i)
        {
            if (i > 0)
            {
                const auto sep = String::fromUTF8 ("\xc2\xb7");
                const float w = fh::textWidth (f, sep);
                x += 8.0f;
                g.setColour (T().textLabel);
                g.drawText (sep, Rectangle<float> (x, r.getY(), w + 1.0f, r.getHeight()), Justification::centredLeft, false);
                x += w + 8.0f;
            }

            const float w = jmin (fh::textWidth (f, parts[i]) + 1.0f, jmax (0.0f, r.getRight() - x));
            g.setColour (textColour);
            g.drawText (parts[i], Rectangle<float> (x, r.getY(), w, r.getHeight()), Justification::centredLeft, true);
            x += w;
        }
        return x;
    }
}

//==============================================================================
SelectField::SelectField()
{
    setWantsKeyboardFocus (true);
    setMouseCursor (MouseCursor::PointingHandCursor);
    setPaintingIsUnclipped (true);
}

void SelectField::clear()                            { items.clear(); }
void SelectField::addSectionHeader (const String& s) { Item i; i.header = true; i.value = s; items.push_back (i); }
void SelectField::addSeparator()                     { Item i; i.separator = true; items.push_back (i); }

void SelectField::addItem (int id, const String& value, const String& extra, bool enabled)
{
    Item i;
    i.id = id; i.value = value; i.extra = extra; i.enabled = enabled;
    items.push_back (i);
}

void SelectField::setSelectedId (int id, NotificationType n)
{
    if (id == selectedId)
        return;
    selectedId = id;
    repaint();
    if (n != dontSendNotification && onChange)
        onChange (id);
}

void SelectField::setPlaceholder (const String& v, const String& e) { placeholderValue = v; placeholderExtra = e; repaint(); }
void SelectField::setDisplay (const String& v, const String& e)     { fixedValue = v; fixedExtra = e; hasFixed = true; repaint(); }

void SelectField::paint (Graphics& g)
{
    const auto& t = T();
    const auto r = getLocalBounds().toFloat();
    const float rad = M::inputRadius;

    if (! isEnabled())
        g.beginTransparencyLayer (0.45f);

    fh::paint::fill (g, r, rad, menuOpen ? fh::paint::State::pressed : isMouseOver (true) ? fh::paint::State::hover : fh::paint::State::normal);
    if (error)
    {
        g.setColour (t.statusErr);
        g.drawRoundedRectangle (r.reduced (0.75f), rad, 1.5f);
    }

    String value = fixedValue, extra = fixedExtra;
    if (! hasFixed)
    {
        value = placeholderValue; extra = placeholderExtra;
        for (auto& i : items)
            if (! i.header && ! i.separator && i.id == selectedId && selectedId != 0)
            {
                value = i.value; extra = i.extra;
                break;
            }
    }

    auto content = r.withTrimmedLeft (12.0f).withTrimmedRight (12.0f);
    fh::paint::icon (g, ds::Icon::chevronDown, content.removeFromRight (14.0f).withSizeKeepingCentre (14.0f, 14.0f), t.textLabel);
    content.removeFromRight (10.0f);

    // Wert fett (600) + "  · Zusatz" in textLabel; zu lang: mit "…" kürzen, Wert hat Vorrang
    const auto fv = fh::sans (13.5f, ds::Weight::semiBold), fe = fh::sans (13.5f);
    const float vw = jmin (content.getWidth(), fh::textWidth (fv, value) + 1.0f);
    g.setColour (t.textTitle);
    g.setFont (Font (fv));
    g.drawText (value, content.withWidth (vw), Justification::centredLeft, true);
    if (extra.isNotEmpty() && vw < content.getWidth() - 20.0f)
    {
        g.setColour (t.textLabel);
        g.setFont (Font (fe));
        g.drawText (String::fromUTF8 ("  \xc2\xb7 ") + extra, content.withTrimmedLeft (vw), Justification::centredLeft, true);
    }

    if (! isEnabled())
        g.endTransparencyLayer();

    if (hasKeyboardFocus (false))
        fh::paint::focusRing (g, r, rad);
}

void SelectField::showMenu()
{
    if (onBeforeOpen)
        onBeforeOpen();

    PopupMenu m;
    for (auto& i : items)
    {
        if (i.header)         m.addSectionHeader (i.value);
        else if (i.separator) m.addSeparator();
        else
        {
            PopupMenu::Item it (i.value);
            it.itemID = i.id;
            it.isEnabled = i.enabled;
            it.isTicked = i.id == selectedId;
            it.shortcutKeyDescription = i.extra;
            m.addItem (std::move (it));
        }
    }

    menuOpen = true;
    repaint();
    fh::showMenu (m, this, [sp = SafePointer<SelectField> (this)] (int result)
    {
        if (sp == nullptr)
            return;
        sp->menuOpen = false;
        sp->repaint();
        if (result != 0)
        {
            sp->selectedId = result;
            if (sp->onChange)
                sp->onChange (result);
        }
    }, jmax (getWidth(), 200));
}

void SelectField::mouseDown (const MouseEvent&)
{
    if (isEnabled())
        showMenu();
}

bool SelectField::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::returnKey || k == KeyPress::spaceKey || k == KeyPress::downKey)
    {
        showMenu();
        return true;
    }
    return false;
}

//==============================================================================
Segment::Segment()
{
    setWantsKeyboardFocus (true);
    setPaintingIsUnclipped (true);
}

void Segment::setOptions (const StringArray& o) { options = o; repaint(); }

void Segment::setSelected (int i, NotificationType n)
{
    i = jlimit (0, jmax (0, options.size() - 1), i);
    if (i == selected)
        return;
    selected = i;
    repaint();
    if (n != dontSendNotification && onChange)
        onChange (i);
}

float Segment::tabWidth (int i) const
{
    // Breite nach dem fetteren Text, damit beim Umschalten nichts springt
    return std::ceil (fh::textWidth (fh::sans (M::segText, ds::Weight::semiBold), options[i])) + 2.0f * (float) M::segTabPadX;
}

int Segment::idealWidth() const
{
    float w = 2.0f * (float) M::segPad;
    for (int i = 0; i < options.size(); ++i)
        w += tabWidth (i) + (i > 0 ? (float) M::segGap : 0.0f);
    return (int) std::ceil (w);
}

Rectangle<float> Segment::tabArea (int index) const
{
    float x = (float) M::segPad;
    for (int i = 0; i < index; ++i)
        x += tabWidth (i) + (float) M::segGap;
    return { x, (float) getHeight() * 0.5f - (float) M::segTabH * 0.5f, tabWidth (index), (float) M::segTabH };
}

int Segment::tabAt (Point<float> p) const
{
    for (int i = 0; i < options.size(); ++i)
        if (tabArea (i).expanded (1.0f, 3.0f).contains (p))
            return i;
    return -1;
}

void Segment::paint (Graphics& g)
{
    const auto& t = T();
    const auto track = Rectangle<float> (0.0f, (float) getHeight() * 0.5f - (float) M::segTrackH * 0.5f, (float) idealWidth(), (float) M::segTrackH);

    if (! isEnabled())
        g.beginTransparencyLayer (0.45f);

    g.setColour (t.fill);
    g.fillRoundedRectangle (track, M::segTrackRadius);

    for (int i = 0; i < options.size(); ++i)
    {
        const auto r = tabArea (i);
        const bool sel = i == selected;

        if (sel)
        {
            Path p;
            p.addRoundedRectangle (r, M::segTabRadius);
            DropShadow (t.segSelectedShadow, 3, { 0, 1 }).drawForPath (g, p);
            g.setColour (t.segSelected);
            g.fillPath (p);
        }
        else if (i == hover && isEnabled())
        {
            g.setColour (t.fillSoft);
            g.fillRoundedRectangle (r, M::segTabRadius);
        }

        g.setColour (t.textTitle);
        g.setFont (Font (fh::sans (M::segText, sel ? ds::Weight::semiBold : ds::Weight::medium)));
        g.drawText (options[i], r, Justification::centred, false);
    }

    if (! isEnabled())
        g.endTransparencyLayer();

    if (hasKeyboardFocus (false))
        fh::paint::focusRing (g, track, M::segTrackRadius);
}

void Segment::mouseMove (const MouseEvent& e)  { const int h = tabAt (e.position); if (h != hover) { hover = h; repaint(); } }
void Segment::mouseExit (const MouseEvent&)    { hover = -1; repaint(); }

void Segment::mouseDown (const MouseEvent& e)
{
    if (const int i = tabAt (e.position); i >= 0 && isEnabled())
        setSelected (i, sendNotificationSync);
}

bool Segment::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::leftKey)  { setSelected (selected - 1, sendNotificationSync); return true; }
    if (k == KeyPress::rightKey) { setSelected (selected + 1, sendNotificationSync); return true; }
    return false;
}

//==============================================================================
Fader::Fader()
{
    setWantsKeyboardFocus (true);
    setMouseCursor (MouseCursor::UpDownResizeCursor);
    setPaintingIsUnclipped (true);
}

float Fader::thumbCentreY (double db) const
{
    // +6 … −48 linear wie die Skala; darüber (bis +12) und darunter (bis −60) gestaucht auf je 10 px
    const float top = AM::meterTopDb, bottom = AM::meterBottomDb;
    const float pxPerDb = (yBottom - yTop) / (top - bottom);
    if (db > top)
        return yTop - (float) jmin (1.0, (db - top) / jmax (0.001, hi - top)) * jmin (10.0f, pxPerDb * 6.0f);
    if (db < bottom)
        return yBottom + (float) jmin (1.0, (bottom - db) / jmax (0.001, bottom - lo)) * 10.0f;
    return yTop + (top - (float) db) * pxPerDb;
}

double Fader::dbForY (float y) const
{
    double a = lo, b = hi;
    for (int i = 0; i < 40; ++i)
    {
        const double m = 0.5 * (a + b);
        if (thumbCentreY (m) > y) a = m; else b = m;
    }
    return 0.5 * (a + b);
}

void Fader::setValue (double db, NotificationType n)
{
    db = jlimit (lo, hi, std::round (db * 10.0) / 10.0);
    if (db == value)
        return;
    value = db;
    repaint();
    if (n != dontSendNotification && onValueChange)
        onValueChange();
}

void Fader::paint (Graphics& g)
{
    const auto& t = T();
    const auto r = getLocalBounds().toFloat();
    const float y0 = thumbCentreY (hi), y1 = thumbCentreY (lo);

    const auto track = Rectangle<float> ((float) AM::faderTrackW, y1 - y0 + 8.0f).withCentre ({ r.getCentreX(), (y0 + y1) * 0.5f });
    g.setColour (t.fillPress);
    g.fillRoundedRectangle (track, 2.0f);

    const auto thumb = Rectangle<float> ((float) AM::faderThumbW, (float) AM::faderThumbH).withCentre ({ r.getCentreX(), thumbCentreY (value) });
    Path p;
    p.addRoundedRectangle (thumb, (float) AM::faderThumbH * 0.5f);
    DropShadow (Colours::black.withAlpha (0.22f), 4, { 0, 1 }).drawForPath (g, p);
    g.setColour (fh::A().thumb);
    g.fillPath (p);
    g.setColour (fh::A().thumbRing);
    g.strokePath (p, PathStrokeType (0.75f));
    g.setColour (t.textLabel);
    g.fillRect (thumb.getCentreX() - 6.0f, thumb.getCentreY() - 0.5f, 12.0f, 1.0f);

    if (hasKeyboardFocus (false))
        fh::paint::focusRing (g, thumb, (float) AM::faderThumbH * 0.5f);
}

void Fader::mouseDown (const MouseEvent& e)
{
    const float cy = thumbCentreY (value);
    dragOffset = std::abs (e.position.y - cy) <= (float) AM::faderThumbH ? e.position.y - cy : 0.0f;
    if (dragOffset == 0.0f)
        setValue (dbForY (e.position.y));
}

void Fader::mouseDrag (const MouseEvent& e)          { setValue (dbForY (e.position.y - dragOffset)); }
void Fader::mouseDoubleClick (const MouseEvent&)     { setValue (0.0); }

void Fader::mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w)
{
    setValue (value + (w.deltaY > 0 ? 0.5 : -0.5));
}

bool Fader::keyPressed (const KeyPress& k)
{
    const double step = k.getModifiers().isShiftDown() ? 0.1 : 1.0;
    if (k == KeyPress::upKey)   { setValue (value + step); return true; }
    if (k == KeyPress::downKey) { setValue (value - step); return true; }
    if (k == KeyPress::homeKey) { setValue (0.0); return true; }
    return false;
}

//==============================================================================
void StereoMeter::setLevels (float l, float r, double dt)
{
    ch[0].push (l, dt);
    ch[1].push (r, dt);
    if (l >= 1.0f) clipped[0] = true;
    if (r >= 1.0f) clipped[1] = true;
    repaint();
}

void StereoMeter::setDemo (float l, float r, float lp, float rp, bool cl, bool cr)
{
    ch[0].level = Decibels::decibelsToGain (l); ch[0].peak = Decibels::decibelsToGain (lp);
    ch[1].level = Decibels::decibelsToGain (r); ch[1].peak = Decibels::decibelsToGain (rp);
    clipped = { cl, cr };
    repaint();
}

void StereoMeter::mouseDown (const MouseEvent&)
{
    clipped = { false, false };
    for (auto& c : ch)
        c.peak = c.level;
    repaint();
}

Rectangle<float> StereoMeter::barsArea() const
{
    return getLocalBounds().toFloat().reduced ((float) AM::meterPadX, 0.0f)
                                     .withTrimmedTop ((float) AM::meterPadTop).withTrimmedBottom (4.0f);
}

void StereoMeter::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    fh::paint::display (g, r, 6.0f);

    const auto bars = barsArea();
    const float barW = (bars.getWidth() - (float) AM::meterChGap) * 0.5f;
    const auto yOf = [&] (float db) { return bars.getY() + bars.getHeight() * jlimit (0.0f, 1.0f, meterFractionFromTop (db)); };

    for (int c = 0; c < 2; ++c)
    {
        const float x = bars.getX() + (float) c * (barW + (float) AM::meterChGap);

        // Clip-LED
        const auto led = Rectangle<float> (x, r.getY() + 4.0f, barW, (float) AM::clipLedH);
        g.setColour (clipped[(size_t) c] ? fh::apps::meterRed : fh::apps::meterOff.withMultipliedAlpha (2.0f));
        g.fillRoundedRectangle (led, 1.5f);

        const auto bar = Rectangle<float> (x, bars.getY(), barW, bars.getHeight());
        g.setColour (fh::apps::meterOff);
        g.fillRoundedRectangle (bar, 2.0f);

        Graphics::ScopedSaveState s (g);
        Path clip;
        clip.addRoundedRectangle (bar, 2.0f);
        g.reduceClipRegion (clip);

        const auto db = Decibels::gainToDecibels (ch[(size_t) c].level, -100.0f);
        if (db > AM::meterBottomDb)
        {
            // grün bis −12, gelb bis −3, rot darüber (weicher Übergang)
            const auto at = [&] (float d) { return (double) ((yOf (-17.0f) - yOf (d)) / (yOf (-17.0f) - yOf (0.0f))); };
            ColourGradient grad (fh::apps::meterGreen, 0.0f, yOf (-17.0f), fh::apps::meterRed, 0.0f, yOf (0.0f), false);
            grad.addColour (at (-11.0f), fh::apps::meterYellow);
            grad.addColour (at (-3.0f), fh::apps::meterYellow);
            g.setGradientFill (grad);
            g.fillRect (bar.withTop (yOf (db)));
        }

        const auto pdb = Decibels::gainToDecibels (ch[(size_t) c].peak, -100.0f);
        if (pdb > AM::meterBottomDb)
        {
            g.setColour (fh::apps::peakTick);
            g.fillRect (bar.getX(), yOf (pdb) - 1.0f, bar.getWidth(), 2.0f);
        }
    }
}

void MeterScale::paint (Graphics& g)
{
    const auto bars = meter.barsArea().translated (0.0f, (float) (meter.getY() - getY()));
    g.setFont (Font (fh::sans (12.0f, ds::Weight::regular, true)));
    g.setColour (T().textLabel);

    for (float db : { 6.0f, 0.0f, -6.0f, -12.0f, -24.0f, -36.0f, -48.0f })
    {
        const float y = bars.getY() + bars.getHeight() * meterFractionFromTop (db);
        const auto label = db > 0.0f ? "+" + String ((int) db) : realMinus (String ((int) db));
        g.drawText (label, Rectangle<float> (0.0f, y - 8.0f, (float) getWidth(), 16.0f), Justification::centredRight, false);
    }
}

//==============================================================================
MonitorButton::MonitorButton() : Button ("monitor")
{
    setMouseCursor (MouseCursor::PointingHandCursor);
    setWantsKeyboardFocus (true);
    setPaintingIsUnclipped (true);
}

void MonitorButton::paintButton (Graphics& g, bool over, bool down)
{
    const auto& t = T();
    const auto r = getLocalBounds().toFloat();
    const bool on = getToggleState();
    const float rad = r.getHeight() * 0.5f;
    const auto st = down ? fh::paint::State::pressed : over ? fh::paint::State::hover : fh::paint::State::normal;

    if (on) fh::paint::primary (g, r, rad, st);
    else    fh::paint::fill (g, r, rad, st);

    const auto f = fh::sans (13.0f, ds::Weight::semiBold);
    const auto text = getButtonText();
    const float tw = fh::textWidth (f, text);
    const float w = 18.0f + 8.0f + tw;
    float x = jmax (r.getX() + 10.0f, r.getCentreX() - w * 0.5f);

    fh::paint::icon (g, ds::Icon::headphones, Rectangle<float> (18.0f, 18.0f).withPosition (x, r.getCentreY() - 9.0f),
                     on ? t.onPrimary.withMultipliedAlpha (0.7f) : t.textLabel);
    x += 26.0f;
    g.setColour (on ? t.onPrimary : t.textTitle);
    g.setFont (Font (f));
    g.drawText (text, Rectangle<float> (x, r.getY(), r.getRight() - x + 2.0f, r.getHeight()), Justification::centredLeft, false);

    if (hasKeyboardFocus (false))
        fh::paint::focusRing (g, r, rad);
}
}
