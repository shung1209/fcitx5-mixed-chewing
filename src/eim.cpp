/*
 * SPDX-FileCopyrightText: 2012~2012 Tai-Lin Chu <tailinchu@gmail.com>
 * SPDX-FileCopyrightText: 2012~2017 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 */
#include "candidategrid.h"
#include "eim.h"
#include <array>
#include <chewing.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fcitx-config/iniparser.h>
#include <fcitx-utils/capabilityflags.h>
#include <fcitx-utils/key.h>
#include <fcitx-utils/keysym.h>
#include <fcitx-utils/log.h>
#include "fcitxpaths.h"
#include <fcitx-utils/textformatflags.h>
#include <fcitx-utils/utf8.h>
#include <fcitx/addoninstance.h>
#include <fcitx/candidatelist.h>
#include <fcitx/event.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputpanel.h>
#include <fcitx/instance.h>
#include <fcitx/statusarea.h>
#include <fcitx/text.h>
#include <fcitx/userinterface.h>
#include <fcitx/userinterfacemanager.h>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

FCITX_DEFINE_LOG_CATEGORY(chewing_log, "chewing");
#define CHEWING_DEBUG() FCITX_LOGC(chewing_log, Debug)

namespace fcitx {

namespace {

// Conservative standard-Zhuyin shape: consonant, medial, final, in order.
// A plausible Chinese syllable keeps its tone keys even if it is also English
// (for example sup3). Capitals or Tab let the user state the intended language.
bool standardZhuyinSyllable(std::string_view keys) {
  if (keys.empty()) return false;
  int previous = -1;
  for (char c : keys) {
    int category = -1;
    if (std::string_view("1qaz2wsxedcrfv5tgbyhn").find(c) != std::string_view::npos) category = 0;
    else if (std::string_view("ujm").find(c) != std::string_view::npos) category = 1;
    else if (std::string_view("8ik,9ol.0p;/-").find(c) != std::string_view::npos) category = 2;
    if (category <= previous) return false;
    previous = category;
  }
  return true;
}

bool changesClientText(const Key &key) {
  if (!key.states().test(KeyState::Ctrl)) return false;
  auto sym = static_cast<unsigned int>(key.sym());
  if (sym >= 'A' && sym <= 'Z') sym += 'a' - 'A';
  return sym == 'v' || sym == 'x' || sym == 'z' || sym == 'y';
}

std::string compactDecodedCandidate(const std::string &text, const std::string &reference, size_t width = 24) {
  const auto count = utf8::lengthValidated(text);
  if (count == utf8::INVALID_LENGTH || count <= width) return text;
  size_t common = 0;
  while (common < text.size() && common < reference.size() && text[common] == reference[common]) ++common;
  while (common < text.size() && common && (static_cast<unsigned char>(text[common]) & 0xc0) == 0x80) --common;
  auto same = utf8::lengthValidated(std::string_view(text).substr(0, common));
  size_t start = std::min(same > 4 ? same - 4 : 0, count - width);
  auto first = utf8::ncharByteLength(text.begin(), start);
  auto last = utf8::ncharByteLength(text.begin(), start + width);
  return (start ? "…" : "") + text.substr(first, last - first) + (start + width < count ? "…" : "");
}

constexpr int CHEWING_MAX_LEN = 18;

constexpr auto builtin_selectkeys = std::to_array<std::string_view>({
    "1234567890",
    "asdfghjkl;",
    "asdfzxcv89",
    "asdfjkl789",
    "aoeuhtn789",
    "1234qweras",
    "dstnaeo789",
});

static_assert(builtin_selectkeys.size() ==
                  MixedChewingSelectionKeyI18NAnnotation::enumLength,
              "Enum mismatch");

#define DEFINE_SAFE_CHEWING_STRING_GETTER(NAME)                                \
  static inline std::string safeMixedChewing_##NAME##_String(                  \
      ChewingContext *ctx) {                                                   \
    if (chewing_##NAME##_Check(ctx)) {                                         \
      return chewing_##NAME##_String_static(ctx);                              \
    }                                                                          \
    return "";                                                                 \
  }

DEFINE_SAFE_CHEWING_STRING_GETTER(aux);
DEFINE_SAFE_CHEWING_STRING_GETTER(buffer);
DEFINE_SAFE_CHEWING_STRING_GETTER(bopomofo);
DEFINE_SAFE_CHEWING_STRING_GETTER(commit);

class LanguageCandidateWord : public CandidateWord {
public:
  LanguageCandidateWord(MixedChewingEngine *engine, bool english, std::string text)
      : CandidateWord(Text(std::move(text))), engine_(engine), english_(english) {}
  void select(InputContext *ic) const override { engine_->chooseLanguage(ic, english_); }
private:
  MixedChewingEngine *engine_;
  bool english_;
};

class PunctuationCandidateWord : public CandidateWord {
public:
  PunctuationCandidateWord(MixedChewingEngine *engine, size_t index, const std::string &text)
      : CandidateWord(Text(text)), engine_(engine), index_(index) {}
  void select(InputContext *ic) const override { engine_->choosePunctuation(ic, index_); }
private:
  MixedChewingEngine *engine_;
  size_t index_;
};

class DecodedCandidateWord : public CandidateWord {
public:
  DecodedCandidateWord(MixedChewingEngine *engine, size_t index, std::string text)
      : CandidateWord(Text(std::move(text))), engine_(engine), index_(index) {}
  void select(InputContext *ic) const override { engine_->chooseDecoded(ic, index_); }
private:
  MixedChewingEngine *engine_;
  size_t index_;
};

class NativeMenuCandidateWord : public CandidateWord {
public:
  NativeMenuCandidateWord(MixedChewingEngine *engine, size_t index, const std::string &text)
      : CandidateWord(Text(text)), engine_(engine), index_(index) {}
  void select(InputContext *ic) const override { engine_->chooseNativeMenu(ic, index_); }
private:
  MixedChewingEngine *engine_;
  size_t index_;
};

class MixedChewingCandidateWord : public CandidateWord {
public:
  MixedChewingCandidateWord(MixedChewingEngine *engine, std::string str,
                            int index)
      : CandidateWord(Text(std::move(str))), engine_(engine), index_(index) {}

  void select(InputContext *inputContext) const override {
    auto *ctx = engine_->context();
    auto pageSize = chewing_get_candPerPage(ctx);
    int page = (index_ / pageSize) + chewing_cand_CurrentPage(ctx);
    int off = index_ % pageSize;
    if (page < 0 || page >= chewing_cand_TotalPage(ctx)) {
      return;
    }
    int lastPage = chewing_cand_CurrentPage(ctx);
    while (page != chewing_cand_CurrentPage(ctx)) {
      if (page < chewing_cand_CurrentPage(ctx)) {
        chewing_handle_Left(ctx);
      }
      if (page > chewing_cand_CurrentPage(ctx)) {
        chewing_handle_Right(ctx);
      }
      /* though useless, but take care if there is a bug cause freeze */
      if (lastPage == chewing_cand_CurrentPage(ctx)) {
        break;
      }
      lastPage = chewing_cand_CurrentPage(ctx);
    }
    chewing_handle_Default(ctx, builtin_selectkeys[static_cast<int>(
                                    *engine_->config().SelectionKey)][off]);

    if (chewing_keystroke_CheckIgnore(ctx)) {
      return;
    }

    if (chewing_commit_Check(ctx)) {
      engine_->commitNativeText(inputContext, safeMixedChewing_commit_String(ctx));
    }
    engine_->updateUI(inputContext);
  }

private:
  MixedChewingEngine *engine_;
  int index_;
};

class MixedChewingCandidateList : public CandidateList,
                                  public PageableCandidateList,
                                  public CursorMovableCandidateList
#ifdef MIXED_HAVE_CURSOR_MODIFIABLE
                                  , public CursorModifiableCandidateList
#endif
                                  {
public:
  MixedChewingCandidateList(MixedChewingEngine *engine, InputContext *ic)
      : engine_(engine), ic_(ic) {
    setPageable(this);
    setCursorMovable(this);
#ifdef MIXED_HAVE_CURSOR_MODIFIABLE
    setCursorModifiable(this);
#endif

    fillCandidate();
  }

  const Text &label(int idx) const override {
    if (idx < 0 || idx >= size()) {
      throw std::invalid_argument("Invalid index");
    }
    return labels_[idx];
  }
  const CandidateWord &candidate(int idx) const override {
    if (idx < 0 || idx >= size()) {
      throw std::invalid_argument("Invalid index");
    }
    return *candidateWords_[idx];
  }

  void fillCandidate() {
    auto *ctx = engine_->context();
    candidateWords_.clear();
    labels_.clear();
    cursor_ = 0;

    int index = 0;
    // get candidate word
    int pageSize = chewing_cand_ChoicePerPage(ctx);
    if (pageSize <= 0) {
      return;
    }
    chewing_cand_Enumerate(ctx);
    while (chewing_cand_hasNext(ctx) && index < pageSize) {
      candidateWords_.emplace_back(std::make_unique<MixedChewingCandidateWord>(
          engine_, chewing_cand_String_static(ctx), index));
      if (index < 10) {
        const char label[] = {builtin_selectkeys[static_cast<int>(
                                  *engine_->config().SelectionKey)][index],
                              '.', '\0'};
        labels_.emplace_back(label);
      } else {
        labels_.emplace_back();
      }
      index++;
    }
  }

  int size() const override { return candidateWords_.size(); }
  int cursorIndex() const override {
    if (empty() || !*engine_->config().selectCandidateWithArrowKey) {
      return -1;
    }
    return cursor_;
  }
  CandidateLayoutHint layoutHint() const override {
    switch (*engine_->config().CandidateLayout) {
    case MixedChewingCandidateLayout::Horizontal:
      return CandidateLayoutHint::Horizontal;
    case MixedChewingCandidateLayout::Vertical:
      return CandidateLayoutHint::Vertical;
    }
    return CandidateLayoutHint::Horizontal;
  }

  // Need for paging, allow rotating pages.
  bool hasPrev() const override { return true; }
  bool hasNext() const override { return true; }
  void prev() override { paging(true); }
  void next() override { paging(false); }

  bool usedNextBefore() const override { return true; }

  void prevCandidate() override {
    if (cursor_ == 0) {
      prev();
      // We do not reset cursor to the last on purpose.
      // This way it could be easily to change the range of current word.
    } else {
      cursor_ -= 1;
      ic_->updateUserInterface(UserInterfaceComponent::InputPanel);
    }
  }

  void nextCandidate() override {
    if (cursor_ + 1 == size()) {
      next();
      cursor_ = 0;
    } else {
      cursor_ += 1;
      ic_->updateUserInterface(UserInterfaceComponent::InputPanel);
    }
  }

#ifdef MIXED_HAVE_CURSOR_MODIFIABLE
  void setCursorIndex(int cursor) override {
    if (cursor < 0 || cursor >= size()) {
      return;
    }
    cursor_ = cursor;
  }
#endif

private:
  void paging(bool prev) {
    if (candidateWords_.empty()) {
      return;
    }

    auto *ctx = engine_->context();
    const int currentPage = chewing_cand_CurrentPage(ctx);
    if (prev) {
      const int hasNext = chewing_cand_list_has_next(ctx);
      const int hasPrev = chewing_cand_list_has_prev(ctx);
      if ((currentPage == 0) && (hasNext == 1 || hasPrev == 1)) {
        chewing_handle_Down(ctx);
      } else {
        chewing_handle_PageUp(ctx);
      }
    } else {
      const int totalPage = chewing_cand_TotalPage(ctx);
      if (currentPage == totalPage - 1) {
        chewing_handle_Down(ctx);
      } else {
        chewing_handle_PageDown(ctx);
      }
    }

    if (chewing_keystroke_CheckAbsorb(ctx)) {
      fillCandidate();
      engine_->updatePreedit(ic_);
      ic_->updatePreedit();
      ic_->updateUserInterface(UserInterfaceComponent::InputPanel);
    }
  }

  MixedChewingEngine *engine_;
  InputContext *ic_;
  std::vector<std::unique_ptr<MixedChewingCandidateWord>> candidateWords_;
  std::vector<Text> labels_;
  int cursor_ = 0;
};

void logger(void * /*context*/, int /*level*/, const char *fmt, ...) {
  if (!chewing_log().checkLogLevel(Debug)) {
    return;
  }
  std::va_list argp;
  va_start(argp, fmt);
  char onechar[1];
  int len = std::vsnprintf(onechar, 1, fmt, argp);
  va_end(argp);
  if (len < 1) {
    return;
  }
  std::vector<char> buf;
  buf.resize(len + 1);
  buf.back() = 0;
  va_start(argp, fmt);
  std::vsnprintf(buf.data(), len, fmt, argp);
  va_end(argp);
  CHEWING_DEBUG() << buf.data();
}

} // namespace

ChewingContext *getChewingContext(const char *userName = "chewing.sqlite3") {
  // Explicit override also permits fully isolated frontend integration tests.
  const char *overrideDir = std::getenv("MIXED_CHEWING_DATA_HOME");
  const auto root = overrideDir && *overrideDir
                        ? std::filesystem::path(overrideDir)
                        : mixedpaths::dataHome();
  if (root.empty()) {
    throw std::runtime_error(
        "Mixed Chewing requires a writable data directory");
  }
  const auto userDir = root / "mixed-chewing";
  std::filesystem::create_directories(userDir);
  const auto userFile = (userDir / userName).string();
  const auto dictData =
      mixedpaths::locateData("libchewing/tsi.dat");
  const auto sysPath = dictData.parent_path().string();
  auto *ctx = chewing_new2(sysPath.empty() ? nullptr : sysPath.c_str(),
                           userFile.c_str(), nullptr, nullptr);
  if (!ctx) {
    throw std::runtime_error("Could not create isolated Mixed Chewing context");
  }
  return ctx;
}

