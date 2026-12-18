#pragma once
#include <algorithm>
#include <cmath>
#include "RcNetwork.h"
#include "Ramp.h"
#include "AnalogParts.h"

namespace rock700 {

// 050377 rev A, TP2 -> U2A -> U2B. R28 wiper is driven by U2A.
// Its lower track is part of R27 feedback and its upper track feeds C17.
class DrivePreamp {
public:
    template<class Circuit>
    static void stampInput(Circuit& n, int source, int base) {
        n.r(source,base+0,1000);      // R22
        n.r(base+0,base+1,22000);      // R23
        n.r(base+1,base+2,22000);      // R24
        n.r(base+2,-2,8200);      // R25
        n.c(base+0,base+2,33e-9);      // C12
        n.c(base+0,-2,33e-9);     // C13
        n.c(base+1,-2,33e-9);     // C14
    }

    void prepare(double fs) {
        fs_ = fs;
        u2a_.prepare(fs);
        u2b_.prepare(fs);
        RcNetwork<3,3>::Circuit n(fs);
        stampInput(n,-1,0);
        input_.configure(n,2);

        capR_ = 1 / (2 * fs * 470e-9); // trapezoidal resistance of C16 and C17
        g18_ = 2 * fs * 100e-12;
        zB_ = 1 / (1.0/180000 + g18_); // R30 || C18
        setting_ = -1;
        setGain(5);
        reset();
    }

    void reset() noexcept {
        series_.finish(); zA_.finish();
        input_.reset();
        u2a_.reset();
        u2b_.reset();
        h15_ = h16_ = h17_ = h18_ = 0;
    }

    void setGain(double knob, int samples=0) noexcept {
        if (setting_ == knob) return;
        setting_ = knob;
        // Part 002-7943-000: 15k between pins 1 and 2 at half travel.
        // Pin 1 toward R27 best fits TP3 and TP5 at Gain 1 in
        // tools/check_front.py. The physical pin numbering is unmarked.
        const double x = std::clamp(knob * .1, 0., 1.);
        const double w = std::pow(x, std::log(.30)/std::log(.5));
        g15_ = 2 * fs_ * 470e-12;
        zA_.set(1 / (1 / (47000 + 50000*w) + g15_),samples); // R27 + lower track || C15
        series_.set(3300 + 50000*(1-w) + capR_,samples);     // R29 + upper track + C17
    }

    double process(double afterC4, double& tp3) noexcept {
        return processFiltered(input_.process(afterC4),tp3);
    }

    double processFiltered(double v, double& tp3) noexcept {
        // History voltages h = Vc + Ic / (2 fs C). When an op-amp
        // saturates, solve the passive branch again with its output fixed.
        const double zA = zA_.next();
        const double series = series_.next();
        const double leg = 3300 + capR_; // R26, C16
        const double a = zA * g15_ * h15_;
        double i = (v-h16_) / leg;
        const double idealA = v + a + zA*i;
        tp3 = u2a_.process(idealA);
        if (tp3 != idealA) i = (tp3-a-h16_) / (leg+zA);
        h15_ = 2*(a+zA*i) - h15_;
        h16_ += 2*capR_*i;

        const double source = tp3 - h17_;
        const double b = zB_ * g18_ * h18_;
        // U2B holds its input at virtual ground until it reaches a limit.
        const double node = diodePairVoltage(source * onResistance / (series + onResistance),
                                              series*onResistance / (series+onResistance));
        double j = node/onResistance;
        double feed = (source-node)/series;
        const double idealB = -b - zB_*j;
        const double tp5 = u2b_.process(idealB);
        if (tp5 != idealB) {
            const double load = onResistance + zB_;
            const double open = (source*load + (tp5+b)*series) / (series+load);
            const double limited = diodePairVoltage(open, series*load/(series+load));
            j = (limited-tp5-b)/load;
            feed = (source-limited)/series;
        }
        h17_ += 2*capR_*feed;
        h18_ = 2*(b+zB_*j) - h18_;
        return tp5;
    }

private:
    TL072Output u2a_, u2b_;
    static constexpr double onResistance = 45; // [E] J113 Fig. 9, 25 C, VGS(off) ~ -2 V
    RcNetwork<3,3> input_;
    double fs_ = 0, setting_ = -1, capR_ = 0;
    Ramp series_, zA_;
    double zB_ = 0, g15_ = 0, g18_ = 0;
    double h15_ = 0, h16_ = 0, h17_ = 0, h18_ = 0;
};
} // namespace rock700
