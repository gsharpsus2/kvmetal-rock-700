#include "PluginEditor.h"

#include "ParameterIDs.h"
#include "dsp/Presets.h"

namespace {
constexpr int kCell=76, kKnobCY=111;
const juce::Rectangle<int> kStrip{10,22,980,191};
const juce::Rectangle<int> kBoxNormal{28,37,322,161};
const juce::Rectangle<int> kBoxDrive{366,37,438,161};
const juce::Rectangle<int> kBoxMaster{820,37,154,161};
const juce::Colour kBg = juce::Colour::fromRGB(28, 26, 24);
const juce::Colour kTabBg = juce::Colour::fromRGB(40, 36, 32);
const juce::Colour kAccent = juce::Colour::fromRGB(190, 170, 130);
const juce::Colour kInk = juce::Colour::fromRGB(40, 36, 32);
const juce::Colour kCream = juce::Colour::fromRGB(230, 220, 200);

void drawSection(juce::Graphics& g, juce::Rectangle<int> box, const juce::String& title) {
    juce::Graphics::ScopedSaveState save(g);
    g.setColour(kInk);
    g.drawRect(box);
    g.addTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi)
                   .translated(float(box.getX()),float(box.getCentreY())));
    g.setFont(juce::Font(juce::FontOptions(17.f,juce::Font::bold)).withHorizontalScale(.76f));
    const int w=title=="TUBE DRIVE" ? 96 : 74;
    g.setColour(juce::Colour(0xfff6f6f4));
    g.fillRect(-w/2,-9,w,18);
    g.setColour(kInk);
    g.drawText(title,-w/2,-11,w,22,juce::Justification::centred);
}

int cellCentreX(juce::Rectangle<int> box,int i) { return box.getX()+52+i*kCell; }
}  // namespace

// ---------- KnobWithLabel ----------

void KnobWithLabel::attach(juce::Component& parent, juce::AudioProcessorValueTreeState& apvts,
                           const char* paramId, const juce::String& text) {
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    parent.addAndMakeVisible(slider);

    caption.setText(text, juce::dontSendNotification);
    caption.setJustificationType(juce::Justification::centred);
    caption.setFont(juce::Font(juce::FontOptions(16.f,juce::Font::bold)).withHorizontalScale(.78f));
    caption.setColour(juce::Label::textColourId, kInk);
    parent.addAndMakeVisible(caption);

    value.setJustificationType(juce::Justification::centred);
    value.setFont(juce::FontOptions(12.f));
    value.setColour(juce::Label::textColourId, kInk);
    parent.addAndMakeVisible(value);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts, paramId, slider);
    refreshValue();
}

void KnobWithLabel::place(int centreX, int centreY) {
    slider.setBounds(centreX - kCell / 2, centreY - kCell / 2, kCell, kCell);
    caption.setBounds(centreX - kCell / 2, centreY + 40, kCell, 20);
    value.setBounds(centreX - kCell / 2, centreY + 60, kCell, 16);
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

    sendButton_.setClickingTogglesState(true);
    sendButton_.setButtonText("Reverb Send");
    sendButton_.setTitle("Reverb Send");
    addAndMakeVisible(sendButton_);
    sendAttach_=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts,ids::send,sendButton_);
    reverb_.minimumLabel="MUTE";
    reverb_.attach(*this, apvts, ids::reverb, "REVERB");

    driveButton_.setClickingTogglesState(true);
    driveButton_.setTitle("Drive Select");
    driveButton_.setButtonText("Drive Select");
    addAndMakeVisible(driveButton_);
    driveAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts, ids::drive, driveButton_);

    startTimerHz(15);
}

AmpPage::~AmpPage() {
    stopTimer();
}

