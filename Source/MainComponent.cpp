#include "MainComponent.h"
#include "FaderhausLink.h"

using namespace juce;
using namespace vc;

namespace
{
    // Kette (Handoff §3), x relativ zur Kette (Karte + Rand 6): Griff · Knoten auf der Signallinie · Name …
    constexpr int gripX = 1;                                    // Griff 16 breit
    constexpr float nodeX = 37.0f;                              // Mitte der Knoten-Spalte (Signallinie)
    constexpr int nameX = 56;
    constexpr int actionsW = 92;                                // Bypass · Öffnen · Entfernen, je 30
    constexpr int problemTop = 9, problemTitleH = 20, problemTextTop = 31, problemLineH = 17;

    const String dot = String::fromUTF8 (" \xc2\xb7 ");

    int levelX (int w)   { return w - actionsW - 8 - AM::rowMeterW; }
    int actionX (int w, int slot) { return w - 3 - 30 * (3 - slot); }   // slot 0 = Bypass, 1 = Öffnen, 2 = Entfernen

    /** Dialog mit "OK-Knopf" (Ergebnis 1) und "Abbrechen" (Ergebnis 0). */
    MessageBoxOptions askOkCancel (MessageBoxIconType icon, const String& title, const String& message,
                                   const String& okText, Component* associated)
    {
        return MessageBoxOptions()
            .withIconType (icon)
            .withTitle (title)
            .withMessage (message)
            .withButton (MessageBoxButtonOptions { okText, 1 }.setPreferredAction())
            .withButton (MessageBoxButtonOptions { L ("Abbrechen", "Cancel"), 0 }.setRole (MessageBoxButtonRole::cancel))
            .withAssociatedComponent (associated);
    }

    //==========================================================================
    /** Eigene Produkte aus Faderhaus (Name ohne "FH " → Produktfarbe und Zeichen, viewBox 24, aus catalog.json). */
    struct Product { const char* name; uint32 colour; const char* glyph; };
    constexpr Product products[] = {
        { "Vocal Denoise",    0xffa3e635, "M2 12h2l1.5-4 2 8 2-6 1.5 2H22" },
        { "Vocal Limiter",    0xff4cd18a, "M2 18c3-7.5 6-11 9-11h11 M2 4.5h20" },
        { "Vocal Compressor", 0xffff6fae, "M3 18h5l4.5-8L21 7.5" },
        { "Vocal Gate",       0xffffd166, "M2 17h4V7h5v10h3V7h5v10h3" },
        { "Noise Gate",       0xffffd166, "M2 17h4V7h5v10h3V7h5v10h3" },
        { "Microwave",        0xffff5b4f, "M3 5.5h18v13H3z M6 8.5h9v7H6z M18 9v.01 M18 12v.01 M18 15v.01" },
        { "ShuffleFX",        0xffb388ff, "M3 7h4l10 10h4 M3 17h4l3-3 M14 10l3-3h4 M18.5 4.5L21 7l-2.5 2.5 M18.5 14.5L21 17l-2.5 2.5" },
        { "Gain",             0xff8a8f98, "M4 18h16 M7 18v-5 M12 18V9 M17 18V5" },
        { "Stereo",           0xff38bdf8, "M3 9.5c3-2 15-2 18 0 M3 12c3 2 15 2 18 0 M12 4v16" },
        { "Haas",             0xffa78bfa, "M5 19l6-14 M13 19l6-14 M3 12h18" },
        { "Channel Mixer",    0xfff2c14e, "M4 7h9 M17 7h3 M4 17h3 M11 17h9 M15 5v4 M9 15v4" },
        { "Filter",           0xfffb7185, "M2 9h9c3 0 4 2 5 5s2 5 6 5" },
        { "EQ",               0xff34d399, "M2 14c3.5 0 4.5-7 8-7s3.5 9 7 9 3-5 5-5" },
        { "Chorus",           0xff2fd0c0, "M2 9.5c3-4.5 6-4.5 10 0s7 4.5 10 0 M2 15c3-4.5 6-4.5 10 0s7 4.5 10 0" },
        { "Delay",            0xff3fa9ff, "M4 6v12 M9.5 8.5v7 M14.5 10v4 M19 11.2v1.6" },
        { "Dual Delay",       0xff2fd0c0, "M3 7v10 M7.5 9v6 M11.5 10.5v3 M13.5 7v10 M17.5 9v6 M21 10.5v3" },
        { "Ensemble",         0xffb06cff, "M2 12c2.5-6 5-6 7.5 0s5 6 7.5 0 3.5-3 5-3 M2 16c2.5-4 5-4 7.5 0 M2 8c2.5 4 5 4 7.5 0" },
        { "Flanger",          0xff4c8dff, "M2 12c2 0 2.5-6 5-6s3 12 5 12 3-12 5-12 2.5 6 5 6" },
        { "Frequency Shifter",0xffff9a3c, "M2.5 13c2-6 4-6 6 0s4 6 6 0 M15 8h6 M18 5l3 3-3 3" },
        { "Phaser",           0xff22b8c8, "M2 12c1.5-4 3-4 4.5 0s3 4 4.5 0 3-4 4.5 0 3 4 4.5 0 M2 18h20 M2 6h20" },
        { "Pitch Shifter",    0xffe879f9, "M7 19V5 M3 9l4-4 4 4 M17 5v14 M13 15l4 4 4-4" },
        { "Reverb",           0xff8f7bff, "M3 18c4-9 14-9 18 0 M6.5 18c3-5.5 8-5.5 11 0 M10 18c1-2 3-2 4 0" },
        { "Reverser",         0xffff8a3d, "M20 12H5 M9 8l-4 4 4 4 M20 7v10" },
        { "Ring Mod",         0xffff5c8a, "M12 12m-8 0a8 8 0 1 0 16 0a8 8 0 1 0-16 0 M12 12m-3.5 0a3.5 3.5 0 1 0 7 0a3.5 3.5 0 1 0-7 0" },
        { "Tape Stop",        0xffffc23d, "M3.5 6h17v12h-17z M8.5 12m-2.5 0a2.5 2.5 0 1 0 5 0a2.5 2.5 0 1 0-5 0 M15.5 12m-2.5 0a2.5 2.5 0 1 0 5 0a2.5 2.5 0 1 0-5 0" },
        { "Trance Gate",      0xff3cc878, "M2.5 16h3V8h3v8h3V8h3v8h3V8h3v8" },
    };

    /** Ist das ein Plugin aus Faderhaus? ("FH "-Präfix oder Hersteller Faderhaus; Nachfolger wie "EQ 2" zählen mit.) */
    const Product* findProduct (const String& pluginName, const String& manufacturer)
    {
        auto n = pluginName.trim();
        const bool fhPrefix = n.startsWithIgnoreCase ("FH ");
        if (fhPrefix)
            n = n.substring (3).trim();

        for (auto& p : products)
        {
            const String name (p.name);
            if (n.equalsIgnoreCase (name) || n.startsWithIgnoreCase (name + " "))
                if (fhPrefix || manufacturer.containsIgnoreCase ("Faderhaus") || name.startsWith ("Vocal") || name == "Noise Gate")
                    return &p;
        }
        return nullptr;
    }

    const Path& glyphPath (const char* d)
    {
        static std::map<const char*, Path> cache;
        auto it = cache.find (d);
        if (it == cache.end())
            it = cache.emplace (d, Drawable::parseSVGPath (String (d))).first;
        return it->second;
    }

    /** Kachel eines Plugins im Menü: dunkles Display, Zeichen in Produktfarbe (sonst Anfangsbuchstabe). */
    void pluginTile (Graphics& g, Rectangle<float> r, const AddPluginPopover::Entry& e)
    {
        fh::paint::display (g, r, 6.0f);
        if (e.glyph != nullptr)
        {
            auto p = glyphPath (e.glyph);
            const float side = r.getWidth() * 0.58f;
            const float sc = side / 24.0f;
            p.applyTransform (AffineTransform::scale (sc).translated (r.getCentreX() - side * 0.5f, r.getCentreY() - side * 0.5f));
            g.setColour (e.colour);
            g.strokePath (p, PathStrokeType (1.7f * jmax (0.75f, sc), PathStrokeType::curved, PathStrokeType::rounded));
            return;
        }
        auto n = e.name.trim();
        if (n.startsWithIgnoreCase ("FH "))
            n = n.substring (3);
        g.setColour (T().readout);
        g.setFont (Font (fh::sans (r.getHeight() * 0.5f, ds::Weight::bold)));
        g.drawText (n.substring (0, 1).toUpperCase(), r, Justification::centred);
    }

    String formatName (const PluginDescription& d)
    {
        return d.pluginFormatName == "VST" ? String ("VST2") : d.pluginFormatName;
    }

    /** Gerätename kürzen: Text vor der ersten Klammer; "(2)" am Ende bleibt. */
    String shortDeviceName (const String& full)
    {
        auto s = full.trim();
        String suffix;
        if (s.endsWithChar (')'))
        {
            const auto open = s.lastIndexOfChar ('(');
            if (open > 0 && s.substring (open + 1, s.length() - 1).containsOnly ("0123456789"))
            {
                suffix = " " + s.substring (open);
                s = s.substring (0, open).trim();
            }
        }
        const auto first = s.indexOfChar ('(');
        return (first > 0 ? s.substring (0, first).trim() : s) + suffix;
    }

    /** Signallinie (2 px lineStrong) an der Knoten-Spalte. */
    void signalLine (Graphics& g, float y0, float y1)
    {
        if (y1 <= y0)
            return;
        g.setColour (T().lineStrong);
        g.fillRect (nodeX - (float) AM::flowLineW * 0.5f, y0, (float) AM::flowLineW, y1 - y0);
    }

    /** Statuspunkt 9 auf der Linie mit Ring 3 in der Fläche dahinter. */
    void nodeDot (Graphics& g, Point<float> c, Colour colour, Colour ring)
    {
        const float d = (float) AM::nodeDot;
        g.setColour (ring);
        g.fillEllipse (Rectangle<float> (d + 2.0f * (float) AM::nodeRing, d + 2.0f * (float) AM::nodeRing).withCentre (c));
        g.setColour (colour);
        g.fillEllipse (Rectangle<float> (d, d).withCentre (c));
    }
}

//==============================================================================
void AddRowButton::paintButton (Graphics& g, bool over, bool down)
{
    const auto& t = T();
    const auto r = getLocalBounds().toFloat();
    const bool hot = over || down || forcedHover;

    if (hot)
    {
        g.setColour (down ? t.fill : t.fillSoft);
        g.fillRoundedRectangle (r, AM::rowRadius);
    }

    signalLine (g, 0.0f, r.getCentreY());
    const auto node = Rectangle<float> ((float) AM::addNode, (float) AM::addNode).withCentre ({ nodeX, r.getCentreY() });
    g.setColour (t.primary);
    g.fillEllipse (node);
    fh::paint::icon (g, ds::Icon::plus, node.reduced (4.0f), t.onPrimary.withMultipliedAlpha (0.8f));

    g.setColour (t.textTitle);
    g.setFont (Font (fh::sans (AM::rowTitle, ds::Weight::semiBold)));
    g.drawText (getButtonText(), r.withTrimmedLeft ((float) nameX).withTrimmedRight (8.0f), Justification::centredLeft, true);

    if (hasKeyboardFocus (false))
        fh::paint::focusRing (g, r.reduced (2.0f), AM::rowRadius);
}

