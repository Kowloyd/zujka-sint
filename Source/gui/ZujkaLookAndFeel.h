#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace Colours_
{
    const juce::Colour panel      { 0xff2e3135 };   // anthracite
    const juce::Colour panelLight { 0xff383b40 };
    const juce::Colour panelDark  { 0xff222427 };
    const juce::Colour recess     { 0xff1a1b1d };
    const juce::Colour line       { 0xff45494e };
    const juce::Colour white      { 0xfff2f1ee };
    const juce::Colour whiteDim   { 0xff9fa3a8 };
    const juce::Colour copper     { 0xffc27a48 };
    const juce::Colour copperLite { 0xffe8a774 };
    const juce::Colour copperDark { 0xff7a4322 };
    const juce::Colour ledOn      { 0xffff9d57 };
    // knob body: anthracite
    const juce::Colour knobLite   { 0xff5d6166 };
    const juce::Colour knobMid    { 0xff3a3d42 };
    const juce::Colour knobDark   { 0xff1c1e21 };
    const juce::Colour pointer    { 0xfff2f1ee };   // white indicator
    const juce::Colour gateOn     { 0xffe2d6c4 };   // cashmere step switch (sequencer)
    const juce::Colour silkscreen { 0xffe9e4d8 };   // warm off-white print
}
namespace ZC = Colours_;

struct ZFonts
{
    static juce::Font bold (float height, float kerning = 0.0f);
    static juce::Font medium (float height, float kerning = 0.0f);
    static juce::Font brandRegular (float height);   // Syne – fiftyONE3 lettering
    static juce::Font brandBold (float height);
};

class ZujkaLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ZujkaLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;

    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;

    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>&, bool isSeparator, bool isActive,
                            bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                            const juce::String& shortcut, const juce::Drawable* icon, const juce::Colour* textColour) override;
    void drawPopupMenuSectionHeader (juce::Graphics&, const juce::Rectangle<int>&, const juce::String&) override;

    juce::Font getLabelFont (juce::Label&) override { return ZFonts::medium (12.0f); }

    // big copper knob used by sliders and the scanner dial
    static void drawCopperKnob (juce::Graphics&, juce::Point<float> c, float r, float angle, bool learning);
};
