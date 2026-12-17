#include "PluginEditor.h"

#include "ParameterIDs.h"
#include "dsp/Presets.h"

namespace {
// Geometry of the front panel inside the Amp tab (pixels). Knobs sit on a 66 px grid.
constexpr int kCell = 66;
constexpr int kKnobCY = 118;  // knob centre line

const juce::Rectangle<int> kStrip{12, 12, 976, 198};   // silver front panel
const juce::Rectangle<int> kBoxNormal{74, 58, 272, 132};
const juce::Rectangle<int> kBoxDrive{358, 58, 454, 132};
const juce::Rectangle<int> kBoxMaster{818, 58, 84, 132};
const juce::Rectangle<int> kBoxOutput{914, 58, 66, 132};  // plugin-only trim
const juce::Rectangle<int> kDriveButton{704, 104, 100, 28};
const juce::Point<int> kLedCentre{754, 80};
const juce::Point<int> kInputJack{48, 118};

const juce::Colour kBg = juce::Colour::fromRGB(28, 26, 24);
const juce::Colour kTabBg = juce::Colour::fromRGB(40, 36, 32);
const juce::Colour kAccent = juce::Colour::fromRGB(190, 170, 130);
const juce::Colour kInk = juce::Colour::fromRGB(40, 36, 32);
const juce::Colour kCream = juce::Colour::fromRGB(230, 220, 200);

// Box outline with its title above the top edge. Dashed for the plugin-only section.
void drawSection(juce::Graphics& g, juce::Rectangle<int> box, const juce::String& title, bool dashed) {
    const auto r = box.toFloat();
    g.setColour(juce::Colour::fromRGB(70, 66, 62));
    if (dashed) {
        const float dash[] = {4.0f, 3.0f};
        g.drawDashedLine(juce::Line<float>(r.getX(), r.getY(), r.getRight(), r.getY()), dash, 2, 1.2f);
        g.drawDashedLine(juce::Line<float>(r.getRight(), r.getY(), r.getRight(), r.getBottom()), dash, 2, 1.2f);
        g.drawDashedLine(juce::Line<float>(r.getRight(), r.getBottom(), r.getX(), r.getBottom()), dash, 2, 1.2f);
        g.drawDashedLine(juce::Line<float>(r.getX(), r.getBottom(), r.getX(), r.getY()), dash, 2, 1.2f);
    } else {
        g.drawRoundedRectangle(r, 6.0f, 1.5f);
    }
    g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    g.setColour(kInk);
    g.drawText(title, box.getX(), box.getY() - 18, box.getWidth() + 40, 16,
               juce::Justification::left, false);
}

// Centre x of the i-th knob in a section (first cell starts 4 px inside the box).
int cellCentreX(juce::Rectangle<int> box, int i) {
    return box.getX() + 4 + i * kCell + kCell / 2;
}
}  // namespace

// ---------- KnobWithLabel ----------

void KnobWithLabel::attach(juce::Component& parent, juce::AudioProcessorValueTreeState& apvts,
                           const char* paramId, const juce::String& text) {
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    parent.addAndMakeVisible(slider);

    caption.setText(text, juce::dontSendNotification);
    caption.setJustificationType(juce::Justification::centred);
    caption.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    caption.setColour(juce::Label::textColourId, kInk);
    parent.addAndMakeVisible(caption);

    value.setJustificationType(juce::Justification::centred);
    value.setFont(juce::FontOptions(10.0f));
    value.setColour(juce::Label::textColourId, kInk);
    parent.addAndMakeVisible(value);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts, paramId, slider);
}

void KnobWithLabel::place(int centreX, int centreY) {
    slider.setBounds(centreX - kCell / 2, centreY - kCell / 2, kCell, kCell);
    caption.setBounds(centreX - kCell / 2, centreY + 34, kCell, 14);
    value.setBounds(centreX - kCell / 2, centreY + 48, kCell, 14);
}

void KnobWithLabel::refreshValue() {
    value.setText(juce::String(slider.getValue(), 1) + unit, juce::dontSendNotification);
}

// ---------- AmpPage ----------

