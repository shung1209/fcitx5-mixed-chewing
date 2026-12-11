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
  for (bool hsu : {true, false}) {
    decoder.layout(hsu);
    const std::string keys = hsu ? "ef" : "u3";
    const auto before = decoder.candidates(keys, fcitx::DecodeLanguage::Neutral);
    const auto menu = decoder.selectionCandidates(before, keys.size(), keys.size());
    std::set<std::string> seen;
    for (const auto &choice : menu) if (!seen.insert(choice.text()).second) return 11;
    for (const auto *word : {"以", "已", "乙", "椅", "蟻"}) if (!seen.contains(word)) return 12;
    if (menu.front().text() != before.front().text() || !seen.contains(keys)) return 13;
    if (decoder.candidates(keys, fcitx::DecodeLanguage::Neutral).front().text() != before.front().text()) return 14;
  }
  // A physical space must complete the entire first-tone syllable, even
  // if a standard-layout numeric initial was split in the live preview.
  for (bool hsu : {true, false}) {
    decoder.layout(hsu);
    for (const std::string keys : (hsu ? std::vector<std::string>{"en", "jxa", "gk", "cl", "ce", "gw", "vg"}
                                        : std::vector<std::string>{"5jo", "wu0", "e;", "g/", "vu", "el", "tk"})) {
      for (bool boundary : {false, true}) {
        auto completed = decoder.completeFirstTone(keys, fcitx::DecodeLanguage::Neutral, boundary);
        if (completed.size() != 1 || completed.front().text() != decoder.firstToneText(keys) ||
            completed.front().segments.back().keys != keys + " ") return 15;
        const auto prefix = hsu ? "xhf" : "ji3";
        completed = decoder.completeFirstTone(prefix + keys, fcitx::DecodeLanguage::Neutral, boundary);
        if (completed.size() != 1 || fcitx::utf8::lengthValidated(completed.front().text()) != 2 ||
            completed.front().segments.back().keys != keys + " ") return 16;
      }
    }
    for (const std::string keys : {"my", "by", "up", "hello", "desktop", "qzxvblorp", "sensor_19", "G4", "5G", "18"}) {
      if (!decoder.completeFirstTone(keys, fcitx::DecodeLanguage::English, true).empty()) return 17;
    }
  }
  decoder.layout(false);
  for (const auto &[keys, expected] : std::vector<std::pair<std::string, std::string>>{
      {"j5/", "中"}, {"uw/", "聽"}, {"wu/", "聽"}}) {
    for (auto prior : {fcitx::DecodeLanguage::Neutral, fcitx::DecodeLanguage::English, fcitx::DecodeLanguage::Chinese}) {
      const auto completed = decoder.completeFirstTone(keys, prior, true);
      if (completed.size() != 1 || completed[0].text() != expected || completed[0].segments.back().keys != keys + " ") return 18;
    }
  }
  for (const std::string keys : {"ux4", "j/23"})
    if (fcitx::utf8::lengthValidated(decoder.decode(keys, fcitx::DecodeLanguage::Neutral)[0].text()) != 1) return 19;
  for (const std::string name : {"Stephen", "Srujan", "Stephen;", "Srujan."})
    if (!decoder.completeFirstTone(name, fcitx::DecodeLanguage::English, true).empty()) return 20;
  // Digit-only standard syllables follow the language of the actual prefix,
  // including a first-tone lock decoded as a separate tail by the editor.
  for (const std::string keys : {"284", "m3cp3284"}) {
    auto choices = decoder.decode(keys, fcitx::DecodeLanguage::Chinese, true);
    decoder.refineChinese(choices.front());
    if (choices.front().text().find("284") != std::string::npos) {
      std::cerr << "Chinese numeric syllable: " << keys << " -> " << choices.front().text(); return 21;
    }
  }
  if (decoder.decode("284", fcitx::DecodeLanguage::English, true).front().text() != "284") return 22;
  for (const std::string literal : {"2024", "2026", "284kg", "204g", "v284", "A284",
                                    "3.14", "28.4", "28%", "2026-12-11", "12:34"}) {
    for (auto prior : {fcitx::DecodeLanguage::Neutral, fcitx::DecodeLanguage::English, fcitx::DecodeLanguage::Chinese})
      for (bool boundary : {false, true}) {
        const auto output = decoder.decode(literal, prior, boundary).front().text();
        if (output != literal) { std::cerr << "Literal split: " << literal << " -> " << output; return 23; }
      }
  }
  if (decoder.decode("204su3", fcitx::DecodeLanguage::Chinese, true).front().text().find("204") != std::string::npos) return 24;
  for (const std::string number : {"2024", "2027", "48MP", "284kg"}) {
    auto result = decoder.decode(number + "su3", fcitx::DecodeLanguage::Chinese, true).front();
    decoder.refineChinese(result);
    if (result.text() != number + "你") { std::cerr << "Unit absorbed Chinese initial: " << result.text(); return 25; }
  }
  for (bool hsu : {true, false}) {
    decoder.layout(hsu);
    const std::string weak = hsu ? "ck" : "gp";
    const std::string common = hsu ? "by" : "up";
    decoder.clearSentenceContext();
    if (decoder.preferFirstTone(weak, fcitx::DecodeLanguage::English, true)) return 26;
    decoder.observeCommit("今天準備開會 meeting ");
    if (!decoder.preferFirstTone(weak, fcitx::DecodeLanguage::English, true)) return 27;
    if (decoder.preferFirstTone(common, fcitx::DecodeLanguage::English, true)) return 28;
    decoder.observeCommit("review the report ");
    if (decoder.preferFirstTone(weak, fcitx::DecodeLanguage::English, true)) return 29;
    decoder.observeCommit("，");
    if (!decoder.preferFirstTone(common, fcitx::DecodeLanguage::English, true)) return 30;
    for (const std::string word : {"Stephen", "Srujan", "2024", "284kg", "v284", "A284"})
      if (decoder.preferFirstTone(word, fcitx::DecodeLanguage::English, true)) return 31;
    decoder.clearSentenceContext();
    if (decoder.preferFirstTone(weak, fcitx::DecodeLanguage::English, true)) return 32;
    decoder.observeCommit("今天準備開會 meeting\n");
    if (decoder.preferFirstTone(weak, fcitx::DecodeLanguage::English, true)) return 33;
  }
  decoder.clearSentenceContext();
  for (bool hsu : {true, false}) {
    decoder.layout(hsu);
    for (const std::string word : {"a", "i", "am", "an", "is", "in"})
      if (!decoder.preferLiteralPreview(word)) {
        std::cerr << "English preview rewritten: " << hsu << " " << word; return 34;
      }
    if (decoder.chineseContinuationPreview(hsu ? "en" : "a8").empty()) return 35;
  }
  decoder.layout(false);
  for (const std::string initial : {"1", "q", "a", "z", "2", "w", "s", "x", "e", "d", "c", "r", "f", "v"})
    if (!decoder.firstToneText(initial).empty()) return 36;
  for (const std::string syllable : {"g", "n", "h"})
    if (decoder.firstToneText(syllable).empty()) return 37;
  decoder.layout(false);
  for (size_t id = 0; id < 6000; ++id) {
    size_t value = id; std::string sequence;
    for (int position = 0; position < 7; ++position) {
      sequence += std::array<std::string, 4>{"ji3", "su3", "vu4", "hk4"}[value % 4]; value /= 4;
    }
    if (!decoder.chineseSequence(sequence)) return 38;
    if (decoder.cachedProbeEntries() > 4096) {
      std::cerr << "Probe cache exceeded its bound: " << decoder.cachedProbeEntries(); return 39;
    }
  }
  decoder.layout(true);
  if (decoder.cachedProbeEntries() || decoder.cachedPhraseEntries()) return 40;
  decoder.layout(true);
  if (decoder.firstToneText("m") != "安") return 41;
  for (auto prior : {fcitx::DecodeLanguage::Neutral, fcitx::DecodeLanguage::Chinese}) {
    const auto complete = decoder.completeFirstTone("m", prior, true);
    if (complete.size() != 1 || complete[0].text() != "安" || complete[0].segments.back().keys != "m ") return 42;
  }
  if (!decoder.completeFirstTone("m", fcitx::DecodeLanguage::English, true).empty()) return 43;
  // Exhaust all one-to-three-key inputs. The oracle accepts only sequences
  // that grow one pending syllable without ignored/replaced keys, then asks
  // native libchewing for an actual one-character Han candidate on Space.
  const auto oracleFile = (std::filesystem::path(argv[1]) / "space-oracle.dat").string();
  auto *oracle = chewing_new2(nullptr, oracleFile.c_str(), nullptr, nullptr);
  if (!oracle) return 44;
  size_t sequences = 0, validSyllables = 0;
  for (bool hsu : {true, false}) {
    decoder.layout(hsu);
    chewing_set_KBType(oracle, chewing_KBStr2Num(hsu ? "KB_HSU" : "KB_DEFAULT"));
    const std::string alphabet = hsu ? "abcdefghijklmnopqrstuvwxyz" : "1qaz2wsxedcrfv5tgbyhnujm8ik,9ol.0p;/-";
    auto audit = [&](const std::string &keys) {
      ++sequences;
      chewing_Reset(oracle);
      size_t previous = 0;
      for (char key : keys) {
        chewing_handle_Default(oracle, key);
        const auto *pending = chewing_bopomofo_String_static(oracle);
        const auto length = pending ? std::string(pending).size() : 0;
        if (chewing_keystroke_CheckIgnore(oracle) || chewing_commit_Check(oracle) ||
            chewing_buffer_Len(oracle) || length <= previous) return;
        previous = length;
      }
      chewing_handle_Space(oracle);
      if (chewing_keystroke_CheckIgnore(oracle) || chewing_commit_Check(oracle) ||
          chewing_buffer_Len(oracle) != 1 || chewing_bopomofo_Check(oracle)) return;
      bool han = false;
      const auto *raw = chewing_buffer_String_static(oracle);
      const std::string text = raw ? raw : "";
      if (fcitx::utf8::lengthValidated(text) == 1) han = fcitx::MixedDecoder::isHan(fcitx::utf8::getChar(text.begin(), text.end()));
      if (!han) {
        auto *phones = chewing_get_phoneSeq(oracle);
        char reading[64] = {};
        if (phones) chewing_phone_to_bopomofo(phones[0], reading, sizeof(reading));
        chewing_free(phones);
        const std::string sound = reading;
        if (fcitx::utf8::lengthValidated(sound) == 1) {
          const auto initial = fcitx::utf8::getChar(sound.begin(), sound.end());
          if (initial >= 0x3105 && initial <= 0x3112) return;
        }
        chewing_handle_Home(oracle); chewing_handle_Down(oracle);
        for (int category = 0; category < 128 && !han; ++category) {
          chewing_cand_Enumerate(oracle);
          while (chewing_cand_hasNext(oracle)) {
            const auto *value = chewing_cand_String_static(oracle);
            const std::string word = value ? value : "";
            if (fcitx::utf8::lengthValidated(word) == 1 && fcitx::MixedDecoder::isHan(fcitx::utf8::getChar(word.begin(), word.end()))) { han = true; break; }
          }
          if (han || !chewing_cand_list_has_next(oracle)) break;
          chewing_cand_list_next(oracle);
        }
        chewing_cand_close(oracle);
      }
      const auto result = decoder.firstToneText(keys);
      if (han != !result.empty()) {
        std::cerr << "Space syllable mismatch layout=" << hsu << " keys=" << keys << " native=" << text << " decoded=" << result << std::endl;
        std::exit(45);
      }
      if (!han) return;
      ++validSyllables;
      // Explicit Chinese candidates remain available even for English ties.
      const auto choices = decoder.candidates(keys, fcitx::DecodeLanguage::Chinese, true);
      bool found = false;
      for (const auto &choice : choices) if (choice.text() == result) found = true;
      if (!found) { std::cerr << "Missing Space candidate: " << keys; std::exit(46); }
    };
    for (char a : alphabet) {
      audit(std::string{a});
      for (char b : alphabet) {
        audit(std::string{a,b});
        for (char c : alphabet) audit(std::string{a,b,c});
      }
    }
  }
  chewing_delete(oracle);
  std::cout << "Space audit: " << sequences << " inputs, " << validSyllables << " native Han syllables preserved\n";
  std::vector<std::string> keysToCheck = {"te", "my", "by", "is", "to", "in", "am", "an", "at", "as", "be", "he", "we", "go", "no", "of", "on", "or", "so", "up", "us", "me", "it", "if", "do", "hi", "ok", "bed", "the", "and", "for", "are", "you", "not", "but"};
  for (char a = 'a'; a <= 'z'; ++a) {
    keysToCheck.push_back(std::string(1, a));
    for (char b = 'a'; b <= 'z'; ++b) keysToCheck.push_back(std::string{a, b});
  }
  size_t checked = 0;
  for (bool hsu : {true, false}) {
    decoder.layout(hsu);
    for (const auto &keys : keysToCheck)
      for (auto prior : {fcitx::DecodeLanguage::Neutral, fcitx::DecodeLanguage::English,
                         fcitx::DecodeLanguage::Chinese})
        for (bool boundary : {false, true}) {
          auto choices = decoder.candidates(keys, prior, boundary);
          std::set<std::string> seen;
          for (const auto &choice : choices)
            if (!seen.insert(choice.text()).second) { std::cerr << "Duplicate: " << keys; return 9; }
          const auto firstTone = decoder.firstToneText(keys);
          if (!firstTone.empty() && !seen.contains(firstTone)) {
            std::cerr << "Missing Chinese: " << keys << " -> " << firstTone; return 10;
          }
          ++checked;
        }
  }
  std::cout << "Distinct text and valid Chinese alternatives: " << checked << " layout/context cases\n";
}
