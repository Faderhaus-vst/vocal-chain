#include "FhLookAndFeel.h"

using namespace juce;

namespace fh
{
namespace
{
    String variantOf (const Component& c) { return c.getProperties()[ds::variantProperty].toString(); }

    paint::State stateOf (bool over, bool down)
    {
        return down ? paint::State::pressed : over ? paint::State::hover : paint::State::normal;
    }

    /** Sichtbare Fläche eines Knopfs: volle Breite, Höhe 32 bzw. 28, senkrecht zentriert. Radius = Höhe / 2. */
    Rectangle<float> faceOf (const Button& b)
    {
        auto r = b.getLocalBounds().toFloat();
        return r.withSizeKeepingCentre (r.getWidth(), jmin (r.getHeight(), (float) buttonHeight (b)));
    }

    void drawButtonContent (Graphics& g, TextButton& b, bool over)
    {
        const auto& t = T();
        const auto v = variantOf (b);
        const bool small = (bool) b.getProperties()[smallProperty];
        const bool isPrimary = v == "primary";
        const bool link = v == "link";
        auto face = faceOf (b);

        if (b.getProperties().contains (progressProperty))
        {
            g.setColour (t.textTitle);
            g.setFont (Font (sans (small ? M::btnSmallText : M::btnText, ds::Weight::semiBold, true)));
            g.drawText (b.getButtonText(), face, Justification::centred, true);
            return;
        }

        Colour ink = isPrimary ? t.onPrimary : v == "negative" ? t.dangerInk : t.textTitle;
        if (b.getProperties().contains (ds::toneProperty) && ! isPrimary)
        {
            switch ((ds::TextRole) (int) b.getProperties()[ds::toneProperty])
            {
                case ds::TextRole::negative: ink = t.dangerInk; break;
                case ds::TextRole::subdued:  ink = t.textLabel; break;
                default: break;
            }
        }

        const auto f = sans (link ? 13.5f : (small ? M::btnSmallText : M::btnText), ds::Weight::semiBold);
        const bool hasIcon = b.getProperties().contains (iconProperty) || b.getProperties().contains (svgIconProperty);
        const float pad = link ? 0.0f : (small ? (float) M::btnSmallPadX : (float) M::btnPadX);
        const float tw = textWidth (f, b.getButtonText());
        const float contentW = tw + (hasIcon ? (float) (M::btnIcon + M::btnGap) : 0.0f);

        auto content = face.reduced (pad, 0.0f);
        float x = link ? content.getX() : jmax (content.getX(), content.getCentreX() - contentW * 0.5f);

        if (hasIcon)
        {
            const auto iconInk = isPrimary ? t.onPrimary.withMultipliedAlpha (0.75f) : t.textLabel;
            const auto ia = Rectangle<float> ((float) M::btnIcon + 2.0f, (float) M::btnIcon + 2.0f).withPosition (x - 1.0f, face.getCentreY() - (float) M::btnIcon * 0.5f - 1.0f);
            if (b.getProperties().contains (svgIconProperty))
                paint::svgIcon (g, b.getProperties()[svgIconProperty].toString().toRawUTF8(), ia, iconInk);
            else
                paint::icon (g, (ds::Icon) (int) b.getProperties()[iconProperty], ia, iconInk);
            x += (float) (M::btnIcon + M::btnGap);
        }

        g.setColour (ink);
        g.setFont (Font (f));
        const auto textArea = Rectangle<float> (x, face.getY(), jmax (0.0f, content.getRight() - x), face.getHeight());
        g.drawText (b.getButtonText(), textArea, Justification::centredLeft, true);

        if (link)
            g.fillRect (x, face.getCentreY() + 9.0f, jmin (tw, textArea.getWidth()), over ? 1.5f : 1.0f);
    }
}

//==============================================================================
FhLookAndFeel::FhLookAndFeel()
{
    applyColours();
    onThemeChanged = [this] { applyColours(); ds::refreshAllWindows(); };
}

void FhLookAndFeel::applyColours()
{
    const auto& t = T();
    setColour (TextEditor::textColourId, t.textTitle);
    setColour (TextEditor::highlightColourId, t.primary.withAlpha (0.22f));
    setColour (TextEditor::highlightedTextColourId, t.textTitle);
    setColour (CaretComponent::caretColourId, t.textTitle);
    setColour (TextEditor::backgroundColourId, Colours::transparentBlack);
    setColour (TextEditor::outlineColourId, Colours::transparentBlack);
    setColour (TextEditor::focusedOutlineColourId, Colours::transparentBlack);
    setColour (PopupMenu::backgroundColourId, t.surface.withAlpha (0.0f));
    setColour (PopupMenu::textColourId, t.textTitle);
    setColour (PopupMenu::headerTextColourId, t.textLabel);
    setColour (PopupMenu::highlightedBackgroundColourId, t.fill);
    setColour (PopupMenu::highlightedTextColourId, t.textTitle);
    setColour (Label::textColourId, t.textBody);
    setColour (ResizableWindow::backgroundColourId, t.contentBg);
    setColour (DocumentWindow::backgroundColourId, t.contentBg);
    setColour (AlertWindow::backgroundColourId, t.surface);
    setColour (AlertWindow::textColourId, t.textBody);
    setColour (AlertWindow::outlineColourId, t.surfaceRing);
    setColour (TooltipWindow::backgroundColourId, t.surface);
    setColour (TooltipWindow::textColourId, t.textTitle);
    setColour (ScrollBar::thumbColourId, t.fillPress);
    setColour (ComboBox::textColourId, t.textTitle);
    setColour (ListBox::backgroundColourId, t.contentBg);
    setColour (ListBox::textColourId, t.textBody);
    setColour (TableHeaderComponent::backgroundColourId, t.cardBg);
    setColour (TableHeaderComponent::textColourId, t.textTitle);
    setColour (TableHeaderComponent::outlineColourId, t.line);
    setColour (ProgressBar::backgroundColourId, t.fill);
    setColour (ProgressBar::foregroundColourId, t.primary);
}

//==============================================================================
void FhLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    const auto& t = T();
    const auto v = variantOf (b);
    auto face = faceOf (b);
    const float rad = face.getHeight() * 0.5f;
    b.setPaintingIsUnclipped (true);   // Fokusring liegt 2 px außerhalb