MixedChewingEngine::MixedChewingEngine(Instance *instance)
    : instance_(instance), context_(getChewingContext()) {
  chewing_set_maxChiSymbolLen(context_.get(), CHEWING_MAX_LEN);
  chewing_set_logger(context_.get(), logger, nullptr);
  const auto configRoot = EnglishLexicon::configRoot();
  if (!configRoot.empty()) {
    languagePreferences_.load(configRoot / "mixed-chewing" / "language-preferences.tsv");
    automaticWordCounts_.load(configRoot / "mixed-chewing" / "automatic-english-counts.tsv");
  }
  reloadConfig();
  committedTextWatcher_ = instance_->watchEvent(
      EventType::InputContextCommitString, EventWatcherPhase::PreInputMethod,
      [this](Event &event) {
        auto &commit = static_cast<CommitStringEvent &>(event);
        auto *ic = commit.inputContext();
        if (ic_.isNull() || ic_.get() != ic || instance_->inputMethod(ic) != "mixed-chewing") return;
        if (directInputContext(ic) || !*config_.ExperimentalMixedDecoder) {
          if (decoder_) decoder_->clearSentenceContext();
          return;
        }
        ensureDecoder();
        decoder_->observeCommit(commit.text());
        committedPrior_ = MixedDecoder::committedLanguage(commit.text(), committedPrior_);
        decoderPrior_ = committedPrior_;
        const bool separated = !commit.text().empty() &&
            (commit.text().back() == ' ' || commit.text().back() == '\t');
        decoderChineseBoundary_ = committedPrior_ == DecodeLanguage::Chinese && !separated;
        if (separated) decoderWordBoundary_ = true;
        if (committedPrior_ == DecodeLanguage::Chinese) {
          decoderEnglishStrong_ = false;
          englishContext_.clear();
        }
      });
  // Fcitx may bypass the engine for application shortcuts; observe without
  // consuming these events so pasted/undone text cannot leave stale evidence.
  contextKeyWatcher_ = instance_->watchEvent(
      EventType::InputContextKeyEvent, EventWatcherPhase::PreInputMethod,
      [this](Event &event) {
        auto &keyEvent = static_cast<KeyEvent &>(event);
        const auto key = keyEvent.key();
        if (keyEvent.isRelease() ||
            instance_->inputMethod(keyEvent.inputContext()) != "mixed-chewing") return;
        const bool empty = decoderKeys_.empty() && decoderFrozenPrefix_.empty() && english_.empty() &&
            pendingPunctuation_.empty() && !chewing_buffer_Check(context_.get()) &&
            !chewing_bopomofo_Check(context_.get());
        if ((empty && (key.isCursorMove() || key.check(FcitxKey_BackSpace) ||
            key.check(FcitxKey_Delete) || key.check(FcitxKey_Tab) ||
            key.check(FcitxKey_Return) || key.check(FcitxKey_KP_Enter))) || key.check(FcitxKey_Escape)) {
          committedPrior_ = decoderPrior_ = DecodeLanguage::Neutral;
          if (decoder_) decoder_->clearSentenceContext();
          decoderChineseBoundary_ = false; decoderEnglishStrong_ = false;
          englishContext_.clear();
        }
        if (changesClientText(key)) {
          if (!decoderKeys_.empty()) commitDecoded(keyEvent.inputContext());
          else if (!decoderFrozenPrefix_.empty()) {
            auto text = decoderFrozenPrefix_ + safeMixedChewing_buffer_String(context_.get()) +
                safeMixedChewing_bopomofo_String(context_.get());
            InputContextEvent resetEvent(keyEvent.inputContext(), EventType::InputContextReset);
            doReset(resetEvent, false);
            keyEvent.inputContext()->commitString(text);
            updateUI(keyEvent.inputContext());
          }
          committedPrior_ = decoderPrior_ = DecodeLanguage::Neutral;
          if (decoder_) decoder_->clearSentenceContext();
          decoderWordBoundary_ = false; decoderChineseBoundary_ = false;
          englishContext_.clear();
        }
      });
}

MixedChewingEngine::~MixedChewingEngine() = default;

void MixedChewingEngine::reloadConfig() {
  readAsIni(config_, "conf/mixed-chewing.conf");
  // Reloading settings must not replay a previously saved management action.
  config_.PersonalDictionaryAction.setValue(PersonalTermAction::None);
  englishLexicon_.reload(EnglishLexicon::configRoot(), *config_.UsePersonalDictionary, *config_.LearnLanguagePreferences);
  populateConfig();
}

const Configuration *MixedChewingEngine::getSubConfig(const std::string &path) const {
  if (path != "personal") return nullptr;
  RawConfig current; config_.save(current); personalView_.load(current,true);
  return &personalView_;
}

void MixedChewingEngine::setSubConfig(const std::string &path, const RawConfig &config) {
  if (path != "personal") return;
  RawConfig merged; config_.save(merged);
  for (const auto *key : {"UsePersonalDictionary", "PersonalTermText", "PersonalTermReading",
       "PersonalDictionaryAction", "ClearLanguagePreferences"})
    if (const auto value = config.get(key)) *merged.get(key,true) = *value;
  setConfig(merged);
}

void MixedChewingEngine::managePersonalDictionary() {
  const auto action = *config_.PersonalDictionaryAction;
  config_.PersonalDictionaryAction.setValue(PersonalTermAction::None);
  const auto root = EnglishLexicon::configRoot();
  if (root.empty()) { config_.PersonalDictionaryStatus.setValue("沒有可寫入的設定資料夾"); return; }
  personalDictionary_.load(root / "mixed-chewing/personal-terms.tsv");
  if (action == PersonalTermAction::None) return;
  const bool english = action == PersonalTermAction::AddEnglish || action == PersonalTermAction::RemoveEnglish;
  const bool remove = action == PersonalTermAction::RemoveEnglish || action == PersonalTermAction::RemoveChinese;
  const auto text = *config_.PersonalTermText;
  const auto reading = PersonalDictionary::reading(*config_.PersonalTermReading);
  bool valid = english ? PersonalDictionary::english(text) : PersonalDictionary::chinese(text,reading);
  if (valid && !english && !remove) {
    // Validate without touching the active/native personal dictionary. The
    // temporary database is private and removed before this operation returns.
    std::error_code ec;
    auto location = std::filesystem::temp_directory_path(ec);
    if (ec) valid = false;
    else {
      auto pattern = (location / "mixed-chewing-validate-XXXXXX").string();
      std::vector<char> directory(pattern.begin(),pattern.end()); directory.push_back('\0');
      if (!mkdtemp(directory.data())) valid = false;
      else {
        const std::filesystem::path temporary(directory.data());
        {
          const auto file = (temporary / "phrases.dat").string();
          std::unique_ptr<ChewingContext, decltype(&chewing_delete)> validator(
              chewing_new2(nullptr,file.c_str(),nullptr,nullptr),chewing_delete);
          valid = validator && chewing_userphrase_add(validator.get(),text.c_str(),reading.c_str()) >= 0;
        }
        std::filesystem::remove_all(temporary,ec);
      }
    }
  }
  if (!valid) { config_.PersonalDictionaryStatus.setValue("未儲存：請檢查詞條或每字注音讀音"); return; }
  if (!personalDictionary_.change(english ? 'E' : 'C',text,reading,remove)) {
    config_.PersonalDictionaryStatus.setValue("未儲存：請檢查寫入權限或詞庫是否已滿"); return;
  }
  config_.PersonalDictionaryStatus.setValue(remove ? "已移除個人詞條" : "已新增個人詞條");
  config_.PersonalTermText.setValue(""); config_.PersonalTermReading.setValue("");
}

void MixedChewingEngine::refreshPersonalDictionary() {
  const auto root = EnglishLexicon::configRoot();
  if (root.empty()) return;
  personalDictionary_.load(root / "mixed-chewing/personal-terms.tsv");
  const auto allTerms = personalDictionary_.terms();
  std::vector<PersonalTerm> terms;
  for (const auto &t : allTerms) if (t.kind == 'C' || t.kind == 'D') terms.push_back(t);
  const bool enabled = *config_.UsePersonalDictionary;
  if (terms != appliedPersonalTerms_ || enabled != appliedPersonalEnabled_) {
    for (const auto &t : appliedPersonalTerms_) if (t.kind != 'E')
      chewing_userphrase_remove(context_.get(),t.text.c_str(),t.reading.c_str());
    for (const auto &t : terms) if (t.kind != 'E') {
      if (enabled && t.kind == 'C') chewing_userphrase_add(context_.get(),t.text.c_str(),t.reading.c_str());
      else chewing_userphrase_remove(context_.get(),t.text.c_str(),t.reading.c_str());
    }
    appliedPersonalTerms_ = terms; appliedPersonalEnabled_ = enabled;
  }
  config_.PersonalDictionaryList.setValue(personalDictionary_.list());
  if (decoder_) decoder_->personalPhrases(terms,enabled);
}


void MixedChewingEngine::populateConfig() {
  if (!nativeMenuChoices_.empty()) closeNativeMenu();
  ChewingContext *ctx = context_.get();
  refreshPersonalDictionary();

  CHEWING_DEBUG() << "Set layout to: "
                  << builtin_keymaps[static_cast<int>(*config_.Layout)];
  chewing_set_KBType(
      ctx,
      chewing_KBStr2Num(builtin_keymaps[static_cast<int>(*config_.Layout)]));

  chewing_set_ChiEngMode(ctx, CHINESE_MODE);

  int selkey[10];
  for (size_t i = 0; i < 10; i++) {
    selkey[i] = static_cast<unsigned char>(
        builtin_selectkeys[static_cast<int>(*config_.SelectionKey)][i]);
  }

  chewing_set_selKey(ctx, selkey, 10);
  chewing_set_candPerPage(ctx, *config_.PageSize);
  chewing_set_addPhraseDirection(ctx, *config_.AddPhraseForward ? 0 : 1);
  chewing_set_phraseChoiceRearward(ctx, *config_.ChoiceBackward ? 1 : 0);
  chewing_set_autoShiftCur(ctx, *config_.AutoShiftCursor ? 1 : 0);
  chewing_set_spaceAsSelection(ctx, *config_.SpaceAsSelection ? 1 : 0);
  chewing_set_escCleanAllBuf(ctx, 1);
}

void MixedChewingEngine::reset(const InputMethodEntry & /*entry*/,
                               InputContextEvent &event) {
  englishContext_.clear();
  committedPrior_ = DecodeLanguage::Neutral;
  if (decoder_) decoder_->clearSentenceContext();
  doReset(event);
}

void MixedChewingEngine::doReset(InputContextEvent &event, bool publish) {
  manualLanguage_ = DecodeLanguage::Neutral;
  rankedLanguage_ = DecodeLanguage::Neutral;
  reversalChineseChoice_.reset(); reversalKeys_.clear();
  manualPreferenceKey_.clear();
  pendingPunctuation_.clear(); punctuationMenu_ = false; punctuationIndex_ = 0;
  decoderFrozenPrefix_.clear();
  decoderSelectionRaw_.clear();
  decoderSelectionPrefix_.clear();
  decoderKeys_.clear();
  decoderChoices_.clear();
  decoderIndex_ = 0;
  decoderMenuVisible_ = false;
  nativeMenuChoices_.clear(); nativeMenuIndex_ = 0; candidateGrid_ = false;
  decoderPrior_ = DecodeLanguage::Neutral;
  decoderNative_ = false;
  decoderLiveChinese_ = false;
  decoderEnglishStrong_ = false;
  decoderWordBoundary_ = false;
  decoderChineseBoundary_ = false;
  english_.clear();
  punctuationPrefix_.clear();
  choosingLanguage_ = false;
  choiceEnding_.clear();
  ChewingContext *ctx = context_.get();
  chewing_cand_close(ctx);
  chewing_clean_preedit_buf(ctx);
  chewing_clean_bopomofo_buf(ctx);
  chewing_Reset(ctx);
  if (publish) updateUI(event.inputContext());
}

void MixedChewingEngine::save() {}

void MixedChewingEngine::activate(const InputMethodEntry & /*entry*/,
                                  InputContextEvent &event) {
  terminalChineseContext_ = {};
  // Switching back or refocusing also picks up user dictionary edits.
  englishLexicon_.reload(EnglishLexicon::configRoot(), *config_.UsePersonalDictionary, *config_.LearnLanguagePreferences);
  refreshPersonalDictionary();
  // Request chttrans.
  // Fullwidth is not required for chewing.
  chttrans();
  auto *inputContext = event.inputContext();
  if (auto *action =
          instance_->userInterfaceManager().lookupAction("chttrans")) {
    inputContext->statusArea().addAction(StatusGroup::InputMethod, action);
  }
  auto *ic = event.inputContext();
  if (!ic_.isNull() && ic_.get() != ic) {
    doReset(event);
  }
  if (ic_.isNull() || ic_.get() != ic) {
    committedPrior_ = DecodeLanguage::Neutral;
    if (decoder_) decoder_->clearSentenceContext();
    englishContext_.clear();
  }
  ic_ = ic->watch();
}

void MixedChewingEngine::deactivate(const InputMethodEntry &entry,
                                    InputContextEvent &event) {
  if (event.type() == EventType::InputContextSwitchInputMethod) {
    flushBuffer(event);
  } else {
    reset(entry, event);
  }
  terminalChineseContext_ = {};
  englishContext_.clear();
  committedPrior_ = decoderPrior_ = DecodeLanguage::Neutral;
  if (decoder_) decoder_->clearSentenceContext();
}

bool MixedChewingEngine::handleCandidateKeyEvent(
    const KeyEvent &keyEvent) const {
  auto *ic = keyEvent.inputContext();
  auto candidateList = std::dynamic_pointer_cast<MixedChewingCandidateList>(
      ic->inputPanel().candidateList());
  if (!candidateList) {
    return false;
  }

  const KeyList keypadKeys{Key{FcitxKey_KP_1}, Key{FcitxKey_KP_2},
                           Key{FcitxKey_KP_3}, Key{FcitxKey_KP_4},
                           Key{FcitxKey_KP_5}, Key{FcitxKey_KP_6},
                           Key{FcitxKey_KP_7}, Key{FcitxKey_KP_8},
                           Key{FcitxKey_KP_9}, Key{FcitxKey_KP_0}};
  if (*config_.UseKeypadAsSelectionKey) {
    if (int index = keyEvent.key().keyListIndex(keypadKeys);
        index >= 0 && index < candidateList->size()) {
      candidateList->candidate(index).select(ic);
      return true;
    }
  }

  if (!*config_.selectCandidateWithArrowKey) {
    return false;
  }

  if (keyEvent.key().check(FcitxKey_Right)) {
    if (*config_.CandidateLayout == MixedChewingCandidateLayout::Horizontal) {
      candidateList->nextCandidate();
    } else {
      candidateList->next();
    }
    return true;
  }
  if (keyEvent.key().check(FcitxKey_Left)) {
    if (*config_.CandidateLayout == MixedChewingCandidateLayout::Horizontal) {
      candidateList->prevCandidate();
    } else {
      candidateList->prev();
    }
    return true;
  }
  if (keyEvent.key().check(FcitxKey_Up)) {
    if (*config_.CandidateLayout == MixedChewingCandidateLayout::Horizontal) {
      candidateList->prev();
    } else {
      candidateList->prevCandidate();
    }
    return true;
  }
  if (keyEvent.key().check(FcitxKey_Down)) {
    if (*config_.CandidateLayout == MixedChewingCandidateLayout::Horizontal) {
      candidateList->next();
    } else {
      candidateList->nextCandidate();
    }
    return true;
  }
  if ((keyEvent.key().check(FcitxKey_Return) ||
       keyEvent.key().check(FcitxKey_KP_Enter))) {
    if (int index = candidateList->cursorIndex();
        index >= 0 && index < candidateList->size()) {
      candidateList->candidate(index).select(ic);
    }
    return true;
  }
  if (keyEvent.key().check(FcitxKey_space)) {
    candidateList->next();
    return true;
  }
  return false;
}

