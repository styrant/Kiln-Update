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
    using AudioProcessor::processBlock;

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

    // Character: which physical unit this instance is. Saved with the session.
    uint32_t getSerial() const { return serial.load(); }
    void swapUnit();
    kiln::Params currentParams() const { return readParams(); }

private:
    kiln::Params readParams() const;
    void switchEngine (int osIndex);

    // One engine per oversampling factor, all prepared up front so switching
    // never allocates on the audio thread.
    std::array<kiln::Engine, 4> engines;
    int activeOs = 3;
    std::atomic<float> heatDb { -120.0f };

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
    std::atomic<float>* pChar = nullptr;
    std::atomic<float>* pMains = nullptr;
    std::atomic<uint32_t> serial { 1 };
    void setSerial (uint32_t);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KilnAudioProcessor)
};
