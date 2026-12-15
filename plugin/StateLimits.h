#pragma once
#include <string_view>

namespace u110 {
inline constexpr int projectStateLimit = 65536;
inline constexpr std::size_t maxRomPathBytes = 4096;
inline constexpr int digestCharacters = 64;
inline constexpr int latestStateSchema = 7;
inline constexpr std::string_view earlierFirmware = "2.00", latestFirmware = "2.03";
inline bool supportedFirmware(std::string_view version) noexcept {
    return version == earlierFirmware || version == latestFirmware;
}
} // namespace u110
