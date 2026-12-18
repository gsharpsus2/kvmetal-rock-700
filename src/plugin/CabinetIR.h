#pragma once
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>

namespace rock700 {

// Cabinet stage after the amp. Row 0 is the built-in speaker and enclosure
// model, rows 1-4 hold impulse responses loaded by the user. Every row is a
// zero-latency convolution of the same amp signal at host rate, so the rows
// stay time-aligned and can be blended.
class CabinetIR {
public:
    static constexpr int slots = 4;
    static constexpr int rows = slots+1;
    static constexpr double maxSeconds = 1.0;
    using Gains = std::array<float,rows>;

    CabinetIR();

    // Signed linear gains from the mixer parameters. Empty slots are silent.
    Gains mix(const juce::AudioProcessorValueTreeState& state) const;

    // Mono, trimmed to the first sample within 60 dB of the peak, at most
    // maxSeconds long and scaled to unity magnitude at 1 kHz. Returns an
    // error message, or an empty string on success.
    static juce::String shape(juce::AudioBuffer<float>& impulse, double rate);

    void prepare(double rate, int maxBlock, int channels);
    // Never call these two on the audio thread. A new impulse fades in.
    void load(int slot, juce::AudioBuffer<float> impulse, double rate);
    void clear(int slot);
    bool loaded(int slot) const noexcept { return loaded_[size_t(slot)].load(); }

    // dry carries the amp-only signal. Disabled passes it through unchanged.
    void process(juce::dsp::AudioBlock<float> dry, juce::dsp::AudioBlock<float> output,
                 const Gains& gains, bool enabled) noexcept;

private:
    using Convolver = juce::dsp::Convolution;
    juce::dsp::ConvolutionMessageQueue queue_;
    std::array<std::unique_ptr<Convolver>,rows> engines_;
    std::array<std::atomic<bool>,slots> loaded_{};
    std::array<juce::SmoothedValue<float>,rows+1> weights_;  // last one is bypass
    juce::AudioBuffer<float> scratch_;
    bool initial_=true;
};

} // namespace rock700
