// Kiln's visual controls: everything here shows what the sound is doing instead of naming it.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "VRTheme.h"
#include "VRDepth.h"
#include "../PluginProcessor.h"

namespace vr {

// Interface preferences that belong to the user, not the session (stored in
// %APPDATA%\Velvet Ripple\Kiln.settings on Windows). Shared by every open Kiln.
class UiPrefs
{
public:
    UiPrefs();
    bool tooltipsEnabled() const;
    void setTooltipsEnabled (bool);

private:
    std::unique_ptr<juce::PropertiesFile> file;
};

// Right-click on a control: the host's own menu for that parameter (in FL Studio "Create automation
// clip", "Link to controller" and so on, without going through "last tweaked"), with "Type value"
// added where there is one. Outside a host menu, a small menu of our own. Returns false (and does
// nothing) unless the click is a popup click.
bool showParameterMenu (juce::Component& source, const juce::MouseEvent& e, juce::RangedAudioParameter* param,
                        std::function<void()> typeValue = {});

// Slider with Shift for fine adjustment (a tenth of the speed, and it can be pressed or
// released mid-drag without a jump), Ctrl/Cmd-click or double-click to type a value, Alt-click to reset.
class KnobSlider : public juce::Slider
{
public:
    std::function<void()> onTypeRequest;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    std::function<void (const juce::MouseEvent&)> onContextMenu;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    juce::Point<float> lastPos, virtualPos;
    bool typing = false;
};

// Rotary knob with its name above and live value below. Double-click or Ctrl/Cmd-click to type
// a value, Shift-drag for fine adjustment, Alt-click to reset.
// Typed-value parsers: a number ("k" = thousands), and tone ("dark 25" / "bright 25" / "-25" / "-0.25").
double parseNumber (const juce::String& text);
double parseTone (const juce::String& text);

// A small value box for controls that aren't knobs (EQ handles, the focus bar): Enter sets the
// parameter as one complete gesture, and so does clicking anywhere outside the box; Escape cancels.
class ValueEntry : public juce::TextEditor
{
public:
    ValueEntry();
    ~ValueEntry() override;
    void open (juce::RangedAudioParameter* p, juce::Rectangle<int> where,
               std::function<double (const juce::String&)> parse);
    void commit();
    void cancel();
    void outsideClick (const juce::MouseEvent& e);   // called for every click while the box is open
private:
    struct ClickAway : juce::MouseListener
    {
        ValueEntry& owner;
        explicit ClickAway (ValueEntry& o) : owner (o) {}
        void mouseDown (const juce::MouseEvent& e) override;
    } clickAway { *this };
    void close();
    juce::RangedAudioParameter* param = nullptr;
    std::function<double (const juce::String&)> parser;
    bool listening = false;
    juce::Time openedAt;
};

class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& name,
          bool big = false, bool bipolar = false);
    void resized() override;
    void paint (juce::Graphics&) override;
    KnobSlider slider;
    // Turns typed text into a value; the default reads a number, with "k" meaning thousands.
    std::function<double (const juce::String&)> parseText;

private:
    void showEditor();
    juce::SharedResourcePointer<BrandFonts> fonts;
    juce::String title;
    bool isBig;
    ValueEntry editor;
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// A toggle button whose right-click opens the parameter's host menu instead of toggling.
class ParamToggleButton : public juce::ToggleButton
{
public:
    juce::RangedAudioParameter* param = nullptr;
    void mouseDown (const juce::MouseEvent& e) override { if (showParameterMenu (*this, e, param)) return; juce::ToggleButton::mouseDown (e); }
    void mouseUp (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) return; juce::ToggleButton::mouseUp (e); }
    void mouseDrag (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) return; juce::ToggleButton::mouseDrag (e); }
};

// Square hairline switch (or a Boldonse stamp).
class Toggle : public juce::Component
{
public:
    Toggle (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& text,
            const juce::String& tooltip, bool stamp = false);
    void resized() override { button.setBounds (getLocalBounds()); }
    ParamToggleButton button;

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
};

