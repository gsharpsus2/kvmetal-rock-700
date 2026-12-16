#pragma once
#include <algorithm>
#include <cmath>

// One common-cathode triode gain stage, solved per sample.
//
// Model: Koren's triode equation for a 12AX7 (published parameters) combined
// with the plate load line Vp = Vb - Rp * Ip(Vgk, Vp). The cathode resistor is
// assumed bypassed by a capacitor, so only the fixed grid bias sets the
// operating point. The plate equation is solved by a safeguarded Newton
// iteration, which is what makes the clipping behave like a real stage.
//
// Pure C++, no JUCE dependency.

namespace rock700 {

// Koren 12AX7 (ECC83) triode constants.
struct Koren12AX7 {
    static constexpr double mu = 100.0, ex = 1.4, kg1 = 1060.0, kp = 600.0, kvb = 300.0;

    static double softplus(double x) noexcept {
        return x > 30.0 ? x : std::log1p(std::exp(x));
    }

    // Plate current in amperes. vgk: grid-cathode volts. vpk: plate-cathode volts.
    static double plateCurrent(double vgk, double vpk) noexcept {
        const double e1 = (vpk / kp) *
                          softplus(kp * (1.0 / mu + vgk / std::sqrt(kvb + vpk * vpk)));
        return e1 > 0.0 ? std::pow(e1, ex) / kg1 : 0.0;
    }
};

struct TriodeSpec {
    double vb;     // plate supply (B+) in volts
    double rp;     // plate load resistor in ohms
    double vbias;  // fixed grid bias in volts (negative)
};

class TriodeStage {
public:
    // lpHz: plate-load / Miller roll-off. hpHz: plate coupling high-pass.
    void prepare(double fs, const TriodeSpec& spec, double lpHz, double hpHz) {
        spec_ = spec;
        aHp_ = std::exp(-2.0 * kPi() * hpHz / fs);
        kLp_ = 1.0 - std::exp(-2.0 * kPi() * lpHz / fs);
        // Quiescent plate voltage, used to remove the DC offset.
        vpPrev_ = spec_.vb * 0.5;
        vpQuiet_ = solvePlate(spec_.vbias);
        reset();
    }

    void reset() noexcept {
        vpPrev_ = vpQuiet_;
        hpX_ = 0.0;
        hpY_ = 0.0;
        lpY_ = 0.0;
    }

    // vin: grid input in volts (AC). Returns the inverted AC plate voltage.
    double process(double vin) noexcept {
        // Grid clamp: real grids draw current above about +0.7 V, which stops
        // runaway. The lower bound is far away and only guards the solver.
        const double vgk = std::clamp(spec_.vbias + vin, -20.0, 0.7);
        const double vp = solvePlate(vgk);
        double x = -(vp - vpQuiet_);

        // Plate coupling high-pass, first order.
        const double hp = aHp_ * (hpY_ + x - hpX_);
        hpX_ = x;
        hpY_ = hp;

        // Plate-load low-pass.
        lpY_ += kLp_ * (hp - lpY_);
        return lpY_;
    }

private:
    static constexpr double kPi() noexcept { return 3.14159265358979323846; }

    // Finds the plate voltage Vp in [0, Vb] where Vp = Vb - Rp * Ip(vgk, Vp).
    double solvePlate(double vgk) noexcept {
        double vp = vpPrev_;
        double lo = 0.0, hi = spec_.vb;
        for (int it = 0; it < 10; ++it) {
            const double ip = Koren12AX7::plateCurrent(vgk, vp);
            const double g = spec_.vb - spec_.rp * ip - vp;  // decreasing in vp
            if (g > 0.0) lo = vp; else hi = vp;
            if (std::fabs(g) < 1e-4) break;

            const double h = 1e-3;
            const double dip = (Koren12AX7::plateCurrent(vgk, vp + h) - ip) / h;
            const double dg = -spec_.rp * dip - 1.0;
            double vnew = vp - g / dg;
            if (!(vnew > lo && vnew < hi)) vnew = 0.5 * (lo + hi);  // safeguard
            if (std::fabs(vnew - vp) < 1e-6) { vp = vnew; break; }
            vp = vnew;
        }
        vpPrev_ = vp;
        return vp;
    }

    TriodeSpec spec_{};
    double aHp_ = 0.0, kLp_ = 1.0;
    double vpPrev_ = 0.0, vpQuiet_ = 0.0;
    double hpX_ = 0.0, hpY_ = 0.0, lpY_ = 0.0;
};

}  // namespace rock700
