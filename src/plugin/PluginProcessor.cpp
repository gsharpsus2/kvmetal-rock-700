#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include "ParameterIDs.h"
#include "PluginEditor.h"
#include "dsp/Presets.h"

Rock700Processor::Rock700Processor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Amp", juce::AudioChannelSet::stereo(), true)),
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
        ParameterID{ids::cabinet, 1}, "Cab Sim", true));

    params.push_back(std::make_unique<AudioParameterBool>(
        ParameterID{ids::reactiveLoad, 3}, "Reactive Speaker Load", true));

    params.push_back(std::make_unique<AudioParameterBool>(
        ParameterID{ids::send, 4}, "Separate Reverb Send", false));
    // Mixer rows: the speaker and enclosure model, then four user impulses.
    auto row=[&params](const char* level, const char* mute, const char* flip,
                       const juce::String& name, int version) {
        params.push_back(std::make_unique<AudioParameterFloat>(
            ParameterID{level,version},name+" Level",NormalisableRange<float>(-60.f,0.f,.1f),0.f));
        params.push_back(std::make_unique<AudioParameterBool>(
            ParameterID{mute,version},name+" Mute",false));
        params.push_back(std::make_unique<AudioParameterBool>(
            ParameterID{flip,version},name+" Invert",false));
    };
    row(ids::modelLevel,ids::modelMute,ids::modelFlip,"Model",9);
    for (int i=0;i<rock700::CabinetIR::slots;++i)
        row(ids::levels[i],ids::mutes[i],ids::flips[i],"IR "+juce::String(i+1),7);
    // Sag amount 0-10 maps to 0.5-1.5 ohm per half winding. 2.8 = 0.78 ohm, the calibrated value.
    params.push_back(std::make_unique<AudioParameterBool>(ParameterID{ids::sagOn,10},"Power Sag",true));
    params.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID{ids::sagAmount,10},"Sag Amount",NormalisableRange<float>(0.f,10.f,.1f),5.f));
    params.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID{ids::loadAmount,10},"Speaker Load Amount",NormalisableRange<float>(0.f,100.f,1.f),50.f,
        juce::AudioParameterFloatAttributes().withLabel("%")));
    return { params.begin(), params.end() };
}

rock700::Settings Rock700Processor::readSettings() const {
    auto v = [this](const char* id) { return apvts.getRawParameterValue(id)->load(); };
    rock700::Settings s;
    s.drive = v(ids::drive) > 0.5f;
    s.volumeN = v(ids::volumeN);
    // R19 increases the feedback gain steeply above noon. Reserve
    // headroom there while retaining a rising Normal volume curve.
    const double leg=7.5+5*(10.-s.volumeN);
    const double relative=(1.+220./32.5)/(1.+220./leg);
    s.normalMakeup=48.*std::pow(std::min(1.,relative),.80);
    s.trebleN = v(ids::trebleN);
    s.midN = v(ids::midN);
    s.bassN = v(ids::bassN);
    s.gain = v(ids::gain);
    s.volumeD = v(ids::volumeD);
    s.trebleD = v(ids::trebleD);
    s.midD = v(ids::midD);
    s.bassD = v(ids::bassD);
    // Match spring return to the dry path without driving U6A harder.
    s.returnCalibration=juce::Decibels::decibelsToGain(15.f);
    s.reverb = v(ids::reverb);
    s.powerSagOn = v(ids::sagOn) > 0.5f;
    s.powerSag = .5 + .1*v(ids::sagAmount);
    s.loadAmount = v(ids::loadAmount)/100.;
    s.reactiveLoad = v(ids::reactiveLoad) > 0.5f;
    s.cabinet = v(ids::cabinet) > 0.5f;
    return s;
}

void Rock700Processor::applyPreset(int index) {
    const auto& list = rock700::presets();
    if (index < 0 || index >= static_cast<int>(list.size())) return;
    const rock700::Settings& s = list[static_cast<size_t>(index)].settings;

    // Init restores the factory routing and power controls, leaving IRs and mixer intact.
    if (index==0) {
        for (auto id : {ids::cabinet,ids::send,ids::sagOn,ids::sagAmount,ids::reactiveLoad,ids::loadAmount})
            if (auto* p=apvts.getParameter(id))
                p->setValueNotifyingHost(p->getDefaultValue());
    }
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
    // A mono output can leave the other track channel carrying dry input.
    return layouts.inputBuses.size()==1 && layouts.outputBuses.size()==1
           && (in==juce::AudioChannelSet::mono() || in==juce::AudioChannelSet::stereo())
           && out==juce::AudioChannelSet::stereo();
}

