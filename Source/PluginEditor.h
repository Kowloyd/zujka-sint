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
    std::function<void()> beforePopup;
    void showPopup() override { if (beforePopup) beforePopup(); ComboBox::showPopup(); }
};

// Push button bound to a bool parameter that is high only while pressed (RANDOM).
// A press is a rising edge 0 -> 1 -> 0, exactly like a MIDI CC button or automation.
struct MomentaryButton : ZToggle
{
    juce::RangedAudioParameter* param = nullptr;
    MomentaryButton() { setClickingTogglesState (false); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (handle (e) || param == nullptr) return;
        param->beginChangeGesture(); param->setValueNotifyingHost (1.0f);
        setToggleState (true, juce::dontSendNotification);
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (! popupClick && param != nullptr) { param->setValueNotifyingHost (0.0f); param->endChangeGesture(); }
        popupClick = false;
    }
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

// One of the 8 sound names around the big dial: name + indicator lamp
// (click = mute, shift = solo, alt = move the dial here)
class SlotLabel : public juce::Component, public juce::SettableTooltipClient
{
public:
    SlotLabel (ZujkaProcessor&, int index);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void setActivity (float a) { if (std::abs (a - activity) > 0.01f) { activity = a; repaint(); } }
    void setName (const juce::String& n) { if (n != name) { name = n; repaint(); } }
    bool isMuted() const { return muted; }
    float lampSide = -1.0f;       // -1: lamp left of the name, +1: right (towards the dial)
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
    void startedDragging() override { if (held != nullptr) held->store (true); }
    void stoppedDragging() override { if (held != nullptr) held->store (false); }
    void mouseUp (const juce::MouseEvent& e) override { ZSlider::mouseUp (e); if (held != nullptr) held->store (false); }
    std::atomic<bool>* held = nullptr;
    float livePos = 0.0f;
    bool moving = false;          // SCAN SEQ or AUTOPILOT drive the dial
};

// Tempo read-out: drag/scroll to change, DOUBLE-CLICK to type a BPM value
// (ENTER = confirm, ESC = cancel). Shows the DAW tempo while SYNC is on.
class BpmBox : public ZSlider
{
public:
    void paint (juce::Graphics&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void resized() override;
    void startEditing();
    bool isEditing() const { return editor != nullptr; }
    float shownBpm = 120.0f;
    bool hostTempo = false;
    std::function<void (double)> onTempoEntered;
    // for the test tool: type text and press ENTER / ESC
    void testType (const juce::String& text, bool pressEnter);
private:
    void commit();
    void cancel();
    std::unique_ptr<juce::TextEditor> editor;
    bool invalid = false;
};

class VuMeter : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
    void setLevel (float peak);
private:
    float needle = 0.0f;
};

// ADSR envelope display (reads the four parameters)
class AdsrDisplay : public juce::Component
{
public:
    explicit AdsrDisplay (APVTS&);
    void paint (juce::Graphics&) override;
    void refresh();
private:
    std::atomic<float> *a, *d, *s, *r;
    float ca = -1, cd = -1, cs = -1, cr = -1;
};

// ---- 16-step sequencer panel ----------------------------------------------------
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
    float shownValue (int i) const { const float c = cache[(size_t) i]; return c >= 9.5f ? c - 10.0f : c; }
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

class StepGateRow : public juce::Component
{
public:
    StepGateRow (APVTS&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void refresh();
    bool shownValue (int i) const { return cache[(size_t) i]; }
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
    StepGateRow gates;
    StepBarRow vol, pitch, dur;
private:
    ZujkaProcessor& proc;
    std::unique_ptr<APVTS::ComboBoxAttachment> rateAtt, stepsAtt;
    int playStep = -1, numSteps = 16;
    juce::Rectangle<int> grid;
};

// -----------------------------------------------------------------------------
class ZujkaEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int baseW = 1900, baseH = 700;   // 19" x 4U ratio (~2.71 : 1)

    explicit ZujkaEditor (ZujkaProcessor&);
    ~ZujkaEditor() override;

    void paint (juce::Graphics&) override {}
    void resized() override;

    // ---- used by the offline validation tool ----
    juce::Component* getControlFor (const juce::String& paramID) const;
    StepSeqPanel* getStepPanel() const { return stepPanel.get(); }
    BpmBox& getBpmBox() { return bpmBox; }
    void tick() { timerCallback(); }
    juce::String getPresetText() const { return presetBox.getText(); }
    void selectPresetItem (int itemId) { presetBox.setSelectedId (itemId, juce::sendNotificationSync); }
    void setLearnMode (bool);
    bool isLearnMode() const { return learnMode; }
    void learnClick (juce::Point<int> panelPos, bool rightClick);

private:
    class Panel : public juce::Component
    {
    public:
        explicit Panel (ZujkaEditor& e) : ed (e) {}
        void paint (juce::Graphics&) override;
        ZujkaEditor& ed;
    };

    // Covers the panel while MIDI LEARN is active: click a control, move a MIDI knob.
    class LearnOverlay : public juce::Component
    {
    public:
        explicit LearnOverlay (ZujkaEditor& e) : ed (e) { setInterceptsMouseClicks (true, false); }
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        bool hitTest (int x, int y) override;
        ZujkaEditor& ed;
        float pulse = 0.0f;
    };

    void timerCallback() override;
    void layout();
    void showParamMenu (const juce::String& paramID, juce::Component* target);
    void setScale (float s);
    void rebuildPresetList();
    void savePresetDialog();
    juce::Component* controlAt (juce::Point<int> panelPos, juce::String& idOut) const;

    ParamKnob* knob (const juce::String& id, const juce::String& label, std::function<juce::String (float)> fmt, bool bipolar = false);
    ZToggle* toggle (const juce::String& id, const juce::String& text);
    ZCombo* combo (const juce::String& id);

    ZujkaProcessor& proc;
    ZujkaLookAndFeel lnf;
    Panel panel { *this };
    LearnOverlay overlay { *this };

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
    AdsrDisplay adsr;
    juce::TextButton randomSeqBtn { "RND" };
    ZToggle* autopilotBtn = nullptr;
    MomentaryButton randomBtn;
    ZToggle* stepSeqBtn = nullptr;
    juce::TextButton stepEditBtn { "EDIT" };
    ZToggle* syncBtn = nullptr;
    BpmBox bpmBox;
    std::unique_ptr<APVTS::SliderAttachment> bpmAtt;
    std::unique_ptr<StepSeqPanel> stepPanel;
    bool lastStOn = false;
    ZCombo presetBox;
    juce::ComboBox sizeBox;
    juce::TextButton saveBtn { "SAVE" }, learnBtn { "MIDI LEARN" };
    juce::Array<juce::File> userPresets;
    juce::String learningID;
    bool learnMode = false;
    int lastBank = -1, lastRandomFlash = 0, randomLit = 0, lastOutFlash = 0, lastInFlash = 0;
    float outLed = 0.0f, inLed = 0.0f;

    struct Module { juce::String title; juce::Rectangle<int> r; };
    std::vector<Module> modules;
    std::vector<std::pair<juce::String, juce::Rectangle<int>>> captions;
    juce::Rectangle<int> logoArea, titleArea, seqLedArea, tripLedArea, selfOscLedArea, midiLedArea;
    int seqStep = -1;
    float tripVal = 0.0f;
    bool apLamp = false;

    std::unique_ptr<juce::AlertWindow> saveWindow;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZujkaEditor)
};
