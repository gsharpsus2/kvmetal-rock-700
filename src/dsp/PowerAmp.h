#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include "SpeakerLoad.h"

// Solid-state power section: linear gain, then a soft knee at the rail.
//
//   y = rail * u / (1 + |u|^p)^(1/p),   u = gain * vin / rail,   p = 6
//
// The curve stays almost linear up to about half the rail and then bends
// sharply, like a solid-state amp with feedback. A tanh limiter bends much
// earlier (about 1% THD at half power), which made the clean channel sound
// distorted well before the amp was near its rated power.
//
// Rail and knee fitted to 65 W total into 8 ohms at about 5% THD.
namespace rock700 {

// f(u) = u / (1 + u^6)^(1/6). Share a table for the denominator on
// [0,1]. Above unity use f(u) = sign(u) / (1 + (1/u)^6)^(1/6).
inline const auto kneeTable = [] {
    std::array<double,4097> table{};
    for (size_t i=0; i<table.size(); ++i) {
        const double x=static_cast<double>(i)/4096;
        const double cube=x*x*x;
        table[i]=std::pow(1+cube*cube,-1./6);
    }
    return table;
}();

inline double powerAmpLimit(double vin, double gain, double railVolts) noexcept {
    const double volts=gain*vin, a=std::abs(volts);
    const double pos=4096*(a>railVolts ? railVolts/a : a/railVolts);
    const auto i=std::min(static_cast<size_t>(pos),size_t{4095});
    const double k=kneeTable[i]+(pos-i)*(kneeTable[i+1]-kneeTable[i]);
    return std::clamp(volts,-railVolts,railVolts)*k;
}

struct EightOhmLoad {
    void prepare(double) {}
    void reset() noexcept {}
    double impedanceStep() const noexcept { return 8.; }
    double history() const noexcept { return 0.; }
    void advance(double) noexcept {}
};

// Full-wave rectifier, 30-0-30 V RMS. Each half winding feeds one
// reservoir per half cycle. R and leakage L are modelling assumptions.
class SupplyRails {
    struct Rail {
        double volts=40, amps=0;
        void tick(double source, double load, double alpha, double beta) noexcept {
            amps=std::max(0.,(amps+alpha*(source-volts))*beta);
            volts=std::clamp(volts+alpha*(.0018/.0022)*(amps-load),0.,50.);
        }
    } pos_,neg_;
    double phase_=0, increment_=0, alpha_=0;
public:
    void prepare(double rate) noexcept {
        increment_=50./rate;
        alpha_=1/(rate*.0018); // dt/L, assumed 1.8 mH
        reset();
    }
    void reset() noexcept { pos_={}; neg_={}; phase_=0; }
    void advance(double current, double resistance) noexcept {
        // Approximate 1N5402 drop and slope, hot heater on positive rail.
        const double source=42.42640687*std::abs(std::cos(6.28318530718*phase_))-.84;
        phase_+=increment_;
        if (phase_>=1) phase_-=1;
        const double beta=1/(1+alpha_*(resistance+.012));
        const double heater=std::max(0.,(pos_.volts-12.4)/(470./3));
        pos_.tick(source,.15+heater+std::max(0., current),alpha_,beta);
        neg_.tick(source,.15+std::max(0.,-current),alpha_,beta);
    }
    double voltage(bool positive) const noexcept { return positive ? pos_.volts : neg_.volts; }
};

// U7 with current feedback through R98. Gain and rail refer to CP1 to ground.
template<class Load>
class OutputStage {
    static constexpr double sense=.22, emitter=.47, r83=3900;
    static constexpr double k85=r83/680e3, k99=r83/3900;
    static constexpr double ref=k85*(1+emitter/(8+sense))+k99*sense/(8+sense);
    Load speaker_;
    SupplyRails supply_;
    double step_=0, hp_=0, hpState_=0, lp_=0, lpState_=0;
    double driver_=0, current_=0, inverseZ_=0, solve_=0, currentWeight_=0;
public:
    void prepare(double rate) noexcept {
        speaker_.prepare(rate);
        supply_.prepare(rate);
        step_ = 2e6/rate;
        const double k = 2*rate*r83*2.2e-6; // C42
        hp_ = k/(1+k);
        // R84 = R86 = 27k. Midpoint has DC gain 1/2 and sees 13.5k.
        lp_ = 1/(1 + 2*rate*13500*2.2e-6);
        inverseZ_ = 1/(speaker_.impedanceStep()+sense+emitter);
        currentWeight_ = k99*sense - emitter*(r83/54000)*lp_;
        solve_ = 1/(k85 + (r83/54000)*lp_ + currentWeight_*inverseZ_);
        reset();
    }
    void reset() noexcept {
        speaker_.reset();
        supply_.reset();
        driver_ = current_ = hpState_ = lpState_ = 0;
    }
    // CR19/20 and CR21/22 shunt base drive once Vbe + I*Re reaches
    // Vz + Vf. Legacy conservative Vbe estimate, not a DC reading. This
    // bounds the Darlington pair under low or reactive impedances.
    static constexpr double currentLimit = (3.9+.65-2.28)/emitter;
    // sagMix blends the fixed calibrated rail (0) with the dynamic supply (1).
    // The supply keeps running at 0, so switching back does not jump.
    double process(double input, double gain, double rail, double sagOhms=0,
                   double sagMix=1) noexcept {
        const double ac = hp_*input + hpState_;
        hpState_ = -hp_*input + (2*hp_-1)*ac;
        // Solve for V18 before updating any state. I = (V18 - H)/Zstep.
        const double h = speaker_.history();
        const double demand = (ac*gain*ref - (r83/54000)*lpState_
                               + currentWeight_*inverseZ_*h)*solve_;
        // Preserve the existing calibrated knee at a loaded 35 V.
        // Zero is reserved for isolated fixed-rail circuit tests.
        if (sagOhms>0) {
            supply_.advance(current_,sagOhms);
            rail=std::max(1.,rail+sagMix*(supply_.voltage(demand>=0)-35.));
        }
        const double target = powerAmpLimit(demand,1.,rail*(1+emitter/(8+sense)));
        driver_ += std::clamp(target-driver_,-step_,step_);
        // Feed actual limited voltage back into both C44 and the speaker.
        current_ = std::clamp((driver_-h)*inverseZ_,-currentLimit,currentLimit);
        speaker_.advance(current_);
        // With base drive shunted the emitter no longer tracks U7.
        const double cp1 = h+(speaker_.impedanceStep()+sense)*current_;
        const double filtered = lp_*cp1 + lpState_;
        lpState_ = lp_*cp1 + (1-2*lp_)*filtered;
        return cp1-sense*current_;
    }
    double supplyVoltage(bool positive) const noexcept { return supply_.voltage(positive); }
    double driverVoltage() const noexcept { return driver_; }
    double cp2() const noexcept { return sense*current_; }
    double current() const noexcept { return current_; }
};

using PowerStage = OutputStage<EightOhmLoad>;
using LoadedPowerStage = OutputStage<SpeakerLoad>;

}  // namespace rock700
