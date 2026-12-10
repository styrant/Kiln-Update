#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>

#include "dsp/KilnDSP.h"

namespace ids {
inline constexpr const char* drive = "drive";
inline constexpr const char* slam = "slam";
inline constexpr const char* style = "style";
inline constexpr const char* tone = "tone";
inline constexpr const char* lowCut = "lowcut";
inline constexpr const char* bump = "bump";
inline constexpr const char* highCut = "highcut";
inline constexpr const char* steep = "steep";
inline constexpr const char* mix = "mix";
inline constexpr const char* output = "output";
inline constexpr const char* autoGain = "auto";
inline constexpr const char* oversampling = "oversampling";
inline constexpr const char* delta = "delta";
inline constexpr const char* input = "input";
inline constexpr const char* stereo = "stereo";
inline constexpr const char* focus = "focus";
// The two EQs. The pre EQ keeps the original low cut / bump / tone ids and the post EQ the
// original high cut / steep ids, which is where they sat in Kiln 1.0, so old sessions sound the same.
inline constexpr const char* preHighCut = "prehighcut";
inline constexpr const char* preSteep = "presteep";
inline constexpr const char* postLowCut = "postlowcut";
inline constexpr const char* postBump = "postbump";
inline constexpr const char* postTone = "posttone";
// Link: one EQ (low cut, bump, tone from the pre ids; high cut, steep from the post ids, as in
// Kiln 1.0) placed Pre, Split or Post, like the original. The other controls keep their values.
inline constexpr const char* eqLink = "eqlink";
inline constexpr const char* eqLinkPlace = "eqlinkplace";
// Retired: the old single-EQ placement switch (Pre / Split / Post). Read only to convert old sessions.
inline constexpr const char* eqPlacementOld = "eqplacement";
inline constexpr const char* character = "character";
inline constexpr const char* mains = "mains";
}

class KilnAudioProcessor : public juce::AudioProcessor
{
public:
    KilnAudioProcessor();
    ~KilnAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // UI feedback
    float getHeatDb() const { return heatDb.load (std::memory_order_relaxed); }
    // Peak input level (after the Input trim) since the last call; the meter takes and clears it.
    float takeInputPeak (int ch) { return inputPeak[(size_t) juce::jlimit (0, 1, ch)].exchange (0.0f, std::memory_order_relaxed); }
    float takeOutputPeak (int ch) { return outputPeak[(size_t) juce::jlimit (0, 1, ch)].exchange (0.0f, std::memory_order_relaxed); }

    // Character: which physical unit this instance is. Saved with the session.
    uint32_t getSerial() const { return serial.load(); }
    void swapUnit();
    kiln::Params currentParams() const { return readParams(); }

private:
    kiln::Params readParams() const;
    void switchEngine (int osIndex);
    void runEngine (float* const* io, int numCh, int n);
    void recordBypassDelay (const juce::AudioBuffer<float>&, int numCh);
    void applyBypassDelay (juce::AudioBuffer<float>&, int numCh);

    // Host bypass: the input delayed by the reported latency, so bypassing doesn't move the
    // audio in time. It is fed while processing too, so it is primed the moment bypass starts.
    std::array<std::vector<float>, 2> bypassDelay;
    int bypassLen = 0, bypassPos = 0;

    // Oversampling change: fade out, switch engines (new latency), fade back in.
    float osFadeGain = 1.0f, osFadeStep = 0.01f;
    int pendingOs = -1;
    int osHold = 0;   // after a switch: stay silent until the new engine's output arrives, then fade in

    // While bypassed the engine keeps running on a scratch copy, so un-bypassing is seamless.
    juce::AudioBuffer<float> scratch;

    // One engine per oversampling factor, all prepared up front so switching
    // never allocates on the audio thread.
    std::array<kiln::Engine, 4> engines;
    int activeOs = 3;
    std::atomic<float> heatDb { -120.0f };
    std::array<std::atomic<float>, 2> inputPeak {}, outputPeak {};
    void storeInputPeak (const juce::AudioBuffer<float>&, int numCh);
    // Peaks for the meters: L and R, or mid and side while the stereo mode is M/S.
    void storePeak (std::array<std::atomic<float>, 2>&, const juce::AudioBuffer<float>&, int numCh, float gain);

    std::atomic<float>* pDrive = nullptr;
    std::atomic<float>* pSlam = nullptr;
    std::atomic<float>* pStyle = nullptr;
    std::atomic<float>* pTone = nullptr;
    std::atomic<float>* pLowCut = nullptr;
    std::atomic<float>* pBump = nullptr;
    std::atomic<float>* pHighCut = nullptr;
    std::atomic<float>* pSteep = nullptr;
    std::atomic<float>* pMix = nullptr;
    std::atomic<float>* pOutput = nullptr;
    std::atomic<float>* pAuto = nullptr;
    std::atomic<float>* pOs = nullptr;
    std::atomic<float>* pEqLink = nullptr, * pEqLinkPlace = nullptr;
    std::atomic<float>* pPreHighCut = nullptr, * pPreSteep = nullptr, * pPostLowCut = nullptr, * pPostBump = nullptr, * pPostTone = nullptr;
    std::atomic<float>* pDelta = nullptr;
    std::atomic<float>* pInput = nullptr;
    std::atomic<float>* pStereo = nullptr;
    std::atomic<float>* pFocus = nullptr;
    std::atomic<float>* pChar = nullptr;
    std::atomic<float>* pMains = nullptr;
    std::atomic<uint32_t> serial { 1 };
    void setSerial (uint32_t);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KilnAudioProcessor)
};
