#include "dsp/Enclosure.h"
#include "plugin/PluginProcessor.h"
#include "plugin/PluginEditor.h"
#include "plugin/ParameterIDs.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdio>
#include <chrono>
#include <cstring>
#include <cmath>

using Cab=rock700::CabinetIR;

static void change(Rock700Processor& amp, const char* id, float value) {
    auto* p = amp.apvts.getParameter(id);
    p->setValueNotifyingHost(p->convertTo0to1(value));
}

// Two taps 1 ms apart at 48 kHz: unity at 1 kHz, a null at 500 Hz.
static juce::AudioBuffer<float> comb(int rate=48000) {
    juce::AudioBuffer<float> ir(1,rate/1000+1);
    ir.clear();
    ir.setSample(0,0,1);
    ir.setSample(0,rate/1000,1);
    return ir;
}

// Impulse response of one mixer row, read through the plugin's cabinet stage.
static std::vector<float> respond(Cab& cab, const Cab::Gains& gains, int rate, int length) {
    juce::AudioBuffer<float> in(1,257), out(1,257);
    std::vector<float> result;
    for (int offset=0; offset<length; offset+=257) {
        in.clear();
        if (offset==0) in.setSample(0,0,1);
        cab.process(juce::dsp::AudioBlock<float>(in),juce::dsp::AudioBlock<float>(out),gains,true);
        for (int j=0;j<257;++j) result.push_back(out.getSample(0,j));
    }
    result.resize(size_t(length));
    return result;
}

static bool checkCabinets(int rate, const char* directory) {
    // Model row: speaker and enclosure in one impulse, always time-aligned.
    const auto model=rock700::Enclosure{}.impulse(rate);
    const auto box=rock700::Enclosure{}.impulse(rate,false);
    if (box.front()!=1 || box.size()!=model.size()) return false;
    for (int n=1;n<int(.001*rate);++n) if (box[n]!=0) return false;
    double dc=0;
    for (float v:box) dc+=v;
    if (!(dc>.5 && dc<.95)) return false;
    Cab cab;
    auto shaped=comb(rate);
    if (Cab::shape(shaped,rate).isNotEmpty()) return false;
    cab.load(2,shaped,rate);
    cab.prepare(rate,257,1);
    const auto got=respond(cab,{1,0,0,0,0},rate,int(model.size()));
    for (size_t n=0;n<model.size();++n)
        if (!(std::abs(got[n]-model[n])<1e-5f)) return false;
    // A loaded slot plays its shaped impulse unchanged at the same rate.
    cab.prepare(rate,257,1);  // start the new gains without a 20 ms fade
    const auto user=respond(cab,{0,0,0,1,0},rate,shaped.getNumSamples()+64);
    for (int n=0;n<int(user.size());++n) {
        const float want=n<shaped.getNumSamples() ? shaped.getSample(0,n) : 0.f;
        if (!(std::abs(user[size_t(n)]-want)<1e-5f)) return false;
    }
    if (directory) {
        auto file=juce::File::getCurrentWorkingDirectory().getChildFile(directory)
            .getChildFile(juce::String(rate)+"-model.f32");
        if (!file.replaceWithData(got.data(),got.size()*sizeof(float))) return false;
    }
    // Bypass crossfade must be monotone between two constant sources.
    juce::AudioBuffer<float> one(1,1);
    one.setSample(0,0,1);
    cab.load(0,one,rate);
    cab.prepare(rate,257,1);
    juce::AudioBuffer<float> in(1,257), out(1,257);
    for (int j=0;j<257;++j) in.setSample(0,j,1);
    juce::dsp::AudioBlock<float> input(in), result(out);
    const Cab::Gains flipped{0,-1,0,0,0};
    for (int i=0;i<10;++i) cab.process(input,result,flipped,true);
    float previous=out.getSample(0,256);
    if (previous!=-1.f) return false;
    for (int i=0;i<10;++i) {
        cab.process(input,result,flipped,false);
        for (int j=0;j<257;++j) {
            const float v=out.getSample(0,j);
            if (v<previous-.00001f || v-previous>.003f) return false;
            previous=v;
        }
    }
    if (previous!=1.f) return false;
    std::printf("PASS cabinet %d Hz: model, user slot, bypass fade\n",rate);
    return true;
}

