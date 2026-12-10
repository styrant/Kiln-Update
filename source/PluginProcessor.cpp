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

    // Two EQs, one before the circuit and one after. The ids from Kiln 1.0 stay where they were
    // (low cut, bump and tone before, high cut and steep after); the other half of each EQ is new.
    const int v3 = 3;
    auto toneText = [] (float x, int)
    {
        if (std::abs (x) < 0.02f) return String ("Flat");
        return String (x < 0 ? "Dark " : "Bright ") + String (roundToInt (std::abs (x) * 100.0f)) + "%";
    };
    auto lowText = [] (float x, int) { return x < 10.5f ? String ("Off") : hzText (x); };
    auto highText = [] (float x, int) { return x >= 21900.0f ? String ("Off") : hzText (x); };
    auto lowRange = [] { NormalisableRange<float> r (10.0f, 1000.0f, 0.0f, 1.0f); r.setSkewForCentre (100.0f); return r; };
    auto highRange = [] { NormalisableRange<float> r (1000.0f, 22000.0f, 0.0f, 1.0f); r.setSkewForCentre (4690.0f); return r; };
    auto addEq = [&] (const char* lowId, const char* bumpId, const char* toneId, const char* highId, const char* steepId,
                      int lowV, int bumpV, int toneV, int highV, int steepV, const String& prefix)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { lowId, lowV }, prefix + "Low Cut", lowRange(), 10.0f,
            AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (lowText)));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { bumpId, bumpV }, prefix + "Bump", false));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { toneId, toneV }, prefix + "Tone",
            NormalisableRange<float> (-1.0f, 1.0f, 0.001f), 0.0f, AudioParameterFloatAttributes().withStringFromValueFunction (toneText)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { highId, highV }, prefix + "High Cut", highRange(), 22000.0f,
            AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (highText)));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { steepId, steepV }, prefix + "Steep", false));
    };
    addEq (ids::lowCut, ids::bump, ids::tone, ids::preHighCut, ids::preSteep, v, v, v, v3, v3, "Pre ");
    addEq (ids::postLowCut, ids::postBump, ids::postTone, ids::highCut, ids::steep, v3, v3, v3, v, v, "Post ");
    const int v4 = 4;
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::eqLink, v4 }, "EQ Link", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::eqLinkPlace, v4 }, "EQ Link Placement",
                                                        StringArray { "Pre", "Split", "Post" }, 1));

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

    // Parameters added after 1.0 carry version hint 2, as JUCE asks for newly added parameters.
    const int v2 = 2;

    // Delta: hear only what Kiln adds or takes away (output minus the time-aligned input).
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::delta, v2 }, "Delta", false));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::input, v2 }, "Input",
        NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float x, int)
        {
            return (x > 0.04f ? "+" : "") + String (x, 1) + " dB";
        })));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::stereo, v2 }, "Stereo",
        StringArray { "L/R", "M/S" }, kiln::kStereoLR));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::focus, v2 }, "Stereo Focus",
        NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        {
            const int a = roundToInt (jmin (100.0f, 100.0f - v)), b = roundToInt (jmin (100.0f, 100.0f + v));
            return a == 100 && b == 100 ? String ("even") : String (a) + " / " + String (b);
        })));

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
    pPreHighCut = apvts.getRawParameterValue (ids::preHighCut);
    pPreSteep = apvts.getRawParameterValue (ids::preSteep);
    pPostLowCut = apvts.getRawParameterValue (ids::postLowCut);
    pPostBump = apvts.getRawParameterValue (ids::postBump);
    pPostTone = apvts.getRawParameterValue (ids::postTone);
    pEqLink = apvts.getRawParameterValue (ids::eqLink);
    pEqLinkPlace = apvts.getRawParameterValue (ids::eqLinkPlace);
    pDelta = apvts.getRawParameterValue (ids::delta);
    pInput = apvts.getRawParameterValue (ids::input);
    pStereo = apvts.getRawParameterValue (ids::stereo);
    pFocus = apvts.getRawParameterValue (ids::focus);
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
    p.pre.lowCutHz = pLowCut->load();
    p.pre.bump = pBump->load() > 0.5f;
    p.pre.tone = pTone->load();
    p.pre.highCutHz = pPreHighCut->load();
    p.pre.steep = pPreSteep->load() > 0.5f;
    p.post.lowCutHz = pPostLowCut->load();
    p.post.bump = pPostBump->load() > 0.5f;
    p.post.tone = pPostTone->load();
    p.post.highCutHz = pHighCut->load();
    p.post.steep = pSteep->load() > 0.5f;
    p.mix = pMix->load() * 0.01;
    p.outputDb = pOutput->load();
    p.autoGain = pAuto->load() > 0.5f;
    p.delta = pDelta->load() > 0.5f;
    p.inputDb = pInput->load();
    p.stereoMode = jlimit (0, 1, (int) pStereo->load());
    p.focus = jlimit (-1.0f, 1.0f, pFocus->load() * 0.01f);
    if (pEqLink->load() > 0.5f)
    {
        // one EQ, wired like Kiln 1.0's placement switch; the unused pre/post controls are ignored
        kiln::EqParams one;
        one.lowCutHz = p.pre.lowCutHz; one.bump = p.pre.bump; one.tone = p.pre.tone;
        one.highCutHz = p.post.highCutHz; one.steep = p.post.steep;
        const int place = jlimit (0, 2, roundToInt (pEqLinkPlace->load()));
        p.pre = p.post = kiln::EqParams {};
        if (place == 0) p.pre = one;
        else if (place == 2) p.post = one;
        else
        {
            p.pre.lowCutHz = one.lowCutHz; p.pre.bump = one.bump; p.pre.tone = one.tone;
            p.post.highCutHz = one.highCutHz; p.post.steep = one.steep;
        }
        p.eqRoute = 1 + place;
    }
    p.character = pChar->load() * 0.01;
    p.mainsHz = pMains->load() > 0.5f ? 50.0 : 60.0;
    p.serial = serial.load();
    return p;
}

void KilnAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto p = readParams();
    int maxLatency = 0;
    for (int i = 0; i < (int) engines.size(); ++i)
    {
        engines[(size_t) i].prepare (sampleRate, samplesPerBlock, i);
        engines[(size_t) i].setParams (p);
        engines[(size_t) i].reset();
        maxLatency = jmax (maxLatency, engines[(size_t) i].getLatency());
    }
    for (auto& d : bypassDelay)
        d.assign ((size_t) maxLatency + 1, 0.0f);
    scratch.setSize (2, jmax (1, samplesPerBlock));
    osFadeStep = (float) (1.0 / (0.005 * sampleRate));   // 5 ms each way
    osFadeGain = 1.0f;
    pendingOs = -1;
    activeOs = jlimit (0, 3, (int) pOs->load());
    bypassLen = engines[(size_t) activeOs].getLatency();
    bypassPos = 0;
    setLatencySamples (bypassLen);
}

void KilnAudioProcessor::switchEngine (int osIndex)
{
    activeOs = osIndex;
    auto& e = engines[(size_t) activeOs];
    e.setParams (readParams());
    e.reset();
    bypassLen = e.getLatency();
    bypassPos = 0;
    for (auto& d : bypassDelay)
        std::fill (d.begin(), d.end(), 0.0f);
    setLatencySamples (bypassLen);
}

void KilnAudioProcessor::runEngine (float* const* io, int numCh, int n)
{
    auto& e = engines[(size_t) activeOs];
    e.setParams (readParams());
    e.process (io, numCh, n);
    heatDb.store (e.getHeatDb(), std::memory_order_relaxed);
}

void KilnAudioProcessor::recordBypassDelay (const AudioBuffer<float>& buffer, int numCh)
{
    if (bypassLen <= 0) return;
    const int n = buffer.getNumSamples();
    int pos = bypassPos;
    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < numCh; ++c)
            bypassDelay[(size_t) c][(size_t) pos] = buffer.getSample (c, i);
        pos = (pos + 1 == bypassLen) ? 0 : pos + 1;
    }
    bypassPos = pos;
}

void KilnAudioProcessor::applyBypassDelay (AudioBuffer<float>& buffer, int numCh)
{
    if (bypassLen <= 0) return;
    const int n = buffer.getNumSamples();
    int pos = bypassPos;
    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < numCh; ++c)
        {
            auto& d = bypassDelay[(size_t) c];
            const float in = buffer.getSample (c, i);
            buffer.setSample (c, i, d[(size_t) pos]);
            d[(size_t) pos] = in;
        }
        pos = (pos + 1 == bypassLen) ? 0 : pos + 1;
    }
    bypassPos = pos;
}

void KilnAudioProcessor::storePeak (std::array<std::atomic<float>, 2>& slots, const AudioBuffer<float>& buffer, int numCh, float gain)
{
    if (numCh <= 0) return;
    const int n = buffer.getNumSamples();
    float pk[2];
    if (numCh >= 2 && pStereo->load() > 0.5f)
    {
        // mid = (L+R)/2, side = (L-R)/2: the same scaling the circuit sees
        const float* l = buffer.getReadPointer (0);
        const float* r = buffer.getReadPointer (1);
        float m = 0.0f, sd = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            m = jmax (m, std::abs (l[i] + r[i]));
            sd = jmax (sd, std::abs (l[i] - r[i]));
        }
        pk[0] = 0.5f * m * gain;
        pk[1] = 0.5f * sd * gain;
    }
    else
        for (int c = 0; c < 2; ++c)
            pk[c] = buffer.getMagnitude (jmin (c, numCh - 1), 0, n) * gain;   // mono feeds both bars
    for (int c = 0; c < 2; ++c)
    {
        auto& slot = slots[(size_t) c];
        if (pk[c] > slot.load (std::memory_order_relaxed)) slot.store (pk[c], std::memory_order_relaxed);
    }
}