void Rock700Processor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    samplesPerBlock = juce::jmax(1,samplesPerBlock);
    rightMix_.reset(sampleRate,.012);
    rightMix_.setCurrentAndTargetValue(apvts.getRawParameterValue(ids::send)->load()>.5f ? 0.f : 1.f);
    lanes_.setSize(2,samplesPerBlock);
    ir_.prepare(sampleRate,samplesPerBlock,1); // The amp processes the left guitar feed once.
    oversampling_.initProcessing(static_cast<size_t>(samplesPerBlock));
    oversampling_.reset();

    const double oversampledRate = sampleRate * 4.0;  // 2^2 from the constructor
    channel_.prepare(oversampledRate);

    setLatencySamples(static_cast<int>(oversampling_.getLatencyInSamples()));
}

void Rock700Processor::releaseResources() {
    oversampling_.reset();
}

void Rock700Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;

    const bool stereo = getTotalNumOutputChannels()==2 && buffer.getNumChannels()>1;
    if (buffer.getNumChannels() == 0 || buffer.getNumSamples() == 0) return;

    auto settings = readSettings();
    const bool cabinet = settings.cabinet;
    const auto gains=ir_.mix(apvts);
    settings.cabinet = false; // the cabinet runs once, at host rate, below
    settings.separateReverb = stereo && apvts.getRawParameterValue(ids::send)->load()>.5f;
    rightMix_.setTargetValue(settings.separateReverb ? 0.f : 1.f);
    channel_.setSettings(settings);

    auto audio = juce::dsp::AudioBlock<float>(buffer).getSubsetChannelBlock(0,1);
    for (int offset=0; offset<buffer.getNumSamples();) {
        const int count = juce::jmin(lanes_.getNumSamples(),buffer.getNumSamples()-offset);
        auto out = audio.getSubBlock(offset,count);
        auto lanes = juce::dsp::AudioBlock<float>(lanes_).getSubBlock(0,count);
        // Upsample only the mono input. Both output lanes are written below.
        auto up = oversampling_.processSamplesUp(out);
        auto* dry = up.getChannelPointer(0);
        auto* wet = up.getChannelPointer(1);
        for (size_t i=0; i<up.getNumSamples(); ++i) {
            double send=0;
            dry[i]=static_cast<float>(channel_.process(dry[i],nullptr,&send));
            wet[i]=static_cast<float>(send);
        }
        oversampling_.processSamplesDown(lanes);
        ir_.process(lanes.getSubsetChannelBlock(0,1),out,gains,cabinet);
        if (stereo) {
            // The DSP already fades the isolated spring in and out. Fade
            // the copy of the post-cabinet signal in the opposite direction.
            auto* right=buffer.getWritePointer(1,offset);
            const auto* left=out.getChannelPointer(0);
            const auto* spring=lanes.getChannelPointer(1);
            for (int i=0;i<count;++i)
                right[i]=spring[i]+rightMix_.getNextValue()*left[i];
        }
        offset += count;
    }

    const float scale=juce::Decibels::decibelsToGain(-6.f);
    buffer.applyGain(0,0,buffer.getNumSamples(),scale);
    if (stereo) buffer.applyGain(1,0,buffer.getNumSamples(),scale);
}

juce::AudioProcessorEditor* Rock700Processor::createEditor() {
    return new Rock700Editor(*this);
}

juce::String Rock700Processor::loadImpulse(int slot, const juce::File& file) {
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader==nullptr) return "Cannot read " + file.getFileName() + " as audio.";
    const double rate=reader->sampleRate;
    // Read a little past the limit: leading silence is trimmed first.
    const auto wanted=juce::jmin<juce::int64>(reader->lengthInSamples,
                                              juce::int64(rate*(rock700::CabinetIR::maxSeconds+1.)));
    if (wanted<1 || reader->numChannels<1) return file.getFileName()+" is empty.";
    juce::AudioBuffer<float> audio(int(reader->numChannels),int(wanted));
    if (!reader->read(&audio,0,int(wanted),0,true,true))
        return "Cannot read " + file.getFileName() + ".";
    return loadImpulse(slot,std::move(audio),rate,file.getFileNameWithoutExtension());
}

juce::String Rock700Processor::loadImpulse(int slot, juce::AudioBuffer<float> impulse, double rate,
                                           const juce::String& name) {
    if (slot<0 || slot>=rock700::CabinetIR::slots) return "No such slot.";
    if (auto error=rock700::CabinetIR::shape(impulse,rate); error.isNotEmpty()) return error;
    storeImpulse(slot,{name,std::move(impulse),rate});
    return {};
}

