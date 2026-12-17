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
    g.setFont (ZFonts::bold (12.0f, 0.05f));
    g.drawFittedText (label, 0, d + 1, getWidth(), 15, Justification::centred, 1, 0.7f);
    g.setColour (ZC::copperLite);
    g.setFont (ZFonts::medium (11.5f));
    g.drawFittedText (format ((float) slider.getValue()), 0, d + 16, getWidth(), 14, Justification::centred, 1, 0.7f);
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
    // no frame: only the name and an indicator lamp (lit while the sound is heard)
    auto r = getLocalBounds().toFloat();
    g.setFont (ZFonts::bold (13.0f, 0.04f));
    const float tw = jmin (r.getWidth() - 18.0f, GlyphArrangement::getStringWidth (g.getCurrentFont(), name) + 2.0f);
    const float total = tw + 14.0f;
    const float x0 = r.getCentreX() - total * 0.5f;
    const bool lampLeft = lampSide < 0.0f;
    const Rectangle<float> textR (lampLeft ? x0 + 14.0f : x0, r.getY(), tw, r.getHeight());
    const Point<float> lc (lampLeft ? x0 + 4.0f : x0 + tw + 10.0f, r.getCentreY());

    const float lit = muted ? 0.0f : jlimit (0.0f, 1.0f, activity * 1.4f);
    if (lit > 0.02f)
    {
        g.setColour (ZC::ledOn.withAlpha (0.35f * lit));
        g.fillEllipse (Rectangle<float> (15.0f, 15.0f).withCentre (lc));
    }
    g.setColour (Colour (0xff3d2a1f).interpolatedWith (ZC::ledOn, lit));
    g.fillEllipse (Rectangle<float> (8.0f, 8.0f).withCentre (lc));
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawEllipse (Rectangle<float> (8.0f, 8.0f).withCentre (lc), 0.8f);

    g.setColour (muted ? ZC::whiteDim.withAlpha (0.45f) : (isMouseOver() ? ZC::copperLite : ZC::white));
    g.drawFittedText (name, textR.toNearestInt(), lampLeft ? Justification::centredLeft : Justification::centredRight, 1, 0.6f);
    if (muted)
    {
        g.setColour (ZC::whiteDim.withAlpha (0.5f));
        g.fillRect (textR.getX(), textR.getCentreY(), tw, 1.2f);
    }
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

    // precision scale: 8 slot marks with numbers, 10 subdivisions each
    for (int i = 0; i <= 70; ++i)
    {
        const float v = (float) i / 10.0f;
        const bool major = i % 10 == 0, half = i % 5 == 0;
        const float a = angleFor (v);
        g.setColour (major ? ZC::white : ZC::whiteDim.withAlpha (half ? 0.7f : 0.38f));
        g.drawLine ({ c.getPointOnCircumference (R * (major ? 0.83f : (half ? 0.87f : 0.89f)), a),
                      c.getPointOnCircumference (R * 0.94f, a) }, major ? 2.2f : (half ? 1.2f : 0.8f));
    }

    // crossfade arc: shows the part of the scale that is sounding
    {
        const float a0 = angleFor (jmax (0.0f, std::floor (livePos))), a1 = angleFor (jmin (7.0f, std::floor (livePos) + 1.0f));
        Path arc; arc.addCentredArc (c.x, c.y, R * 0.965f, R * 0.965f, 0.0f, a0, a1, true);
        g.setColour (ZC::copper.withAlpha (0.35f));
        g.strokePath (arc, PathStrokeType (3.0f));
    }

    // set position (mouse / MIDI / automation): small white triangle on the rim
    const float setA = angleFor ((float) getValue());
    if (moving)
    {
        Path tri;
        tri.addTriangle (c.getPointOnCircumference (R * 0.80f, setA),
                         c.getPointOnCircumference (R * 0.73f, setA - 0.06f),
                         c.getPointOnCircumference (R * 0.73f, setA + 0.06f));
        g.setColour (ZC::white.withAlpha (0.85f));
        g.fillPath (tri);
    }

    // live position (scan seq / autopilot / fuzzy) – glowing copper marker
    const float la = angleFor (livePos);
    const auto lp = c.getPointOnCircumference (R * 0.915f, la);
    g.setColour (ZC::ledOn.withAlpha (0.25f));
    g.fillEllipse (Rectangle<float> (20.0f, 20.0f).withCentre (lp));
    g.setColour (ZC::ledOn);
    g.fillEllipse (Rectangle<float> (9.0f, 9.0f).withCentre (lp));

    const bool learning = (bool) getProperties().getWithDefault ("learning", false);
    ZujkaLookAndFeel::drawCopperKnob (g, c, R * 0.68f, moving ? la : setA, learning);

    // position read-out in the centre cap
    g.setColour (ZC::white.withAlpha (0.9f));
    g.setFont (ZFonts::bold (13.0f, 0.05f));
    g.drawText (String ((moving ? livePos : (float) getValue()) + 1.0f, 2), Rectangle<float> (70.0f, 18.0f).withCentre (c.translated (0.0f, R * 0.30f)), Justification::centred);
}

// =============================================================================
//  BpmBox
// =============================================================================
void BpmBox::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool learning = (bool) getProperties().getWithDefault ("learning", false);
    g.setColour (ZC::recess);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (invalid ? Colours::red : learning ? ZC::ledOn : (isMouseOverOrDragging() || isEditing() ? ZC::copper : ZC::line));
    g.drawRoundedRectangle (r, 3.0f, learning || invalid ? 1.6f : 1.0f);
    if (isEditing()) return;

    // while synced the DAW tempo is shown; otherwise the own tempo (this slider)
    const float bpm = hostTempo ? shownBpm : (float) getValue();
    g.setColour (hostTempo ? ZC::whiteDim : ZC::white);
    g.setFont (ZFonts::bold (16.0f));
    g.drawText (String (bpm, 1), r.withTrimmedRight (30.0f), Justification::centredRight);
    g.setColour (hostTempo ? ZC::whiteDim : ZC::copperLite);
    g.setFont (ZFonts::bold (9.0f, 0.1f));
    g.drawText (hostTempo ? "DAW" : "BPM", r.withTrimmedRight (4.0f), Justification::centredRight);
}

void BpmBox::resized()
{
    if (editor != nullptr) editor->setBounds (getLocalBounds().reduced (2));
}

void BpmBox::mouseDoubleClick (const MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) startEditing();
}

void BpmBox::startEditing()
{
    if (editor != nullptr) return;
    invalid = false;
    editor = std::make_unique<TextEditor>();
    editor->setJustification (Justification::centred);
    editor->setFont (ZFonts::bold (16.0f));
    editor->setInputRestrictions (6, "0123456789.,");
    editor->setColour (TextEditor::backgroundColourId, ZC::recess);
    editor->setColour (TextEditor::textColourId, ZC::white);
    editor->setColour (TextEditor::highlightColourId, ZC::copper.withAlpha (0.5f));
    editor->setColour (TextEditor::outlineColourId, Colours::transparentBlack);
    editor->setColour (TextEditor::focusedOutlineColourId, Colours::transparentBlack);
    editor->setColour (CaretComponent::caretColourId, ZC::ledOn);
    editor->setText (String (hostTempo ? shownBpm : (float) getValue(), 1), false);
    editor->selectAll();
    editor->onReturnKey = [this] { commit(); };
    editor->onEscapeKey = [this] { cancel(); };
    editor->onFocusLost = [this] { cancel(); };
    addAndMakeVisible (*editor);
    resized();
    editor->grabKeyboardFocus();
    repaint();
}

void BpmBox::commit()
{
    if (editor == nullptr) return;
    const String t = editor->getText().trim().replaceCharacter (',', '.');
    const bool numeric = t.isNotEmpty() && t.containsOnly ("0123456789.") && t.indexOfChar ('.') == t.lastIndexOfChar ('.')
                         && t != ".";
    if (! numeric) { invalid = true; repaint(); editor->selectAll(); return; }   // stay in edit mode, red frame
    const double bpm = jlimit (30.0, 300.0, t.getDoubleValue());               // valid BPM range
    invalid = false;
    auto* ed = editor.release();
    MessageManager::callAsync ([ed] { delete ed; });    // never delete the editor inside its own callback
    ed->setVisible (false);
    if (onTempoEntered) onTempoEntered (bpm);
    repaint();
}