    if (! b.isEnabled())
    {
        g.beginTransparencyLayer (0.45f);
        if (v != "link" && v != "quiet")
            paint::fill (g, face, rad, paint::State::normal);
        if (auto* tb = dynamic_cast<TextButton*> (&b))
        {
            const auto saved = tb->getProperties()[ds::variantProperty];
            tb->getProperties().set (ds::variantProperty, v == "link" ? "link" : "secondary");
            drawButtonContent (g, *tb, false);
            tb->getProperties().set (ds::variantProperty, saved);
        }
        g.endTransparencyLayer();
        return;
    }

    if (b.getProperties().contains (progressProperty))
    {
        const float p = jlimit (0.0f, 1.0f, (float) b.getProperties()[progressProperty]);
        paint::fill (g, face, rad, paint::State::normal);
        Graphics::ScopedSaveState s (g);
        Path clip;
        clip.addRoundedRectangle (face, rad);
        g.reduceClipRegion (clip);
        g.setColour (t.fillPress);
        g.fillRect (face.withWidth (face.getWidth() * p));
        return;
    }

    const auto st = stateOf (over, down);

    if (v == "primary")
        paint::primary (g, face, rad, st);
    else if (v == "quiet")
    {
        if (over || down)
        {
            g.setColour (down ? t.fill : t.fillSoft);
            g.fillRoundedRectangle (face, rad);
        }
    }
    else if (v != "link")
        paint::fill (g, face, rad, b.getToggleState() && b.getClickingTogglesState() ? paint::State::pressed : st);

    if (b.hasKeyboardFocus (false) && b.isShowing())
        paint::focusRing (g, v == "link" ? face.reduced (0.0f, 4.0f) : face, v == "link" ? 4.0f : rad);
}

void FhLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool over, bool)
{
    if (! b.isEnabled())
        return;   // schon in drawButtonBackground (mit Transparenz)
    drawButtonContent (g, b, over);
}

Font FhLookAndFeel::getTextButtonFont (TextButton& b, int)
{
    const bool small = (bool) b.getProperties()[smallProperty];
    return Font (sans (small ? M::btnSmallText : M::btnText, ds::Weight::semiBold));
}

//==============================================================================
int FhLookAndFeel::toggleWidth (Button& b)
{
    return (int) std::ceil ((float) AM::switchW + 10.0f + textWidth (sans (13.5f, ds::Weight::semiBold), b.getButtonText())) + 4;
}

