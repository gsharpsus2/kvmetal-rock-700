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
inline constexpr const char* reverb = "reverb";
inline constexpr const char* drive = "drive";
inline constexpr const char* cabinet = "cabinet";
inline constexpr const char* outputDb = "outputDb";
}  // namespace ids
