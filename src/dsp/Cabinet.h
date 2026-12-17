#pragma once
#include "Biquad.h"

// 1x12 cabinet and speaker model.
//
// Speaker: stock 12" 8 ohm 75 W (P/N 025923, service manual).
// Its Thiele-Small parameters are NOT published, so the values below are
// typical for a 12" guitar driver and are ESTIMATES. They are not the stock
// speaker's measured values.
//
// Enclosure: OPEN back. The service manual's cabinet parts list has no rear
// panel, and the speaker is visible from behind. With no box, the rear wave
// cancels the front wave at low frequencies, so the bass falls off below the
// driver's resonance. Modelled as a 2nd-order high-pass at kFs with Q 0.707
// (no box resonance). On top of that, a cone-breakup peak and a mic-style
// roll-off.
//
// This is a filter model, not a measured impulse response. For a real
// measured cab, replace process() with a convolution.

namespace rock700 {

class Cabinet {
public:
    // Open-back 1x12: the low-frequency roll-off sits near the driver's
    // free-air resonance. Estimates.
    static constexpr double kFs = 80.0;   // roll-off frequency, Hz
    static constexpr double kQ = 0.707;   // Butterworth-like, no box peak

    void prepare(double fs) {
        rolloff_.setCoeffs(design::highpass(fs, kFs, kQ));
        breakup_.setCoeffs(design::peak(fs, 3200.0, 1.5, 5.0));  // cone breakup
        mic_.setCoeffs(design::lowpass(fs, 6500.0, 0.7));        // mic/speaker roll-off
        reset();
    }

    void reset() noexcept {
        rolloff_.reset();
        breakup_.reset();
        mic_.reset();
    }

    double process(double x) noexcept {
        return mic_.process(breakup_.process(rolloff_.process(x)));
    }

private:
    Biquad rolloff_, breakup_, mic_;
};

}  // namespace rock700