void BpmBox::cancel()
{
    if (editor == nullptr) return;
    invalid = false;
    auto* ed = editor.release();
    ed->setVisible (false);
    MessageManager::callAsync ([ed] { delete ed; });
    repaint();
}

void BpmBox::testType (const String& text, bool pressEnter)
{
    startEditing();
    if (editor == nullptr) return;
    editor->setText (text, false);
    if (pressEnter) commit(); else cancel();
}

// =============================================================================
//  ADSR display
// =============================================================================
AdsrDisplay::AdsrDisplay (APVTS& st)
    : a (st.getRawParameterValue (ID::attack)), d (st.getRawParameterValue (ID::decay)),
      s (st.getRawParameterValue (ID::sustain)), r (st.getRawParameterValue (ID::release))
{
    setInterceptsMouseClicks (false, false);
}

void AdsrDisplay::refresh()
{
    const float na = a->load(), nd = d->load(), ns = s->load(), nr = r->load();
    if (std::abs (na - ca) + std::abs (nd - cd) + std::abs (ns - cs) + std::abs (nr - cr) > 1.0e-6f) { ca = na; cd = nd; cs = ns; cr = nr; repaint(); }
}

void AdsrDisplay::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (ZC::recess);
    g.fillRoundedRectangle (b, 4.0f);
    g.setColour (ZC::line);
    g.drawRoundedRectangle (b.reduced (0.5f), 4.0f, 1.0f);
    for (int i = 1; i < 4; ++i)
    {
        g.setColour (Colours::white.withAlpha (0.04f));
        g.fillRect (b.getX() + b.getWidth() * (float) i / 4.0f, b.getY() + 3.0f, 1.0f, b.getHeight() - 6.0f);
    }

    auto area = b.reduced (7.0f, 9.0f);
    // time axis is compressed (log) so that 1 ms and 10 s both stay readable
    auto seg = [] (float t) { return std::log1p (t * 40.0f); };
    const float ta = seg (ca), td = seg (cd), tr = seg (cr), hold = seg (0.25f);
    const float scale = area.getWidth() / jmax (0.001f, ta + td + hold + tr);
    const float x0 = area.getX(), yb = area.getBottom(), yt = area.getY();
    const float susY = yb - cs * area.getHeight();
    const float xa = x0 + ta * scale, xd = xa + td * scale, xs = xd + hold * scale, xr = xs + tr * scale;

    Path p;
    p.startNewSubPath (x0, yb);
    p.quadraticTo (x0 + (xa - x0) * 0.35f, yt, xa, yt);                 // RC attack
    p.quadraticTo (xa + (xd - xa) * 0.25f, susY, xd, susY);             // RC decay
    p.lineTo (xs, susY);
    p.quadraticTo (xs + (xr - xs) * 0.25f, yb, xr, yb);                 // RC release
    Path fill (p); fill.lineTo (x0, yb); fill.closeSubPath();
    g.setColour (ZC::copper.withAlpha (0.18f));
    g.fillPath (fill);
    g.setColour (ZC::copperLite);
    g.strokePath (p, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));

    g.setColour (ZC::whiteDim);
    g.setFont (ZFonts::bold (8.5f, 0.1f));
    g.drawText ("A", Rectangle<float> (x0, yb - 1.0f, jmax (8.0f, xa - x0), 10.0f), Justification::centred);
    g.drawText ("D", Rectangle<float> (xa, yb - 1.0f, jmax (8.0f, xd - xa), 10.0f), Justification::centred);
    g.drawText ("S", Rectangle<float> (xd, yb - 1.0f, xs - xd, 10.0f), Justification::centred);
    g.drawText ("R", Rectangle<float> (xs, yb - 1.0f, jmax (8.0f, xr - xs), 10.0f), Justification::centred);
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

    const float rad = jmin (face.getHeight(), face.getWidth() * 0.56f);
    const Point<float> pivot (face.getCentreX(), face.getBottom() + rad * 0.22f);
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
//  16-step sequencer
// =============================================================================
static void beginIfNeeded (juce::RangedAudioParameter* p, bool& touched)
{
    if (! touched) { p->beginChangeGesture(); touched = true; }
}

StepBarRow::StepBarRow (APVTS& s, std::function<String (int)> idFor, bool bip,
                        std::function<String (float)> fmt, std::array<std::atomic<float>*, 16> g)
    : gates (g), bipolar (bip), format (std::move (fmt))
{
    for (int i = 0; i < 16; ++i) params[(size_t) i] = s.getParameter (idFor (i));
    cache.fill (-1.0f);
    setMouseCursor (MouseCursor::CrosshairCursor);
}

void StepBarRow::refresh()
{
    bool changed = false;
    for (int i = 0; i < 16; ++i)
    {
        const float v = params[(size_t) i]->getValue() + (gates[(size_t) i]->load() > 0.5f ? 0.0f : 10.0f);
        if (std::abs (v - cache[(size_t) i]) > 1.0e-4f) { cache[(size_t) i] = v; changed = true; }
    }
    if (changed) repaint();
}

void StepBarRow::paint (Graphics& g)
{
    const float cw = (float) getWidth() / 16.0f, h = (float) getHeight();
    for (int i = 0; i < 16; ++i)
    {
        auto r = Rectangle<float> (cw * (float) i, 0.0f, cw, h).reduced (3.0f, 0.0f);
        const bool on = gates[(size_t) i]->load() > 0.5f;
        g.setColour (ZC::recess.withAlpha (0.85f));
        g.fillRoundedRectangle (r, 2.0f);

        const float v = params[(size_t) i]->getValue();
        Rectangle<float> bar;
        if (bipolar)
        {
            const float mid = r.getCentreY();
            const float y = r.getY() + (1.0f - v) * r.getHeight();
            bar = Rectangle<float> (r.getX() + 2.0f, jmin (mid, y), r.getWidth() - 4.0f, jmax (2.0f, std::abs (y - mid)));
            g.setColour (ZC::line);
            g.fillRect (r.getX(), mid - 0.5f, r.getWidth(), 1.0f);
        }
        else
        {
            const float bh = v * (r.getHeight() - 4.0f);
            bar = Rectangle<float> (r.getX() + 2.0f, r.getBottom() - 2.0f - bh, r.getWidth() - 4.0f, bh);
        }
        g.setColour (on ? ZC::copper : ZC::copper.withAlpha (0.28f));
        g.fillRoundedRectangle (bar, 1.5f);
        g.setColour (on ? ZC::copperLite : ZC::copperLite.withAlpha (0.3f));
        g.fillRect (bar.getX(), bipolar && v < 0.5f ? bar.getBottom() - 2.0f : bar.getY(), bar.getWidth(), 2.0f);

        g.setColour (on ? ZC::white : ZC::whiteDim.withAlpha (0.5f));
        g.setFont (ZFonts::bold (9.5f));
        g.drawFittedText (format (params[(size_t) i]->convertFrom0to1 (v)),
                          r.withHeight (14.0f).translated (0.0f, 2.0f).toNearestInt(), Justification::centred, 1, 0.6f);
    }
}

void StepBarRow::setFromMouse (Point<float> p)
{
    const int i = stepAt (p.x);
    const float v = jlimit (0.0f, 1.0f, 1.0f - p.y / (float) getHeight());
    beginIfNeeded (params[(size_t) i], touched[(size_t) i]);
    params[(size_t) i]->setValueNotifyingHost (v);
    refresh();
}

void StepBarRow::mouseDown (const MouseEvent& e) { touched.fill (false); setFromMouse (e.position); }
void StepBarRow::mouseDrag (const MouseEvent& e) { setFromMouse (e.position); }
void StepBarRow::mouseUp (const MouseEvent&)
{
    for (int i = 0; i < 16; ++i) if (touched[(size_t) i]) params[(size_t) i]->endChangeGesture();
    touched.fill (false);
}
void StepBarRow::mouseDoubleClick (const MouseEvent& e)
{
    auto* p = params[(size_t) stepAt (e.position.x)];
    p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture();
    refresh();
}