//==============================================================================
ChainRow::ChainRow()
{
    setWantsKeyboardFocus (true);
    setMouseCursor (MouseCursor::PointingHandCursor);

    powerButton.onClick  = [this] { if (onActiveChanged) onActiveChanged (info.state == RowInfo::State::bypassed); };
    openButton.onClick   = [this] { if (onOpen) onOpen(); };
    upButton.onClick     = [this] { if (onUp) onUp(); };
    downButton.onClick   = [this] { if (onDown) onDown(); };
    removeButton.onClick = [this] { if (onRemove) onRemove(); };

    ds::makePrimary (installButton);
    fh::makeSmall (installButton);
    fh::setSvgIcon (installButton, fh::icons::download);
    fh::makeSmall (scanButton);
    fh::setIcon (scanButton, ds::Icon::refresh);
    ds::makePrimary (reloadButton);
    fh::makeSmall (reloadButton);
    fh::setIcon (reloadButton, ds::Icon::refresh);
    fh::makeSmall (removeTextButton);
    installButton.onClick    = [this] { if (onInstall) onInstall(); };
    scanButton.onClick       = [this] { if (onScan) onScan(); };
    reloadButton.onClick     = [this] { if (onReload) onReload(); };
    removeTextButton.onClick = [this] { if (onRemove) onRemove(); };

    upButton.setIconSize (16.0f);
    downButton.setIconSize (16.0f);

    for (auto* b : std::initializer_list<Component*> { &powerButton, &openButton, &upButton, &downButton, &removeButton,
                                                       &installButton, &scanButton, &reloadButton, &removeTextButton })
    {
        addChildComponent (b);
        b->addMouseListener (this, false);   // Hover der Zeile bleibt, wenn die Maus über einem Knopf ist
    }
}

void ChainRow::setInfo (int i, int n, const RowInfo& r, bool install)
{
    index = i;
    total = n;
    info = r;
    canInstall = install;

    const bool bypassed = info.state == RowInfo::State::bypassed;
    if (bypassed) powerButton.setInk (T().textLabel.withMultipliedAlpha (0.6f));
    else          powerButton.clearInk();
    openButton.setAlpha (bypassed ? 0.5f : 1.0f);
    removeButton.setAlpha (bypassed ? 0.5f : 1.0f);
    powerButton.setTooltip (bypassed ? L ("Einschalten", "Turn on") : L ("Umgehen (Bypass)", "Bypass"));
    openButton.setTooltip (L ("Plugin-Fenster öffnen", "Open plugin window"));
    upButton.setTooltip (L ("Nach oben (Alt + ↑)", "Move up (Alt + ↑)"));
    downButton.setTooltip (L ("Nach unten (Alt + ↓)", "Move down (Alt + ↓)"));
    removeButton.setTooltip (L ("Entfernen", "Remove"));
    upButton.setEnabled (i > 0);
    downButton.setEnabled (i < n - 1);

    installButton.setButtonText (L ("In Faderhaus installieren", "Install in Faderhaus"));
    scanButton.setButtonText (L ("Ordner scannen", "Scan folders"));
    reloadButton.setButtonText (L ("Erneut laden", "Load again"));
    removeTextButton.setButtonText (L ("Entfernen", "Remove"));

    // Fehlt ein Plugin und lässt es sich installieren, ist "Ordner scannen" der Zweitknopf
    if (info.state == RowInfo::State::missing && ! canInstall) ds::makePrimary (scanButton);
    else                                                        ds::makeSecondary (scanButton);

    setTooltip (info.tooltip);
    setTitle (info.name);
    updateHover();
    resized();
    repaint();
}

void ChainRow::setLevel (float f, float p)
{
    if (std::abs (f - level) < 0.004f && std::abs (p - peak) < 0.004f)
        return;
    level = f;
    peak = p;
    repaint (levelX (getWidth()), 0, AM::rowMeterW + 6, getHeight());
}

void ChainRow::setLifted (bool b)
{
    lifted = b;
    updateHover();
    repaint();
}

String ChainRow::problemText() const
{
    return info.state == RowInfo::State::missing
               ? L ("Nicht gefunden. Installiere es oder durchsuche den Plugin-Ordner.",
                    "Not found. Install it or search the plugin folder.")
               : L ("Plugin konnte nicht geladen werden.", "The plugin could not be loaded.");
}

int ChainRow::heightForWidth (int width) const
{
    if (! isProblem())
        return AM::pluginRowH;

    const float textW = (float) (width - nameX - 50);
    const auto h = fh::wrappedHeight (problemText(), fh::sans (AM::rowTitle), textW, 0, (float) problemLineH / AM::rowTitle);
    return problemTextTop + (int) std::ceil (h) + 10 + M::ctlSmallH + 12;
}

Rectangle<int> ChainRow::gripArea() const
{
    return { 0, 0, (int) nodeX - 10, isProblem() ? 40 : getHeight() };
}

void ChainRow::updateHover()
{
    hover = forcedHover || lifted || isMouseOver (true);

    const bool problem = isProblem();
    const bool showMove = hover && ! lifted && ! problem;
    powerButton.setVisible (! problem);
    openButton.setVisible (! problem);
    upButton.setVisible (showMove);
    downButton.setVisible (showMove);
    removeButton.setVisible (true);
    installButton.setVisible (info.state == RowInfo::State::missing && canInstall);
    scanButton.setVisible (info.state == RowInfo::State::missing);
    reloadButton.setVisible (info.state == RowInfo::State::failed);
    removeTextButton.setVisible (info.state == RowInfo::State::failed);
    repaint();
}

void ChainRow::resized()
{
    const int w = getWidth();
    const bool problem = isProblem();
    const int s = 30, cy = problem ? problemTop + problemTitleH / 2 - s / 2 + 3 : (getHeight() - s) / 2;

    powerButton.setBounds (actionX (w, 0), cy, s, s);
    openButton.setBounds (actionX (w, 1), cy, s, s);
    removeButton.setBounds (actionX (w, 2) - (problem ? 6 : 0), cy, s, s);

    // ▲ ▼ an Stelle des Pegels (24er Knöpfe)
    const int lx = levelX (w);
    upButton.setBounds (lx + 12, (getHeight() - 26) / 2, 26, 26);
    downButton.setBounds (lx + 39, (getHeight() - 26) / 2, 26, 26);

    if (problem)
    {
        const int by = getHeight() - 12 - M::ctlSmallH;
        int bx = nameX;
        for (auto* b : { &installButton, &reloadButton, &scanButton, &removeTextButton })
            if (b->isVisible())
            {
                const int bw = fh::idealButtonWidth (*b);
                b->setBounds (bx, by, bw, M::ctlSmallH);
                bx += bw + 6;
            }
    }
}

void ChainRow::paint (Graphics& g)
{
    const auto& t = T();
    const auto r = getLocalBounds().toFloat();
    const bool problem = isProblem();
    const bool bypassed = info.state == RowInfo::State::bypassed;
    auto ring = t.cardBg;

    if (lifted)
    {
        g.setColour (t.surface);
        g.fillRoundedRectangle (r, AM::rowRadius);
        g.setColour (t.surfaceRing);
        g.drawRoundedRectangle (r.reduced (0.25f), AM::rowRadius, 0.5f);
        ring = t.surface;
    }
    else if (problem)
    {
        g.setColour (fh::A().warnBg);
        if (info.state == RowInfo::State::failed)
            g.setColour (fh::A().errBg);
        g.fillRoundedRectangle (r, AM::rowRadius);
        ring = t.cardBg.overlaidWith (info.state == RowInfo::State::failed ? fh::A().errBg : fh::A().warnBg);
    }
    else if (hover)
    {
        g.setColour (t.fillSoft);
        g.fillRoundedRectangle (r, AM::rowRadius);
        ring = t.cardBg.overlaidWith (t.fillSoft);
    }

    // Signallinie durch die Knoten-Spalte, Statuspunkt darauf (umgangen: grau)
    const float nodeY = problem ? (float) problemTop + (float) problemTitleH * 0.5f : r.getCentreY();
    signalLine (g, 0.0f, r.getHeight());
    const auto colour = info.state == RowInfo::State::ok       ? t.statusOk
                      : info.state == RowInfo::State::missing  ? t.statusUpd
                      : info.state == RowInfo::State::failed   ? t.statusErr
                                                               : t.textLabel.withMultipliedAlpha (0.75f);
    nodeDot (g, { nodeX, nodeY }, colour, ring);

    // Griff: nur bei hover (oder angehoben)
    if (hover && ! problem)
        fh::paint::svgIcon (g, fh::icons::grip, Rectangle<float> (16.0f, 16.0f).withCentre ({ (float) gripX + 8.0f, r.getCentreY() }),
                            t.textLabel, 2.2f);

    // Nummer + Name, darunter Format · Hersteller
    const float alpha = bypassed ? 0.5f : 1.0f;
    const int nameRight = problem ? getWidth() - 50 : (upButton.isVisible() || ! bypassed ? levelX (getWidth()) - 10 : levelX (getWidth()) - 10);
    {
        const auto line = problem ? Rectangle<float> ((float) nameX, (float) problemTop, (float) (nameRight - nameX), (float) problemTitleH)
                                  : Rectangle<float> ((float) nameX, 4.0f, (float) (nameRight - nameX), 20.0f);
        const auto fn = fh::sans (AM::rowTitle, ds::Weight::semiBold);
        const auto number = String (index + 1);
        const float nw = fh::textWidth (fn, number) + 7.0f;
        g.setFont (Font (fn));
        g.setColour (t.textLabel.withMultipliedAlpha (alpha));
        g.drawText (number, line.withWidth (nw), Justification::centredLeft, false);
        g.setColour (t.textTitle.withMultipliedAlpha (alpha));
        g.drawText (info.name, line.withTrimmedLeft (nw), Justification::centredLeft, true);
    }

    if (problem)
    {
        fh::drawWrapped (g, problemText(), fh::sans (AM::rowTitle), t.textBody,
                         { (float) nameX, (float) problemTextTop, (float) (getWidth() - nameX - 50), 80.0f }, 0, (float) problemLineH / AM::rowTitle);
    }
    else
    {
        g.setFont (Font (fh::sans (AM::small)));
        g.setColour (t.textLabel.withMultipliedAlpha (alpha));
        g.drawText (info.sub, Rectangle<float> ((float) nameX, 24.0f, (float) (nameRight - nameX), 17.0f), Justification::centredLeft, true);

        if (! upButton.isVisible())
        {
            const auto levelArea = Rectangle<float> ((float) levelX (getWidth()), 0.0f, (float) AM::rowMeterW, r.getHeight());
            if (bypassed)
            {
                // Abzeichen "umgangen" (Pille, Text textTitle auf fill)
                const auto f = fh::sans (12.5f, ds::Weight::semiBold);
                const auto text = L ("umgangen", "bypassed");
                const float bw = fh::textWidth (f, text) + 18.0f;
                const auto badge = Rectangle<float> (bw, 23.0f).withCentre ({ levelArea.getRight() - bw * 0.5f + 6.0f, levelArea.getCentreY() });
                g.setColour (t.fill);
                g.fillRoundedRectangle (badge, badge.getHeight() * 0.5f);
                g.setColour (t.textTitle);
                g.setFont (Font (f));
                g.drawText (text, badge, Justification::centred, false);
            }
            else
                fh::paint::levelBar (g, levelArea.withSizeKeepingCentre ((float) AM::rowMeterW, (float) AM::rowMeterH), level, peak);
        }
    }

    if (hasKeyboardFocus (false))
        fh::paint::focusRing (g, r.reduced (2.0f), AM::rowRadius);
}

void ChainRow::mouseMove (const MouseEvent&) { updateHover(); }

void ChainRow::mouseDown (const MouseEvent& e)
{
    draggingGrip = false;
    bodyPress = false;
    if (e.eventComponent != this)
        return;

    pressEvent = std::make_unique<MouseEvent> (e);
    if (gripArea().contains (e.getPosition()))
    {
        beginDrag();   // am Griff: sofort
        return;
    }

    // Sonst: kurz gedrückt halten (350 ms) oder gleich ziehen hebt die Zeile an
    bodyPress = true;
    startTimer (350);
}

void ChainRow::beginDrag()
{
    stopTimer();
    if (draggingGrip || pressEvent == nullptr || isProblem())
        return;
    draggingGrip = true;
    if (onGripDown) onGripDown (*pressEvent);
}

void ChainRow::timerCallback()
{
    stopTimer();
    if (bodyPress && isMouseButtonDown())
        beginDrag();
}

void ChainRow::mouseDrag (const MouseEvent& e)
{
    if (e.eventComponent != this)
        return;
    if (! draggingGrip && bodyPress && e.getDistanceFromDragStart() > 6)
        beginDrag();
    if (draggingGrip && onGripDrag)
        onGripDrag (e);
}