AmpPage::AmpPage(juce::AudioProcessorValueTreeState& apvts) {
    volumeN_.attach(*this, apvts, ids::volumeN, "VOLUME");
    trebleN_.attach(*this, apvts, ids::trebleN, "TREBLE");
    midN_.attach(*this, apvts, ids::midN, "MID");
    bassN_.attach(*this, apvts, ids::bassN, "BASS");

    gain_.attach(*this, apvts, ids::gain, "GAIN");
    trebleD_.attach(*this, apvts, ids::trebleD, "TREBLE");
    midD_.attach(*this, apvts, ids::midD, "MID");
    bassD_.attach(*this, apvts, ids::bassD, "BASS");
    volumeD_.attach(*this, apvts, ids::volumeD, "VOLUME");

    reverb_.attach(*this, apvts, ids::reverb, "REVERB");
    outputDb_.attach(*this, apvts, ids::outputDb, "OUTPUT");
    outputDb_.unit = " dB";

    driveButton_.setClickingTogglesState(true);
    driveButton_.setColour(juce::TextButton::buttonColourId, juce::Colour::fromRGB(52, 48, 44));
    driveButton_.setColour(juce::TextButton::buttonOnColourId, kAccent);
    driveButton_.setColour(juce::TextButton::textColourOffId, kCream);
    driveButton_.setColour(juce::TextButton::textColourOnId, juce::Colours::black);
    addAndMakeVisible(driveButton_);
    driveAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts, ids::drive, driveButton_);

    startTimerHz(15);
}

AmpPage::~AmpPage() {
    stopTimer();
}

void AmpPage::paint(juce::Graphics& g) {
    g.fillAll(kBg);

    // Front panel: light metal strip.
    const auto strip = kStrip.toFloat();
    juce::ColourGradient metal(juce::Colour::fromRGB(226, 226, 222), strip.getX(), strip.getY(),
                               juce::Colour::fromRGB(162, 162, 158), strip.getX(), strip.getBottom(),
                               false);
    g.setGradientFill(metal);
    g.fillRoundedRectangle(strip, 8.0f);
    g.setColour(juce::Colours::black);
    g.drawRoundedRectangle(strip, 8.0f, 2.0f);

    // Input jack (cosmetic: the real panel has one, the plugin takes audio from the host).
    g.setColour(juce::Colour::fromRGB(60, 58, 56));
    g.fillEllipse(kInputJack.x - 13.0f, kInputJack.y - 13.0f, 26.0f, 26.0f);
    g.setColour(juce::Colours::black);
    g.fillEllipse(kInputJack.x - 7.0f, kInputJack.y - 7.0f, 14.0f, 14.0f);
    g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    g.setColour(kInk);
    g.drawText("INPUT", kInputJack.x - 30, kKnobCY + 34, 60, 14, juce::Justification::centred, false);

    drawSection(g, kBoxNormal, "NORMAL", false);
    drawSection(g, kBoxDrive, "TUBE DRIVE", false);
    drawSection(g, kBoxMaster, "MASTER", false);
    drawSection(g, kBoxOutput, "PLUGIN", true);

    // Channel LED: lit while the Tube Drive channel is selected.
    const bool on = driveButton_.getToggleState();
    const auto led = juce::Rectangle<float>(10.0f, 10.0f).withCentre(kLedCentre.toFloat());
    if (on) {
        g.setColour(juce::Colour::fromRGB(255, 120, 60).withAlpha(0.35f));
        g.fillEllipse(led.expanded(4.0f));
    }
    g.setColour(on ? juce::Colour::fromRGB(255, 110, 50) : juce::Colour::fromRGB(90, 60, 50));
    g.fillEllipse(led);
    g.setFont(juce::FontOptions(8.0f, juce::Font::bold));
    g.setColour(kInk);
    g.drawText("ACTIVE", kLedCentre.x - 25, kLedCentre.y + 7, 50, 12, juce::Justification::centred, false);

    g.setFont(juce::FontOptions(11.0f));
    g.setColour(kCream);
    g.drawText("Layout follows the original front panel (owner's manual, pages 6-7). "
               "OUTPUT is an extra trim of this plugin.",
               16, 216, 968, 16, juce::Justification::left, false);
}