// A slot loaded during playback fades in from silence. The raw amp signal
// must never leak while JUCE builds the new engine in the background.
static bool checkLiveLoad() {
    Cab cab;
    cab.prepare(48000,128,1);
    juce::AudioBuffer<float> in(1,128), out(1,128);
    juce::dsp::AudioBlock<float> input(in), result(out);
    const Cab::Gains gains{0,1,0,0,0};
    double phase=0, hz=500;
    float leak=0, level=0;
    auto run=[&](int blocks) {
        level=0;
        for (int b=0;b<blocks;++b) {
            for (int n=0;n<128;++n) {
                in.setSample(0,n,float(std::sin(phase)));
                phase+=juce::MathConstants<double>::twoPi*hz/48000;
            }
            cab.process(input,result,gains,true);
            level=std::max(level,out.getMagnitude(0,0,128));
        }
    };
    run(20);
    if (level!=0) return false;
    auto ir=comb();
    if (Cab::shape(ir,48000).isNotEmpty() || std::abs(ir.getSample(0,0)-.5f)>1e-3f) return false;
    cab.load(0,ir,48000);
    for (int i=0;i<40;++i) {
        run(10);
        leak=std::max(leak,level);
        juce::Thread::sleep(5);
    }
    hz=1000;
    run(400);
    run(40);
    std::printf("Live load: 500 Hz leak %.4f, 1 kHz level %.4f\n",leak,level);
    if (!(leak<.1f && std::abs(level-1)<.02f)) return false;
    cab.clear(0);
    for (int i=0;i<20;++i) { run(10); juce::Thread::sleep(5); }
    return level==0;
}

static bool checkShape() {
    juce::AudioBuffer<float> empty(1,10);
    empty.clear();
    if (Cab::shape(empty,48000).isEmpty()) return false;
    // Leading silence goes, extra channels go, long files are cut with a fade.
    juce::AudioBuffer<float> stereo(2,96000);
    stereo.clear();
    stereo.setSample(0,300,1);
    stereo.setSample(0,348,1);
    stereo.setSample(0,90000,.01f);
    stereo.setSample(1,0,1);
    if (Cab::shape(stereo,48000).isNotEmpty()) return false;
    if (stereo.getNumChannels()!=1 || stereo.getNumSamples()!=48000) return false;
    if (std::abs(stereo.getSample(0,0)-.5f)>1e-3f || std::abs(stereo.getSample(0,48)-.5f)>1e-3f
        || stereo.getSample(0,47999)!=0) return false;
    std::puts("PASS impulse shaping: trim, mono, length limit, 1 kHz level");
    return true;
}

static juce::AudioBuffer<float> render(Rock700Processor& amp, int length=8192) {
    amp.setPlayConfigDetails(2,2,48000.,97);
    amp.prepareToPlay(48000,97);
    juce::AudioBuffer<float> audio(2,length);
    audio.clear();
    audio.setSample(0,0,.1f);
    juce::MidiBuffer midi;
    amp.processBlock(audio,midi);
    amp.releaseResources();
    return audio;
}

static bool same(const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, float tolerance=1e-6f) {
    for (int n=0;n<a.getNumSamples();++n)
        if (!(std::abs(a.getSample(0,n)-b.getSample(0,n))<=tolerance)) return false;
    return true;
}