void ChainRow::mouseUp (const MouseEvent& e)
{
    stopTimer();
    if (e.eventComponent != this)
        return;
    bodyPress = false;
    if (draggingGrip)
    {
        draggingGrip = false;
        if (onGripUp) onGripUp (e);
        return;
    }
    if (e.mouseWasClicked() && ! isProblem() && onOpen)
        onOpen();
}

bool ChainRow::keyPressed (const KeyPress& k)
{
    if (k.getModifiers().isAltDown() && k.getKeyCode() == KeyPress::upKey)   { if (index > 0 && onUp) onUp(); return true; }
    if (k.getModifiers().isAltDown() && k.getKeyCode() == KeyPress::downKey) { if (index < total - 1 && onDown) onDown(); return true; }
    if (k == KeyPress::returnKey && ! isProblem()) { if (onOpen) onOpen(); return true; }
    if (k == KeyPress::deleteKey) { if (onRemove) onRemove(); return true; }
    return false;
}

//==============================================================================
ChainView::ChainView (MainComponent& o) : owner (o)
{
    addRow.onClick = [this] { owner.showAddPlugin(); };
    addAndMakeVisible (addRow);
    addChildComponent (emptyPrimary);
    addChildComponent (emptySecondary);
    fh::makeSmall (monitorOffButton);
    addChildComponent (monitorOffButton);
}

void ChainView::layout (int w, int minHeight)
{
    int y = 0;
    ioTop = y;
    y += AM::inputRowH;
    ioBottom = y;

    // Abhören-Hinweis direkt unter dem Mikrofon (gleiche Bedingung wie der Knopf rechts)
    monitorOffButton.setVisible (monitorHint);
    if (monitorHint)
    {
        const int bw = fh::idealButtonWidth (monitorOffButton);
        const float textW = (float) (w - 4 - 37 - bw - 22);
        const int textH = (int) std::ceil (fh::boldLeadHeight (L ("Abhören ist an.", "Monitoring is on."), monitorHintText(), AM::rowTitle, textW));
        const int h = jmax (44, textH + 21);
        hintArea = { 2, y + 4, w - 4, h };
        monitorOffButton.setBounds (hintArea.getRight() - 12 - bw, hintArea.getCentreY() - M::ctlH / 2, bw, M::ctlH);
        y = hintArea.getBottom() + 4;
    }
    else
    {
        hintArea = {};
        y += AM::rowGap;
    }

    for (auto* row : rows)
    {
        if (row->isLifted())
        {
            y += row->getHeight() + AM::rowGap;   // Platz bleibt frei, Position kommt von continueDrag
            continue;
        }
        const int h = row->heightForWidth (w);
        row->setBounds (0, y, w, h);
        y += h + AM::rowGap;
    }

    addRow.setVisible (! empty);
    emptyPrimary.setVisible (empty);
    emptySecondary.setVisible (empty && emptySecondary.getButtonText().isNotEmpty());

    if (! empty)
    {
        addTop = y;
        addRow.setBounds (0, y, w, AM::addRowH);
        y += AM::addRowH + 8;
        setSize (w, jmax (y, minHeight));
        return;
    }

    // Leere Kette: App-Icon 44, Titel, Satz, Knöpfe - mittig im Rest
    emptyTop = y;
    const int h = jmax (minHeight, y + 320);
    setSize (w, h);

    const auto text = owner.hasKnownPlugins()
        ? L ("Füge dein erstes Plugin hinzu. Das Signal geht bis dahin direkt vom Mikrofon zum Ausgang.",
             "Add your first plugin. Until then the signal goes straight from the microphone to the output.")
        : L ("Es wurden noch keine Plugins gefunden. Durchsuche deine Plugin-Ordner oder übernimm die Plugins aus Faderhaus.",
             "No plugins have been found yet. Search your plugin folders or take the plugins from Faderhaus.");
    const float textW = jmin (282.0f, (float) w - 40.0f);
    const float tH = fh::wrappedHeight (text, fh::sans (13.0f), textW, 0, 1.36f);
    const float block = 44.0f + 14.0f + 22.0f + 6.0f + tH + 14.0f + (float) M::ctlH;
    const float top = (float) emptyTop + jmax (0.0f, ((float) h - (float) emptyTop - 30.0f - block) * 0.5f);
    const int by = roundToInt (top + block - (float) M::ctlH);

    const int w1 = fh::idealButtonWidth (emptyPrimary);
    const int w2 = emptySecondary.isVisible() ? fh::idealButtonWidth (emptySecondary) : 0;
    const int total = w1 + (w2 > 0 ? 8 + w2 : 0);
    int bx = (w - total) / 2;
    emptyPrimary.setBounds (bx, by, w1, M::ctlH);
    bx += w1 + 8;
    if (w2 > 0)
        emptySecondary.setBounds (bx, by, w2, M::ctlH);

    getProperties().set ("emptyBlockTop", top);
    getProperties().set ("emptyText", text);
    getProperties().set ("emptyTextW", textW);
}

String ChainView::monitorHintText() const
{
    return L ("Du hörst dich selbst über {0}.", "You hear yourself via {0}.").replace ("{0}", monitorOutput);
}

int ChainView::insertionIndexFor (float y) const
{
    int k = 0;
    for (auto* row : rows)
        if (row->getIndex() != dragFrom && (float) row->getBounds().getCentreY() < y)
            ++k;
    return k;
}

void ChainView::startDrag (ChainRow& row, const MouseEvent& e)
{
    dragFrom = row.getIndex();
    liftedOriginal = row.getBounds();
    grabOffset = e.getEventRelativeTo (this).position - row.getPosition().toFloat();
    row.setLifted (true);
    row.toFront (false);
    row.setTopLeftPosition (liftedOriginal.getPosition().translated (AM::dragOffsetX, AM::dragOffsetY));
    dropIndex = dragFrom;
    repaint();
}

void ChainView::continueDrag (ChainRow& row, const MouseEvent& e)
{
    if (dragFrom < 0)
        return;
    const auto p = e.getEventRelativeTo (this).position;
    const int y = jlimit (ioBottom - row.getHeight() / 2, getHeight() - row.getHeight() / 2, roundToInt (p.y - grabOffset.y));
    row.setTopLeftPosition (liftedOriginal.getX() + AM::dragOffsetX, y + AM::dragOffsetY);
    dropIndex = insertionIndexFor ((float) row.getBounds().getCentreY());
    repaint();
}

void ChainView::endDrag (ChainRow& row, const MouseEvent&)
{
    if (dragFrom < 0)
        return;
    const int from = dragFrom, to = dropIndex;
    dragFrom = dropIndex = -1;
    row.setLifted (false);
    repaint();
    if (to >= 0 && to != from)
        owner.moveSlot (from, to);
    else
        owner.resized();
}

void ChainView::showDemoDrag (int from, int insertAt)
{
    if (! isPositiveAndBelow (from, rows.size()))
        return;
    auto* row = rows[from];
    dragFrom = from;
    dropIndex = insertAt;
    liftedOriginal = row->getBounds();
    row->setLifted (true);
    row->toFront (false);
    row->setTopLeftPosition (liftedOriginal.getPosition().translated (AM::dragOffsetX, AM::dragOffsetY));
    repaint();
}

void ChainView::paint (Graphics& g)
{
    const auto& t = T();
    const int w = getWidth();
    const float micY = (float) ioTop + (float) AM::inputRowH * 0.5f;

    // Signallinie vom Mikrofon bis zum "+" (die Zeilen zeichnen ihr Stück darüber selbst)
    if (! empty)
        signalLine (g, micY, (float) addTop + (float) AM::addRowH * 0.5f);

    // Mikrofon-Zeile: Mikro-Icon im 22er-Kreis (contentBg), Name + Gerät · Eingang, Eingangspegel
    {
        const auto node = Rectangle<float> ((float) AM::inputNode, (float) AM::inputNode).withCentre ({ nodeX, micY });
        g.setColour (t.contentBg);
        g.fillEllipse (node);
        fh::paint::svgIcon (g, fh::icons::mic, node.reduced (3.5f), t.textLabel, 1.4f);

        const auto textW = (float) (levelX (w) - 10 - nameX);
        g.setFont (Font (fh::sans (AM::rowTitle, ds::Weight::semiBold)));
        g.setColour (t.textTitle);
        g.drawText (inputName, Rectangle<float> ((float) nameX, micY - 21.0f, textW, 20.0f), Justification::centredLeft, true);
        g.setFont (Font (fh::sans (AM::small)));
        g.setColour (t.textLabel);
        g.drawText (inputSub, Rectangle<float> ((float) nameX, micY, textW, 18.0f), Justification::centredLeft, true);

        fh::paint::levelBar (g, Rectangle<float> ((float) levelX (w), micY - 3.0f, (float) AM::rowMeterW, (float) AM::rowMeterH),
                             inputLevel, inputLevel > 0.01f ? jmin (1.0f, inputLevel + 0.06f) : 0.0f);
    }

    // Abhören-Hinweis
    if (! hintArea.isEmpty())
    {
        const auto r = hintArea.toFloat();
        g.setColour (fh::paint::hintBackground (fh::paint::Tone::neutral));
        g.fillRoundedRectangle (r, 10.0f);
        fh::paint::icon (g, ds::Icon::headphones, Rectangle<float> (18.0f, 18.0f).withCentre ({ r.getX() + 19.0f, r.getY() + 19.0f }), t.textLabel);
        const auto textArea = Rectangle<float> (r.getX() + 35.0f, r.getY() + 10.5f, (float) monitorOffButton.getX() - 12.0f - (r.getX() + 35.0f), r.getHeight());
        fh::drawBoldLead (g, L ("Abhören ist an.", "Monitoring is on."), monitorHintText(), AM::rowTitle, t.textTitle, t.textBody, textArea);
    }

    // Angehobene Zeile: Schatten 0/10/24
    for (auto* row : rows)
        if (row->isLifted())
        {
            Path p;
            p.addRoundedRectangle (row->getBounds().toFloat(), AM::rowRadius);
            DropShadow (t.surfaceShadow, 24, { 0, 10 }).drawForPath (g, p);
        }

    if (empty)
    {
        const float top = (float) getProperties()["emptyBlockTop"];
        const auto text = getProperties()["emptyText"].toString();
        const float textW = (float) getProperties()["emptyTextW"];
        const float cx = (float) w * 0.5f;
        fh::paint::appIcon (g, Rectangle<float> (44.0f, 44.0f).withCentre ({ cx, top + 22.0f }), fh::paint::App::vocalChain);
        g.setFont (Font (fh::sans (AM::h3, ds::Weight::bold)));
        g.setColour (t.textTitle);
        g.drawText (L ("Noch keine Plugins in der Kette", "No plugins in the chain yet"),
                    Rectangle<float> (0.0f, top + 58.0f, (float) w, 22.0f), Justification::centred, true);
        fh::drawWrapped (g, text, fh::sans (13.0f), t.textLabel, Rectangle<float> (textW, 200.0f).withPosition (cx - textW * 0.5f, top + 86.0f),
                         0, 1.36f, Justification::centredTop);
    }
}

void ChainView::paintOverChildren (Graphics& g)
{
    // Einfügemarke 2 px primary mit Punkt 8 am Anfang
    if (dragFrom < 0 || dropIndex < 0)
        return;

    int y = hintArea.isEmpty() ? ioBottom + AM::rowGap : hintArea.getBottom() + 4;
    int k = 0;
    for (auto* row : rows)
    {
        if (row->getIndex() == dragFrom)
            continue;
        if (k == dropIndex)
            break;
        y = row->getBottom() + AM::rowGap;
        ++k;
    }
    const float ly = (float) y - (float) AM::rowGap * 0.5f - 1.0f;
    const float x0 = nodeX - 8.0f;
    g.setColour (T().primary);
    g.fillRoundedRectangle (x0, ly, (float) getWidth() - 6.0f - x0, (float) AM::insertLineH, 1.0f);
    g.fillEllipse (Rectangle<float> ((float) AM::insertDot, (float) AM::insertDot).withCentre ({ x0, ly + 1.0f }));
}

//==============================================================================
class AddPluginPopover::List : public Component
{
public:
    explicit List (AddPluginPopover& o) : owner (o) { setMouseCursor (MouseCursor::PointingHandCursor); }

    struct Line { int entry = -1; String header; int y = 0, h = 0; };
    std::vector<Line> lines;

