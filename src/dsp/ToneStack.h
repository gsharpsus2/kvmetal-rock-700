#pragma once
#include "Biquad.h"

// Three-band tone section with the Bass / Mid / Treble layout of the
// Normal and Drive channels.
//
// IMPORTANT: this is an ACTIVE approximation (shelves and a bell filter), not
// the passive RC network of the real amp. The real tone stack needs its
// component values from a schematic, which we do not have. Knob centre (5)
// is exactly flat. The "Mid Shift" switch moves the mid bell up one octave.

namespace rock700 {

class ToneStack {
public:
    static constexpr double kBassHz = 120.0;
    static constexpr double kMidHz = 650.0;
    static constexpr double kMidQ = 0.9;
    static constexpr double kTrebleHz = 2600.0;
    static constexpr double kBassRangeDb = 12.0;  // knob 0 or 10 gives +/-12 dB
    static constexpr double kMidRangeDb = 10.0;
    static constexpr double kTrebleRangeDb = 12.0;

    void prepare(double fs) {
        fs_ = fs;
        setControls(5.0, 5.0, 5.0, false);
        reset();
    }

    void reset() noexcept {
        low_.reset();
        mid_.reset();
        high_.reset();
    }

    // Knobs are 0..10, centre 5 is flat.
    void setControls(double bass, double mid, double treble, bool midShift) {
        const double bDb = (bass - 5.0) / 5.0 * kBassRangeDb;
        const double mDb = (mid - 5.0) / 5.0 * kMidRangeDb;
        const double tDb = (treble - 5.0) / 5.0 * kTrebleRangeDb;
        low_.setCoeffs(design::lowShelf(fs_, kBassHz, bDb));
        mid_.setCoeffs(design::peak(fs_, midShift ? 2.0 * kMidHz : kMidHz, kMidQ, mDb));
        high_.setCoeffs(design::highShelf(fs_, kTrebleHz, tDb));
    }

    double process(double x) noexcept {
        return high_.process(mid_.process(low_.process(x)));
    }

private:
    double fs_ = 48000.0;
    Biquad low_, mid_, high_;
};

}  // namespace rock700
