#include "FhKit.h"
#include "AluLookAndFeel.h"
#include <map>

using namespace juce;

namespace fh
{
//==============================================================================
FontOptions sans (float size, ds::Weight weight, bool tabular)
{
    return ds::alu::font (size, weight, tabular, 0.0f);
}

float textWidth (const FontOptions& f, const String& s)
{
    return GlyphArrangement::getStringWidth (Font (f), s);
}

namespace
{
    float lineHeightOf (const FontOptions& f, float lineHeight)
    {
        return (f.getPointHeight() > 0.0f ? f.getPointHeight() : Font (f).getHeight()) * lineHeight;
    }

    TextLayout makeLayout (const String& text, const FontOptions& f, Colour c, float width, float lineHeight, Justification j)
    {
        AttributedString s;
        s.setWordWrap (AttributedString::byWord);
        s.setJustification (j);
        s.setLineSpacing (jmax (0.0f, lineHeightOf (f, lineHeight) - Font (f).getHeight()));
        s.append (text, Font (f), c);
        TextLayout layout;
        layout.createLayout (s, jmax (1.0f, width));
        return layout;
    }

    AttributedString boldLead (const String& bold, const String& rest, float size, Colour bc, Colour rc, Justification j)
    {
        AttributedString s;
        s.setWordWrap (AttributedString::byWord);
        s.setJustification (j);
        s.setLineSpacing (jmax (0.0f, size * 1.4f - Font (sans (size)).getHeight()));
        if (bold.isNotEmpty())
            s.append (bold + (rest.isNotEmpty() ? " " : ""), Font (sans (size, ds::Weight::bold)), bc);
        s.append (rest, Font (sans (size)), rc);
        return s;
    }

    Path rounded (Rectangle<float> r, float radius)
    {
        Path p;
        p.addRoundedRectangle (r, jmin (radius, r.getHeight() * 0.5f, r.getWidth() * 0.5f));
        return p;
    }
}

float wrappedHeight (const String& text, const FontOptions& f, float width, int maxLines, float lineHeight)
{
    if (text.isEmpty())
        return 0.0f;
    auto layout = makeLayout (text, f, Colours::black, width, lineHeight, Justification::topLeft);
    const int lines = maxLines > 0 ? jmin (maxLines, layout.getNumLines()) : layout.getNumLines();
    return (float) lines * lineHeightOf (f, lineHeight);
}

float drawWrapped (Graphics& g, const String& text, const FontOptions& f, Colour c, Rectangle<float> r,
                   int maxLines, float lineHeight, Justification j)
{
    if (text.isEmpty())
        return 0.0f;

    auto layout = makeLayout (text, f, c, r.getWidth(), lineHeight, j.getOnlyHorizontalFlags() | Justification::top);
    const float lineH = lineHeightOf (f, lineHeight);

    if (maxLines <= 0 || layout.getNumLines() <= maxLines)
    {
        const float h = (float) layout.getNumLines() * lineH;
        auto area = r.withHeight (h + 4.0f);
        if (j.testFlags (Justification::verticallyCentred))
            area = area.withY (r.getCentreY() - h * 0.5f);
        layout.draw (g, area);
        return h;
    }

    float y = r.getY();
    g.setFont (Font (f));
    g.setColour (c);
    for (int i = 0; i < maxLines; ++i)
    {
        const auto& line = layout.getLine (i);
        const auto start = line.stringRange.getStart();
        auto end = line.stringRange.getEnd();
        if (i == maxLines - 1)
            end = text.length();
        g.drawText (text.substring (start, end).trim(), Rectangle<float> (r.getX(), y, r.getWidth(), lineH), j.getOnlyHorizontalFlags() | Justification::verticallyCentred, true);
        y += lineH;
    }
    return (float) maxLines * lineH;
}

float boldLeadHeight (const String& bold, const String& rest, float size, float width)
{
    TextLayout l;
    l.createLayout (boldLead (bold, rest, size, Colours::black, Colours::black, Justification::topLeft), jmax (1.0f, width));
    return std::ceil (l.getHeight());
}

float drawBoldLead (Graphics& g, const String& bold, const String& rest, float size, Colour bc, Colour rc, Rectangle<float> r, Justification j)
{
    TextLayout l;
    l.createLayout (boldLead (bold, rest, size, bc, rc, j.getOnlyHorizontalFlags()), jmax (1.0f, r.getWidth()));
    auto area = r.withHeight (l.getHeight() + 2.0f);
    if (j.testFlags (Justification::verticallyCentred))
        area = area.withY (r.getCentreY() - l.getHeight() * 0.5f);
    l.draw (g, area);
    return l.getHeight();
}

//==============================================================================
namespace paint
{
    void fill (Graphics& g, Rectangle<float> r, float radius, State s)
    {
        const auto& t = T();
        g.setColour (s == State::pressed ? t.fillPress : s == State::hover ? t.fillHover : t.fill);
        g.fillPath (rounded (r, radius));
    }

