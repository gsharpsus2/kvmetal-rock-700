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
const juce::Rectangle<int> kBoxMaster{824, 58, 156, 132};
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
    const auto v=slider.getValue();
    const auto text=(!minimumLabel.isEmpty() && v<=slider.getMinimum())
        ? minimumLabel : juce::String(v,v>0 && v<.05 ? 2 : 1)+unit;
    value.setText(text,juce::dontSendNotification);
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

    addAndMakeVisible(sendButton_);
    sendAttach_=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts,ids::send,sendButton_);
    sendButton_.setTooltip("Enable the mono Reverb Send bus in your DAW to separate the wet return.");
    wetOutput_.attach(*this, apvts, ids::wetOutput, "OUTPUT");
    wetOutput_.unit=" dB";
    wetOutput_.minimumLabel="MUTE";
    wetOutput_.slider.setTooltip("At -60 dB the return is silent and the spring keeps ringing.");
    reverb_.minimumLabel="BYPASS";
    reverb_.attach(*this, apvts, ids::reverb, "REVERB");
    reverb_.slider.setTooltip("Zero bypasses and clears the spring.");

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
    drawSection(g, kBoxMaster, "SPRING REVERB", false);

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
    g.drawText("Mono amp  /  Enable output 2 in your DAW for a wet-only Reverb Send.  "
               "OUTPUT sets only the wet level.",
               16, 216, 800, 16, juce::Justification::left, false);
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

    sendButton_.setBounds(832,212,155,26);
    reverb_.place(kBoxMaster.getCentreX()-36, kKnobCY);
    wetOutput_.place(kBoxMaster.getCentreX()+36,kKnobCY);

    driveButton_.setBounds(kDriveButton);
}

void AmpPage::timerCallback() {
    for (auto* k : {&volumeN_, &trebleN_, &midN_, &bassN_, &gain_, &trebleD_, &midD_, &bassD_,
                    &volumeD_, &reverb_, &wetOutput_})
        k->refreshValue();

    const bool on = driveButton_.getToggleState();
    if (on != lastDriveState_) {
        lastDriveState_ = on;
        repaint();  // moves the channel LED
    }
}

// ---------- CabinetPage ----------

namespace {
constexpr int kRowTop=44, kRowStep=38;
}

CabinetPage::CabinetPage(Rock700Processor& processor)
    : processor_(processor), state_(processor.apvts) {
    cabAttach_=std::make_unique<State::ButtonAttachment>(state_,ids::cabinet,cabinetButton_);
    cabinetButton_.setTooltip("Speaker and box model plus loaded impulses. Off sends the bare amp signal.");
    addAndMakeVisible(cabinetButton_);

    for (int i=0;i<int(rows_.size());++i) {
        auto& row=rows_[size_t(i)];
        const bool model=i==0;
        row.name.setColour(juce::Label::textColourId,kCream);
        row.name.setMinimumHorizontalScale(.7f);
        addAndMakeVisible(row.name);
        if (!model) {
            row.load.setTooltip("Load a WAV, AIFF or FLAC impulse response (first channel, up to 1 s).");
            row.load.onClick=[this,i] { choose(i-1); };
            row.clear.setButtonText(juce::String::charToString(0x00d7));
            row.clear.setTooltip("Remove this impulse");
            row.clear.setTitle("Remove impulse "+juce::String(i));
            row.clear.onClick=[this,i] { processor_.clearImpulse(i-1); timerCallback(); };
            addAndMakeVisible(row.load);
            addAndMakeVisible(row.clear);
        }
        row.level.setSliderStyle(juce::Slider::LinearHorizontal);
        row.level.setTextBoxStyle(juce::Slider::TextBoxRight,false,82,25);
        row.level.setTextValueSuffix(" dB");
        row.level.setColour(juce::Slider::trackColourId,kAccent);
        row.flip.setButtonText(juce::String::charToString(0x00d8));
        row.flip.setTooltip("Invert polarity");
        row.flip.setTitle((model ? juce::String("Model") : "IR "+juce::String(i))+" invert polarity");
        row.mute.setClickingTogglesState(true);
        row.flip.setClickingTogglesState(true);
        row.mute.setColour(juce::TextButton::buttonOnColourId,juce::Colour(0xffb34a34));
        row.flip.setColour(juce::TextButton::buttonOnColourId,juce::Colour(0xff26747a));
        addAndMakeVisible(row.level);
        addAndMakeVisible(row.mute);
        addAndMakeVisible(row.flip);
        row.levelLink=std::make_unique<State::SliderAttachment>(
            state_,model ? ids::modelLevel : ids::levels[i-1],row.level);
        row.muteLink=std::make_unique<State::ButtonAttachment>(
            state_,model ? ids::modelMute : ids::mutes[i-1],row.mute);
        row.flipLink=std::make_unique<State::ButtonAttachment>(
            state_,model ? ids::modelFlip : ids::flips[i-1],row.flip);
    }
    rows_[0].name.setText("Speaker + box (model)",juce::dontSendNotification);

    loadAttach_=std::make_unique<State::ButtonAttachment>(state_,ids::reactiveLoad,loadButton_);
    loadButton_.setTooltip("The power amp drives a speaker instead of a plain 8 ohm resistor: "
                           "more bass thump and more top end, as in a real combo.");
    sagOnAttach_=std::make_unique<State::ButtonAttachment>(state_,ids::sagOn,sagButton_);
    sagButton_.setTooltip("The power supply droops on loud hits, softening the attack. "
                          "Off keeps the supply stiff.");
    for (auto* knob : {&loadKnob_,&sagKnob_}) {
        knob->setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        knob->setTextBoxStyle(juce::Slider::TextBoxBelow,false,64,18);
        addChildComponent(*knob);
    }
    loadKnob_.setName("Speaker load amount");
    loadKnob_.setTextValueSuffix(" %");
    loadKnob_.setTooltip("How much of the speaker's effect reaches the amp. 0% is the 8 ohm resistor.");
    sagKnob_.setName("Sag amount");
    sagKnob_.setTooltip("How weak the power transformer is. 2.8 is the calibrated value.");
    loadKnobAttach_=std::make_unique<State::SliderAttachment>(state_,ids::loadAmount,loadKnob_);
    sagKnobAttach_=std::make_unique<State::SliderAttachment>(state_,ids::sagAmount,sagKnob_);
    addChildComponent(loadButton_);
    addChildComponent(sagButton_);
    addAndMakeVisible(additional_);
    additional_.onClick=[this] {
        const bool show=additional_.getToggleState();
        for (juce::Component* c : {static_cast<juce::Component*>(&loadButton_),
                                   static_cast<juce::Component*>(&sagButton_),
                                   static_cast<juce::Component*>(&loadKnob_),
                                   static_cast<juce::Component*>(&sagKnob_)})
            c->setVisible(show);
    };
    additional_.setToggleState(loadButton_.getToggleState() || !sagButton_.getToggleState(),
                               juce::dontSendNotification);
    additional_.onClick();

    timerCallback();
    startTimerHz(10);
}

