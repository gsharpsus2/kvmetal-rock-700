#pragma once
#include <vector>

#include "AmpChannel.h"

// Presets from page 5 of the original amp's owner's manual ("Sound Settings").
//
// Approximate marker readings. Arguments follow physical panel order.
namespace rock700 {

struct Preset {
    const char* name;
    Settings settings;
};

inline Settings makeSettings(bool drive,
                             double volN, double trebN, double midN, double bassN,
                             double gain, double trebD, double midD,
                             double bassD, double volD, double reverb) {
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
        // name, drive select, Normal (vol/treb/mid/bass), Drive (gain/treb/mid/bass/vol), reverb
        { "Init",            makeSettings(false, 5, 5, 5, 5,  5, 5, 5, 5, 5,  5) },
        { "Spotless",        makeSettings(false, 3, 8, 5, 5,  1, 1,  1, 1, 1,  1) },
        { "Shattered Glass", makeSettings(true,  1, 1, 1, 1,  3, 7,  9, 5, 3,  1) },
        { "Thick n' Creamy", makeSettings(true,  1, 1, 1, 1,  7, 6, 10, 5, 3,  3) },
        { "Chunk-i-fied",    makeSettings(true,  1, 1, 1, 1,  7, 6,  8, 4, 3,  3) },
        { "Austin Blues",    makeSettings(true,  1, 1, 1, 1,  4, 6,  7, 4, 3,  3) },
        { "Hot Rod",         makeSettings(true,  1, 1, 1, 1, 10, 4,  3, 5, 3,  2) },
    };
    return list;
}

}  // namespace rock700