    static constexpr int rowH = 34, headerH = 28;

    void rebuild()
    {
        lines.clear();
        int y = 0, lastGroup = -1;
        for (int i = 0; i < owner.visible.size(); ++i)
        {
            const auto& e = owner.visible.getReference (i);
            if (e.group != lastGroup)
            {
                lastGroup = e.group;
                lines.push_back ({ -1, owner.groupLabels[e.group], y, headerH });
                y += headerH;
            }
            lines.push_back ({ i, {}, y, rowH });
            y += rowH;
        }
        if (owner.visible.isEmpty())
        {
            lines.push_back ({ -1, {}, 0, 48 });
            y = 48;
        }
        setSize (getWidth(), y + 6);
        repaint();
    }

    Rectangle<int> entryBounds (int entry) const
    {
        for (auto& l : lines)
            if (l.entry == entry)
                return { 6, l.y, getWidth() - 12, l.h };
        return {};
    }

    void paint (Graphics& g) override
    {
        const auto& t = T();
        for (auto& l : lines)
        {
            if (l.entry < 0)
            {
                g.setColour (t.textLabel);
                if (l.header.isNotEmpty())
                {
                    g.setFont (Font (fh::sans (12.0f, ds::Weight::semiBold)));
                    g.drawText (l.header, Rectangle<float> (14.0f, (float) l.y + 6.0f, (float) getWidth() - 28.0f, 18.0f),
                                Justification::centredLeft, true);
                }
                else
                {
                    g.setFont (Font (fh::sans (13.0f)));
                    g.drawText (L ("Nichts gefunden", "Nothing found"), Rectangle<int> (0, l.y, getWidth(), l.h), Justification::centred);
                }
                continue;
            }

            const auto& e = owner.visible.getReference (l.entry);
            const auto r = entryBounds (l.entry).toFloat();
            if (l.entry == owner.highlighted)
            {
                g.setColour (t.fill);
                g.fillRoundedRectangle (r, M::menuRowRadius);
            }

            auto c = r.reduced (8.0f, 0.0f);
            pluginTile (g, c.removeFromLeft (24.0f).withSizeKeepingCentre (24.0f, 24.0f), e);
            c.removeFromLeft (10.0f);

            // Format als Abzeichen (fill, Text textTitle)
            const auto ff = fh::sans (12.0f, ds::Weight::semiBold);
            const float fw = fh::textWidth (ff, e.format) + 14.0f;
            const auto badge = c.removeFromRight (fw).withSizeKeepingCentre (fw, 20.0f);
            g.setColour (t.fill);
            g.fillRoundedRectangle (badge, 5.0f);
            g.setFont (Font (ff));
            g.setColour (t.textTitle);
            g.drawText (e.format, badge, Justification::centred, false);
            c.removeFromRight (10.0f);

            g.setFont (Font (fh::sans (AM::rowTitle, ds::Weight::medium)));
            g.setColour (t.textTitle);
            g.drawText (e.name, c, Justification::centredLeft, true);
        }
    }

    int entryAt (Point<int> p) const
    {
        for (auto& l : lines)
            if (l.entry >= 0 && entryBounds (l.entry).contains (p))
                return l.entry;
        return -1;
    }

    void mouseMove (const MouseEvent& e) override
    {
        if (const int i = entryAt (e.getPosition()); i >= 0 && i != owner.highlighted)
        {
            owner.highlighted = i;
            repaint();
        }
    }

    void mouseUp (const MouseEvent& e) override
    {
        if (e.mouseWasClicked())
            if (const int i = entryAt (e.getPosition()); i >= 0)
                owner.choose (i);
    }

private:
    AddPluginPopover& owner;
};

