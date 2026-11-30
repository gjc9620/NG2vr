#pragma once

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string_view>

namespace ng2::vr {

// Player configuration is written using a decimal point in every locale.
inline bool ParseEyeScale(std::string_view text, double& scale) {
  if (text.empty()) return false;
  double parsed = 0;
  const auto end = text.data() + text.size();
  const auto result = std::from_chars(text.data(), end, parsed, std::chars_format::fixed);
  if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(parsed) ||
      parsed < 0.25 || parsed > 1.5)
    return false;
  scale = parsed;
  return true;
}

inline uint32_t ScaledEyeDimension(uint32_t recommended, uint32_t viewMax, uint32_t systemMax,
                                   uint32_t deviceMax, double scale, uint64_t& requested) {
  // Capture the full request before reducing to OpenXR's signed sub-image extent.
  requested = std::max<uint64_t>(1, uint64_t(std::round(double(recommended) * scale)));
  const auto maximum = std::min({viewMax, systemMax, deviceMax, uint32_t(std::numeric_limits<int32_t>::max())});
  if (!recommended || !maximum) return 0;
  return uint32_t(std::min<uint64_t>(requested, maximum));
}

}  // namespace ng2::vr
