#pragma once
#include <vector>

#include "AmpChannel.h"

// Presets from page 5 of the original amp's owner's manual ("Sound Settings").
//
// The knob positions were read from the manual's illustrations. They are
// APPROXIMATE, probably within about one or two steps. Verify them against the
// page, then fix the numbers here. The "Init" preset is all knobs at 12 o'clock
// (5 on the 0..10 scale), as requested.

namespace rock700 {

struct Preset {
    const char* name;
    Settings settings;
};

inline Settings makeSettings(bool drive,
                             double volN, double trebN, double midN, double bassN,
                             double gain, double volD, double trebD, double midD,
                             double bassD, double reverb) {
    Settings s;
    s.drive = drive;
    s.volumeN = volN;
    s.trebleN = trebN;
    s.midN = midN;
    s.bassN = bassN;
    s.gain = gain;
    s.volumeD = volD;
    s.trebleD = trebD;
    s.midD = midD;
    s.bassD = bassD;
    s.reverb = reverb;
    return s;
}

inline const std::vector<Preset>& presets() {
    static const std::vector<Preset> list = {
        // name, drive select, Normal (vol/treb/mid/bass), Drive (gain/vol/treb/mid/bass), reverb
        { "Init",            makeSettings(false, 5, 5, 5, 5,  5, 5, 5, 5, 5,  5) },
        { "Spotless",        makeSettings(false, 3, 7, 5, 3,  1, 1, 1, 1, 1,  1) },
        { "Shattered Glass", makeSettings(true,  1, 1, 1, 1,  4, 3, 8, 9, 5,  1) },
        { "Thick n' Creamy", makeSettings(true,  1, 1, 1, 1,  8, 5, 2, 10, 6, 3) },
        { "Chunk-i-fied",    makeSettings(true,  1, 1, 1, 1,  8, 4, 7, 9, 5,  5) },
        { "Austin Blues",    makeSettings(true,  1, 1, 1, 1,  4, 3, 6, 7, 4,  4) },
        { "Hot Rod",         makeSettings(true,  1, 1, 1, 1,  1, 2, 3, 2, 5,  2) },
    };
    return list;
}

}  // namespace rock700