// The drive centrepiece: ripples widen outward as you push the circuit and breathe with the signal.
class RippleField : public juce::Component, private juce::Timer
{
public:
    RippleField (KilnAudioProcessor& p, juce::Slider& drive);
    void setKnob (juce::Point<float> centre, float radius) { knobCentre = centre; knobRadius = radius; repaint(); }
    // Soft edges: the rings fade into the background over this many pixels instead of being cut off.
    void setFeather (float top, float sides) { featherTop = top; featherSides = sides; repaint(); }
    void paint (juce::Graphics&) override;
    bool hitTest (int, int) override { return false; }   // let clicks reach the knob

private:
    void timerCallback() override;
    KilnAudioProcessor& proc;
    juce::Slider& driveSlider;
    juce::Point<float> knobCentre;
    float knobRadius = 80.0f, phase = 0.0f, time = 0.0f, heat = 0.0f;
    float featherTop = 0.0f, featherSides = 0.0f;
    // the rings are drawn into this, then faded to transparent at the edges (so they melt into
    // whatever is behind them: the plate isn't one flat colour)
    juce::Image rings;
    std::vector<float> mask;
    int maskW = 0, maskH = 0;
    float maskTop = -1.0f, maskSides = -1.0f;
    void drawRings (juce::Graphics&, float d);
    float drawnDrive = -1.0f;
    bool drawnSlam = false;
};

// Frequency picture of the filters: drag the low cut, tone and high cut handles directly.
class ShapeDisplay : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit ShapeDisplay (juce::AudioProcessorValueTreeState& state);
    // Which EQ the handles edit: 0 = pre (before the circuit), 1 = post (after). Both curves are drawn.
    void setSelected (int eq) { sel = juce::jlimit (0, 1, eq); hover = none; repaint(); }
    void typeValue (int handle);   // 0 low cut, 1 tone, 2 high cut
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    enum Handle { none = -1, lowH = 0, toneH, highH };
    void timerCallback() override;
    juce::Rectangle<float> plot() const;
    float xForHz (float hz) const;
    float hzForX (float x) const;
    float yForDb (float db) const;
    float responseDb (int eq, float hz) const;
    juce::Path curvePath (int eq) const;
    juce::Point<float> handlePos (int h) const;
    int handleAt (juce::Point<float>) const;
    juce::RangedAudioParameter* paramFor (int h) const;

    juce::SharedResourcePointer<BrandFonts> fonts;
    enum Field { fLow = 0, fBump, fTone, fHigh, fSteep, kFields };
    juce::RangedAudioParameter* prm[3][kFields] {};
    float v[3][kFields] {};
    int sel = 0;
    bool linked = false;
    juce::RangedAudioParameter* pLink = nullptr;
    int cur() const { return linked ? 2 : sel; }   // which set the handles edit
    ValueEntry entry;
    int hover = none, dragging = none;
    float dragStartTone = 0.0f, dragStartY = 0.0f;
};

// What the circuit does to a sine right now: waveform against its own fundamental, plus the harmonic stack.
class CircuitScope : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit CircuitScope (KilnAudioProcessor& p);
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    void recompute (const kiln::Params&);
    KilnAudioProcessor& proc;
    juce::SharedResourcePointer<BrandFonts> fonts;
    kiln::Engine engine;
    kiln::Params last;
    bool hasLast = false;
    std::vector<float> buf, wave;
    float fundPhase = 0.0f, fundAmp = 1.0f, peak = 1.0f, thd = 0.0f;
    float harm[8] = {};
};

// Five illustrated circuits. Hovering a tile shows what that circuit is.
class CircuitSelector : public juce::Component, public juce::TooltipClient
{
public:
    explicit CircuitSelector (juce::AudioProcessorValueTreeState& state);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    int selected() const { return current; }
    std::function<void (int)> onChange;
    std::function<void (int)> onPick;   // every click on a tile, even the one already selected
    juce::String getTooltip() override;

private:
    juce::Rectangle<float> tile (int i) const;
    int tileAt (juce::Point<float>) const;
    juce::SharedResourcePointer<BrandFonts> fonts;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    juce::RangedAudioParameter* param = nullptr;
    int current = 0, hover = -1;
};

// 1x / 2x / 4x / 8x as four squares.
class OversamplingSelector : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit OversamplingSelector (juce::AudioProcessorValueTreeState& state);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> cell (int i) const;
    juce::SharedResourcePointer<BrandFonts> fonts;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    juce::RangedAudioParameter* param = nullptr;
    int current = 3;
};

