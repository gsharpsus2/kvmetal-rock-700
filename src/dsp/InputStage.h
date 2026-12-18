#pragma once
#include "AnalogParts.h"

namespace rock700 {

// J1 -> U1A, drawing 050377. R3-C2 feed node A, C3-R7 feed pin 3.
// Node B joins R4, R5 and R6. R6/R8 divide B onto pin 2. The crossing
// at pin 3 has no junction. Input x is the voltage at the jack itself.
class InputStage {
public:
    void prepare(double fs) noexcept {
        output_.prepare(fs);
        rc_ = 1 / (2 * fs * 4.7e-9); // C2 and C3 trapezoidal resistance
        y2_ = 1 / (r3 + rc_);
        y3_ = 1 / (r7 + rc_);
        // B = k*(A-h3) when the amplifier holds pin 2 at pin 3.
        k_ = (1 + r6/r8)*r7*y3_;
        const double y = y2_ + y3_ + 1/r4;
        linear_ = 1 / (y - k_/r4);
        limited_ = 1 / (y - 1/(r4*r4*yb));
        reset();
    }
    void reset() noexcept { h2_ = h3_ = 0; output_.reset(); }

    double process(double x, double* jackCurrent = nullptr) noexcept {
        const double rhs = y2_*(x-h2_) + y3_*h3_;
        double a = (rhs - k_/r4*h3_) * linear_;
        const double b = k_*(a-h3_);
        const double ideal = r5 * (yb*b - a/r4);
        const double tp2 = output_.process(ideal);
        // When U1A clips, solve both nodes with pin 1 at its actual voltage.
        if (tp2 != ideal) a = (rhs + tp2/(r4*r5*yb)) * limited_;
        const double i2 = y2_*(x-h2_-a);
        const double i3 = y3_*(a-h3_);
        h2_ += 2*rc_*i2;
        h3_ += 2*rc_*i3;
        if (jackCurrent) *jackCurrent = i2;
        return tp2;
    }

private:
    static constexpr double r3=15e3, r4=510e3, r5=15e3, r6=5100, r7=510e3, r8=6800;
    static constexpr double yb = 1/r4 + 1/r5 + 1/(r6+r8);
    double rc_=0, y2_=0, y3_=0, k_=0, linear_=0, limited_=0;
    double h2_=0, h3_=0;
    TL072Output output_;
};

} // namespace rock700
