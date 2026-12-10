#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "ui/VRTheme.h"
#include "ui/VRLookAndFeel.h"
#include "ui/VRComponents.h"

class KilnAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit KilnAudioProcessorEditor (KilnAudioProcessor&);
    ~KilnAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    vr::LookAndFeel lnf;
    juce::SharedResourcePointer<vr::BrandFonts> fonts;
    juce::TooltipWindow tooltips { this, 700 };
    juce::Image grain, plate;

    vr::Knob drive;                 // declared before the ripples, which follow its value
    vr::RippleField ripples;
    vr::Knob lowCut, tone, highCut, mix, output;
    vr::Toggle slam, bump, steep, autoGain;
    vr::ShapeDisplay shape;
    vr::CircuitScope scope;
    vr::NeedleMeter meter;
    vr::CircuitSelector circuits;
    vr::OversamplingSelector oversampling;
    vr::Knob character;
    vr::UnitTag unitTag;
    vr::ChoiceRow mains;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KilnAudioProcessorEditor)
};