AddPluginPopover::AddPluginPopover()
{
    list = std::make_unique<List> (*this);
    viewport.setViewedComponent (list.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (10);
    addAndMakeVisible (viewport);

    search.getProperties().set ("fh-bare", true);
    search.setFont (Font (fh::sans (14.0f)));
    search.setColour (TextEditor::textColourId, T().textTitle);
    search.setTextToShowWhenEmpty (L ("Plugin suchen", "Search plugins"), T().textLabel);
    search.setIndents (0, 0);
    search.setJustification (Justification::centredLeft);
    search.onTextChange = [this] { refilter(); };
    search.addKeyListener (this);
    addAndMakeVisible (search);

    fh::makeSmall (scanButton);
    fh::setIcon (scanButton, ds::Icon::refresh);
    scanButton.setButtonText (L ("Ordner scannen", "Scan folders"));
    scanButton.onClick = [this] { if (onScan) onScan(); };
    addAndMakeVisible (scanButton);

    groupLabels = { L ("Aus Faderhaus", "From Faderhaus"), L ("Weitere VST3", "Other VST3"), "VST2" };
}

AddPluginPopover::~AddPluginPopover()
{
    search.removeKeyListener (this);
}

void AddPluginPopover::setEntries (Array<Entry> e, int totalFound)
{
    all = std::move (e);
    total = totalFound;
    refilter();
}

void AddPluginPopover::setSearchText (const String& s)
{
    search.setText (s, true);
}

void AddPluginPopover::grabSearchFocus()
{
    search.grabKeyboardFocus();
}

void AddPluginPopover::refilter()
{
    const auto q = search.getText().trim();
    visible.clear();
    for (auto& e : all)
        if (q.isEmpty() || ! filterEnabled || e.name.containsIgnoreCase (q) || e.desc.manufacturerName.containsIgnoreCase (q))
            visible.add (e);

    // Gruppen-Labels mit Anzahl ("Aus Faderhaus · 5")
    const StringArray base { L ("Aus Faderhaus", "From Faderhaus"), L ("Weitere VST3", "Other VST3"), "VST2" };
    for (int gIndex = 0; gIndex < 3; ++gIndex)
    {
        int n = 0;
        for (auto& e : visible)
            n += e.group == gIndex ? 1 : 0;
        groupLabels.set (gIndex, base[gIndex] + dot + String (n));
    }

    highlighted = visible.isEmpty() ? -1 : 0;
    list->setSize (jmax (1, viewport.getMaximumVisibleWidth()), list->getHeight());
    list->rebuild();
    resized();
    repaint();
}

int AddPluginPopover::preferredHeight (int maxHeight) const
{
    return jmin (maxHeight, 50 + list->getHeight() + 1 + 46);
}

void AddPluginPopover::resized()
{
    auto r = getLocalBounds().reduced (shadowPad, 0).withTrimmedTop (shadowPad / 2).withTrimmedBottom (shadowPad + 8);
    searchArea = r.removeFromTop (50).reduced (8).withTrimmedBottom (-2);
    search.setBounds (searchArea.withTrimmedLeft (38).withTrimmedRight (10));
    footerArea = r.removeFromBottom (46);
    r.removeFromBottom (1);
    viewport.setBounds (r);
    list->setSize (viewport.getMaximumVisibleWidth(), list->getHeight());
    const int bw = fh::idealButtonWidth (scanButton);
    scanButton.setBounds (footerArea.getRight() - 12 - bw, footerArea.getCentreY() - M::ctlH / 2, bw, M::ctlH);
}

void AddPluginPopover::paint (Graphics& g)
{
    const auto& t = T();
    const auto body = getLocalBounds().reduced (shadowPad, 0).withTrimmedTop (shadowPad / 2).withTrimmedBottom (shadowPad + 8).toFloat();
    fh::paint::surface (g, body, M::popoverRadius);

    // Suchfeld (gefüllt, Fokusring)
    const auto sa = searchArea.toFloat().reduced (2.0f);
    fh::paint::fill (g, sa, M::searchRadius, fh::paint::State::normal);
    fh::paint::focusRing (g, sa, M::searchRadius);
    fh::paint::icon (g, ds::Icon::search, Rectangle<float> (16.0f, 16.0f).withCentre ({ sa.getX() + 20.0f, sa.getCentreY() }), t.textLabel);

    fh::paint::line (g, body.getX() + 6.0f, body.getRight() - 6.0f, (float) footerArea.getY() - 1.0f);

    g.setFont (Font (fh::sans (12.5f)));
    g.setColour (t.textLabel);
    g.drawText (String (total) + (total == 1 ? L (" Plugin gefunden", " plugin found") : L (" Plugins gefunden", " plugins found")),
                footerArea.withTrimmedLeft (14).withRight (scanButton.getX() - 8), Justification::centredLeft, true);
}

bool AddPluginPopover::keyPressed (const KeyPress& k, Component*)
{
    if (k == KeyPress::escapeKey) { if (onClose) onClose(); return true; }
    if (k == KeyPress::returnKey) { if (highlighted >= 0) choose (highlighted); return true; }
    if (k == KeyPress::downKey || k == KeyPress::upKey)
    {
        if (visible.isEmpty())
            return true;
        highlighted = jlimit (0, visible.size() - 1, highlighted + (k == KeyPress::downKey ? 1 : -1));
        const auto b = list->entryBounds (highlighted);
        if (b.getY() < viewport.getViewPositionY())
            viewport.setViewPosition (0, b.getY() - 28);
        else if (b.getBottom() > viewport.getViewPositionY() + viewport.getViewHeight())
            viewport.setViewPosition (0, b.getBottom() - viewport.getViewHeight());
        list->repaint();
        return true;
    }
    return false;
}

void AddPluginPopover::choose (int i)
{
    if (isPositiveAndBelow (i, visible.size()) && onChoose)
        onChoose (visible.getReference (i).desc);
}

//==============================================================================
PluginWindow::PluginWindow (AudioPluginInstance& plugin, std::function<void()> onCloseRequested)
    : DocumentWindow (plugin.getName(), T().contentBg,
                      DocumentWindow::closeButton | DocumentWindow::minimiseButton),
      onClose (std::move (onCloseRequested))
{
    setUsingNativeTitleBar (true);

    AudioProcessorEditor* editor = plugin.hasEditor() ? plugin.createEditorAndMakeActive() : nullptr;

    if (editor == nullptr)
        editor = new GenericAudioProcessorEditor (plugin);

    setContentOwned (editor, true);
    setResizable (editor->isResizable(), false);
    setVisible (true);
    ds::updateTitleBar (*this);
}

PluginWindow::~PluginWindow()
{
    clearContentComponent();
}

void PluginWindow::closeButtonPressed()
{
    if (onClose)
        onClose();
}

//==============================================================================
MainComponent::MainComponent (AudioEngine& e, PropertiesFile& p, const File& dataDirectory)
    : engine (e), props (p),
      presets (dataDirectory.getChildFile ("Presets")),
      lastChainFile (dataDirectory.getChildFile ("LastChain.xml")),
      deadMansPedalFile (dataDirectory.getChildFile ("ScanCrashList.txt"))
{
    fh::overlayHost = this;   // Menüs als Kind des Fensters (kommen mit ins Seitenbild)

    // --- Kopf ---
    presetField.onBeforeOpen = [this] { refreshPresetField(); };
    presetField.onChange = [this] (int id)
    {
        const auto names = presets.getPresetNames();
        if (id == 1001)      newEmptyChain();
        else if (id == 1002) importPreset();
        else if (id == 1003) presets.getFolder().startAsProcess();
        else if (isPositiveAndBelow (id - 1, names.size()))
            loadPreset (names[id - 1]);
        refreshPresetField();
    };
    saveButton.onClick = [this] { showSaveMenu(); };
    settingsButton.onClick = [this] { openSettings (SettingsComponent::Section::audio); };

    // --- Kette ---
    chainViewport.setViewedComponent (&chainView, false);
    chainViewport.setScrollBarsShown (true, false);
    chainViewport.setScrollBarThickness (10);

    chainView.emptyPrimary.onClick = [this]
    {
        if (hasKnownPlugins()) showAddPlugin();
        else                   startPluginScan();
    };
    chainView.emptySecondary.onClick = [this]
    {
        if (hasKnownPlugins()) startPluginScan();
        else                   openSettings (SettingsComponent::Section::plugins, true);
    };
    chainView.monitorOffButton.onClick = [this]
    {
        if (isDemo())
            return;
        engine.setMonitoring (false);
        props.setValue ("monitoring", false);
        updateMonitor();
    };

    // --- Fader ---
    fader.setRange (AudioEngine::minGainDb, AudioEngine::maxGainDb);
    fader.setValue (engine.getGainDb(), dontSendNotification);
    fader.onValueChange = [this]
    {
        engine.setGainDb ((float) fader.getValue());
        repaint (outValueArea);
    };

    // --- Abhören ---
    monitorButton.onClick = [this]
    {
        if (isDemo())
            return;
        if (! engine.canMonitor())
        {
            openSettings (SettingsComponent::Section::audio);
            return;
        }

        engine.setMonitoring (! engine.isMonitoring());
        props.setValue ("monitoring", engine.isMonitoring());
        updateMonitor();
    };

    // --- Statuszeile ---
    fh::makeSmall (statusButton);
    statusButton.onClick = [this] { openSettings (SettingsComponent::Section::audio); };
    fh::makeLink (warningLink);
    warningLink.onClick = [this] { openSettings (SettingsComponent::Section::audio); };
    fh::makeSmall (updateButton);
    updateButton.onClick = [this]
    {
        if (updater.getState() == UpdateChecker::State::available)
        {
            updateStartedByUser = true;
            updater.downloadAndInstall();
        }
        else
            openSettings (SettingsComponent::Section::update);
    };
    addChildComponent (statusButton);
    addChildComponent (updateButton);
    addChildComponent (warningLink);

    for (auto* c : std::initializer_list<Component*> { &presetField, &saveButton, &settingsButton, &chainViewport,
                                                       &fader, &meter, &meterScale, &monitorButton })
        addAndMakeVisible (c);

    updater.onStateChanged = [this] { updateStatus(); };

    Timer::callAfterDelay (2500, [sp = SafePointer<MainComponent> (this)]
    {
        if (sp != nullptr && ! sp->isDemo())
            sp->updater.checkForUpdates();
    });

    engine.addChangeListener (this);
    engine.getMainDevice().addChangeListener (this);
    engine.getKnownPlugins().addChangeListener (this);
    engine.onPluginAboutToBeDeleted = [this] (AudioProcessor* proc) { pluginWindows.erase (proc); };

    applyTexts();
    currentPreset = props.getValue ("lastPreset");
    refreshPresetField();
    rebuildChain();
    updateStatus();
    updateMonitor();

    setSize (AM::vcW, AM::vcH);
    startTimerHz (30);
}

MainComponent::~MainComponent()
{
    stopTimer();

    if (fh::overlayHost == this)
        fh::overlayHost = nullptr;

    updater.onStateChanged = nullptr;
    engine.onPluginAboutToBeDeleted = nullptr;
    engine.removeChangeListener (this);
    engine.getMainDevice().removeChangeListener (this);
    engine.getKnownPlugins().removeChangeListener (this);

    settingsView.reset();

    addPopover.reset();
    popoverCatcher.reset();
    nameDialog.reset();
    pluginWindows.clear();
    chainViewport.setViewedComponent (nullptr, false);
}

//==============================================================================
void MainComponent::applyTexts()
{
    presetField.setTooltip (L ("Preset laden", "Load preset"));
    saveButton.setTooltip (L ("Speichern", "Save"));
    settingsButton.setTooltip (L ("Einstellungen", "Settings"));
    chainView.addRow.setButtonText (L ("Plugin hinzufügen", "Add plugin"));
    fader.setTooltip (L ("Ausgangslautstärke (Doppelklick = 0 dB)", "Output volume (double-click = 0 dB)"));
    meter.setTooltip (L ("Ausgangspegel (Klick setzt Clip und Spitzen zurück)", "Output level (click resets clip and peaks)"));
    statusButton.setButtonText (L ("Einstellungen öffnen", "Open settings"));
    warningLink.setButtonText (L ("Ändern", "Change"));
    chainView.monitorOffButton.setButtonText (L ("Aus", "Off"));
    chainView.monitorOffButton.setTooltip (L ("Abhören ausschalten", "Turn monitoring off"));
}

void MainComponent::languageChanged()
{
    applyTexts();
    refreshPresetField();
    rebuildChain();
    updateStatus();
    updateMonitor();
    closeAddPlugin();

    // Offene Einstellungen mit den neuen Texten neu aufbauen (gleicher Bereich)
    if (settingsView != nullptr)
    {
        const auto section = settingsView->getCurrentSection();
        settingsView.reset();
        openSettings (section);
    }
    repaint();
}

void MainComponent::saveSession()
{
    if (isDemo())
        return;

    if (auto xml = engine.createChainXml())
        if (! xml->writeTo (lastChainFile))
            Logger::writeToLog ("FEHLER: Kette konnte nicht gespeichert werden: " + lastChainFile.getFullPathName());

    props.setValue ("gainDb", engine.getGainDb());
    props.setValue ("monitoring", engine.isMonitoring());
    props.setValue ("lastPreset", currentPreset);

    if (auto xml = engine.getMainDevice().createStateXml())
        props.setValue ("mainDevice", xml.get());

    props.setValue ("micOutput", engine.getMicOutputName());
    props.setValue ("micOutputExclusive", engine.isMicOutputExclusiveWanted());
    props.setValue ("monitorTarget", (int) engine.getMonitorTarget());
    props.setValue ("monitorDevice", engine.getMonitorDeviceName());

    if (auto xml = engine.getKnownPlugins().createXml())
        props.setValue ("pluginList", xml.get());

    if (! props.saveIfNeeded())
        Logger::writeToLog ("FEHLER: Einstellungen konnten nicht gespeichert werden: " + props.getFile().getFullPathName());
}

void MainComponent::restoreSession()
{
    if (props.getBoolValue ("loadingChain", false))
    {
        // Beim letzten Mal ist ein Plugin beim Laden abgestürzt -> diesmal nicht automatisch laden
        props.setValue ("loadingChain", false);
        props.saveIfNeeded();
        lastChainFile.copyFileTo (lastChainFile.getSiblingFile ("LastChain.backup.xml"));

        showProblems (L ("Kette nicht geladen", "Chain not loaded"),
                      { L ("Beim letzten Start ist das Programm beim Laden der Plugins abgestürzt. "
                           "Die Kette wurde deshalb diesmal nicht automatisch geladen "
                           "(Sicherung: LastChain.backup.xml).",
                           "Last time the app crashed while loading the plugins, "
                           "so the chain was not loaded automatically this time "
                           "(backup: LastChain.backup.xml).") });
        return;
    }

    std::unique_ptr<XmlElement> xml;

    if (lastChainFile.existsAsFile())
        xml = XmlDocument::parse (lastChainFile);
    else if (presets.exists (currentPreset))
        xml = presets.load (currentPreset);

    if (xml != nullptr)
    {
        props.setValue ("loadingChain", true);
        props.saveIfNeeded();

        const auto problems = engine.loadChainXml (*xml);

        props.setValue ("loadingChain", false);
        props.saveIfNeeded();
        Logger::writeToLog ("Kette geladen: " + String (engine.getNumSlots()) + " Plugins"
                            + (problems.isEmpty() ? String() : ", Probleme: " + problems.joinIntoString ("; ")));
        // Fehlende Plugins zeigt die Kette selbst (mit Knopf zur Lösung) - kein Dialog mehr
    }

    if (! presets.exists (currentPreset))
        currentPreset = {};

    refreshPresetField();
}

//==============================================================================
void MainComponent::changeListenerCallback (ChangeBroadcaster* source)
{
    if (source == &engine)
    {
        rebuildChain();
        updateStatus();
        updateMonitor();
    }
    else if (source == &engine.getMainDevice())
    {
        if (! isDemo())
        {
            if (auto xml = engine.getMainDevice().createStateXml())
                props.setValue ("mainDevice", xml.get());


            props.saveIfNeeded();
        }
        Logger::writeToLog ("Audiogeraet: " + engine.getStatusText());
        updateStatus();
        updateMonitor();
        updateInputInfo();
    }
    else if (source == &engine.getKnownPlugins())
    {
        if (! isDemo())
        {
            if (auto xml = engine.getKnownPlugins().createXml())
                props.setValue ("pluginList", xml.get());

            const bool ok = props.saveIfNeeded();
            Logger::writeToLog ("Plugin-Liste geaendert: " + String (engine.getKnownPlugins().getNumTypes())
                                + " Plugins, gespeichert=" + String ((int) ok));
        }
        rebuildChain();   // leere Kette: Text/Knöpfe hängen davon ab, ob Plugins gefunden wurden
    }
}

void MainComponent::timerCallback()
{
    const auto now = Time::getMillisecondCounterHiRes() * 0.001;
    const auto dt = lastTimerSeconds > 0.0 ? jlimit (0.0, 0.5, now - lastTimerSeconds) : 1.0 / 30.0;
    lastTimerSeconds = now;

    ++timerTicks;

    if (! isDemo())
    {
        meter.setLevels (engine.getAndResetPeak (0), engine.getAndResetPeak (1), dt);

        inputFollower.push (engine.getAndResetInputPeak(), dt);
        const float in = levelFraction (inputFollower.level);
        if (std::abs (in - chainView.inputLevel) > 0.004f)
        {
            chainView.inputLevel = in;
            chainView.repaint (0, 0, chainView.getWidth(), AM::inputRowH);
        }

        rowFollowers.resize ((size_t) engine.getNumSlots());
        for (int i = 0; i < engine.getNumSlots() && i < chainView.rows.size(); ++i)
        {
            auto& f = rowFollowers[(size_t) i];
            f.push (engine.getAndResetSlotPeak (i), dt);
            chainView.rows[i]->setLevel (levelFraction (f.level), levelFraction (f.peak));
        }

        if (timerTicks % 15 == 0 && addPopover == nullptr)
        {
            bool dragging = false;
            for (auto* r : chainView.rows)
                dragging = dragging || r->isLifted();
            if (! dragging)
                rebuildChain(); // Plugin-Latenzen können sich ändern (z.B. Modus im Plugin umgestellt)
            updateStatus();
            updateMonitor();
        }

        if (timerTicks % (30 * 30) == 0) // alle 30 Sekunden automatisch sichern
            saveSession();

        if (timerTicks % (30 * 60 * 60 * 6) == 0) // alle 6 Stunden nach Updates schauen
            updater.checkForUpdates();

        // Sprache in der gemeinsamen Faderhaus-Datei geändert (z. B. in Audio Splitter): nachziehen
        if (timerTicks % 45 == 0 && lang::sharedSettingsChanged())
        {
            const auto before = lang::isGerman();
            lang::setMode (lang::loadSharedMode (lang::modeToString (lang::getMode())));
            if (lang::isGerman() != before)
                languageChanged();
        }
    }

    pollWindowButtons();
}

//==============================================================================
Array<RowInfo> MainComponent::collectRows() const
{
    Array<RowInfo> result;

    if (isDemo())
    {
        const auto faderhaus = String ("VST3") + dot + "Faderhaus";
        auto add = [&result, &faderhaus] (const char* name, RowInfo::State s)
        {
            RowInfo r;
            r.name = name;
            r.sub = faderhaus;
            r.state = s;
            result.add (r);
        };
        using S = RowInfo::State;
        if (demoScenario == "empty")
            return result;
        if (demoScenario == "monitor")
        {
            add ("Vocal Denoise", S::ok); add ("Noise Gate", S::ok); add ("Vocal Compressor", S::ok);
            add ("FH EQ", S::bypassed); add ("Vocal Limiter", S::ok);
        }
        else if (demoScenario == "missing" || demoScenario == "failed")
        {
            add ("Vocal Denoise", demoScenario == "missing" ? S::missing : S::failed);
            add ("Noise Gate", S::ok); add ("Vocal Compressor", S::ok);
        }
        else if (demoScenario == "add")
        {
            add ("Vocal Denoise", S::ok); add ("Noise Gate", S::ok); add ("Vocal Compressor", S::ok);
        }
        else
        {
            add ("Vocal Denoise", S::ok); add ("Noise Gate", S::ok); add ("Vocal Compressor", S::ok);
            add ("Vocal Limiter", S::ok); add ("FH EQ", S::bypassed);
        }
        return result;
    }

    auto* dev = engine.getMainDevice().getCurrentAudioDevice();

    for (int i = 0; i < engine.getNumSlots(); ++i)
    {
        auto* slot = engine.getSlot (i);
        RowInfo r;
        r.name = slot->plugin != nullptr ? slot->plugin->getName() : slot->description.name;

        const auto* product = findProduct (slot->description.name, slot->description.manufacturerName);
        r.sub = formatName (slot->description) + dot
              + (product != nullptr ? String ("Faderhaus")
                                    : (slot->description.manufacturerName.isNotEmpty() ? slot->description.manufacturerName
                                                                                       : L ("unbekannt", "unknown")));

        // Eigene Latenz des Plugins (z.B. Lookahead, Linear Phase) anzeigen
        if (dev != nullptr && slot->plugin != nullptr)
        {
            const auto ms = slot->plugin->getLatencySamples() * 1000.0 / jmax (1.0, dev->getCurrentSampleRate());
            if (ms >= 0.5)
                r.sub << dot << L ("Latenz ", "Latency ") << (ms < 10.0 ? decimal (ms, 1) : String (roundToInt (ms))) << " ms";
        }

        r.state = slot->plugin == nullptr ? (slot->fileMissing ? RowInfo::State::missing : RowInfo::State::failed)
                : slot->bypassed.load() ? RowInfo::State::bypassed : RowInfo::State::ok;
        r.tooltip = slot->plugin == nullptr && slot->loadError.isNotEmpty() ? slot->loadError
                                                                            : slot->description.fileOrIdentifier;
        result.add (r);
    }
    return result;
}

void MainComponent::rebuildChain()
{
    const auto infos = collectRows();
    const int n = infos.size();
    auto& rows = chainView.rows;

    while (rows.size() > n)
        rows.removeLast();

    while (rows.size() < n)
    {
        auto* row = rows.add (new ChainRow());
        chainView.addAndMakeVisible (row);
        row->onGripDown = [this, row] (const MouseEvent& e) { if (! isDemo()) chainView.startDrag (*row, e); };
        row->onGripDrag = [this, row] (const MouseEvent& e) { chainView.continueDrag (*row, e); };
        row->onGripUp   = [this, row] (const MouseEvent& e) { chainView.endDrag (*row, e); };
    }

    const bool install = faderhausAvailable();

    for (int i = 0; i < n; ++i)
    {
        auto* row = rows[i];
        row->setInfo (i, n, infos.getReference (i), install);

        row->onOpen          = [this, i] { openPluginWindow (i); };
        row->onActiveChanged = [this, i] (bool active) { if (! isDemo()) engine.setBypassed (i, ! active); };
        row->onUp            = [this, i] { moveSlot (i, i - 1); };
        row->onDown          = [this, i] { moveSlot (i, i + 1); };
        row->onRemove        = [this, i] { if (! isDemo()) engine.removePlugin (i); };
        row->onInstall       = [] { Faderhaus::openProducts(); };
        row->onScan          = [this] { startPluginScan(); };
        row->onReload        = [this, i]
        {
            if (isDemo())
                return;
            if (const auto error = engine.reloadSlot (i); error.isNotEmpty())
                showProblems (L ("Plugin konnte nicht geladen werden", "Plugin could not be loaded"), { error });
        };
    }

    chainView.empty = n == 0;
    const bool known = hasKnownPlugins();
    chainView.emptyPrimary.setButtonText (known ? L ("Plugin hinzufügen", "Add plugin") : L ("Ordner scannen", "Scan folders"));
    ds::makePrimary (chainView.emptyPrimary);
    fh::setIcon (chainView.emptyPrimary, known ? ds::Icon::plus : ds::Icon::refresh);
    chainView.emptySecondary.setButtonText (known ? L ("Ordner scannen", "Scan folders")
                                                  : (faderhausAvailable() ? L ("Aus Faderhaus übernehmen", "Take from Faderhaus") : String()));
    if (known)
        fh::setIcon (chainView.emptySecondary, ds::Icon::refresh);
    else
        fh::clearIcon (chainView.emptySecondary);

    updateInputInfo();
    layoutChain();

    if (isPositiveAndBelow (focusRowAfterRebuild, rows.size()))
        rows[focusRowAfterRebuild]->grabKeyboardFocus();
    focusRowAfterRebuild = -1;
}

void MainComponent::moveSlot (int from, int to)
{
    if (isDemo() || ! isPositiveAndBelow (to, engine.getNumSlots()))
        return;
    focusRowAfterRebuild = to;
    engine.movePlugin (from, to);
}

bool MainComponent::faderhausAvailable() const
{
    return isDemo() || Faderhaus::isInstalled();
}

bool MainComponent::hasKnownPlugins() const
{
    if (isDemo())
        return demoScenario != "empty";
    for (auto& t : engine.getKnownPlugins().getTypes())
        if (! t.isInstrument)
            return true;
    return false;
}

void MainComponent::updateInputInfo()
{
    if (isDemo())
    {
        chainView.inputName = L ("Mikrofon", "Microphone");
        chainView.inputSub = "Focusrite USB" + dot + L ("Eingang 1", "Input 1");
        chainView.repaint();
        return;
    }

    chainView.inputName = L ("Mikrofon", "Microphone");
    auto& dm = engine.getMainDevice();
    if (dm.getCurrentAudioDevice() == nullptr)
        chainView.inputSub = L ("kein Eingang aktiv", "no input active");
    else
    {
        const auto setup = dm.getAudioDeviceSetup();
        String channel;
        const int first = setup.inputChannels.findNextSetBit (0);
        const int count = setup.inputChannels.countNumberOfSetBits();
        if (first >= 0)
            channel = engine.isMonoInput() || count < 2 ? L ("Eingang ", "Input ") + String (first + 1)
                                                        : L ("Eingang ", "Input ") + String (first + 1) + "+" + String (setup.inputChannels.findNextSetBit (first + 1) + 1);
        // "Line (AG06/AG03)" -> "Line · AG06/AG03 · Eingang 1"
        auto device = shortDeviceName (setup.inputDeviceName);
        const auto open = setup.inputDeviceName.indexOfChar ('('), close = setup.inputDeviceName.lastIndexOfChar (')');
        if (open > 0 && close > open)
            if (const auto inner = setup.inputDeviceName.substring (open + 1, close).trim(); inner.isNotEmpty() && ! inner.containsOnly ("0123456789"))
                device << dot << inner;
        chainView.inputSub = device + (channel.isNotEmpty() ? dot + channel : String());
    }
    chainView.repaint();
}

void MainComponent::layoutChain()
{
    const int w = chainViewport.getMaximumVisibleWidth();
    const int pos = chainViewport.getViewPositionY();
    chainView.layout (w, chainViewport.getHeight());
    // Scrollbalken kann auftauchen/verschwinden -> Breite neu
    if (chainViewport.getMaximumVisibleWidth() != w)
        chainView.layout (chainViewport.getMaximumVisibleWidth(), chainViewport.getHeight());
    chainViewport.setViewPosition (0, pos);
}

//==============================================================================
void MainComponent::showAddPlugin()
{
    if (addPopover != nullptr)
    {
        closeAddPlugin();
        return;
    }

    Array<AddPluginPopover::Entry> entries;
    int totalFound = 0;

    if (isDemo())
    {
        for (auto* name : { "FH Reverb", "FH Chorus", "FH Delay", "FH Pitch Shifter", "Vocal Denoise" })
        {
            AddPluginPopover::Entry e;
            e.name = name; e.format = "VST3"; e.group = 0;
            if (auto* p = findProduct (name, "Faderhaus")) { e.glyph = p->glyph; e.colour = Colour (p->colour); }
            entries.add (e);
        }
        totalFound = 212;
    }
    else
    {
        auto types = engine.getKnownPlugins().getTypes();
        for (auto& d : types)
        {
            if (d.isInstrument)
                continue;
            ++totalFound;
            AddPluginPopover::Entry e;
            e.desc = d;
            e.name = d.name;
            e.format = formatName (d);
            if (auto* p = findProduct (d.name, d.manufacturerName))
            {
                e.group = 0;
                e.glyph = p->glyph;
                e.colour = Colour (p->colour);
            }
            else
                e.group = d.pluginFormatName == "VST" ? 2 : 1;
            entries.add (e);
        }
        std::sort (entries.begin(), entries.end(), [] (const auto& a, const auto& b)
        {
            if (a.group != b.group) return a.group < b.group;
            return a.name.compareNatural (b.name) < 0;
        });
    }

    struct Catcher : public Component
    {
        std::function<void()> onClick;
        void mouseDown (const MouseEvent&) override { if (onClick) onClick(); }
    };
    auto catcher = std::make_unique<Catcher>();
    const SafePointer<MainComponent> self (this);
    catcher->onClick = [self] { MessageManager::callAsync ([self] { if (self != nullptr) self->closeAddPlugin(); }); };
    catcher->setBounds (getLocalBounds());
    addAndMakeVisible (*catcher);
    popoverCatcher = std::move (catcher);

    addPopover = std::make_unique<AddPluginPopover>();
    addPopover->setBounds (0, 0, 318, 400);
    addPopover->onClose = [self] { MessageManager::callAsync ([self] { if (self != nullptr) self->closeAddPlugin(); }); };
    addPopover->onScan = [this] { closeAddPlugin(); startPluginScan(); };
    addPopover->onChoose = [self] (const PluginDescription& desc)
    {
        if (self == nullptr || self->isDemo())
            return;
        MessageManager::callAsync ([sp = self, desc]
        {
            if (sp == nullptr)
                return;
            sp->closeAddPlugin();
            String error;
            if (sp->engine.addPlugin (desc, error))
                sp->openPluginWindow (sp->engine.getNumSlots() - 1);
            else
                sp->showProblems (L ("Plugin konnte nicht geladen werden", "Plugin could not be loaded"), { desc.name + ": " + error });
        });
    };
    addPopover->setEntries (entries, totalFound);
    addAndMakeVisible (*addPopover);

    // Über der "+"-Zeile, unten 30 über dem Rand der Karte (wie im Entwurf)
    const int bottom = panelArea.getBottom() - 30;
    const int h = addPopover->preferredHeight (bottom - (panelArea.getY() + 8));
    const int pad = AddPluginPopover::shadowPad;
    addPopover->setBounds (panelArea.getX() + 30 - pad, bottom - h - pad / 2, 318 + 2 * pad, h + pad / 2 + pad + 8);
    chainView.addRow.forcedHover = true;
    chainView.addRow.repaint();
    addPopover->grabSearchFocus();

    if (isDemo())
    {
        addPopover->filterEnabled = false;
        addPopover->setSearchText ("re");
    }
}

void MainComponent::closeAddPlugin()
{
    if (addPopover == nullptr)
        return;
    addPopover.reset();
    popoverCatcher.reset();
    chainView.addRow.forcedHover = false;
    chainView.addRow.repaint();
}

//==============================================================================
void MainComponent::openPluginWindow (int slotIndex)
{
    if (isDemo())
        return;

    auto* plugin = engine.getPlugin (slotIndex);

    if (plugin == nullptr)
        return;   // fehlende Plugins zeigen ihre Lösung direkt in der Zeile

    if (auto it = pluginWindows.find (plugin); it != pluginWindows.end())
    {
        it->second->setMinimised (false);
        it->second->toFront (true);
        return;
    }

    auto window = std::make_unique<PluginWindow> (*plugin, [sp = SafePointer<MainComponent> (this), plugin]
    {
        MessageManager::callAsync ([sp, plugin]
        {
            if (sp != nullptr)
                sp->pluginWindows.erase (plugin);
        });
    });

    window->setAlwaysOnTop (props.getBoolValue ("alwaysOnTop", false));

    if (auto* top = getTopLevelComponent())
    {
        const int offset = 26 * (int) pluginWindows.size();
        window->setTopLeftPosition (top->getRight() + 8 + offset, top->getY() + offset);

        if (auto* display = Desktop::getInstance().getDisplays().getDisplayForRect (top->getScreenBounds()))
            window->setBounds (window->getBounds().constrainedWithin (display->userBounds.toNearestInt()));
    }

    pluginWindows[plugin] = std::move (window);
}

void MainComponent::openSettings (SettingsComponent::Section section, bool startScan)
{
    closeAddPlugin();

    if (settingsView == nullptr)
    {
        settingsView = std::make_unique<SettingsComponent> (engine, props, updater, deadMansPedalFile, demoScenario);
        settingsView->onAlwaysOnTopChanged = [this] (bool b) { applyAlwaysOnTop (b); };
        settingsView->onLanguageChanged = [sp = SafePointer<MainComponent> (this)] { if (sp != nullptr) sp->languageChanged(); };
        settingsView->onUpdateStarted = [this] { updateStartedByUser = true; };
        settingsView->onBack = [sp = SafePointer<MainComponent> (this)]
        {
            MessageManager::callAsync ([sp] { if (sp != nullptr) sp->closeSettings(); });
        };
        addAndMakeVisible (*settingsView);
        settingsView->setBounds (getLocalBounds());
    }

    settingsView->showSection (section);
    settingsView->grabKeyboardFocus();

    if (startScan)
        MessageManager::callAsync ([safe = SafePointer<SettingsComponent> (settingsView.get())]
        {
            if (safe != nullptr)
                safe->startPluginScan();
        });
}

void MainComponent::closeSettings()
{
    settingsView.reset();
    repaint();
}

void MainComponent::openSettingsForSnapshot (SettingsComponent::Section section)
{
    openSettings (section);
}

void MainComponent::applyAlwaysOnTop (bool shouldBeOnTop)
{
    if (auto* top = getTopLevelComponent())
        top->setAlwaysOnTop (shouldBeOnTop);

    for (auto& [proc, window] : pluginWindows)
        window->setAlwaysOnTop (shouldBeOnTop);
}

//==============================================================================
MainComponent::WindowPart MainComponent::windowPartAt (Point<int> p) const
{
    if (lang::isLinux)
        return WindowPart::none;   // Titelleiste kommt von der Desktop-Umgebung

    // Nur Rechtecke vergleichen (kein contains/hitTest: das fragt Windows und käme hierher zurück)
    const auto buttons = getLocalBounds().removeFromTop (AM::winBtnH).removeFromRight (2 * AM::winBtnW);
    if (buttons.contains (p))
        return p.x < buttons.getX() + AM::winBtnW ? WindowPart::minimise : WindowPart::close;

    if (p.y >= AM::titleH)
        return WindowPart::none;

    if (settingsView != nullptr)
        return settingsView->isTitleBarControlAt (p - settingsView->getPosition()) ? WindowPart::none : WindowPart::caption;

    for (auto* c : std::initializer_list<const Component*> { &presetField, &saveButton, &settingsButton })
        if (c->isVisible() && c->getBounds().contains (p))
            return WindowPart::none;

    if (addPopover != nullptr && addPopover->getBounds().contains (p))
        return WindowPart::none;

    return WindowPart::caption;
}

void MainComponent::pollWindowButtons()
{
    int hover = -1;
    bool down = false;
    if (isShowing())
    {
        const auto p = getMouseXYRelative();
        const auto part = windowPartAt (p);
        hover = part == WindowPart::minimise ? 0 : part == WindowPart::close ? 1 : -1;
        down = hover >= 0 && ModifierKeys::currentModifiers.isLeftButtonDown();
    }

    if (hover != hoveredWindowButton || down != windowButtonDown)
    {
        hoveredWindowButton = hover;
        windowButtonDown = down;
        repaint (getLocalBounds().removeFromTop (AM::winBtnH).removeFromRight (2 * AM::winBtnW));
    }
}

//==============================================================================
void MainComponent::updateStatus()
{
    if (isDemo())
    {
        status = {};
        if (demoScenario == "add")
            status.parts.add (L ("Kein Audiogerät aktiv", "No audio device active"));
        else
        {
            status.ok = true;
            status.parts = { "WASAPI Low Latency", decimal (44.1, 1) + " kHz", "441 Samples", L ("Latenz ≈ 20 ms", "Latency ≈ 20 ms") };
        }
        statusWarning = demoScenario == "missing" ? L ("Ausgang geteilt statt exklusiv", "Output shared, not exclusive") : String();
    }
    else
    {
        status = engine.getStatus();

        // Doppelte Stimme im Stream möglich (hörbares Gerät oder geteilt) oder gar kein Ausgang: rechts in der Statuszeile
        const auto mic = engine.getMicOutputName();
        statusWarning = mic.isEmpty() ? L ("Kein Ausgang für andere Programme", "No output for other programs")
                      : ! AudioEngine::looksLikeVirtualCable (mic) ? L ("Doppelte Stimme im Stream möglich", "Your voice may be doubled in streams")
                      : engine.getDoubleVoiceWarning().isNotEmpty() ? L ("Ausgang geteilt statt exklusiv", "Output shared, not exclusive")
                                                                    : String();
    }

    const bool error = ! status.ok && ! status.starting;
    statusButton.setVisible (error);
    warningLink.setVisible (! error && statusWarning.isNotEmpty());

    String tip = status.tooltip;
    if (! isDemo())
    {
        auto* mainDev = engine.getMainDevice().getCurrentAudioDevice();
        const auto mic = engine.getMicOutputName(), mon = engine.getMonitorOutputDisplayName();
        tip << (tip.isNotEmpty() ? "\n" : "")
            << L ("Eingang: ", "Input: ") << (mainDev != nullptr ? engine.getMainDevice().getAudioDeviceSetup().inputDeviceName : String ("-")) << "\n"
            << L ("Für andere Programme: ", "For other programs: ") << (mic.isNotEmpty() ? mic : L ("aus", "off"))
            << (mic.isEmpty() ? String() : engine.isMicOutputExclusive() ? L (" (exklusiv)", " (exclusive)") : L (" (geteilt)", " (shared)")) << "\n"
            << L ("Abhören über: ", "Monitor via: ") << (mon.isNotEmpty() ? mon : L ("aus", "off"));
        if (const auto w = engine.getDoubleVoiceWarning(); w.isNotEmpty())
            tip << "\n\n" << w;
    }
    statusButton.setTooltip (tip);
    warningLink.setTooltip (tip);

    // Update: Knopf rechts in der Statuszeile (nur wenn dort Platz ist)
    using State = UpdateChecker::State;
    const auto state = updater.getState();
    const auto version = updater.getRelease().version;
    const bool showUpdate = ! statusButton.isVisible() && ! warningLink.isVisible() && ! isDemo()
                         && (state == State::available || state == State::downloading || state == State::installing);
    updateButton.setVisible (showUpdate);
    if (showUpdate)
    {
        if (state == State::available)
        {
            fh::setProgress (updateButton, -1.0f);
            updateButton.setButtonText (L ("Update auf {0}", "Update to {0}").replace ("{0}", version));
        }
        else
        {
            fh::setProgress (updateButton, state == State::installing ? 1.0f : updater.getProgress());
            updateButton.setButtonText (state == State::installing ? L ("Installiere …", "Installing …")
                                                                   : L ("Lade {0} … ", "Downloading {0} … ").replace ("{0}", version)
                                                                         + String (roundToInt (updater.getProgress() * 100.0f)) + " %");
        }
    }

    resized();
    repaint (statusArea);
}

String MainComponent::monitorOutputName() const
{
    if (isDemo())
        return "Focusrite USB" + dot + L ("Kopfhörer", "Headphones");

    const auto full = engine.getMonitorOutputDisplayName();
    const auto shortName = shortDeviceName (full);
    const auto open = full.indexOfChar ('(');
    if (open > 0 && full.endsWithChar (')'))
    {
        const auto inner = full.substring (open + 1, full.lastIndexOfChar (')')).trim();
        if (inner.isNotEmpty() && ! inner.containsOnly ("0123456789"))
            return inner + dot + shortName;
    }
    return shortName;
}

void MainComponent::updateMonitor()
{
    const bool can = isDemo() || engine.canMonitor();
    const bool on = isDemo() ? demoScenario == "monitor" : (can && engine.isMonitoring());

    // Knopf und Hinweis in der Kette wechseln immer gemeinsam (beides hängt nur an 'on')
    const bool changed = monitorButton.getToggleState() != on;
    monitorButton.setToggleState (on, dontSendNotification);
    monitorButton.setButtonText (on ? L ("Abhören an", "Monitor on") : L ("Abhören aus", "Monitor off"));
    monitorButton.setTooltip (can ? (on ? L ("Abhören ausschalten", "Turn monitoring off")
                                        : L ("Abhören einschalten – du hörst dich selbst", "Turn monitoring on – you hear yourself"))
                                  : L ("Zum Abhören einen Ausgang einrichten (Einstellungen → Audio)",
                                       "Set up an output to monitor (Settings → Audio)"));
    const auto output = monitorOutputName();
    const bool hintChanged = chainView.monitorHint != on || chainView.monitorOutput != output;
    chainView.monitorHint = on;
    chainView.monitorOutput = output;

    if (changed || hintChanged)
    {
        layoutChain();
        chainView.repaint();
    }
}

//==============================================================================
void MainComponent::refreshPresetField()
{
    const auto names = presets.getPresetNames();
    presetField.clear();
    for (int i = 0; i < names.size(); ++i)
        presetField.addItem (i + 1, names[i]);
    if (! names.isEmpty())
        presetField.addSeparator();
    presetField.addItem (1001, L ("Neue leere Kette", "New empty chain"));
    presetField.addItem (1002, L ("Preset laden …", "Load preset …"));
    presetField.addItem (1003, L ("Preset-Ordner öffnen", "Open preset folder"));

    if (isDemo())
    {
        if (demoScenario == "monitor")   presetField.setDisplay (L ("Discord Stimme", "Discord voice"), L ("gespeichert", "saved"));
        else if (demoScenario == "missing") presetField.setDisplay ("Stream", L ("gespeichert", "saved"));
        else                              presetField.setDisplay (L ("Kein Preset", "No preset"), L ("ungespeicherte Kette", "unsaved chain"));
        return;
    }

    const auto index = names.indexOf (currentPreset);
    presetField.setSelectedId (index >= 0 ? index + 1 : 0);
    if (index >= 0)
        presetField.setDisplay (currentPreset, L ("gespeichert", "saved"));
    else
        presetField.setDisplay (L ("Kein Preset", "No preset"), L ("ungespeicherte Kette", "unsaved chain"));
}

void MainComponent::loadPreset (const String& name)
{
    auto xml = presets.load (name);

    if (xml == nullptr)
    {
        showProblems ("Preset", { L ("Das Preset konnte nicht gelesen werden.", "The preset could not be read.") });
        refreshPresetField();
        return;
    }

    props.setValue ("loadingChain", true);
    props.saveIfNeeded();

    engine.loadChainXml (*xml);   // fehlende Plugins zeigt die Kette selbst

    props.setValue ("loadingChain", false);
    currentPreset = name;
    saveSession();
    refreshPresetField();
}

void MainComponent::importPreset()
{
    if (isDemo())
        return;
    chooser = std::make_unique<FileChooser> (L ("Preset laden", "Load preset"), presets.getFolder(), "*.vchain;*.xml");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                          [sp = SafePointer<MainComponent> (this)] (const FileChooser& fc)
                          {
                              if (sp == nullptr || ! fc.getResult().existsAsFile())
                                  return;
                              const auto file = fc.getResult();
                              auto xml = XmlDocument::parse (file);
                              if (xml == nullptr || ! xml->hasTagName ("VOCALCHAIN"))
                              {
                                  sp->showProblems ("Preset", { L ("Das Preset konnte nicht gelesen werden.", "The preset could not be read.") });
                                  return;
                              }
                              // In den Preset-Ordner übernehmen (falls von woanders), dann laden
                              const auto name = file.getFileNameWithoutExtension();
                              if (! file.isAChildOf (sp->presets.getFolder()))
                                  sp->presets.save (name, *xml);
                              sp->loadPreset (name);
                          });
}

