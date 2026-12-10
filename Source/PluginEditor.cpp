#include "PluginEditor.h"
#include "Presets.h"
#include "BinaryData.h"

using namespace juce;

// =============================================================================
//  value formatting
// =============================================================================
namespace fmt
{
    static String dB (float v)    { return v <= -59.9f ? String ("-INF") : String (v, 1) + " dB"; }
    static String semis (float v) { return (v > 0.004f ? "+" : "") + String (v, 2) + " st"; }
    static String bendSt (float v){ return String ((int) v) + " st"; }
    static String time (float v)  { return v < 1.0f ? String (v * 1000.0f, 0) + " ms" : String (v, 2) + " s"; }
    static String hz (float v)    { return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (v, 0) + " Hz"; }
    static String rate (float v)  { return String (v, v < 1.0f ? 2 : 1) + " Hz"; }
    static String pct (float v)   { return String (roundToInt (v * 100.0f)) + " %"; }
    static String bip (float v)   { const int p = roundToInt (v * 100.0f); return (p > 0 ? "+" : "") + String (p) + " %"; }
    static String bits (float v)  { return String (v, 1) + " bit"; }
    static String down (float v)  { return "x" + String (v, 1); }
}

// =============================================================================
//  ParamKnob
// =============================================================================
ParamKnob::ParamKnob (APVTS& s, const String& id, const String& lbl, std::function<String (float)> f, bool bipolar)
    : paramID (id), label (lbl), format (std::move (f))
{
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    slider.setMouseDragSensitivity (220);
    slider.setScrollWheelEnabled (true);
    slider.getProperties().set ("bipolar", bipolar);
    addAndMakeVisible (slider);
    attachment = std::make_unique<APVTS::SliderAttachment> (s, id, slider);
    if (auto* p = s.getParameter (id))
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    slider.onValueChange = [this] { repaint(); };
    slider.setPopupMenuEnabled (false);
}

void ParamKnob::resized()
{
    const int d = jmin (getWidth(), getHeight() - 30);
    slider.setBounds ((getWidth() - d) / 2, 0, d, d);
}

void ParamKnob::paint (Graphics& g)
{
    const int d = slider.getBottom();
    g.setColour (ZC::white);
    g.setFont (ZFonts::bold (11.0f, 0.05f));
    g.drawFittedText (label, 0, d + 1, getWidth(), 14, Justification::centred, 1, 0.7f);
    g.setColour (ZC::copperLite);
    g.setFont (ZFonts::medium (10.5f));
    g.drawFittedText (format ((float) slider.getValue()), 0, d + 15, getWidth(), 13, Justification::centred, 1, 0.7f);
}

// =============================================================================
//  SlotLabel
// =============================================================================
SlotLabel::SlotLabel (ZujkaProcessor& p, int i)
    : proc (p), index (i),
      attachment (*p.apvts.getParameter (ID::mute (i)), [this] (float v) { muted = v > 0.5f; repaint(); })
{
    attachment.sendInitialUpdate();
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void SlotLabel::mouseUp (const MouseEvent& e)
{
    if (e.mods.isPopupMenu() || ! getLocalBounds().contains (e.getPosition())) return;

    if (e.mods.isShiftDown())                                // solo
    {
        for (int i = 0; i < 8; ++i)
            if (auto* p = proc.apvts.getParameter (ID::mute (i)))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (i == index ? 0.0f : 1.0f);
                p->endChangeGesture();
            }
    }
    else if (e.mods.isAltDown() || e.mods.isCommandDown())  // move the dial here
    {
        if (auto* p = proc.apvts.getParameter (ID::scan))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 ((float) index));
            p->endChangeGesture();
        }
    }
    else
        attachment.setValueAsCompleteGesture (muted ? 0.0f : 1.0f);
}

void SlotLabel::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (ZC::recess);
    g.fillRoundedRectangle (r, 3.0f);
    if (! muted && activity > 0.01f)
    {
        g.setColour (ZC::copper.withAlpha (0.18f + 0.45f * activity));
        g.fillRoundedRectangle (r, 3.0f);
    }
    g.setColour (isMouseOver() ? ZC::copper : ZC::line);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);

    const auto led = Rectangle<float> (6.0f, 6.0f).withCentre ({ r.getX() + 8.0f, r.getCentreY() });
    g.setColour (muted ? Colour (0xff3d2a1f) : ZC::ledOn.withAlpha (0.45f + 0.55f * activity));
    g.fillEllipse (led);

    g.setColour (muted ? ZC::whiteDim.withAlpha (0.55f) : ZC::white);
    g.setFont (ZFonts::bold (10.5f, 0.03f));
    g.drawFittedText (name, r.withTrimmedLeft (14.0f).withTrimmedRight (2.0f).toNearestInt(), Justification::centred, 1, 0.6f);
}

