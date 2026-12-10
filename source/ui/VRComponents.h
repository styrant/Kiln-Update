// Kiln's visual controls: everything here shows what the sound is doing instead of naming it.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "VRTheme.h"
#include "VRDepth.h"
#include "../PluginProcessor.h"

namespace vr {

// Rotary knob with its name above and live value below.
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& name,
          bool big = false, bool bipolar = false);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider slider;

private:
    juce::SharedResourcePointer<BrandFonts> fonts;
    juce::String title;
    bool isBig;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// Square hairline switch (or a Boldonse stamp).
class Toggle : public juce::Component
{
public:
    Toggle (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& text,
            const juce::String& tooltip, bool stamp = false);
    void resized() override { button.setBounds (getLocalBounds()); }
    juce::ToggleButton button;

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
};

// The drive centrepiece: ripples widen outward as you push the circuit and breathe with the signal.
class RippleField : public juce::Component, private juce::Timer
{
public:
    RippleField (KilnAudioProcessor& p, juce::Slider& drive);
    void setKnob (juce::Point<float> centre, float radius) { knobCentre = centre; knobRadius = radius; repaint(); }
    void paint (juce::Graphics&) override;
    bool hitTest (int, int) override { return false; }   // let clicks reach the knob

private:
    void timerCallback() override;
    KilnAudioProcessor& proc;
    juce::Slider& driveSlider;
    juce::Point<float> knobCentre;
    float knobRadius = 80.0f, phase = 0.0f, time = 0.0f, heat = 0.0f;
};

// Frequency picture of the filters: drag the low cut, tone and high cut handles directly.
class ShapeDisplay : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit ShapeDisplay (juce::AudioProcessorValueTreeState& state);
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
    float responseDb (float hz) const;
    juce::Point<float> handlePos (int h) const;
    int handleAt (juce::Point<float>) const;
    juce::RangedAudioParameter* paramFor (int h) const;

    juce::SharedResourcePointer<BrandFonts> fonts;
    juce::RangedAudioParameter *pLow, *pBump, *pTone, *pHigh, *pSteep;
    float vLow = -1, vBump = -1, vTone = -9, vHigh = -1, vSteep = -1;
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

// Five illustrated circuits.
class CircuitSelector : public juce::Component
{
public:
    explicit CircuitSelector (juce::AudioProcessorValueTreeState& state);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    int selected() const { return current; }
    std::function<void (int)> onChange;

private:
    juce::Rectangle<float> tile (int i) const;
    int tileAt (juce::Point<float>) const;
    juce::SharedResourcePointer<BrandFonts> fonts;
    std::unique_ptr<juce::ParameterAttachment> attachment;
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
    int current = 3;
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
