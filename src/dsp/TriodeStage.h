#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include "Biquad.h"
#include "AnalogParts.h"

namespace rock700 {

// 050377 sheet 1: R31 drives opposed diode-connected halves of V1.
// The 40 V supply feeds the heater network. TP6/7 are biased by
// R35/R36 and R38/R37. Include both divider impedances and C20 charge.
class TriodeStage {
public:
    void prepare(double fs) {
        // Thevenin equivalent looking from V1 into R31 and C20/R39.
        capR_ = 1/(2*fs*47e-9);
        load_ = 1e6+capR_;
        fraction_ = 100e3/(100e3+load_);
        const double sourceR = fraction_*load_;
        constexpr double biasR = 1500.*220/1720;
        // For either conducting half solve Vopen = Vjunction + (Rs+Rb)*I.
        // The opposite half is below cutoff. Store the common signal node.
        for (size_t i=0; i<curve_.size(); ++i) {
            const double open=i*step;
            double lo=0, hi=open;
            for (int j=0; j<40; ++j) {
                const double v=(lo+hi)*.5;
                if (v+(sourceR+biasR)*current(v-bias)<open) lo=v;
                else hi=v;
            }
            curve_[i]=open-sourceR*current(.5*(lo+hi)-bias);
        }
        charge_=0;
        // U3B: 1 + (R40 || C21) / R41, bilinear transform.
        const double k = 2 * fs * 22e3 * 1e-9;
        const double g = 1 + 22e3 / 3.6e3;
        feedback_.setCoeffs(design::normalise(g + k, g - k, 0, 1 + k, 1 - k, 0));
        u3b_.prepare(fs);
        reset();
    }

    void reset() noexcept { charge_=0; feedback_.reset(); u3b_.reset(); }

    double process(double tp5) noexcept {
        const double open = tp5 + fraction_*(charge_-tp5);
        const double pos = std::min(16.0, std::abs(open)) / step;
        const auto i = std::min(static_cast<size_t>(pos), curve_.size() - 2);
        const double v = curve_[i] + (pos - i) * (curve_[i + 1] - curve_[i]);
        const double i20 = (std::copysign(v,open)-charge_)/load_;
        charge_ += 2*capR_*i20;
        const double out = feedback_.process(1e6*i20);
        return u3b_.process(out);
    }

private:
    static constexpr double bias = 16.0 * 220 / (1500 + 220);
    static constexpr double step = 1.0 / 128;
    static double current(double v) noexcept {
        // [E] Rutt, Fig. 10, grid current only. Use as a proxy for total
        // diode current; the cubic extension above 0 V is unmeasured here.
        const double x = std::max(0.0, v + 0.53);
        return 3.1e-4 * x * x * x;
    }
    std::array<double, 2049> curve_{};
    TL072Output u3b_;
    double fraction_=0, charge_=0, capR_=0, load_=1;
    Biquad feedback_;
};

} // namespace rock700