// =============================================================================
//  ScanDial (the big knob)
// =============================================================================
void ScanDial::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const auto c = b.getCentre();
    const float R = jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto rp = getRotaryParameters();
    auto angleFor = [&] (float v) { return rp.startAngleRadians + (v / 7.0f) * (rp.endAngleRadians - rp.startAngleRadians); };

    // recessed well
    g.setColour (ZC::recess);
    g.fillEllipse (c.x - R * 0.98f, c.y - R * 0.98f, R * 1.96f, R * 1.96f);
    g.setColour (ZC::line);
    g.drawEllipse (c.x - R * 0.98f, c.y - R * 0.98f, R * 1.96f, R * 1.96f, 1.0f);

    // slot ticks + fine graduation
    for (int i = 0; i <= 70; ++i)
    {
        const float v = (float) i / 10.0f;
        const bool major = i % 10 == 0;
        const float a = angleFor (v);
        g.setColour (major ? ZC::white : ZC::whiteDim.withAlpha (0.4f));
        g.drawLine ({ c.getPointOnCircumference (R * (major ? 0.80f : 0.86f), a), c.getPointOnCircumference (R * 0.92f, a) },
                    major ? 2.0f : 0.8f);
    }

    // live position (sequencer / fuzzy) – glowing copper marker
    const float la = angleFor (livePos);
    const auto lp = c.getPointOnCircumference (R * 0.86f, la);
    g.setColour (ZC::ledOn.withAlpha (0.25f));
    g.fillEllipse (Rectangle<float> (16.0f, 16.0f).withCentre (lp));
    g.setColour (ZC::ledOn);
    g.fillEllipse (Rectangle<float> (7.0f, 7.0f).withCentre (lp));

    const float knobAngle = angleFor ((float) getValue());
    const bool learning = (bool) getProperties().getWithDefault ("learning", false);
    ZujkaLookAndFeel::drawCopperKnob (g, c, R * 0.70f, seqRunning ? la : knobAngle, learning);
}

// =============================================================================
//  VuMeter – analogue output meter, test-equipment style
// =============================================================================
void VuMeter::setLevel (float peak)
{
    const float db = Decibels::gainToDecibels (peak, -60.0f);
    const float target = jlimit (0.0f, 1.0f, jmap (db, -40.0f, 3.0f, 0.0f, 1.0f));
    const float prev = needle;
    needle += (target > needle ? 0.45f : 0.12f) * (target - needle);
    if (std::abs (needle - prev) > 0.002f) repaint();
}

void VuMeter::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (ZC::recess);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (ZC::line);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);

    auto face = r.reduced (8.0f, 8.0f);
    ColourGradient fg (Colour (0xff26282b), face.getX(), face.getY(), Colour (0xff1c1d1f), face.getX(), face.getBottom(), false);
    g.setGradientFill (fg);
    g.fillRoundedRectangle (face, 3.0f);

    const Point<float> pivot (face.getCentreX(), face.getBottom() + face.getHeight() * 0.25f);
    const float rad = face.getHeight() * 1.0f;
    const float a0 = -0.30f * MathConstants<float>::pi, a1 = 0.30f * MathConstants<float>::pi;

    auto posFor = [] (float db) { return jlimit (0.0f, 1.0f, jmap (db, -40.0f, 3.0f, 0.0f, 1.0f)); };
    // red (copper) zone above 0 dB
    Path zone;
    zone.addCentredArc (pivot.x, pivot.y, rad * 0.92f, rad * 0.92f, 0.0f, a0 + (a1 - a0) * posFor (0.0f), a1, true);
    g.setColour (ZC::copper);
    g.strokePath (zone, PathStrokeType (4.0f));

    Path arc;
    arc.addCentredArc (pivot.x, pivot.y, rad * 0.92f, rad * 0.92f, 0.0f, a0, a1, true);
    g.setColour (ZC::whiteDim);
    g.strokePath (arc, PathStrokeType (1.0f));

    g.setFont (ZFonts::bold (8.5f));
    for (float db : { -40.0f, -20.0f, -10.0f, -6.0f, -3.0f, 0.0f, 3.0f })
    {
        const float a = a0 + (a1 - a0) * posFor (db);
        g.setColour (db >= 0.0f ? ZC::copperLite : ZC::white);
        g.drawLine ({ pivot.getPointOnCircumference (rad * 0.92f, a), pivot.getPointOnCircumference (rad * 1.0f, a) }, 1.2f);
        const auto tp = pivot.getPointOnCircumference (rad * 1.09f, a);
        g.drawText (db > 0 ? "+" + String ((int) db) : String ((int) db),
                    Rectangle<float> (28.0f, 10.0f).withCentre (tp), Justification::centred);
    }

    g.setColour (ZC::white);
    g.setFont (ZFonts::bold (9.5f, 0.12f));
    g.drawText ("OUTPUT  dBFS", face.withTrimmedTop (face.getHeight() * 0.55f).withTrimmedBottom (4.0f), Justification::centred);

    // needle
    g.saveState();
    g.reduceClipRegion (face.toNearestInt());
    const float na = a0 + (a1 - a0) * needle;
    const auto tip = pivot.getPointOnCircumference (rad * 0.98f, na);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawLine ({ pivot.translated (1.5f, 1.5f), tip.translated (1.5f, 1.5f) }, 1.8f);
    g.setColour (ZC::copperLite);
    g.drawLine ({ pivot, tip }, 1.6f);
    g.restoreState();

    // glass reflection
    g.setColour (Colours::white.withAlpha (0.04f));
    g.fillRoundedRectangle (face.withHeight (face.getHeight() * 0.4f), 3.0f);
}