void MixedChewingEngine::replayEnglish(const InputMethodEntry &entry,
                                       InputContext *ic) {
  auto pending = std::exchange(punctuationPrefix_, {}) + std::exchange(english_, {});
  choosingLanguage_ = false;
  englishContext_.clear();
  replaying_ = true;
  for (unsigned char c : pending) {
    KeyEvent event(ic, Key(static_cast<KeySym>(c)));
    keyEvent(entry, event);
    // An ignored key must not disappear just because it was buffered.
    if (!event.accepted()) {
      InputContextEvent flush(ic, EventType::InputContextReset);
      flushBuffer(flush);
      ic->commitString(std::string(1, c));
    }
  }
  replaying_ = false;
}

bool MixedChewingEngine::commitEnglish(InputContext *ic, const std::string &ending) {
  auto *ctx = context_.get();
  if (chewing_buffer_Check(ctx)) {
    if (chewing_commit_preedit_buf(ctx) != 0) return false;
    commitNativeText(ic, safeMixedChewing_commit_String(ctx));
  }
  auto word = english_;
  auto prefix = punctuationPrefix_;
  InputContextEvent resetEvent(ic, EventType::InputContextReset);
  doReset(resetEvent, false);
  englishContext_.english(word);
  ic->commitString(prefix + word + ending);
  updateUI(ic);
  return true;
}

void MixedChewingEngine::chooseLanguage(InputContext *ic, bool english) {
  if (!choosingLanguage_) return;
  auto ending = choiceEnding_;
  choosingLanguage_ = false;
  if (english) { commitEnglish(ic, ending); return; }
  const auto *entry = instance_->inputMethodEntry(ic);
  if (!entry) return;
  ic->inputPanel().setCandidateList(nullptr);
  replayEnglish(*entry, ic);
  // Resolve the same boundary as native Chewing, not as a Latin commit.
  for (unsigned char c : ending) {
    KeyEvent boundary(ic, Key(static_cast<KeySym>(c)));
    replaying_ = true;
    keyEvent(*entry, boundary);
    replaying_ = false;
    if (!boundary.accepted()) ic->commitString(std::string(1, c));
  }
  updateUI(ic);
}

void MixedChewingEngine::commitNativeText(InputContext *ic, const std::string &text) {
  auto prefix = std::exchange(decoderFrozenPrefix_, {});
  decoderSelectionRaw_.clear(); decoderSelectionPrefix_.clear();
  ic->commitString(prefix + text);
}

bool MixedChewingEngine::openDecodedChinese(const InputMethodEntry &entry, InputContext *ic, bool showCandidates) {
  if (decoderChoices_.empty()) return false;
  const auto chosen = decoderChoices_[decoderIndex_];
  size_t begin = chosen.segments.size();
  while (begin && chosen.segments[begin - 1].language == DecodeLanguage::Chinese) --begin;
  std::string nativeKeys, prefix;
  if (begin < chosen.segments.size()) {
    for (size_t i = 0; i < begin; ++i) prefix += chosen.segments[i].text;
    for (size_t i = begin; i < chosen.segments.size(); ++i) nativeKeys += chosen.segments[i].keys;
  } else {
    nativeKeys = decoder_->completedChineseKeys(decoderKeys_);
    if (nativeKeys.empty()) return false;
  }
  if (decoderLiveChinese_ && !decoderSelectionRaw_.empty() && prefix.empty()) {
    decoderSelectionRaw_ += decoderKeys_;
  } else {
    decoderSelectionRaw_ = decoderKeys_;
    decoderSelectionPrefix_ = decoderFrozenPrefix_ + safeMixedChewing_buffer_String(context_.get());
  }
  if (!prefix.empty()) {
    if (chewing_buffer_Check(context_.get())) {
      if (chewing_commit_preedit_buf(context_.get()) != 0) return false;
      decoderFrozenPrefix_ += safeMixedChewing_commit_String(context_.get());
      chewing_Reset(context_.get());
    }
    decoderFrozenPrefix_ += prefix;
  }
  decoderKeys_.clear(); decoderChoices_.clear();
  english_ = nativeKeys;
  manualLanguage_ = DecodeLanguage::Neutral; rankedLanguage_ = DecodeLanguage::Neutral;
  manualPreferenceKey_.clear();
  replayEnglish(entry, ic);
  decoderPrior_ = DecodeLanguage::Chinese;
  if (showCandidates) {
    KeyEvent down(ic, Key(FcitxKey_Down));
    replaying_ = true; keyEvent(entry, down); replaying_ = false;
  }
  updateUI(ic);
  return true;
}

void MixedChewingEngine::ensureDecoder() {
  if (!decoder_) {
    decoder_ = std::make_unique<MixedDecoder>(getChewingContext("decoder-probe.dat"), englishLexicon_);
    decoder_->personalPhrases(personalDictionary_.terms(), *config_.UsePersonalDictionary);
  }
  decoder_->layout(*config_.Layout == MixedChewingLayout::Hsu);
}

void MixedChewingEngine::updateDecoded() {
  ensureDecoder();
  decoderIndex_ = 0;
  decoderMenuVisible_ = false; candidateGrid_ = false;
  if (chewing_buffer_Check(context_.get())) decoderPrior_ = DecodeLanguage::Chinese;
  if (decoderKeys_.size() <= 128) decoderChoices_ = decoder_->candidates(decoderKeys_, decoderPrior_, decoderWordBoundary_);
  else decoderChoices_ = {{-1000, {{decoderKeys_, decoderKeys_, DecodeLanguage::Raw}}}};
  DecodeLanguage preferred = manualLanguage_;
  if (preferred == DecodeLanguage::Neutral && *config_.LearnLanguagePreferences) {
    const auto key = preferenceKey(decoderKeys_);
    const int preference = key.empty() ? 0 : languagePreferences_.preference(key);
    if (preference) preferred = preference > 0 ? DecodeLanguage::Chinese : DecodeLanguage::English;
  }
  if (preferred == DecodeLanguage::Neutral && *config_.UsePersonalDictionary &&
      englishLexicon_.isPersonalWord(decoderKeys_)) preferred = DecodeLanguage::English;
  rankedLanguage_ = preferred;
  if (preferred == DecodeLanguage::English) {
    decoderChoices_.insert(decoderChoices_.begin(), {1000, {{decoderKeys_, decoderKeys_, DecodeLanguage::English}}});
  } else if (preferred == DecodeLanguage::Chinese) {
    if (reversalChineseChoice_ && reversalKeys_ == decoderKeys_) {
      decoderChoices_.insert(decoderChoices_.begin(), *reversalChineseChoice_);
    } else {
      auto text = decoder_->firstToneText(decoderKeys_);
      if (!text.empty()) decoderChoices_.insert(decoderChoices_.begin(), {1000, {{decoder_->completedChineseKeys(decoderKeys_), text, DecodeLanguage::Chinese}}});
      else { manualLanguage_ = DecodeLanguage::Neutral; rankedLanguage_ = DecodeLanguage::Neutral; }
    }
  }
  MixedDecoder::deduplicateCandidates(decoderChoices_);
}

void MixedChewingEngine::expandDecodedCandidates() {
  if (!decoder_ || decoderKeys_.size() > 128 || decoderChoices_.empty()) return;
  const auto selected = decoderChoices_[decoderIndex_].text();
  decoderChoices_ = decoder_->selectionCandidates(decoderChoices_, decoderKeys_.size(), decoderKeys_.size());
  decoderIndex_ = 0;
  for (size_t i = 0; i < decoderChoices_.size(); ++i)
    if (decoderChoices_[i].text() == selected) { decoderIndex_ = i; break; }
}

std::string MixedChewingEngine::decodedPhoneticPreview() {
  if (decoderMenuVisible_ || !decoder_ || decoderIndex_ != 0 || decoderKeys_.empty() || rankedLanguage_ != DecodeLanguage::Neutral) return {};
  if (!chewing_buffer_Check(context_.get()) && decoderPrior_ != DecodeLanguage::Chinese) return {};
  if (decoderWordBoundary_ && !decoderChineseBoundary_ && decoderKeys_.size() > 1 &&
      englishLexicon_.isListedWord(decoderKeys_)) return {};
  return decoder_->chineseContinuationPreview(decoderKeys_);
}

bool MixedChewingEngine::candidateGridSupported() const {
#ifdef MIXED_CHEWING_GRID_UI_EXPERIMENT
  return instance_->currentUI() == "mixedgridui";
#else
  return false;
#endif
}

KeyList MixedChewingEngine::candidateSelectionKeys() const {
  KeyList result;
  for (unsigned char c : std::string(candidateGrid_ ? "1234567890abcdefghijklmno" : "12345"))
    result.emplace_back(static_cast<KeySym>(c));
  return result;
}

void MixedChewingEngine::closeNativeMenu() {
  candidateGrid_ = false;
  nativeMenuChoices_.clear();
  nativeMenuIndex_ = 0;
  chewing_cand_close(context_.get());
}

bool MixedChewingEngine::openNativeMenu(InputContext *ic) {
  auto *ctx = context_.get();
  if (!chewing_buffer_Check(ctx) || chewing_bopomofo_Check(ctx)) return false;
  chewing_cand_open(ctx);
  chewing_cand_list_first(ctx);
  nativeMenuChoices_.clear(); nativeMenuIndex_ = 0;
  std::set<std::string> seen;
  int category = 0;
  do {
    chewing_cand_Enumerate(ctx);
    for (int index = 0; chewing_cand_hasNext(ctx); ++index) {
      const auto *word = chewing_cand_String_static(ctx);
      if (word && seen.insert(word).second) nativeMenuChoices_.push_back({word, category, index});
    }
    if (!chewing_cand_list_has_next(ctx)) break;
    chewing_cand_list_next(ctx);
    ++category;
  } while (category < 128);
  chewing_cand_list_first(ctx);
  // The Chinese buffer still has its original mixed-input keys. Keep that
  // English interpretation on the first page, instead of hiding it among
  // hundreds of homophones or requiring a separate shortcut.
  const auto rendered = decoderFrozenPrefix_ + safeMixedChewing_buffer_String(ctx);
  if (!decoderSelectionRaw_.empty() &&
      utf8::lengthValidated(decoderSelectionPrefix_) < utf8::lengthValidated(rendered) &&
      seen.insert(decoderSelectionRaw_).second) {
    nativeMenuChoices_.insert(nativeMenuChoices_.begin() + std::min<size_t>(4, nativeMenuChoices_.size()),
                              {decoderSelectionRaw_, -1, -1});
  }
  if (nativeMenuChoices_.empty()) { closeNativeMenu(); return false; }
  updateUI(ic);
  return true;
}

void MixedChewingEngine::chooseNativeMenu(InputContext *ic, size_t index) {
  if (index >= nativeMenuChoices_.size()) return;
  const auto choice = nativeMenuChoices_[index];
  if (choice.category < 0) {
    closeNativeMenu();
    KeyEvent reverse(ic, Key(FcitxKey_Return, KeyStates(KeyState::Ctrl) | KeyState::Shift));
    reverseDecodedLanguage(reverse);
    return;
  }
  auto *ctx = context_.get();
  chewing_cand_list_first(ctx);
  for (int i = 0; i < choice.category; ++i) chewing_cand_list_next(ctx);
  chewing_cand_choose_by_index(ctx, choice.index);
  nativeMenuChoices_.clear(); nativeMenuIndex_ = 0;
  // Confirmation is an edit. Keep the entire native buffer, including
  // earlier Chinese, available for the next cursor move and correction.
  updateUI(ic);
}

bool MixedChewingEngine::handleNativeMenuKey(KeyEvent &event) {
  auto *ic = event.inputContext();
  const auto key = event.key();
  if (nativeMenuChoices_.empty()) {
    if (*config_.ExperimentalMixedDecoder && decoderKeys_.empty() &&
        (key.check(FcitxKey_Down) || key.check(FcitxKey_Down, KeyState::Shift))) {
      candidateGrid_ = candidateGridSupported() && key.check(FcitxKey_Down, KeyState::Shift);
      if (openNativeMenu(ic)) { event.filterAndAccept(); return true; }
      candidateGrid_ = false;
    }
    return false;
  }
  if (key.check(FcitxKey_Down, KeyState::Shift) && candidateGridSupported()) {
    candidateGrid_ = !candidateGrid_;
    updateUI(ic); event.filterAndAccept(); return true;
  }
  if (candidateGrid_ && (key.check(FcitxKey_Left) || key.check(FcitxKey_Right))) {
    nativeMenuIndex_ = moveGridCell(nativeMenuIndex_, nativeMenuChoices_.size(), key.check(FcitxKey_Right) ? 1 : -1, 0);
  } else if (key.check(FcitxKey_Left) || key.check(FcitxKey_Right) ||
      key.check(FcitxKey_Page_Up) || key.check(FcitxKey_Page_Down)) {
    const auto pageSize = candidatePageSize();
    const auto page = nativeMenuIndex_ / pageSize, last = (nativeMenuChoices_.size() - 1) / pageSize;
    const bool next = key.check(FcitxKey_Right) || key.check(FcitxKey_Page_Down);
    nativeMenuIndex_ = (next ? std::min(page + 1, last) : (page ? page - 1 : 0)) * pageSize;
  } else if (key.check(FcitxKey_Down) || key.check(FcitxKey_Down, KeyState::Shift) ||
             key.check(FcitxKey_Up) || key.check(FcitxKey_Up, KeyState::Shift)) {
    const bool next = key.check(FcitxKey_Down) || key.check(FcitxKey_Down, KeyState::Shift);
    nativeMenuIndex_ = candidateGrid_ ? moveGridCell(nativeMenuIndex_, nativeMenuChoices_.size(), 0, next ? 1 : -1)
        : (nativeMenuIndex_ + (next ? 1 : nativeMenuChoices_.size() - 1)) % nativeMenuChoices_.size();
  } else if (key.check(FcitxKey_Return) || key.check(FcitxKey_KP_Enter) || key.check(FcitxKey_space)) {
    chooseNativeMenu(ic, nativeMenuIndex_);
    event.filterAndAccept(); return true;
  } else if (key.check(FcitxKey_Escape)) {
    closeNativeMenu();
  } else {
    const auto numbers = candidateSelectionKeys();
    const int offset = key.keyListIndex(numbers);
    if (offset >= 0) {
      const auto index = (nativeMenuIndex_ / candidatePageSize()) * candidatePageSize() + offset;
      if (index < nativeMenuChoices_.size()) chooseNativeMenu(ic, index);
      event.filterAndAccept(); return true;
    }
    closeNativeMenu();
    updateUI(ic);
    return false;
  }
  updateUI(ic); event.filterAndAccept(); return true;
}

