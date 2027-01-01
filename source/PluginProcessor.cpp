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
    // Cache raw parameter pointers once so the audio thread never does string lookups
    meterModeParam_ = apvts_.getRawParameterValue("meter_mode");
    refParam_ = apvts_.getRawParameterValue("ref_dbfs");
    routingParam_ = apvts_.getRawParameterValue("routing");
    peakHoldParam_ = apvts_.getRawParameterValue("peak_hold");
}

int DLAnalogueAudioProcessor::getChoiceIndex(const char* paramId, int numChoices) const noexcept {
    if (const auto* p = apvts_.getRawParameterValue(paramId)) {
        return state_safety::choiceIndex(p->load(std::memory_order_relaxed), numChoices);
    }
    return 0;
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

    // Note: palette and collapsed ("Meters Only") are UI preferences persisted in the
    // plugin state rather than host-automatable parameters.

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
    using state_safety::choiceIndex;
    if (meterModeParam_ != nullptr) {
        meterEngine_.setMeterMode(static_cast<MeterMode>(
            choiceIndex(meterModeParam_->load(std::memory_order_relaxed), kNumMeterModes)));
    }
    if (refParam_ != nullptr) {
        meterEngine_.setReferenceDbFS(getRefDbFSFromIndex(
            choiceIndex(refParam_->load(std::memory_order_relaxed), kNumRefLevels, 1)));
    }
    if (routingParam_ != nullptr) {
        meterEngine_.setRouting(static_cast<ChannelRouting>(
            choiceIndex(routingParam_->load(std::memory_order_relaxed), kNumRoutings)));
    }
    if (peakHoldParam_ != nullptr) {
        meterEngine_.setPeakHoldMode(static_cast<PeakHoldMode>(
            choiceIndex(peakHoldParam_->load(std::memory_order_relaxed), kNumPeakHoldModes)));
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
    state.setProperty("palette", paletteIndex_.load(std::memory_order_relaxed), nullptr);
    state.setProperty("collapsed", collapsed_.load(std::memory_order_relaxed), nullptr);
    if (auto xml = state.createXml()) {
        copyXmlToBinary(*xml, destData);
    }
}

namespace {
// Reads a numeric property defensively: non-numeric / NaN / Inf => fallback.
int readIntProperty(const juce::ValueTree& tree, const juce::Identifier& id, int fallback, int lo, int hi) {
    const auto& v = tree.getProperty(id);
    if (v.isVoid()) {
        return fallback;
    }
    const double d = static_cast<double>(v);
    if (!std::isfinite(d)) {
        return fallback;
    }
    return static_cast<int>(std::lround(std::clamp(d, static_cast<double>(lo), static_cast<double>(hi))));
}

// Legacy (v1.0.0) sessions stored palette / collapsed as PARAM children.
int readLegacyParam(const juce::ValueTree& tree, const juce::String& paramId, int fallback, int lo, int hi) {
    const auto child = tree.getChildWithProperty("id", paramId);
    return child.isValid() ? readIntProperty(child, "value", fallback, lo, hi) : fallback;
}
} // namespace

void DLAnalogueAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    // Host-supplied state is untrusted (it comes from project / preset files).
    if (!state_safety::isStateBlobAcceptable(data, sizeInBytes)) {
        return;
    }

    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName(apvts_.state.getType())) {
        return;
    }

    auto tree = juce::ValueTree::fromXml(*xml);
    if (!tree.isValid()) {
        return;
    }

    savedWidth_.store(readIntProperty(tree, "editorWidth", 780, 320, 1800), std::memory_order_relaxed);
    savedHeight_.store(readIntProperty(tree, "editorHeight", 430, 128, 1100), std::memory_order_relaxed);

    const int legacyPalette = readLegacyParam(tree, "palette", 0, 0, kNumPalettes - 1);
    const int legacyCollapsed = readLegacyParam(tree, "collapsed", 0, 0, 1);
    paletteIndex_.store(readIntProperty(tree, "palette", legacyPalette, 0, kNumPalettes - 1), std::memory_order_relaxed);
    collapsed_.store(readIntProperty(tree, "collapsed", legacyCollapsed, 0, 1) != 0, std::memory_order_relaxed);

    // Keep only PARAM children for known parameters with finite numeric values.
    // Anything else (unknown ids, legacy palette/collapsed, "nan", "inf") is
    // dropped so the parameter falls back to its default instead of feeding
    // NaN into JUCE's range conversion.
    for (int i = tree.getNumChildren(); --i >= 0;) {
        const auto child = tree.getChild(i);
        const auto paramId = child.getProperty("id").toString();
        const auto& value = child.getProperty("value");
        const bool known = apvts_.getParameter(paramId) != nullptr;
        const bool finite = !value.isVoid() && std::isfinite(static_cast<double>(value));
        if (!known || !finite) {
            tree.removeChild(i, nullptr);
        }
    }

    apvts_.replaceState(tree);
}

} // namespace dl_analogue

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new dl_analogue::DLAnalogueAudioProcessor();
}
