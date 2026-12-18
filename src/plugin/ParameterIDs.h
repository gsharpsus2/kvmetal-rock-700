#pragma once

// Parameter IDs shared by the processor and the editor. Keep them stable:
// hosts store them inside saved projects.
namespace ids {
inline constexpr const char* volumeN = "volumeN";
inline constexpr const char* trebleN = "trebleN";
inline constexpr const char* midN = "midN";
inline constexpr const char* bassN = "bassN";
inline constexpr const char* gain = "gain";
inline constexpr const char* volumeD = "volumeD";
inline constexpr const char* trebleD = "trebleD";
inline constexpr const char* midD = "midD";
inline constexpr const char* bassD = "bassD";
inline constexpr const char* wetOutput = "reverbOutputDb";
inline constexpr const char* send = "reverbSend";
inline constexpr const char* reverb = "reverb";
inline constexpr const char* drive = "drive";
inline constexpr const char* cabinet = "cabinet";
// Additional: power supply sag (on/off and 0-10 amount) and speaker load amount.
inline constexpr const char* sagOn = "sagOn";
inline constexpr const char* sagAmount = "sagAmount";
inline constexpr const char* loadAmount = "loadAmount";
inline constexpr const char* legacySagOhms = "powerSag";  // read once from old projects
inline constexpr const char* reactiveLoad = "reactiveLoad";
// Cabinet mixer: the built-in model row, then four user impulse slots.
inline constexpr const char* modelLevel = "modelLevel";
inline constexpr const char* modelMute = "modelMute";
inline constexpr const char* modelFlip = "modelFlip";
inline constexpr const char* levels[]{"ir1Level","ir2Level","ir3Level","ir4Level"};
inline constexpr const char* mutes[]{"ir1Mute","ir2Mute","ir3Mute","ir4Mute"};
inline constexpr const char* flips[]{"ir1Flip","ir2Flip","ir3Flip","ir4Flip"};
}  // namespace ids