bool MixedChewingEngine::retainDecodedChinese(InputContext *ic, const DecodeAnalysis &chosen) {
  if (chosen.segments.empty() || !std::all_of(chosen.segments.begin(), chosen.segments.end(),
      [](const auto &part) { return part.language == DecodeLanguage::Chinese; })) return false;
  auto *entry = instance_->inputMethodEntry(ic);
  auto *ctx = context_.get();
  const auto text = chosen.text();
  const auto count = utf8::lengthValidated(text);
  const int prefix = chewing_buffer_Len(ctx);
  if (!entry || count == utf8::INVALID_LENGTH || !count ||
      prefix + count > static_cast<size_t>(chewing_get_maxChiSymbolLen(ctx))) return false;
  if (!openDecodedChinese(*entry, ic, false)) return false;
  // Keep all native Chinese editable. Replaying just its keys would discard
  // the homophone the user chose, so apply that choice to native candidates.
  const int rearward = chewing_get_phraseChoiceRearward(ctx);
  const int autoShift = chewing_get_autoShiftCur(ctx);
  chewing_set_phraseChoiceRearward(ctx, 0);
  chewing_set_autoShiftCur(ctx, 0);
  chewing_handle_Home(ctx);
  for (int i = 0; i < prefix; ++i) chewing_handle_Right(ctx);
  size_t offset = 0;
  for (size_t i = 0; i < count; ++i) {
    const auto length = utf8::ncharByteLength(text.begin() + offset, 1);
    const auto glyph = text.substr(offset, length);
    chewing_cand_open(ctx);
    chewing_cand_list_last(ctx); // Single-character candidates, not a whole phrase.
    chewing_cand_Enumerate(ctx);
    int selected = -1;
    for (int n = 0; chewing_cand_hasNext(ctx); ++n)
      if (const auto *word = chewing_cand_String_static(ctx); word && glyph == word) { selected = n; break; }
    if (selected >= 0) chewing_cand_choose_by_index(ctx, selected);
    else chewing_cand_close(ctx);
    if (i + 1 < count) chewing_handle_Right(ctx);
    offset += length;
  }
  chewing_set_phraseChoiceRearward(ctx, rearward);
  chewing_set_autoShiftCur(ctx, autoShift);
  chewing_handle_End(ctx);
  decoderMenuVisible_ = false;
  decoderIndex_ = 0;
  decoderLiveChinese_ = false;
  updateUI(ic);
  return true;
}

void MixedChewingEngine::chooseDecoded(InputContext *ic, size_t index) {
  if (index >= decoderChoices_.size() || decoderKeys_.empty()) return;
  decoderIndex_ = index;
  // A clicked interpretation is explicit confirmation, unlike the default
  // Enter path. Mixed-language segmentations are deliberately not learned.
  decoderMenuVisible_ = true;
  learnConfirmedLanguage();
  const auto chosen = decoderChoices_[index];
  if (retainDecodedChinese(ic, chosen)) return;
  commitDecoded(ic);
}

void MixedChewingEngine::commitDecoded(InputContext *ic, bool space, bool raw, bool confirm) {
  if (decoderKeys_.empty()) return;
  if (!raw && confirm) learnConfirmedLanguage();
  const auto tonePrior = decoderPrior_ == DecodeLanguage::English && !decoderEnglishStrong_
      ? DecodeLanguage::Neutral : decoderPrior_;
  const bool numberInEnglish = decoderPrior_ == DecodeLanguage::English && decoderEnglishStrong_ &&
      decoder_->numberLiteral(decoderKeys_);
  const bool firstTone = !decoderMenuVisible_ && (space || decoderPrior_ == DecodeLanguage::Chinese) && !raw && decoderIndex_ == 0 && rankedLanguage_ != DecodeLanguage::English && !numberInEnglish &&
      decoder_->preferFirstTone(decoderKeys_, tonePrior, decoderWordBoundary_ && !decoderChineseBoundary_ &&
          !(decoderPrior_ == DecodeLanguage::English && !decoderEnglishStrong_));
  if (firstTone) {
    auto *entry = instance_->inputMethodEntry(ic);
    if (!entry) return;
    decoderSelectionRaw_ = decoderKeys_;
    decoderSelectionPrefix_ = decoderFrozenPrefix_ + safeMixedChewing_buffer_String(context_.get());
    english_ = std::exchange(decoderKeys_, {}) + " ";
    decoderChoices_.clear();
    replayEnglish(*entry, ic);
    manualLanguage_ = DecodeLanguage::Neutral;
    decoderPrior_ = DecodeLanguage::Chinese;
    decoderWordBoundary_ = false;
    decoderChineseBoundary_ = false;
    if (!space) {
      KeyEvent enter(ic, Key(FcitxKey_Return));
      replaying_ = true; keyEvent(*entry, enter); replaying_ = false;
    }
    updateUI(ic);
    return;
  }
  if (!decoderMenuVisible_ && space && decoderIndex_ == 0 && !raw && rankedLanguage_ == DecodeLanguage::Neutral && decoderKeys_.size() < 128) {
    // Let the physical space participate before deciding the language. A
    // multi-syllable Chinese tail may be incomplete until this key arrives.
    auto boundaryChoices = decoder_->candidates(decoderKeys_ + " ", decoderPrior_, decoderWordBoundary_);
    const auto &best = boundaryChoices.front();
    const bool consumesTone = !best.segments.empty() &&
        best.segments.back().language == DecodeLanguage::Chinese &&
        !best.segments.back().keys.empty() && best.segments.back().keys.back() == ' ';
    const bool hadChinese = std::any_of(decoderChoices_.front().segments.begin(),
        decoderChoices_.front().segments.end(), [](const auto &segment) {
          return segment.language == DecodeLanguage::Chinese;
        });
    // Unknown free-form English must not lose its last letter to a first tone.
    const bool numericStart = !decoderKeys_.empty() &&
        (MixedDecoder::digit(decoderKeys_.front()) || decoderKeys_.front() == '+' || decoderKeys_.front() == '-');
    const auto &previousTail = decoderChoices_.front().segments.back();
    const bool intactEnglishWord = previousTail.language == DecodeLanguage::English &&
        previousTail.keys.size() >= 4 && englishLexicon_.isListedWord(previousTail.keys);
    const bool listedPrefix = consumesTone && best.segments.size() >= 2 &&
        previousTail.language == DecodeLanguage::Pending &&
        best.segments.back().keys == previousTail.keys + " " &&
        best.segments[best.segments.size() - 2].language == DecodeLanguage::English &&
        englishLexicon_.isListedWord(best.segments[best.segments.size() - 2].keys) &&
        !englishLexicon_.isListedWord(decoderKeys_);
    // A space can finish Chinese or separate English words. Preserve a
    // complete listed terminal word when rescoring would take its ending
    // (e.g. new-comer -> new-come plus a first tone).
    const bool allowFirstTone = !intactEnglishWord && (hadChinese || listedPrefix ||
        (numericStart && decoderPrior_ == DecodeLanguage::Chinese && (!decoderWordBoundary_ || decoderChineseBoundary_)));
    if (!consumesTone || allowFirstTone) {
      decoderKeys_ += ' ';
      decoderChoices_ = std::move(boundaryChoices);
    }
  }
  const bool appendedSpace = space && !decoderKeys_.empty() && decoderKeys_.back() == ' ';
  auto chosen = decoderChoices_.at(std::min(decoderIndex_, decoderChoices_.size() - 1));
  auto language = DecodeLanguage::English;
  for (auto it = chosen.segments.rbegin(); it != chosen.segments.rend(); ++it) {
    if (it->language != DecodeLanguage::Separator) { language = it->language; break; }
  }
  const bool onlyChinese = !chosen.segments.empty() &&
      std::all_of(chosen.segments.begin(), chosen.segments.end(), [](const auto &segment) {
        return segment.language == DecodeLanguage::Chinese ||
               (segment.language == DecodeLanguage::Separator && segment.keys == " ");
      });
  if (!raw && onlyChinese && !decoderMenuVisible_) {
    manualLanguage_ = DecodeLanguage::Neutral;
    auto *entry = instance_->inputMethodEntry(ic);
    if (!entry) return;
    decoderSelectionRaw_ = decoderKeys_;
    decoderSelectionPrefix_ = decoderFrozenPrefix_ + safeMixedChewing_buffer_String(context_.get());
    english_.clear();
    for (const auto &segment : chosen.segments)
      if (segment.language == DecodeLanguage::Chinese) english_ += segment.keys;
    decoderKeys_.clear(); decoderChoices_.clear();
    replayEnglish(*entry, ic);
    decoderPrior_ = DecodeLanguage::Chinese;
    decoderWordBoundary_ = false;
    const bool literalSpace = space && !chosen.segments.empty() &&
        chosen.segments.back().language == DecodeLanguage::Separator;
    if (literalSpace) {
      std::string text = decoderFrozenPrefix_;
      if (chewing_commit_preedit_buf(context_.get()) != 0) return;
      text += safeMixedChewing_commit_String(context_.get());
      InputContextEvent resetEvent(ic, EventType::InputContextReset); doReset(resetEvent, false);
      decoderPrior_ = DecodeLanguage::Chinese; decoderWordBoundary_ = true;
      ic->commitString(text + " "); updateUI(ic); return;
    }
    if (!space) {
      KeyEvent enter(ic, Key(FcitxKey_Return));
      replaying_ = true; keyEvent(*entry, enter); replaying_ = false;
    }
    updateUI(ic);
    return;
  }
  std::string automaticWord;
  if (confirm && !raw && decoderIndex_ == 0 && manualLanguage_ == DecodeLanguage::Neutral &&
      !decoderMenuVisible_ && decoderFrozenPrefix_.empty() && !chewing_buffer_Check(context_.get()) &&
      !chosen.segments.empty() && std::all_of(chosen.segments.begin(),chosen.segments.end(),[](const auto &s) {
        return s.language == DecodeLanguage::English || (s.language == DecodeLanguage::Separator && s.keys == " ");
      })) {
    automaticWord = chosen.text();
    while (!automaticWord.empty() && automaticWord.back() == ' ') automaticWord.pop_back();
  }
  std::string text = raw ? decoderKeys_ : chosen.text();
  if (space && language == DecodeLanguage::Chinese && appendedSpace &&
      !chosen.segments.empty() && chosen.segments.back().language == DecodeLanguage::Separator &&
      !text.empty() && text.back() == ' ') text.pop_back();
  if (space && !appendedSpace && language != DecodeLanguage::Chinese) text += ' ';
  std::string prefix;
  if (chewing_buffer_Check(context_.get())) {
    if (chewing_commit_preedit_buf(context_.get()) != 0) return;
    prefix = safeMixedChewing_commit_String(context_.get());
  }
  text = decoderFrozenPrefix_ + prefix + text;
  std::string lastEnglish;
  for (const auto &segment : chosen.segments)
    if (segment.language == DecodeLanguage::English) lastEnglish = segment.text;
  const bool carriedEnglish = decoderPrior_ == DecodeLanguage::English && decoderEnglishStrong_ &&
      decoder_->numberLiteral(lastEnglish);
  const bool strongEnglish = carriedEnglish || raw || manualLanguage_ == DecodeLanguage::English ||
      englishLexicon_.isListedWord(lastEnglish) ||
      (!lastEnglish.empty() && lastEnglish.front() >= 'A' && lastEnglish.front() <= 'Z');
  // Match native Chewing: publish the commit before clearing client preedit.
  InputContextEvent resetEvent(ic, EventType::InputContextReset);
  doReset(resetEvent, false);
  decoderEnglishStrong_ = strongEnglish;
  decoderPrior_ = raw || language != DecodeLanguage::Chinese ? DecodeLanguage::English : DecodeLanguage::Chinese;
  decoderWordBoundary_ = space && language != DecodeLanguage::Chinese;
  if (decoderPrior_ == DecodeLanguage::English) englishContext_.english(text);
  else englishContext_.clear();
  ic->commitString(text);
  if (!automaticWord.empty()) learnAutomaticEnglish(automaticWord);
  updateUI(ic);
}

