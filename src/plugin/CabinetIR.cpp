#include "CabinetIR.h"
#include "ParameterIDs.h"
#include "../dsp/Enclosure.h"

namespace rock700 {
namespace {
// JUCE starts every convolver with a unit impulse, which would pass the raw
// amp signal. Silence keeps an empty or cleared slot quiet while it fades.
juce::AudioBuffer<float> silence() {
    juce::AudioBuffer<float> zero(1,1);
    zero.clear();
    return zero;
}
}

CabinetIR::CabinetIR() {
    for (auto& engine : engines_) {
        engine = std::make_unique<Convolver>(Convolver::NonUniform{256},queue_);
        engine->loadImpulseResponse(silence(),48000.,Convolver::Stereo::no,
                                    Convolver::Trim::no,Convolver::Normalise::no);
    }
}

CabinetIR::Gains CabinetIR::mix(const juce::AudioProcessorValueTreeState& state) const {
    Gains result{};
    for (int row=0;row<rows;++row) {
        if (row>0 && !loaded(row-1)) continue;
        const auto value=[&](const char* const* list, const char* model) {
            return state.getRawParameterValue(row==0 ? model : list[row-1])->load();
        };
        if (value(ids::mutes,ids::modelMute)>.5f) continue;
        const float gain=juce::Decibels::decibelsToGain(value(ids::levels,ids::modelLevel),-60.f);
        result[size_t(row)]=gain*(value(ids::flips,ids::modelFlip)>.5f ? -1.f : 1.f);
    }
    return result;
}

juce::String CabinetIR::shape(juce::AudioBuffer<float>& impulse, double rate) {
    const int total=impulse.getNumSamples();
    if (impulse.getNumChannels()<1 || total<1 || !(rate>=8000. && rate<=768000.))
        return "The file is empty or its sample rate is not supported.";
    const float* in=impulse.getReadPointer(0);
    float peak=0;
    for (int n=0;n<total;++n) {
        if (!std::isfinite(in[n])) return "The file contains invalid samples.";
        peak=std::max(peak,std::abs(in[n]));
    }
    if (!(peak>1e-6f)) return "The file is silent.";

    // Drop leading silence so every slot starts with the direct sound.
    int start=0;
    while (std::abs(in[start])<peak*1e-3f) ++start;
    const int limit=static_cast<int>(maxSeconds*rate);
    const int count=std::min(total-start,limit);
    juce::AudioBuffer<float> out(1,count);
    out.copyFrom(0,0,in+start,count);
    auto* x=out.getWritePointer(0);
    if (total-start>limit) {
        const int fade=std::min(count,juce::roundToInt(.005*rate));
        for (int i=0;i<fade;++i)
            x[count-fade+i]*=float(.5+.5*std::cos(juce::MathConstants<double>::pi*(i+1)/fade));
    }
    double re=0, im=0;
    for (int n=0;n<count;++n) {
        const double angle=juce::MathConstants<double>::twoPi*1000.*n/rate;
        re+=x[n]*std::cos(angle);
        im-=x[n]*std::sin(angle);
    }
    const double magnitude=std::hypot(re,im);
    if (!(magnitude>1e-4)) return "The impulse has almost no energy at 1 kHz.";
    out.applyGain(float(1./magnitude));
    impulse=std::move(out);
    return {};
}

void CabinetIR::prepare(double rate, int maxBlock, int channels) {
    const juce::dsp::ProcessSpec spec{rate, static_cast<juce::uint32>(maxBlock),
                                      static_cast<juce::uint32>(channels)};
    const auto model=Enclosure{}.impulse(rate);
    juce::AudioBuffer<float> impulse(1,int(model.size()));
    impulse.copyFrom(0,0,model.data(),int(model.size()));
    engines_[0]->loadImpulseResponse(std::move(impulse),rate,Convolver::Stereo::no,
                                     Convolver::Trim::no,Convolver::Normalise::no);
    // prepare() makes the most recent impulse of every engine active at once.
    for (auto& engine : engines_) {
        engine->prepare(spec);
        jassert(engine->getLatency()==0);
    }
    scratch_.setSize(channels,maxBlock);
    initial_=true;
    for (auto& w : weights_) {
        w.reset(rate,.020);
        w.setCurrentAndTargetValue(0);
    }
}

void CabinetIR::load(int slot, juce::AudioBuffer<float> impulse, double rate) {
    jassert(slot>=0 && slot<slots);
    engines_[size_t(slot+1)]->loadImpulseResponse(std::move(impulse),rate,Convolver::Stereo::no,
                                                  Convolver::Trim::no,Convolver::Normalise::no);
    loaded_[size_t(slot)]=true;
}

void CabinetIR::clear(int slot) {
    loaded_[size_t(slot)]=false;
    engines_[size_t(slot+1)]->loadImpulseResponse(silence(),48000.,Convolver::Stereo::no,
                                                  Convolver::Trim::no,Convolver::Normalise::no);
}

void CabinetIR::process(juce::dsp::AudioBlock<float> dry, juce::dsp::AudioBlock<float> output,
                        const Gains& gains, bool enabled) noexcept {
    for (size_t i=0;i<weights_.size();++i) {
        const float target=i==gains.size() ? float(!enabled) : (enabled ? gains[i] : 0.f);
        if (initial_) weights_[i].setCurrentAndTargetValue(target);
        else weights_[i].setTargetValue(target);
    }
    initial_=false;

    const auto count=output.getNumSamples();
    const auto channels=output.getNumChannels();
    output.clear();
    for (size_t row=0;row<engines_.size();++row) {
        auto& weight=weights_[row];
        if (!weight.isSmoothing() && weight.getCurrentValue()==0.f) continue;
        auto temp=juce::dsp::AudioBlock<float>(scratch_).getSubBlock(0,count)
                      .getSubsetChannelBlock(0,channels);
        juce::dsp::ProcessContextNonReplacing<float> context(dry,temp);
        engines_[row]->process(context);
        for (size_t n=0;n<count;++n) {
            const float gain=weight.getNextValue();
            for (size_t ch=0;ch<channels;++ch)
                output.getChannelPointer(ch)[n]+=gain*temp.getChannelPointer(ch)[n];
        }
        // Never replay an old tail when a silent row comes back.
        if (!weight.isSmoothing() && weight.getCurrentValue()==0.f) engines_[row]->reset();
    }
    auto& bypass=weights_.back();
    if (bypass.isSmoothing() || bypass.getCurrentValue()>0.f) {
        for (size_t n=0;n<count;++n) {
            const float gain=bypass.getNextValue();
            for (size_t ch=0;ch<channels;++ch)
                output.getChannelPointer(ch)[n]+=gain*dry.getChannelPointer(ch)[n];
        }
    }
}

} // namespace rock700
