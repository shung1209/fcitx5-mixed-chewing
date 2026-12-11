// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include <fcitx-utils/utf8.h>
#include <algorithm>
#include <deque>
#include <set>
#include <string>
#include <string_view>
namespace fcitx {
// Bounded, session-local language evidence, not a sentence transcript.
// Chinese characters contribute one event; an English word contributes one.
class SentenceContext {
public:
  void clear() { events_.clear(); englishRun_ = 0; englishOpen_ = false; chineseComma_ = false; lastEnglish_.clear(); previousDigit_ = false; }
  void observe(std::string_view text) {
    if (utf8::lengthValidated(text) == utf8::INVALID_LENGTH) { clear(); return; }
    for (auto it = text.begin(); it != text.end();) {
      const auto c = utf8::getChar(it, text.end()); it += utf8::ncharByteLength(it, 1);
      const bool decimalPoint = c == '.' && previousDigit_ && it != text.end() && *it >= '0' && *it <= '9';
      previousDigit_ = c >= '0' && c <= '9';
      const bool chinese = ((c >= 0x3400 && c <= 0x4dbf) || (c >= 0x4e00 && c <= 0x9fff)) || (c >= 0xf900 && c <= 0xfaff) ||
          (c >= 0x20000 && c <= 0x323af) || (c >= 0x3105 && c <= 0x312f);
      const bool english = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
      if (c == '\n' || c == '\r' || c == 0x3002 || c == 0xff01 || c == 0xff1f || c == '!' || c == '?' || (c == '.' && !decimalPoint)) { clear(); continue; }
      if (chinese) { push(true); englishOpen_ = false; englishRun_ = 0; chineseComma_ = false; lastEnglish_.clear(); }
      else if (english) {
        if (!englishOpen_) { push(false); englishRun_ = std::min(3, englishRun_ + 1); lastEnglish_.clear(); }
        englishOpen_ = true; chineseComma_ = false;
        if (lastEnglish_.size() < 32) lastEnglish_ += static_cast<char>(c >= 'A' && c <= 'Z' ? c + 'a' - 'A' : c);
      } else if (c == 0xff0c || c == 0x3001 || c == 0xff1b || c == 0xff1a) {
        chineseComma_ = true; englishOpen_ = false; englishRun_ = 0;
      } else if (c != '\'' && !(c >= '0' && c <= '9')) englishOpen_ = false;
    }
  }
  bool afterChineseComma() const { return chineseComma_; }
  bool recoverable() const {
    const auto chinese = static_cast<size_t>(std::count(events_.begin(), events_.end(), true));
    const auto english = events_.size() - chinese;
    if (chineseComma_) return chinese >= 2;
    static const std::set<std::string> connectors = {"a", "an", "the", "to", "of", "in", "on", "at", "for", "with", "and", "or", "is", "are", "was", "were", "be", "will", "can", "should", "would", "could"};
    return chinese >= 4 && chinese >= 2 * english && englishRun_ == 1 && !connectors.contains(lastEnglish_);
  }
private:
  void push(bool chinese) { events_.push_back(chinese); if (events_.size() > 32) events_.pop_front(); }
  std::deque<bool> events_;
  int englishRun_ = 0;
  bool englishOpen_ = false, chineseComma_ = false, previousDigit_ = false;
  std::string lastEnglish_;
};
}