bool MixedChewingEngine::handleDecodedKey(const InputMethodEntry &entry, KeyEvent &event) {
  auto *ic = event.inputContext();
  const auto key = event.key();
  const bool supported = *config_.Layout == MixedChewingLayout::Default || *config_.Layout == MixedChewingLayout::Hsu;
  if ((!*config_.ExperimentalMixedDecoder && decoderKeys_.empty()) || !supported || decoderNative_) return false;
  if (!english_.empty() || !punctuationPrefix_.empty() || choosingLanguage_) return false;
  const auto unicodeKey = Key::keySymToUnicode(key.sym());
  const bool chinesePunctuation = (unicodeKey >= 0x3000 && unicodeKey <= 0x303f) ||
      (unicodeKey >= 0xff01 && unicodeKey <= 0xff0f) ||
      (unicodeKey >= 0xff1a && unicodeKey <= 0xff20) ||
      (unicodeKey >= 0xff3b && unicodeKey <= 0xff40) ||
      (unicodeKey >= 0xff5b && unicodeKey <= 0xff65);
  if (chinesePunctuation && !key.hasModifier()) {
    if (!decoderKeys_.empty()) commitDecoded(ic);
    if (chewing_bopomofo_Check(context_.get())) chewing_handle_Space(context_.get());
    std::string text = decoderFrozenPrefix_;
    chewing_cand_close(context_.get());
    if (chewing_buffer_Check(context_.get())) {
      if (chewing_commit_preedit_buf(context_.get()) != 0) return false;
      text += safeMixedChewing_commit_String(context_.get());
    }
    text += safeMixedChewing_bopomofo_String(context_.get());
    text += Key::keySymToUTF8(key.sym());
    InputContextEvent resetEvent(ic, EventType::InputContextReset); doReset(resetEvent, false);
    decoderPrior_ = DecodeLanguage::Chinese;
    decoderWordBoundary_ = true; decoderChineseBoundary_ = true;
    ic->commitString(text); updateUI(ic); event.filterAndAccept(); return true;
  }
  if (!decoderSelectionRaw_.empty() && key.check(FcitxKey_Return, KeyState::Ctrl)) {
    auto text = decoderSelectionPrefix_ + decoderSelectionRaw_ + decoderKeys_;
    InputContextEvent resetEvent(ic, EventType::InputContextReset); doReset(resetEvent, false);
    decoderPrior_ = DecodeLanguage::English; decoderEnglishStrong_ = true;
    ic->commitString(text); updateUI(ic); event.filterAndAccept(); return true;
  }
  if ((!decoderSelectionRaw_.empty() || !decoderFrozenPrefix_.empty()) && key.check(FcitxKey_Escape)) {
    InputContextEvent resetEvent(ic, EventType::InputContextReset); doReset(resetEvent, false);
    updateUI(ic); event.filterAndAccept(); return true;
  }
  if (decoderKeys_.empty() && !decoderFrozenPrefix_.empty() &&
      !chewing_buffer_Check(context_.get()) && !chewing_bopomofo_Check(context_.get())) {
    if (key.check(FcitxKey_Return) || key.check(FcitxKey_space)) {
      auto text = decoderFrozenPrefix_ + (key.check(FcitxKey_space) ? " " : "");
      InputContextEvent resetEvent(ic, EventType::InputContextReset); doReset(resetEvent, false);
      ic->commitString(text); updateUI(ic); event.filterAndAccept(); return true;
    }
    if (key.check(FcitxKey_BackSpace)) {
      auto end = decoderFrozenPrefix_.size() - 1;
      while (end && (static_cast<unsigned char>(decoderFrozenPrefix_[end]) & 0xc0) == 0x80) --end;
      decoderFrozenPrefix_.resize(end);
      decoderSelectionRaw_.clear(); decoderSelectionPrefix_.clear();
      updateUI(ic); event.filterAndAccept(); return true;
    }
  }
  if (!decoderKeys_.empty() && key.check(FcitxKey_Down, KeyState::Shift) && candidateGridSupported()) {
    if (!decoderMenuVisible_) expandDecodedCandidates();
    candidateGrid_ = !decoderMenuVisible_ || !candidateGrid_;
    decoderMenuVisible_ = true;
    updateUI(ic); event.filterAndAccept(); return true;
  }
  if (decoderMenuVisible_ && !decoderChoices_.empty()) {
    if (candidateGrid_ && (key.check(FcitxKey_Left) || key.check(FcitxKey_Right) ||
        key.check(FcitxKey_Up) || key.check(FcitxKey_Down))) {
      const int horizontal = key.check(FcitxKey_Right) ? 1 : key.check(FcitxKey_Left) ? -1 : 0;
      const int vertical = key.check(FcitxKey_Down) ? 1 : key.check(FcitxKey_Up) ? -1 : 0;
      decoderIndex_ = moveGridCell(decoderIndex_, decoderChoices_.size(), horizontal, vertical);
      updateUI(ic); event.filterAndAccept(); return true;
    }
    if (key.check(FcitxKey_Page_Up) || key.check(FcitxKey_Page_Down) ||
        key.check(FcitxKey_Left) || key.check(FcitxKey_Right)) {
      const size_t pageSize = candidatePageSize();
      const size_t page = decoderIndex_ / pageSize, last = (decoderChoices_.size() - 1) / pageSize;
      decoderIndex_ = ((key.check(FcitxKey_Page_Down) || key.check(FcitxKey_Right)) ? std::min(page + 1, last) : (page ? page - 1 : 0)) * pageSize;
      updateUI(ic); event.filterAndAccept(); return true;
    }
    const auto selectionKeys = candidateSelectionKeys();
    const int offset = key.keyListIndex(selectionKeys);
    if (offset >= 0) {
      const size_t index = (decoderIndex_ / candidatePageSize()) * candidatePageSize() + offset;
      if (index < decoderChoices_.size()) chooseDecoded(ic, index);
      event.filterAndAccept(); return true;
    }
  }
  if (key.check(FcitxKey_BackSpace) || key.check(FcitxKey_Delete) || key.isCursorMove()) {
    decoderLiveChinese_ = false;
    // Moving the caret does not change the source keys. Actual editing
    // invalidates them, so an English alternative can never use stale input.
    if (!key.isCursorMove()) {
      decoderSelectionRaw_.clear(); decoderSelectionPrefix_.clear();
    }
  }
  if (!decoderKeys_.empty() &&
      (key.check(FcitxKey_Up, KeyState::Shift) || key.check(FcitxKey_Down, KeyState::Shift))) {
    if (!decoderMenuVisible_) expandDecodedCandidates();
    const auto count = decoderChoices_.size();
    const bool alreadyVisible = decoderMenuVisible_;
    decoderMenuVisible_ = true;
    if (alreadyVisible)
      decoderIndex_ = (decoderIndex_ + (key.check(FcitxKey_Down, KeyState::Shift) ? 1 : count - 1)) % count;
    updateUI(ic); event.filterAndAccept(); return true;
  }
  if (chewing_bopomofo_Check(context_.get()) ||
      chewing_cursor_Current(context_.get()) != chewing_buffer_Len(context_.get())) return false;
  if (decoderKeys_.empty() && chewing_buffer_Check(context_.get()) &&
      (key.check(FcitxKey_Return) || key.check(FcitxKey_KP_Enter) ||
       key.check(FcitxKey_BackSpace) || key.isCursorMove())) return false;
  if (decoderKeys_.empty() && ic->inputPanel().candidateList()) return false;
  if (!english_.empty() || !punctuationPrefix_.empty() || choosingLanguage_) return false;
  if (key.isModifier()) return false;
  if (key.check(FcitxKey_Return, KeyState::Ctrl) || key.check(FcitxKey_KP_Enter, KeyState::Ctrl)) {
    if (!decoderKeys_.empty()) { commitDecoded(ic, false, true); event.filterAndAccept(); return true; }
    return false;
  }
  if (key.hasModifier() && !key.isSimple()) {
    if (!decoderKeys_.empty()) commitDecoded(ic);
    decoderPrior_ = DecodeLanguage::Neutral;
    return false;
  }
  if (key.check(FcitxKey_Tab)) {
    if (!decoderKeys_.empty()) {
      english_ = std::exchange(decoderKeys_, {});
      decoderChoices_.clear();
      replayEnglish(entry, ic);
    }
    decoderPrior_ = DecodeLanguage::Chinese;
    englishContext_.clear();
    decoderNative_ = true;
    updateUI(ic); event.filterAndAccept(); return true;
  }
  if (key.check(FcitxKey_Escape)) {
    InputContextEvent resetEvent(ic, EventType::InputContextReset); doReset(resetEvent, false);
    updateUI(ic); event.filterAndAccept(); return true;
  }
  if (key.check(FcitxKey_BackSpace)) {
    if (decoderKeys_.empty()) { decoderPrior_ = DecodeLanguage::Neutral; return false; }
    manualPreferenceKey_.clear();
    decoderKeys_.pop_back();
    if (decoderKeys_.empty()) {
      decoderChoices_.clear(); manualLanguage_ = DecodeLanguage::Neutral; rankedLanguage_ = DecodeLanguage::Neutral;
    } else updateDecoded();
    updateUI(ic); event.filterAndAccept(); return true;
  }
  if (!decoderKeys_.empty() && (key.check(FcitxKey_Up) || key.check(FcitxKey_Down))) {
    const auto &best = decoderChoices_.front().segments;
    const bool literalBest = !best.empty() &&
        (best.back().language == DecodeLanguage::English ||
         best.back().language == DecodeLanguage::Pending);
    // Ambiguous literal input should offer English and Chinese together,
    // rather than silently force native Chinese when opening the menu.
    if (!literalBest && !decoderMenuVisible_ && openDecodedChinese(entry, ic)) {
      event.filterAndAccept(); return true;
    }
    if (!decoderMenuVisible_) expandDecodedCandidates();
    const auto count = decoderChoices_.size();
    const bool alreadyVisible = decoderMenuVisible_;
    decoderMenuVisible_ = true;
    if (alreadyVisible)
      decoderIndex_ = (decoderIndex_ + (key.check(FcitxKey_Down) ? 1 : count - 1)) % count;
    updateUI(ic); event.filterAndAccept(); return true;
  }
  if (key.check(FcitxKey_Return) || key.check(FcitxKey_KP_Enter)) {
    if (decoderKeys_.empty()) {
      decoderPrior_ = decoderChineseBoundary_ ? DecodeLanguage::Chinese : DecodeLanguage::Neutral;
      return false;
    }
    if (decoderMenuVisible_) chooseDecoded(ic, decoderIndex_);
    else commitDecoded(ic, false, false, true);
    event.filterAndAccept(); return true;
  }
  if (!decoderKeys_.empty() && key.check(FcitxKey_Right)) {
    const auto &segments = decoderChoices_[decoderIndex_].segments;
    const bool literal = !segments.empty() && decodedPhoneticPreview().empty() &&
        std::all_of(segments.begin(), segments.end(), [](const auto &segment) {
          return segment.language == DecodeLanguage::English || segment.language == DecodeLanguage::Raw;
        });
    // Let the client move after committing Latin text. Chinese keeps its
    // right-edge guard so navigation cannot accidentally end composition.
    if (literal) {
      commitDecoded(ic); committedPrior_ = decoderPrior_ = DecodeLanguage::Neutral;
      if (decoder_) decoder_->clearSentenceContext();
      return false;
    }
    event.filterAndAccept(); return true;
  }
  if (!decoderKeys_.empty() && key.isCursorMove()) {
    const auto &segments = decoderChoices_[decoderIndex_].segments;
    const bool hasChinese = !decodedPhoneticPreview().empty() || std::any_of(segments.begin(), segments.end(), [](const auto &segment) {
      return segment.language == DecodeLanguage::Chinese || segment.language == DecodeLanguage::Pending;
    });
    if (hasChinese && openDecodedChinese(entry, ic, false)) {
      KeyEvent move(ic, key);
      replaying_ = true; keyEvent(entry, move); replaying_ = false;
      updateUI(ic); event.filterAndAccept(); return true;
    }
    commitDecoded(ic); committedPrior_ = decoderPrior_ = DecodeLanguage::Neutral;
    if (decoder_) decoder_->clearSentenceContext();
    return false;
  }
  if (!decoderKeys_.empty() && key.check(FcitxKey_Delete)) { event.filterAndAccept(); return true; }
  if (key.isSimple() && key.sym() >= 0x20 && key.sym() <= 0x7e) {
    if (key.check(FcitxKey_space) && decoderKeys_.empty() && chewing_buffer_Check(context_.get())) {
      std::string text = decoderFrozenPrefix_;
      if (chewing_commit_preedit_buf(context_.get()) != 0) return false;
      text += safeMixedChewing_commit_String(context_.get());
      InputContextEvent resetEvent(ic, EventType::InputContextReset); doReset(resetEvent, false);
      decoderPrior_ = DecodeLanguage::Chinese; decoderWordBoundary_ = true;
      ic->commitString(text + " "); updateUI(ic);
    } else if (key.check(FcitxKey_space) && decoderKeys_.empty()) {
      ic->commitString(" ");
      decoderWordBoundary_ = true;
      decoderChineseBoundary_ = false;
    } else if (key.check(FcitxKey_space)) {
      if (!decoderMenuVisible_ || !retainDecodedChinese(ic, decoderChoices_[decoderIndex_]))
        commitDecoded(ic, true, false, true);
    }
    else {
      manualPreferenceKey_.clear();
      if (!decoderLiveChinese_) {
        decoderSelectionRaw_.clear(); decoderSelectionPrefix_.clear();
      }
      decoderKeys_ += static_cast<char>(key.sym());
      updateDecoded();
      const auto &segments = decoderChoices_.front().segments;
      const bool completedChinese = !segments.empty() &&
          std::all_of(segments.begin(), segments.end(), [](const auto &segment) {
            return segment.language == DecodeLanguage::Chinese;
          });
      // Resolve confirmed Chinese into the editable native composition before
      // Enter. Its context and manually selected phrases then remain intact.
      // Keep short ambiguous Latin sequences in the decoder until more evidence.
      if (completedChinese &&
          (segments.size() >= 2 || chewing_buffer_Check(context_.get())) &&
          !englishLexicon_.isPrefix(decoderKeys_) &&
          std::none_of(segments.begin(), segments.end(), [&](const auto &segment) {
            return englishLexicon_.isPrefix(segment.keys);
          }) &&
          decoderPrior_ != DecodeLanguage::English) {
        if (openDecodedChinese(entry, ic, false)) decoderLiveChinese_ = true;
      }
      updateUI(ic);
    }
    event.filterAndAccept(); return true;
  }
  if (!decoderKeys_.empty()) commitDecoded(ic);
  const auto unicode = Key::keySymToUnicode(key.sym());
  decoderChineseBoundary_ = (unicode >= 0x3000 && unicode <= 0x303f) ||
      (unicode >= 0xff00 && unicode <= 0xffef);
  decoderPrior_ = decoderChineseBoundary_ ? DecodeLanguage::Chinese : DecodeLanguage::Neutral;
  decoderWordBoundary_ = true;
  return false;
}