    void primary (Graphics& g, Rectangle<float> r, float radius, State s)
    {
        const auto& t = T();
        g.setColour (s == State::pressed ? t.primaryPress : s == State::hover ? t.primaryHover : t.primary);
        g.fillPath (rounded (r, radius));
    }

    void card (Graphics& g, Rectangle<float> r, float radius)
    {
        g.setColour (T().cardBg);
        g.fillRoundedRectangle (r, radius);
    }

    void display (Graphics& g, Rectangle<float> r, float radius)
    {
        const auto& t = T();
        g.setGradientFill (ColourGradient (t.wellTop, 0.0f, r.getY(), t.wellBottom, 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, radius);
    }

    void statusDot (Graphics& g, Point<float> c, Colour colour, float size)
    {
        g.setColour (colour);
        g.fillEllipse (Rectangle<float> (size, size).withCentre (c));
    }

    void spinner (Graphics& g, Point<float> c, float size, Colour colour)
    {
        const auto r = Rectangle<float> (size, size).withCentre (c).reduced (1.0f);
        g.setColour (colour.withMultipliedAlpha (0.25f));
        g.drawEllipse (r, 1.6f);
        const float phase = (float) std::fmod (Time::getMillisecondCounterHiRes() / 900.0, 1.0) * MathConstants<float>::twoPi;
        Path arc;
        arc.addCentredArc (r.getCentreX(), r.getCentreY(), r.getWidth() * 0.5f, r.getHeight() * 0.5f, phase, 0.0f, MathConstants<float>::pi * 0.6f, true);
        g.setColour (colour);
        g.strokePath (arc, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    Colour hintBackground (Tone tone)
    {
        switch (tone)
        {
            case Tone::warning: return A().warnBg;
            case Tone::error:   return A().errBg;
            case Tone::neutral: break;
        }
        return T().hintBg;
    }

    Colour toneColour (Tone tone)
    {
        switch (tone)
        {
            case Tone::warning: return T().statusUpd;
            case Tone::error:   return T().statusErr;
            case Tone::neutral: break;
        }
        return T().textLabel;
    }

    void line (Graphics& g, float x0, float x1, float y)
    {
        g.setColour (T().line);
        g.fillRect (x0, y, x1 - x0, 1.0f);
    }

    void levelBar (Graphics& g, Rectangle<float> r, float fraction, float peakFraction)
    {
        const auto& t = T();
        const float rad = r.getHeight() * 0.5f;
        g.setColour (t.fillPress);
        g.fillRoundedRectangle (r, rad);

        Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (rounded (r, rad));
        if (fraction > 0.005f)
        {
            g.setColour (apps::meterGreen);
            g.fillRoundedRectangle (r.withWidth (jmax (r.getHeight(), r.getWidth() * jlimit (0.0f, 1.0f, fraction))), rad);
        }
        if (peakFraction > 0.005f)
        {
            const float x = r.getX() + r.getWidth() * jlimit (0.0f, 1.0f, peakFraction);
            g.setColour (apps::meterGreen.withMultipliedAlpha (0.8f));
            g.fillRect (jmin (x + 2.0f, r.getRight() - 2.0f), r.getY(), 2.0f, r.getHeight());
        }
    }

    void focusRing (Graphics& g, Rectangle<float> r, float radius)
    {
        const float gap = (float) M::focusGap + (float) M::focusRing * 0.5f;
        g.setColour (T().primary);
        g.drawRoundedRectangle (r.expanded (gap), radius + gap, (float) M::focusRing);
    }

    void icon (Graphics& g, ds::Icon i, Rectangle<float> area, Colour c)
    {
        ds::drawIcon (g, i, area, c);
    }

    void svgIcon (Graphics& g, const char* d, Rectangle<float> area, Colour c, float stroke)
    {
        static std::map<const char*, Path> cache;
        auto it = cache.find (d);
        if (it == cache.end())
            it = cache.emplace (d, Drawable::parseSVGPath (String (d))).first;
        auto copy = it->second;
        const float scale = area.getWidth() / 20.0f;
        copy.applyTransform (AffineTransform::scale (scale).translated (area.getX(), area.getY()));
        g.setColour (c);
        g.strokePath (copy, PathStrokeType (stroke * jmax (0.75f, scale), PathStrokeType::curved, PathStrokeType::rounded));
    }

    void surface (Graphics& g, Rectangle<float> r, float radius)
    {
        const auto& t = T();
        const auto p = rounded (r.reduced (0.5f), radius);
        DropShadow (t.surfaceShadow, 24, { 0, 10 }).drawForPath (g, p);
        g.setColour (t.surface);
        g.fillPath (p);
        g.setColour (t.surfaceRing);
        g.strokePath (p, PathStrokeType (0.5f));
    }

    void switchControl (Graphics& g, Rectangle<float> area, bool on, State s)
    {
        const auto& t = T();
        const auto track = Rectangle<float> ((float) AM::switchW, (float) AM::switchH).withPosition (area.getX(), area.getCentreY() - (float) AM::switchH * 0.5f);
        const float rad = track.getHeight() * 0.5f;
        auto bg = on ? (s == State::pressed ? t.primaryPress : s == State::hover ? t.primaryHover : t.primary)
                     : (s == State::normal ? t.fillPress : t.fillPress.withMultipliedAlpha (1.35f));
        g.setColour (bg);
        g.fillRoundedRectangle (track, rad);

        const float k = (float) AM::switchKnob;
        const float inset = (track.getHeight() - k) * 0.5f;
        const auto knob = Rectangle<float> (k, k).withPosition (on ? track.getRight() - inset - k : track.getX() + inset, track.getY() + inset);
        if (! on)
        {
            Path kp;
            kp.addEllipse (knob);
            DropShadow (Colours::black.withAlpha (0.18f), 2, { 0, 1 }).drawForPath (g, kp);
        }
        g.setColour (on ? t.onPrimary : A().thumb);
        g.fillEllipse (knob);
    }

    void slider (Graphics& g, Rectangle<float> area, float fraction, float zeroTick, bool enabled, bool focused)
    {
        const auto& t = T();
        const float th = (float) AM::sliderThumb;
        auto track = Rectangle<float> (area.getX() + th * 0.5f, area.getCentreY() - (float) AM::sliderTrack * 0.5f,
                                       area.getWidth() - th, (float) AM::sliderTrack);
        const float x = track.getX() + track.getWidth() * jlimit (0.0f, 1.0f, fraction);
        const auto ink = enabled ? t.primary : t.textLabel.withMultipliedAlpha (0.6f);

        g.setColour (t.fillPress);
        g.fillRoundedRectangle (track, 2.0f);
        g.setColour (ink);
        g.fillRoundedRectangle (track.withRight (x), 2.0f);

        if (zeroTick >= 0.0f)
        {
            const float zx = track.getX() + track.getWidth() * zeroTick;
            g.setColour (enabled ? t.textLabel : t.textLabel.withMultipliedAlpha (0.6f));
            g.fillRect (zx - 1.0f, area.getCentreY() - 6.0f, 2.0f, 12.0f);
        }

        const auto knob = Rectangle<float> (th, th).withCentre ({ x, area.getCentreY() });
        Path kp;
        kp.addEllipse (knob);
        DropShadow (Colours::black.withAlpha (0.20f), 3, { 0, 1 }).drawForPath (g, kp);
        g.setColour (A().thumb);
        g.fillEllipse (knob);
        g.setColour (A().thumbRing);
        g.drawEllipse (knob.reduced (0.25f), 0.5f);

        if (focused)
            focusRing (g, knob, th * 0.5f);
    }

    void appIcon (Graphics& g, Rectangle<float> r, App app)
    {
        // Kachel aus dem 256er-Raster: Verlauf #4A4D53 → #232528, Innenring Weiß 12 %, Zeichen in Kappenweiß
        const float s = r.getWidth() / 240.0f;   // Kachel 240 von 256, ohne Rand
        const auto at = [&] (float x, float y) { return Point<float> (r.getX() + (x - 8.0f) * s, r.getY() + (y - 8.0f) * s); };
        const float rad = 52.0f * s;

        g.setGradientFill (ColourGradient (Colour (0xFF4A4D53), 0.0f, r.getY(), Colour (0xFF232528), 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, rad);
        g.setColour (Colours::white.withAlpha (0.12f));
        g.drawRoundedRectangle (r.reduced (0.5f), jmax (0.0f, rad - 0.5f), 1.0f);

        Path p;
        if (app == App::vocalChain)
        {
            p.addRoundedRectangle (Rectangle<float> (at (100, 48), at (156, 144)), 28.0f * s);
            Path stand;
            stand.startNewSubPath (at (70, 116));
            stand.lineTo (at (70, 124));
            stand.addCentredArc (at (128, 124).x, at (128, 124).y, 58.0f * s, 58.0f * s, 0.0f,
                                 MathConstants<float>::pi * 1.5f, MathConstants<float>::halfPi, false);
            stand.lineTo (at (186, 116));
            p.addPath (stand);
            p.startNewSubPath (at (128, 182)); p.lineTo (at (128, 208));
            p.startNewSubPath (at (96, 208));  p.lineTo (at (160, 208));
        }
        else
        {
            p.startNewSubPath (at (56, 128)); p.lineTo (at (118, 128));
            p.startNewSubPath (at (118, 128)); p.cubicTo (at (152, 128), at (156, 84), at (196, 84));
            p.startNewSubPath (at (118, 128)); p.cubicTo (at (152, 128), at (156, 172), at (196, 172));
        }

        const auto kappe = Colour (0xFFE6E8EB);
        g.setColour (kappe);
        g.strokePath (p, PathStrokeType (16.0f * s, PathStrokeType::curved, PathStrokeType::rounded));

        if (app == App::audioSplitter)
            for (auto c : { at (200, 84), at (200, 172), at (118, 128) })
                g.fillEllipse (Rectangle<float> (24.0f * s, 24.0f * s).withCentre (c));
    }

    void windowButtons (Graphics& g, Rectangle<int> bounds, int hover, bool down)
    {
        auto r = bounds.removeFromTop (AM::winBtnH).removeFromRight (2 * AM::winBtnW).toFloat();
        const char* glyphs[] = { "M4.5 10h11", "M5.5 5.5l9 9 M14.5 5.5l-9 9" };
        for (int i = 0; i < 2; ++i)
        {
            auto cell = r.removeFromLeft ((float) AM::winBtnW);
            auto ink = T().textLabel;
            if (i == hover)
            {
                if (i == 1)
                {
                    g.setColour (Colour (0xffc42b1c).withAlpha (down ? 0.85f : 1.0f));
                    ink = Colours::white;
                }
                else
                    g.setColour (down ? T().fillPress : T().fillHover);
                g.fillRect (cell);
            }
            svgIcon (g, glyphs[i], Rectangle<float> (12.0f, 12.0f).withCentre (cell.getCentre()), ink, 1.1f * 20.0f / 12.0f);
        }
    }
}

//==============================================================================
int idealButtonWidth (Button& b)
{
    const bool small = (bool) b.getProperties()[smallProperty];
    const auto v = b.getProperties()[ds::variantProperty].toString();
    const bool link = v == "link";
    const auto f = sans (link ? 13.5f : (small ? M::btnSmallText : M::btnText), ds::Weight::semiBold);
    float w = textWidth (f, b.getButtonText()) + (link ? 0.0f : 2.0f * (small ? (float) M::btnSmallPadX : (float) M::btnPadX));
    if (b.getProperties().contains (iconProperty) || b.getProperties().contains (svgIconProperty))
        w += (float) M::btnIcon + (float) M::btnGap;
    return (int) std::ceil (w) + 2;
}

//==============================================================================
IconButton::IconButton (const String& tooltip, ds::Icon i, bool f) : Button (tooltip), icon (i), filled (f)
{
    setTooltip (tooltip);
    setMouseCursor (MouseCursor::PointingHandCursor);
    setWantsKeyboardFocus (true);
    setPaintingIsUnclipped (true);
}

void IconButton::paintButton (Graphics& g, bool over, bool down)
{
    const auto& t = T();
    const auto r = getLocalBounds().toFloat();
    const float side = jmin (r.getWidth(), r.getHeight());
    const auto box = Rectangle<float> (side, side).withCentre (r.getCentre());
    const auto state = down ? paint::State::pressed : (over || active) ? paint::State::hover : paint::State::normal;

    if (filled)
        paint::fill (g, box, side * 0.5f, state);
    else if (state != paint::State::normal && isEnabled())
    {
        g.setColour (down ? t.fill : t.fillSoft);
        g.fillEllipse (box);
    }

    auto c = hasInk ? ink : t.textLabel;
    if (! isEnabled())
        c = c.withMultipliedAlpha (0.45f);
    const float s = jmin (iconSize, side - 8.0f);
    const auto ia = Rectangle<float> (s, s).withCentre (box.getCentre());
    if (svg != nullptr) paint::svgIcon (g, svg, ia, c);
    else                paint::icon (g, icon, ia, c);

    if (hasKeyboardFocus (false) && isShowing())
        paint::focusRing (g, box, side * 0.5f);
}

//==============================================================================
void addMenuItem (PopupMenu& m, int id, const String& text, ds::Icon i, bool enabled, bool ticked, const String& extra, bool danger)
{
    PopupMenu::Item item (text);
    item.itemID = id;
    item.isEnabled = enabled;
    item.isTicked = ticked;
    item.image = std::make_unique<MenuIcon> (i, danger);
    item.shortcutKeyDescription = extra;
    m.addItem (std::move (item));
}

void showMenu (PopupMenu& m, Component* target, std::function<void (int)> done, int minWidth)
{
    auto options = PopupMenu::Options().withMinimumWidth (minWidth).withPreferredPopupDirection (PopupMenu::Options::PopupDirection::downwards);
    if (target != nullptr)
    {
        options = options.withTargetComponent (target);
        if (overlayHost != nullptr && overlayHost->isParentOf (target))
            options = options.withParentComponent (overlayHost);
    }

    m.showMenuAsync (options, [done = std::move (done)] (int r) { if (done) done (r); });
}
}