void KilnAudioProcessor::storeInputPeak (const AudioBuffer<float>& buffer, int numCh)
{
    storePeak (inputPeak, buffer, numCh, Decibels::decibelsToGain (pInput->load()));
}

void KilnAudioProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int n = buffer.getNumSamples();
    for (int c = numIn; c < numOut; ++c)
        buffer.clear (c, 0, n);
    const int numCh = jmin (numOut, 2);

    // Oversampling change: fade the current engine out first (switching mid-signal clicks).
    const int os = jlimit (0, 3, (int) pOs->load());
    if (os != activeOs && pendingOs < 0)
        pendingOs = os;

    if (numCh > 0) storeInputPeak (buffer, numCh);
    recordBypassDelay (buffer, numCh);
    runEngine (buffer.getArrayOfWritePointers(), numCh, n);

    if (pendingOs >= 0 || osFadeGain < 1.0f)
    {
        for (int i = 0; i < n; ++i)
        {
            if (pendingOs >= 0) osFadeGain = jmax (0.0f, osFadeGain - osFadeStep);
            else if (osHold > 0) --osHold;
            else osFadeGain = jmin (1.0f, osFadeGain + osFadeStep);
            for (int c = 0; c < numCh; ++c)
                buffer.setSample (c, i, buffer.getSample (c, i) * osFadeGain);
        }
        if (pendingOs >= 0 && osFadeGain <= 0.0f)
        {
            // Silent now: switch. The new engine starts empty, so the fade-in rises from silence.
            const int target = jlimit (0, 3, (int) pOs->load());
            switchEngine (target);
            pendingOs = -1;
            osHold = bypassLen;
        }
    }
    storePeak (outputPeak, buffer, numCh, 1.0f);
}

void KilnAudioProcessor::processBlockBypassed (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int n = buffer.getNumSamples();
    for (int c = numIn; c < numOut; ++c)
        buffer.clear (c, 0, n);
    const int numCh = jmin (numOut, 2);

    if (numCh > 0) storeInputPeak (buffer, numCh);

    // Nothing is audible from the engine here, so an oversampling change can switch at once.
    const int os = jlimit (0, 3, (int) pOs->load());
    if (os != activeOs) { switchEngine (os); osFadeGain = 1.0f; pendingOs = -1; osHold = 0; }

    // Keep the engine warm on a copy (chunked, in case the host sends a bigger block than promised).
    for (int start = 0; start < n; start += scratch.getNumSamples())
    {
        const int len = jmin (scratch.getNumSamples(), n - start);
        for (int c = 0; c < numCh; ++c)
            scratch.copyFrom (c, 0, buffer, c, start, len);
        float* io[2] = { scratch.getWritePointer (0), scratch.getWritePointer (jmin (1, scratch.getNumChannels() - 1)) };
        runEngine (io, numCh, len);
    }

    // Output: the input, delayed by exactly the latency the host is compensating for.
    applyBypassDelay (buffer, numCh);
    storePeak (outputPeak, buffer, numCh, 1.0f);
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

// Sessions saved with the single-EQ placement switch: move each setting into the EQ it was
// acting as. Split (the default) needs nothing: its halves already have the right ids.
static void convertEqPlacement (XmlElement& xml)
{
    auto* placement = xml.getChildByAttribute ("id", ids::eqPlacementOld);
    if (placement == nullptr) return;
    const int mode = roundToInt (placement->getDoubleAttribute ("value", 1.0));
    xml.removeChildElement (placement, true);

    auto valueOf = [&] (const char* id, double fallback)
    {
        auto* e = xml.getChildByAttribute ("id", id);
        return e != nullptr ? e->getDoubleAttribute ("value", fallback) : fallback;
    };
    auto set = [&] (const char* id, double value)
    {
        auto* e = xml.getChildByAttribute ("id", id);
        if (e == nullptr) { e = xml.createNewChildElement ("PARAM"); e->setAttribute ("id", id); }
        e->setAttribute ("value", value);
    };
    if (mode == 0)   // Pre: the high cut sat before the circuit too
    {
        set (ids::preHighCut, valueOf (ids::highCut, 22000.0));
        set (ids::preSteep, valueOf (ids::steep, 0.0));
        set (ids::highCut, 22000.0);
        set (ids::steep, 0.0);
    }
    else if (mode == 2)   // Post: low cut, bump and tone sat after the circuit
    {
        set (ids::postLowCut, valueOf (ids::lowCut, 10.0));
        set (ids::postBump, valueOf (ids::bump, 0.0));
        set (ids::postTone, valueOf (ids::tone, 0.0));
        set (ids::lowCut, 10.0);
        set (ids::bump, 0.0);
        set (ids::tone, 0.0);
    }
}

void KilnAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            const uint32_t mine = serial.load();
            convertEqPlacement (*xml);
            apvts.replaceState (ValueTree::fromXml (*xml));
            const int stored = apvts.state.getProperty ("unit", 0);
            setSerial (stored > 0 ? (uint32_t) stored : mine);   // sessions from before CHARACTER keep this instance's unit
        }
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new KilnAudioProcessor();
}
