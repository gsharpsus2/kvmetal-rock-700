// Standalone checks for the DSP core. No JUCE needed.
// Build (VS Developer prompt):  cl /std:c++17 /EHsc /O2 /I src tests\test_dsp.cpp
//
// These are sanity checks and one level calibration against the manual's test
// point. They do NOT prove the tone is right. That needs a listening test.

#include <cmath>
#include <cstdio>
#include <vector>

#include "dsp/Presets.h"
#include "dsp/AmpChannel.h"

using rock700::Channel;
using rock700::Settings;

static int g_failures = 0;

static void check(bool ok, const char* what) {
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_failures;
}

// Runs a sine through a fresh channel and returns the steady-state output RMS
// (digital units) and peak, after a settling time.
struct Measure { double rms; double peak; bool finite; };

static Measure runSine(const Settings& s, double fs, double freq, double amp,
                       double seconds = 1.0, double settle = 0.4) {
    Channel ch;
    ch.prepare(fs);
    ch.setSettings(s);
    const int n = static_cast<int>(fs * seconds);
    const int skip = static_cast<int>(fs * settle);
    double acc = 0.0, peak = 0.0;
    bool finite = true;
    for (int i = 0; i < n; ++i) {
        const double x = amp * std::sin(2.0 * 3.14159265358979323846 * freq * i / fs);
        const double y = ch.process(x);
        if (!std::isfinite(y)) finite = false;
        if (i >= skip) {
            acc += y * y;
            if (std::fabs(y) > peak) peak = std::fabs(y);
        }
    }
    return { std::sqrt(acc / (n - skip)), peak, finite };
}

