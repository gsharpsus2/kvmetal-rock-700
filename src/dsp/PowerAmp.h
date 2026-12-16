#pragma once
#include <cmath>

// Solid-state power section: linear gain, then a soft limit at the rail.
//
// Spec: 65 W into 8 ohm at 5% THD (service manual). 65 W into 8 ohm is
// 32.25 V peak. For a tanh limiter, THD at 1 kHz is about k^2/12 where
// k = peak / rail. 5% gives k = 0.775, so rail = 32.25 / 0.775 = 41.6 V.
// That is the first-order estimate. Higher harmonics add more THD, so the
// measured rail that gives 5% is about 45 V. tests/test_dsp.cpp checks it.

namespace rock700 {

inline double powerAmpLimit(double vin, double gain, double railVolts) noexcept {
    return railVolts * std::tanh(gain * vin / railVolts);
}

}  // namespace rock700
