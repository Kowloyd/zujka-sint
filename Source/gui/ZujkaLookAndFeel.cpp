#include "ZujkaLookAndFeel.h"
#include "BinaryData.h"

using namespace juce;

static Typeface::Ptr typefaceBold()
{
    static Typeface::Ptr t = Typeface::createSystemTypefaceFor (ZujkaBinary::MontserratExtraBold_ttf,
                                                                 ZujkaBinary::MontserratExtraBold_ttfSize);
    return t;
}
static Typeface::Ptr typefaceMedium()
{
    static Typeface::Ptr t = Typeface::createSystemTypefaceFor (ZujkaBinary::MontserratMedium_ttf,
                                                                 ZujkaBinary::MontserratMedium_ttfSize);
    return t;
}

static Typeface::Ptr typefaceSyne (bool bold)
{
    static Typeface::Ptr r = Typeface::createSystemTypefaceFor (ZujkaBinary::SyneRegular_ttf, ZujkaBinary::SyneRegular_ttfSize);
    static Typeface::Ptr b = Typeface::createSystemTypefaceFor (ZujkaBinary::SyneExtraBold_ttf, ZujkaBinary::SyneExtraBold_ttfSize);
    return bold ? b : r;
}
Font ZFonts::brandRegular (float h) { return Font (FontOptions (typefaceSyne (false)).withHeight (h)); }
Font ZFonts::brandBold (float h)    { return Font (FontOptions (typefaceSyne (true)).withHeight (h)); }

Font ZFonts::bold (float h, float k)
{
    return Font (FontOptions (typefaceBold()).withHeight (h).withKerningFactor (k));
}
Font ZFonts::medium (float h, float k)
{
    return Font (FontOptions (typefaceMedium()).withHeight (h).withKerningFactor (k));
}

ZujkaLookAndFeel::ZujkaLookAndFeel()
{
    setColour (PopupMenu::backgroundColourId, ZC::panelDark);
    setColour (PopupMenu::textColourId, ZC::white);
    setColour (PopupMenu::highlightedBackgroundColourId, ZC::copper);
    setColour (PopupMenu::highlightedTextColourId, ZC::recess);
    setColour (ComboBox::textColourId, ZC::white);
    setColour (Label::textColourId, ZC::white);
    setColour (TooltipWindow::backgroundColourId, ZC::panelDark);
    setColour (TooltipWindow::textColourId, ZC::white);
    setDefaultSansSerifTypeface (typefaceMedium());
}

// -----------------------------------------------------------------------------
void ZujkaLookAndFeel::drawCopperKnob (Graphics& g, Point<float> c, float r, float angle, bool learning)
{
    // drop shadow
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillEllipse (c.x - r * 1.02f, c.y - r * 0.93f, r * 2.08f, r * 2.12f);

    // skirt (cashmere ring with knurling)
    ColourGradient skirt (ZC::knobLite, c.x - r * 0.7f, c.y - r * 0.8f,
                          ZC::knobDark, c.x + r * 0.6f, c.y + r * 0.9f, false);
    skirt.addColour (0.5, ZC::knobMid);
    g.setGradientFill (skirt);
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);

    g.setColour (Colours::black.withAlpha (0.35f));
    const int knurls = 40;
    for (int i = 0; i < knurls; ++i)
    {
        const float a = MathConstants<float>::twoPi * (float) i / (float) knurls;
        const auto p1 = c.getPointOnCircumference (r * 0.84f, a);
        const auto p2 = c.getPointOnCircumference (r * 0.99f, a);
        g.drawLine ({ p1, p2 }, jmax (0.6f, r * 0.035f));
    }

    // machined top face
    const float rt = r * 0.76f;
    ColourGradient top (Colour (0xff4b4f54), c.x - rt * 0.6f, c.y - rt * 0.8f,
                        Colour (0xff25272a), c.x + rt * 0.5f, c.y + rt * 0.9f, false);
    g.setGradientFill (top);
    g.fillEllipse (c.x - rt, c.y - rt, rt * 2.0f, rt * 2.0f);

    // concentric "turned metal" rings
    for (int i = 1; i < 6; ++i)
    {
        const float rr = rt * (float) i / 6.0f;
        g.setColour (Colours::white.withAlpha (i % 2 ? 0.045f : 0.025f));
        g.drawEllipse (c.x - rr, c.y - rr, rr * 2.0f, rr * 2.0f, 0.7f);
    }
    // specular highlight
    ColourGradient spec (Colours::white.withAlpha (0.16f), c.x - rt * 0.4f, c.y - rt * 0.7f,
                         Colours::transparentWhite, c.x, c.y, true);
    g.setGradientFill (spec);
    g.fillEllipse (c.x - rt, c.y - rt, rt * 2.0f, rt * 2.0f);

    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawEllipse (c.x - rt, c.y - rt, rt * 2.0f, rt * 2.0f, 0.8f);

    // pointer
    const auto pIn  = c.getPointOnCircumference (rt * 0.18f, angle);
    const auto pOut = c.getPointOnCircumference (r * 0.93f, angle);
    g.setColour (Colours::black.withAlpha (0.55f));
    g.drawLine (Line<float> (pIn.translated (0.6f, 0.8f), pOut.translated (0.6f, 0.8f)), jmax (1.4f, r * 0.08f) + 0.8f);
    g.setColour (ZC::pointer);
    g.drawLine ({ pIn, pOut }, jmax (1.4f, r * 0.08f));

    if (learning)
    {
        g.setColour (ZC::ledOn.withAlpha (0.85f));
        g.drawEllipse (c.x - r - 4.0f, c.y - r - 4.0f, r * 2.0f + 8.0f, r * 2.0f + 8.0f, 2.0f);
    }
}

void ZujkaLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                         float startAngle, float endAngle, Slider& s)
{
    const auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float R = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float angle = startAngle + pos * (endAngle - startAngle);
    const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const bool learning = (bool) s.getProperties().getWithDefault ("learning", false);

    // scale ticks (white engraving)
    const int ticks = 11;
    for (int i = 0; i < ticks; ++i)
    {
        const float a = startAngle + (endAngle - startAngle) * (float) i / (float) (ticks - 1);
        const bool major = i == 0 || i == ticks - 1 || i == ticks / 2;
        g.setColour (ZC::whiteDim.withAlpha (major ? 0.85f : 0.45f));
        g.drawLine ({ c.getPointOnCircumference (R * 0.90f, a), c.getPointOnCircumference (R * (major ? 1.0f : 0.97f), a) },
                    major ? 1.2f : 0.8f);
    }

    // value arc track
    const float ar = R * 0.80f;
    Path track;
    track.addCentredArc (c.x, c.y, ar, ar, 0.0f, startAngle, endAngle, true);
    g.setColour (ZC::recess);
    g.strokePath (track, PathStrokeType (2.6f, PathStrokeType::curved, PathStrokeType::rounded));

    const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
    if (std::abs (angle - from) > 0.01f)
    {
        Path val;
        val.addCentredArc (c.x, c.y, ar, ar, 0.0f, from, angle, true);
        g.setColour (ZC::copperLite.withAlpha (0.95f));
        g.strokePath (val, PathStrokeType (2.6f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    drawCopperKnob (g, c, R * 0.66f, angle, learning);
}

// -----------------------------------------------------------------------------
void ZujkaLookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    const bool learning = (bool) b.getProperties().getWithDefault ("learning", false);

    g.setColour (ZC::recess);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (learning ? ZC::ledOn : (highlighted ? ZC::copper.withAlpha (0.8f) : ZC::line));
    g.drawRoundedRectangle (r, 3.0f, learning ? 1.6f : 1.0f);

    // LED
    const float ls = jmin (r.getHeight() * 0.38f, 8.0f);
    const auto led = Rectangle<float> (ls, ls).withCentre ({ r.getX() + 6.0f + ls * 0.5f, r.getCentreY() });
    if (on)
    {
        g.setColour (ZC::ledOn.withAlpha (0.25f));
        g.fillEllipse (led.expanded (3.0f));
        g.setColour (ZC::ledOn);
    }
    else g.setColour (Colour (0xff3d2a1f));
    g.fillEllipse (led);

    if ((bool) b.getProperties().getWithDefault ("big", false))
    {
        // large ON/OFF switch (AUTOPILOT)
        const bool noOnOff = (bool) b.getProperties().getWithDefault ("noOnOff", false);
        g.setColour (on ? ZC::white : ZC::whiteDim);
        g.setFont (ZFonts::bold (12.5f, noOnOff ? 0.06f : 0.12f));
        g.drawFittedText (b.getButtonText(), r.withTrimmedLeft (ls + 12.0f).withTrimmedRight (noOnOff ? 4.0f : 34.0f).toNearestInt(),
                          Justification::centredLeft, 1, 0.8f);
        if (noOnOff) return;
        g.setColour (on ? ZC::ledOn : ZC::whiteDim.withAlpha (0.6f));
        g.setFont (ZFonts::bold (10.0f, 0.1f));
        g.drawText (on ? "ON" : "OFF", r.withTrimmedRight (8.0f), Justification::centredRight);
        return;
    }
    g.setColour (on ? ZC::white : ZC::whiteDim);
    g.setFont (ZFonts::bold (jmin (11.0f, r.getHeight() * 0.5f), 0.04f));
    g.drawFittedText (b.getButtonText(), r.withTrimmedLeft (ls + 10.0f).withTrimmedRight (3.0f).toNearestInt(),
                      Justification::centred, 1, 0.8f);
}

void ZujkaLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    if (on)
    {
        // latched (MIDI LEARN active): glowing lamp colour
        g.setColour (ZC::ledOn.withAlpha (0.25f));
        g.fillRoundedRectangle (r.expanded (2.0f), 5.0f);
        g.setColour (ZC::ledOn);
    }
    else g.setColour (down ? ZC::copper : ZC::recess);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (on ? ZC::ledOn : (highlighted ? ZC::copper : ZC::line));
    g.drawRoundedRectangle (r, 3.0f, on ? 1.6f : 1.0f);
}

void ZujkaLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool, bool down)
{
    const bool big = (bool) b.getProperties().getWithDefault ("learnButton", false);
    g.setColour (down || b.getToggleState() ? ZC::recess : ZC::white);
    g.setFont (ZFonts::bold (big ? 13.0f : jmin (11.0f, (float) b.getHeight() * 0.5f), big ? 0.14f : 0.06f));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (3, 0), Justification::centred, 1);
}

