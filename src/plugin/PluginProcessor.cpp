#include "PluginProcessor.h"

#include "ParameterIDs.h"
#include "PluginEditor.h"
#include "dsp/Presets.h"

Rock700Processor::Rock700Processor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createParameterLayout()) {}

juce::AudioProcessorValueTreeState::ParameterLayout Rock700Processor::createParameterLayout() {
    using juce::AudioParameterBool;
    using juce::AudioParameterFloat;
    using juce::NormalisableRange;
    using juce::ParameterID;

    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // Defaults are the "Init" preset: every knob at 12 o'clock (5).
    auto knob = [&params](const char* id, const char* name, float def) {
        params.push_back(std::make_unique<AudioParameterFloat>(
            ParameterID{id, 1}, name, NormalisableRange<float>(0.0f, 10.0f, 0.01f), def));
    };

    knob(ids::volumeN, "Normal Volume", 5.0f);
    knob(ids::trebleN, "Normal Treble", 5.0f);
    knob(ids::midN, "Normal Mid", 5.0f);
    knob(ids::bassN, "Normal Bass", 5.0f);

    knob(ids::gain, "Drive Gain", 5.0f);
    knob(ids::volumeD, "Drive Volume", 5.0f);
    knob(ids::trebleD, "Drive Treble", 5.0f);
    knob(ids::midD, "Drive Mid", 5.0f);
    knob(ids::bassD, "Drive Bass", 5.0f);

    knob(ids::reverb, "Reverb", 5.0f);
    params.push_back(std::make_unique<AudioParameterBool>(
        ParameterID{ids::drive, 1}, "Drive Select", false));
    params.push_back(std::make_unique<AudioParameterBool>(
        ParameterID{ids::cabinet, 1}, "Cabinet", true));
    params.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID{ids::outputDb, 1}, "Output", NormalisableRange<float>(-24.0f, 6.0f, 0.1f), -6.0f));

    return { params.begin(), params.end() };
}

rock700::Settings Rock700Processor::readSettings() const {
    auto v = [this](const char* id) { return apvts.getRawParameterValue(id)->load(); };
    rock700::Settings s;
    s.drive = v(ids::drive) > 0.5f;
    s.volumeN = v(ids::volumeN);
    s.trebleN = v(ids::trebleN);
    s.midN = v(ids::midN);
    s.bassN = v(ids::bassN);
    s.gain = v(ids::gain);
    s.volumeD = v(ids::volumeD);
    s.trebleD = v(ids::trebleD);
    s.midD = v(ids::midD);
    s.bassD = v(ids::bassD);
    s.reverb = v(ids::reverb);
    s.cabinet = v(ids::cabinet) > 0.5f;
    return s;
}

void Rock700Processor::applyPreset(int index) {
    const auto& list = rock700::presets();
    if (index < 0 || index >= static_cast<int>(list.size())) return;
    const rock700::Settings& s = list[static_cast<size_t>(index)].settings;

    // The cabinet switch is not part of the amp presets, so it is left alone.
    auto set = [this](const char* id, float value) {
        if (auto* p = apvts.getParameter(id))
            p->setValueNotifyingHost(p->convertTo0to1(value));
    };
    set(ids::volumeN, static_cast<float>(s.volumeN));
    set(ids::trebleN, static_cast<float>(s.trebleN));
    set(ids::midN, static_cast<float>(s.midN));
    set(ids::bassN, static_cast<float>(s.bassN));
    set(ids::gain, static_cast<float>(s.gain));
    set(ids::volumeD, static_cast<float>(s.volumeD));
    set(ids::trebleD, static_cast<float>(s.trebleD));
    set(ids::midD, static_cast<float>(s.midD));
    set(ids::bassD, static_cast<float>(s.bassD));
    set(ids::reverb, static_cast<float>(s.reverb));
    set(ids::drive, s.drive ? 1.0f : 0.0f);
}

bool Rock700Processor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto& out = layouts.getMainOutputChannelSet();
    const auto& in = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return in == out;
}

void Rock700Processor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    oversampling_.initProcessing(static_cast<size_t>(samplesPerBlock));
    oversampling_.reset();

    const double oversampledRate = sampleRate * 4.0;  // 2^2 from the constructor
    for (auto& ch : channels_) ch.prepare(oversampledRate);

    setLatencySamples(static_cast<int>(oversampling_.getLatencyInSamples()));
}

void Rock700Processor::releaseResources() {
    oversampling_.reset();
}

void Rock700Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;

    const int numCh = juce::jmin(buffer.getNumChannels(), 2);
    if (numCh == 0 || buffer.getNumSamples() == 0) return;

    const rock700::Settings settings = readSettings();
    for (int ch = 0; ch < numCh; ++ch) channels_[ch].setSettings(settings);

    juce::dsp::AudioBlock<float> block(buffer);
    auto subset = block.getSubsetChannelBlock(0, static_cast<size_t>(numCh));

    auto upBlock = oversampling_.processSamplesUp(subset);
    for (size_t ch = 0; ch < upBlock.getNumChannels(); ++ch) {
        float* data = upBlock.getChannelPointer(ch);
        const size_t n = upBlock.getNumSamples();
        for (size_t i = 0; i < n; ++i)
            data[i] = static_cast<float>(channels_[ch].process(data[i]));
    }
    oversampling_.processSamplesDown(subset);

    const float trim = juce::Decibels::decibelsToGain(apvts.getRawParameterValue(ids::outputDb)->load());
    buffer.applyGain(trim);
}

juce::AudioProcessorEditor* Rock700Processor::createEditor() {
    return new Rock700Editor(*this);
}

void Rock700Processor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void Rock700Processor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

// Plugin entry point used by the VST3 and Standalone wrappers.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new Rock700Processor();
}