StepGateRow::StepGateRow (APVTS& s)
{
    for (int i = 0; i < 16; ++i) params[(size_t) i] = s.getParameter (ID::stGate (i));
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void StepGateRow::refresh()
{
    bool changed = false;
    for (int i = 0; i < 16; ++i)
    {
        const bool v = params[(size_t) i]->getValue() > 0.5f;
        if (v != cache[(size_t) i]) { cache[(size_t) i] = v; changed = true; }
    }
    if (changed) repaint();
}

void StepGateRow::paint (Graphics& g)
{
    const float cw = (float) getWidth() / 16.0f;
    for (int i = 0; i < 16; ++i)
    {
        auto r = Rectangle<float> (cw * (float) i, 0.0f, cw, (float) getHeight()).reduced (4.0f, 2.0f);
        const bool on = params[(size_t) i]->getValue() > 0.5f;
        const bool inLen = i < numSteps;
        g.setColour (on ? ZC::gateOn : ZC::recess);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (i == playStep ? ZC::ledOn : ZC::line);
        g.drawRoundedRectangle (r, 3.0f, i == playStep ? 2.0f : 1.0f);
        if (! inLen) { g.setColour (ZC::panel.withAlpha (0.6f)); g.fillRoundedRectangle (r, 3.0f); }
    }
}

void StepGateRow::apply (int step)
{
    auto* p = params[(size_t) step];
    if ((p->getValue() > 0.5f) == paintState) return;
    if (! touched[(size_t) step]) { p->beginChangeGesture(); touched[(size_t) step] = true; }
    p->setValueNotifyingHost (paintState ? 1.0f : 0.0f);
    refresh();
}

void StepGateRow::mouseDown (const MouseEvent& e)
{
    touched.fill (false);
    const int i = jlimit (0, 15, (int) (e.position.x / ((float) getWidth() / 16.0f)));
    paintState = params[(size_t) i]->getValue() < 0.5f;
    apply (i);
}
void StepGateRow::mouseDrag (const MouseEvent& e)
{
    apply (jlimit (0, 15, (int) (e.position.x / ((float) getWidth() / 16.0f))));
}
void StepGateRow::mouseUp (const MouseEvent&)
{
    for (int i = 0; i < 16; ++i) if (touched[(size_t) i]) params[(size_t) i]->endChangeGesture();
    touched.fill (false);
}

static std::array<std::atomic<float>*, 16> gatePtrs (ZujkaProcessor& p)
{
    std::array<std::atomic<float>*, 16> g {};
    for (int i = 0; i < 16; ++i) g[(size_t) i] = p.apvts.getRawParameterValue (ID::stGate (i));
    return g;
}

StepSeqPanel::StepSeqPanel (ZujkaProcessor& p)
    : gates (p.apvts),
      vol   (p.apvts, [] (int i) { return ID::stVol (i); }, false,
             [] (float v) { return String (roundToInt (v * 100.0f)); }, gatePtrs (p)),
      pitch (p.apvts, [] (int i) { return ID::stPitch (i); }, true,
             [] (float v) { const int s = roundToInt (v); return (s > 0 ? "+" : "") + String (s); }, gatePtrs (p)),
      dur   (p.apvts, [] (int i) { return ID::stDur (i); }, false,
             [] (float v) { return String (roundToInt (v * 100.0f)) + "%"; }, gatePtrs (p)),
      proc (p)
{
    setOpaque (true);
    for (auto* c : std::initializer_list<Component*> { &gates, &vol, &pitch, &dur, &rate, &steps, &rnd, &clear, &close })
        addAndMakeVisible (c);

    rate.addItemList (Choices::stRate, 1);
    steps.addItemList (Choices::stSteps, 1);
    rateAtt  = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, ID::stRate, rate);
    stepsAtt = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, ID::stSteps, steps);
    swing = std::make_unique<ParamKnob> (p.apvts, ID::stSwing, "SWING", [] (float v) { return String (roundToInt (v * 100.0f)) + " %"; });
    addAndMakeVisible (*swing);

    rnd.setTooltip ("Random pattern");
    clear.setTooltip ("Clear all steps");
    close.setTooltip ("Close (the sequencer keeps playing)");
    rnd.onClick   = [this] { proc.randomisePattern(); update(); };
    clear.onClick = [this] { proc.clearPattern(); update(); };
    close.onClick = [this] { if (onClose) onClose(); };
}

void StepSeqPanel::resized()
{
    auto b = getLocalBounds();
    auto head = b.removeFromTop (70).reduced (14, 10);
    close.setBounds (head.removeFromRight (30).withSizeKeepingCentre (30, 26));
    head.removeFromRight (10);
    clear.setBounds (head.removeFromRight (70).withSizeKeepingCentre (70, 26));
    head.removeFromRight (8);
    rnd.setBounds (head.removeFromRight (60).withSizeKeepingCentre (60, 26));
    head.removeFromRight (14);
    swing->setBounds (head.removeFromRight (64).withTrimmedTop (-6).withHeight (66));
    head.removeFromRight (10);
    steps.setBounds (head.removeFromRight (64).withTrimmedTop (18).withHeight (24));
    head.removeFromRight (8);
    rate.setBounds (head.removeFromRight (78).withTrimmedTop (18).withHeight (24));

    grid = getLocalBounds().withTrimmedTop (78).withTrimmedLeft (86).withTrimmedRight (16).withTrimmedBottom (14);
    auto g = grid;
    g.removeFromTop (18);                             // step numbers
    gates.setBounds (g.removeFromTop (34));
    g.removeFromTop (12);
    const int h = (g.getHeight() - 24) / 3;
    vol.setBounds (g.removeFromTop (h));   g.removeFromTop (12);
    pitch.setBounds (g.removeFromTop (h)); g.removeFromTop (12);
    dur.setBounds (g.removeFromTop (h));
}

void StepSeqPanel::update()
{
    const int st = proc.displayStep.load();
    const int n = (int) proc.apvts.getRawParameterValue (ID::stSteps)->load() + 1;
    if (st != playStep || n != numSteps)
    {
        playStep = st; numSteps = n;
        gates.playStep = st; gates.numSteps = n;
        gates.repaint();
        repaint (grid);
    }
    gates.refresh(); vol.refresh(); pitch.refresh(); dur.refresh();
}

void StepSeqPanel::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (ZC::panel);
    g.fillRect (r);
    auto fr = r.reduced (4.0f);
    g.setColour (Colours::black.withAlpha (0.25f));
    g.fillRoundedRectangle (fr, 4.0f);
    g.setColour (ZC::copper.withAlpha (0.7f));
    g.drawRoundedRectangle (fr, 4.0f, 1.2f);

    // title
    g.setColour (ZC::white);
    g.setFont (ZFonts::bold (16.0f, 0.14f));
    g.drawText ("SEQUENCER", Rectangle<float> (18.0f, 14.0f, 220.0f, 24.0f), Justification::centredLeft);
    g.setColour (ZC::copperLite);
    g.setFont (ZFonts::bold (10.0f, 0.2f));
    g.drawText ("16 STEP  -  VOLUME / PITCH / LENGTH", Rectangle<float> (18.0f, 38.0f, 300.0f, 14.0f), Justification::centredLeft);
    g.setColour (ZC::white);
    g.setFont (ZFonts::bold (10.0f, 0.14f));
    g.drawText ("RATE",  rate.getBounds().translated (0, -16).withHeight (14).toFloat(), Justification::centredLeft);
    g.drawText ("STEPS", steps.getBounds().translated (0, -16).withHeight (14).toFloat(), Justification::centredLeft);

    // beat groups, playhead column and step numbers
    const float cw = (float) grid.getWidth() / 16.0f;
    for (int i = 0; i < 16; ++i)
    {
        auto col = Rectangle<float> ((float) grid.getX() + cw * (float) i, (float) grid.getY(), cw, (float) grid.getHeight());
        if ((i / 4) % 2 == 1) { g.setColour (Colours::white.withAlpha (0.025f)); g.fillRect (col); }
        if (i == playStep)    { g.setColour (ZC::ledOn.withAlpha (0.12f)); g.fillRect (col); }
        g.setColour (i == playStep ? ZC::ledOn : (i < numSteps ? ZC::whiteDim : ZC::whiteDim.withAlpha (0.3f)));
        g.setFont (ZFonts::bold (10.0f));
        g.drawText (String (i + 1), col.withHeight (16.0f), Justification::centred);
    }

    // row labels
    g.setColour (ZC::white);
    g.setFont (ZFonts::bold (11.0f, 0.12f));
    auto label = [&] (const Component& c, const String& t)
    { g.drawText (t, Rectangle<float> (14.0f, (float) c.getY(), 70.0f, (float) c.getHeight()), Justification::centredLeft); };
    label (gates, "STEP");
    label (vol, "VOLUME");
    label (pitch, "PITCH");
    label (dur, "LENGTH");
    g.setColour (ZC::whiteDim);
    g.setFont (ZFonts::medium (9.0f));
    g.drawText ("+24", Rectangle<float> (14.0f, (float) pitch.getY(), 60.0f, 12.0f), Justification::centredLeft);
    g.drawText ("-24", Rectangle<float> (14.0f, (float) pitch.getBottom() - 12.0f, 60.0f, 12.0f), Justification::centredLeft);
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