static bool checkMixer() {
    Rock700Processor amp;
    auto& state=amp.apvts;
    auto set=[&](const char* id,float value) { change(amp,id,value); };
    // New instance: model on at unity, every slot empty and silent.
    const Cab::Gains model{1,0,0,0,0};
    for (int i=0;i<4;++i) if (amp.impulseName(i).isNotEmpty()) return false;
    set(ids::reverb,0);
    {
        // Distinct impulses in each slot, including one at another rate.
        for (int i=0;i<4;++i) {
            juce::AudioBuffer<float> ir(1,64+i*40);
            for (int n=0;n<ir.getNumSamples();++n)
                ir.setSample(0,n,float(std::exp(-n/(6.+i*5))*std::cos(n*(.3+.2*i))));
            const double rate=i==3 ? 44100. : 48000.;
            if (amp.loadImpulse(i,ir,rate,"slot "+juce::String(i+1)).isNotEmpty()) return false;
        }
    }
    if (amp.impulseName(2)!="slot 3") return false;
    if (amp.loadImpulse(1,juce::File::getCurrentWorkingDirectory().getChildFile("missing.wav")).isEmpty()
        || amp.impulseName(1)!="slot 2") return false;
    set(ids::modelLevel,-3);
    for (int i=0;i<4;++i) {
        set(ids::levels[i],float(-6-3*i));
        set(ids::flips[i],float(i%2));
    }
    auto mask=[&](int bits) {
        set(ids::modelMute,(bits&1) ? 0.f : 1.f);
        for (int i=0;i<4;++i) set(ids::mutes[i],(bits&(2<<i)) ? 0.f : 1.f);
        return render(amp);
    };
    const auto all=mask(31);
    juce::AudioBuffer<float> sum(1,8192);
    sum.clear();
    for (int row=0;row<5;++row) {
        const auto solo=mask(1<<row);
        if (!(solo.getMagnitude(0,8192)>1e-6f)) return false;
        sum.addFrom(0,0,solo,0,0,8192);
    }
    // Flip reverses one row exactly.
    set(ids::flips[0],1);
    const auto flipped=mask(2);
    set(ids::flips[0],0);
    const auto plain=mask(2);
    for (int n=0;n<8192;++n)
        if (std::abs(flipped.getSample(0,n)+plain.getSample(0,n))>1e-6f) return false;
    sum.addFrom(0,0,all,0,0,8192,-1.f);
    if (sum.getMagnitude(0,8192)>1e-6f || mask(0).getMagnitude(0,8192)!=0) return false;

    // Projects keep the impulses themselves, not just the file names.
    mask(11);
    const auto before=render(amp);
    juce::MemoryBlock saved;
    amp.getStateInformation(saved);
    Rock700Processor other;
    other.setStateInformation(saved.getData(),int(saved.getSize()));
    for (int i=0;i<4;++i) if (other.impulseName(i)!="slot "+juce::String(i+1)) return false;
    if (!same(render(other),before)) return false;
    if (other.apvts.state.getChildWithName("USER_IRS").isValid()) return false;
    amp.clearImpulse(1);
    if (amp.impulseName(1).isNotEmpty()) return false;
    amp.setStateInformation(saved.getData(),int(saved.getSize()));
    if (amp.impulseName(1)!="slot 2" || !same(render(amp),before)) return false;
    amp.applyPreset(3);
    if (std::abs(state.getRawParameterValue(ids::levels[2])->load()+12)>.01f) return false;

    // Old projects: unknown parameters are ignored, new ones take defaults.
    auto old=state.copyState();
    for (const char* id : {ids::modelLevel,ids::modelMute,ids::modelFlip,ids::sagOn,ids::sagAmount,ids::loadAmount})
        old.removeChild(old.getChildWithProperty("id",id),nullptr);
    // Old IDs, including sag stored as 1.0 ohm per half winding.
    for (const char* id : {"cabinetMic","rocEnclosure","ir2Source",ids::legacySagOhms}) {
        juce::ValueTree legacy("PARAM");
        legacy.setProperty("id",id,nullptr);
        legacy.setProperty("value",1.f,nullptr);
        old.addChild(legacy,-1,nullptr);
    }
    juce::MemoryBlock legacy;
    juce::AudioProcessor::copyXmlToBinary(*old.createXml(),legacy);
    set(ids::modelLevel,-20);
    set(ids::sagAmount,9);
    set(ids::sagOn,0);
    set(ids::loadAmount,10);
    amp.setStateInformation(legacy.getData(),int(legacy.getSize()));
    auto has=[&](const char* id,float v) { return std::abs(state.getRawParameterValue(id)->load()-v)<.001f; };
    if (!has(ids::modelLevel,0) || !has(ids::modelMute,0) || !has(ids::sagAmount,5)
        || !has(ids::sagOn,1) || !has(ids::loadAmount,50)) return false;
    for (int i=0;i<4;++i) if (amp.impulseName(i).isNotEmpty()) return false;

    // The page loads a real WAV and shows its name.
    auto folder=juce::File::createTempFile("rock700");
    folder.createDirectory();
    auto wav=folder.getChildFile("Test Cab.wav");
    {
        juce::WavAudioFormat format;
        std::unique_ptr<juce::OutputStream> stream(wav.createOutputStream());
        auto writer=format.createWriterFor(stream,juce::AudioFormatWriterOptions{}
            .withSampleRate(44100).withNumChannels(2).withBitsPerSample(24));
        if (writer==nullptr) return false;
        juce::AudioBuffer<float> data(2,2000);
        data.clear();
        for (int n=0;n<1500;++n) data.setSample(0,100+n,float(std::exp(-n/40.)*std::sin(n*.4)));
        writer->writeFromAudioSampleBuffer(data,0,2000);
    }
    {
        CabinetPage page(amp);
        page.setSize(1000,240);
        page.loadFile(3,wav);
        bool shown=false;
        for (auto* child : page.getChildren())
            if (auto* label=dynamic_cast<juce::Label*>(child))
                shown|=label->getText()=="Test Cab";
        if (!shown || amp.impulseName(3)!="Test Cab") return false;
    }
    folder.deleteRecursively();
    set(ids::modelMute,1);
    for (int i=0;i<3;++i) set(ids::mutes[i],1);
    set(ids::mutes[3],0);
    if (!(render(amp).getMagnitude(0,8192)>1e-6f)) return false;
    (void)model;
    std::puts("PASS mixer rows, mute, invert, summing, saved impulses, legacy state, WAV loading");
    return true;
}

