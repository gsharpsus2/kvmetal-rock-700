#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PanelLookAndFeel.h"
#include "PluginProcessor.h"

// One knob on the panel: the knob, its printed caption and a live value readout.
struct KnobWithLabel {
    juce::Slider slider;
    juce::Label caption;
    juce::Label value;
    juce::String unit;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

    void attach(juce::Component& parent, juce::AudioProcessorValueTreeState& apvts,
                const char* paramId, const juce::String& text);
    void place(int centreX, int centreY);  // centre of the knob on the panel
    void refreshValue();
};

// "Amp" tab: the front panel, in the same order as the original amp:
// NORMAL (Volume, Treble, Mid, Bass), TUBE DRIVE (Gain, Treble, Mid, Bass, Volume,
// Drive Select, channel LED), MASTER (Reverb), then the plugin-only Output trim.
class AmpPage : public juce::Component, private juce::Timer {
public:
    explicit AmpPage(juce::AudioProcessorValueTreeState& apvts);
    ~AmpPage() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    KnobWithLabel volumeN_, trebleN_, midN_, bassN_;
    KnobWithLabel gain_, trebleD_, midD_, bassD_, volumeD_;
    KnobWithLabel reverb_, outputDb_;
    juce::TextButton driveButton_{"DRIVE SELECT"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> driveAttach_;
    bool lastDriveState_ = false;
};

// "Cabinet" tab: on/off for the speaker and cabinet model.
class CabinetPage : public juce::Component {
public:
    explicit CabinetPage(juce::AudioProcessorValueTreeState& apvts);
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    juce::ToggleButton cabinetButton_{"Cabinet simulation ON"};
    juce::Label info_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> cabAttach_;
};

class Rock700Editor : public juce::AudioProcessorEditor {
public:
    explicit Rock700Editor(Rock700Processor&);
    ~Rock700Editor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    Rock700Processor& processor_;
    PanelLookAndFeel laf_;  // declared before the child components: destroyed after them
    juce::Label presetLabel_;
    juce::ComboBox presetBox_;
    juce::TabbedComponent tabs_{juce::TabbedButtonBar::TabsAtTop};
    AmpPage amp_;
    CabinetPage cab_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Rock700Editor)
};