int main() {
    const double fs = 192000.0;  // the plugin runs the core 4x oversampled

    // ---- 1. Calibration anchor from the manual ----
    // Notes 7: input 8 mV at 1 kHz (TP1), drive channel, GAIN 1, all else 5, reverb 1.
    // Speaker reads 4.5 V AC (TP21).
    {
        Settings s;
        s.drive = true;
        s.gain = 1.0;
        s.volumeD = 5.0;
        s.trebleD = 5.0;
        s.midD = 5.0;
        s.bassD = 5.0;
        s.reverb = 1.0;
        s.cabinet = false;  // cabinet EQ shifts level; the anchor is at the terminals
        const Measure m = runSine(s, fs, 1000.0, 0.008 * std::sqrt(2.0));
        const double volts = m.rms * rock700::config::kSpeakerFullScale;
        std::printf("      anchor speaker RMS = %.3f V (manual: 4.5 V)\n", volts);
        check(m.finite, "anchor: output finite");
        check(volts > 3.0 && volts < 6.0, "anchor: speaker within 3..6 V (manual 4.5 V)");
    }

    // ---- 2. Stability at extremes (no NaN, bounded output) ----
    {
        Settings s;
        s.drive = true;
        s.gain = 10.0;
        s.volumeD = 10.0;
        s.trebleD = 10.0;
        s.midD = 0.0;
        s.bassD = 10.0;
        s.reverb = 10.0;
        const Measure m = runSine(s, fs, 220.0, 1.0);
        std::printf("      drive max: rms=%.3f peak=%.3f\n", m.rms, m.peak);
        check(m.finite, "drive max: finite");
        // Cab boost and reverb can overshoot 1.0; the plugin output trim handles that.
        check(m.peak < 2.0, "drive max: peak below 2.0 (digital, before output trim)");
    }
    {
        Settings s;
        s.drive = false;
        s.volumeN = 10.0;
        s.trebleN = 10.0;
        s.midN = 10.0;
        s.bassN = 10.0;
        s.reverb = 10.0;
        const Measure m = runSine(s, fs, 110.0, 1.0);
        std::printf("      normal max: rms=%.3f peak=%.3f\n", m.rms, m.peak);
        check(m.finite, "normal max: finite");
        check(m.peak < 2.0, "normal max: peak below 2.0 (digital, before output trim)");
    }

    // ---- 3. Drive really clips, Normal is cleaner ----
    {
        Settings lo, hi;
        lo.drive = hi.drive = true;
        lo.gain = 1.0;
        hi.gain = 9.0;
        lo.cabinet = hi.cabinet = false;
        const Measure a = runSine(lo, fs, 1000.0, 0.002);
        const Measure b = runSine(hi, fs, 1000.0, 0.002);
        std::printf("      drive gain 1 vs 9 (2 mV in): rms %.4f vs %.4f\n", a.rms, b.rms);
        check(b.rms > a.rms, "drive: more gain gives more output");
    }

    // ---- 4. Tone controls move the level in the expected direction ----
    {
        Settings flat, bassUp;
        flat.drive = bassUp.drive = false;
        flat.cabinet = bassUp.cabinet = false;
        bassUp.bassN = 10.0;
        // Small level so the Normal channel stays out of the power-amp limit.
        const Measure f100 = runSine(flat, fs, 100.0, 0.002);
        const Measure b100 = runSine(bassUp, fs, 100.0, 0.002);
        const Measure f5k = runSine(flat, fs, 5000.0, 0.002);
        const Measure b5k = runSine(bassUp, fs, 5000.0, 0.002);
        std::printf("      bass max: 100 Hz x%.2f, 5 kHz x%.2f\n",
                    b100.rms / f100.rms, b5k.rms / f5k.rms);
        check(b100.rms > f100.rms * 1.5, "bass max boosts 100 Hz");
        check(std::fabs(b5k.rms / f5k.rms - 1.0) < 0.15, "bass max leaves 5 kHz alone");
    }

    // ---- 5. Reverb adds a tail after a click ----
    {
        Settings s;
        s.drive = false;
        s.cabinet = false;
        s.reverb = 10.0;
        Channel ch;
        ch.prepare(fs);
        ch.setSettings(s);
        double tail = 0.0;
        for (int i = 0; i < static_cast<int>(fs * 0.5); ++i) {
            const double x = (i == 100) ? 0.5 : 0.0;
            const double y = ch.process(x);
            if (i > static_cast<int>(fs * 0.15)) tail += y * y;
        }
        std::printf("      reverb tail energy (after 150 ms) = %.6f\n", tail);
        check(tail > 1e-8, "reverb: audible tail after a click");
    }

    const double kPi = 3.14159265358979323846;

    // ---- 6. Power amp: 65 W into 8 ohm at 5% THD ----
    // Find the input where the 1 kHz fundamental is 32.25 V peak (65 W into 8 ohm),
    // then measure THD from the harmonic amplitudes.
    {
        const double g = rock700::config::kPowerGain;
        const double r = rock700::config::kPowerRail;
        const double targetPeak = std::sqrt(65.0 * 8.0) * std::sqrt(2.0);  // 32.25 V
        const int N = 48000;  // 1 s at 48 kHz = 1000 whole cycles of 1 kHz
        auto harmonicAmps = [&](double a, std::vector<double>& amps) {
            std::vector<double> y(N);
            for (int i = 0; i < N; ++i)
                y[i] = rock700::powerAmpLimit(a * std::sin(2.0 * kPi * 1000.0 * i / 48000.0), g, r);
            amps.assign(11, 0.0);
            for (int k = 1; k <= 10; ++k) {
                double sc = 0.0, ss = 0.0;
                for (int i = 0; i < N; ++i) {
                    const double ph = 2.0 * kPi * k * 1000.0 * i / 48000.0;
                    sc += y[i] * std::cos(ph);
                    ss += y[i] * std::sin(ph);
                }
                amps[k] = 2.0 / N * std::sqrt(sc * sc + ss * ss);
            }
        };
        double lo = 0.1, hi = 10.0;
        std::vector<double> amps;
        for (int it = 0; it < 40; ++it) {
            const double mid = 0.5 * (lo + hi);
            harmonicAmps(mid, amps);
            if (amps[1] < targetPeak) lo = mid; else hi = mid;
        }
        harmonicAmps(0.5 * (lo + hi), amps);
        double harmSq = 0.0;
        for (int k = 2; k <= 10; ++k) harmSq += amps[k] * amps[k];
        const double thd = std::sqrt(harmSq) / amps[1];
        std::printf("      65 W point: fundamental %.2f V peak, THD %.2f%%\n", amps[1], thd * 100.0);
        check(std::fabs(amps[1] - targetPeak) < 0.1, "power: 65 W point reached (32.25 V peak)");
        check(thd > 0.04 && thd < 0.06, "power: THD 4..6% at 65 W (spec 5%)");
    }

    // ---- 6b. Clean channel at the nominal input (100 mV, spec) ----
    // Normal channel, cabinet off, no reverb, 1 kHz sine. The clean channel must
    // stay clean at moderate volume and reach about rated power only at Volume 10.
    {
        struct Clean { double watts; double thd; };
        auto cleanAt = [&](double volume, double amp) {
            Settings s;
            s.drive = false;
            s.cabinet = false;
            s.reverb = 0.0;
            s.volumeN = volume;
            Channel ch;
            ch.prepare(fs);
            ch.setSettings(s);
            const int skip = static_cast<int>(fs * 0.4);  // whole cycles of 1 kHz
            const int n = static_cast<int>(fs);            // 1 s
            std::vector<double> y;
            y.reserve(n);
            for (int i = 0; i < skip + n; ++i) {
                const double out = ch.process(amp * std::sin(2.0 * kPi * 1000.0 * i / fs));
                if (i >= skip) y.push_back(out * rock700::config::kSpeakerFullScale);
            }
            auto harm = [&](int k) {
                double sc = 0.0, ss = 0.0;
                for (int i = 0; i < n; ++i) {
                    const double ph = 2.0 * kPi * k * 1000.0 * i / fs;
                    sc += y[i] * std::cos(ph);
                    ss += y[i] * std::sin(ph);
                }
                return 2.0 / n * std::sqrt(sc * sc + ss * ss);
            };
            const double a1 = harm(1);
            double harmSq = 0.0;
            for (int k = 2; k <= 9; ++k) harmSq += std::pow(harm(k), 2);
            const double vrms = a1 / std::sqrt(2.0);
            return Clean{ vrms * vrms / 8.0, std::sqrt(harmSq) / a1 };
        };
        const Clean v7 = cleanAt(7.0, 0.1);
        const Clean v10 = cleanAt(10.0, 0.1);
        std::printf("      nominal 100 mV: vol 7 = %.1f W THD %.2f%%, vol 10 = %.1f W THD %.2f%%\n",
                    v7.watts, 100.0 * v7.thd, v10.watts, 100.0 * v10.thd);
        check(v7.thd < 0.01, "clean: THD under 1% at Volume 7 with 100 mV in");
        check(v10.watts > 50.0 && v10.watts < 75.0, "clean: about rated power (50..75 W) at Volume 10 with 100 mV in");
    }

    // ---- 7. Cabinet on/off (separate tab in the plugin) ----
    {
        Settings on, off;
        on.drive = off.drive = false;
        on.reverb = off.reverb = 0.0;
        on.cabinet = true;
        off.cabinet = false;
        const Measure a60 = runSine(off, fs, 60.0, 0.002);
        const Measure b60 = runSine(on, fs, 60.0, 0.002);
        const Measure a1k = runSine(off, fs, 1000.0, 0.002);
        const Measure b1k = runSine(on, fs, 1000.0, 0.002);
        std::printf("      cabinet on/off: 60 Hz x%.2f, 1 kHz x%.2f\n",
                    b60.rms / a60.rms, b1k.rms / a1k.rms);
        // Open back: the bass rolls off, but less steeply than a sealed box (about x0.27 there).
        const double r60 = b60.rms / a60.rms;
        check(r60 > 0.3 && r60 < 0.6, "cabinet: open back, 60 Hz cut by about 4..10 dB");
        check(std::fabs(b1k.rms / a1k.rms - 1.0) < 0.25, "cabinet: 1 kHz within about 2 dB");
    }

    // ---- 8. Init preset and presets ----
    {
        const rock700::Settings init = rock700::presets()[0].settings;
        check(init.volumeN == 5 && init.trebleN == 5 && init.midN == 5 && init.bassN == 5 &&
                  init.gain == 5 && init.volumeD == 5 && init.trebleD == 5 &&
                  init.midD == 5 && init.bassD == 5 && init.reverb == 5 && !init.drive,
              "preset: Init has every knob at 12 o'clock (5), Normal selected");
        const rock700::Settings def;
        check(def.reverb == 5 && def.gain == 5 && def.volumeN == 5,
              "defaults match Init");
        bool allFinite = true;
        for (const auto& p : rock700::presets()) {
            const Measure m = runSine(p.settings, fs, 330.0, 0.01, 0.5, 0.2);
            allFinite = allFinite && m.finite;
        }
        check(allFinite, "presets: every preset runs with finite output");
    }

    std::printf("\n%s (%d failure(s))\n", g_failures ? "FAILED" : "ALL PASSED", g_failures);
    return g_failures ? 1 : 0;
}