void AmpPage::PanelSwitch::paintButton(juce::Graphics& g,bool hover,bool down) {
    const bool on=getToggleState();
    const float x=getWidth()*.5f;
    auto led=juce::Rectangle<float>(14,14).withCentre({x,20.f});
    if (on) {
        g.setGradientFill(juce::ColourGradient(juce::Colour(blue?0xff008aff:0xffff1717),x,20,juce::Colour(blue?0x000066ff:0x00ff0000),x+20,20,true));
        g.fillEllipse(led.expanded(13));
    }
    g.setColour(juce::Colour(0xff211b1b));
    g.fillEllipse(led.expanded(2));
    g.setGradientFill(juce::ColourGradient(juce::Colour(blue ? (on?0xffb9faff:0xff335475) : (on?0xffffa99a:0xff753431)),x-2,17,
                       juce::Colour(blue ? (on?0xff006eff:0xff08172a) : (on?0xffed0000:0xff280908)),x+4,24,true));
    g.fillEllipse(led);
    auto frame=juce::Rectangle<float>(23,23).withCentre({x,57.f});
    g.setColour(hover || hasKeyboardFocus(false) ? juce::Colour(0xff97532b) : juce::Colours::black);
    g.fillRect(frame);
    const auto face=frame.reduced(down?4.f:on?3.f:2.f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(on?0xff484848:0xffababab),x,46,
                       juce::Colour(on?0xff797979:0xff424242),x,67,false));
    g.fillRect(face);
    g.setColour(kInk);
    g.setFont(juce::Font(juce::FontOptions(11.f,juce::Font::bold)).withHorizontalScale(.8f));
    g.drawFittedText(blue?"REVERB SEND":"DRIVE SELECT",0,72,getWidth(),16,juce::Justification::centred,1);
}

void AmpPage::paint(juce::Graphics& g) {
    g.fillAll(kBg);
    juce::ColourGradient metal(juce::Colour(0xff737373),0,22,juce::Colour(0xff696969),0,213,false);
    metal.addColour(.10,juce::Colour(0xffcececc));
    metal.addColour(.31,juce::Colour(0xfff6f6f4));
    metal.addColour(.69,juce::Colour(0xfff6f6f4));
    metal.addColour(.89,juce::Colour(0xffcdcdcc));
    g.setGradientFill(metal);
    g.fillRect(kStrip);
    drawSection(g,kBoxNormal,"NORMAL");
    drawSection(g,kBoxDrive,"TUBE DRIVE");
    drawSection(g,kBoxMaster,"MASTER");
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
    volumeD_.place(761, kKnobCY);

    sendButton_.setBounds(910,75,62,92);
    reverb_.place(870, kKnobCY);

    driveButton_.setBounds(674,75,50,92);
}

void AmpPage::timerCallback() {
    for (auto* k : {&volumeN_, &trebleN_, &midN_, &bassN_, &gain_, &trebleD_, &midD_, &bassD_,
                    &volumeD_, &reverb_})
        k->refreshValue();
}

// ---------- CabinetPage ----------

namespace {
constexpr int kRowTop=44, kRowStep=38;
}

