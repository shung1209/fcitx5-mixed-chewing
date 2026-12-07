// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include <fcitx-utils/utf8.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace fcitx {
struct PersonalTerm {
  char kind;
  std::string text, reading;
  bool operator==(const PersonalTerm &) const = default;
};
class PersonalDictionary {
public:
  static bool english(const std::string &word) {
    if (word.empty() || word.size() > 64 || !letter(word.front())) return false;
    if (!letter(word.back()) && !(word.back() >= '0' && word.back() <= '9')) return false;
    for (unsigned char c : word)
      if (!letter(c) && !(c >= '0' && c <= '9') && std::string("'._-").find(c) == std::string::npos) return false;
    return true;
  }
  static std::string lower(std::string text) {
    for (char &c : text) if (c >= 'A' && c <= 'Z') c += 'a'-'A';
    return text;
  }
  static std::string reading(const std::string &input) {
    std::istringstream in(input); std::string part, result;
    while (in >> part) { if (!result.empty()) result += ' '; result += part; }
    return result;
  }
  static bool chinese(const std::string &text, const std::string &sounds) {
    auto count = utf8::lengthValidated(text);
    if (count == utf8::INVALID_LENGTH || count < 2 || count > 16) return false;
    for (auto it = text.begin(); it != text.end();) {
      const auto c = utf8::getChar(it, text.end());
      if (c < 0x3400 || c > 0x9fff) return false;
      it += utf8::ncharByteLength(it, 1);
    }
    if (utf8::lengthValidated(sounds) == utf8::INVALID_LENGTH) return false;
    size_t syllables = 0; std::istringstream in(sounds); std::string part;
    while (in >> part) {
      ++syllables;
      bool phonetic = false;
      for (auto it = part.begin(); it != part.end();) {
        auto c = utf8::getChar(it, part.end());
        if (!((c >= 0x3105 && c <= 0x3129) || c == 0x02c7 || c == 0x02ca || c == 0x02cb || c == 0x02d9)) return false;
        if (c >= 0x3105 && c <= 0x3129) phonetic = true;
        it += utf8::ncharByteLength(it, 1);
      }
      if (!phonetic) return false;
    }
    return syllables == count;
  }
  void load(const std::filesystem::path &path) {
    path_ = path; terms_.clear(); std::ifstream in(path); std::string line;
    while (terms_.size() < 512 && std::getline(in, line)) {
      std::istringstream row(line); std::string kind, text, sound;
      std::getline(row,kind,'\t'); std::getline(row,text,'\t'); std::getline(row,sound);
      if ((kind == "E" || kind == "A" || kind == "B") && english(text)) terms_["E:"+lower(text)] = {kind[0],text,{}};
      else if ((kind == "C" || kind == "D") && chinese(text,sound))
        terms_["C:"+text+":"+reading(sound)] = {kind[0],text,reading(sound)};
    }
  }
  bool change(char kind, const std::string &text, const std::string &sound, bool remove) {
    if (kind != 'E' && kind != 'C' && kind != 'A') return false;
    if (kind == 'A' && remove) return false;
    if (((kind == 'E' || kind == 'A') && !english(text)) || (kind == 'C' && !chinese(text,sound))) return false;
    const auto key = kind != 'C' ? "E:"+lower(text) : "C:"+text+":"+reading(sound);
    if (kind == 'A' && terms_.contains(key)) return terms_.at(key).kind == 'A';
    if (kind == 'A') {
      size_t automatic = 0;
      for (const auto &[id,t] : terms_) if (t.kind == 'A') ++automatic;
      if (automatic >= 256) return false;
    }
    if (kind == 'C' && remove && !terms_.contains(key)) return false;
    if (!terms_.contains(key) && terms_.size() >= 512) return false;
    auto previous = terms_;
    if (kind == 'E' && remove) {
      if (terms_.contains(key) && terms_.at(key).kind == 'A') terms_[key] = {'B',text,{}};
      else if (!terms_.contains(key) || terms_.at(key).kind != 'B') terms_.erase(key);
    }
    else terms_[key] = {remove ? 'D' : kind,text,reading(sound)};
    if (save()) return true;
    terms_ = std::move(previous); return false;
  }
  bool blockedAutomatic(const std::string &text) const {
    auto it = terms_.find("E:"+lower(text));
    return it != terms_.end() && it->second.kind == 'B';
  }
  bool clearAutomaticEnglish() {
    auto previous = terms_;
    for (auto it = terms_.begin(); it != terms_.end();)
      if (it->second.kind == 'A' || it->second.kind == 'B') it = terms_.erase(it); else ++it;
    if (previous == terms_) return true;
    if (save()) return true;
    terms_ = std::move(previous); return false;
  }
  std::vector<PersonalTerm> terms() const {
    std::vector<PersonalTerm> result;
    for (const auto &[key, value] : terms_) result.push_back(value);
    return result;
  }
  std::string list() const {
    std::string result;
    for (const auto &[key, t] : terms_) if (t.kind != 'D' && t.kind != 'B') {
      if (!result.empty()) result += "；";
      result += t.text; if (t.kind == 'C') result += "（"+t.reading+"）";
      if (t.kind == 'A') result += "（自動）";
    }
    return result;
  }
private:
  static bool letter(unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
  bool save() const {
    if (path_.empty()) return false;
    std::error_code ec; std::filesystem::create_directories(path_.parent_path(),ec); if (ec) return false;
    auto tmp = path_; tmp += ".tmp";
    std::ofstream out(tmp); if (!out) return false;
    std::filesystem::permissions(tmp,std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,std::filesystem::perm_options::replace,ec);
    if (ec) { out.close(); std::filesystem::remove(tmp,ec); return false; }
    for (const auto &[key,t] : terms_) out << t.kind << '\t' << t.text << '\t' << t.reading << '\n';
    out.close(); if (!out) { std::filesystem::remove(tmp,ec); return false; }
    std::filesystem::rename(tmp,path_,ec); if (!ec) return true;
    std::filesystem::remove(tmp,ec); return false;
  }
  std::filesystem::path path_;
  std::map<std::string,PersonalTerm> terms_;
};
}