Component* ZujkaEditor::getControlFor (const String& id) const
{
    auto it = byID.find (id);
    return it != byID.end() ? it->second : nullptr;
}

ZujkaEditor::ZujkaEditor (ZujkaProcessor& p)
    : AudioProcessorEditor (p), proc (p), adsr (p.apvts)
{
    setLookAndFeel (&lnf);
    panel.setLookAndFeel (&lnf);
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, baseW, baseH);

    // ---- left column: big mode switches -------------------------------------------
    autopilotBtn = toggle (ID::autopilot, "AUTOPILOT");
    autopilotBtn->setTooltip ("AUTOPILOT: self-oscillation + the big dial moves by itself (settings in the AUTOPILOT section)");
    autopilotBtn->getProperties().set ("big", true);

    randomBtn.param = proc.apvts.getParameter (ID::randomMode);
    randomBtn.setButtonText ("RANDOM");
    randomBtn.getProperties().set ("big", true);
    randomBtn.getProperties().set ("noOnOff", true);
    randomBtn.setTooltip ("RANDOM: press for a new random sound. It stays until you press again - SAVE keeps it as a preset");
    randomBtn.onPopup = [this] { showParamMenu (ID::randomMode, &randomBtn); };
    panel.addAndMakeVisible (randomBtn);
    byID[ID::randomMode] = &randomBtn;

    stepSeqBtn = toggle (ID::stOn, "SEQUENCER");
    stepSeqBtn->setTooltip ("SEQUENCER: 16-step sequencer (volume, pitch, length per step)");
    stepSeqBtn->getProperties().set ("big", true);
    stepSeqBtn->getProperties().set ("noOnOff", true);
    panel.addAndMakeVisible (stepEditBtn);
    stepEditBtn.setTooltip ("Open the 16-step sequencer");

    syncBtn = toggle (ID::tempoSync, "SYNC");
    syncBtn->setTooltip ("SYNC TEMPO: ON = follow the DAW tempo, OFF = use your own tempo");
    syncBtn->getProperties().set ("big", true);
    syncBtn->getProperties().set ("noOnOff", true);
    bpmBox.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    bpmBox.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    bpmBox.setMouseDragSensitivity (400);
    bpmBox.setPopupMenuEnabled (false);
    bpmBox.setTooltip ("Own tempo: drag or scroll, DOUBLE-CLICK to type a BPM value (ENTER = OK, ESC = cancel)");
    bpmBox.onPopup = [this] { showParamMenu (ID::tempo, &bpmBox); };
    bpmAtt = std::make_unique<APVTS::SliderAttachment> (proc.apvts, ID::tempo, bpmBox);
    bpmBox.setDoubleClickReturnValue (false, 120.0);
    bpmBox.onValueChange = [this] { bpmBox.repaint(); };
    bpmBox.onTempoEntered = [this] (double bpm)
    {
        if (auto* t = proc.apvts.getParameter (ID::tempo))
        { t->beginChangeGesture(); t->setValueNotifyingHost (t->convertTo0to1 ((float) bpm)); t->endChangeGesture(); }
        // a typed tempo is your own tempo: SYNC goes off so it is really used
        if (auto* s = proc.apvts.getParameter (ID::tempoSync); s != nullptr && s->getValue() > 0.5f)
        { s->beginChangeGesture(); s->setValueNotifyingHost (0.0f); s->endChangeGesture(); }
    };
    panel.addAndMakeVisible (bpmBox);
    byID[ID::tempo] = &bpmBox;

    // ---- PERFORMANCE / ENVELOPE / VOICE / SCAN SEQ ----------------------------------
    knob (ID::level,   "LEVEL",   fmt::dB);
    knob (ID::pitch,   "PITCH",   fmt::semis, true);
    knob (ID::outGain, "OUT GAIN", fmt::dB, true);
    toggle (ID::trigger, "TRIGGER");
    combo (ID::sync);
    knob (ID::attack,  "ATTACK",  fmt::time);
    knob (ID::decay,   "DECAY",   fmt::time);
    knob (ID::sustain, "SUSTAIN", fmt::pct);
    knob (ID::release, "RELEASE", fmt::time);
    panel.addAndMakeVisible (adsr);
    knob (ID::glide, "GLIDE", fmt::time);
    knob (ID::bend,  "BEND",  fmt::bendSt);
    knob (ID::velo,  "VELOCITY", fmt::pct);
    knob (ID::drift, "DRIFT", fmt::pct);
    toggle (ID::midiPitch, "M>PITCH");
    toggle (ID::midiCut,   "M>CUT");
    combo (ID::polyMode);
    combo (ID::voices);
    knob (ID::seqRate,  "RATE",  fmt::rate);
    knob (ID::seqGlide, "GLIDE", fmt::pct);
    knob (ID::fuzzy,    "FUZZY", fmt::pct);
    toggle (ID::seqOn, "SEQ");
    combo (ID::seqMode);
    combo (ID::seqDiv);
    panel.addAndMakeVisible (randomSeqBtn);
    randomSeqBtn.setTooltip ("Randomise the scan sequence: mutes, mode and glide");
    randomSeqBtn.onClick = [this] { proc.randomiseSequence(); };

    // ---- FILTER / TRIP / CRUSHER / COLOUR ------------------------------------------
    knob (ID::cutoff, "CUTOFF", fmt::hz);
    knob (ID::reso,   "RESONANCE", fmt::pct);
    knob (ID::fDrive, "DRIVE", fmt::pct);
    knob (ID::tone,   "TONE", fmt::pct);
    combo (ID::fType);
    knob (ID::tripSpeed, "SPEED", fmt::rate);
    knob (ID::tripFuzzy, "FUZZY", fmt::pct);
    knob (ID::tripCut,   "> CUTOFF", fmt::bip, true);
    knob (ID::tripRes,   "> RESO", fmt::bip, true);
    combo (ID::tripMode);
    knob (ID::bits,     "BITS", fmt::bits);
    knob (ID::downs,    "DOWN", fmt::down);
    knob (ID::crushMix, "MIX", fmt::pct);
    knob (ID::clip,     "CLIP", fmt::pct);
    knob (ID::warmth,   "WARMTH", fmt::pct);
    knob (ID::width,    "WIDTH", fmt::pct);

    // ---- AUTOPILOT ----------------------------------------------------------------
    knob (ID::apDepth,    "DEPTH",    fmt::pct)->slider.setTooltip ("How far AUTOPILOT moves the big dial (right-click: MIDI learn)");
    knob (ID::apSpeed,    "SPEED",    fmt::rate)->slider.setTooltip ("How fast AUTOPILOT moves the big dial (right-click: MIDI learn)");
    knob (ID::apFeedback, "FEEDBACK", fmt::pct)->slider.setTooltip ("Self-oscillation: loop gain of the feedback circuit (right-click: MIDI learn)");
    toggle (ID::apEvents, "EVENTS")->setTooltip ("AUTOPILOT also plays notes in time with the tempo");

    // ---- ARPEGGIATOR --------------------------------------------------------------
    toggle (ID::arpOn, "ARP")->setTooltip ("Arpeggiator: plays the held keys as a pattern and sends the notes to MIDI OUT");
    toggle (ID::arpHold, "HOLD")->setTooltip ("Keeps the chord after you release the keys");
    toggle (ID::arpSync, "SYNC")->setTooltip ("ON: locked to the DAW bar grid while it plays. OFF: starts with the first key");
    combo (ID::arpRate); combo (ID::arpDir); combo (ID::arpOct); combo (ID::arpLen);
    knob (ID::arpGate,  "GATE",  fmt::pct);
    knob (ID::arpSwing, "SWING", fmt::pct);
    knob (ID::arpVel,   "VELOCITY", [] (float v) { return v <= 0.001f ? String ("PLAYED") : String (roundToInt (v * 127.0f)); });

    // ---- MIDI ---------------------------------------------------------------------
    combo (ID::midiInCh)->setTooltip ("MIDI IN channel (OMNI = all channels)");
    toggle (ID::midiOut, "MIDI OUT")->setTooltip ("Send the notes of ARP / SEQUENCER / AUTOPILOT to the DAW");
    combo (ID::midiOutCh)->setTooltip ("MIDI OUT channel");
    learnBtn.setClickingTogglesState (true);
    learnBtn.setTooltip ("MIDI LEARN: click a control, then move a knob on your MIDI controller. Right-click removes. Click again to finish.");
    learnBtn.onClick = [this] { setLearnMode (learnBtn.getToggleState()); };
    learnBtn.getProperties().set ("learnButton", true);
    panel.addAndMakeVisible (learnBtn);

    // ---- SCANNER ------------------------------------------------------------------
    combo (ID::bank);
    dial.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    dial.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    dial.setMouseDragSensitivity (600);           // big dial = fine resolution
    dial.setVelocityBasedMode (false);
    dial.setScrollWheelEnabled (true);
    dial.setPopupMenuEnabled (false);
    dial.held = &proc.dialHeld;
    dial.onPopup = [this] { showParamMenu (ID::scan, &dial); };
    dial.setTooltip ("SCAN: crossfades the 8 sounds of the bank. Hold it to take over from AUTOPILOT. Right-click: MIDI learn");
    scanAtt = std::make_unique<APVTS::SliderAttachment> (proc.apvts, ID::scan, dial);
    if (auto* sp = proc.apvts.getParameter (ID::scan)) dial.setDoubleClickReturnValue (true, sp->convertFrom0to1 (sp->getDefaultValue()));
    panel.addAndMakeVisible (dial);
    byID[ID::scan] = &dial;

    for (int i = 0; i < 8; ++i)
    {
        auto* s = slots.add (new SlotLabel (proc, i));
        s->setTooltip ("Click: mute   Shift+click: solo   Alt+click: move the dial here");
        panel.addAndMakeVisible (s);
        byID[ID::mute (i)] = s;                       // MIDI learn / validation: the slot is the mute switch
    }
    panel.addAndMakeVisible (meter);

    // ---- presets & size -----------------------------------------------------------
    presetBox.beforePopup = [this] { rebuildPresetList(); };
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id <= 0) return;
        if (id < 1000) proc.setCurrentProgram (id - 1);
        else if (isPositiveAndBelow (id - 1000, userPresets.size())) proc.loadUserPreset (userPresets[id - 1000]);
        timerCallback();
    };
    presetBox.setTooltip ("Factory and user presets");
    panel.addAndMakeVisible (presetBox);
    rebuildPresetList();
    saveBtn.setTooltip ("Save the current sound (also a RANDOM one) as a user preset");
    saveBtn.onClick = [this] { savePresetDialog(); };
    panel.addAndMakeVisible (saveBtn);

    const int sizes[] = { 50, 75, 100, 125, 150, 200 };
    for (int i = 0; i < 6; ++i) sizeBox.addItem (String (sizes[i]) + " %", sizes[i]);
    sizeBox.onChange = [this] { setScale ((float) sizeBox.getSelectedId() / 100.0f); };
    sizeBox.setTooltip ("GUI size");
    panel.addAndMakeVisible (sizeBox);

    // ---- 16-step sequencer panel (covers the centre + right blocks) -----------------
    stepPanel = std::make_unique<StepSeqPanel> (proc);
    stepPanel->onClose = [this] { stepPanel->setVisible (false); };
    stepPanel->rate.onPopup  = [this] { showParamMenu (ID::stRate, &stepPanel->rate); };
    stepPanel->steps.onPopup = [this] { showParamMenu (ID::stSteps, &stepPanel->steps); };
    stepPanel->swing->slider.onPopup = [this] { showParamMenu (ID::stSwing, &stepPanel->swing->slider); };
    byID[ID::stRate] = &stepPanel->rate; byID[ID::stSteps] = &stepPanel->steps; byID[ID::stSwing] = &stepPanel->swing->slider;
    panel.addChildComponent (*stepPanel);
    stepEditBtn.onClick = [this] { stepPanel->setVisible (! stepPanel->isVisible()); stepPanel->toFront (false); overlay.toFront (false); };
    lastStOn = false;   // panel opens automatically if the sequencer is on

    panel.addChildComponent (overlay);

    layout();

    setResizable (true, true);
    setResizeLimits (baseW / 2, baseH / 2, baseW * 2, baseH * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseW / (double) baseH);

    // first start: as big as the screen allows (max 100 %), afterwards the saved size
    float s = proc.uiScale.load();
    if (s <= 0.0f)
    {
        s = 1.0f;
        if (auto* d = Desktop::getInstance().getDisplays().getPrimaryDisplay())
            s = jmin (1.0f, 0.94f * (float) d->userBounds.getWidth() / (float) baseW,
                            0.86f * (float) d->userBounds.getHeight() / (float) baseH);
    }
    s = jlimit (0.5f, 2.0f, s);
    setSize (roundToInt (baseW * s), roundToInt (baseH * s));
    timerCallback();
    startTimerHz (30);
}

