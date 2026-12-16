#pragma once
#include "Biquad.h"

// 1x12 cabinet and speaker model.
//
// Speaker: stock 12" 8 ohm 75 W (P/N 025923, service manual).
// Its Thiele-Small parameters are NOT published, so the values below are
// typical for a 12" guitar driver and are ESTIMATES. They are not the stock
// speaker's measured values.
//
// Enclosure: closed back. Box response is a 2nd-order high-pass at
//   fc = Fs * sqrt(1 + Vas/Vb),  Qtc = Qts * sqrt(1 + Vas/Vb).
// On top of that, a cone-breakup peak and a mic-style roll-off.
//
// This is a filter model, not a measured impulse response. For a real
// measured cab, replace process() with a convolution.

namespace rock700 {

class Cabinet {
public:
    // Thiele-Small estimates for a 12" guitar driver in a closed box.
    static constexpr double kFs = 80.0;   // free-air resonance, Hz
    static constexpr double kQts = 0.45;  // total Q
    static constexpr double kVasL = 40.0; // equivalent compliance volume, litres
    static constexpr double kVbL = 50.0;  // box volume, litres

    void prepare(double fs) {
        const double alpha = kVasL / kVbL;
        const double fc = kFs * std::sqrt(1.0 + alpha);
        const double qtc = kQts * std::sqrt(1.0 + alpha);
        box_.setCoeffs(design::highpass(fs, fc, qtc));
        breakup_.setCoeffs(design::peak(fs, 3200.0, 1.5, 5.0));  // cone breakup
        mic_.setCoeffs(design::lowpass(fs, 6500.0, 0.7));        // mic/speaker roll-off
        reset();
    }

    void reset() noexcept {
        box_.reset();
        breakup_.reset();
        mic_.reset();
    }

    double process(double x) noexcept {
        return mic_.process(breakup_.process(box_.process(x)));
    }

private:
    Biquad box_, breakup_, mic_;
};

}  // namespace rock700