void Rock700Processor::storeImpulse(int slot, UserImpulse impulse) {
    if (impulse.samples.getNumSamples()>0) {
        if (impulse.name.isEmpty()) impulse.name="Impulse "+juce::String(slot+1);
        juce::AudioBuffer<float> copy(impulse.samples);
        ir_.load(slot,std::move(copy),impulse.rate);
    } else {
        ir_.clear(slot);
    }
    {
        const juce::ScopedLock lock(impulseLock_);
        impulses_[size_t(slot)]=std::move(impulse);
    }
    ++impulseRevision_;
}

void Rock700Processor::clearImpulse(int slot) {
    if (slot>=0 && slot<rock700::CabinetIR::slots) storeImpulse(slot,{});
}

juce::String Rock700Processor::impulseName(int slot) const {
    const juce::ScopedLock lock(impulseLock_);
    return impulses_[size_t(slot)].name;
}

void Rock700Processor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    juce::ValueTree list("USER_IRS");
    {
        const juce::ScopedLock lock(impulseLock_);
        for (int slot=0;slot<rock700::CabinetIR::slots;++slot) {
            const auto& ir=impulses_[size_t(slot)];
            if (ir.samples.getNumSamples()==0) continue;
            juce::MemoryBlock data(ir.samples.getReadPointer(0),
                                   size_t(ir.samples.getNumSamples())*sizeof(float));
            juce::ValueTree entry("IR");
            entry.setProperty("slot",slot,nullptr);
            entry.setProperty("name",ir.name,nullptr);
            entry.setProperty("rate",ir.rate,nullptr);
            entry.setProperty("samples",data.toBase64Encoding(),nullptr);
            list.appendChild(entry,nullptr);
        }
    }
    state.appendChild(list,nullptr);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void Rock700Processor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml == nullptr || !xml->hasTagName(apvts.state.getType())) return;
    auto state = juce::ValueTree::fromXml(*xml);

    std::array<UserImpulse,rock700::CabinetIR::slots> restored;
    const auto list=state.getChildWithName("USER_IRS");
    for (const auto& entry : list) {
        const int slot=entry.getProperty("slot",-1);
        juce::MemoryBlock block;
        if (slot<0 || slot>=rock700::CabinetIR::slots
            || !block.fromBase64Encoding(entry.getProperty("samples").toString())) continue;
        const int count=int(block.getSize()/sizeof(float));
        juce::AudioBuffer<float> samples(1,count);
        samples.copyFrom(0,0,static_cast<const float*>(block.getData()),count);
        const double rate=entry.getProperty("rate",0.);
        // Saved data is already shaped. Checking it again rejects damaged state.
        auto check=samples;
        if (count>0 && rock700::CabinetIR::shape(check,rate).isEmpty())
            restored[size_t(slot)]={entry.getProperty("name").toString(),std::move(samples),rate};
    }
    state.removeChild(list,nullptr);

    // Old projects stored sag as ohms. Keep their setting on the new knob.
    if (auto old=state.getChildWithProperty("id",ids::legacySagOhms);
        old.isValid() && !state.getChildWithProperty("id",ids::sagAmount).isValid()) {
        juce::ValueTree entry("PARAM");
        entry.setProperty("id",ids::sagAmount,nullptr);
        entry.setProperty("value",juce::jlimit(0.f,10.f,(float(old.getProperty("value"))-.5f)*10.f),nullptr);
        state.addChild(entry,-1,nullptr);
    }
    // Parameters missing from older projects start at their defaults.
    for (auto* parameter : getParameters()) {
        auto* ranged=dynamic_cast<juce::RangedAudioParameter*>(parameter);
        if (ranged==nullptr || state.getChildWithProperty("id",ranged->getParameterID()).isValid())
            continue;
        juce::ValueTree entry("PARAM");
        entry.setProperty("id",ranged->getParameterID(),nullptr);
        entry.setProperty("value",ranged->convertFrom0to1(ranged->getDefaultValue()),nullptr);
        state.addChild(entry,-1,nullptr);
    }
    apvts.replaceState(state);
    for (int slot=0;slot<rock700::CabinetIR::slots;++slot)
        storeImpulse(slot,std::move(restored[size_t(slot)]));
}

// Plugin entry point used by the VST3 and Standalone wrappers.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new Rock700Processor();
}