ZujkaEditor::~ZujkaEditor()
{
    stopTimer();
    if (learnMode) proc.cancelMidiLearn();
    proc.dialHeld = false;
    saveWindow.reset();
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
//  presets
// -----------------------------------------------------------------------------
void ZujkaEditor::rebuildPresetList()
{
    presetBox.clear (dontSendNotification);
    presetBox.addSectionHeading ("FACTORY");
    for (int i = 0; i < proc.getNumPrograms(); ++i) presetBox.addItem (proc.getProgramName (i), i + 1);
    userPresets = proc.getUserPresets();
    if (! userPresets.isEmpty())
    {
        presetBox.addSeparator();
        presetBox.addSectionHeading ("USER");
        for (int j = 0; j < userPresets.size(); ++j) presetBox.addItem (userPresets[j].getFileNameWithoutExtension(), 1000 + j);
    }
    // show the current name again (with * if it was changed)
    const String name = proc.getPresetName();
    if (proc.presetModified.load()) { presetBox.setText (name + " *", dontSendNotification); return; }
    if (proc.getProgramName (proc.getCurrentProgram()) == name) { presetBox.setSelectedId (proc.getCurrentProgram() + 1, dontSendNotification); return; }
    for (int j = 0; j < userPresets.size(); ++j)
        if (userPresets[j].getFileNameWithoutExtension() == name) { presetBox.setSelectedId (1000 + j, dontSendNotification); return; }
    presetBox.setText (name, dontSendNotification);
}

void ZujkaEditor::savePresetDialog()
{
    String suggestion = proc.getPresetName();
    if (suggestion == "RANDOM") suggestion = "RANDOM " + Time::getCurrentTime().formatted ("%H%M%S");
    saveWindow = std::make_unique<AlertWindow> ("SAVE PRESET", "Name of the preset:", MessageBoxIconType::NoIcon, this);
    saveWindow->setLookAndFeel (&lnf);
    saveWindow->addTextEditor ("name", suggestion);
    saveWindow->addButton ("SAVE", 1, KeyPress (KeyPress::returnKey));
    saveWindow->addButton ("CANCEL", 0, KeyPress (KeyPress::escapeKey));
    saveWindow->enterModalState (true, ModalCallbackFunction::create ([this] (int r)
    {
        if (r == 1 && saveWindow != nullptr)
            if (proc.saveUserPreset (saveWindow->getTextEditorContents ("name")))
                rebuildPresetList();
        if (saveWindow != nullptr) saveWindow->setLookAndFeel (nullptr);
        saveWindow.reset();
    }), false);
}

// -----------------------------------------------------------------------------
//  MIDI LEARN mode
// -----------------------------------------------------------------------------
void ZujkaEditor::setLearnMode (bool on)
{
    learnMode = on;
    learnBtn.setToggleState (on, dontSendNotification);
    overlay.setBounds (panel.getLocalBounds());
    overlay.setVisible (on);
    overlay.toFront (false);
    if (! on) proc.cancelMidiLearn();
    panel.repaint();
}

static bool visibleIn (const Component* c, const Component* root)
{
    for (; c != nullptr && c != root; c = c->getParentComponent())
        if (! c->isVisible()) return false;
    return c == root;
}

Component* ZujkaEditor::controlAt (Point<int> pos, String& idOut) const
{
    const bool stepVisible = stepPanel != nullptr && stepPanel->isVisible();
    const bool inStep = stepVisible && stepPanel->getBounds().contains (pos);
    Component* best = nullptr;
    int bestArea = INT_MAX;
    for (auto& [id, comp] : byID)
    {
        if (! visibleIn (comp, &panel) || ! ZujkaProcessor::isLearnable (id)) continue;
        const bool stepChild = stepPanel != nullptr && stepPanel->isParentOf (comp);
        if (stepChild != inStep) continue;
        Component* hit = dynamic_cast<ParamKnob*> (comp->getParentComponent()) != nullptr ? comp->getParentComponent() : comp;
        const auto r = panel.getLocalArea (hit, hit->getLocalBounds());
        if (stepVisible && ! stepChild && r.intersects (stepPanel->getBounds())) continue;   // hidden under the panel
        if (r.contains (pos) && r.getWidth() * r.getHeight() < bestArea)
        { best = comp; bestArea = r.getWidth() * r.getHeight(); idOut = id; }
    }
    return best;
}

void ZujkaEditor::learnClick (Point<int> pos, bool rightClick)
{
    String id;
    if (controlAt (pos, id) == nullptr) return;
    if (rightClick) proc.clearMidiMapping (id);
    else            proc.startMidiLearn (id);
    timerCallback();
    overlay.repaint();
}

bool ZujkaEditor::LearnOverlay::hitTest (int x, int y)
{
    return ! ed.learnBtn.getBounds().contains (x, y);     // the MIDI LEARN button stays clickable
}

void ZujkaEditor::LearnOverlay::mouseDown (const MouseEvent& e)
{
    ed.learnClick (e.getPosition(), e.mods.isPopupMenu());
}

void ZujkaEditor::LearnOverlay::paint (Graphics& g)
{
    g.fillAll (Colours::black.withAlpha (0.42f));
    const bool stepVisible = ed.stepPanel != nullptr && ed.stepPanel->isVisible();
    for (auto& [id, comp] : ed.byID)
    {
        if (! visibleIn (comp, &ed.panel) || ! ZujkaProcessor::isLearnable (id)) continue;
        const bool stepChild = ed.stepPanel != nullptr && ed.stepPanel->isParentOf (comp);
        Component* hit = dynamic_cast<ParamKnob*> (comp->getParentComponent()) != nullptr ? comp->getParentComponent() : comp;
        auto r = ed.panel.getLocalArea (hit, hit->getLocalBounds()).toFloat().expanded (2.0f);
        if (stepVisible && ! stepChild && r.toNearestInt().intersects (ed.stepPanel->getBounds())) continue;

        const int cc = ed.proc.getMidiCCFor (id);
        const bool learning = id == ed.learningID;
        if (learning)       { g.setColour (ZC::ledOn.withAlpha (0.18f + 0.22f * pulse)); g.fillRoundedRectangle (r, 4.0f); }
        else if (cc >= 0)   { g.setColour (ZC::copper.withAlpha (0.14f)); g.fillRoundedRectangle (r, 4.0f); }
        g.setColour (learning ? ZC::ledOn : (cc >= 0 ? ZC::copperLite : ZC::whiteDim.withAlpha (0.55f)));
        g.drawRoundedRectangle (r, 4.0f, learning ? 2.2f : (cc >= 0 ? 1.5f : 1.0f));
        if (cc >= 0)
        {
            const String t = "CC " + String (cc);
            g.setFont (ZFonts::bold (10.0f));
            const float tw = GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 8.0f;
            auto tag = Rectangle<float> (r.getX(), r.getY() - 7.0f, tw, 14.0f);
            g.setColour (ZC::copper);
            g.fillRoundedRectangle (tag, 3.0f);
            g.setColour (ZC::recess);
            g.drawText (t, tag, Justification::centred);
        }
    }

    // status line
    String msg = "MIDI LEARN  -  CLICK A CONTROL";
    if (ed.learningID.isNotEmpty())
        if (auto* p = ed.proc.apvts.getParameter (ed.learningID))
            msg = "MOVE A MIDI CONTROLLER FOR:  " + p->getName (40).toUpperCase();
    g.setFont (ZFonts::bold (13.0f, 0.12f));
    const float w = GlyphArrangement::getStringWidth (g.getCurrentFont(), msg) + 40.0f;
    auto bar = Rectangle<float> (w, 26.0f).withCentre ({ (float) getWidth() * 0.5f, 15.0f });
    g.setColour (ZC::recess.withAlpha (0.95f));
    g.fillRoundedRectangle (bar, 5.0f);
    g.setColour (ZC::ledOn);
    g.drawRoundedRectangle (bar, 5.0f, 1.4f);
    g.drawText (msg, bar, Justification::centred);
}

// -----------------------------------------------------------------------------
void ZujkaEditor::layout()
{
    modules.clear();
    captions.clear();
    const int top = 16, rowH = 167;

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
    auto captioned = [this] (Component* c, const String& text, Rectangle<int> r)
    {
        captions.push_back ({ text, r.removeFromTop (14) });
        c->setBounds (r.withHeight (24));
    };

    // ---- left column: logo + big switches --------------------------------------
    logoArea = { 30, top, 200, baseH - 2 * top };
    const int bx = logoArea.getX() + 22, bw = logoArea.getWidth() - 44;
    autopilotBtn->setBounds (bx, top + 222, bw, 38);
    randomBtn.setBounds     (bx, top + 268, bw, 38);
    stepSeqBtn->setBounds   (bx, top + 314, bw - 44, 38);
    stepEditBtn.setBounds   (bx + bw - 40, top + 314, 40, 38);
    syncBtn->setBounds      (bx, top + 360, 66, 38);
    bpmBox.setBounds        (bx + 72, top + 360, bw - 72, 38);

    // ---- left block -----------------------------------------------------------
    const int lx = 230, lw = 410;
    {
        auto m = mod ("PERFORMANCE", { lx, top, lw, rowH });
        header (m);
        row (m, { ID::level, ID::pitch, ID::outGain }, 4);
        auto cell = m.withTrimmedTop (30).removeFromRight (m.getWidth() / 4).reduced (4, 0);
        byID[ID::trigger]->setBounds (cell.getX(), cell.getY() + 14, cell.getWidth(), 26);
        byID[ID::sync]->setBounds (cell.getX(), cell.getY() + 50, cell.getWidth(), 24);
    }
    {
        auto m = mod ("ENVELOPE", { lx, top + rowH, lw, rowH });
        header (m);
        row (m.withTrimmedRight (112), { ID::attack, ID::decay, ID::sustain, ID::release }, 4);
        adsr.setBounds (m.getRight() - 108, m.getY() + 36, 106, m.getHeight() - 44);
    }
    {
        auto m = mod ("VOICE", { lx, top + 2 * rowH, lw, rowH });
        headerRight (header (m), { { byID[ID::polyMode], 72 }, { byID[ID::voices], 92 } });
        row (m, { ID::glide, ID::bend, ID::velo, ID::drift }, 5);
        auto cell = m.withTrimmedTop (30).removeFromRight (m.getWidth() / 5).reduced (2, 0);
        byID[ID::midiPitch]->setBounds (cell.getX(), cell.getY() + 14, cell.getWidth(), 24);
        byID[ID::midiCut]->setBounds (cell.getX(), cell.getY() + 46, cell.getWidth(), 24);
    }
    {
        auto m = mod ("SCAN SEQ", { lx, top + 3 * rowH, lw, rowH });
        headerRight (header (m), { { byID[ID::seqOn], 62 }, { byID[ID::seqMode], 70 }, { byID[ID::seqDiv], 66 } });
        row (m, { ID::seqRate, ID::seqGlide, ID::fuzzy }, 5);
        auto cell = m.withTrimmedTop (30).removeFromRight (m.getWidth() * 2 / 5).reduced (6, 0);
        randomSeqBtn.setBounds (cell.getX() + (cell.getWidth() - 96) / 2, cell.getY() + 10, 96, 26);
        seqLedArea = { cell.getX(), cell.getY() + 50, cell.getWidth(), 34 };
    }

    // ---- centre: scanner (big dial) + autopilot ---------------------------------
    const int cx = 640, cw = 600;
    {
        auto m = mod ("SCANNER", { cx, top, cw, 4 * rowH - rowH });
        headerRight (header (m), { { byID[ID::bank], 124 } });
        const Point<int> c (cx + cw / 2, top + 262);
        dial.setBounds (Rectangle<int> (310, 310).withCentre (c));
        const auto rp = dial.getRotaryParameters();
        for (int i = 0; i < 8; ++i)
        {
            // labels follow the circle: lamp on the side facing the dial
            const float a = rp.startAngleRadians + (float) i / 7.0f * (rp.endAngleRadians - rp.startAngleRadians);
            const auto p = c.toFloat().getPointOnCircumference (174.0f, a);
            const bool left = p.x < (float) c.x;
            const int w = 112, h = 22;
            slots[i]->lampSide = left ? 1.0f : -1.0f;
            slots[i]->setBounds (left ? roundToInt (p.x) - w : roundToInt (p.x), roundToInt (p.y) - h / 2, w, h);
        }
    }
    {
        auto m = mod ("AUTOPILOT", { cx, top + 3 * rowH, cw, rowH });
        auto h = header (m);
        headerRight (h, { { byID[ID::apEvents], 92 } });
        selfOscLedArea = { h.getX() + 128, h.getY() + 2, 110, 20 };
        row (m, { ID::apDepth, ID::apSpeed, ID::apFeedback }, 3);
    }

    // ---- right block ----------------------------------------------------------
    const int rx = 1240, rw = 440;
    {
        auto m = mod ("FILTER", { rx, top, rw, rowH });
        headerRight (header (m), { { byID[ID::fType], 84 } });
        row (m, { ID::cutoff, ID::reso, ID::fDrive, ID::tone }, 4);
    }
    {
        auto m = mod ("TRIP", { rx, top + rowH, rw, rowH });
        auto h = header (m);
        headerRight (h, { { byID[ID::tripMode], 104 } });
        tripLedArea = { h.getRight() - 104 - 6 - 20, h.getCentreY() - 7, 14, 14 };
        row (m, { ID::tripSpeed, ID::tripFuzzy, ID::tripCut, ID::tripRes }, 4);
    }
    {
        auto m = mod ("CRUSHER", { rx, top + 2 * rowH, 288, rowH });
        row (m, { ID::bits, ID::downs, ID::crushMix, ID::clip }, 4);
    }
    {
        auto m = mod ("COLOUR", { rx + 288, top + 2 * rowH, rw - 288, rowH });
        row (m, { ID::warmth, ID::width }, 2);
    }
    {
        auto m = mod ("ARPEGGIATOR", { rx, top + 3 * rowH, rw, rowH });
        headerRight (header (m), { { byID[ID::arpOn], 66 }, { byID[ID::arpHold], 66 }, { byID[ID::arpSync], 66 } });
        auto body = m.withTrimmedTop (30);
        auto left = body.removeFromLeft (210);
        auto r1 = left.removeFromTop (left.getHeight() / 2), r2 = left;
        captioned (byID[ID::arpRate], "RATE",      r1.removeFromLeft (100).withTrimmedTop (4));
        captioned (byID[ID::arpDir],  "DIRECTION", r1.withTrimmedLeft (8).withTrimmedTop (4));
        captioned (byID[ID::arpOct],  "OCTAVES",   r2.removeFromLeft (100).withTrimmedTop (4));
        captioned (byID[ID::arpLen],  "LENGTH",    r2.withTrimmedLeft (8).withTrimmedTop (4));
        row (body.withY (m.getY()).withHeight (m.getHeight()), { ID::arpGate, ID::arpSwing, ID::arpVel }, 3);
    }

    // ---- right column: title, presets, MIDI, meter -------------------------------
    titleArea = { 1680, top, 190, baseH - 2 * top };
    const int tx = titleArea.getX() + 14, tw = titleArea.getWidth() - 28;
    presetBox.setBounds (tx, top + 204, tw, 28);
    saveBtn.setBounds   (tx, top + 238, 70, 24);
    sizeBox.setBounds   (tx + 78, top + 238, tw - 78, 24);
    learnBtn.setBounds  (tx, top + 288, tw, 38);
    captioned (byID[ID::midiInCh],  "MIDI IN",  { tx, top + 338, 92, 40 });
    byID[ID::midiOut]->setBounds   (tx, top + 392, 92, 26);
    byID[ID::midiOutCh]->setBounds (tx + 98, top + 393, tw - 98, 24);
    midiLedArea = { tx + 98, top + 352, tw - 98, 26 };
    meter.setBounds (tx - 4, top + 440, tw + 8, 132);

    if (stepPanel != nullptr) stepPanel->setBounds (cx, top, rx + rw - cx, 4 * rowH);
    overlay.setBounds (0, 0, baseW, baseH);
}

// -----------------------------------------------------------------------------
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

static void drawLamp (Graphics& g, Point<float> c, float lit, float size = 9.0f)
{
    if (lit > 0.02f)
    {
        g.setColour (ZC::ledOn.withAlpha (0.3f * lit));
        g.fillEllipse (Rectangle<float> (size * 2.0f, size * 2.0f).withCentre (c));
    }
    g.setColour (Colour (0xff3d2a1f).interpolatedWith (ZC::ledOn, lit));
    g.fillEllipse (Rectangle<float> (size, size).withCentre (c));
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
        g.setFont (ZFonts::bold (14.0f, 0.14f));
        g.drawText (m.title, r.reduced (10.0f, 6.0f).removeFromTop (24.0f), Justification::centredLeft);
        g.setColour (ZC::copper.withAlpha (0.8f));
        const float tw = GlyphArrangement::getStringWidth (ZFonts::bold (14.0f, 0.14f), m.title);
        g.fillRect (r.getX() + 10.0f, r.getY() + 28.0f, tw, 1.5f);
    }

    // small captions above combo boxes
    g.setColour (ZC::white);
    g.setFont (ZFonts::bold (10.0f, 0.14f));
    for (auto& [text, r] : ed.captions)
        g.drawText (text, r.toFloat(), Justification::centredLeft);

    // ---- logo column (same mark and lettering as the CHESTITKA! pedal) ---------
    {
        auto la = ed.logoArea.toFloat();
        static const Image logo = ImageCache::getFromMemory (ZujkaBinary::logo_png, ZujkaBinary::logo_pngSize);
        const float logoH = 112.0f;
        const float labelBaseline = la.getY() + 194.0f;
        if (logo.isValid())
        {
            const float w = logoH * (float) logo.getWidth() / (float) logo.getHeight();
            Graphics::ScopedSaveState ss (g);
            g.setImageResamplingQuality (Graphics::highResamplingQuality);
            g.setOpacity (1.0f);
            g.drawImage (logo, Rectangle<float> (la.getCentreX() - w * 0.5f, labelBaseline - 28.0f - logoH, w, logoH),
                         RectanglePlacement::centred);
        }

        // fiftyONE³  ("fifty" regular, "ONE" bold, cube = raised copper 3)
        const auto fRegular = ZFonts::brandRegular (23.0f);
        const auto fBold    = ZFonts::brandBold (23.0f);
        const auto fCube    = ZFonts::brandBold (14.5f);
        const String sa ("fifty"), sb ("ONE"), sc ("3");
        const float wa = GlyphArrangement::getStringWidth (fRegular, sa);
        const float wb = GlyphArrangement::getStringWidth (fBold, sb);
        const float wc = GlyphArrangement::getStringWidth (fCube, sc);
        float x = la.getCentreX() - (wa + wb + 2.5f + wc) * 0.5f;
        g.setColour (ZC::silkscreen);
        g.setFont (fRegular); g.drawSingleLineText (sa, roundToInt (x), roundToInt (labelBaseline)); x += wa;
        g.setFont (fBold);    g.drawSingleLineText (sb, roundToInt (x), roundToInt (labelBaseline)); x += wb + 2.5f;
        g.setColour (ZC::copper);
        g.setFont (fCube);    g.drawSingleLineText (sc, roundToInt (x), roundToInt (labelBaseline - 10.0f));

        // power LED
        const Point<float> pl (la.getCentreX(), la.getBottom() - 46.0f);
        drawLamp (g, pl, 1.0f);
        g.setColour (ZC::white);
        g.setFont (ZFonts::bold (10.0f, 0.2f));
        g.drawText ("POWER", Rectangle<float> (la.getX(), pl.y + 10.0f, la.getWidth(), 14.0f), Justification::centred);
    }

    // ---- title column -----------------------------------------------------------
    {
        auto ta = ed.titleArea.toFloat().reduced (14.0f, 0.0f);
        g.setColour (ZC::white);
        g.setFont (ZFonts::bold (49.0f, -0.035f));
        g.drawText ("ZUJKA", ta.withY (ta.getY() + 26.0f).withHeight (56.0f), Justification::centredRight);
        g.drawText ("SINT",  ta.withY (ta.getY() + 76.0f).withHeight (56.0f), Justification::centredRight);
        g.setColour (ZC::copper);
        g.fillRect (ta.getX(), ta.getY() + 144.0f, ta.getWidth(), 2.0f);
        g.setFont (ZFonts::bold (10.0f, 0.2f));
        g.drawText ("NOISE INSTRUMENT", ta.withY (ta.getY() + 152.0f).withHeight (14.0f), Justification::centredRight);

        g.setColour (ZC::white);
        g.setFont (ZFonts::bold (11.0f, 0.14f));
        g.drawText ("PRESET", ta.withY (ta.getY() + 186.0f).withHeight (16.0f), Justification::centredLeft);

        // MIDI activity lamps
        auto ml = ed.midiLedArea.toFloat();
        g.setFont (ZFonts::bold (9.5f, 0.12f));
        drawLamp (g, { ml.getX() + 8.0f, ml.getCentreY() }, ed.inLed, 8.0f);
        g.setColour (ZC::whiteDim);
        g.drawText ("IN", Rectangle<float> (ml.getX() + 16.0f, ml.getY(), 22.0f, ml.getHeight()), Justification::centredLeft);
        drawLamp (g, { ml.getX() + 44.0f, ml.getCentreY() }, ed.outLed, 8.0f);
        g.setColour (ZC::whiteDim);
        g.drawText ("OUT", Rectangle<float> (ml.getX() + 52.0f, ml.getY(), 30.0f, ml.getHeight()), Justification::centredLeft);
    }

    // ---- autopilot self-oscillation lamp -----------------------------------------
    {
        auto r = ed.selfOscLedArea.toFloat();
        drawLamp (g, { r.getX() + 6.0f, r.getCentreY() }, ed.apLamp ? 1.0f : 0.0f);
        g.setColour (ed.apLamp ? ZC::white : ZC::whiteDim);
        g.setFont (ZFonts::bold (10.0f, 0.12f));
        g.drawText ("SELF-OSC", r.withTrimmedLeft (16.0f), Justification::centredLeft);
    }

    // ---- sequencer step LEDs ----------------------------------------------------
    {
        auto a = ed.seqLedArea.toFloat();
        const float step = a.getWidth() / 8.0f;
        for (int i = 0; i < 8; ++i)
        {
            const Point<float> c (a.getX() + step * ((float) i + 0.5f), a.getY() + 10.0f);
            drawLamp (g, c, ed.seqStep == i ? 1.0f : 0.0f, 8.0f);
            g.setColour (ZC::whiteDim);
            g.setFont (ZFonts::bold (8.5f));
            g.drawText (String (i + 1), Rectangle<float> (step, 10.0f).withCentre ({ c.x, c.y + 13.0f }), Justification::centred);
        }
    }

    // ---- trip LED ---------------------------------------------------------------
    drawLamp (g, ed.tripLedArea.toFloat().getCentre(), 0.5f + 0.5f * ed.tripVal, 8.0f);
}

