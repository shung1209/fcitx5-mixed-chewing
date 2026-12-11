// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include "englishlexicon.h"
#include "sentencecontext.h"
#include <algorithm>
#include <array>
#include <chewing.h>
#include <fcitx-utils/utf8.h>
#include <cmath>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace fcitx {
enum class DecodeLanguage {
  Neutral,
  English,
  Chinese,
  Pending,
  Separator,
  Raw
};
struct DecodeSegment {
  std::string keys, text;
  DecodeLanguage language;
};
struct DecodeAnalysis {
  double score = 0;
  std::vector<DecodeSegment> segments;
  std::string text() const {
    std::string result;
    for (const auto &segment : segments)
      result += segment.text;
    return result;
  }
};

// Native port of tools/mixed_decoder_prototype.py. No subprocess or Python in
// the key path. The probe owns a separate dictionary and never commits/learns.
class MixedDecoder {
public:
  MixedDecoder(ChewingContext *probe, const EnglishLexicon &lexicon)
      : probe_(probe, chewing_delete), lexicon_(lexicon) {
    std::istringstream common{std::string(dailyEnglishWords)};
    std::string word;
    while (common >> word)
      common_.insert(word);
  }
  void layout(bool hsu) {
    if (!initialized_ || hsu_ != hsu) {
      hsu_ = hsu;
      initialized_ = true;
      cache_.clear();
      phraseCache_.clear();
      chewing_set_KBType(probe_.get(),
                         chewing_KBStr2Num(hsu ? "KB_HSU" : "KB_DEFAULT"));
    }
  }
  void personalPhrases(const std::vector<PersonalTerm> &allTerms, bool enabled) {
    std::vector<PersonalTerm> terms;
    for (const auto &t : allTerms) if (t.kind == 'C' || t.kind == 'D') terms.push_back(t);
    if (personalTerms_ == terms && personalEnabled_ == enabled) return;
    for (const auto &t : personalTerms_) if (t.kind != 'E')
      chewing_userphrase_remove(probe_.get(), t.text.c_str(), t.reading.c_str());
    for (const auto &t : terms) if (t.kind != 'E') {
      if (enabled && t.kind == 'C') chewing_userphrase_add(probe_.get(),t.text.c_str(),t.reading.c_str());
      else chewing_userphrase_remove(probe_.get(),t.text.c_str(),t.reading.c_str());
    }
    personalTerms_ = terms; personalEnabled_ = enabled;
    cache_.clear(); phraseCache_.clear();
  }
  static bool isHan(char32_t c) {
    return (c >= 0x3400 && c <= 0x4dbf) || (c >= 0x4e00 && c <= 0x9fff) ||
           (c >= 0xf900 && c <= 0xfaff) || (c >= 0x20000 && c <= 0x323af);
  }
  // Native chewing may return a literal initial while its stored syllable is already
  // a valid final (m -> ㄢ). Select a native Han alternative, never invent it.
  static bool repairNativeFallback(ChewingContext *ctx, size_t index) {
    auto *raw = chewing_buffer_String(ctx);
    const std::string buffer = raw ? raw : ""; chewing_free(raw);
    if (index >= utf8::lengthValidated(buffer)) return false;
    const auto at = buffer.begin() + utf8::ncharByteLength(buffer.begin(), index);
    const auto c = utf8::getChar(at, buffer.end());
    if (c < 0x3105 || c > 0x312f) return false;
    // Some native candidate lists also contain shorthand for bare initials.
    // Those are not completed syllables; inspect the stored reading first.
    if (index >= static_cast<size_t>(chewing_get_phoneSeqLen(ctx))) return false;
    auto *phones = chewing_get_phoneSeq(ctx);
    char reading[64] = {};
    const auto converted = phones ? chewing_phone_to_bopomofo(phones[index], reading, sizeof(reading)) : -1;
    chewing_free(phones);
    const std::string sound = reading;
    if (converted < 0 || sound.empty()) return false;
    if (utf8::lengthValidated(sound) == 1) {
      const auto initial = utf8::getChar(sound.begin(), sound.end());
      if (initial >= 0x3105 && initial <= 0x3112) return false;
    }
    const int cursor = chewing_cursor_Current(ctx);
    const int rearward = chewing_get_phraseChoiceRearward(ctx);
    const int shift = chewing_get_autoShiftCur(ctx);
    auto move = [&](int position) {
      for (int n = 0; n < 256 && chewing_cursor_Current(ctx) != position; ++n) {
        if (chewing_cursor_Current(ctx) > position) chewing_handle_Left(ctx); else chewing_handle_Right(ctx);
      }
    };
    move(static_cast<int>(index));
    chewing_set_phraseChoiceRearward(ctx, 0); chewing_set_autoShiftCur(ctx, 0);
    chewing_handle_Down(ctx);
    bool selected = false;
    for (int category = 0; category < 128 && !selected; ++category) {
      chewing_cand_Enumerate(ctx);
      for (int i = 0; chewing_cand_hasNext(ctx); ++i) {
        const auto *word = chewing_cand_String_static(ctx);
        const std::string text = word ? word : "";
        if (utf8::lengthValidated(text) == 1 && isHan(utf8::getChar(text.begin(), text.end()))) {
          selected = chewing_cand_choose_by_index(ctx, i) == 0; break;
        }
      }
      if (selected || !chewing_cand_list_has_next(ctx)) break;
      chewing_cand_list_next(ctx);
    }
    chewing_cand_close(ctx); chewing_set_phraseChoiceRearward(ctx, rearward);
    chewing_set_autoShiftCur(ctx, shift); move(cursor);
    return selected;
  }
  void refineChinese(DecodeAnalysis &analysis) {
    for (size_t start = 0; start < analysis.segments.size();) {
      if (analysis.segments[start].language != DecodeLanguage::Chinese) { ++start; continue; }
      size_t end = start;
      std::string key;
      while (end < analysis.segments.size() && analysis.segments[end].language == DecodeLanguage::Chinese)
        key += analysis.segments[end++].keys;
      if (end - start < 2) { start = end; continue; }
      std::string text;
      auto cached = phraseCache_.find(key);
      if (cached != phraseCache_.end()) text = cached->second;
      else {
        auto *ctx = probe_.get();
        const size_t window = std::clamp(chewing_get_maxChiSymbolLen(ctx), 1, 128);
        bool valid = true;
        for (size_t chunk = start; chunk < end && valid; chunk += window) {
          chewing_Reset(ctx);
          for (size_t i = chunk; i < std::min(end, chunk + window) && valid; ++i) {
            for (unsigned char c : analysis.segments[i].keys) {
              if (c == ' ') {
                chewing_handle_Space(ctx);
                if (chewing_buffer_Len(ctx) && !chewing_commit_Check(ctx))
                  repairNativeFallback(ctx, chewing_buffer_Len(ctx) - 1);
              } else chewing_handle_Default(ctx, c);
              if (chewing_keystroke_CheckIgnore(ctx) || chewing_commit_Check(ctx)) { valid = false; break; }
            }
          }
          if (valid && !chewing_bopomofo_Check(ctx)) text += nativeString(true);
          else valid = false;
        }
        if (!valid) text.clear();
        if (phraseCache_.size() >= 512) phraseCache_.clear();
        phraseCache_[key] = text;
      }
      // Never change segment boundaries or lose keys while improving glyphs.
      if (utf8::lengthValidated(text) == end - start) {
        size_t offset = 0;
        for (size_t i = start; i < end; ++i) {
          auto bytes = utf8::ncharByteLength(text.begin() + offset, 1);
          analysis.segments[i].text = text.substr(offset, bytes);
          offset += bytes;
        }
      }
      start = end;
    }
  }
  // Classify actual committed text, not the key spelling or candidate tag.
  // Numbers, punctuation and emoji do not replace the last script evidence.
  static DecodeLanguage committedLanguage(std::string_view text,
                                          DecodeLanguage previous = DecodeLanguage::Neutral) {
    if (utf8::lengthValidated(text) == utf8::INVALID_LENGTH) return DecodeLanguage::Neutral;
    auto language = previous;
    for (auto it = text.begin(); it != text.end();) {
      const auto c = utf8::getChar(it, text.end());
      it += utf8::ncharByteLength(it, 1);
      if (c == '\n' || c == '\r') language = DecodeLanguage::Neutral;
      else if ((c >= 0x3400 && c <= 0x4dbf) || (c >= 0x4e00 && c <= 0x9fff) ||
               (c >= 0xf900 && c <= 0xfaff) || (c >= 0x20000 && c <= 0x323af) ||
               (c >= 0x3105 && c <= 0x312f) || (c >= 0x31a0 && c <= 0x31bf))
        language = DecodeLanguage::Chinese;
      else if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
               (c >= 0xff21 && c <= 0xff3a) || (c >= 0xff41 && c <= 0xff5a) ||
               (c >= 0xc0 && c <= 0x24f && c != 0xd7 && c != 0xf7))
        language = DecodeLanguage::English;
    }
    return language;
  }
  // Content-free counters for long-session health/regression checks.
  size_t cachedProbeEntries() const { return cache_.size(); }
  size_t cachedPhraseEntries() const { return phraseCache_.size(); }
  void observeCommit(std::string_view text) { sentenceContext_.observe(text); }
  void clearSentenceContext() { sentenceContext_.clear(); }
  static bool protectedShortEnglish(std::string_view keys) {
    static const std::set<std::string_view> words = {
        "a", "i", "am", "an", "as", "at", "be", "by", "do", "go", "he",
        "hi", "if", "in", "is", "it", "me", "my", "no", "of", "oh", "on",
        "or", "ox", "so", "to", "up", "us", "we", "ok", "id", "tv", "uk", "un", "ad"};
    return words.contains(keys);
  }
  bool recoverChinese(const std::string &keys) {
    if (!sentenceContext_.recoverable() || keys.empty() || keys.size() > 3 ||
        !std::all_of(keys.begin(), keys.end(), [](char c) { return c >= 'a' && c <= 'z'; }) ||
        inspect(keys + " ", true).empty()) return false;
    if (sentenceContext_.afterChineseComma()) return true;
    return !common_.contains(keys) && !protectedShortEnglish(keys);
  }
  std::string completedChineseKeys(const std::string &keys) {
    if (!inspect(keys, true).empty()) return keys;
    if (!inspect(keys + " ", true).empty()) return keys + " ";
    return {};
  }
  // Display policy only: never use this to decide whether phonetic keys
  // can continue, open Chinese candidates, or move the editing caret.
  static bool preferLiteralPreview(std::string_view keys) { return protectedShortEnglish(keys); }
  std::string chineseContinuationPreview(const std::string &keys) {
    if (keys.empty() || common_.contains(keys)) return {};
    return inspect(keys, false);
  }
  std::string firstToneText(const std::string &keys) {
    auto completed = completedChineseKeys(keys);
    return completed.empty() ? std::string{} : inspect(completed, true);
  }
  bool preferFirstTone(const std::string &keys, DecodeLanguage prior,
                       bool explicitWordBoundary = false) {
    // The English article is useful in either layout. Hsu also maps a to
    // syllabic ㄘ; that Chinese reading remains in explicit candidates.
    if (keys == "a" || keys.empty() || inspect(keys + " ", true).empty()) return false;
    if (((hsu_ && keys == "m") || (!hsu_ && keys == "o")) && prior == DecodeLanguage::English && explicitWordBoundary && !recoverChinese(keys)) return false;
    // Repairing native ㄢ must not turn a standalone numeric 0/9 into 安/挨.
    if (!hsu_ && (keys == "0" || keys == "9") && prior != DecodeLanguage::Chinese && !recoverChinese(keys)) return false;
    if (recoverChinese(keys)) return true;
    // The same physical keys may be a listed word or a Chinese syllable.
    // Only uninterrupted Chinese composition favors the latter on a tie.
    if (!listedEnglishWord(keys)) return true;
    if (prior == DecodeLanguage::Chinese && !explicitWordBoundary) return true;
    // Daily vocabulary excludes one/two-letter function words, so protect
    // those separately. Dictionary-only short forms are weak evidence.
    const bool lowercase = std::all_of(keys.begin(), keys.end(), [](char c) {
      return c >= 'a' && c <= 'z';
    });
    const bool weakShortForm = lowercase && keys.size() <= 3 &&
        !common_.contains(keys) && !protectedShortEnglish(keys);
    return weakShortForm && prior != DecodeLanguage::English;
  }
  // Complete the physical space at the end of a composition. Keep this
  // decision in the shared core: platform adapters must not rerank Chinese.
  std::vector<DecodeAnalysis> completeFirstTone(const std::string &keys,
                                               DecodeLanguage prior,
                                               bool explicitWordBoundary) {
    if (keys.empty() || keys.size() >= 128 || keys.back() == ' ') return {};
    auto choices = decode(keys, prior, explicitWordBoundary);
    auto chosen = choices.front();
    auto &parts = chosen.segments;
    if (parts.empty()) return {};
    size_t start = parts.size() - 1;
    std::string syllable;
    if (!hsu_) {
      // A valid standard syllable can span a Latin/digit fragment and a
      // punctuation final (wu/ = 聽). Recover whole segment boundaries;
      // never take letters out of an intact English word or name.
      bool found = false;
      std::string joined;
      for (size_t begin = parts.size(); begin > 0;) {
        --begin;
        const auto &part = parts[begin];
        if (part.keys != part.text || joined.size() + part.keys.size() > 3) break;
        const bool literal = part.language == DecodeLanguage::English ||
            part.language == DecodeLanguage::Pending || part.language == DecodeLanguage::Raw;
        const bool phoneticFinal = part.language == DecodeLanguage::Separator &&
            part.keys.size() == 1 && std::string_view(",.;/-").find(part.keys[0]) != std::string_view::npos;
        if (!literal && !phoneticFinal) break;
        joined = part.keys + joined;
        if (std::any_of(joined.begin(), joined.end(), [](char c) { return alpha(c) || digit(c); }) &&
            !inspect(joined + " ", true).empty()) {
          syllable = joined;
          start = begin;
          found = true;
        }
      }
      if (!found) return {};
    } else {
      const auto &tail = parts.back();
      if (tail.keys != tail.text || (tail.language != DecodeLanguage::English &&
          tail.language != DecodeLanguage::Pending && tail.language != DecodeLanguage::Raw)) return {};
      syllable = tail.keys;
    }
    auto context = prior;
    if (start) context = parts[start - 1].language;
    if (context == DecodeLanguage::English && numberLiteral(syllable)) return {};
    if (!preferFirstTone(syllable, context, start == 0 && explicitWordBoundary)) return {};
    const auto text = inspect(syllable + " ", true);
    parts.resize(start);
    parts.push_back({syllable + " ", text, DecodeLanguage::Chinese});
    refineChinese(chosen);
    return {std::move(chosen)};
  }
  bool chineseSequence(std::string_view keys) {
    if (keys.empty() || keys.size() > 32) return false;
    const std::string cacheKey = "S" + std::string(keys);
    if (auto it = cache_.find(cacheKey); it != cache_.end()) return !it->second.empty();
    std::vector<bool> reached(keys.size() + 1); reached[0] = true;
    for (size_t start = 0; start < keys.size(); ++start) if (reached[start])
      for (size_t end = start + 1; end <= std::min(keys.size(), start + 5); ++end)
        if (!inspect(std::string(keys.substr(start, end-start)), true).empty()) reached[end] = true;
    const bool valid = reached.back();
    if (cache_.size() >= 4096) cache_.clear();
    cache_[cacheKey] = valid ? "1" : "";
    return valid;
  }
  bool continuesPhonetic(const std::string &keys, char key) {
    return !inspect(keys + key, false).empty() || !inspect(keys + key, true).empty();
  }
  bool numberLiteral(std::string_view raw) const {
    size_t i = 0;
    if (i < raw.size() && (raw[i] == '+' || raw[i] == '-')) ++i;
    const auto first = i;
    while (i < raw.size() && digit(raw[i])) ++i;
    if (i == first) return false;
    while (i + 1 < raw.size() && std::string_view(".,:/-").find(raw[i]) != std::string_view::npos && digit(raw[i + 1])) {
      ++i; while (i < raw.size() && digit(raw[i])) ++i;
    }
    if (i < raw.size() && raw[i] == '%') ++i;
    if (i == raw.size()) return true;
    const std::string suffix(raw.substr(i));
    static const std::set<std::string> units = {"p", "K", "G", "m", "km", "cm", "mm", "kg", "g", "L", "ml", "s", "ms", "h", "Hz", "V", "A", "W", "Wh", "kW", "kWh", "MW", "MWh", "kV", "mA", "GB", "MB", "TB"};
    const bool uppercaseUnit = suffix.size() <= 4 && std::all_of(suffix.begin(), suffix.end(),
        [](char c) { return c >= 'A' && c <= 'Z'; });
    return uppercaseUnit || units.contains(suffix) || (suffix.size() >= 3 && lexicon_.isListedWord(suffix));
  }
  static bool explicitNumericLiteral(std::string_view raw) {
    const auto unit = raw.find_first_not_of("0123456789");
    if (unit == std::string_view::npos) return !raw.empty();
    if (unit == 0) return false;
    const std::string suffix(raw.substr(unit));
    static const std::set<std::string> units = {"p", "K", "G", "m", "km", "cm", "mm", "kg", "g", "L", "ml", "s", "ms", "h", "Hz", "V", "A", "W", "Wh", "kW", "kWh", "MW", "MWh", "kV", "mA", "GB", "MB", "TB"};
    return units.contains(suffix) || (suffix.size() <= 4 &&
        std::all_of(suffix.begin(), suffix.end(), [](char c) { return c >= 'A' && c <= 'Z'; }));
  }
  bool structuredIdentifier(std::string_view raw) {
    if (raw.empty() || !alpha(raw.front()) || !std::any_of(raw.begin(), raw.end(), digit)) return false;
    auto separator = raw.find_first_of("_.");
    if (separator == std::string_view::npos || separator == 0 || separator + 1 == raw.size()) return false;
    const auto final = raw.substr(raw.find_last_of("_.") + 1);
    if (!std::all_of(final.begin(), final.end(), digit)) return false;
    // A phonetic prefix and the start of an adjacent decimal can together
    // resemble a version (e.g. u.3 followed by 16.25). A real underscore
    // remains strong identifier syntax; an uppercase prefix is not Zhuyin.
    if (!hsu_ && raw.find('_') == std::string_view::npos) {
      for (size_t length = 2; length <= std::min<size_t>(4, raw.size()); ++length)
        if (!inspect(std::string(raw.substr(0, length)), true).empty()) return false;
    }
    const auto base = raw.substr(0, separator);
    if (!lexicon_.isListedWord(std::string(base))) {
      const auto firstDigit = base.find_first_of("0123456789");
      if (firstDigit == std::string_view::npos || firstDigit == 0) return false;
      const auto prefix = base.substr(0, firstDigit);
      std::string lowerPrefix(prefix);
      std::transform(lowerPrefix.begin(), lowerPrefix.end(), lowerPrefix.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? c + 'a' - 'A' : c; });
      if (prefix != "v" && prefix != "V" && !common_.contains(lowerPrefix) &&
          (chineseSequence(prefix) || chineseSequence(std::string(prefix) + base[firstDigit]))) return false;
      if (!std::all_of(prefix.begin(), prefix.end(), alpha) ||
          !std::all_of(base.begin()+firstDigit, base.end(), digit) ||
          (!lexicon_.isListedWord(std::string(prefix)) && (prefix.size() > 3 || chineseSequence(prefix)))) return false;
    }
    for (size_t i = 0; i < raw.size(); ++i) {
      if (alpha(raw[i]) || digit(raw[i])) continue;
      if ((raw[i] != '_' && raw[i] != '.') || i == 0 || i + 1 == raw.size() ||
          !(alpha(raw[i-1]) || digit(raw[i-1])) || !(alpha(raw[i+1]) || digit(raw[i+1]))) return false;
    }
    return true;
  }
  static bool alpha(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
  }
  static bool digit(char c) { return c >= '0' && c <= '9'; }
  static bool closingQuote(std::string_view keys, size_t i) {
    return i < keys.size() && keys[i] == '\'' && i > 0 &&
        (alpha(keys[i - 1]) || digit(keys[i - 1])) &&
        (i + 1 == keys.size() || (!alpha(keys[i + 1]) && !digit(keys[i + 1])));
  }
  static bool shape(std::string_view keys) {
    unsigned seen = 0;
    if (keys.empty())
      return false;
    for (char c : keys) {
      int category = -1;
      if (std::string_view("1qaz2wsxedcrfv5tgbyhn").find(c) !=
          std::string_view::npos)
        category = 0;
      else if (std::string_view("ujm").find(c) != std::string_view::npos)
        category = 1;
      else if (std::string_view("8ik,9ol.0p;/-").find(c) !=
               std::string_view::npos)
        category = 2;
      // Native standard Zhuyin accepts different key orders, provided no
      // phoneme slot is overwritten. Repeated slots remain invalid evidence.
      if (category < 0 || (seen & (1u << category))) return false;
      seen |= 1u << category;
    }
    return true;
  }
  std::vector<DecodeAnalysis> decode(const std::string &keys,
                                     DecodeLanguage prior,
                                     bool explicitWordBoundary = false) {
    if (recoverChinese(keys)) prior = DecodeLanguage::Chinese;
    if (keys.size() > 128)
      return {{-1000, {{keys, keys, DecodeLanguage::Raw}}}};
    using Bucket = std::vector<DecodeAnalysis>;
    std::vector<std::array<Bucket, 6>> states(keys.size() + 1);
    states[0][0].push_back({});
    auto push = [&](size_t end, DecodeAnalysis analysis) {
      auto &bucket =
          states[end][static_cast<size_t>(analysis.segments.back().language)];
      bucket.push_back(std::move(analysis));
      std::stable_sort(
          bucket.begin(), bucket.end(),
          [](const auto &a, const auto &b) { return a.score > b.score; });
      if (bucket.size() > 6)
        bucket.resize(6);
    };
    struct Edge {
      size_t end;
      DecodeSegment segment;
      double score;
      double englishCompletionBonus = 0;
    };
    // A validated standard tone can distinguish a second syllable from a
    // metric unit attached to a number (204g versus 204g4).
    std::vector<size_t> syllableEnds(hsu_ ? 0 : keys.size());
    if (!hsu_) {
      for (size_t start = 0; start < keys.size(); ++start) {
        const auto tone = keys.find_first_of(" 3467", start);
        if (tone != std::string::npos && tone - start <= 3 &&
            !inspect(keys.substr(start, tone - start + 1), true).empty())
          syllableEnds[start] = tone + 1;
      }
    }
    for (size_t start = 0; start < keys.size(); ++start) {
      std::vector<Edge> edges;
      const size_t syllableEnd = hsu_ ? start : syllableEnds[start];
      // For a digit-only syllable followed by a letter-led, toned syllable,
      // the number and its possible unit (204 or 204s in 204su3) both
      // compete with the pair. An actual unit such as 204g has no next tone.
      size_t nextSyllableEnd = syllableEnd;
      if (!hsu_ && syllableEnd > start && syllableEnd < keys.size() &&
          alpha(keys[syllableEnd]) && syllableEnds[syllableEnd] > syllableEnd &&
          digit(keys[syllableEnds[syllableEnd] - 1]) &&
          std::all_of(keys.begin() + start, keys.begin() + syllableEnd, digit))
        nextSyllableEnd = syllableEnds[syllableEnd];
      if (keys[start] == ' ')
        edges.push_back({start + 1, {" ", " ", DecodeLanguage::Separator}, 0});
      for (size_t end = start + 1; end <= std::min(keys.size(), start + 64);
           ++end) {
        auto raw = keys.substr(start, end - start);
        bool latin = lexicon_.isPersonalWord(raw) || (alpha(raw.front()) &&
                     std::all_of(raw.begin(), raw.end(), [](char c) {
                       return alpha(c) || digit(c) || c == '\'';
                     }));
        if (latin) {
          auto lower = raw;
          for (auto &c : lower)
            if (c >= 'A' && c <= 'Z')
              c += 'a' - 'A';
          const bool boundary = end == keys.size() ||
              (!alpha(keys[end]) && !digit(keys[end]) &&
               (keys[end] != '\'' || closingQuote(keys, end)));
          const bool listed = listedEnglishWord(raw);
          bool known = listed;
          if (!boundary && raw.size() <= 3 && !common_.contains(lower))
            known = false;
          auto firstDigit = raw.find_first_of("0123456789");
          if (firstDigit != std::string::npos && firstDigit) {
            auto base = raw.substr(0, firstDigit);
            bool phonetic = hsu_ ? !inspect(base, false).empty() : shape(base);
            size_t run = 0;
            while (firstDigit + run < raw.size() &&
                   digit(raw[firstDigit + run]))
              ++run;
            const auto suffix = raw.substr(firstDigit + run);
            const bool shortRevision = suffix.empty() ||
                (suffix.size() == 1 && alpha(suffix.front()));
            bool mixedBase = false;
            if (!lexicon_.isListedWord(base)) {
              for (size_t split = 1; split < base.size(); ++split) {
                const auto prefix = base.substr(0, split);
                const bool englishPrefix = listedEnglishWord(prefix) ||
                    (prefix.size() == 1 && prefix.front() >= 'A' && prefix.front() <= 'Z');
                if (englishPrefix && (chineseSequence(std::string_view(base).substr(split)) ||
                    chineseSequence(base.substr(split) + raw[firstDigit]))) { mixedBase = true; break; }
              }
            }
            known = known || (!phonetic && shortRevision && !mixedBase &&
                (lexicon_.isListedWord(base) || (run >= 2 && !chineseSequence(base))));
          }
          // A separate letter-number token after an English word and a space
          // can name an identifier such as g4. Inside a phrase its tone wins.
          if (!hsu_ && prior == DecodeLanguage::English && explicitWordBoundary &&
              start == 0 && boundary && raw.size() == 2 && digit(raw[1]))
            known = true;
          if (known && lexicon_.isExcluded(raw)) known = false;
          double score = known ? 2 * raw.size() + 4 : .6 * raw.size() - 2;
          if (lexicon_.isPersonalWord(raw)) score += 12;
          if (listed && raw.size() >= 4 && common_.contains(lower)) score += 6;
          // On Hsu the past-tense ending can itself be a toned syllable.
          // Let a listed inflection use the lexical evidence of its stem.
          if (hsu_ && listed && lower.size() >= 5 && lower.ends_with("ed")) {
            const auto stem = lower.substr(0, lower.size() - 2);
            std::array<std::string, 3> forms{stem, stem + "e", {}};
            if (stem.ends_with("i")) forms[2] = stem.substr(0, stem.size() - 1) + "y";
            else if (stem.back() == stem[stem.size() - 2]) forms[2] = stem.substr(0, stem.size() - 1);
            const bool listedStem = std::any_of(forms.begin(), forms.end(),
                [this](const std::string &form) { return !form.empty() && lexicon_.isListedWord(form); });
            // The whole inflection competes with a short, frequent English
            // prefix followed by a Chinese syllable (painted vs pain + ted).
            if (listedStem) score += common_.contains(lower) ? 5 : 11;
          }
          const bool wholeWordAfterSeparator =
              explicitWordBoundary && listed && start == 0 &&
              std::all_of(keys.begin() + end, keys.end(), [](char c) {
                return !alpha(c) && !digit(c);
              });
          const double completionBonus = known && boundary ? 2 * raw.size() : 0;
          if (wholeWordAfterSeparator) score += completionBonus;
          edges.push_back({end, {raw, raw, DecodeLanguage::English}, score,
                           wholeWordAfterSeparator ? 0 : completionBonus});
        }
        // Uppercase labels and v-prefixed versions with at least two digits
        // carry explicit identifier evidence. Do not extend this to g4 etc.
        const auto labelDigit = raw.find_first_of("0123456789");
        const bool numericLabel = !hsu_ && labelDigit != std::string::npos &&
            labelDigit > 0 && raw.size() - labelDigit >= 2 &&
            std::all_of(raw.begin() + labelDigit, raw.end(), digit) &&
            (raw.substr(0, labelDigit) == "v" ||
             std::all_of(raw.begin(), raw.begin() + labelDigit,
                         [](char c) { return c >= 'A' && c <= 'Z'; }));
        const bool identifier = (structuredIdentifier(raw) || numericLabel) &&
            (hsu_ || !chineseSequence(raw));
        if (numberLiteral(raw) || identifier) {
          const bool splitsSyllables = end >= syllableEnd && end < nextSyllableEnd;
          const bool ambiguous = splitsSyllables || (!hsu_ && (shape(raw) || !inspect(raw, true).empty()) &&
              prior != DecodeLanguage::English && !explicitWordBoundary);
          const bool resolution = raw.size() >= 4 && raw.back() == 'p' &&
              std::all_of(raw.begin(), raw.end()-1, digit);
          // Protect a complete longer number or measurement from partial
          // phonetic parses. A validated pair of Chinese syllables still wins
          // over an apparent unit (204su3), and a single 284 stays ambiguous.
          const auto unitStart = raw.find_first_not_of("0123456789");
          const bool consumesChineseTail = !hsu_ && unitStart != std::string::npos &&
              unitStart > 0 && end < keys.size() &&
              chineseSequence(keys.substr(start + unitStart));
          const bool literalEvidence = !hsu_ && !splitsSyllables && !consumesChineseTail &&
              raw.size() >= 4 && explicitNumericLiteral(raw) && !chineseSequence(raw) &&
              (end == keys.size() || !digit(keys[end]));
          const double score = identifier ? 4 * raw.size() + 8 :
              ambiguous ? .2 * raw.size() - 1 :
              (literalEvidence ? 4. : 2.5) * raw.size() + 4 + (resolution ? 1 : 0);
          edges.push_back({end, {raw, raw, DecodeLanguage::English}, score});
        }
        if (raw.size() <= 5) {
          auto text = inspect(raw, true);
          if (!text.empty())
            edges.push_back({end,
                             {raw, text, DecodeLanguage::Chinese},
                             2 + 2.5 * raw.size()});
        }
      }
      for (auto &edge : edges) {
        if (edge.end < syllableEnd && edge.segment.language == DecodeLanguage::English &&
            !(keys[syllableEnd - 1] == ' ' && edge.end == syllableEnd - 1 &&
              prior == DecodeLanguage::English && listedEnglishWord(edge.segment.keys)))
          edge.score -= 12;
      }
      auto tail = keys.substr(start);
      if (!inspect(tail, false).empty()) {
        // An unfinished syllable stays as raw keys in the live preview/commit.
        edges.push_back({keys.size(),
                         {tail, tail, DecodeLanguage::Pending},
                         .4 * tail.size() - 1});
      }
      if (!alpha(keys[start]) && !digit(keys[start]) && keys[start] != ' ' &&
          (keys[start] != '\'' || closingQuote(keys, start)))
        edges.push_back({start + 1,
                         {keys.substr(start, 1), keys.substr(start, 1),
                          DecodeLanguage::Separator},
                         -1});
      for (size_t previous = 0; previous < states[start].size(); ++previous) {
        for (const auto &analysis : states[start][previous]) {
          auto previousLanguage = prior;
          for (auto it = analysis.segments.rbegin();
               it != analysis.segments.rend(); ++it) {
            if (it->language != DecodeLanguage::Separator &&
                it->language != DecodeLanguage::Pending) {
              previousLanguage = it->language;
              break;
            }
          }
          for (const auto &edge : edges) {
            if (previous == static_cast<size_t>(DecodeLanguage::English) &&
                edge.segment.language == DecodeLanguage::English)
              continue;
            auto current = edge.segment.language == DecodeLanguage::Pending
                               ? DecodeLanguage::Chinese
                               : edge.segment.language;
            double continuity =
                previousLanguage == current
                    ? 1
                    : ((previousLanguage == DecodeLanguage::English ||
                        previousLanguage == DecodeLanguage::Chinese) &&
                               (current == DecodeLanguage::English ||
                                current == DecodeLanguage::Chinese)
                           ? -.8
                           : 0);
            double crossingPenalty = 0;
            if (hsu_ && previousLanguage == DecodeLanguage::Chinese &&
                edge.segment.language == DecodeLanguage::English &&
                edge.segment.keys.size() <= 4 && edge.end < keys.size() &&
                !lexicon_.isPrefix(keys.substr(start)) && chineseSequence(keys.substr(start))) {
              // A short word must not absorb the initial of the next native
              // syllable: mad + eof (沒有) otherwise becomes made + of.
              for (size_t split = 1; split < edge.segment.keys.size(); ++split)
                if (!inspect(edge.segment.keys.substr(0, split), true).empty() &&
                    chineseSequence(keys.substr(start + split))) {
                  crossingPenalty = 8;
                  break;
                }
            }
            auto next = analysis;
            // Physical spaces complete first-tone syllables, so the editor
            // may decode a digit-only next syllable with boundary=true.
            // Use the actual path language, rather than that space alone,
            // to disambiguate a fully validated standard syllable (284/大).
            double edgeScore = edge.score;
            if (!hsu_ && previousLanguage == DecodeLanguage::Chinese &&
                edge.segment.language == DecodeLanguage::English &&
                std::all_of(edge.segment.keys.begin(), edge.segment.keys.end(), digit) &&
                !inspect(edge.segment.keys, true).empty())
              edgeScore = .2 * edge.segment.keys.size() - 1;
            next.score += edgeScore + continuity - crossingPenalty;
            if (previousLanguage != DecodeLanguage::Chinese)
              next.score += edge.englishCompletionBonus;
            next.segments.push_back(edge.segment);
            push(edge.end, std::move(next));
          }
        }
      }
    }
    std::vector<DecodeAnalysis> results;
    for (auto &bucket : states.back())
      for (auto &analysis : bucket)
        results.push_back(std::move(analysis));
    std::stable_sort(
        results.begin(), results.end(),
        [](const auto &a, const auto &b) { return a.score > b.score; });
    if (results.size() > 6)
      results.resize(6);
    results.push_back({-1000, {{keys, keys, DecodeLanguage::Raw}}});
    return results;
  }

  // Presentation candidates retain the best path, but do not ask the user
  // to choose between identical text from English/pending/raw paths.
  static void deduplicateCandidates(std::vector<DecodeAnalysis> &choices) {
    std::set<std::string> seen;
    std::erase_if(choices, [&](const auto &choice) {
      return !seen.insert(choice.text()).second;
    });
  }

  std::vector<DecodeAnalysis> candidates(const std::string &keys,
                                       DecodeLanguage prior,
                                       bool explicitWordBoundary = false) {
    auto choices = decode(keys, prior, explicitWordBoundary);
    for (auto &choice : choices) refineChinese(choice);
    const auto wholeFirstTone = inspect(keys + " ", true);
    if (!wholeFirstTone.empty() && inspect(keys, true).empty())
      choices.push_back({-900, {{keys + " ", wholeFirstTone, DecodeLanguage::Chinese}}});
    // A known English word can also be a legal untoned syllable (Hsu by/八).
    // Offer its first-tone completion without changing the best guess or
    // automatically converting genuine English. Replaying this candidate
    // includes the inferred tone space; raw commit still uses original keys.
    if (!choices.empty() && !choices.front().segments.empty()) {
      auto alternative = choices.front();
      auto &tail = alternative.segments.back();
      if (tail.language == DecodeLanguage::English ||
          tail.language == DecodeLanguage::Pending) {
        const auto text = inspect(tail.keys + " ", true);
        if (!text.empty() && inspect(tail.keys, true).empty()) {
          tail.keys += ' ';
          tail.text = text;
          tail.language = DecodeLanguage::Chinese;
          alternative.score = -900;
          refineChinese(alternative);
          choices.push_back(std::move(alternative));
        }
      }
    }
    deduplicateCandidates(choices);
    return choices;
  }

  // Expand only an explicitly opened menu; automatic ranking stays unchanged.
  std::vector<DecodeAnalysis> selectionCandidates(const std::vector<DecodeAnalysis> &choices,
                                                 size_t cursor, size_t keyLength) {
    auto expanded = choices;
    for (const auto &base : choices) {
      size_t offset = 0, target = base.segments.size();
      for (size_t i = 0; i < base.segments.size(); ++i) {
        const auto &part = base.segments[i];
        const size_t end = offset + part.keys.size();
        if (part.language == fcitx::DecodeLanguage::Chinese &&
            ((static_cast<size_t>(cursor) >= offset &&
              static_cast<size_t>(cursor) < end) ||
             (cursor == keyLength &&
              i + 1 == base.segments.size()))) {
          target = i;
          break;
        }
        offset = end;
      }
      if (target != base.segments.size()) {
        auto *ctx = probe_.get();
        chewing_Reset(ctx);
        bool validReading = true;
        for (unsigned char c : base.segments[target].keys) {
          if (c == ' ')
            chewing_handle_Space(ctx);
          else
            chewing_handle_Default(ctx, c);
          if (chewing_keystroke_CheckIgnore(ctx) || chewing_commit_Check(ctx)) {
            validReading = false;
            break;
          }
        }
        if (validReading && !chewing_bopomofo_Check(ctx) &&
            chewing_buffer_Len(ctx) == 1) {
          chewing_handle_Home(ctx);
          chewing_cand_open(ctx);
          chewing_cand_Enumerate(ctx);
          while (chewing_cand_hasNext(ctx)) {
            const char *word = chewing_cand_String_static(ctx);
            if (!word || fcitx::utf8::lengthValidated(std::string_view(word)) != 1)
              continue;
            auto alternative = base;
            alternative.segments[target].text = word;
            expanded.push_back(std::move(alternative));
          }
          chewing_cand_close(ctx);
        }
      }
    }
    fcitx::MixedDecoder::deduplicateCandidates(expanded);
    return expanded;
  }