void AmpPage::resized() {
    volumeN_.place(cellCentreX(kBoxNormal, 0), kKnobCY);
    trebleN_.place(cellCentreX(kBoxNormal, 1), kKnobCY);
    midN_.place(cellCentreX(kBoxNormal, 2), kKnobCY);
    bassN_.place(cellCentreX(kBoxNormal, 3), kKnobCY);

    gain_.place(cellCentreX(kBoxDrive, 0), kKnobCY);
    trebleD_.place(cellCentreX(kBoxDrive, 1), kKnobCY);
    midD_.place(cellCentreX(kBoxDrive, 2), kKnobCY);
    bassD_.place(cellCentreX(kBoxDrive, 3), kKnobCY);
    volumeD_.place(cellCentreX(kBoxDrive, 4), kKnobCY);

    reverb_.place(cellCentreX(kBoxMaster, 0), kKnobCY);
    outputDb_.place(cellCentreX(kBoxOutput, 0), kKnobCY);

    driveButton_.setBounds(kDriveButton);
}

void AmpPage::timerCallback() {
    for (auto* k : {&volumeN_, &trebleN_, &midN_, &bassN_, &gain_, &trebleD_, &midD_, &bassD_,
                    &volumeD_, &reverb_, &outputDb_})
        k->refreshValue();

    const bool on = driveButton_.getToggleState();
    if (on != lastDriveState_) {
        lastDriveState_ = on;
        repaint();  // moves the channel LED
    }
}

// ---------- CabinetPage ----------

CabinetPage::CabinetPage(juce::AudioProcessorValueTreeState& apvts) {
    cabAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts, ids::cabinet, cabinetButton_);
    addAndMakeVisible(cabinetButton_);

    info_.setText(
        "Speaker: stock 12-inch, 8 ohm, 75 W (P/N 025923).\n"
        "Open-back 1x12 (no rear panel). Speaker and roll-off values are ESTIMATES:\n"
        "the Thiele-Small parameters are not published.\n\n"
        "Turn the cabinet off to hear the amp output without speaker\n"
        "coloration (for example, into a cab-sim plugin of your own).",
        juce::dontSendNotification);
    info_.setJustificationType(juce::Justification::topLeft);
    info_.setFont(juce::FontOptions(14.0f));
    info_.setColour(juce::Label::textColourId, kCream);
    addAndMakeVisible(info_);
}

void CabinetPage::paint(juce::Graphics& g) {
    g.fillAll(kBg);
    g.setFont(juce::FontOptions(14.0f, juce::Font::bold));
    g.setColour(kAccent);
    g.drawText("CABINET", 20, 6, 300, 18, juce::Justification::left);
}

void CabinetPage::resized() {
    cabinetButton_.setBounds(20, 36, 260, 28);
    info_.setBounds(20, 84, 900, 150);
}

// ---------- Rock700Editor ----------

Rock700Editor::Rock700Editor(Rock700Processor& p)
    : AudioProcessorEditor(&p), processor_(p), amp_(p.apvts), cab_(p.apvts) {
    setLookAndFeel(&laf_);

    presetLabel_.setText("Preset", juce::dontSendNotification);
    presetLabel_.setFont(juce::FontOptions(14.0f));
    presetLabel_.setColour(juce::Label::textColourId, kAccent);
    addAndMakeVisible(presetLabel_);

    const auto& list = rock700::presets();
    for (size_t i = 0; i < list.size(); ++i)
        presetBox_.addItem(list[i].name, static_cast<int>(i) + 1);
    presetBox_.setTextWhenNothingSelected("Choose a preset...");
    presetBox_.onChange = [this] {
        const int id = presetBox_.getSelectedId();
        if (id > 0) processor_.applyPreset(id - 1);
    };
    addAndMakeVisible(presetBox_);

    tabs_.setTabBarDepth(28);
    tabs_.addTab("Amp", kTabBg, &amp_, false);
    tabs_.addTab("Cabinet", kTabBg, &cab_, false);
    addAndMakeVisible(tabs_);

    setSize(1000, 312);  // 44 px header + 28 px tab bar + 240 px page
}

Rock700Editor::~Rock700Editor() {
    setLookAndFeel(nullptr);
}

void Rock700Editor::paint(juce::Graphics& g) {
    g.fillAll(kBg);
    g.setFont(juce::FontOptions(18.0f, juce::Font::bold));
    g.setColour(kCream);
    g.drawText("KVMETAL ROCK 700", 300, 10, 640, 26,
               juce::Justification::left, false);
}

void Rock700Editor::resized() {
    presetLabel_.setBounds(16, 10, 60, 26);
    presetBox_.setBounds(80, 10, 200, 26);
    tabs_.setBounds(0, 44, getWidth(), getHeight() - 44);
}
