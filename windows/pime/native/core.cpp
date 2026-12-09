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
  std::unique_ptr<ChewingContext, decltype(&chewing_delete)> selection{
      nullptr, chewing_delete};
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
    const std::string selectionFile = std::string(probe) + "-candidates";
    core->selection.reset(chewing_new2(dict && *dict ? dict : nullptr,
                                       selectionFile.c_str(), nullptr,
                                       nullptr));
    if (!core->selection)
      return nullptr;
    chewing_set_KBType(
        core->selection.get(),
        chewing_KBStr2Num(layout == 1 ? "KB_HSU" : "KB_DEFAULT"));
    chewing_set_autoLearn(core->selection.get(), 0);
    chewing_set_phraseChoiceRearward(core->selection.get(), 0);
    return core.release();
  } catch (...) {
    return nullptr;
  }
}
void mc_destroy(void *handle) { delete static_cast<Core *>(handle); }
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
    std::vector<fcitx::DecodeAnalysis> expanded;
    for (const auto &base : choices) {
      expanded.push_back(base);
      size_t offset = 0, target = base.segments.size();
      for (size_t i = 0; i < base.segments.size(); ++i) {
        const auto &part = base.segments[i];
        const size_t end = offset + part.keys.size();
        if (part.language == fcitx::DecodeLanguage::Chinese &&
            ((static_cast<size_t>(cursor) >= offset &&
              static_cast<size_t>(cursor) < end) ||
             (static_cast<size_t>(cursor) == std::strlen(keys) &&
              i + 1 == base.segments.size()))) {
          target = i;
          break;
        }
        offset = end;
      }
      if (target != base.segments.size()) {
        auto *ctx = core.selection.get();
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
            if (!word || fcitx::utf8::lengthValidated(word) != 1)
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
    return serialize(expanded);
  } catch (...) {
    return nullptr;
  }
}