bool MixedChewingEngine::handleMixedKey(const InputMethodEntry &entry, KeyEvent &event) {
  auto *ic = event.inputContext();
  const auto key = event.key();
  const auto sym = key.sym();
  const bool freeLatin = *config_.Layout == MixedChewingLayout::Default ||
      *config_.Layout == MixedChewingLayout::Hsu;
  const bool letter = key.isSimple() && ((sym >= 'a' && sym <= 'z') || (sym >= 'A' && sym <= 'Z'));
  // Tab also ends English context before a digit/punctuation-led Chinese syllable.
  if (key.check(FcitxKey_Tab)) {
    englishContext_.clear();
    if (english_.empty() && punctuationPrefix_.empty() && !choosingLanguage_ &&
        !chewing_bopomofo_Check(context_.get()) &&
        !chewing_buffer_Check(context_.get()) && !ic->inputPanel().candidateList()) {
      event.filterAndAccept();
      return true;
    }
  }
  // Modifier-only events and application shortcuts do not decide language.
  if (key.isModifier()) return false;
  if (key.hasModifier() && !key.isSimple() && !key.check(FcitxKey_space, KeyState::Shift)) {
    if (changesClientText(key)) {
      englishContext_.clear();
    }
    return false;
  }
  if (!choosingLanguage_ && key.isCursorMove() && !english_.empty() &&
      (englishLexicon_.isWord(english_) || freeLatin)) {
    if (commitEnglish(ic, "")) { englishContext_.clear(); return false; }
  }
  if (english_.empty() && punctuationPrefix_.empty() &&
      (key.isCursorMove() || key.check(FcitxKey_BackSpace) || key.check(FcitxKey_Delete) ||
       key.check(FcitxKey_Return) || key.check(FcitxKey_KP_Enter))) {
    englishContext_.clear();
  }
  if (!english_.empty() && key.check(FcitxKey_Delete)) return false;
  if (english_.empty() && !punctuationPrefix_.empty()) {
    if (key.check(FcitxKey_BackSpace)) {
      punctuationPrefix_.pop_back(); updateUI(ic); event.filterAndAccept(); return true;
    }
    if (key.check(FcitxKey_Escape)) {
      punctuationPrefix_.clear(); updateUI(ic); event.filterAndAccept(); return true;
    }
    if (key.check(FcitxKey_Tab)) {
      replayEnglish(entry, ic); event.filterAndAccept(); return true;
    }
  }
  if (choosingLanguage_) {
    if (key.check(FcitxKey_1) || key.check(FcitxKey_Tab)) {
      chooseLanguage(ic, false); event.filterAndAccept(); return true;
    }
    if (key.check(FcitxKey_2)) {
      chooseLanguage(ic, true); event.filterAndAccept(); return true;
    }
    if (key.check(FcitxKey_Left) || key.check(FcitxKey_Up) ||
        key.check(FcitxKey_Right) || key.check(FcitxKey_Down)) {
      languageCursor_ = 1 - languageCursor_; updateUI(ic);
      event.filterAndAccept(); return true;
    }
    if (key.check(FcitxKey_Return) || key.check(FcitxKey_KP_Enter) || key.check(FcitxKey_space)) {
      const auto list = ic->inputPanel().candidateList();
      const int cursor = list ? list->cursorIndex() : languageCursor_;
      chooseLanguage(ic, cursor == 1); event.filterAndAccept(); return true;
    }
    choosingLanguage_ = false;
    choiceEnding_.clear();
  }
  const bool noChinese = !chewing_bopomofo_Check(context_.get()) &&
      !chewing_buffer_Check(context_.get()) && !ic->inputPanel().candidateList();
  if (english_.empty()) {
    if (key.isSimple() && !letter && noChinese) {
      const bool ascii = sym >= 0x20 && sym <= 0x7e;
      if (ascii && englishContext_.active()) {
        ic->commitString(std::string(1, static_cast<char>(sym)));
        event.filterAndAccept(); return true;
      }
      const bool opening = sym == '[' || sym == '(' || sym == '{' || sym == '"' || sym == '\'';
      if (opening) {
        punctuationPrefix_ += static_cast<char>(sym);
        updateUI(ic); event.filterAndAccept(); return true;
      }
    }
    if (!letter || chewing_bopomofo_Check(context_.get()) ||
        ic->inputPanel().candidateList() ||
        chewing_cursor_Current(context_.get()) != chewing_buffer_Len(context_.get())) {
      return false;
    }
    if (!freeLatin && !englishLexicon_.isPrefix(std::string(1, static_cast<char>(sym)))) {
      if (!punctuationPrefix_.empty()) replayEnglish(entry, ic);
      return false;
    }
  }
  // Standard Zhuyin uses digits for both phonemes and tones. Only an
  // unambiguous Latin sequence (or an explicit capital) may claim a digit.
  // Plausible lowercase syllables such as su3 / ji3 / sup3 stay native.
  const bool standardLayout = *config_.Layout == MixedChewingLayout::Default;
  const bool capitalized = !english_.empty() && english_.front() >= 'A' && english_.front() <= 'Z';
  const bool identifierStarted = english_.find_first_of("0123456789") != std::string::npos;
  const bool standardIdentifier = standardLayout && !english_.empty() &&
      (identifierStarted || capitalized ||
       !standardZhuyinSyllable(english_));
  // A digit can extend an English preedit, never an active native candidate list.
  const bool hsuLayout = *config_.Layout == MixedChewingLayout::Hsu ||
      *config_.Layout == MixedChewingLayout::DvorakHsu;
  const bool digit = (hsuLayout || standardIdentifier) && !english_.empty() && key.isSimple() && sym >= '0' && sym <= '9';
  const bool apostrophe = !english_.empty() && key.check(FcitxKey_apostrophe) &&
      (freeLatin || englishLexicon_.isPrefix(english_ + "'"));
  if (letter || apostrophe || digit) {
    english_ += static_cast<char>(sym);
    if (!freeLatin && !englishLexicon_.isPrefix(english_)) replayEnglish(entry, ic);
    else updateUI(ic);
    event.filterAndAccept(); return true;
  }
  if (key.check(FcitxKey_BackSpace)) {
    if (!english_.empty()) english_.pop_back();
    else if (!punctuationPrefix_.empty()) punctuationPrefix_.pop_back();
    updateUI(ic); event.filterAndAccept(); return true;
  }
  if (key.check(FcitxKey_Escape)) {
    english_.clear(); punctuationPrefix_.clear();
    updateUI(ic); event.filterAndAccept(); return true;
  }
  if (key.check(FcitxKey_Tab)) {
    replayEnglish(entry, ic); event.filterAndAccept(); return true;
  }
  // A trailing apostrophe can close a quote rather than begin a possessive.
  if (!english_.empty() && english_.back() == '\'' && !letter &&
      englishLexicon_.isWord(english_.substr(0, english_.size() - 1))) {
    english_.pop_back();
    if (commitEnglish(ic, "'")) {
      return handleMixedKey(entry, event);
    }
  }
  if (standardLayout && !english_.empty() &&
      !capitalized && !englishContext_.active() && key.isSimple() &&
      standardZhuyinSyllable(english_ + static_cast<char>(sym)) &&
      (sym == ',' || sym == '.' || sym == ';' || sym == '/' || sym == '-')) {
    replayEnglish(entry, ic);
    return false;
  }
  const bool punctuation = key.isSimple() && sym >= 0x21 && sym <= 0x7e &&
      !((sym >= 'a' && sym <= 'z') || (sym >= 'A' && sym <= 'Z') || (sym >= '0' && sym <= '9'));
  if ((key.check(FcitxKey_space) || key.check(FcitxKey_Return) ||
       key.check(FcitxKey_KP_Enter) || punctuation) &&
      !english_.empty() && (freeLatin || englishLexicon_.isWord(english_))) {
    const auto ending = key.check(FcitxKey_space) ? std::string(" ") :
        (punctuation ? std::string(1, static_cast<char>(sym)) : std::string{});
    if (englishLexicon_.isExcluded(english_) ||
        (!(englishLexicon_.isWord(english_) && englishContext_.preferEnglish(english_)) &&
         !(freeLatin && (englishContext_.active() || capitalized)))) {
      choosingLanguage_ = true; choiceEnding_ = ending; languageCursor_ = 0;
      updateUI(ic); event.filterAndAccept(); return true;
    }
    if (commitEnglish(ic, ending)) { event.filterAndAccept(); return true; }
  }
  if (!english_.empty() || !punctuationPrefix_.empty()) replayEnglish(entry, ic);
  return false;
}

std::string MixedChewingEngine::preferenceKey(const std::string &keys) const {
  if (!decoder_ || keys.empty() || keys.size() > 8) return {};
  const bool standard = *config_.Layout == MixedChewingLayout::Default;
  if (!standard && *config_.Layout != MixedChewingLayout::Hsu) return {};
  if (!std::all_of(keys.begin(), keys.end(), [standard](char c) {
        return (c >= 'a' && c <= 'z') || (standard &&
            ((c >= '0' && c <= '9') || std::string_view(",.;/-").find(c) != std::string_view::npos));
      })) return {};
  if (decoder_->completedChineseKeys(keys).empty()) return {};
  return std::to_string(static_cast<int>(*config_.Layout)) + ":" +
      std::to_string(static_cast<int>(decoderPrior_)) + ":" +
      (decoderWordBoundary_ ? "1:" : "0:") + keys;
}

void MixedChewingEngine::learnConfirmedLanguage() {
  auto key = manualPreferenceKey_;
  auto language = manualLanguage_;
  if (key.empty() && decoderMenuVisible_ && !decoderChoices_.empty()) {
    const auto &segments = decoderChoices_[decoderIndex_].segments;
    if (!segments.empty()) {
      language = segments.front().language;
      if ((language == DecodeLanguage::Chinese || language == DecodeLanguage::English) &&
          std::all_of(segments.begin(), segments.end(), [language](const auto &s) {
            return s.language == language;
          })) key = preferenceKey(decoderKeys_);
    }
  }
  if (*config_.LearnLanguagePreferences && !key.empty() &&
      language != DecodeLanguage::Neutral)
    languagePreferences_.record(key, language == DecodeLanguage::Chinese);
  manualPreferenceKey_.clear();
}

void MixedChewingEngine::learnAutomaticEnglish(const std::string &word) {
  if (!*config_.LearnLanguagePreferences || !*config_.UsePersonalDictionary || !decoder_ ||
      word.size() < 3 || word.size() > 48 || englishLexicon_.isListedWord(word) ||
      englishLexicon_.isExcluded(word) || !std::all_of(word.begin(),word.end(),[](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
      })) return;
  const auto root = EnglishLexicon::configRoot(); if (root.empty()) return;
  personalDictionary_.load(root / "mixed-chewing/personal-terms.tsv");
  const auto normalized = PersonalDictionary::lower(word);
  if (personalDictionary_.blockedAutomatic(word) || decoder_->chineseSequence(normalized) ||
      !decoder_->completedChineseKeys(normalized).empty()) return;
  // Automatic vocabulary is shared. A word that is unambiguous in one
  // layout must not silently replace valid Chinese in the other layout.
  if (!learningProbe_) {
    try { learningProbe_ = std::make_unique<MixedDecoder>(getChewingContext("learning-probe.dat"),englishLexicon_); }
    catch (const std::exception &) { return; } // Learning failure must not interrupt typing.
  }
  learningProbe_->layout(*config_.Layout != MixedChewingLayout::Hsu);
  if (learningProbe_->chineseSequence(normalized) || !learningProbe_->completedChineseKeys(normalized).empty()) return;
  const auto key = "auto-english:" + normalized;
  if (!automaticWordCounts_.record(key,true) || automaticWordCounts_.preference(key) < 1) return;
  if (!personalDictionary_.change('A',word,{},false)) return;
  decoderEnglishStrong_ = true;
  englishLexicon_.reload(root,*config_.UsePersonalDictionary,*config_.LearnLanguagePreferences);
  refreshPersonalDictionary();
}

bool MixedChewingEngine::reverseDecodedLanguage(KeyEvent &event) {
  if (!*config_.ExperimentalMixedDecoder || !event.key().check(FcitxKey_Return, KeyStates(KeyState::Ctrl) | KeyState::Shift)) return false;
  if (!pendingPunctuation_.empty()) { event.filterAndAccept(); return true; }
  if (decoderKeys_.empty() && !decoderSelectionRaw_.empty()) {
    const auto rendered = decoderFrozenPrefix_ + safeMixedChewing_buffer_String(context_.get());
    const auto prefixLength = utf8::lengthValidated(decoderSelectionPrefix_);
    if (prefixLength >= utf8::lengthValidated(rendered)) { event.filterAndAccept(); return true; }
    const auto prefixBytes = utf8::ncharByteLength(rendered.begin(), prefixLength);
    decoderKeys_ = std::exchange(decoderSelectionRaw_, {});
    manualPreferenceKey_ = preferenceKey(decoderKeys_);
    reversalKeys_ = decoderKeys_;
    auto completed = decoder_->completedChineseKeys(decoderKeys_);
    reversalChineseChoice_ = DecodeAnalysis{1000, {{completed.empty() ? decoderKeys_ : completed,
        rendered.substr(prefixBytes), DecodeLanguage::Chinese}}};
    decoderFrozenPrefix_ = rendered.substr(0, prefixBytes);
    decoderSelectionPrefix_.clear();
    chewing_Reset(context_.get());
    manualLanguage_ = DecodeLanguage::English;
    decoderNative_ = false;
    updateDecoded(); updateUI(event.inputContext());
    event.filterAndAccept(); return true;
  }
  if (!decoderKeys_.empty() && !decoderChoices_.empty()) {
    if (manualPreferenceKey_.empty()) manualPreferenceKey_ = preferenceKey(decoderKeys_);
    const auto &segments = decoderChoices_[decoderIndex_].segments;
    const bool chinese = rankedLanguage_ == DecodeLanguage::Chinese ||
        !decodedPhoneticPreview().empty() ||
        std::any_of(segments.begin(), segments.end(), [](const auto &s) { return s.language == DecodeLanguage::Chinese; });
    if (chinese) {
      if (std::any_of(segments.begin(), segments.end(), [](const auto &segment) {
          return segment.language == DecodeLanguage::Chinese;
      })) {
        reversalKeys_ = decoderKeys_;
        reversalChineseChoice_ = decoderChoices_[decoderIndex_];
      }
      manualLanguage_ = DecodeLanguage::English;
    } else if ((reversalChineseChoice_ && reversalKeys_ == decoderKeys_) || !decoder_->firstToneText(decoderKeys_).empty()) manualLanguage_ = DecodeLanguage::Chinese;
    else manualLanguage_ = DecodeLanguage::English;
    updateDecoded(); updateUI(event.inputContext());
  }
  event.filterAndAccept();
  return true;
}

bool MixedChewingEngine::insertNativePunctuation(const std::string &text) {
  auto *ctx = context_.get();
  if (text.size() == 1) {
    const auto mode = chewing_get_ChiEngMode(ctx), shape = chewing_get_ShapeMode(ctx);
    chewing_set_ChiEngMode(ctx, SYMBOL_MODE); chewing_set_ShapeMode(ctx, HALFSHAPE_MODE);
    chewing_handle_Default(ctx, static_cast<unsigned char>(text[0]));
    chewing_set_ChiEngMode(ctx, mode); chewing_set_ShapeMode(ctx, shape);
  } else {
    chewing_handle_Default(ctx, '`');
    auto find = [&](const std::string &value) {
      chewing_cand_Enumerate(ctx);
      for (int i = 0; chewing_cand_hasNext(ctx); ++i)
        if (const auto *candidate = chewing_cand_String_static(ctx); candidate && value == candidate) return i;
      return -1;
    };
    int category = find("常用符號");
    if (category < 0) { chewing_cand_close(ctx); return false; }
    chewing_cand_choose_by_index(ctx, category);
    int index = find(text);
    if (index < 0) { chewing_cand_close(ctx); return false; }
    chewing_cand_choose_by_index(ctx, index);
  }
  return !chewing_keystroke_CheckIgnore(ctx);
}

void MixedChewingEngine::choosePunctuation(InputContext *ic, size_t index) {
  if (index >= pendingPunctuation_.size()) return;
  const auto text = pendingPunctuation_[index];
  pendingPunctuation_.clear(); punctuationMenu_ = false; punctuationIndex_ = 0;
  decoderPrior_ = text.size() > 1 ? DecodeLanguage::Chinese : DecodeLanguage::English;
  decoderWordBoundary_ = true; decoderChineseBoundary_ = text.size() > 1;
  decoderSelectionRaw_.clear(); decoderSelectionPrefix_.clear();
  if (text.size() > 1 || chewing_buffer_Check(context_.get())) {
    if (!insertNativePunctuation(text)) {
      // A missing custom symbol table must not discard the user's text.
      decoderFrozenPrefix_ += safeMixedChewing_buffer_String(context_.get()) + text;
      chewing_Reset(context_.get());
    }
    if (chewing_commit_Check(context_.get())) commitNativeText(ic, safeMixedChewing_commit_String(context_.get()));
  } else ic->commitString(text);
  updateUI(ic);
}

