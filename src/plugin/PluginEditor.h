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
    juce::String unit, minimumLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

    void attach(juce::Component& parent, juce::AudioProcessorValueTreeState& apvts,
                const char* paramId, const juce::String& text);
    void place(int centreX, int centreY);  // centre of the knob on the panel
    void refreshValue();
};

// "Amp" tab: the front panel, in the same order as the original amp:
// NORMAL (Volume, Treble, Mid, Bass), TUBE DRIVE (Gain, Treble, Mid, Bass, Volume,
// Drive Select, channel LED), MASTER (Reverb).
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
    KnobWithLabel reverb_;
    struct PanelSwitch : juce::TextButton {
        explicit PanelSwitch(bool blueLed) : blue(blueLed) {}
        const bool blue;
        void paintButton(juce::Graphics&,bool,bool) override;
    } driveButton_{false}, sendButton_{true};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> driveAttach_, sendAttach_;

};

// "Cabinet" tab. CAB SIM switches the whole section. The MIC mixer has a row
// for the built-in speaker and enclosure model and four rows for impulse
// files loaded by the user.
class CabinetPage : public juce::Component, private juce::Timer {
public:
    explicit CabinetPage(Rock700Processor& processor);
    ~CabinetPage() override;
    void paint(juce::Graphics&) override;
    void resized() override;

    // The editor uses a file chooser. Tests call this directly.
    void loadFile(int slot, const juce::File& file);

private:
    using State=juce::AudioProcessorValueTreeState;
    struct Row {
        juce::Label name;
        juce::TextButton load{"Load"}, clear;
        juce::Slider level;
        juce::TextButton mute{"Mute"}, flip;
        std::unique_ptr<State::SliderAttachment> levelLink;
        std::unique_ptr<State::ButtonAttachment> muteLink, flipLink;
    };
    void timerCallback() override;
    void choose(int slot);

    Rock700Processor& processor_;
    State& state_;
    juce::ToggleButton cabinetButton_{"CAB SIM"};
    std::unique_ptr<State::ButtonAttachment> cabAttach_;
    std::array<Row,1+rock700::CabinetIR::slots> rows_;  // row 0 is the model
    std::unique_ptr<juce::FileChooser> chooser_;
    juce::File lastFolder_;
    int shownRevision_=-1;

    juce::ToggleButton loadButton_{"Speaker load"}, sagButton_{"Power sag"};
    std::unique_ptr<State::ButtonAttachment> loadAttach_, sagOnAttach_;
    juce::Slider loadKnob_, sagKnob_;
    std::unique_ptr<State::SliderAttachment> loadKnobAttach_, sagKnobAttach_;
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
    juce::TextButton helpButton_{"?"};
    struct Manual : juce::Component {
        Manual();
        void paint(juce::Graphics&) override;
        void resized() override;
        bool keyPressed(const juce::KeyPress&) override;
        void mouseDown(const juce::MouseEvent&) override;
        juce::TextButton close{"X"};
    } manual_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Rock700Editor)
};