// A row of square cells for a choice parameter (used for EQ placement: PRE / SPLIT / POST).
class ChoiceStrip : public juce::Component, public juce::SettableTooltipClient
{
public:
    ChoiceStrip (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, juce::StringArray labels,
                 const juce::String& tooltip, int columns = 0);   // 0 = all in one row
    // Not tied to a parameter: the owner sets the selection and listens to onChange.
    ChoiceStrip (juce::StringArray labels, const juce::String& tooltip);
    void setSelected (int i) { current = i; repaint(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    int selected() const { return current; }
    std::function<void (int)> onChange;

private:
    juce::Rectangle<float> cell (int i) const;
    juce::SharedResourcePointer<BrandFonts> fonts;
    juce::StringArray names;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    juce::RangedAudioParameter* param = nullptr;
    int current = 0, cols = 1;
};

// L/R peak meter in dBFS with a 1.5 s peak hold: the input (after the Input trim) or the output.
class LevelMeter : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    LevelMeter (KilnAudioProcessor& p, bool measuresOutput);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;   // click clears the peak hold

private:
    void timerCallback() override;
    KilnAudioProcessor& proc;
    bool output;
    juce::SharedResourcePointer<BrandFonts> fonts;
    float level[2] = { -100.0f, -100.0f }, drawn[2] = { 1000.0f, 1000.0f };
    float hold[2] = { -100.0f, -100.0f }, drawnHold[2] = { 1000.0f, 1000.0f };
    int holdFrames[2] = {};
    bool ms = false;   // bars read M and S while the stereo mode is M/S
};

// Gear icon with a one-line summary of the settings behind it (e.g. "8x  L/R").
class GearButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit GearButton (juce::AudioProcessorValueTreeState& state);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }
    void setOpen (bool o) { open = o; repaint(); }
    std::function<void()> onClick;

private:
    juce::SharedResourcePointer<BrandFonts> fonts;
    std::unique_ptr<juce::ParameterAttachment> osAttachment, stereoAttachment;
    int os = 3, stereo = 0;
    bool hover = false, open = false;
};

// Stereo focus: how the circuit is shared between the two halves (L/R, or M/S). Centred = both
// fully processed; drag toward one end to fade the other half to clean. Double-click to centre.
class FocusBar : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit FocusBar (juce::AudioProcessorValueTreeState& state);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> track() const;
    float valueAt (float x) const;
    juce::SharedResourcePointer<BrandFonts> fonts;
    std::unique_ptr<juce::ParameterAttachment> focusAttachment, modeAttachment;
    juce::RangedAudioParameter* param = nullptr;
    float value = 0.0f;
    bool ms = false, dragging = false;
    ValueEntry entry;
public:
    void typeValue();
};

// The settings popover: stereo mode, focus and tooltips (oversampling sits in the CHARACTER row). Covers the whole view while open;
// a click outside the panel closes it.
class SettingsOverlay : public juce::Component
{
public:
    explicit SettingsOverlay (juce::AudioProcessorValueTreeState& state);
    void setPanel (juce::Rectangle<int> panelBounds);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void()> onClose;
    std::function<void (bool)> onTooltipsChanged;
    static constexpr int kPanelHeight = 140;

private:
    juce::SharedResourcePointer<BrandFonts> fonts;
    juce::SharedResourcePointer<UiPrefs> prefs;
    juce::Rectangle<int> panel;
    ChoiceStrip stereo;
    FocusBar focus;
    ChoiceStrip tooltips;
};

// Paper-faced needle meter: how far past the clip rail the circuit is being driven.
class NeedleMeter : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit NeedleMeter (KilnAudioProcessor& p);
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    KilnAudioProcessor& proc;
    juce::SharedResourcePointer<BrandFonts> fonts;
    float needleDb = -30.0f;
};

// A small labelled row of printed squares bound to a choice parameter (MAINS 60 | 50).
class ChoiceRow : public juce::Component, public juce::SettableTooltipClient
{
public:
    ChoiceRow (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& label,
               juce::StringArray items, float labelWidth = 104.0f, float cellWidth = 46.0f);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> cell (int i) const;
    juce::SharedResourcePointer<BrandFonts> fonts;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    juce::String label;
    juce::StringArray items;
    float labelW, cellW;
    int current = 0;
};

// The unit's inspection tag: which physical box this instance is, and how it misbehaves.
// Click it to swap for another unit off the shelf.
class UnitTag : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit UnitTag (KilnAudioProcessor& p);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }

private:
    void timerCallback() override;
    KilnAudioProcessor& proc;
    juce::SharedResourcePointer<BrandFonts> fonts;
    uint32_t shownSerial = 0;
    int shownStyle = -1, shownMains = -1;
    float shownChar = -1.0f;
    bool hover = false;
};

// The circular VR emblem: Boldonse VR orbited by mono text.
void drawEmblem (juce::Graphics&, const BrandFonts&, juce::Point<float> centre, float radius, juce::Colour);

} // namespace vr
