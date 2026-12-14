// SPDX-License-Identifier: LGPL-2.1-or-later
#include "mixedgridgeometry.h"
#include <cairo.h>
#include <pango/pangocairo.h>
#include <chewing.h>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
void check(bool value, const char *message) { if (!value) throw std::runtime_error(message); }
int main(int argc, char **argv) {
  try {
    for (size_t count : {0, 1, 4, 5, 6, 17, 25}) {
      std::vector<fcitx::mixedgrid::CellSize> cells;
      for (size_t i=0;i<count;++i) cells.push_back({45+static_cast<int>(i%4)*17,24+static_cast<int>(i%3)*3});
      const auto grid=fcitx::mixedgrid::fiveColumnGeometry(cells);
      check(grid.count==count,"candidate count lost");
      for(size_t i=0;i<count;++i) {
        check(grid.x(i)+cells[i].width<=grid.width(),"candidate clipped horizontally");
        check(grid.y(i)+cells[i].height<=grid.height(),"candidate clipped vertically");
        if(i%5) check(grid.x(i)>=grid.x(i-1)+cells[i-1].width,"columns overlap");
        if(i>=5) check(grid.y(i)>=grid.y(i-5)+cells[i-5].height,"rows overlap");
      }
      if(count>5) check(grid.x(5)==0 && grid.y(5)==grid.cellHeight,"sixth candidate must wrap");
      const auto empty=fcitx::mixedgrid::fiveColumnGeometry({});
      check(empty.width()==0 && empty.height()==0,"empty page retains old grid");
    }
    if(argc==3) {
      auto *ctx=chewing_new2(nullptr,argv[2],nullptr,nullptr);
      check(ctx,"cannot load dictionary");
      chewing_set_autoLearn(ctx,0); chewing_handle_Default(ctx,'u'); chewing_handle_Default(ctx,'3');
      chewing_handle_Home(ctx); chewing_cand_open(ctx); chewing_cand_list_last(ctx); chewing_cand_Enumerate(ctx);
      std::vector<std::string> words;
      while(chewing_cand_hasNext(ctx) && words.size()<25) {
        const auto *word=chewing_cand_String_static(ctx); if(word)words.emplace_back(word);
      }
      chewing_delete(ctx); check(words.size()==25,"need 25 real candidates");
      words[1]="u3";
      const std::string keys="1234567890abcdefghijklmno";
      auto *measure=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,1,1);
      auto *mc=cairo_create(measure); auto *layout=pango_cairo_create_layout(mc);
      auto *font=pango_font_description_from_string("Noto Sans CJK TC 15");
      pango_layout_set_font_description(layout,font);
      std::vector<fcitx::mixedgrid::CellSize> cells;
      for(size_t i=0;i<words.size();++i) {
        const auto text=std::string(1,keys[i])+"  "+words[i];
        pango_layout_set_text(layout,text.c_str(),-1); int w,h; pango_layout_get_pixel_size(layout,&w,&h);
        cells.push_back({w+24,h+20});
      }
      const auto grid=fcitx::mixedgrid::fiveColumnGeometry(cells);
      auto *surface=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,grid.width()+40,grid.height()+40);
      auto *cr=cairo_create(surface); cairo_set_source_rgb(cr,.1,.12,.16);cairo_paint(cr);
      for(size_t i=0;i<words.size();++i) {
        const int x=20+grid.x(i),y=20+grid.y(i);
        cairo_set_source_rgb(cr,i?.17:.14,i?.20:.40,i?.26:.83);
        cairo_rectangle(cr,x+2,y+2,grid.cellWidth-4,grid.cellHeight-4);cairo_fill(cr);
        const auto text=std::string(1,keys[i])+"  "+words[i];
        pango_layout_set_text(layout,text.c_str(),-1);cairo_set_source_rgb(cr,.96,.97,1);cairo_move_to(cr,x+12,y+10);pango_cairo_show_layout(cr,layout);
      }
      check(cairo_surface_write_to_png(surface,argv[1])==CAIRO_STATUS_SUCCESS,"cannot save preview");
      cairo_destroy(cr);cairo_surface_destroy(surface);pango_font_description_free(font);g_object_unref(layout);cairo_destroy(mc);cairo_surface_destroy(measure);
    }
    std::cout<<"5.1.7 geometry: real text, partial pages, no overlap, reset passed\n";
  } catch(const std::exception &e) { std::cerr<<e.what()<<'\n'; return 1; }
}