// -----------------------------------------------------------------------------
void ZujkaEditor::showParamMenu (const String& id, Component* target)
{
    auto* param = proc.apvts.getParameter (id);
    if (param == nullptr) return;

    const int cc = proc.getMidiCCFor (id);
    PopupMenu m;
    m.addSectionHeader (param->getName (32).toUpperCase() + (cc >= 0 ? "   [CC " + String (cc) + "]" : ""));
    m.addItem (1, cc >= 0 ? "MIDI Learn (replace CC " + String (cc) + ")" : "MIDI Learn", ZujkaProcessor::isLearnable (id));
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
    // big dial: live position and whether something else is driving it
    const float live = proc.displayScan.load();
    const bool moving = proc.displayDialMoving.load();
    if (std::abs (live - dial.livePos) > 0.003f || moving != dial.moving)
    {
        dial.livePos = live; dial.moving = moving; dial.repaint();
    }

    // slot names (bank) and lamps
    const int bank = (int) proc.apvts.getRawParameterValue (ID::bank)->load();
    for (int i = 0; i < 8; ++i)
    {
        if (bank != lastBank) slots[i]->setName (zdsp::slotDef (bank, i).name);
        slots[i]->setActivity (proc.displaySlot[(size_t) i].load());
    }
    lastBank = bank;

    meter.setLevel (proc.displayOut.load());
    adsr.refresh();

    // 16-step sequencer: open the panel when it is switched on, keep it updated
    const bool stOn = proc.apvts.getRawParameterValue (ID::stOn)->load() > 0.5f;
    if (stOn && ! lastStOn) { stepPanel->setVisible (true); stepPanel->toFront (false); if (learnMode) overlay.toFront (false); }
    lastStOn = stOn;
    if (stepPanel->isVisible()) stepPanel->update();

    const float bpmNow = proc.displayBpm.load();
    const bool hostNow = proc.displayHostTempo.load();
    if (std::abs (bpmNow - bpmBox.shownBpm) > 0.05f || hostNow != bpmBox.hostTempo)
    {
        bpmBox.shownBpm = bpmNow; bpmBox.hostTempo = hostNow; bpmBox.repaint();
    }

    const int st = proc.displaySeqStep.load();
    if (st != seqStep) { seqStep = st; panel.repaint (seqLedArea.expanded (10)); }
    const float tv = proc.displayTrip.load();
    if (std::abs (tv - tripVal) > 0.01f) { tripVal = tv; panel.repaint (tripLedArea.expanded (6)); }
    const bool ap = proc.displayAutopilot.load();
    if (ap != apLamp) { apLamp = ap; panel.repaint (selfOscLedArea.expanded (8)); }

    // RANDOM button lamp: lit while pressed and briefly after each new configuration
    const int rf = proc.randomFlash.load();
    if (rf != lastRandomFlash) { lastRandomFlash = rf; randomLit = 9; }
    else if (randomLit > 0) --randomLit;
    const bool rOn = randomLit > 0 || proc.apvts.getRawParameterValue (ID::randomMode)->load() > 0.5f;
    if (rOn != randomBtn.getToggleState()) randomBtn.setToggleState (rOn, dontSendNotification);

    // MIDI activity lamps
    const int fi = proc.midiInFlash.load(), fo = proc.midiOutFlash.load();
    const float newIn  = fi != lastInFlash  ? 1.0f : inLed * 0.75f;
    const float newOut = fo != lastOutFlash ? 1.0f : outLed * 0.75f;
    lastInFlash = fi; lastOutFlash = fo;
    if (std::abs (newIn - inLed) > 0.02f || std::abs (newOut - outLed) > 0.02f || (newIn < 0.02f && inLed > 0.0f) || (newOut < 0.02f && outLed > 0.0f))
    {
        inLed = newIn < 0.02f ? 0.0f : newIn; outLed = newOut < 0.02f ? 0.0f : newOut;
        panel.repaint (midiLedArea.expanded (6));
    }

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
        if (nowLearning != learningID) { learningID = nowLearning; overlay.repaint(); }
    }
    if (learnMode)
    {
        overlay.pulse = 0.5f + 0.5f * std::sin ((float) Time::getMillisecondCounter() * 0.008f);
        overlay.repaint();
    }

    // preset name: "*" when changed; choosing the same preset again then reloads it
    if (! presetBox.isPopupActive())
    {
        const String name = proc.getPresetName();
        const bool mod = proc.presetModified.load();
        const String want = mod ? name + " *" : name;
        if (presetBox.getText() != want)
        {
            int match = 0;
            if (! mod)
            {
                if (proc.getProgramName (proc.getCurrentProgram()) == name) match = proc.getCurrentProgram() + 1;
                for (int j = 0; j < userPresets.size() && match == 0; ++j)
                    if (userPresets[j].getFileNameWithoutExtension() == name) match = 1000 + j;
            }
            if (match > 0) presetBox.setSelectedId (match, dontSendNotification);
            else           presetBox.setText (want, dontSendNotification);
        }
    }
}