// Additional: load amount blends 8 ohm (0%) and speaker (100%) without a new
// circuit; sag can be switched off and its amount changes the sound.
static bool checkAdditional() {
    auto play=[](std::initializer_list<std::pair<const char*,double>> settings) {
        Rock700Processor amp;
        change(amp,ids::cabinet,0);
        change(amp,ids::reverb,0);
        change(amp,ids::drive,1);
        change(amp,ids::gain,10);
        change(amp,ids::volumeD,10);
        for (auto [id,value] : settings) change(amp,id,float(value));
        amp.setPlayConfigDetails(2,2,48000,256);
        amp.prepareToPlay(48000,256);
        juce::AudioBuffer<float> audio(2,24000);
        for (int n=0;n<24000;++n) audio.setSample(0,n,.2f*float(std::sin(n*.0131)));
        juce::MidiBuffer midi;
        amp.processBlock(audio,midi);
        return audio;
    };
    auto distance=[](const juce::AudioBuffer<float>& a,const juce::AudioBuffer<float>& b) {
        double d=0;
        for (int n=4800;n<24000;++n) d=std::max(d,double(std::abs(a.getSample(0,n)-b.getSample(0,n))));
        return d;
    };
    const auto resistor=play({{ids::reactiveLoad,0}});
    const auto none=play({{ids::reactiveLoad,1},{ids::loadAmount,0}});
    const auto half=play({{ids::reactiveLoad,1},{ids::loadAmount,50}});
    const auto full=play({{ids::reactiveLoad,1},{ids::loadAmount,100}});
    // Half way sits half way: the two outputs are blended, not re-solved.
    double mid=0;
    for (int n=4800;n<24000;++n)
        mid=std::max(mid,double(std::abs(half.getSample(0,n)-.5f*(resistor.getSample(0,n)+full.getSample(0,n)))));
    const auto stiff=play({{ids::sagOn,0}});
    const auto weak=play({{ids::sagAmount,10}});
    const auto normal=play({{ids::sagAmount,2.8}});
    std::printf("Load 0%% vs off %.2g, 100%% vs off %.4f, 50%% from midpoint %.2g; sag off %.4f, sag 10 %.4f\n",
                distance(none,resistor),distance(full,resistor),mid,distance(stiff,normal),distance(weak,normal));
    return distance(none,resistor)==0 && distance(full,resistor)>.01 && mid<1e-6
        && distance(stiff,normal)>1e-3 && distance(weak,normal)>1e-3;
}

// This is a local timing tool, never a pass/fail threshold in CTest.
static void benchmark() {
    Rock700Processor amp;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> block(2,128);
    amp.setPlayConfigDetails(2,2,48000,128);
    for (int drive : {0,1}) {
        change(amp,ids::drive,static_cast<float>(drive));
        amp.prepareToPlay(48000,128);
        std::array<double,5> runs{};
        for (int pass=-1; pass<5; ++pass) {
            const auto start=std::chrono::steady_clock::now();
            for (int n=0; n<375; ++n) {
                for (int i=0; i<128; ++i) {
                    const float x=.028f*std::sin(.0288f*(128*n+i));
                    block.setSample(0,i,x);
                }
                amp.processBlock(block,midi);
            }
            const auto elapsed=std::chrono::steady_clock::now()-start;
            if (pass>=0) runs[pass]=std::chrono::duration<double,std::milli>(elapsed).count();
        }
        std::sort(runs.begin(),runs.end());
        std::printf("%s stereo 48k/128 median %.2f ms per second of audio\n",
                    drive?"Drive":"Normal",runs[2]);
        amp.releaseResources();
    }
}

// Change one control on a sustained note and measure the largest adjacent
// sample step over the first 25 ms, including the oversampling filter delay.
static double transition(const char* id, float target) {
    Rock700Processor amp;
    change(amp,ids::cabinet,0);
    change(amp,ids::reverb,0);
    if (std::strcmp(id,ids::loadAmount)==0) change(amp,ids::reactiveLoad,1);
    amp.setPlayConfigDetails(2,2,48000,128);
    amp.prepareToPlay(48000,128);
    juce::AudioBuffer<float> block(2,128);
    juce::MidiBuffer midi;
    double prev=0, peak=0;
    for (int n=0; n<110; ++n) {
        if (n==100) change(amp,id,target);
        for(int i=0; i<128; ++i)
            block.setSample(0,i,.03f*std::sin(.013f*(n*128+i)));
        amp.processBlock(block,midi);
        for(int i=0; i<128; ++i) {
            const double v=block.getSample(0,i);
            if (n>=100) peak=std::max(peak,std::abs(v-prev));
            prev=v;
        }
    }
    std::printf("%s transition max step %.7f\n",id,peak);
    return peak;
}