// -----------------------------------------------------------------------------
void ZujkaLookAndFeel::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    const bool learning = (bool) box.getProperties().getWithDefault ("learning", false);
    g.setColour (ZC::recess);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (learning ? ZC::ledOn : (box.isMouseOver (true) ? ZC::copper.withAlpha (0.8f) : ZC::line));
    g.drawRoundedRectangle (r, 3.0f, learning ? 1.6f : 1.0f);

    Path arrow;
    const float ax = (float) w - 11.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (ZC::copperLite);
    g.fillPath (arrow);
}

Font ZujkaLookAndFeel::getComboBoxFont (ComboBox& b)
{
    return ZFonts::bold (jmin (11.5f, (float) b.getHeight() * 0.52f), 0.04f);
}

void ZujkaLookAndFeel::positionComboBoxText (ComboBox& box, Label& label)
{
    label.setBounds (4, 0, box.getWidth() - 20, box.getHeight());
    label.setFont (getComboBoxFont (box));
    label.setJustificationType (Justification::centredLeft);
}

Font ZujkaLookAndFeel::getPopupMenuFont() { return ZFonts::medium (14.0f); }

void ZujkaLookAndFeel::drawPopupMenuBackground (Graphics& g, int w, int h)
{
    g.fillAll (ZC::panelDark);
    g.setColour (ZC::copper.withAlpha (0.6f));
    g.drawRect (0, 0, w, h, 1);
}

void ZujkaLookAndFeel::drawPopupMenuItem (Graphics& g, const Rectangle<int>& area, bool isSeparator, bool isActive,
                                          bool isHighlighted, bool isTicked, bool hasSubMenu, const String& text,
                                          const String& shortcut, const Drawable* icon, const Colour* textColour)
{
    if (isSeparator)
    {
        g.setColour (ZC::line);
        g.fillRect (area.reduced (8, 0).withHeight (1).withY (area.getCentreY()));
        return;
    }
    auto r = area.reduced (2, 0);
    if (isHighlighted && isActive)
    {
        g.setColour (ZC::copper);
        g.fillRect (r);
    }
    g.setColour (! isActive ? ZC::whiteDim.withAlpha (0.5f) : (isHighlighted ? ZC::recess : ZC::white));
    g.setFont (getPopupMenuFont());
    if (isTicked)
    {
        const auto led = Rectangle<float> (7.0f, 7.0f).withCentre ({ (float) r.getX() + 10.0f, (float) r.getCentreY() });
        g.setColour (isHighlighted ? ZC::recess : ZC::ledOn);
        g.fillEllipse (led);
        g.setColour (isHighlighted ? ZC::recess : ZC::white);
    }
    g.drawFittedText (text, r.withTrimmedLeft (22).withTrimmedRight (10), Justification::centredLeft, 1);
    ignoreUnused (hasSubMenu, shortcut, icon, textColour);
}

void ZujkaLookAndFeel::drawPopupMenuSectionHeader (Graphics& g, const Rectangle<int>& area, const String& text)
{
    g.setColour (ZC::copperLite);
    g.setFont (ZFonts::bold (12.0f, 0.08f));
    g.drawFittedText (text, area.reduced (10, 0), Justification::bottomLeft, 1);
}
