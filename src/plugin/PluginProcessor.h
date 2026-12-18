#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "dsp/AmpChannel.h"
#include "CabinetIR.h"

// VST3 / Standalone processor. Runs two mono rock700::Channel instances (L and R)
// inside 4x oversampling, which keeps the nonlinear stages from aliasing.
class Rock700Processor : public juce::AudioProcessor {
public:
    Rock700Processor();
    ~Rock700Processor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }  // reverb tail

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // Sets all amp knobs and the drive switch to the preset at `index`
    // (see rock700::presets()). The cabinet section is not changed.
    void applyPreset(int index);

    // User impulse slots 0-3. Loading reads, trims and normalises the file
    // and returns an error message, or an empty string on success. The
    // processed impulse is saved with the project, so the file may move later.
    juce::String loadImpulse(int slot, const juce::File& file);
    juce::String loadImpulse(int slot, juce::AudioBuffer<float> impulse, double rate,
                             const juce::String& name);
    void clearImpulse(int slot);
    juce::String impulseName(int slot) const;
    int impulseRevision() const noexcept { return impulseRevision_.load(); }

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    rock700::Settings readSettings() const;

    struct UserImpulse {
        juce::String name;
        juce::AudioBuffer<float> samples;
        double rate=0;
    };
    void storeImpulse(int slot, UserImpulse impulse);

    rock700::Channel channel_;
    rock700::CabinetIR ir_;
    std::array<UserImpulse,rock700::CabinetIR::slots> impulses_;
    juce::CriticalSection impulseLock_;
    std::atomic<int> impulseRevision_{0};
    juce::AudioBuffer<float> lanes_;
    juce::dsp::Oversampling<float> oversampling_{
        3, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Rock700Processor)
};
