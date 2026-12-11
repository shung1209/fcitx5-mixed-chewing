// SPDX-License-Identifier: LGPL-2.1-or-later
// Generated with AI assistance from Codex.
#include "core.h"
#include "mixeddecoder.h"
#include <cstdlib>
#include <cstring>

namespace {
struct Core {
  fcitx::EnglishLexicon lexicon;
  std::unique_ptr<fcitx::MixedDecoder> decoder;
};
fcitx::DecodeLanguage language(int n) {
  return n == 1   ? fcitx::DecodeLanguage::English
         : n == 2 ? fcitx::DecodeLanguage::Chinese
                  : fcitx::DecodeLanguage::Neutral;
}
std::string quote(const std::string &s) {
  std::string out = "\"";
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (c < 32) {
      static const char hex[] = "0123456789abcdef";
      out += "\\u00";
      out += hex[c >> 4];
      out += hex[c & 15];
    } else
      out += c;
  }
  return out + '"';
}
bool valid(const char *keys) {
  if (!keys || std::strlen(keys) > 128)
    return false;
  for (const unsigned char *c = reinterpret_cast<const unsigned char *>(keys);
       *c; ++c)
    if (*c < 32 || *c > 126)
      return false;
  return true;
}
char *serialize(const std::vector<fcitx::DecodeAnalysis> &choices) {
  std::string result = "[";
  bool first = true;
  for (auto &choice : choices) {
    if (!first)
      result += ',';
    first = false;
    result += "{\"text\":" + quote(choice.text()) + ",\"segments\":[";
    bool segmentFirst = true;
    for (auto &segment : choice.segments) {
      if (!segmentFirst)
        result += ',';
      segmentFirst = false;
      result += "{\"keys\":" + quote(segment.keys) +
                ",\"text\":" + quote(segment.text) + ",\"language\":" +
                std::to_string(static_cast<int>(segment.language)) + '}';
    }
    result += "]}";
  }
  result += ']';
  auto *out = static_cast<char *>(std::malloc(result.size() + 1));
  if (out)
    std::memcpy(out, result.c_str(), result.size() + 1);
  return out;
}

} // namespace
int mc_abi_version(void) { return 1; }
void *mc_create(const char *dict, const char *probe, int layout) {
  try {
    if (!probe || !*probe || (layout != 0 && layout != 1))
      return nullptr;
    auto core = std::make_unique<Core>();
    core->lexicon.reload(std::filesystem::path{});
    auto *ctx =
        chewing_new2(dict && *dict ? dict : nullptr, probe, nullptr, nullptr);
    if (!ctx)
      return nullptr;
    core->decoder = std::make_unique<fcitx::MixedDecoder>(ctx, core->lexicon);
    core->decoder->layout(layout == 1);
    return core.release();
  } catch (...) {
    return nullptr;
  }
}
void mc_destroy(void *handle) { delete static_cast<Core *>(handle); }
int mc_context_observe(void *handle, const char *text) {
  try {
    if (!handle || !text) return -1;
    static_cast<Core *>(handle)->decoder->observeCommit(text);
    return 0;
  } catch (...) { return -1; }
}
void mc_context_reset(void *handle) {
  if (handle) static_cast<Core *>(handle)->decoder->clearSentenceContext();
}
char *mc_decode(void *handle, const char *keys, int prior, int boundary) {
  try {
    if (!handle || !valid(keys) || prior < 0 || prior > 2)
      return nullptr;
    auto &decoder = *static_cast<Core *>(handle)->decoder;
    auto choices = decoder.candidates(keys, language(prior), boundary != 0);
    return serialize(choices);
  } catch (...) {
    return nullptr;
  }
}
char *mc_complete_first_tone(void *handle, const char *keys, int prior,
                              int boundary) {
  try {
    if (!handle || !valid(keys) || prior < 0 || prior > 2) return nullptr;
    return serialize(static_cast<Core *>(handle)->decoder->completeFirstTone(
        keys, language(prior), boundary != 0));
  } catch (...) {
    return nullptr;
  }
}
char *mc_refine_chinese(void *handle, const char *const *keys,
                          const char *const *texts, const int *languages,
                          int count) {
  try {
    if (!handle || !keys || !texts || !languages || count < 0 || count > 128) return nullptr;
    fcitx::DecodeAnalysis choice;
    size_t length = 0;
    for (int i = 0; i < count; ++i) {
      if (!valid(keys[i]) || !texts[i] || languages[i] < 0 || languages[i] > 5) return nullptr;
      length += std::strlen(keys[i]);
      if (length > 128) return nullptr;
      choice.segments.push_back({keys[i], texts[i], static_cast<fcitx::DecodeLanguage>(languages[i])});
    }
    static_cast<Core *>(handle)->decoder->refineChinese(choice);
    return serialize({std::move(choice)});
  } catch (...) {
    return nullptr;
  }
}
int mc_committed_language(const char *text, int previous) {
  try {
    if (!text || previous < 0 || previous > 2) return 0;
    return static_cast<int>(fcitx::MixedDecoder::committedLanguage(text, language(previous)));
  } catch (...) {
    return 0;
  }
}
int mc_prefer_first_tone(void *handle, const char *keys, int prior,
                         int boundary) {
  try {
    if (!handle || !valid(keys) || prior < 0 || prior > 2)
      return 0;
    return static_cast<Core *>(handle)->decoder->preferFirstTone(
        keys, language(prior), boundary != 0);
  } catch (...) {
    return 0;
  }
}
void mc_free(char *result) { std::free(result); }

char *mc_candidates(void *handle, const char *keys, int prior, int boundary,
                    int cursor) {
  try {
    if (!handle || !valid(keys) || prior < 0 || prior > 2 || cursor < 0 ||
        static_cast<size_t>(cursor) > std::strlen(keys))
      return nullptr;
    auto &core = *static_cast<Core *>(handle);
    auto choices =
        core.decoder->candidates(keys, language(prior), boundary != 0);
    return serialize(core.decoder->selectionCandidates(choices, static_cast<size_t>(cursor), std::strlen(keys)));
  } catch (...) {
    return nullptr;
  }
}