CabinetPage::~CabinetPage() {
    stopTimer();
}

void CabinetPage::choose(int slot) {
    chooser_=std::make_unique<juce::FileChooser>("Load impulse response "+juce::String(slot+1),
                                                 lastFolder_,"*.wav;*.aif;*.aiff;*.flac");
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this,slot](const juce::FileChooser& chooser) {
                              const auto file=chooser.getResult();
                              if (file!=juce::File()) loadFile(slot,file);
                          });
}

void CabinetPage::loadFile(int slot, const juce::File& file) {
    lastFolder_=file.getParentDirectory();
    const auto error=processor_.loadImpulse(slot,file);
    if (error.isNotEmpty())
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                               "Impulse not loaded",error);
    timerCallback();
}

void CabinetPage::timerCallback() {
    loadKnob_.setEnabled(loadButton_.getToggleState());
    sagKnob_.setEnabled(sagButton_.getToggleState());
    const int revision=processor_.impulseRevision();
    if (revision==shownRevision_) return;
    shownRevision_=revision;
    for (int slot=0;slot<rock700::CabinetIR::slots;++slot) {
        auto& row=rows_[size_t(slot+1)];
        const auto name=processor_.impulseName(slot);
        const bool loaded=name.isNotEmpty();
        row.name.setText(loaded ? name : "Empty",juce::dontSendNotification);
        row.name.setTooltip(name);
        row.name.setColour(juce::Label::textColourId,loaded ? kCream : kCream.withAlpha(.45f));
        row.clear.setEnabled(loaded);
        row.level.setEnabled(loaded);
        row.mute.setEnabled(loaded);
        row.flip.setEnabled(loaded);
    }
}

void CabinetPage::paint(juce::Graphics& g) {
    g.fillAll(kBg);
    g.setFont(juce::FontOptions(13.f,juce::Font::bold));
    g.setColour(kAccent);
    g.drawText("MIC",150,10,60,22,juce::Justification::left);
    for (int i=0;i<int(rows_.size());++i) {
        const int y=kRowTop+kRowStep*i;
        g.setColour(kTabBg);
        g.fillRoundedRectangle(14.f,float(y-4),704.f,36.f,5.f);
        g.setColour(kAccent);
        g.drawText(i==0 ? juce::String("M") : juce::String(i),18,y,28,28,juce::Justification::centred);
    }
    g.setColour(kCream);
    g.setFont(juce::FontOptions(13.f));
    g.drawFittedText("Rows add together. Leave headroom when blending.",744,196,236,40,
                     juce::Justification::centredLeft,3);
}

void CabinetPage::resized() {
    cabinetButton_.setBounds(16,6,120,29);
    for (int i=0;i<int(rows_.size());++i) {
        const int y=kRowTop+kRowStep*i;
        auto& row=rows_[size_t(i)];
        row.name.setBounds(48,y,i==0 ? 272 : 182,28);
        row.load.setBounds(234,y,54,28);
        row.clear.setBounds(292,y,28,28);
        row.level.setBounds(328,y,258,28);
        row.mute.setBounds(594,y,58,28);
        row.flip.setBounds(660,y,43,28);
    }
    additional_.setBounds(737,7,230,27);
    loadButton_.setBounds(737,56,160,28);
    loadKnob_.setBounds(912,40,72,74);
    sagButton_.setBounds(737,132,160,28);
    sagKnob_.setBounds(912,116,72,74);
}

// ---------- Rock700Editor ----------

Rock700Editor::Rock700Editor(Rock700Processor& p)
    : AudioProcessorEditor(&p), processor_(p), amp_(p.apvts), cab_(p) {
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
