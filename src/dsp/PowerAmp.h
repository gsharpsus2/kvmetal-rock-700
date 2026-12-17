#pragma once
#include <cmath>

// Solid-state power section: linear gain, then a soft knee at the rail.
//
//   y = rail * u / (1 + |u|^p)^(1/p),   u = gain * vin / rail,   p = 6
//
// The curve stays almost linear up to about half the rail and then bends
// sharply, like a solid-state amp with feedback. A tanh limiter bends much
// earlier (about 1% THD at half power), which made the clean channel sound
// distorted well before the amp was near its rated power.
//
// Spec: 65 W into 8 ohm at 5% THD (32.25 V peak). With p = 6 and rail = 33 V,
// THD is about 5.2% at 32.25 V and about 0.07% at 16 V. tests/test_dsp.cpp
// checks the rated point.

namespace rock700 {

inline double powerAmpLimit(double vin, double gain, double railVolts) noexcept {
    constexpr double kKneeExponent = 6.0;
    const double u = gain * vin / railVolts;
    return railVolts * u / std::pow(1.0 + std::pow(std::fabs(u), kKneeExponent), 1.0 / kKneeExponent);
}

}  // namespace rock700
