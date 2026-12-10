// SPDX-License-Identifier: LGPL-2.1-or-later
#include "mixedgridlayout.h"
#include <cairo.h>
#include <pango/pangocairo.h>
#include <chewing.h>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

void check(bool condition, const char *message) {
  if (!condition) throw std::runtime_error(message);
}

int main(int argc, char **argv) {
  try {
    for (size_t count : {0, 1, 4, 5, 6, 17, 25}) {
      auto outer = YGNodeNew(), root = YGNodeNew();
      YGNodeInsertChild(outer, root, 0);
      YGNodeStyleSetFlexDirection(root, YGFlexDirectionRow);
      std::vector<YGNodeRef> cells;
      for (size_t i = 0; i < count; ++i) {
        auto cell = YGNodeNew(), content = YGNodeNew();
        YGNodeStyleSetWidth(content, 45 + (i % 4) * 17);
        YGNodeStyleSetHeight(content, 24 + (i % 3) * 3);
        YGNodeInsertChild(cell, content, 0);
        YGNodeInsertChild(root, cell, i);
        cells.push_back(cell);
      }
      fcitx::mixedgrid::resetLayout(root, cells);
      fcitx::mixedgrid::fiveColumns(root, cells);
      YGNodeCalculateLayout(outer, YGUndefined, YGUndefined, YGDirectionLTR);
      if (count) {
        const auto width = YGNodeLayoutGetWidth(cells[0]);
        const auto height = YGNodeLayoutGetHeight(cells[0]);
        for (size_t i = 0; i < count; ++i) {
          check(YGNodeLayoutGetLeft(cells[i]) == (i % 5) * width, "wrong column");
          check(YGNodeLayoutGetTop(cells[i]) == (i / 5) * height, "wrong row");
        }
        fcitx::mixedgrid::resetLayout(root, cells);
        YGNodeCalculateLayout(outer, YGUndefined, YGUndefined, YGDirectionLTR);
        for (auto cell : cells) check(YGNodeLayoutGetTop(cell) == 0, "collapse retained grid rows");
      }
      YGNodeFreeRecursive(outer);
    }
    if (argc == 3) {
      auto *ctx = chewing_new2(nullptr, argv[2], nullptr, nullptr);
      check(ctx != nullptr, "cannot load dictionary");
      chewing_set_autoLearn(ctx, 0);
      chewing_handle_Default(ctx, 'u'); chewing_handle_Default(ctx, '3');
      chewing_handle_Home(ctx); chewing_cand_open(ctx); chewing_cand_list_last(ctx);
      chewing_cand_Enumerate(ctx);
      std::vector<std::string> words;
      while (chewing_cand_hasNext(ctx) && words.size() < 25) {
        if (const auto *word = chewing_cand_String_static(ctx)) words.emplace_back(word);
      }
      chewing_delete(ctx);
      check(words.size() == 25, "need 25 real dictionary candidates for preview");
      words[1] = "u3"; // The English alternative also occupies a real cell.
      auto surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 840, 350);
      auto *cr = cairo_create(surface);
      cairo_set_source_rgb(cr, 0.10, 0.12, 0.16); cairo_paint(cr);
      auto *layout = pango_cairo_create_layout(cr);
      auto *font = pango_font_description_from_string("Noto Sans CJK TC 15");
      pango_layout_set_font_description(layout, font);
      pango_layout_set_text(layout, "Linux 5×5 renderer prototype · Shift+↓", -1);
      cairo_set_source_rgb(cr, 0.92, 0.94, 0.98); cairo_move_to(cr, 20, 12); pango_cairo_show_layout(cr, layout);
      auto root = YGNodeNew(); YGNodeStyleSetFlexDirection(root, YGFlexDirectionRow);
      std::vector<YGNodeRef> cells;
      for (size_t i = 0; i < 25; ++i) {
        auto cell = YGNodeNew(), text = YGNodeNew();
        YGNodeStyleSetWidth(text, 154); YGNodeStyleSetHeight(text, 52);
        YGNodeInsertChild(cell, text, 0); YGNodeInsertChild(root, cell, i); cells.push_back(cell);
      }
      fcitx::mixedgrid::fiveColumns(root, cells);
      YGNodeCalculateLayout(root, YGUndefined, YGUndefined, YGDirectionLTR);
      const std::string keys = "1234567890abcdefghijklmno";
      for (size_t i = 0; i < 25; ++i) {
        const double x = 20 + YGNodeLayoutGetLeft(cells[i]), y = 66 + YGNodeLayoutGetTop(cells[i]);
        cairo_set_source_rgb(cr, i ? 0.17 : 0.14, i ? 0.20 : 0.40, i ? 0.26 : 0.83);
        cairo_rectangle(cr, x + 2, y + 2, 148, 46); cairo_fill(cr);
        const std::string text = std::string(1, keys[i]) + "  " + words[i];
        pango_layout_set_text(layout, text.c_str(), -1);
        cairo_set_source_rgb(cr, 0.96, 0.97, 1); cairo_move_to(cr, x + 12, y + 7); pango_cairo_show_layout(cr, layout);
      }
      check(cairo_surface_write_to_png(surface, argv[1]) == CAIRO_STATUS_SUCCESS, "cannot save preview");
      YGNodeFreeRecursive(root); pango_font_description_free(font); g_object_unref(layout); cairo_destroy(cr); cairo_surface_destroy(surface);
    }
    std::cout << "5-column geometry, partial pages and collapse: passed\n";
  } catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
}
