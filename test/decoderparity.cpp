// SPDX-License-Identifier: LGPL-2.1-or-later
#include "mixeddecoder.h"
#include <filesystem>
#include <iostream>

static std::string hex(const std::string &text) {
  static const char digits[] = "0123456789abcdef";
  std::string result;
  for (unsigned char c : text) {
    result += digits[c >> 4];
    result += digits[c & 15];
  }
  return result;
}
int main(int argc, char **argv) {
  if (argc != 2)
    return 2;
  fcitx::EnglishLexicon lexicon;
  lexicon.reload(std::filesystem::path{});
  auto file = (std::filesystem::path(argv[1]) / "probe.dat").string();
  auto *probe = chewing_new2(nullptr, file.c_str(), nullptr, nullptr);
  if (!probe)
    return 3;
  fcitx::MixedDecoder decoder(probe, lexicon);
  std::string line;
  while (std::getline(std::cin, line)) {
    auto first = line.find('\t'), second = line.find('\t', first + 1);
    if (first == std::string::npos || second == std::string::npos)
      return 4;
    decoder.layout(line.substr(0, first) == "hsu");
    auto priorText = line.substr(first + 1, second - first - 1);
    auto prior = priorText == "english"   ? fcitx::DecodeLanguage::English
                 : priorText == "chinese" ? fcitx::DecodeLanguage::Chinese
                                          : fcitx::DecodeLanguage::Neutral;
    auto third = line.find('\t', second + 1);
    auto keys = line.substr(second + 1, third - second - 1);
    bool boundary = third != std::string::npos && line.substr(third + 1) == "boundary";
    auto results = decoder.decode(keys, prior, boundary);
    const auto &best = results.front();
    std::cout << hex(best.text()) << '\t';
    for (const auto &segment : best.segments)
      std::cout << static_cast<int>(segment.language) << ':'
                << hex(segment.keys) << ';';
    std::cout << '\n';
  }
}
