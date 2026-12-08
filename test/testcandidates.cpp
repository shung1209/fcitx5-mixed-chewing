// SPDX-License-Identifier: LGPL-2.1-or-later
#include "mixeddecoder.h"
#include <filesystem>
#include <iostream>
#include <set>

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  std::filesystem::create_directories(argv[1]);
  fcitx::EnglishLexicon lexicon;
  lexicon.reload(std::filesystem::path{});
  auto file = (std::filesystem::path(argv[1]) / "candidates.dat").string();
  auto *probe = chewing_new2(nullptr, file.c_str(), nullptr, nullptr);
  if (!probe) return 3;
  fcitx::MixedDecoder decoder(probe, lexicon);
  decoder.layout(true);
  for (auto prior : {fcitx::DecodeLanguage::Neutral, fcitx::DecodeLanguage::English,
                     fcitx::DecodeLanguage::Chinese}) {
    for (bool boundary : {false, true}) {
      auto choices = decoder.candidates("by", prior, boundary);
      if (choices.size() != 2 || choices.front().text() != "by" || choices.back().text() != "八") return 4;
      const auto &syllable = choices.back().segments.back();
      if (syllable.keys != "by " || syllable.language != fcitx::DecodeLanguage::Chinese) return 5;
    }
  }
  for (bool hsu : {true, false}) {
    decoder.layout(hsu);
    for (const std::string keys : {"my", "by", "bed", "is", "tea's", "desktop", "qzxvblorp", "ji32/32/3callsu3"}) {
      auto raw = decoder.decode(keys, fcitx::DecodeLanguage::Neutral);
      decoder.refineChinese(raw.front());
      auto choices = decoder.candidates(keys, fcitx::DecodeLanguage::Neutral);
      if (choices.front().text() != raw.front().text()) return 6;
      std::set<std::string> texts;
      for (const auto &choice : choices)
        if (!texts.insert(choice.text()).second) return 7;
      if (!texts.contains(keys)) return 8; // Raw text remains recoverable.
    }
  }
  std::cout << "Distinct candidates retain English by and Chinese 八 without changing ranking\n";
}
