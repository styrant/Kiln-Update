#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "ui/VRTheme.h"
#include "ui/VRLookAndFeel.h"
#include "ui/VRComponents.h"

// The whole interface at its design size; the editor scales it. One horizontal signal line,
// meter to meter (IN | SHAPE | DRIVE | MIX | OUT), the five circuit keys underneath, then
// CHARACTER: the physical unit in front of you. Drawn as hardware (ui/VRDepth.h).
class KilnView : public juce::Component
{
public:
    static constexpr int kWidth = 1164;
    static constexpr int kHeight = 716;

    explicit KilnView (KilnAudioProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void showSettings (bool shouldShow);
    void showEq (int eq);
    void updateEqView();
    KilnAudioProcessor& proc;
    juce::SharedResourcePointer<vr::BrandFonts> fonts;
    juce::SharedResourcePointer<vr::UiPrefs> prefs;
    std::unique_ptr<juce::TooltipWindow> tooltips;
    void setTooltipsEnabled (bool);
    juce::Image plate;

    vr::Knob drive;
    vr::RippleField ripples;
    vr::Knob input, preLow, preTone, preHigh, postLow, postTone, postHigh, mix, output;
    vr::Toggle slam, preBump, preSteep, postBump, postSteep, delta, autoGain;
    vr::ShapeDisplay shape;
    vr::CircuitScope scope;
    vr::LevelMeter inputMeter, outputMeter;
    vr::NeedleMeter heat;
    vr::CircuitSelector circuits;
    vr::ChoiceStrip eqTab;              // PRE / POST: which EQ the Shape knobs and handles edit
    vr::Toggle eqLink;                  // LINK: one EQ placed like Kiln 1.0 ...
    vr::ChoiceStrip linkPlace;          // ... PRE / SPLIT / POST
    std::unique_ptr<juce::ParameterAttachment> linkWatch;
    vr::Knob character;
    vr::UnitTag unitTag;
    vr::ChoiceRow mains;
    vr::OversamplingSelector oversampling;
    vr::GearButton settingsButton;
    vr::SettingsOverlay settings;     // last: drawn over everything while open

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KilnView)
};

// Resizable from the bottom-right corner, aspect ratio locked. The chosen size is stored in
// the plug-in state, so it comes back with the session.
class KilnAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit KilnAudioProcessorEditor (KilnAudioProcessor&);
    ~KilnAudioProcessorEditor() override;

    void paint (juce::Graphics&) override {}
    void resized() override;

private:
    KilnAudioProcessor& proc;
    vr::LookAndFeel lnf;
    KilnView view;
    bool restoringSize = true;   // don't record sizes the constructor passes through

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KilnAudioProcessorEditor)
};