// Keep automation at the same sample indices while changing the host block
// subdivision. Reversals at 256 frames interrupt the 12 ms fades.
static std::vector<float> automated(int blockSize, int rate) {
    Rock700Processor amp;
    amp.setPlayConfigDetails(2,2,rate,blockSize);
    change(amp,ids::cabinet,0);
    amp.prepareToPlay(rate,blockSize);
    juce::AudioBuffer<float> block(2,blockSize);
    juce::MidiBuffer midi;
    std::vector<float> result;
    for (int event=0; event<48; ++event) {
        if (event<32) {
            amp.applyPreset((event*3)%7);
            change(amp,ids::drive,static_cast<float>(event%2));
            change(amp,ids::reactiveLoad,event%4 ? 1.f : 0.f);
            change(amp,ids::reverb,event%2 ? 10.f : 0.f);
        }
        for (int k=0; k<256; k+=blockSize) {
            for (int i=0; i<blockSize; ++i) {
                const float v=.02f*std::sin(.017f*(event*256+k+i));
                block.setSample(0,i,v);
            }
            amp.processBlock(block,midi);
            for (int i=0; i<blockSize; ++i) {
                const float sample=block.getSample(0,i);
                if (!std::isfinite(sample) || std::abs(sample)>.5f) return {};
                result.push_back(sample);
            }
        }
    }
    return result;
}

// Synthetic plucked chord, same peak and phases for both channels.
static int levels() {
    juce::AudioBuffer<float> audio(2,48000);
    std::vector<float> chord(48000);
    for (int i=0;i<48000;++i) {
        const double t=i/48000.;
        for (double f : {82.41,123.47,164.81,207.65,246.94,329.63})
            for (int h=1;h<=12;++h)
                chord[i]+=float(std::sin(6.283185307*f*h*t+.4*h)*std::exp(-t*(2+.25*h))/h);
    }
    float norm=0;
    for (float x:chord) norm=std::max(norm,std::abs(x));
    Rock700Processor amp;
    juce::MidiBuffer midi;
    double rms[2]{};
    for (int mode : {0,1,2,3,4}) for (int drive : {0,1}) {
        change(amp,ids::volumeN,mode==4 ? 10.f : mode==3 ? 8.f : 5.f);
        change(amp,ids::midN,mode>=3 ? 9.f : 5.f);
        change(amp,ids::bassN,mode>=3 ? 9.f : 5.f);
        change(amp,ids::drive,float(drive));
        change(amp,ids::cabinet,float(mode!=1));
        change(amp,ids::reactiveLoad,float(mode==2));
        change(amp,ids::reverb,0);
        amp.prepareToPlay(48000,128);
        audio.copyFrom(0,0,chord.data(),48000,.25f/norm);
        amp.processBlock(audio,midi);
        const auto peak=audio.getMagnitude(0,48000);
        const double level=20*std::log10(audio.getRMSLevel(0,0,24000));
        std::printf("Chord mode %d drive %d peak %.2f rms %.2f dBFS\n",mode,drive,20*std::log10(peak),level);
        if (!std::isfinite(level) || peak>=1.f) return 32;
        if (!mode) rms[drive]=level;
        amp.releaseResources();
    }
    auto layout=amp.getBusesLayout();
    layout.outputBuses.set(0,juce::AudioChannelSet::stereo());
    if (!amp.setBusesLayout(layout)) return 34;
    std::printf("Reported latency %d samples\n",amp.getLatencySamples());
    amp.applyPreset(0);
    change(amp,ids::send,1);
    juce::AudioBuffer<float> test(2,48000);
    for (int drive : {0,1}) for (float level : {0.f,5.f,10.f}) {
        change(amp,ids::drive,float(drive));
        change(amp,ids::reverb,level);
        amp.prepareToPlay(48000,128);
        test.clear();
        test.copyFrom(0,0,chord.data(),48000,.25f/norm);
        amp.processBlock(test,midi);
        const double dry=test.getRMSLevel(0,0,48000), wet=test.getRMSLevel(1,0,48000);
        const double ratio=wet/dry;
        std::printf("Spring drive %d Reverb %.0f wet/dry %.2f dB\n",drive,level,20*std::log10(ratio));
        if (level==0 && wet!=0) return 35;
        if (level>0 && !(ratio>.03*level/5 && ratio<.32*level/5)) return 36;
        amp.releaseResources();
    }
    // Init through the built-in model: Drive is about 4.9 dB louder than
    // Normal (3.7 dB with the cabinet off). The limit catches large jumps only.
    return std::abs(rms[0]-rms[1])<6. && rms[0]>-32 ? 0 : 30;
}