// =============================================================================
//  Editor
// =============================================================================
ParamKnob* ZujkaEditor::knob (const String& id, const String& label, std::function<String (float)> f, bool bipolar)
{
    auto* k = knobs.add (new ParamKnob (proc.apvts, id, label, std::move (f), bipolar));
    k->slider.onPopup = [this, id, k] { showParamMenu (id, &k->slider); };
    k->slider.setTooltip (label + "  (right-click: MIDI learn)");
    panel.addAndMakeVisible (k);
    byID[id] = &k->slider;
    return k;
}

ZToggle* ZujkaEditor::toggle (const String& id, const String& text)
{
    auto* t = toggles.add (new ZToggle());
    t->setButtonText (text);
    t->onPopup = [this, id, t] { showParamMenu (id, t); };
    buttonAtt.push_back (std::make_unique<APVTS::ButtonAttachment> (proc.apvts, id, *t));
    panel.addAndMakeVisible (t);
    byID[id] = t;
    return t;
}

ZCombo* ZujkaEditor::combo (const String& id)
{
    auto* c = combos.add (new ZCombo());
    if (auto* p = dynamic_cast<AudioParameterChoice*> (proc.apvts.getParameter (id)))
        c->addItemList (p->choices, 1);
    c->onPopup = [this, id, c] { showParamMenu (id, c); };
    comboAtt.push_back (std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, id, *c));
    panel.addAndMakeVisible (c);
    byID[id] = c;
    return c;
}

ZujkaEditor::ZujkaEditor (ZujkaProcessor& p)
    : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);
    panel.setLookAndFeel (&lnf);
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, baseW, baseH);

    // PERFORMANCE
    knob (ID::level,   "LEVEL",   fmt::dB);
    knob (ID::pitch,   "PITCH",   fmt::semis, true);
    knob (ID::attack,  "ATTACK",  fmt::time);
    knob (ID::release, "RELEASE", fmt::time);
    knob (ID::outGain, "OUT GAIN", fmt::dB, true);
    toggle (ID::trigger, "TRIGGER");
    combo (ID::sync);
    // VOICE
    knob (ID::glide, "GLIDE", fmt::time);
    knob (ID::bend,  "BEND",  fmt::bendSt);
    knob (ID::velo,  "VELOCITY", fmt::pct);
    knob (ID::drift, "DRIFT", fmt::pct);
    toggle (ID::midiPitch, "M>PITCH");
    toggle (ID::midiCut,   "M>CUT");
    combo (ID::polyMode);
    combo (ID::voices);
    // SEQUENCER
    knob (ID::seqRate,  "RATE",  fmt::rate);
    knob (ID::seqGlide, "GLIDE", fmt::pct);
    knob (ID::fuzzy,    "FUZZY", fmt::pct);
    toggle (ID::seqOn, "SEQ");
    combo (ID::seqMode);
    combo (ID::seqDiv);
    panel.addAndMakeVisible (randomBtn);
    randomBtn.setTooltip ("Randomise sequence: mutes, mode and glide");
    randomBtn.onClick = [this] { proc.randomiseSequence(); };
    // FILTER
    knob (ID::cutoff, "CUTOFF", fmt::hz);
    knob (ID::reso,   "RESONANCE", fmt::pct);
    knob (ID::fDrive, "DRIVE", fmt::pct);
    knob (ID::tone,   "TONE", fmt::pct);
    combo (ID::fType);
    // TRIP
    knob (ID::tripSpeed, "SPEED", fmt::rate);
    knob (ID::tripFuzzy, "FUZZY", fmt::pct);
    knob (ID::tripCut,   "> CUTOFF", fmt::bip, true);
    knob (ID::tripRes,   "> RESO", fmt::bip, true);
    combo (ID::tripMode);
    // CRUSHER / COLOUR
    knob (ID::bits,     "BITS", fmt::bits);
    knob (ID::downs,    "DOWNSAMPLE", fmt::down);
    knob (ID::crushMix, "MIX", fmt::pct);
    knob (ID::warmth,   "WARMTH", fmt::pct);
    knob (ID::width,    "WIDTH", fmt::pct);
    // SCANNER
    combo (ID::bank);
    dial.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    dial.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    dial.setMouseDragSensitivity (360);
    dial.setPopupMenuEnabled (false);
    dial.onPopup = [this] { showParamMenu (ID::scan, &dial); };
    dial.setTooltip ("SCAN: crossfades the 8 sounds of the bank (right-click: MIDI learn)");
    scanAtt = std::make_unique<APVTS::SliderAttachment> (proc.apvts, ID::scan, dial);
    panel.addAndMakeVisible (dial);
    byID[ID::scan] = &dial;

    for (int i = 0; i < 8; ++i)
    {
        auto* s = slots.add (new SlotLabel (proc, i));
        s->setTooltip ("Click: mute   Shift+click: solo   Alt+click: move dial here");
        panel.addAndMakeVisible (s);
    }
    panel.addAndMakeVisible (meter);

    // presets & size
    for (int i = 0; i < proc.getNumPrograms(); ++i) presetBox.addItem (proc.getProgramName (i), i + 1);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, dontSendNotification);
    presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
    panel.addAndMakeVisible (presetBox);

    const int sizes[] = { 50, 75, 100, 125, 150, 200 };
    for (int i = 0; i < 6; ++i) sizeBox.addItem (String (sizes[i]) + " %", sizes[i]);
    sizeBox.onChange = [this] { setScale ((float) sizeBox.getSelectedId() / 100.0f); };
    panel.addAndMakeVisible (sizeBox);

    layout();

    setResizable (true, true);
    setResizeLimits (baseW / 2, baseH / 2, baseW * 2, baseH * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseW / (double) baseH);

    const float s = jlimit (0.5f, 2.0f, proc.uiScale.load());
    setSize (roundToInt (baseW * s), roundToInt (baseH * s));
    timerCallback();
    startTimerHz (30);
}

