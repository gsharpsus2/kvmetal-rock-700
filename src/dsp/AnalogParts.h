#pragma once
#include <algorithm>
#include <cmath>

namespace rock700 {

// TI tl072.pdf sections 5.8 and 5.9, typical values for +/-15 V.
// Estimates for the +/-16 V rails and actual stage loads.
struct TL072Output {
    static constexpr double swing = 13.5;
    double step = 0, last = 0;
    void prepare(double fs) noexcept { step = 20e6/fs; reset(); }
    void reset() noexcept { last = 0; }
    double process(double target) noexcept {
        const double v = std::clamp(target,-swing,swing);
        last = std::clamp(v,last-step,last+step);
        return last;
    }
};

// CR1 / CR2 across the J113 input. Approximate the 25 C curve from
// Vishay 1N4448 Fig. 2. Solve Vopen = Vnode + Rth * Idiode on each
// linear segment. The open-circuit voltage is relative to ground.
inline double diodePairVoltage(double open, double rth) noexcept {
    struct Point { double v, i; };
    constexpr Point curve[] = {{0,0},{.26,1e-6},{.38,10e-6},{.49,100e-6},
                               {.605,.001},{.68,.005},{.72,.010},{.875,.100}};
    const double target = std::abs(open);
    double left = 0;
    for (int k=1; k<8; ++k) {
        const double right = curve[k].v + rth * curve[k].i;
        if (target <= right || k==7) {
            const double t = (target-left)/(right-left);
            return std::copysign(curve[k-1].v + t*(curve[k].v-curve[k-1].v), open);
        }
        left = right;
    }
    return open;
}

} // namespace rock700