/** Schalter (HANDOFF §2): 34 × 20, Text 13,5 SemiBold rechts daneben. */
void FhLookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool over, bool down)
{
    const auto& t = T();
    const auto r = b.getLocalBounds().toFloat();
    b.setPaintingIsUnclipped (true);

    if (! b.isEnabled())
        g.beginTransparencyLayer (0.45f);

    paint::switchControl (g, r, b.getToggleState(), b.isEnabled() ? stateOf (over, down) : paint::State::normal);

    if (b.getButtonText().isNotEmpty())
    {
        g.setColour (t.textTitle);
        g.setFont (Font (sans (13.5f, ds::Weight::semiBold)));
        g.drawText (b.getButtonText(), r.withTrimmedLeft ((float) AM::switchW + 10.0f), Justification::centredLeft, true);
    }

    if (! b.isEnabled())
        g.endTransparencyLayer();

    if (b.hasKeyboardFocus (false) && b.isShowing())
        paint::focusRing (g, Rectangle<float> ((float) AM::switchW, (float) AM::switchH).withPosition (0.0f, r.getCentreY() - (float) AM::switchH * 0.5f),
                          (float) AM::switchH * 0.5f);
}

//==============================================================================
void FhLookAndFeel::drawPopupMenuBackgroundWithOptions (Graphics& g, int width, int height, const PopupMenu::Options&)
{
    g.fillAll (Colours::transparentBlack);
    const auto& t = T();
    auto r = Rectangle<float> ((float) width, (float) height);
    g.setColour (t.surface);
    g.fillRoundedRectangle (r, M::menuRadius);
    g.setColour (t.surfaceRing);
    g.drawRoundedRectangle (r.reduced (0.5f), M::menuRadius, 1.0f);
}

int FhLookAndFeel::getPopupMenuBorderSizeWithOptions (const PopupMenu::Options&)
{
    return M::menuPad;
}

Font FhLookAndFeel::getPopupMenuFont()
{
    return Font (sans (13.5f, ds::Weight::medium));
}

void FhLookAndFeel::getIdealPopupMenuItemSizeWithOptions (const String& text, bool isSeparator, int,
                                                          int& idealWidth, int& idealHeight, const PopupMenu::Options&)
{
    if (isSeparator)
    {
        idealWidth = 50;
        idealHeight = 9;
        return;
    }

    idealHeight = M::menuRowH + 2;
    idealWidth = (int) textWidth (sans (13.5f, ds::Weight::medium), text) + 10 + 18 + 10 + 10 + 70;
}

void FhLookAndFeel::drawPopupMenuItemWithOptions (Graphics& g, const Rectangle<int>& area, bool isHighlighted,
                                                  const PopupMenu::Item& item, const PopupMenu::Options&)
{
    const auto& t = T();

    if (item.isSeparator)
    {
        g.setColour (t.line);
        g.fillRect ((float) area.getX() + 8.0f, (float) area.getCentreY(), (float) area.getWidth() - 16.0f, 1.0f);
        return;
    }

    auto r = area.toFloat().withSizeKeepingCentre ((float) area.getWidth(), (float) M::menuRowH);

    if (isHighlighted && item.isEnabled)
    {
        g.setColour (t.fill);
        g.fillRoundedRectangle (r, M::menuRowRadius);
    }

    const float alpha = item.isEnabled ? 1.0f : 0.45f;
    auto content = r.reduced (10.0f, 0.0f);
    auto* icon = dynamic_cast<const MenuIcon*> (item.image.get());

    if (icon != nullptr)
    {
        auto ia = content.removeFromLeft (16.0f).withSizeKeepingCentre (16.0f, 16.0f);
        icon->draw (g, ia, (icon->isDangerous() ? t.dangerInk : t.textLabel).withMultipliedAlpha (alpha));
        content.removeFromLeft (10.0f);
    }
    else
    {
        const auto tick = content.removeFromLeft (14.0f);
        if (item.isTicked)
            paint::icon (g, ds::Icon::check, tick.withSizeKeepingCentre (14.0f, 14.0f), t.textTitle.withMultipliedAlpha (alpha));
        content.removeFromLeft (8.0f);
    }

    if (item.shortcutKeyDescription.isNotEmpty())
    {
        const auto f = sans (12.0f);
        const float w = jmin (content.getWidth() * 0.5f, textWidth (f, item.shortcutKeyDescription) + 2.0f);
        g.setColour (t.textLabel.withMultipliedAlpha (alpha));
        g.setFont (Font (f));
        g.drawText (item.shortcutKeyDescription, content.removeFromRight (w), Justification::centredRight, true);
        content.removeFromRight (10.0f);
    }

    const bool danger = icon != nullptr && icon->isDangerous();
    g.setColour ((danger ? t.dangerInk : item.colour.isTransparent() ? t.textTitle : item.colour).withMultipliedAlpha (alpha));
    g.setFont (Font (sans (13.5f, item.isTicked ? ds::Weight::semiBold : ds::Weight::medium)));
    g.drawText (item.text, content, Justification::centredLeft, true);

    if (item.subMenu != nullptr)
        paint::icon (g, ds::Icon::chevronRight, Rectangle<float> (12.0f, 12.0f).withCentre ({ r.getRight() - 12.0f, r.getCentreY() }), t.textLabel);
}

