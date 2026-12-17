#pragma once
#include <cmath>

#include "Biquad.h"
#include "Cabinet.h"
#include "SpringReverb.h"
#include "PowerAmp.h"
#include "ToneStack.h"
#include "TriodeStage.h"

// Signal chain of the Rock 700 model (service manual PR316 schematic):
//
//   Normal:  input HPF -> U1A (x4) -> tone stack -> U1B (x30) -> volume (taper)
//   Drive:   input HPF -> U2A (GAIN) -> U2B (x3.5) -> 12AX7 (+40 V plate)
//                      -> post gain -> tone stack -> volume (taper)
//   Both:    -> power amp (rails +/-40 V, soft limit) -> 1x12 cab -> + reverb
//
// [S] = read from the schematic or the test points in the manual.
// [E] = estimate. Tune [E] values against the manual's test points and by ear.
// See README.md for the full list.

namespace rock700 {

// Front-panel state. Knobs are 0..10, centre 5 (except GAIN, which starts at 0).
struct Settings {
    bool drive = false;   // DRIVE SELECT: false = Normal, true = Drive
    // Normal channel
    double volumeN = 5.0, trebleN = 5.0, midN = 5.0, bassN = 5.0;
    // Drive channel
    double gain = 5.0, volumeD = 5.0, trebleD = 5.0, midD = 5.0, bassD = 5.0;
    // Shared
    double reverb = 5.0;      // REVERB level (default 5 = "Init", all knobs at 12 o'clock)
    bool cabinet = true;      // cabinet simulation on/off
};

namespace config {

// --- 12AX7 stage (Drive channel) ---
constexpr double kPlateSupply = 40.0;   // [S] +40 V plate rail (test point TP23)
// [E] Grid bias. The schematic shows cathode +2.0 V (TP6), but at a +40 V plate
// the tube is cut off at -2 V (no current), so the grid DC must sit near 0 V
// through the U2B network. -0.3 V gives a sensible quiescent point. Unverified.
constexpr double kGridBias = -0.3;
constexpr double kPlateLoad = 100e3;    // [E] R31 100 k assumed as plate load
constexpr TriodeSpec kTube{kPlateSupply, kPlateLoad, kGridBias};

// --- Op-amp gain stages ---
constexpr double kU1aGain = 4.0;        // [S] TP2 / TP1 = 32 mV / 8 mV
constexpr double kU1bGain = 30.0;       // [S] R16 220k / R17 7.5k, 1 + 220/7.5
constexpr double kU2bGain = 3.5;        // [S] TP5 / TP3 = 1.05 V / 0.30 V
constexpr double kU2aMinDb = 24.0;      // [E] U2A gain at GAIN = 0 (R28 ratio)
constexpr double kU2aRangeDb = 24.0;    // [E] extra dB at GAIN = 10
constexpr double kPostGain = 0.062;     // [E] U3A/U4B/U5A gain, calibrated so the anchor gives 4.5 V

// --- Input and levels ---
constexpr double kTubeInScale = 1.0;    // volts at grid per volt at U2B output [S]
constexpr double kTubeOutScale = 1.0;   // [E]
// [E] Normal channel level. The spec gives 100 mV as the nominal input. With
// this trim, 100 mV at Volume 10 (tone flat) drives the amp to about 65 W
// (rated). Lower volume settings are proportionally quieter and clean.
constexpr double kNormalTrim = 0.115;

// --- Volume taper (50 k B pots), volume knob 0..10 ---
inline double volumeLin(double knob) { const double x = knob / 10.0; return x * x; }

// --- Power amp: TIP142/TIP147 output, rails +/-40 V, 65 W into 8 ohm ---
constexpr double kPowerGain = 26.0;     // [E] closed-loop gain of the power amp
constexpr double kPowerRail = 33.0;     // [E] 65 W into 8 ohm at ~5% THD with the knee in PowerAmp.h (tests/test_dsp.cpp)
constexpr double kSpeakerFullScale = 80.0;  // digital 1.0 = 80 V at the speaker (headroom; output trim sets the level)

}  // namespace config

inline double dbToLin(double db) noexcept { return std::pow(10.0, db / 20.0); }

class Channel {
public:
    void prepare(double fs) {
        fs_ = fs;
        inHp_.setCoeffs(design::highpass(fs, 5.0, 0.707));   // input coupling (1 M, 47 nF)
        dcOut_.setCoeffs(design::highpass(fs, 20.0, 0.707));  // output DC block
        tube_.prepare(fs, config::kTube, 14000.0, 25.0);
        toneN_.prepare(fs);
        toneD_.prepare(fs);
        cab_.prepare(fs);
        reverb_.prepare(fs);
        retune();
        reset();
    }

    void reset() noexcept {
        inHp_.reset();
        dcOut_.reset();
        tube_.reset();
        toneN_.reset();
        toneD_.reset();
        cab_.reset();
        reverb_.reset();
    }

    void setSettings(const Settings& s) {
        s_ = s;
        retune();
    }

    // Input: guitar volts at J1 (digital 1.0 = 1 V). Output: digital, 1.0 = 40 V at speaker.
    double process(double x) noexcept {
        double v = inHp_.process(x);
        double sPower;
        if (!s_.drive) {
            // Normal: solid-state path, no tube.
            v *= config::kU1aGain;
            v = toneN_.process(v);
            v *= config::kU1bGain * volN_ * config::kNormalTrim;
            sPower = v;
        } else {
            // Drive: U2A (GAIN) -> U2B -> 12AX7 -> post gain -> tone -> volume.
            v *= u2aGainLin_ * config::kU2bGain;
            const double t = tube_.process(v * config::kTubeInScale);
            double w = t * config::kTubeOutScale * config::kPostGain;
            w = toneD_.process(w);
            sPower = w * volD_;
        }

        // Power amp: soft limit at the rail. Output volts.
        const double vOut = powerAmpLimit(sPower, config::kPowerGain, config::kPowerRail);
        double s = vOut / config::kSpeakerFullScale;

        if (s_.cabinet) s = cab_.process(s);
        s = dcOut_.process(s);
        return s + reverbLin_ * reverb_.process(s);
    }

private:
    void retune() {
        toneN_.setControls(s_.bassN, s_.midN, s_.trebleN, false);
        toneD_.setControls(s_.bassD, s_.midD, s_.trebleD, false);
        volN_ = config::volumeLin(s_.volumeN);
        volD_ = config::volumeLin(s_.volumeD);
        const double g = s_.gain / 10.0;
        u2aGainLin_ = dbToLin(config::kU2aMinDb + config::kU2aRangeDb * g);
        reverbLin_ = 0.25 * s_.reverb / 10.0;
    }

    double fs_ = 48000.0;
    Settings s_{};
    double volN_ = 1.0, volD_ = 1.0, u2aGainLin_ = 1.0, reverbLin_ = 0.0;

    Biquad inHp_, dcOut_;
    TriodeStage tube_;
    ToneStack toneN_, toneD_;
    Cabinet cab_;
    SpringReverb reverb_;
};

}  // namespace rock700