int main(int argc, char** argv) {
    if (argc>1 && std::strcmp(argv[1],"--levels")==0) return levels();
    juce::ScopedJuceInitialiser_GUI init;
    if (argc>3 && std::strcmp(argv[1],"--panel")==0) {
        Rock700Processor amp;
        change(amp,ids::drive,float(std::atoi(argv[2])!=0));
        change(amp,ids::send,float(std::atoi(argv[2])==3));
        Rock700Editor editor(amp);
        if (std::atoi(argv[2])==2)
            for (auto* c : editor.getChildren())
                if (auto* b=dynamic_cast<juce::TextButton*>(c); b && b->getButtonText()=="?")
                    b->onClick();
        auto image=editor.createComponentSnapshot(editor.getLocalBounds());
        if (std::atoi(argv[2])==2) {
            auto* popup=editor.getChildComponent(editor.getNumChildComponents()-1);
            if (!popup->isVisible() || !popup->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey))
                || popup->isVisible()) return 46;
        }
        juce::File file(juce::File::getCurrentWorkingDirectory().getChildFile(argv[3]));
        juce::FileOutputStream out(file);
        out.setPosition(0);
        out.truncate();
        return juce::PNGImageFormat().writeImageToStream(image,out) ? 0 : 1;
    }
    // --snapshot file.png draws the Cabinet tab with two impulses.
    if (argc>2 && std::strcmp(argv[1],"--snapshot")==0) {
        Rock700Processor amp;
        for (int i : {0,2}) {
            auto ir=comb();
            amp.loadImpulse(i,ir,48000,i==0 ? "Cab A 4x12" : "Cab B 1x12");
        }
        change(amp,ids::levels[2],-6);
        change(amp,ids::flips[2],1);
        CabinetPage page(amp);
        page.setSize(1000,240);
        const auto image=page.createComponentSnapshot(page.getLocalBounds(),true,1.f);
        juce::File file(juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]));
        file.deleteFile();
        juce::FileOutputStream out(file);
        return juce::PNGImageFormat().writeImageToStream(image,out) ? 0 : 1;
    }
    if (argc>1 && std::strcmp(argv[1],"--benchmark")==0) {
        benchmark();
        transition(ids::drive,1);
        transition(ids::volumeN,0);
        transition(ids::bassN,0);
        return 0;
    }
    if (!checkShape()) return 38;
    if (!checkMixer()) return 33;
    if (!checkLiveLoad()) return 39;
    if (!checkAdditional()) return 43;
    if (levels()!=0) return 30;
    if (transition(ids::drive,1)>.01 ||
        transition(ids::volumeN,0)>.004 || transition(ids::bassN,0)>.006) return 16;
    if (transition(ids::sagOn,0)>.004 || transition(ids::loadAmount,30)>.004) return 44;
    for (int rate : {44100,48000,96000}) {
        if (!checkCabinets(rate,argc>1 ? argv[1] : nullptr)) return 10;
        const auto a=automated(32,rate);
        const auto b=automated(256,rate);
        if (a.empty() || a.size()!=b.size()) return 17;
        float diff=0, peak=0;
        for (size_t i=0; i<a.size(); ++i) {
            diff=std::max(diff,std::abs(a[i]-b[i]));
            peak=std::max(peak,std::abs(a[i]));
        }
        std::printf("Automation %d Hz, 32/256 sample blocks: max diff %.9f, peak %.5f\n",rate,diff,peak);
        if (diff>1e-5f || peak<.001f) return 18;
    }
    Rock700Processor amp;
    auto set = [&](const char* id, float v) {
        auto* p = amp.apvts.getParameter(id);
        p->setValueNotifyingHost(p->convertTo0to1(v));
    };
    auto has = [&](const char* id, float v) {
        return std::abs(amp.apvts.getRawParameterValue(id)->load() - v) < .001f;
    };
    {
        const auto layout=amp.getBusesLayout();
        if (layout.getMainInputChannelSet()!=juce::AudioChannelSet::stereo() || layout.outputBuses.size()!=1 || layout.getMainOutputChannelSet()!=juce::AudioChannelSet::stereo()) return 20;
    }
    if (amp.apvts.getParameter("outputDb")!=nullptr) return 19;
    for (const char* id : {"cabinetMic","rocEnclosure","ir2Source"})
        if (amp.apvts.getParameter(id)!=nullptr) return 25;
    auto isInit=[&] {
        for (auto id : {ids::volumeN,ids::trebleN,ids::midN,ids::bassN,ids::gain,ids::volumeD,
                        ids::trebleD,ids::midD,ids::bassD,ids::reverb,ids::sagAmount})
            if (!has(id,5)) return false;
        return has(ids::cabinet,1) && has(ids::reactiveLoad,1) && has(ids::loadAmount,50)
            && has(ids::sagOn,1) && has(ids::drive,0) && has(ids::send,0);
    };
    if (!isInit() || !has(ids::modelLevel,0)) return 45;
    amp.applyPreset(6);
    set(ids::send,1);
    set(ids::cabinet,0);
    set(ids::sagOn,0);
    set(ids::reactiveLoad,0);
    set(ids::loadAmount,100);
    set(ids::sagAmount,10);
    amp.applyPreset(0);
    if (!isInit()) return 11;
    set(ids::reactiveLoad,1);
    set(ids::sagAmount,4.4f);
    set(ids::sagOn,0);
    set(ids::loadAmount,40);
    set(ids::modelLevel,-4);
    set(ids::cabinet, 0);
    set(ids::gain, 3.75f);
    juce::MemoryBlock state;
    amp.getStateInformation(state);
    amp.applyPreset(6);
    if (!has(ids::gain,10) || !has(ids::drive,1) || !has(ids::volumeD,3) ||
        !has(ids::cabinet,0)) return 1;
    if (!has(ids::modelLevel,-4) || !has(ids::reactiveLoad,1)) return 13;
    if (!has(ids::sagAmount,4.4f) || !has(ids::sagOn,0) || !has(ids::loadAmount,40)) return 41;
    set(ids::sagAmount,1);
    set(ids::sagOn,1);
    set(ids::loadAmount,100);
    set(ids::reactiveLoad,0);
    set(ids::modelLevel,0);
    amp.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    if (!has(ids::reactiveLoad,1) || !has(ids::modelLevel,-4) || !has(ids::gain,3.75f) || !has(ids::drive,0)) return 2;
    if (!has(ids::sagAmount,4.4f) || !has(ids::sagOn,0) || !has(ids::loadAmount,40)) return 42;
    set(ids::sagAmount,2.8f);
    set(ids::sagOn,1);
    set(ids::loadAmount,100);
    set(ids::modelLevel,0);
    // End-to-end: the model output must equal the amp-only signal
    // convolved once, including oversampling and the final output trim.
    auto render = [&](bool enabled) {
        set(ids::cabinet,enabled ? 1.f : 0.f);
        amp.setPlayConfigDetails(2,2,48000.,256);
        amp.prepareToPlay(48000.,256);
        juce::AudioBuffer<float> audio(2,8192);
        audio.clear();
        audio.setSample(0,0,.12f);
        juce::MidiBuffer midi;
        amp.processBlock(audio,midi);
        amp.releaseResources();
        return audio;
    };
    const auto dry = render(false);
    const auto mic = render(true);
    set(ids::reactiveLoad,0);
    const auto resistor = render(false);
    double difference = 0;
    for (int i=0; i<8192; ++i) {
        const double error = resistor.getSample(0,i)-dry.getSample(0,i);
        difference += error*error;
    }
    if (!(difference>1e-10)) return 15;
    std::puts("PASS load affects amplifier with cabinet bypassed");
    rock700::CabinetIR reference;
    reference.prepare(48000,8192,1);
    juce::AudioBuffer<float> lanes(1,8192), result(1,8192);
    lanes.copyFrom(0,0,dry,0,0,8192);
    reference.process(juce::dsp::AudioBlock<float>(lanes),
                      juce::dsp::AudioBlock<float>(result),{1,0,0,0,0},true);
    for (int ch=0; ch<1; ++ch) {
        double diff=0, energy=0;
        for(int i=0; i<8192; ++i) {
            const double v = mic.getSample(ch,i);
            const double err = result.getSample(ch,i)-v;
            diff += err*err;
            energy += v*v;
        }
        std::printf("End-to-end channel %d relative RMS error %.8f\n",ch,std::sqrt(diff/energy));
        if (!(energy>1e-9 && diff<energy*1e-9)) return 14;
    }
    auto layout=amp.getBusesLayout();

    layout.outputBuses.set(0,juce::AudioChannelSet::mono());
    if (amp.setBusesLayout(layout)) return 50;
    layout.outputBuses.set(0,juce::AudioChannelSet::stereo());
    for (int inputs : {1,2}) {
        layout.inputBuses.set(0,inputs==2 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::mono());
        if (!amp.setBusesLayout(layout)) return 21;
        set(ids::send,0);
        for (double fs : {44100.,48000.,96000.}) {
            {
                // Switch live with a silent spring to isolate the right dry copy.
                set(ids::reverb,0);
                set(ids::send,0);
                amp.prepareToPlay(fs,97);
                juce::MidiBuffer midi;
                for (int split : {0,1,0}) {
                    set(ids::send,float(split));
                    juce::AudioBuffer<float> b(2,int(.05*fs));
                    b.clear();
                    for (int i=0;i<b.getNumSamples();++i)
                        b.setSample(0,i,.04f*std::sin(.07f*i));
                    if (inputs==2) b.copyFrom(1,0,b,0,0,b.getNumSamples());
                    amp.processBlock(b,midi);
                    if (b.getMagnitude(0,0,b.getNumSamples())<1e-5f) return 48;
                    for (int i=b.getNumSamples()/2;i<b.getNumSamples();++i)
                        if (b.getSample(1,i)!=(split ? 0.f : b.getSample(0,i))) return 49;
                }
                amp.releaseResources();
                // Excitation while R75 is closed must survive reopening.
                auto recall=[&]() {
                    set(ids::drive,0);
                    set(ids::send,1);
                    set(ids::reverb,10);
                    amp.prepareToPlay(fs,128);
                    juce::MidiBuffer events;
                    const int n=int(fs*.05);
                    juce::AudioBuffer<float> buf(2,n);
                    buf.clear();
                    amp.processBlock(buf,events);
                    set(ids::reverb,0);
                    buf.clear();
                    amp.processBlock(buf,events);
                    buf.clear();
                    for (int j=0;j<n/4;++j)
                        buf.setSample(0,j,.08f*std::sin(2*juce::MathConstants<double>::pi*660*j/fs));
                    amp.processBlock(buf,events);
                    if (buf.getMagnitude(1,0,n)!=0) return -1.f;
                    set(ids::reverb,10);
                    float peak=0;
                    for (int block=0;block<4;++block) {
                        buf.clear();
                        amp.processBlock(buf,events);
                        peak=std::max(peak,buf.getMagnitude(1,0,n));
                    }
                    amp.releaseResources();
                    return peak;
                };
                if (!(recall()>1e-5f)) return 37;
            }
            auto spring=[&](float level, float split) {
                set(ids::send,split);
                set(ids::reverb,level);
                set(ids::drive,0);
                set(ids::volumeN,5);
                set(ids::cabinet,1);
                amp.prepareToPlay(fs,512);
                juce::AudioBuffer<float> signal(2,static_cast<int>(fs*.35));
                signal.clear();
                for (int i=0;i<1024;++i) signal.setSample(0,i,.03f*std::sin(i*.05f));
                juce::MidiBuffer events;
                // REAPER can put the same mono item on both track channels.
                if (inputs==2) signal.copyFrom(1,0,signal,0,0,signal.getNumSamples());
                amp.processBlock(signal,events);
                amp.releaseResources();
                return signal;
            };
            auto clean=spring(0,0), mixed=spring(10,0), sent=spring(10,1);
            auto muted=spring(0,1);
            if (muted.getMagnitude(1,0,muted.getNumSamples())!=0) return 27;
            double diff=0;
            for (int n=0;n<sent.getNumSamples();++n) {
                if (std::abs(muted.getSample(0,n)-clean.getSample(0,n))>1e-6f) return 28;
                float expected=clean.getSample(0,n);
                if (!(std::abs(sent.getSample(0,n)-expected)<1e-6f)) return 22;
                if (mixed.getSample(1,n)!=mixed.getSample(0,n)) return 47;
                diff+=std::abs(clean.getSample(0,n)-mixed.getSample(0,n));
            }
            if (!(diff>1e-5)) return 23;
            if ((!(sent.getMagnitude(1,0,sent.getNumSamples())>1e-7f)
                || sent.getMagnitude(1,0,1024)!=0)) return 24;
            set(ids::send,0);
            amp.prepareToPlay(fs,512);
            juce::MidiBuffer midi;
            for (int preset = 0; preset <= 6; ++preset) {
                amp.applyPreset(preset);
                set(ids::reactiveLoad,static_cast<float>((preset/2)%2));
                set(ids::modelLevel,-3.f*static_cast<float>(preset));
                set(ids::cabinet, static_cast<float>(preset%2));
                double energy = 0;
                for (int n : {32,128,512,97,1,512,1025}) {
                    juce::AudioBuffer<float> buf(2,n);
                    buf.clear();
                    buf.setSample(0,0,.05f);
                    amp.processBlock(buf,midi);
                    for (int i = 0; i < n; ++i) {
                        const float v = buf.getSample(0,i);
                        if (!std::isfinite(v) || std::abs(v)>1.f) return 3;
                        if (buf.getSample(1,i)!=v) return 4;
                        energy += v*v;
                    }
                }
                if (energy < 1e-12) return 5;
            }
            std::printf("PASS %d in / 2 out, %.0f Hz, all presets, variable blocks\n",inputs,fs);
            amp.releaseResources();
        }
    }
    return 0;
}
