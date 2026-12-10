#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "gui/ZujkaLookAndFeel.h"

using APVTS = juce::AudioProcessorValueTreeState;

// ---- controls that open the MIDI-learn menu on right click ------------------------
struct PopupHook
{
    std::function<void()> onPopup;
    bool popupClick = false;
    bool handle (const juce::MouseEvent& e)
    {
        popupClick = e.mods.isPopupMenu();
        if (popupClick && onPopup) onPopup();
        return popupClick;
    }
};

struct ZSlider : juce::Slider, PopupHook
{
    void mouseDown (const juce::MouseEvent& e) override { if (! handle (e)) Slider::mouseDown (e); }
    void mouseDrag (const juce::MouseEvent& e) override { if (! popupClick) Slider::mouseDrag (e); }
    void mouseUp   (const juce::MouseEvent& e) override { if (! popupClick) Slider::mouseUp (e); popupClick = false; }
};

struct ZToggle : juce::ToggleButton, PopupHook
{
    void mouseDown (const juce::MouseEvent& e) override { if (! handle (e)) ToggleButton::mouseDown (e); }
    void mouseUp   (const juce::MouseEvent& e) override { if (! popupClick) ToggleButton::mouseUp (e); popupClick = false; }
};

struct ZCombo : juce::ComboBox, PopupHook
{
    void mouseDown (const juce::MouseEvent& e) override { if (! handle (e)) ComboBox::mouseDown (e); }
    void mouseUp   (const juce::MouseEvent& e) override { if (! popupClick) ComboBox::mouseUp (e); popupClick = false; }
};

// Knob with name + value read-out
class ParamKnob : public juce::Component
{
public:
    ParamKnob (APVTS&, const juce::String& paramID, const juce::String& label,
               std::function<juce::String (float)> fmt, bool bipolar = false);
    void paint (juce::Graphics&) override;
    void resized() override;

    ZSlider slider;
    juce::String paramID, label;
private:
    std::function<juce::String (float)> format;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

// One of the 8 sound slots around the big dial (click = mute, shift = solo)
class SlotLabel : public juce::Component, public juce::SettableTooltipClient
{
public:
    SlotLabel (ZujkaProcessor&, int index);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void setActivity (float a) { if (std::abs (a - activity) > 0.01f) { activity = a; repaint(); } }
    void setName (const juce::String& n) { if (n != name) { name = n; repaint(); } }
private:
    ZujkaProcessor& proc;
    int index;
    float activity = 0.0f;
    juce::String name;
    juce::ParameterAttachment attachment;
    bool muted = false;
};

class ScanDial : public ZSlider
{
public:
    void paint (juce::Graphics&) override;
    float livePos = 0.0f;
    bool seqRunning = false;
};

// Tempo read-out you can drag (own tempo) – shows the DAW tempo while SYNC is on.
class BpmBox : public ZSlider
{
public:
    void paint (juce::Graphics&) override;
    float shownBpm = 120.0f;
    bool hostTempo = false;
};

class VuMeter : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
    void setLevel (float peak);
private:
    float needle = 0.0f;
};

// ---- 16-step sequencer panel ----------------------------------------------------
// A row of 16 bars you draw with the mouse (volume / pitch / length).
class StepBarRow : public juce::Component
{
public:
    StepBarRow (APVTS&, std::function<juce::String (int)> idFor, bool bipolar,
                std::function<juce::String (float)> fmt, std::array<std::atomic<float>*, 16> gates);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void refresh();
private:
    void setFromMouse (juce::Point<float>);
    int stepAt (float x) const { return juce::jlimit (0, 15, (int) (x / ((float) getWidth() / 16.0f))); }
    std::array<juce::RangedAudioParameter*, 16> params {};
    std::array<std::atomic<float>*, 16> gates {};
    std::array<float, 16> cache {};
    std::array<bool, 16> touched {};
    bool bipolar;
    std::function<juce::String (float)> format;
};

// Row of 16 gate switches: click toggles, drag paints the same state.
class StepGateRow : public juce::Component
{
public:
    StepGateRow (APVTS&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void refresh();
    int playStep = -1, numSteps = 16;
private:
    void apply (int step);
    std::array<juce::RangedAudioParameter*, 16> params {};
    std::array<bool, 16> cache {}, touched {};
    bool paintState = true;
};

class StepSeqPanel : public juce::Component
{
public:
    StepSeqPanel (ZujkaProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();                       // called from the editor timer while visible

    ZCombo rate, steps;
    std::unique_ptr<ParamKnob> swing;
    juce::TextButton rnd { "RND" }, clear { "CLEAR" }, close { "X" };
    std::function<void()> onClose;
private:
    ZujkaProcessor& proc;
    StepGateRow gates;
    StepBarRow vol, pitch, dur;
    std::unique_ptr<APVTS::ComboBoxAttachment> rateAtt, stepsAtt;
    int playStep = -1, numSteps = 16;
    juce::Rectangle<int> grid;
};

// -----------------------------------------------------------------------------
class ZujkaEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int baseW = 1600, baseH = 590;   // 19" x 4U ratio (~2.71 : 1)

    explicit ZujkaEditor (ZujkaProcessor&);
    ~ZujkaEditor() override;

    void paint (juce::Graphics&) override {}
    void resized() override;

private:
    class Panel : public juce::Component
    {
    public:
        explicit Panel (ZujkaEditor& e) : ed (e) {}
        void paint (juce::Graphics&) override;
        ZujkaEditor& ed;
    };

    void timerCallback() override;
    void layout();
    void showParamMenu (const juce::String& paramID, juce::Component* target);
    void setScale (float s);

    ParamKnob* knob (const juce::String& id, const juce::String& label, std::function<juce::String (float)> fmt, bool bipolar = false);
    ZToggle* toggle (const juce::String& id, const juce::String& text);
    ZCombo* combo (const juce::String& id);

    ZujkaProcessor& proc;
    ZujkaLookAndFeel lnf;
    Panel panel { *this };

    juce::OwnedArray<ParamKnob> knobs;
    juce::OwnedArray<ZToggle> toggles;
    juce::OwnedArray<ZCombo> combos;
    std::vector<std::unique_ptr<APVTS::ButtonAttachment>> buttonAtt;
    std::vector<std::unique_ptr<APVTS::ComboBoxAttachment>> comboAtt;
    std::unique_ptr<APVTS::SliderAttachment> scanAtt;

    std::map<juce::String, juce::Component*> byID;
    juce::OwnedArray<SlotLabel> slots;
    ScanDial dial;
    VuMeter meter;
    juce::TextButton randomBtn { "RND" };
    ZToggle* autopilotBtn = nullptr;
    ZToggle* randomBtnMode = nullptr;
    ZToggle* stepSeqBtn = nullptr;
    juce::TextButton stepEditBtn { "EDIT" };
    ZToggle* syncBtn = nullptr;
    BpmBox bpmBox;
    std::unique_ptr<APVTS::SliderAttachment> bpmAtt;
    std::unique_ptr<StepSeqPanel> stepPanel;
    bool lastStOn = false;
    juce::ComboBox presetBox, sizeBox;
    juce::String learningID;
    int lastBank = -1;

    struct Module { juce::String title; juce::Rectangle<int> r; };
    std::vector<Module> modules;
    juce::Rectangle<int> logoArea, titleArea, seqLedArea, tripLedArea;
    int seqStep = -1;
    float tripVal = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZujkaEditor)
};
