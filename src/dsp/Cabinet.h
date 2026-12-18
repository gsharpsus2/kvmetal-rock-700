#pragma once
#include "Biquad.h"
#include "Ramp.h"

namespace rock700 {

// KVMetal 12-75 speaker, 12 inch, 8 ohm, 75 W, free-air Fs 94 Hz.
// Magnitude fit to the red SPL trace on page 1 of its datasheet.
// The manufacturer used a flush baffle. Keep the estimated rear opening
// separate so neither the cabinet nor a microphone is baked into that fit.
class Cabinet {
public:
    void prepare(double fs) {
        using namespace design;
        speaker_[0].setCoeffs(highpass(fs, 96.15, 0.8501));
        speaker_[1].setCoeffs(lowpass(fs, 3636.9, 0.7589));
        speaker_[2].setCoeffs(lowpass(fs, 7883.2, 0.5089));
        speaker_[3].setCoeffs(peak(fs, 323.3, 4.715, -1.686));
        speaker_[4].setCoeffs(peak(fs, 967.7, 2.642, 3.414));
        speaker_[5].setCoeffs(peak(fs, 1503.5, 3.193, -6.435));
        speaker_[6].setCoeffs(peak(fs, 2150.6, 1.141, 12.957));
        speaker_[7].setCoeffs(peak(fs, 3472.3, 1.910, 8.461));
        speaker_[8].setCoeffs(peak(fs, 4230.6, 4.212, -7.784));
        speaker_[9].setCoeffs(peak(fs, 8678.5, 3.385, 6.969));

        // [E] Semi-open 1x12: partial rear cancellation and mild low-mid lift.
        rear_.setCoeffs(lowShelf(fs, 85, -4));
        body_.setCoeffs(peak(fs, 130, 1.1, 1.5));
        reset();
    }

    void reset() noexcept {
        for (auto& filter : speaker_) filter.reset();
        rear_.reset();
        body_.reset();
    }

    double processSpeaker(double x) noexcept {
        for (auto& filter : speaker_) x = filter.process(x);
        return x * 0.5111; // -5.83 dB, unity near 1 kHz
    }

    double process(double x) noexcept {
        return body_.process(rear_.process(processSpeaker(x)));
    }

private:
    Biquad speaker_[10], rear_, body_;
};

} // namespace rock700