CabinetPage::CabinetPage(Rock700Processor& processor)
    : processor_(processor), state_(processor.apvts) {
    cabAttach_=std::make_unique<State::ButtonAttachment>(state_,ids::cabinet,cabinetButton_);
    addAndMakeVisible(cabinetButton_);

    for (int i=0;i<int(rows_.size());++i) {
        auto& row=rows_[size_t(i)];
        const bool model=i==0;
        row.name.setColour(juce::Label::textColourId,kCream);
        row.name.setMinimumHorizontalScale(.7f);
        addAndMakeVisible(row.name);
        if (!model) {
            row.load.onClick=[this,i] { choose(i-1); };
            row.clear.setButtonText(juce::String::charToString(0x00d7));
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
    sagOnAttach_=std::make_unique<State::ButtonAttachment>(state_,ids::sagOn,sagButton_);
    for (auto* knob : {&loadKnob_,&sagKnob_}) {
        knob->setSliderStyle(juce::Slider::LinearHorizontal);
        knob->setColour(juce::Slider::trackColourId,kAccent);
        knob->setTextBoxStyle(juce::Slider::TextBoxRight,false,64,25);
        addAndMakeVisible(*knob);
    }
    loadKnob_.setName("Speaker load amount");
    loadKnob_.setTextValueSuffix(" %");
    sagKnob_.setName("Sag amount");
    loadKnobAttach_=std::make_unique<State::SliderAttachment>(state_,ids::loadAmount,loadKnob_);
    sagKnobAttach_=std::make_unique<State::SliderAttachment>(state_,ids::sagAmount,sagKnob_);
    addAndMakeVisible(loadButton_);
    addAndMakeVisible(sagButton_);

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
    loadButton_.setBounds(737,24,230,28);
    loadKnob_.setBounds(737,54,247,28);
    sagButton_.setBounds(737,114,230,28);
    sagKnob_.setBounds(737,144,247,28);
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
    bool initial=true;
    for (auto* param : p.getParameters())
        if (std::abs(param->getValue()-param->getDefaultValue())>1.e-5f) initial=false;
    presetBox_.setTextWhenNothingSelected(initial ? "Init" : "Choose a preset...");
    presetBox_.onChange = [this] {
        const int id = presetBox_.getSelectedId();
        if (id<=0) return;
        processor_.applyPreset(id-1);
        // Allow reapplying the same preset after manual edits.
        presetBox_.setTextWhenNothingSelected(presetBox_.getItemText(id-1));
        presetBox_.setSelectedId(0,juce::dontSendNotification);
    };
    addAndMakeVisible(presetBox_);

    tabs_.setTabBarDepth(28);
    tabs_.addTab("Amp", kTabBg, &amp_, false);
    tabs_.addTab("Cabinet", kTabBg, &cab_, false);
    addAndMakeVisible(tabs_);

    helpButton_.setTitle("Quick guide");
    addAndMakeVisible(helpButton_);
    addChildComponent(manual_);
    helpButton_.onClick=[this] {
        manual_.setVisible(true);
        if (isShowing()) manual_.close.grabKeyboardFocus();
    };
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
    helpButton_.setBounds(946,8,38,28);
    manual_.setBounds(getLocalBounds());
    tabs_.setBounds(0, 44, getWidth(), getHeight() - 44);
}

Rock700Editor::Manual::Manual() {
    close.setTitle("Close");
    close.onClick=[this] { setVisible(false); };
    addAndMakeVisible(close);
}
void Rock700Editor::Manual::resized() { close.setBounds(869,34,30,26); }
bool Rock700Editor::Manual::keyPressed(const juce::KeyPress& key) {
    if (key!=juce::KeyPress::escapeKey) return false;
    setVisible(false);
    return true;
}
void Rock700Editor::Manual::mouseDown(const juce::MouseEvent& e) {
    if (!getLocalBounds().reduced(80,18).contains(e.getPosition())) setVisible(false);
}
void Rock700Editor::Manual::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xaa000000));
    auto panel=getLocalBounds().reduced(80,18).toFloat();
    g.setColour(kBg);
    g.fillRoundedRectangle(panel,8);
    g.setColour(kAccent);
    g.drawRoundedRectangle(panel,8,1);
    g.setFont(juce::FontOptions(19.f,juce::Font::bold));
    g.drawText(juce::String::fromUTF8(u8"ROCK 700   /   Краткое руководство"),108,32,700,30,juce::Justification::left);
    auto row=[&](int y,const char* title,const char* body) {
        g.setColour(kAccent);
        g.setFont(juce::FontOptions(14.f,juce::Font::bold));
        g.drawText(title,108,y,139,20,juce::Justification::left);
        g.setColour(kCream);
        g.setFont(juce::FontOptions(15.f));
        g.drawFittedText(juce::String::fromUTF8(body),254,y,640,40,juce::Justification::topLeft,2);
    };
    row(77,"DRIVE SELECT",u8"Красный индикатор означает перегруз. Нажмите квадратную кнопку для чистого звука.\nGain задаёт перегруз, Volume регулирует громкость выбранного канала.");
    row(119,"REVERB",u8"Ручка регулирует возврат пружин. При выключенном Send оба канала звучат одинаково.\nСиний Reverb Send разделяет стереовыход. Слева гитара, справа только реверб.");
    row(161,"CAB SIM",u8"Строка M включает модель кабинета. В строки 1–4 загрузите импульсы через Load.\nУровни суммируются. Mute отключает строку, Ø меняет полярность.");
    row(203,"SPEAKER LOAD",u8"Моделирует нагрузку динамика даже при выключенном CAB SIM. На 0% работает\nрезистор 8 Ом, на 100% слышен полный эффект динамика.");
    row(245,"POWER SAG",u8"Имитирует просадку питания при громкой игре. Чем выше значение, тем мягче атака.\nДля более жёсткой атаки снимите галочку.");
}