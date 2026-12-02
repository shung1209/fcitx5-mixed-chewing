// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <system_error>
namespace fcitx {
// Opt-in bounded language choices. No sentences or raw words are written.
class LanguagePreferences {
public:
  void load(const std::filesystem::path &path) {
    path_ = path; counts_.clear();
    std::ifstream input(path); uint64_t id; int count;
    while (counts_.size() < 512 && input >> id >> count)
      if (count >= -6 && count <= 6) counts_[id] = count;
  }
  int preference(const std::string &key) const {
    auto it = counts_.find(hash(key));
    return it == counts_.end() ? 0 : it->second >= 3 ? 1 : it->second <= -3 ? -1 : 0;
  }
  bool record(const std::string &key, bool chinese) {
    const auto id = hash(key);
    if (!counts_.contains(id) && counts_.size() >= 512) return false;
    counts_[id] = std::clamp(counts_[id] + (chinese ? 1 : -1), -6, 6);
    return save();
  }
  bool clear() {
    counts_.clear();
    if (path_.empty()) return true;
    std::error_code ec; std::filesystem::remove(path_, ec); return !ec;
  }
private:
  static uint64_t hash(const std::string &s) {
    uint64_t value = 14695981039346656037ULL;
    for (unsigned char c : s) { value ^= c; value *= 1099511628211ULL; }
    return value;
  }
  bool save() const {
    if (path_.empty()) return false;
    std::error_code ec;
    std::filesystem::create_directories(path_.parent_path(), ec);
    if (ec) return false;
    auto temporary = path_; temporary += ".tmp";
    std::ofstream output(temporary, std::ios::trunc);
    if (!output) return false;
    std::filesystem::permissions(temporary, std::filesystem::perms::owner_read |
        std::filesystem::perms::owner_write, std::filesystem::perm_options::replace, ec);
    if (ec) { output.close(); std::filesystem::remove(temporary, ec); return false; }
    for (const auto &[id, count] : counts_) output << id << ' ' << count << '\n';
    output.close();
    if (!output) { std::filesystem::remove(temporary, ec); return false; }
    std::filesystem::rename(temporary, path_, ec);
    if (ec) { std::filesystem::remove(temporary, ec); return false; }
    return true;
  }
  std::filesystem::path path_;
  std::map<uint64_t, int> counts_;
};
}
