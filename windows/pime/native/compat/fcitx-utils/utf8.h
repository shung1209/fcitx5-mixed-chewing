// SPDX-License-Identifier: LGPL-2.1-or-later
// Generated with AI assistance from Codex.
#pragma once
#include <cstdint>
#include <limits>
#include <string_view>

// Only the portable target includes this header. Linux uses Fcitx's version.
namespace fcitx::utf8 {
inline constexpr size_t INVALID_LENGTH = std::numeric_limits<size_t>::max();
template <typename It> uint32_t getChar(It it, It end) {
  if (it == end) return 0xffffffff;
  const unsigned char lead = *it++;
  if (lead < 0x80) return lead;
  unsigned n;
  uint32_t value, minimum;
  if (lead >= 0xc2 && lead <= 0xdf) { n = 1; value = lead & 31; minimum = 0x80; }
  else if (lead >= 0xe0 && lead <= 0xef) { n = 2; value = lead & 15; minimum = 0x800; }
  else if (lead >= 0xf0 && lead <= 0xf4) { n = 3; value = lead & 7; minimum = 0x10000; }
  else return 0xffffffff;
  while (n--) {
    if (it == end) return 0xffffffff;
    const unsigned char c = *it++;
    if ((c & 0xc0) != 0x80) return 0xffffffff;
    value = (value << 6) | (c & 63);
  }
  if (value < minimum || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) return 0xffffffff;
  return value;
}
// Callers use this only after validating the complete UTF-8 string.
template <typename It> size_t ncharByteLength(It it, size_t count) {
  size_t bytes = 0;
  while (count--) {
    unsigned char c = *it;
    size_t n = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
    it += n; bytes += n;
  }
  return bytes;
}
inline size_t lengthValidated(std::string_view text) {
  size_t count = 0;
  for (auto it = text.begin(); it != text.end(); ++count) {
    if (getChar(it, text.end()) == 0xffffffff) return INVALID_LENGTH;
    it += ncharByteLength(it, 1);
  }
  return count;
}
}