void MainComponent::showSaveMenu()
{
    if (isDemo())
        return;

    const bool hasCurrent = currentPreset.isNotEmpty();
    const auto names = presets.getPresetNames();

    PopupMenu overwrite;
    for (int i = 0; i < names.size(); ++i)
        overwrite.addItem (100 + i, names[i]);

    PopupMenu menu;
    fh::addMenuItem (menu, 1, hasCurrent ? L ("Speichern  („{0}“)", "Save  (“{0}”)").replace ("{0}", currentPreset) : L ("Speichern", "Save"),
                     ds::Icon::save);
    fh::addMenuItem (menu, 2, L ("Speichern unter …", "Save as …"), ds::Icon::plus);
    menu.addSubMenu (L ("Überschreiben", "Overwrite"), overwrite, ! names.isEmpty());
    menu.addSeparator();
    fh::addMenuItem (menu, 3, L ("Löschen", "Delete"), ds::Icon::trash, hasCurrent, false, {}, true);

    fh::showMenu (menu, &saveButton, [sp = SafePointer<MainComponent> (this), names] (int result)
    {
        if (sp == nullptr)
            return;

        if (result == 1)      sp->savePreset (sp->currentPreset);
        else if (result == 2) sp->savePresetAs();
        else if (result == 3) sp->deleteCurrentPreset();
        else if (result >= 100 && result - 100 < names.size()) sp->overwritePreset (names[result - 100]);
    });
}

