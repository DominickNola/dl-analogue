#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace dl_analogue {

namespace {
constexpr double kRefDbValues[] = { -20.0, -18.0, -16.0, -14.0, -12.0, -10.0, -9.0, -8.0, -6.0 };
}

double DLAnalogueAudioProcessor::getRefDbFSFromIndex(int index) noexcept {
    const int clamped = std::clamp(index, 0, static_cast<int>(std::size(kRefDbValues)) - 1);
    return kRefDbValues[clamped];
}

DLAnalogueAudioProcessor::DLAnalogueAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, "DLAnalogueState", createParameterLayout()) {
    setLatencySamples(0);
}

juce::AudioProcessorValueTreeState::ParameterLayout DLAnalogueAudioProcessor::createParameterLayout() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"meter_mode", 1}, "Meter Mode",
        juce::StringArray{"VU", "VU Fast", "PPM"}, 0));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"lineup", 1}, "LineUp",
        juce::StringArray{"LineUp  +4 dBu", "LineUp  0 dBu", "LineUp  +6 dBu", "LineUp  -10 dBV"}, 0));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"ref_dbfs", 1}, "Reference",
        juce::StringArray{"Ref  -20.0 dBFS", "Ref  -18.0 dBFS", "Ref  -16.0 dBFS",
                          "Ref  -14.0 dBFS", "Ref  -12.0 dBFS", "Ref  -10.0 dBFS",
                          "Ref  -9.0 dBFS", "Ref  -8.0 dBFS", "Ref  -6.0 dBFS"},
        1)); // Default -18.0 dBFS

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"routing", 1}, "Routing",
        juce::StringArray{"Stereo", "Mid / Side", "Mono"}, 0));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"peak_hold", 1}, "Peak Needle",
        juce::StringArray{"Auto 2s", "Infinite Hold", "Off"}, 0));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{"palette", 1}, "Palette",
        juce::StringArray{"Console Slate", "Warm Tungsten", "Midnight Phosphor"}, 0));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{"collapsed", 1}, "Meters Only", false));

    return { params.begin(), params.end() };
}

void DLAnalogueAudioProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/) {
    setLatencySamples(0);
    meterEngine_.prepare(sampleRate);
    syncEngineParameters();
}

void DLAnalogueAudioProcessor::releaseResources() {
    meterEngine_.reset();
}

bool DLAnalogueAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto& mainIn = layouts.getMainInputChannelSet();
    const auto& mainOut = layouts.getMainOutputChannelSet();
    if (mainIn != mainOut) {
        return false;
    }
    return mainIn == juce::AudioChannelSet::stereo() || mainIn == juce::AudioChannelSet::mono();
}

void DLAnalogueAudioProcessor::syncEngineParameters() noexcept {
    if (auto* p = apvts_.getRawParameterValue("meter_mode")) {
        meterEngine_.setMeterMode(static_cast<MeterMode>(static_cast<int>(p->load())));
    }
    if (auto* p = apvts_.getRawParameterValue("ref_dbfs")) {
        meterEngine_.setReferenceDbFS(getRefDbFSFromIndex(static_cast<int>(p->load())));
    }
    if (auto* p = apvts_.getRawParameterValue("routing")) {
        meterEngine_.setRouting(static_cast<ChannelRouting>(static_cast<int>(p->load())));
    }
    if (auto* p = apvts_.getRawParameterValue("peak_hold")) {
        meterEngine_.setPeakHoldMode(static_cast<PeakHoldMode>(static_cast<int>(p->load())));
    }
}

void DLAnalogueAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& /*midi*/) {
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numSamples <= 0 || numChannels <= 0) {
        return;
    }

    syncEngineParameters();

    const float* left = buffer.getReadPointer(0);
    const float* right = (numChannels > 1) ? buffer.getReadPointer(1) : left;

    // Pure bit-exact zero-latency audio pass-through: audio buffer is never modified
    meterEngine_.processBlock(left, right, numSamples);
}

juce::AudioProcessorEditor* DLAnalogueAudioProcessor::createEditor() {
    return new DLAnalogueAudioProcessorEditor(*this);
}

void DLAnalogueAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts_.copyState();
    state.setProperty("editorWidth", savedWidth_.load(std::memory_order_relaxed), nullptr);
    state.setProperty("editorHeight", savedHeight_.load(std::memory_order_relaxed), nullptr);
    if (auto xml = state.createXml()) {
        copyXmlToBinary(*xml, destData);
    }
}

void DLAnalogueAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes)) {
        if (xml->hasTagName(apvts_.state.getType())) {
            auto tree = juce::ValueTree::fromXml(*xml);
            const int w = tree.getProperty("editorWidth", 780);
            const int h = tree.getProperty("editorHeight", 430);
            savedWidth_.store(std::clamp(w, 320, 1800), std::memory_order_relaxed);
            savedHeight_.store(std::clamp(h, 130, 1100), std::memory_order_relaxed);
            apvts_.replaceState(tree);
        }
    }
}

} // namespace dl_analogue

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new dl_analogue::DLAnalogueAudioProcessor();
}
