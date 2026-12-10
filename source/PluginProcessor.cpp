#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

static String hzText (float hz)
{
    return hz >= 1000.0f ? String (hz / 1000.0f, hz >= 9950.0f ? 1 : 2) + " kHz" : String (roundToInt (hz)) + " Hz";
}

AudioProcessorValueTreeState::ParameterLayout KilnAudioProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    const int v = 1;  // parameter version hint (VST3/AU)

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::drive, v }, "Drive",
        NormalisableRange<float> (0.0f, 10.0f, 0.01f), 3.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float x, int) { return String (x, 1); })));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::slam, v }, "Slam (+20 dB)", false));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::style, v }, "Style",
        StringArray { "Tape", "Desk", "Germanium", "Triode", "Pentode" }, 0));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::tone, v }, "Tone",
        NormalisableRange<float> (-1.0f, 1.0f, 0.001f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float x, int)
        {
            if (std::abs (x) < 0.02f) return String ("Flat");
            return String (x < 0 ? "Dark " : "Bright ") + String (roundToInt (std::abs (x) * 100.0f)) + "%";
        })));

    NormalisableRange<float> lowRange (10.0f, 1000.0f, 0.0f, 1.0f);
    lowRange.setSkewForCentre (100.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::lowCut, v }, "Low Cut", lowRange, 10.0f,
        AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction ([] (float x, int) { return hzText (x); })));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::bump, v }, "Bump", false));

    NormalisableRange<float> highRange (1000.0f, 22000.0f, 0.0f, 1.0f);
    highRange.setSkewForCentre (4690.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::highCut, v }, "High Cut", highRange, 22000.0f,
        AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction ([] (float x, int)
        {
            return x >= 21900.0f ? String ("Off") : hzText (x);
        })));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::steep, v }, "Steep", false));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::mix, v }, "Mix",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
        AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction ([] (float x, int) { return String (roundToInt (x)) + "%"; })));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::output, v }, "Output",
        NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float x, int)
        {
            return (x > 0.04f ? "+" : "") + String (x, 1) + " dB";
        })));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::autoGain, v }, "Auto Gain", false));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::oversampling, v }, "Oversampling",
        StringArray { "1x", "2x", "4x", "8x" }, 3));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::character, v }, "Character",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction ([] (float x, int)
        {
            return x < 0.05f ? String ("Pristine") : String (roundToInt (x)) + "%";
        })));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::mains, v }, "Mains", StringArray { "60 Hz", "50 Hz" }, 0));

    return layout;
}

KilnAudioProcessor::KilnAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput ("Input", AudioChannelSet::stereo(), true)
                        .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KILN", createLayout())
{
    pDrive = apvts.getRawParameterValue (ids::drive);
    pSlam = apvts.getRawParameterValue (ids::slam);
    pStyle = apvts.getRawParameterValue (ids::style);
    pTone = apvts.getRawParameterValue (ids::tone);
    pLowCut = apvts.getRawParameterValue (ids::lowCut);
    pBump = apvts.getRawParameterValue (ids::bump);
    pHighCut = apvts.getRawParameterValue (ids::highCut);
    pSteep = apvts.getRawParameterValue (ids::steep);
    pMix = apvts.getRawParameterValue (ids::mix);
    pOutput = apvts.getRawParameterValue (ids::output);
    pAuto = apvts.getRawParameterValue (ids::autoGain);
    pOs = apvts.getRawParameterValue (ids::oversampling);
    pChar = apvts.getRawParameterValue (ids::character);
    pMains = apvts.getRawParameterValue (ids::mains);
    setSerial ((uint32_t) Random::getSystemRandom().nextInt ({ 1, 10000 }));   // every new instance is its own unit
}

void KilnAudioProcessor::setSerial (uint32_t s)
{
    serial.store (jlimit<uint32_t> (1, 9999, s));
    apvts.state.setProperty ("unit", (int) serial.load(), nullptr);
}

void KilnAudioProcessor::swapUnit()
{
    uint32_t s = serial.load();
    while (s == serial.load()) s = (uint32_t) Random::getSystemRandom().nextInt ({ 1, 10000 });
    setSerial (s);
}

bool KilnAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

kiln::Params KilnAudioProcessor::readParams() const
{
    kiln::Params p;
    p.style = jlimit (0, kiln::kNumStyles - 1, (int) pStyle->load());
    p.drive = pDrive->load();
    p.slam = pSlam->load() > 0.5f;
    p.tone = pTone->load();
    p.lowCutHz = pLowCut->load();
    p.bump = pBump->load() > 0.5f;
    p.highCutHz = pHighCut->load();
    p.steep = pSteep->load() > 0.5f;
    p.mix = pMix->load() * 0.01;
    p.outputDb = pOutput->load();
    p.autoGain = pAuto->load() > 0.5f;
    p.character = pChar->load() * 0.01;
    p.mainsHz = pMains->load() > 0.5f ? 50.0 : 60.0;
    p.serial = serial.load();
    return p;
}

void KilnAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto p = readParams();
    for (int i = 0; i < (int) engines.size(); ++i)
    {
        engines[(size_t) i].prepare (sampleRate, samplesPerBlock, i);
        engines[(size_t) i].setParams (p);
        engines[(size_t) i].reset();
    }
    activeOs = jlimit (0, 3, (int) pOs->load());
    setLatencySamples (engines[(size_t) activeOs].getLatency());
}

void KilnAudioProcessor::switchEngine (int osIndex)
{
    activeOs = osIndex;
    auto& e = engines[(size_t) activeOs];
    e.setParams (readParams());
    e.reset();
    setLatencySamples (e.getLatency());
}

void KilnAudioProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    for (int c = numIn; c < numOut; ++c)
        buffer.clear (c, 0, buffer.getNumSamples());

    const int os = jlimit (0, 3, (int) pOs->load());
    if (os != activeOs)
        switchEngine (os);

    auto& e = engines[(size_t) activeOs];
    e.setParams (readParams());
    e.process (buffer.getArrayOfWritePointers(), jmin (numOut, 2), buffer.getNumSamples());
    heatDb.store (e.getHeatDb(), std::memory_order_relaxed);
}

AudioProcessorEditor* KilnAudioProcessor::createEditor()
{
    return new KilnAudioProcessorEditor (*this);
}

void KilnAudioProcessor::getStateInformation (MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void KilnAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            const uint32_t mine = serial.load();
            apvts.replaceState (ValueTree::fromXml (*xml));
            const int stored = apvts.state.getProperty ("unit", 0);
            setSerial (stored > 0 ? (uint32_t) stored : mine);   // sessions from before CHARACTER keep this instance's unit
        }
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new KilnAudioProcessor();
}