private:
  SentenceContext sentenceContext_;
  bool listedEnglishWord(const std::string &word) const {
    return (word.size() > 1 || word == "a" || word == "I") &&
           lexicon_.isListedWord(word);
  }

  std::string nativeString(bool buffer) {
    auto *value = buffer ? chewing_buffer_String(probe_.get())
                         : chewing_bopomofo_String(probe_.get());
    std::string result = value ? value : "";
    chewing_free(value);
    return result;
  }
  std::string inspect(const std::string &keys, bool complete) {
    if (keys.empty() || keys.size() > (hsu_ ? 4 : 5))
      return {};
    const std::string cacheKey = (complete ? "C" : "P") + keys;
    if (auto it = cache_.find(cacheKey); it != cache_.end())
      return it->second;
    auto compute = [&]() -> std::string {
      if (complete &&
          std::string_view(hsu_ ? " dfjs" : " 3467").find(keys.back()) ==
              std::string_view::npos)
        return {};
      if (!hsu_ &&
          !shape(complete ? std::string_view(keys).substr(0, keys.size() - 1)
                          : std::string_view(keys)))
        return {};
      if (hsu_ && !std::all_of(keys.begin(), keys.end(), [](char c) {
            return (c >= 'a' && c <= 'z') || c == ' ';
          }))
        return {};
      auto *ctx = probe_.get();
      chewing_Reset(ctx);
      size_t previousSize = 0;
      for (size_t i = 0; i < keys.size(); ++i) {
        if (keys[i] == ' ')
          chewing_handle_Space(ctx);
        else
          chewing_handle_Default(ctx, static_cast<unsigned char>(keys[i]));
        if (chewing_keystroke_CheckIgnore(ctx) || chewing_commit_Check(ctx))
          return {};
        if (i + 1 < keys.size() && chewing_buffer_Len(ctx))
          return {};
        if (!complete || i + 1 < keys.size()) {
          auto size = nativeString(false).size();
          if (size <= previousSize)
            return {};
          previousSize = size;
        }
      }
      if (complete && chewing_buffer_Len(ctx) == 1 && !chewing_bopomofo_Check(ctx)) {
        auto text = nativeString(true);
        if (!text.empty() && !isHan(utf8::getChar(text.begin(), text.end())) && repairNativeFallback(ctx, 0))
          text = nativeString(true);
        const auto c = text.empty() ? 0 : utf8::getChar(text.begin(), text.end());
        // libchewing may flush an incomplete initial such as a/ㄇ as a
        // literal Bopomofo symbol on space. It is not a decoded Han syllable.
        if ((c >= 0x3400 && c <= 0x4dbf) || (c >= 0x4e00 && c <= 0x9fff) ||
            (c >= 0xf900 && c <= 0xfaff) || (c >= 0x20000 && c <= 0x323af)) return text;
        return {};
      }
      if (!complete && !chewing_buffer_Len(ctx) && chewing_bopomofo_Check(ctx))
        return nativeString(false);
      return {};
    };
    auto value = compute();
    if (cache_.size() >= 4096)
      cache_.clear();
    cache_.emplace(cacheKey, value);
    return value;
  }
  std::unique_ptr<ChewingContext, decltype(&chewing_delete)> probe_;
  const EnglishLexicon &lexicon_;
  std::set<std::string> common_;
  std::vector<PersonalTerm> personalTerms_;
  bool personalEnabled_ = false;
  bool hsu_ = true, initialized_ = false;
  std::unordered_map<std::string, std::string> cache_, phraseCache_;
};
} // namespace fcitx
