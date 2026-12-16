#pragma once
#include <cmath>

// Biquad filters with RBJ "Audio EQ Cookbook" formulas.
// Pure C++, no JUCE dependency, so the DSP core can be tested standalone.

namespace rock700 {

struct BiquadCoeffs {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;  // normalised, a0 == 1
};

namespace design {

constexpr double kPi = 3.14159265358979323846;

inline BiquadCoeffs normalise(double b0, double b1, double b2,
                              double a0, double a1, double a2) {
    return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
}

inline BiquadCoeffs lowpass(double fs, double f0, double q) {
    const double w = 2.0 * kPi * f0 / fs, c = std::cos(w), s = std::sin(w);
    const double al = s / (2.0 * q);
    return normalise((1.0 - c) / 2.0, 1.0 - c, (1.0 - c) / 2.0,
                     1.0 + al, -2.0 * c, 1.0 - al);
}

inline BiquadCoeffs highpass(double fs, double f0, double q) {
    const double w = 2.0 * kPi * f0 / fs, c = std::cos(w), s = std::sin(w);
    const double al = s / (2.0 * q);
    return normalise((1.0 + c) / 2.0, -(1.0 + c), (1.0 + c) / 2.0,
                     1.0 + al, -2.0 * c, 1.0 - al);
}

// Parametric peak (bell). gainDb = 0 gives a transparent filter.
inline BiquadCoeffs peak(double fs, double f0, double q, double gainDb) {
    const double A = std::pow(10.0, gainDb / 40.0);
    const double w = 2.0 * kPi * f0 / fs, c = std::cos(w), s = std::sin(w);
    const double al = s / (2.0 * q);
    return normalise(1.0 + al * A, -2.0 * c, 1.0 - al * A,
                     1.0 + al / A, -2.0 * c, 1.0 - al / A);
}

// Low shelf, slope S = 1. gainDb = 0 gives a transparent filter.
inline BiquadCoeffs lowShelf(double fs, double f0, double gainDb) {
    const double A = std::pow(10.0, gainDb / 40.0);
    const double w = 2.0 * kPi * f0 / fs, c = std::cos(w), s = std::sin(w);
    const double al = s / 2.0 * std::sqrt(2.0);
    const double sq = 2.0 * std::sqrt(A) * al;
    return normalise(A * ((A + 1) - (A - 1) * c + sq),
                     2.0 * A * ((A - 1) - (A + 1) * c),
                     A * ((A + 1) - (A - 1) * c - sq),
                     (A + 1) + (A - 1) * c + sq,
                     -2.0 * ((A - 1) + (A + 1) * c),
                     (A + 1) + (A - 1) * c - sq);
}

// High shelf, slope S = 1.
inline BiquadCoeffs highShelf(double fs, double f0, double gainDb) {
    const double A = std::pow(10.0, gainDb / 40.0);
    const double w = 2.0 * kPi * f0 / fs, c = std::cos(w), s = std::sin(w);
    const double al = s / 2.0 * std::sqrt(2.0);
    const double sq = 2.0 * std::sqrt(A) * al;
    return normalise(A * ((A + 1) + (A - 1) * c + sq),
                     -2.0 * A * ((A - 1) + (A + 1) * c),
                     A * ((A + 1) + (A - 1) * c - sq),
                     (A + 1) - (A - 1) * c + sq,
                     2.0 * ((A - 1) - (A + 1) * c),
                     (A + 1) - (A - 1) * c - sq);
}

}  // namespace design

// Transposed direct form II, double precision.
class Biquad {
public:
    void setCoeffs(const BiquadCoeffs& c) noexcept { c_ = c; }
    void reset() noexcept { z1_ = 0.0; z2_ = 0.0; }

    double process(double x) noexcept {
        const double y = c_.b0 * x + z1_;
        z1_ = c_.b1 * x - c_.a1 * y + z2_;
        z2_ = c_.b2 * x - c_.a2 * y;
        return y;
    }

private:
    BiquadCoeffs c_{};
    double z1_ = 0.0, z2_ = 0.0;
};

}  // namespace rock700