bool MixedChewingEngine::handlePunctuation(const InputMethodEntry &entry, KeyEvent &event) {
  auto *ic = event.inputContext();
  const auto key = event.key();
  if (*config_.UsePersonalDictionary && pendingPunctuation_.empty() &&
      key.isSimple() && std::string_view("._-'").find(static_cast<char>(key.sym())) != std::string_view::npos &&
      key.sym() < 128 && !decoderKeys_.empty()) {
    for (size_t start = 0; start < decoderKeys_.size(); ++start)
      if (englishLexicon_.isPersonalPrefix(decoderKeys_.substr(start) + static_cast<char>(key.sym()))) return false;
  }
  if (!pendingPunctuation_.empty()) {
    if (key.check(FcitxKey_Escape) || key.check(FcitxKey_BackSpace)) {
      pendingPunctuation_.clear(); punctuationMenu_ = false;
      updateUI(ic); event.filterAndAccept(); return true;
    }
    if (key.check(FcitxKey_Down) || key.check(FcitxKey_Up)) {
      if (punctuationMenu_) punctuationIndex_ = (punctuationIndex_ +
          (key.check(FcitxKey_Down) ? 1 : pendingPunctuation_.size() - 1)) % pendingPunctuation_.size();
      punctuationMenu_ = true;
      updateUI(ic); event.filterAndAccept(); return true;
    }
    if (punctuationMenu_ && key.isSimple() && key.sym() >= '1' &&
        key.sym() < '1' + pendingPunctuation_.size()) {
      choosePunctuation(ic, key.sym() - '1'); event.filterAndAccept(); return true;
    }
    if (key.check(FcitxKey_Return) || key.check(FcitxKey_KP_Enter)) {
      choosePunctuation(ic, punctuationIndex_); event.filterAndAccept(); return true;
    }
    choosePunctuation(ic, punctuationIndex_);
  }
  if (*config_.ExperimentalMixedDecoder && decoder_ && !decoderChoices_.empty() && key.isSimple() &&
      !decoderChoices_[decoderIndex_].segments.empty()) {
    const auto &tail = decoderChoices_[decoderIndex_].segments.back();
    if (tail.language == DecodeLanguage::Pending &&
        decoder_->continuesPhonetic(tail.keys, static_cast<char>(key.sym()))) return false;
  }
  // A numeric separator belongs to the buffered literal until its next digit
  // or boundary decides; do not split decimals, timestamps, or version parts.
  if (*config_.ExperimentalMixedDecoder && !decoderKeys_.empty() &&
      MixedDecoder::digit(decoderKeys_.back()) && key.isSimple() &&
      (key.sym() == '.' || key.sym() == ',' || key.sym() == ':')) {
    const bool numericTail = !decoderChoices_.empty() && !decoderChoices_[decoderIndex_].segments.empty() &&
        decoderChoices_[decoderIndex_].segments.back().language == DecodeLanguage::English;
    const bool versionPrefix = decoderKeys_.front() == 'v' && decoderKeys_.size() > 1 &&
        std::all_of(decoderKeys_.begin() + 1, decoderKeys_.end(), MixedDecoder::digit);
    const bool digitRun = decoderKeys_.size() >= 2 &&
        MixedDecoder::digit(decoderKeys_[decoderKeys_.size() - 2]);
    if (numericTail || versionPrefix || digitRun) return false;
  }
  // Keep native mode and active phonetic syllables entirely in libchewing.
  if (!*config_.ExperimentalMixedDecoder || replaying_ || decoderNative_ ||
      chewing_bopomofo_Check(context_.get()) || ic->inputPanel().candidateList() ||
      (!decoderKeys_.empty() && !decodedPhoneticPreview().empty()) || !key.isSimple()) return false;
  std::vector<std::string> choices;
  switch (key.sym()) {
  case ',': choices = {",", "，", "、"}; break;
  case '.': choices = {".", "。", "．"}; break;
  case '?': choices = {"?", "？"}; break;
  case '!': choices = {"!", "！"}; break;
  case ';': choices = {";", "；"}; break;
  case ':': choices = {":", "："}; break;
  default: return false;
  }
  // Standard Zhuyin finals also occupy punctuation keys. Check the current
  // syllable, including one after a completed tone or a listed English word.
  if (*config_.Layout == MixedChewingLayout::Default && !decoderKeys_.empty() &&
      (key.sym() == ',' || key.sym() == '.' || key.sym() == ';')) {
    const auto finalKey = static_cast<char>(key.sym());
    const auto syllableStart = decoderKeys_.find_last_of(" 3467") + 1;
    const auto tail = decoderKeys_.substr(syllableStart);
    if (!tail.empty() && decoder_->continuesPhonetic(tail, finalKey)) return false;
    if (!englishLexicon_.isListedWord(tail)) {
      // A consonant and a medial are the longest prefix before a final.
      for (size_t length = 1; length <= 2 && length < tail.size(); ++length) {
        const auto prefix = tail.substr(0, tail.size() - length);
        const bool namePrefix = length == 2 && prefix.size() >= 2 &&
            prefix.front() >= 'A' && prefix.front() <= 'Z' &&
            std::all_of(prefix.begin() + 1, prefix.end(), [](char c) { return c >= 'a' && c <= 'z'; });
        if (decoder_->continuesPhonetic(tail.substr(tail.size() - length), finalKey) &&
            (englishLexicon_.isListedWord(prefix) || namePrefix))
          return false;
      }
    }
  }
  if (!decoderKeys_.empty()) {
    const auto &segments = decoderChoices_[decoderIndex_].segments;
    const bool allChinese = std::all_of(segments.begin(), segments.end(), [](const auto &s) {
      return s.language == DecodeLanguage::Chinese;
    });
    if (allChinese) openDecodedChinese(entry, ic, false);
    else commitDecoded(ic);
  }
  const bool chinese = chewing_buffer_Check(context_.get()) || decoderPrior_ == DecodeLanguage::Chinese;
  pendingPunctuation_ = std::move(choices); punctuationIndex_ = chinese ? 1 : 0;
  punctuationMenu_ = false;
  updateUI(ic); event.filterAndAccept(); return true;
}

bool MixedChewingEngine::terminalContext(InputContext *ic) const {
  const auto flags = ic->capabilityFlags();
  if (flags.test(CapabilityFlag::Terminal)) return true;
  // Some terminal frontends identify the program but omit the Terminal flag.
  const auto &program = ic->program();
  const auto slash = program.find_last_of('/');
  const auto name = program.substr(slash == std::string::npos ? 0 : slash + 1);
  for (const auto *terminal : {"konsole", "org.kde.konsole", "org.kde.konsole.desktop", "gnome-terminal", "gnome-terminal-server",
       "org.gnome.Terminal", "kgx", "org.gnome.Console", "ptyxis", "org.gnome.Ptyxis",
       "kitty", "Alacritty", "alacritty", "foot", "footclient", "xterm", "urxvt",
       "xfce4-terminal", "qterminal", "tilix", "terminator", "wezterm", "wezterm-gui",
       "com.mitchellh.ghostty", "ghostty"}) {
    if (name == terminal) return true;
  }
  return false;
}

bool MixedChewingEngine::directInputContext(InputContext *ic) const {
  const auto flags = ic->capabilityFlags();
  if (flags.test(CapabilityFlag::Password) || flags.test(CapabilityFlag::Sensitive)) return true;
  return *config_.TerminalDirectInput && terminalContext(ic) &&
      terminalChineseContext_.get() != ic;
}

void MixedChewingEngine::keyEvent(const InputMethodEntry &entry,
                                  KeyEvent &keyEvent) {
  if (keyEvent.isRelease()) {
    return;
  }
  auto *ctx = context_.get();
  auto *ic = keyEvent.inputContext();

  if (!replaying_ && *config_.TerminalDirectInput && terminalContext(ic) &&
      keyEvent.key().check(FcitxKey_space, KeyStates(KeyState::Ctrl) | KeyState::Shift)) {
    const auto flags = ic->capabilityFlags();
    const bool enable = terminalChineseContext_.get() != ic &&
        !flags.test(CapabilityFlag::Password) && !flags.test(CapabilityFlag::Sensitive);
    englishContext_.clear();
    doReset(keyEvent);
    terminalChineseContext_ = enable ? ic->watch() : TrackableObjectReference<InputContext>{};
    keyEvent.filterAndAccept();
    updateUI(ic);
    return;
  }
  if (directInputContext(ic)) {
    terminalChineseContext_ = {};
    englishContext_.clear();
    doReset(keyEvent);
    return;
  }
  // Let applications handle mention triggers directly when no composition
  // exists. A bare @ must not become both client text and IME preedit.
  if (!replaying_ && *config_.ExperimentalMixedDecoder && keyEvent.key().isSimple() &&
      keyEvent.key().sym() == '@' && decoderKeys_.empty() && decoderFrozenPrefix_.empty() &&
      english_.empty() && punctuationPrefix_.empty() && pendingPunctuation_.empty() &&
      !chewing_buffer_Check(ctx) && !chewing_bopomofo_Check(ctx)) return;
  if (!replaying_) {
    if (*config_.ExperimentalMixedDecoder && !decoderKeys_.empty() &&
        keyEvent.key().check(FcitxKey_F12, KeyStates(KeyState::Ctrl) | KeyState::Shift)) {
      const auto key = preferenceKey(decoderKeys_);
      if (!key.empty()) {
        languagePreferences_.forget(key);
        manualPreferenceKey_.clear(); manualLanguage_ = DecodeLanguage::Neutral;
        reversalChineseChoice_.reset(); reversalKeys_.clear();
        updateDecoded(); updateUI(ic); keyEvent.filterAndAccept(); return;
      }
    }
    if (handleNativeMenuKey(keyEvent)) return;
    if (reverseDecodedLanguage(keyEvent)) return;
    if (handlePunctuation(entry, keyEvent)) return;
    if (handleDecodedKey(entry, keyEvent)) return;
    // With experimental mixing disabled, all keys go directly to Chewing.
    // Do not fall back to the old English-buffering implementation.
  }
  if (!replaying_ && keyEvent.key().isSimple() && !ic->inputPanel().candidateList()) {
    decoderSelectionRaw_.clear(); decoderSelectionPrefix_.clear();
    manualLanguage_ = DecodeLanguage::Neutral; rankedLanguage_ = DecodeLanguage::Neutral;
    manualPreferenceKey_.clear();
  }
  chewing_set_easySymbolInput(ctx, 0);
  CHEWING_DEBUG() << "KeyEvent: " << keyEvent.key().toString();

  if (handleCandidateKeyEvent(keyEvent)) {
    keyEvent.filterAndAccept();
    return;
  }

  // Libchewing may finish the composition on Right at its end. In mixed
  // editing mode, a horizontal boundary is a stop, not an implicit commit.
  if (*config_.ExperimentalMixedDecoder && chewing_buffer_Check(ctx) &&
      !ic->inputPanel().candidateList() &&
      ((keyEvent.key().check(FcitxKey_Right) &&
        chewing_cursor_Current(ctx) == chewing_buffer_Len(ctx)) ||
       (keyEvent.key().check(FcitxKey_Left) && chewing_cursor_Current(ctx) == 0))) {
    keyEvent.filterAndAccept();
    updateUI(ic);
    return;
  }

  int chewingReturnValue = 0;
  if (keyEvent.key().check(FcitxKey_space)) {
    chewingReturnValue = chewing_handle_Space(ctx);
  } else if (keyEvent.key().check(FcitxKey_Tab)) {
    chewingReturnValue = chewing_handle_Tab(ctx);
  } else if (keyEvent.key().isSimple()) {
    if (keyEvent.rawKey().states().test(KeyState::Shift)) {
      chewing_set_easySymbolInput(ctx, *config_.EasySymbolInput ? 1 : 0);
    }
    int scan_code = keyEvent.key().sym() & 0xff;
    if (*config_.Layout == MixedChewingLayout::HanYuPinYin) {
      auto zuin = safeMixedChewing_bopomofo_String(ctx);
      // Workaround a bug in libchewing fixed in 2017 but never has
      // stable release.
      if (zuin.size() >= 9) {
        keyEvent.filterAndAccept();
        return;
      }
    }
    chewingReturnValue = chewing_handle_Default(ctx, scan_code);
    chewing_set_easySymbolInput(ctx, 0);
  } else if (keyEvent.key().check(FcitxKey_BackSpace)) {
    if ((chewing_buffer_Check(ctx)) == 0 &&
        (chewing_bopomofo_Check(ctx) == 0)) {
      return;
    }
    chewingReturnValue = chewing_handle_Backspace(ctx);
    if ((chewing_buffer_Check(ctx)) == 0 &&
        (chewing_bopomofo_Check(ctx) == 0)) {
      keyEvent.filterAndAccept();
      if (decoderFrozenPrefix_.empty()) reset(entry, keyEvent);
      else updateUI(ic);
      return;
    }
  } else if (keyEvent.key().check(FcitxKey_Escape)) {
    chewingReturnValue = chewing_handle_Esc(ctx);
  } else if (keyEvent.key().check(FcitxKey_Delete)) {
    if ((chewing_buffer_Check(ctx)) == 0 &&
        (chewing_bopomofo_Check(ctx) == 0)) {
      return;
    }
    chewingReturnValue = chewing_handle_Del(ctx);
    if ((chewing_buffer_Check(ctx)) == 0 &&
        (chewing_bopomofo_Check(ctx) == 0)) {
      keyEvent.filterAndAccept();
      if (decoderFrozenPrefix_.empty()) reset(entry, keyEvent);
      else updateUI(ic);
      return;
    }
  } else if (keyEvent.key().check(FcitxKey_Up)) {
    chewingReturnValue = chewing_handle_Up(ctx);
  } else if (keyEvent.key().check(FcitxKey_Down) ||
             (keyEvent.key().check(FcitxKey_Down, KeyState::Shift) &&
              (chewing_buffer_Check(ctx) || chewing_bopomofo_Check(ctx)))) {
    // Chinese may already be in the native buffer after first tone or
    // cursor movement. Keep Shift+Down usable beyond the mixed-key buffer.
    chewingReturnValue = chewing_handle_Down(ctx);
  } else if (keyEvent.key().check(FcitxKey_Page_Down)) {
    chewingReturnValue = chewing_handle_PageDown(ctx);
  } else if (keyEvent.key().check(FcitxKey_Page_Up)) {
    chewingReturnValue = chewing_handle_PageUp(ctx);
  } else if (keyEvent.key().check(FcitxKey_Right)) {
    chewingReturnValue = chewing_handle_Right(ctx);
  } else if (keyEvent.key().check(FcitxKey_Left)) {
    chewingReturnValue = chewing_handle_Left(ctx);
  } else if (keyEvent.key().check(FcitxKey_Home)) {
    chewingReturnValue = chewing_handle_Home(ctx);
  } else if (keyEvent.key().check(FcitxKey_End)) {
    chewingReturnValue = chewing_handle_End(ctx);
  } else if (keyEvent.key().check(FcitxKey_space, KeyState::Shift)) {
    chewingReturnValue = chewing_handle_ShiftSpace(ctx);
  } else if (keyEvent.key().check(FcitxKey_Left, KeyState::Shift)) {
    chewingReturnValue = chewing_handle_ShiftLeft(ctx);
  } else if (keyEvent.key().check(FcitxKey_Right, KeyState::Shift)) {
    chewingReturnValue = chewing_handle_ShiftRight(ctx);
  } else if ((keyEvent.key().check(FcitxKey_Return) ||
              keyEvent.key().check(FcitxKey_KP_Enter))) {
    chewingReturnValue = chewing_handle_Enter(ctx);
  } else if (keyEvent.key().states() == KeyState::Ctrl &&
             Key(keyEvent.key().sym()).isDigit()) {
    chewingReturnValue = chewing_handle_CtrlNum(ctx, keyEvent.key().sym());
  } else {
    // to do: more chewing_handle
    return;
  }

  CHEWING_DEBUG() << "MixedChewing return value: " << chewingReturnValue;
  if (chewing_keystroke_CheckIgnore(ctx)) {
    CHEWING_DEBUG() << "Keystroke ignored";
    return;
  }
  if (chewing_keystroke_CheckAbsorb(ctx)) {
    CHEWING_DEBUG() << "Keystroke absorbed";
    keyEvent.filterAndAccept();
  }
  if (chewing_buffer_Check(ctx) || chewing_bopomofo_Check(ctx) || chewing_commit_Check(ctx)) {
    englishContext_.clear();
  }
  if (chewing_commit_Check(ctx)) {
    if (*config_.ExperimentalMixedDecoder) decoderPrior_ = DecodeLanguage::Chinese;
    keyEvent.filterAndAccept();
    commitNativeText(ic, safeMixedChewing_commit_String(ctx));
  }
  if (*config_.ExperimentalMixedDecoder &&
      keyEvent.key().check(FcitxKey_space) && !chewing_bopomofo_Check(ctx) && chewing_buffer_Check(ctx)) {
    const int inserted = std::max(0, chewing_cursor_Current(ctx) - 1);
    MixedDecoder::repairNativeFallback(ctx, inserted);
  }
  if (keyEvent.key().check(FcitxKey_BackSpace) && !chewing_buffer_Check(ctx) &&
      !chewing_bopomofo_Check(ctx) && decoderKeys_.empty()) decoderPrior_ = DecodeLanguage::Neutral;
  if (decoderNative_ && !chewing_buffer_Check(ctx) && !chewing_bopomofo_Check(ctx)) {
    decoderNative_ = false;
    decoderPrior_ = DecodeLanguage::Chinese;
  }
  updateUI(ic);
}

