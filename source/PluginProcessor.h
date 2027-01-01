#pragma once

#include "dsp/StereoMeterEngine.h"
#include "ui/MeterPalettes.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>

namespace dl_analogue {

class DLAnalogueAudioProcessor : public juce::AudioProcessor {
public:
    DLAnalogueAudioProcessor();
    ~DLAnalogueAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    using juce::AudioProcessor::processBlock;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts_; }
    StereoMeterEngine& getMeterEngine() noexcept { return meterEngine_; }

    // Reference level lookup table (dBFS for 0 VU)
    static double getRefDbFSFromIndex(int index) noexcept;

    // Persisted UI dimensions (recalled per session)
    int getSavedEditorWidth() const noexcept { return savedWidth_.load(std::memory_order_relaxed); }
    int getSavedEditorHeight() const noexcept { return savedHeight_.load(std::memory_order_relaxed); }
    void setSavedEditorSize(int w, int h) noexcept {
        savedWidth_.store(w, std::memory_order_relaxed);
        savedHeight_.store(h, std::memory_order_relaxed);
    }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void syncEngineParameters() noexcept;

    juce::AudioProcessorValueTreeState apvts_;
    StereoMeterEngine meterEngine_;

    std::atomic<int> savedWidth_{780};
    std::atomic<int> savedHeight_{430};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DLAnalogueAudioProcessor)
};

} // namespace dl_analogue
