// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include <algorithm>
#include <cstddef>
#include <vector>
namespace fcitx::mixedgrid {
struct CellSize { int width; int height; };
struct Geometry {
  int cellWidth = 0, cellHeight = 0;
  size_t count = 0;
  int width() const { return count ? 5 * cellWidth : 0; }
  int height() const { return static_cast<int>((count + 4) / 5) * cellHeight; }
  int x(size_t index) const { return static_cast<int>(index % 5) * cellWidth; }
  int y(size_t index) const { return static_cast<int>(index / 5) * cellHeight; }
};
inline Geometry fiveColumnGeometry(const std::vector<CellSize> &cells) {
  Geometry result;
  result.count = cells.size();
  for (const auto &cell : cells) {
    result.cellWidth = std::max({1, result.cellWidth, cell.width});
    result.cellHeight = std::max({1, result.cellHeight, cell.height});
  }
  return result;
}
}