void FhLookAndFeel::getIdealPopupMenuSectionHeaderSizeWithOptions (const String& text, int, int& idealWidth,
                                                                   int& idealHeight, const PopupMenu::Options&)
{
    idealHeight = 28;
    idealWidth = (int) textWidth (sans (12.0f, ds::Weight::semiBold), text) + 30;
}

void FhLookAndFeel::drawPopupMenuSectionHeaderWithOptions (Graphics& g, const Rectangle<int>& area,
                                                           const String& name, const PopupMenu::Options&)
{
    g.setColour (T().textLabel);
    g.setFont (Font (sans (12.0f, ds::Weight::semiBold)));
    g.drawText (name, area.toFloat().reduced (10.0f, 0.0f).withTrimmedTop (4.0f), Justification::centredLeft, true);
}

//==============================================================================
void FhLookAndFeel::drawComboBox (Graphics& g, int width, int height, bool down, int, int, int, int, ComboBox& box)
{
    const auto& t = T();
    auto r = Rectangle<float> ((float) width, (float) height).withSizeKeepingCentre ((float) width, jmin ((float) height, (float) M::inputH));
    paint::fill (g, r, M::inputRadius, down ? paint::State::pressed : box.isMouseOver (true) ? paint::State::hover : paint::State::normal);
    paint::icon (g, ds::Icon::chevronDown, Rectangle<float> (14.0f, 14.0f).withCentre ({ r.getRight() - 18.0f, r.getCentreY() }), t.textLabel);
    if (box.hasKeyboardFocus (true))
        paint::focusRing (g, r, M::inputRadius);
}

Font FhLookAndFeel::getComboBoxFont (ComboBox&)
{
    return Font (sans (13.5f, ds::Weight::semiBold));
}

void FhLookAndFeel::positionComboBoxText (ComboBox& box, Label& label)
{
    label.setBounds (box.getLocalBounds().withTrimmedLeft (M::inputPadX - 2).withTrimmedRight (32));
    label.setFont (getComboBoxFont (box));
    label.setColour (Label::textColourId, T().textTitle);
}

PopupMenu::Options FhLookAndFeel::getOptionsForComboBoxPopupMenu (ComboBox& box, Label& label)
{
    auto o = ds::LookAndFeel::getOptionsForComboBoxPopupMenu (box, label);
    if (overlayHost != nullptr && overlayHost->isParentOf (&box))
        o = o.withParentComponent (overlayHost);
    return o.withMinimumWidth (jmax (box.getWidth(), M::menuMinW));
}

//==============================================================================
void FhLookAndFeel::fillTextEditorBackground (Graphics& g, int width, int height, TextEditor& te)
{
    if (te.getProperties()["fh-bare"])
        return;   // Suchfeld zeichnet die Fläche selbst
    const auto r = Rectangle<float> ((float) width, (float) height);
    paint::fill (g, r, M::inputRadius, paint::State::normal);
    if ((bool) te.getProperties()["fh-error"])
    {
        g.setColour (T().statusErr);
        g.drawRoundedRectangle (r.reduced (0.75f), M::inputRadius, 1.5f);
    }
}

void FhLookAndFeel::drawTextEditorOutline (Graphics& g, int width, int height, TextEditor& te)
{
    if (te.getProperties()["fh-bare"] || ! te.hasKeyboardFocus (true) || te.isReadOnly())
        return;
    g.setColour (T().primary);
    g.drawRoundedRectangle (Rectangle<float> ((float) width, (float) height).reduced (1.0f), M::inputRadius, 2.0f);
}

