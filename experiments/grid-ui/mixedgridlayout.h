// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include <yoga/Yoga.h>

namespace fcitx::mixedgrid {
inline void resetLayout(YGNodeRef container, const std::vector<YGNodeRef> &cells) {
  YGNodeStyleSetFlexWrap(container, YGWrapNoWrap);
  YGNodeStyleSetWidthAuto(container);
  for (auto cell : cells) {
    YGNodeStyleSetWidthAuto(cell);
    YGNodeStyleSetHeightAuto(cell);
    YGNodeStyleSetFlexShrink(cell, 0);
  }
}
inline void fiveColumns(YGNodeRef container, const std::vector<YGNodeRef> &cells) {
  if (cells.empty()) return;
  // Measure the real Pango-backed candidate nodes before assigning cells.
  YGNodeCalculateLayout(container, YGUndefined, YGUndefined, YGDirectionLTR);
  float width = 1, height = 1;
  for (auto cell : cells) {
    width = std::max(width, std::ceil(YGNodeLayoutGetWidth(cell)));
    height = std::max(height, std::ceil(YGNodeLayoutGetHeight(cell)));
  }
  YGNodeStyleSetFlexDirection(container, YGFlexDirectionRow);
  YGNodeStyleSetFlexWrap(container, YGWrapWrap);
  YGNodeStyleSetWidth(container, width * 5);
  for (auto cell : cells) {
    YGNodeStyleSetWidth(cell, width);
    YGNodeStyleSetHeight(cell, height);
    YGNodeStyleSetFlexShrink(cell, 0);
  }
}
}