void MainComponent::overwritePreset (const String& name)
{
    AlertWindow::showAsync (askOkCancel (MessageBoxIconType::QuestionIcon, L ("Überschreiben?", "Overwrite?"),
                                         L ("„{0}“ mit der aktuellen Kette überschreiben?", "Overwrite “{0}” with the current chain?").replace ("{0}", name),
                                         L ("Überschreiben", "Overwrite"), this),
                            [sp = SafePointer<MainComponent> (this), name] (int r)
                            {
                                if (sp != nullptr && r == 1)
                                    sp->savePreset (name);
                            });
}

void MainComponent::newEmptyChain()
{
    if (isDemo())
        return;
    engine.clearChain();
    currentPreset = {};
    saveSession();
    refreshPresetField();
}

void MainComponent::savePresetAs()
{
    nameDialog = std::make_unique<AlertWindow> (L ("Preset speichern", "Save preset"), L ("Name für das Preset:", "Name for the preset:"),
                                                MessageBoxIconType::NoIcon, this);
    nameDialog->addTextEditor ("name", currentPreset.isNotEmpty() ? currentPreset : L ("Meine Vocal Chain", "My Vocal Chain"));
    nameDialog->addButton (L ("Speichern", "Save"), 1, KeyPress (KeyPress::returnKey));
    nameDialog->addButton (L ("Abbrechen", "Cancel"), 0, KeyPress (KeyPress::escapeKey));

    if (auto* editor = nameDialog->getTextEditor ("name"))
        editor->selectAll();

    nameDialog->enterModalState (true, ModalCallbackFunction::create ([sp = SafePointer<MainComponent> (this)] (int result)
    {
        if (sp == nullptr || sp->nameDialog == nullptr)
            return;

        const auto name = sp->nameDialog->getTextEditorContents ("name").trim();
        sp->nameDialog->setVisible (false);

        if (result != 1 || name.isEmpty())
            return;

        if (sp->presets.exists (name) && name != sp->currentPreset)
        {
            sp->overwritePreset (name);
            return;
        }

        sp->savePreset (name);
    }), false);
}