void FhLookAndFeel::drawLabel (Graphics& g, Label& l)
{
    const auto& t = T();
    auto c = t.textBody;

    if (l.isColourSpecified (Label::textColourId))
        c = l.findColour (Label::textColourId);
    else if (l.getProperties().contains ("ds-role"))
    {
        switch ((ds::TextRole) (int) l.getProperties()["ds-role"])
        {
            case ds::TextRole::heading:  c = t.textTitle; break;
            case ds::TextRole::subdued:  c = t.textLabel; break;
            case ds::TextRole::negative: c = t.dangerInk; break;
            case ds::TextRole::disabled: c = t.textLabel.withMultipliedAlpha (0.6f); break;
            default:                     c = t.textBody; break;
        }
    }

    if (! l.isEnabled())
        c = c.withMultipliedAlpha (0.45f);
    if (l.isBeingEdited())
        return;

    const auto f = getLabelFont (l);
    g.setColour (c);
    g.setFont (f);
    const auto area = getLabelBorderSize (l).subtractedFrom (l.getLocalBounds());
    g.drawFittedText (l.getText(), area, l.getJustificationType(), jmax (1, (int) ((float) area.getHeight() / f.getHeight())),
                      l.getMinimumHorizontalScale());
}

//==============================================================================
void FhLookAndFeel::drawScrollbar (Graphics& g, ScrollBar&, int x, int y, int width, int height, bool vertical,
                                   int thumbStart, int thumbSize, bool over, bool down)
{
    if (thumbSize <= 0)
        return;
    const auto& t = T();
    Rectangle<float> thumb;
    if (vertical)
        thumb = { (float) (x + width - 4 - 6), (float) thumbStart + 2.0f, 6.0f, (float) thumbSize - 4.0f };
    else
        thumb = { (float) thumbStart + 2.0f, (float) (y + height - 4 - 6), (float) thumbSize - 4.0f, 6.0f };

    g.setColour (t.textLabel.withAlpha (down ? 0.55f : over ? 0.42f : 0.28f));
    g.fillRoundedRectangle (thumb, 3.0f);
}

//==============================================================================
Font FhLookAndFeel::getAlertWindowTitleFont()   { return Font (sans (17.0f, ds::Weight::bold)); }
Font FhLookAndFeel::getAlertWindowMessageFont() { return Font (sans (14.0f)); }
Font FhLookAndFeel::getAlertWindowFont()        { return Font (sans (13.0f)); }

void FhLookAndFeel::drawAlertBox (Graphics& g, AlertWindow& w, const Rectangle<int>& textArea, TextLayout& layout)
{
    const auto& t = T();
    auto r = w.getLocalBounds().toFloat();
    g.setColour (t.surface);
    g.fillRoundedRectangle (r, M::dialogRadius);
    g.setColour (t.surfaceRing);
    g.drawRoundedRectangle (r.reduced (0.5f), M::dialogRadius, 1.0f);

    if (w.getAlertType() == MessageBoxIconType::WarningIcon)
        paint::statusDot (g, { (float) textArea.getX() - 12.0f, (float) textArea.getY() + 11.0f }, t.statusErr);

    g.setColour (t.textBody);
    layout.draw (g, textArea.toFloat());
}

void FhLookAndFeel::drawTooltip (Graphics& g, const String& text, int width, int height)
{
    const auto& t = T();
    auto r = Rectangle<float> ((float) width, (float) height);
    g.setColour (t.surface);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (t.surfaceRing);
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
    g.setColour (t.textTitle);
    g.setFont (Font (sans (12.5f)));
    g.drawFittedText (text, r.reduced (10.0f, 6.0f).toNearestInt(), Justification::centredLeft, 6);
}

void FhLookAndFeel::drawProgressBar (Graphics& g, ProgressBar&, int width, int height, double progress, const String& text)
{
    const auto& t = T();
    auto r = Rectangle<float> ((float) width, (float) height).withSizeKeepingCentre ((float) width, 6.0f);
    g.setColour (t.fill);
    g.fillRoundedRectangle (r, 3.0f);
    if (progress >= 0.0 && progress <= 1.0)
    {
        g.setColour (t.primary);
        g.fillRoundedRectangle (r.withWidth (r.getWidth() * (float) progress), 3.0f);
    }
    ignoreUnused (text);
}
}