ZujkaEditor::~ZujkaEditor()
{
    stopTimer();
    panel.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void ZujkaEditor::setScale (float s)
{
    s = jlimit (0.5f, 2.0f, s);
    setSize (roundToInt (baseW * s), roundToInt (baseH * s));
}

void ZujkaEditor::resized()
{
    const float s = (float) getWidth() / (float) baseW;
    panel.setTransform (AffineTransform::scale (s));
    proc.uiScale.store (s);
    sizeBox.setSelectedId (roundToInt (s * 100.0f), dontSendNotification);
    if (sizeBox.getSelectedId() == 0) sizeBox.setText (String (roundToInt (s * 100.0f)) + " %", dontSendNotification);
}

// -----------------------------------------------------------------------------
void ZujkaEditor::layout()
{
    modules.clear();
    const int top = 16, rowH = 186;

    auto mod = [this] (const String& title, Rectangle<int> r) { modules.push_back ({ title, r }); return r.reduced (8, 6); };

    auto header = [] (Rectangle<int> inner) { return inner.removeFromTop (24); };

    // place knobs evenly in the area below the header
    auto row = [this] (Rectangle<int> area, std::initializer_list<const char*> ids, int cells)
    {
        area.removeFromTop (30);
        const int cw = area.getWidth() / cells;
        int i = 0;
        for (auto* id : ids)
        {
            for (auto* k : knobs)
                if (k->paramID == id)
                    k->setBounds (area.getX() + i * cw + 2, area.getY() + 4, cw - 4, jmin (area.getHeight() - 4, cw + 26));
            ++i;
        }
    };

    auto headerRight = [] (Rectangle<int> h, std::initializer_list<std::pair<Component*, int>> comps)
    {
        h = h.withSizeKeepingCentre (h.getWidth(), 22);
        for (auto it = std::rbegin (comps); it != std::rend (comps); ++it)
        {
            it->first->setBounds (h.removeFromRight (it->second));
            h.removeFromRight (6);
        }
    };

    logoArea  = { 30, top, 180, baseH - 2 * top };
    titleArea = { 1390, top, 180, baseH - 2 * top };

    // ---- left block -----------------------------------------------------------
    {
        auto m = mod ("PERFORMANCE", { 210, top, 390, rowH });
        headerRight (header (m), { { byID[ID::trigger], 92 }, { byID[ID::sync], 70 } });
        row (m, { ID::level, ID::pitch, ID::attack, ID::release, ID::outGain }, 5);
    }
    {
        auto m = mod ("VOICE", { 210, top + rowH, 390, rowH });
        headerRight (header (m), { { byID[ID::polyMode], 72 }, { byID[ID::voices], 92 } });
        row (m, { ID::glide, ID::bend, ID::velo, ID::drift }, 5);
        auto cell = m.withTrimmedTop (30).removeFromRight (m.getWidth() / 5).reduced (2, 0);
        byID[ID::midiPitch]->setBounds (cell.getX(), cell.getY() + 14, cell.getWidth(), 24);
        byID[ID::midiCut]->setBounds (cell.getX(), cell.getY() + 46, cell.getWidth(), 24);
    }
    {
        auto m = mod ("SEQUENCER", { 210, top + 2 * rowH, 390, rowH });
        headerRight (header (m), { { byID[ID::seqOn], 62 }, { byID[ID::seqMode], 70 }, { byID[ID::seqDiv], 66 } });
        row (m, { ID::seqRate, ID::seqGlide, ID::fuzzy }, 5);
        auto cell = m.withTrimmedTop (30).removeFromRight (m.getWidth() * 2 / 5).reduced (6, 0);
        randomBtn.setBounds (cell.getX() + (cell.getWidth() - 96) / 2, cell.getY() + 10, 96, 26);
        seqLedArea = { cell.getX(), cell.getY() + 50, cell.getWidth(), 34 };
    }

    // ---- centre: scanner ------------------------------------------------------
    {
        auto m = mod ("SCANNER", { 600, top, 390, rowH * 3 });
        headerRight (header (m), { { byID[ID::bank], 116 } });
        const Point<int> c (795, top + 210);
        dial.setBounds (Rectangle<int> (196, 196).withCentre (c));
        const auto rp = dial.getRotaryParameters();
        for (int i = 0; i < 8; ++i)
        {
            const float a = rp.startAngleRadians + (float) i / 7.0f * (rp.endAngleRadians - rp.startAngleRadians);
            const auto p = c.toFloat().getPointOnCircumference (146.0f, a);
            slots[i]->setBounds (Rectangle<int> (92, 24).withCentre (p.toInt()));
        }
        meter.setBounds (Rectangle<int> (250, 128).withCentre ({ 795, top + 446 }));
    }

    // ---- right block ----------------------------------------------------------
    {
        auto m = mod ("FILTER", { 990, top, 400, rowH });
        headerRight (header (m), { { byID[ID::fType], 84 } });
        row (m, { ID::cutoff, ID::reso, ID::fDrive, ID::tone }, 4);
    }
    {
        auto m = mod ("TRIP", { 990, top + rowH, 400, rowH });
        auto h = header (m);
        headerRight (h, { { byID[ID::tripMode], 104 } });
        tripLedArea = { h.getRight() - 104 - 6 - 20, h.getCentreY() - 7, 14, 14 };
        row (m, { ID::tripSpeed, ID::tripFuzzy, ID::tripCut, ID::tripRes }, 4);
    }
    {
        auto m = mod ("CRUSHER", { 990, top + 2 * rowH, 240, rowH });
        row (m, { ID::bits, ID::downs, ID::crushMix }, 3);
    }
    {
        auto m = mod ("COLOUR", { 1230, top + 2 * rowH, 160, rowH });
        row (m, { ID::warmth, ID::width }, 2);
    }

    // ---- right column ---------------------------------------------------------
    presetBox.setBounds (titleArea.getX() + 14, top + 262, titleArea.getWidth() - 28, 26);
    sizeBox.setBounds   (titleArea.getX() + 14, top + 330, titleArea.getWidth() - 28, 26);
}

// -----------------------------------------------------------------------------
// Outline of the fiftyONE3 mark, traced from the 1932 x 1932 logo artwork.
static Path logoPath (Rectangle<float> r)
{
    static const float pts[][2] = { { 316, 605 }, { 540, 478 }, { 960, 478 }, { 1775, 893 }, { 1152, 893 },
                                    { 1152, 1520 }, { 316, 1105 } };
    Path p;
    for (int i = 0; i < 7; ++i)
    {
        const float x = r.getX() + (pts[i][0] - 300.0f) / 1490.0f * r.getWidth();
        const float y = r.getY() + (pts[i][1] - 470.0f) / 1060.0f * r.getHeight() * 0.71f + r.getHeight() * 0.14f;
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    p.closeSubPath();
    return p;
}

static void drawBranch (Graphics& g, Random& rnd, Point<float> a, float angle, float len, float thick, int depth)
{
    const auto b = a.getPointOnCircumference (len, angle);
    g.drawLine ({ a, b }, thick);
    if (depth <= 0) return;
    const int kids = 2 + rnd.nextInt (2);
    for (int k = 0; k < kids; ++k)
        drawBranch (g, rnd, a.getPointOnCircumference (len * (0.5f + 0.5f * rnd.nextFloat()), angle),
                    angle + (rnd.nextFloat() - 0.5f) * 1.4f, len * (0.55f + 0.2f * rnd.nextFloat()), thick * 0.62f, depth - 1);
}

static void drawLogoFill (Graphics& g, Rectangle<float> r)
{
   #if ZUJKA_HAS_LOGO
    static const Image logo = ImageCache::getFromMemory (ZujkaBinary::logo_png, ZujkaBinary::logo_pngSize);
    if (logo.isValid())
    {
        // same mapping as logoPath(): artwork pixel -> panel coordinates
        const float w = r.getWidth();
        g.drawImage (logo, { r.getX() - 300.0f / 1490.0f * w, r.getY() + 0.14f * w - 470.0f * 0.71f / 1060.0f * w,
                             1932.0f / 1490.0f * w, 1932.0f / 1490.0f * w }, RectanglePlacement::stretchToFit);
        return;
    }
   #endif
    // procedural stand-in: pale sky seen through bare branches
    ColourGradient sky (Colour (0xffe9e9e9), r.getX(), r.getY(), Colour (0xff8e9094), r.getRight(), r.getBottom(), false);
    g.setGradientFill (sky);
    g.fillRect (r);
    Random rnd (513);
    g.setColour (Colour (0xff0c0c0d));
    const auto c = r.getCentre().translated (-8.0f, 4.0f);
    for (int i = 0; i < 9; ++i)
        drawBranch (g, rnd, c, MathConstants<float>::twoPi * (float) i / 9.0f + rnd.nextFloat() * 0.3f, r.getWidth() * 0.22f, 4.0f, 5);
    g.fillEllipse (Rectangle<float> (22.0f, 22.0f).withCentre (c));
}

static void drawScrew (Graphics& g, Point<float> c, float r)
{
    g.setColour (ZC::recess);
    g.fillRoundedRectangle (Rectangle<float> (r * 2.0f + 10.0f, r * 2.0f + 4.0f).withCentre (c), r + 2.0f);   // rack slot
    ColourGradient head (Colour (0xffb9bcc0), c.x - r * 0.5f, c.y - r * 0.6f, Colour (0xff55595e), c.x + r * 0.6f, c.y + r * 0.7f, false);
    g.setGradientFill (head);
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    g.setColour (Colours::black.withAlpha (0.55f));
    g.drawLine (c.x - r * 0.65f, c.y - r * 0.25f, c.x + r * 0.65f, c.y + r * 0.25f, 1.6f);
    g.drawLine (c.x - r * 0.25f, c.y + r * 0.65f, c.x + r * 0.25f, c.y - r * 0.65f, 1.6f);
}

void ZujkaEditor::Panel::paint (Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    // anthracite front plate with fine brushed finish
    ColourGradient bg (ZC::panelLight, 0.0f, 0.0f, ZC::panel, 0.0f, bounds.getHeight(), false);
    g.setGradientFill (bg);
    g.fillAll();
    Random rnd (51);
    for (int y = 0; y < (int) bounds.getHeight(); y += 2)
    {
        g.setColour (Colours::white.withAlpha (rnd.nextFloat() * 0.018f));
        g.fillRect (0.0f, (float) y, bounds.getWidth(), 1.0f);
    }

    // rack ears
    for (float x : { 0.0f, bounds.getWidth() - 30.0f })
    {
        g.setColour (ZC::panelDark);
        g.fillRect (x, 0.0f, 30.0f, bounds.getHeight());
        g.setColour (Colours::black.withAlpha (0.4f));
        g.fillRect (x < 1.0f ? 29.0f : x, 0.0f, 1.0f, bounds.getHeight());
        for (float y : { 34.0f, bounds.getHeight() * 0.5f, bounds.getHeight() - 34.0f })
            drawScrew (g, { x + 15.0f, y }, 6.0f);
    }

    // modules: engraved frames and titles
    for (auto& m : ed.modules)
    {
        auto r = m.r.toFloat().reduced (4.0f);
        g.setColour (Colours::black.withAlpha (0.16f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (Colours::black.withAlpha (0.55f));
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        g.setColour (Colours::white.withAlpha (0.05f));
        g.drawRoundedRectangle (r.translated (0.0f, 1.0f), 4.0f, 1.0f);

        g.setColour (ZC::white);
        g.setFont (ZFonts::bold (13.0f, 0.14f));
        g.drawText (m.title, r.reduced (10.0f, 6.0f).removeFromTop (24.0f), Justification::centredLeft);
        g.setColour (ZC::copper.withAlpha (0.8f));
        const float tw = GlyphArrangement::getStringWidth (ZFonts::bold (13.0f, 0.14f), m.title);
        g.fillRect (r.getX() + 10.0f, r.getY() + 28.0f, tw, 1.5f);
    }

    // ---- logo column ----------------------------------------------------------
    {
        auto la = ed.logoArea.toFloat();
        const Point<float> c (la.getCentreX(), la.getY() + 96.0f);
        // fiftyONE3 emblem (silhouette of the logo, filled with the photo or a procedural forest)
        const auto lr = Rectangle<float> (150.0f, 150.0f).withCentre (c.translated (0.0f, 6.0f));
        g.saveState();
        g.reduceClipRegion (logoPath (lr));
        drawLogoFill (g, lr);
        g.restoreState();
        // "fiftyONE³" – Montserrat ExtraBold, tight tracking
        const auto f = ZFonts::bold (31.0f, -0.055f);
        const auto fs = ZFonts::bold (17.0f, 0.0f);
        const String name ("fiftyONE");
        const float w1 = GlyphArrangement::getStringWidth (f, name);
        const float w2 = GlyphArrangement::getStringWidth (fs, "3");
        const float x0 = la.getCentreX() - (w1 + w2 + 1.0f) * 0.5f;
        const float baseY = la.getY() + 196.0f;
        g.setColour (ZC::white);
        g.setFont (f);
        g.drawSingleLineText (name, roundToInt (x0), roundToInt (baseY));
        g.setFont (fs);
        g.drawSingleLineText ("3", roundToInt (x0 + w1 + 1.0f), roundToInt (baseY - 13.0f));

        g.setColour (ZC::line);
        g.fillRect (la.getX() + 20.0f, la.getY() + 222.0f, la.getWidth() - 40.0f, 1.0f);

        g.setColour (ZC::whiteDim);
        g.setFont (ZFonts::bold (9.5f, 0.2f));
        g.drawText ("MODEL ZS-4U", la.withTrimmedTop (232.0f).withHeight (14.0f), Justification::centred);
        g.drawText ("NOISE INSTRUMENT", la.withTrimmedTop (248.0f).withHeight (14.0f), Justification::centred);

        // MIDI-learn hint
        g.setFont (ZFonts::medium (10.5f));
        g.setColour (ZC::whiteDim);
        g.drawFittedText ("Right-click any control\nfor MIDI LEARN.\nDouble-click: default.",
                          la.withTrimmedTop (400.0f).withHeight (60.0f).reduced (10.0f, 0.0f).toNearestInt(),
                          Justification::centred, 3);

        // power LED
        const Point<float> pl (la.getCentreX(), la.getBottom() - 46.0f);
        g.setColour (ZC::ledOn.withAlpha (0.25f));
        g.fillEllipse (Rectangle<float> (20.0f, 20.0f).withCentre (pl));
        g.setColour (ZC::ledOn);
        g.fillEllipse (Rectangle<float> (9.0f, 9.0f).withCentre (pl));
        g.setColour (ZC::white);
        g.setFont (ZFonts::bold (9.5f, 0.2f));
        g.drawText ("POWER", Rectangle<float> (la.getX(), pl.y + 10.0f, la.getWidth(), 14.0f), Justification::centred);
    }

    // ---- title column -----------------------------------------------------------
    {
        auto ta = ed.titleArea.toFloat().reduced (14.0f, 0.0f);
        g.setColour (ZC::white);
        g.setFont (ZFonts::bold (47.0f, -0.035f));
        g.drawText ("ZUJKA", ta.withY (ta.getY() + 30.0f).withHeight (54.0f), Justification::centredRight);
        g.drawText ("SINT",  ta.withY (ta.getY() + 78.0f).withHeight (54.0f), Justification::centredRight);
        g.setColour (ZC::copper);
        g.fillRect (ta.getX(), ta.getY() + 146.0f, ta.getWidth(), 2.0f);
        g.setFont (ZFonts::bold (9.5f, 0.2f));
        g.drawText ("NOISE INSTRUMENT", ta.withY (ta.getY() + 154.0f).withHeight (14.0f), Justification::centredRight);

        g.setColour (ZC::white);
        g.setFont (ZFonts::bold (11.0f, 0.14f));
        g.drawText ("PRESET", ta.withY (ta.getY() + 242.0f).withHeight (16.0f), Justification::centredLeft);
        g.drawText ("SIZE",   ta.withY (ta.getY() + 310.0f).withHeight (16.0f), Justification::centredLeft);

        // MIDI learn status
        const auto learning = ed.learningID;
        g.setFont (ZFonts::bold (10.5f, 0.1f));
        g.setColour (learning.isNotEmpty() ? ZC::ledOn : ZC::whiteDim);
        String msg = "MIDI LEARN: OFF";
        if (learning.isNotEmpty())
            if (auto* p = ed.proc.apvts.getParameter (learning))
                msg = "LEARN: MOVE A\nCONTROLLER FOR\n" + p->getName (24).toUpperCase();
        g.drawFittedText (msg, ta.withY (ta.getY() + 384.0f).withHeight (48.0f).toNearestInt(), Justification::centredLeft, 3);

        g.setColour (ZC::whiteDim.withAlpha (0.7f));
        g.setFont (ZFonts::medium (9.5f));
        g.drawFittedText ("VST3 / AU  -  v1.0", ta.withY (ta.getBottom() - 30.0f).withHeight (14.0f).toNearestInt(),
                          Justification::centredRight, 1);
    }

    // ---- sequencer step LEDs ----------------------------------------------------
    {
        auto a = ed.seqLedArea.toFloat();
        const float step = a.getWidth() / 8.0f;
        for (int i = 0; i < 8; ++i)
        {
            const Point<float> c (a.getX() + step * ((float) i + 0.5f), a.getY() + 10.0f);
            const bool on = ed.seqStep == i;
            if (on) { g.setColour (ZC::ledOn.withAlpha (0.3f)); g.fillEllipse (Rectangle<float> (16.0f, 16.0f).withCentre (c)); }
            g.setColour (on ? ZC::ledOn : Colour (0xff3d2a1f));
            g.fillEllipse (Rectangle<float> (8.0f, 8.0f).withCentre (c));
            g.setColour (ZC::whiteDim);
            g.setFont (ZFonts::bold (8.5f));
            g.drawText (String (i + 1), Rectangle<float> (step, 10.0f).withCentre ({ c.x, c.y + 13.0f }), Justification::centred);
        }
    }

    // ---- trip LED ---------------------------------------------------------------
    {
        const auto c = ed.tripLedArea.toFloat().getCentre();
        const float v = 0.5f + 0.5f * ed.tripVal;
        g.setColour (ZC::ledOn.withAlpha (0.08f + 0.3f * v));
        g.fillEllipse (Rectangle<float> (16.0f, 16.0f).withCentre (c));
        g.setColour (Colour (0xff3d2a1f).interpolatedWith (ZC::ledOn, v));
        g.fillEllipse (Rectangle<float> (8.0f, 8.0f).withCentre (c));
    }
}

// -----------------------------------------------------------------------------
void ZujkaEditor::showParamMenu (const String& id, Component* target)
{
    auto* param = proc.apvts.getParameter (id);
    if (param == nullptr) return;

    const int cc = proc.getMidiCCFor (id);
    PopupMenu m;
    m.addSectionHeader (param->getName (32).toUpperCase() + (cc >= 0 ? "   [CC " + String (cc) + "]" : ""));
    m.addItem (1, cc >= 0 ? "MIDI Learn (replace CC " + String (cc) + ")" : "MIDI Learn");
    m.addItem (2, "Clear MIDI assignment", cc >= 0);
    if (learningID.isNotEmpty()) m.addItem (5, "Cancel MIDI Learn");
    m.addSeparator();
    m.addItem (3, "Reset to default");
    m.addItem (4, "Clear ALL MIDI assignments");

    m.showMenuAsync (PopupMenu::Options().withTargetComponent (target),
        [this, id] (int r)
        {
            auto* p = proc.apvts.getParameter (id);
            if (r == 1)      { proc.startMidiLearn (id); learningID = id; }
            else if (r == 2) proc.clearMidiMapping (id);
            else if (r == 3 && p != nullptr)
            {
                p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture();
            }
            else if (r == 4) proc.clearAllMidiMappings();
            else if (r == 5) { proc.cancelMidiLearn(); }
            timerCallback();
            panel.repaint();
        });
}

void ZujkaEditor::timerCallback()
{
    // big dial live position
    const float live = proc.displayScan.load();
    const bool seqRun = proc.apvts.getRawParameterValue (ID::seqOn)->load() > 0.5f;
    if (std::abs (live - dial.livePos) > 0.003f || seqRun != dial.seqRunning)
    {
        dial.livePos = live; dial.seqRunning = seqRun; dial.repaint();
    }

    // slot names (bank) and activity
    const int bank = (int) proc.apvts.getRawParameterValue (ID::bank)->load();
    for (int i = 0; i < 8; ++i)
    {
        if (bank != lastBank) slots[i]->setName (zdsp::slotDef (bank, i).name);
        slots[i]->setActivity (proc.displaySlot[(size_t) i].load());
    }
    lastBank = bank;

    meter.setLevel (proc.displayOut.load());

    const int st = proc.displaySeqStep.load();
    if (st != seqStep) { seqStep = st; panel.repaint (seqLedArea.expanded (10)); }
    const float tv = proc.displayTrip.load();
    if (std::abs (tv - tripVal) > 0.01f) { tripVal = tv; panel.repaint (tripLedArea.expanded (6)); }

    // MIDI learn highlight
    const String nowLearning = proc.getLearningParamID();
    if (nowLearning != learningID || nowLearning.isNotEmpty())
    {
        for (auto& [id, comp] : byID)
        {
            const bool l = id == nowLearning;
            if ((bool) comp->getProperties().getWithDefault ("learning", false) != l)
            {
                comp->getProperties().set ("learning", l);
                comp->repaint();
            }
        }
        if (nowLearning != learningID)
        {
            learningID = nowLearning;
            panel.repaint (titleArea);
        }
    }

    if (presetBox.getSelectedId() != proc.getCurrentProgram() + 1)
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, dontSendNotification);
}