void MainComponent::savePreset (const String& name)
{
    if (name.isEmpty())
    {
        savePresetAs();
        return;
    }

    auto xml = engine.createChainXml();

    if (xml == nullptr || ! presets.save (name, *xml))
    {
        showProblems (L ("Speichern fehlgeschlagen", "Saving failed"), { presets.getFile (name).getFullPathName() });
        return;
    }

    currentPreset = presets.getFile (name).getFileNameWithoutExtension();
    saveSession();
    refreshPresetField();
}

void MainComponent::deleteCurrentPreset()
{
    if (currentPreset.isEmpty())
        return;

    AlertWindow::showAsync (askOkCancel (MessageBoxIconType::WarningIcon, L ("Preset löschen", "Delete preset"),
                                         L ("„{0}“ wirklich löschen? Die aktuelle Kette bleibt geladen.",
                                            "Really delete “{0}”? The current chain stays loaded.").replace ("{0}", currentPreset),
                                         L ("Löschen", "Delete"), this),
                            [sp = SafePointer<MainComponent> (this)] (int r)
                            {
                                if (sp == nullptr || r != 1)
                                    return;

                                sp->presets.remove (sp->currentPreset);
                                sp->currentPreset = {};
                                sp->saveSession();
                                sp->refreshPresetField();
                            });
}

void MainComponent::showProblems (const String& title, const StringArray& problems)
{
    AlertWindow::showAsync (MessageBoxOptions::makeOptionsOk (MessageBoxIconType::WarningIcon, title,
                                                              problems.joinIntoString ("\n"), "OK", this),
                            [] (int) {});
}

//==============================================================================
void MainComponent::setDemo (const String& scenario)
{
    demoScenario = scenario.isNotEmpty() ? scenario : String ("chain");
    stopTimer();
    applyTexts();
    refreshPresetField();
    rebuildChain();
    updateStatus();
    updateMonitor();

    // Pegel wie im Entwurf
    if (demoScenario == "monitor")  meter.setDemo (-9.0f, -11.5f, -5.5f, -8.5f);
    else if (demoScenario == "add") meter.setDemo (-100.0f, -100.0f, -44.5f, -45.5f);
    else                            meter.setDemo (-10.0f, -12.5f, -6.5f, -9.5f);

    const bool silent = demoScenario == "add";
    chainView.inputLevel = silent ? 0.02f : 0.62f;
    const float levels[][2] = { { 0.58f, 0.66f }, { 0.55f, 0.64f }, { 0.62f, 0.72f }, { 0.64f, 0.72f }, { 0.64f, 0.72f } };
    for (int i = 0; i < chainView.rows.size(); ++i)
        chainView.rows[i]->setLevel (silent ? 0.02f : levels[i % 5][0], silent ? 0.0f : levels[i % 5][1]);

    if (demoScenario == "chain")
    {
        chainView.rows[2]->setForcedHover (true);
        chainView.showDemoDrag (3, 3);
    }

    if (demoScenario == "add")
        showAddPlugin();
}

//==============================================================================
void MainComponent::mouseDown (const MouseEvent&)
{
    closeAddPlugin();
}

void MainComponent::paint (Graphics& g)
{
    const auto& t = T();
    g.fillAll (t.contentBg);

    // Titelleiste: App-Icon 28, Karte mit der Kette
    fh::paint::appIcon (g, Rectangle<float> (14.0f, 12.0f, (float) AM::appIconTitle, (float) AM::appIconTitle), fh::paint::App::vocalChain);
    fh::paint::card (g, panelArea.toFloat());

    // Ausgang: Label und Wert
    g.setColour (t.textLabel);
    g.setFont (Font (fh::sans (AM::rowTitle, ds::Weight::semiBold)));
    g.drawText (L ("Ausgang", "Output"), outLabelArea, Justification::centred, true);
    g.setColour (t.textTitle);
    g.setFont (Font (fh::sans (AM::dbText, ds::Weight::bold, true)));
    g.drawText (formatDb (fader.getValue()), outValueArea, Justification::centred, true);

    // Statuszeile: Punkt + Treiber · Rate · Puffer · Latenz; Fehler ersetzen die Zeile, Warnungen stehen rechts
    {
        const bool error = ! status.ok && ! status.starting;
        auto r = statusArea.toFloat().withTrimmedLeft (14.0f).withTrimmedRight (14.0f);
        if (statusButton.isVisible()) r.setRight ((float) statusButton.getX() - 10.0f);
        if (updateButton.isVisible()) r.setRight ((float) updateButton.getX() - 10.0f);

        if (statusWarning.isNotEmpty() && ! error)
        {
            const auto f = fh::sans (12.0f);
            const float ww = jmin (r.getWidth() * 0.55f, fh::textWidth (f, statusWarning) + 1.0f);
            const float right = warningLink.isVisible() ? (float) warningLink.getX() - 8.0f : r.getRight();
            const auto wr = Rectangle<float> (right - ww, r.getY(), ww, r.getHeight());
            g.setColour (t.textBody);
            g.setFont (Font (f));
            g.drawText (statusWarning, wr, Justification::centredLeft, true);
            fh::paint::statusDot (g, { wr.getX() - 11.0f, wr.getCentreY() }, t.statusUpd);
            r.setRight (wr.getX() - 24.0f);
        }

        if (status.starting)
        {
            fh::paint::spinner (g, { r.getX() + 4.0f, r.getCentreY() }, 12.0f, t.textLabel);
            g.setColour (t.textLabel);
            g.setFont (Font (fh::sans (13.0f)));
            g.drawText (status.parts.joinIntoString (dot), r.withTrimmedLeft (16.0f), Justification::centredLeft, true);
        }
        else
            draw::statusLine (g, r, error ? t.statusErr : t.statusOk, status.parts, error ? t.dangerInk : t.textLabel);
    }
}

void MainComponent::paintOverChildren (Graphics& g)
{
    // Fensterknöpfe (eigene Titelleiste) - auch über den Einstellungen
    if (! lang::isLinux)
        fh::paint::windowButtons (g, getLocalBounds(), hoveredWindowButton, windowButtonDown);
}

void MainComponent::resized()
{
    auto r = getLocalBounds();

    if (settingsView != nullptr)
        settingsView->setBounds (r);

    // Titelleiste 52: App-Icon 28 · Preset-Auswahl (füllt) · Speichern · Einstellungen · Fensterknöpfe
    {
        auto head = r.removeFromTop (AM::titleH).withTrimmedLeft (50).withTrimmedRight (lang::isLinux ? 14 : 2 * AM::winBtnW + 20).withTrimmedTop (10).withTrimmedBottom (10);
        settingsButton.setBounds (head.removeFromRight (M::iconBtn).withSizeKeepingCentre (M::iconBtn, M::iconBtn));
        head.removeFromRight (8);
        saveButton.setBounds (head.removeFromRight (M::iconBtn).withSizeKeepingCentre (M::iconBtn, M::iconBtn));
        head.removeFromRight (8);
        presetField.setBounds (head);
    }

    // Statuszeile 36 unten
    statusArea = r.removeFromBottom (AM::statusBarH);
    {
        auto s = statusArea.withTrimmedRight (14);
        if (statusButton.isVisible())
        {
            const int w = fh::idealButtonWidth (statusButton);
            statusButton.setBounds (s.removeFromRight (w).withSizeKeepingCentre (w, M::ctlSmallH).translated (0, -2));
        }
        if (updateButton.isVisible())
        {
            const int w = jmax (fh::idealButtonWidth (updateButton), 120);
            updateButton.setBounds (s.removeFromRight (w).withSizeKeepingCentre (w, M::ctlSmallH));
        }
        if (warningLink.isVisible())
        {
            const int w = fh::idealButtonWidth (warningLink);
            warningLink.setBounds (s.removeFromRight (w).withSizeKeepingCentre (w, 24));
        }
    }

    // Ausgang rechts (112): Label, Wert, Fader + Display + Skala, Abhören
    {
        auto col = r.removeFromRight (AM::outColW + 14).withTrimmedRight (14);
        r.removeFromRight (AM::outGap);
        outLabelArea = col.removeFromTop (20);
        col.removeFromTop (2);
        outValueArea = col.removeFromTop (26);
        col.removeFromTop (11);
        monitorButton.setBounds (col.removeFromBottom (AM::monitorBtnH));
        col.removeFromBottom (12);

        const auto meterArea = Rectangle<int> (col.getX() + 46, col.getY(), AM::meterW, col.getHeight());
        meter.setBounds (meterArea);
        fader.setBounds (col.getX() + 24 - AM::faderThumbW / 2 - 4, meterArea.getY() - 12, AM::faderThumbW + 8, meterArea.getHeight() + 24);
        const auto bars = meter.barsArea();
        fader.setScale (bars.getY() + 12.0f, bars.getBottom() + 12.0f);
        meterScale.setBounds (meterArea.getRight() + 4, meterArea.getY() - 10, col.getRight() - 12 - meterArea.getRight() - 4, meterArea.getHeight() + 20);
    }

    // Kette in der Karte (links 14, Rand 6)
    panelArea = r.withTrimmedLeft (14);
    chainViewport.setBounds (panelArea.reduced (AM::chainPad));
    layoutChain();

    if (popoverCatcher != nullptr)
        popoverCatcher->setBounds (getLocalBounds());
}