void MixedChewingEngine::filterKey(const InputMethodEntry & /*entry*/,
                                   KeyEvent &keyEvent) {
  if (keyEvent.isRelease()) {
    return;
  }
  auto *ic = keyEvent.inputContext();
  if (directInputContext(ic)) {
    englishContext_.clear();
    doReset(keyEvent);
    return;
  }
  if (ic->inputPanel().candidateList() &&
      (keyEvent.key().isSimple() || keyEvent.key().isCursorMove() ||
       keyEvent.key().check(FcitxKey_space, KeyState::Shift) ||
       keyEvent.key().check(FcitxKey_Tab) ||
       keyEvent.key().check(FcitxKey_Return, KeyState::Shift))) {
    keyEvent.filterAndAccept();
    return;
  }

  if (decoderKeys_.empty() && english_.empty() && punctuationPrefix_.empty() &&
      decoderFrozenPrefix_.empty() && !chewing_buffer_Check(context_.get()) &&
      !chewing_bopomofo_Check(context_.get())) return;

  if (!ic->inputPanel().candidateList()) {
    // Check if this key will produce something, if so, flush
    if (!keyEvent.key().hasModifier() &&
        Key::keySymToUnicode(keyEvent.key().sym())) {
      flushBuffer(keyEvent);
    }
  }
}

void MixedChewingEngine::updatePreeditImpl(InputContext *ic) {
  if (directInputContext(ic)) return;
  if (!pendingPunctuation_.empty()) {
    const auto buffer = safeMixedChewing_buffer_String(context_.get());
    const auto cursor = utf8::ncharByteLength(buffer.begin(),
        std::min(static_cast<size_t>(chewing_cursor_Current(context_.get())), utf8::lengthValidated(buffer)));
    Text preedit(decoderFrozenPrefix_ + buffer.substr(0, cursor) +
        pendingPunctuation_[punctuationIndex_] + buffer.substr(cursor), TextFormatFlag::Underline);
    preedit.setCursor(decoderFrozenPrefix_.size() + cursor + pendingPunctuation_[punctuationIndex_].size());
    if (ic->capabilityFlags().test(CapabilityFlag::Preedit)) ic->inputPanel().setClientPreedit(preedit);
    else ic->inputPanel().setPreedit(preedit);
    return;
  }
  if (!decoderKeys_.empty() && !decoderChoices_.empty()) {
    auto suffix = decoderChoices_[decoderIndex_].text();
    if (!MixedDecoder::preferLiteralPreview(decoderKeys_)) {
      if (auto phonetic = decodedPhoneticPreview(); !phonetic.empty()) suffix = phonetic;
    }
    Text preedit(decoderFrozenPrefix_ + safeMixedChewing_buffer_String(context_.get()) + suffix, TextFormatFlag::Underline);
    preedit.setCursor(preedit.toString().size());
    if (ic->capabilityFlags().test(CapabilityFlag::Preedit)) ic->inputPanel().setClientPreedit(preedit);
    else ic->inputPanel().setPreedit(preedit);
    ic->inputPanel().setAuxDown(decoderMenuVisible_ ? Text("←→翻頁　Enter確認") : Text());
    return;
  }
  if (!english_.empty() || !punctuationPrefix_.empty()) {
    Text preedit(decoderFrozenPrefix_ + safeMixedChewing_buffer_String(context_.get()) + punctuationPrefix_ + english_,
                 TextFormatFlag::Underline);
    preedit.setCursor(preedit.toString().size());
    if (ic->capabilityFlags().test(CapabilityFlag::Preedit)) {
      ic->inputPanel().setClientPreedit(preedit);
      ic->inputPanel().setPreedit(Text());
    } else {
      ic->inputPanel().setPreedit(preedit);
      ic->inputPanel().setClientPreedit(Text());
    }
    ic->inputPanel().setAuxDown(
        Text(choosingLanguage_ ? "中英皆可能：1 中文；2 英文；方向鍵選擇後 Enter" :
             "英文暫存：空白送出；Tab 改用注音"));
    return;
  }
  ic->inputPanel().setClientPreedit(Text());
  ic->inputPanel().setPreedit(Text());
  ic->inputPanel().setAuxDown(Text());

  ChewingContext *ctx = context_.get();
  std::string buffer = safeMixedChewing_buffer_String(ctx);
  std::string_view text = buffer;
  std::string zuin = safeMixedChewing_bopomofo_String(ctx);

  CHEWING_DEBUG() << "Text: " << text << " Zuin: " << zuin;

  /* there is nothing */
  if (zuin.empty() && text.empty() && decoderFrozenPrefix_.empty()) {
    return;
  }

  auto len = utf8::lengthValidated(text);
  if (len == utf8::INVALID_LENGTH) {
    return;
  }
  const auto useClientPreedit =
      ic->capabilityFlags().test(CapabilityFlag::Preedit);
  const auto format =
      useClientPreedit ? TextFormatFlag::Underline : TextFormatFlag::NoFlag;
  Text preedit;
  preedit.append(decoderFrozenPrefix_, format);

  int cur = chewing_cursor_Current(ctx);
  int rcur = text.size();
  if (cur >= 0 && static_cast<size_t>(cur) < len) {
    rcur = utf8::ncharByteLength(text.begin(), cur);
  }
  preedit.setCursor(rcur + decoderFrozenPrefix_.size());

  // insert zuin in the middle
  preedit.append(std::string(text.substr(0, rcur)), format);
  preedit.append(std::move(zuin), {TextFormatFlag::HighLight, format});
  preedit.append(std::string(text.substr(rcur)), format);

  if (auto aux = safeMixedChewing_aux_String(ctx); !aux.empty()) {
    ic->inputPanel().setAuxDown(Text(std::move(aux)));
  }

  if (useClientPreedit) {
    ic->inputPanel().setClientPreedit(preedit);
  } else {
    ic->inputPanel().setPreedit(preedit);
  }
}

void MixedChewingEngine::updatePreedit(InputContext *ic) {
  updatePreeditImpl(ic);
  ic->updatePreedit();
}

void MixedChewingEngine::updateUI(InputContext *ic) {
  CHEWING_DEBUG() << "updateUI";
  // clean up window asap
  ic->inputPanel().reset();
  if (!pendingPunctuation_.empty()) {
    if (punctuationMenu_) {
      auto candidates = std::make_unique<CommonCandidateList>();
      candidates->setLayoutHint(CandidateLayoutHint::Vertical);
      candidates->setPageSize(5);
      for (size_t i = 0; i < pendingPunctuation_.size(); ++i)
        candidates->append<PunctuationCandidateWord>(this, i, pendingPunctuation_[i]);
      candidates->setGlobalCursorIndex(punctuationIndex_);
      ic->inputPanel().setCandidateList(std::move(candidates));
    }
    updatePreedit(ic);
    ic->updateUserInterface(UserInterfaceComponent::InputPanel);
    return;
  }
  if (!decoderKeys_.empty() && !decoderChoices_.empty()) {
    if (!decoderMenuVisible_) {
      updatePreedit(ic);
      ic->updateUserInterface(UserInterfaceComponent::InputPanel);
      return;
    }
    if (!decodedPhoneticPreview().empty()) {
      updatePreedit(ic);
      ic->updateUserInterface(UserInterfaceComponent::InputPanel);
      return;
    }
    auto candidates = std::make_unique<CommonCandidateList>();
    candidates->setLayoutHint(candidateGrid_ ? CandidateLayoutHint::Horizontal : CandidateLayoutHint::Vertical);
    candidates->setPageSize(candidatePageSize());
    candidates->setSelectionKey(candidateSelectionKeys());
    const auto reference = decoderChoices_.front().text();
    for (size_t i = 0; i < decoderChoices_.size(); ++i) {
      const auto &choice = decoderChoices_[i];
      const bool raw = choice.segments.size() == 1 && choice.segments.front().language == DecodeLanguage::Raw;
      auto label = compactDecodedCandidate(choice.text(), reference, candidateGrid_ ? 8 : 24);
      candidates->append<DecodedCandidateWord>(this, i, (raw ? "原文：" : "") + label);
    }
    candidates->setPage(decoderIndex_ / candidatePageSize());
    candidates->setGlobalCursorIndex(decoderIndex_);
    ic->inputPanel().setCandidateList(std::move(candidates));
    updatePreedit(ic);
    ic->updateUserInterface(UserInterfaceComponent::InputPanel);
    return;
  }
  if (choosingLanguage_) {
    auto candidates = std::make_unique<CommonCandidateList>();
    candidates->setSelectionKey({Key(FcitxKey_1), Key(FcitxKey_2)});
    candidates->setPageSize(2);
    candidates->append<LanguageCandidateWord>(this, false, "中文（目前鍵位）：" + english_);
    candidates->append<LanguageCandidateWord>(this, true, "English: " + english_);
    candidates->setGlobalCursorIndex(languageCursor_);
    ic->inputPanel().setCandidateList(std::move(candidates));
    updatePreedit(ic);
    ic->updateUserInterface(UserInterfaceComponent::InputPanel);
    return;
  }
  if (*config_.ExperimentalMixedDecoder && nativeMenuChoices_.empty() &&
      chewing_cand_TotalChoice(context_.get()) > 0) {
    if (openNativeMenu(ic)) return;
  }
  if (!nativeMenuChoices_.empty()) {
    auto menu = std::make_unique<CommonCandidateList>();
    menu->setLayoutHint(candidateGrid_ ? CandidateLayoutHint::Horizontal : CandidateLayoutHint::Vertical);
    menu->setPageSize(candidatePageSize());
    menu->setSelectionKey(candidateSelectionKeys());
    for (size_t i = 0; i < nativeMenuChoices_.size(); ++i) {
      const auto &choice = nativeMenuChoices_[i];
      menu->append<NativeMenuCandidateWord>(this, i,
          candidateGrid_ ? compactDecodedCandidate(choice.text, {}, 8) :
          choice.category < 0 ? compactDecodedCandidate(choice.text, {}) : choice.text);
    }
    menu->setPage(nativeMenuIndex_ / candidatePageSize());
    menu->setGlobalCursorIndex(nativeMenuIndex_);
    ic->inputPanel().setCandidateList(std::move(menu));
    updatePreedit(ic);
    ic->inputPanel().setAuxDown(Text("←→翻頁　Enter確認"));
    ic->updateUserInterface(UserInterfaceComponent::InputPanel);
    return;
  }
  ic->inputPanel().setCandidateList(
      std::make_unique<MixedChewingCandidateList>(this, ic));
  if (ic->inputPanel().candidateList()->empty()) {
    ic->inputPanel().setCandidateList(nullptr);
  }

  updatePreedit(ic);
  ic->updateUserInterface(UserInterfaceComponent::InputPanel);
}

void MixedChewingEngine::flushBuffer(InputContextEvent &event) {
  if (!pendingPunctuation_.empty()) {
    if (*config_.switchInputMethodBehavior == SwitchInputMethodBehavior::Clear) {
      doReset(event); return;
    }
    choosePunctuation(event.inputContext(), punctuationIndex_);
  }
  if (!decoderKeys_.empty()) {
    if (*config_.switchInputMethodBehavior != SwitchInputMethodBehavior::Clear)
      commitDecoded(event.inputContext());
    else doReset(event);
    return;
  }
  auto pendingEnglish = std::exchange(punctuationPrefix_, {}) + std::exchange(english_, {});
  auto *ctx = context_.get();
  std::string text = *config_.switchInputMethodBehavior == SwitchInputMethodBehavior::Clear ? "" : decoderFrozenPrefix_;
  if (*config_.switchInputMethodBehavior ==
          SwitchInputMethodBehavior::CommitPreedit ||
      *config_.switchInputMethodBehavior ==
          SwitchInputMethodBehavior::CommitDefault) {
    chewing_cand_close(ctx);
    if (chewing_buffer_Check(ctx)) {
      // When not success, chewing_commit_preedit_buf will not change the
      // output value. while chewing_handle_* will always update button
      // result.
      if (chewing_commit_preedit_buf(ctx) == 0) {
        text.append(safeMixedChewing_commit_String(ctx));
      }
    }
  }

  if (*config_.switchInputMethodBehavior ==
      SwitchInputMethodBehavior::CommitPreedit) {
    text.append(safeMixedChewing_buffer_String(ctx));
    text.append(safeMixedChewing_bopomofo_String(ctx));
  }
  if (*config_.switchInputMethodBehavior != SwitchInputMethodBehavior::Clear) {
    text.append(pendingEnglish);
  }
  if (!text.empty()) {
    event.inputContext()->commitString(text);
  }
  doReset(event);
}

} // namespace fcitx

#ifdef FCITX_ADDON_FACTORY_V2
FCITX_ADDON_FACTORY_V2(mixedchewing, fcitx::MixedChewingEngineFactory);
#else
FCITX_ADDON_FACTORY(fcitx::MixedChewingEngineFactory);
#endif
