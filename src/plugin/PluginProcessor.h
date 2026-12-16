#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "dsp/AmpChannel.h"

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
    double getTailLengthSeconds() const override { return 2.0; }  // reverb tail

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // Sets all amp knobs and the drive switch to the preset at `index`
    // (see rock700::presets()). The cabinet switch is not changed.
    void applyPreset(int index);

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    rock700::Settings readSettings() const;

    rock700::Channel channels_[2];
    juce::dsp::Oversampling<float> oversampling_{
        2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Rock700Processor)
};
