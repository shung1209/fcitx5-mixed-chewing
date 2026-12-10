// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include <algorithm>
#include <cstddef>
namespace fcitx {
inline size_t moveGridCell(size_t index, size_t count, int horizontal, int vertical) {
  if (!count) return 0;
  const size_t start = index / 25 * 25, end = std::min(start + 25, count);
  const auto target = static_cast<long>(index) + horizontal + vertical * 5;
  if (target < static_cast<long>(start) || target >= static_cast<long>(end)) return index;
  if (horizontal && (static_cast<size_t>(target) - start) / 5 != (index - start) / 5) return index;
  return static_cast<size_t>(target);
}
}
