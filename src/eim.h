/*
 * SPDX-FileCopyrightText: 2010~2017 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 */
#ifndef _FCITX5_CHEWING_EIM_H_
#define _FCITX5_CHEWING_EIM_H_

#include "englishlexicon.h"
#include "englishcontext.h"
#include "mixeddecoder.h"
#include <chewing.h>
#include <cstddef>
#include <fcitx-config/configuration.h>
#include <fcitx-config/enum.h>
#include <fcitx-config/iniparser.h>
#include <fcitx-config/option.h>
#include <fcitx-config/rawconfig.h>
#include <fcitx-utils/i18n.h>
#include <fcitx-utils/misc.h>
#include <fcitx-utils/trackableobject.h>
#include <fcitx/addonfactory.h>
#include <fcitx/addoninstance.h>
#include <fcitx/addonmanager.h>
#include <fcitx/candidatelist.h>
#include <fcitx/event.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/instance.h>
#include <fcitx/text.h>
#include "languagepreferences.h"
#include <optional>
#include <string>
#include <vector>

namespace fcitx {

enum class MixedChewingCandidateLayout {
  Vertical,
  Horizontal,
};

FCITX_CONFIG_ENUM_NAME_WITH_I18N(MixedChewingCandidateLayout, N_("Vertical"),
                                 N_("Horizontal"));

enum class MixedChewingSelectionKey {
  CSK_Digit,
  CSK_asdfghjkl,
  CSK_asdfzxcv89,
  CSK_asdfjkl789,
  CSK_aoeuhtn789,
  CSK_1234qweras,
  CSK_dstnaeo789
};

FCITX_CONFIG_ENUM_NAME(MixedChewingSelectionKey, "1234567890", "asdfghjkl;",
                       "asdfzxcv89", "asdfjkl789", "aoeuhtn789", "1234qweras",
                       "dstnaeo789");
FCITX_CONFIG_ENUM_I18N_ANNOTATION(MixedChewingSelectionKey, N_("1234567890"),
                                  N_("asdfghjkl;"), N_("asdfzxcv89"),
                                  N_("asdfjkl789"), N_("aoeuhtn789"),
                                  N_("1234qweras"), N_("dstnaeo789"));

enum class MixedChewingLayout {
  Default,
  Hsu,
  IBM,
  GinYieh,
  ETen,
  ETen26,
  Dvorak,
  DvorakHsu,
  DACHEN_CP26,
  HanYuPinYin,
  ThlPinYin,
  Mps2PinYin,
  Carpalx,
  Colemak,
  ColemakDH_ANSI,
  ColemakDH_ORTH
};

static constexpr const char *builtin_keymaps[] = {
    "KB_DEFAULT",        "KB_HSU",        "KB_IBM",
    "KB_GIN_YIEH",       "KB_ET",         "KB_ET26",
    "KB_DVORAK",         "KB_DVORAK_HSU", "KB_DACHEN_CP26",
    "KB_HANYU_PINYIN",   "KB_THL_PINYIN", "KB_MPS2_PINYIN",
    "KB_CARPALX",        "KB_COLEMAK",    "KB_COLEMAK_DH_ANSI",
    "KB_COLEMAK_DH_ORTH"};

FCITX_CONFIG_ENUM_NAME(MixedChewingLayout, "Default Keyboard", "Hsu's Keyboard",
                       "IBM Keyboard", "Gin-Yieh Keyboard", "ETen Keyboard",
                       "ETen26 Keyboard", "Dvorak Keyboard",
                       "Dvorak Keyboard with Hsu's support",
                       "DACHEN_CP26 Keyboard", "Han-Yu PinYin Keyboard",
                       "THL PinYin Keyboard", "MPS2 PinYin Keyboard",
                       "Carpalx Keyboard", "Colemak Keyboard",
                       "Colemak-DH ANSI Keyboard", "Colemak-DH Orth Keyboard");
FCITX_CONFIG_ENUM_I18N_ANNOTATION(
    MixedChewingLayout, N_("Default Keyboard"), N_("Hsu's Keyboard"),
    N_("IBM Keyboard"), N_("Gin-Yieh Keyboard"), N_("ETen Keyboard"),
    N_("ETen26 Keyboard"), N_("Dvorak Keyboard"),
    N_("Dvorak Keyboard with Hsu's support"), N_("DACHEN_CP26 Keyboard"),
    N_("Han-Yu PinYin Keyboard"), N_("THL PinYin Keyboard"),
    N_("MPS2 PinYin Keyboard"), N_("Carpalx Keyboard"), N_("Colemak Keyboard"),
    N_("Colemak-DH ANSI Keyboard"), N_("Colemak-DH Orth Keyboard"));

class MixedChewingLayoutOption : public Option<MixedChewingLayout> {
  using Base = Option<MixedChewingLayout>;

public:
  using Base::Base;

  void dumpDescription(RawConfig &config) const override {
    Base::dumpDescription(config);
    config.remove("Enum");
    config.remove("EnumI18n");
    for (size_t i = 0; i < supportedLayouts_.size(); i++) {
      config.setValueByPath(
          "Enum/" + std::to_string(i),
          _MixedChewingLayout_Names[static_cast<size_t>(supportedLayouts_[i])]);
      config.setValueByPath(
          "EnumI18n/" + std::to_string(i),
          MixedChewingLayoutI18NAnnotation::toString(supportedLayouts_[i]));
    }
  }

private:
  static std::vector<MixedChewingLayout> supportedLayouts() {
    return {MixedChewingLayout::Default, MixedChewingLayout::Hsu};
  }
  std::vector<MixedChewingLayout> supportedLayouts_ = supportedLayouts();
};

enum class SwitchInputMethodBehavior { Clear, CommitPreedit, CommitDefault };

FCITX_CONFIG_ENUM_NAME_WITH_I18N(SwitchInputMethodBehavior, N_("Clear"),
                                 N_("Commit current preedit"),
                                 N_("Commit default selection"))

enum class PersonalTermAction { None, AddEnglish, RemoveEnglish, AddChinese, RemoveChinese };
FCITX_CONFIG_ENUM_NAME_WITH_I18N(PersonalTermAction, "不操作", "新增英文詞", "移除英文詞", "新增中文詞", "移除中文詞")

FCITX_CONFIGURATION(
    MixedChewingPersonalConfig,
    Option<bool> UsePersonalDictionary{this, "UsePersonalDictionary", "使用個人詞庫", true};
    Option<std::string> PersonalTermText{this, "PersonalTermText", "詞條", ""};
    Option<std::string> PersonalTermReading{this, "PersonalTermReading", "中文讀音（例如 ㄋㄧˇ ㄏㄠˇ；每字空格分隔）", ""};
    OptionWithAnnotation<PersonalTermAction, PersonalTermActionI18NAnnotation>
        PersonalDictionaryAction{this, "PersonalDictionaryAction", "操作", PersonalTermAction::None};
    Option<std::string> PersonalDictionaryStatus{this, "PersonalDictionaryStatus", "操作結果", ""};
    Option<std::string> PersonalDictionaryList{this, "PersonalDictionaryList", "已加入的詞（僅供查看）", ""};
    Option<bool> ClearLanguagePreferences{this, "ClearLanguagePreferences",
        "重設英文用詞與中英學習（套用一次）", false};
);

FCITX_CONFIGURATION(
    MixedChewingConfig,
    OptionWithAnnotation<MixedChewingSelectionKey,
                         MixedChewingSelectionKeyI18NAnnotation>
        SelectionKey{this, "SelectionKey", _("Selection Key"),
                     MixedChewingSelectionKey::CSK_Digit};
    Option<bool> selectCandidateWithArrowKey{
        this, "SelectCandidateWithArrowKey",
        _("Select candidate with arrow key"), true};
    Option<int, IntConstrain> PageSize{this, "PageSize", _("Page Size"), 10,
                                       IntConstrain(3, 10)};
    OptionWithAnnotation<MixedChewingCandidateLayout,
                         MixedChewingCandidateLayoutI18NAnnotation>
        CandidateLayout{this, "CandidateLayout", _("Candidate List Layout"),
                        MixedChewingCandidateLayout::Horizontal};
    Option<bool> UseKeypadAsSelectionKey{
        this, "UseKeypadAsSelection", _("Use Keypad as Selection key"), false};
    OptionWithAnnotation<SwitchInputMethodBehavior,
                         SwitchInputMethodBehaviorI18NAnnotation>
        switchInputMethodBehavior{this, "SwitchInputMethodBehavior",
                                  _("Action when switching input method"),
                                  SwitchInputMethodBehavior::CommitDefault};
    Option<bool> AddPhraseForward{this, "AddPhraseForward",
                                  _("Add Phrase Forward"), true};
    Option<bool> ChoiceBackward{this, "ChoiceBackward",
                                _("Backward phrase choice"), true};
    Option<bool> AutoShiftCursor{this, "AutoShiftCursor",
                                 _("Automatically shift cursor"), false};
    Option<bool> EasySymbolInput{this, "EasySymbolInput",
                                 _("Enable easy symbol"), false};
    Option<bool> SpaceAsSelection{this, "SpaceAsSelection",
                                  _("Space as selection key"), true};
    Option<bool> LearnLanguagePreferences{this, "LearnLanguagePreferences",
        "自動學習我的用詞", false};
    SubConfigOption PersonalManagement{this, "PersonalManagement", "進階管理…", "fcitx://config/addon/mixedchewing/personal"};
    HiddenOption<bool> UsePersonalDictionary{this, "UsePersonalDictionary", "使用個人專有詞庫（許氏／標準注音共用）", true};
    HiddenOption<std::string> PersonalTermText{this, "PersonalTermText", "詞庫操作：英文術語或中文詞（中文 2～16 字）", ""};
    HiddenOption<std::string> PersonalTermReading{this, "PersonalTermReading", "中文詞注音（每字空格分隔，例如 ㄋㄧˇ ㄏㄠˇ）", ""};
    HiddenOption<PersonalTermAction, NoConstrain<PersonalTermAction>, DefaultMarshaller<PersonalTermAction>, PersonalTermActionI18NAnnotation>
        PersonalDictionaryAction{this, "PersonalDictionaryAction", "個人詞庫操作（套用後恢復不操作）", PersonalTermAction::None};
    HiddenOption<std::string> PersonalDictionaryStatus{this, "PersonalDictionaryStatus", "最近詞庫操作結果", ""};
    HiddenOption<std::string> PersonalDictionaryList{this, "PersonalDictionaryList", "目前個人詞庫（此欄僅顯示，請用操作欄新增或移除）", ""};
    HiddenOption<bool> ClearLanguagePreferences{this, "ClearLanguagePreferences",
        "清除中英改選偏好（套用後自動取消勾選）", false};
    Option<bool> TerminalDirectInput{this, "TerminalDirectInput",
        "終端機直接輸入（不組字，避免密碼預覽）", true};
    Option<bool> ExperimentalMixedDecoder{this, "ExperimentalMixedDecoder",
        "實驗：自動判斷中英切段", false};
    MixedChewingLayoutOption Layout{this, "Layout", _("Keyboard Layout"),
                                    MixedChewingLayout::Hsu};);

class MixedChewingEngine final : public InputMethodEngine {
public:
  MixedChewingEngine(Instance *instance);
  ~MixedChewingEngine();
  Instance *instance() { return instance_; }
  const MixedChewingConfig &config() { return config_; }
  void activate(const InputMethodEntry &entry,
                InputContextEvent &event) override;
  void deactivate(const InputMethodEntry &entry,
                  InputContextEvent &event) override;
  void keyEvent(const InputMethodEntry &entry, KeyEvent &keyEvent) override;
  void filterKey(const InputMethodEntry & /*entry*/,
                 KeyEvent & /*event*/) override;
  void reloadConfig() override;
  void reset(const InputMethodEntry &entry, InputContextEvent &event) override;
  void save() override;

  const Configuration *getConfig() const override { return &config_; }
  const Configuration *getSubConfig(const std::string &path) const override;
  void setSubConfig(const std::string &path, const RawConfig &config) override;
  void setConfig(const RawConfig &config) override {
    RawConfig effective(config), saved;
    config_.save(saved);
    for (const auto *key : {"UsePersonalDictionary", "PersonalTermText", "PersonalTermReading",
         "PersonalDictionaryAction", "PersonalDictionaryStatus", "PersonalDictionaryList", "ClearLanguagePreferences"})
      if (!effective.get(key) && saved.get(key)) *effective.get(key,true) = *saved.get(key);
    config_.load(effective, true);
    if (*config_.ClearLanguagePreferences) {
      const auto root = EnglishLexicon::configRoot();
      if (!root.empty()) personalDictionary_.load(root / "mixed-chewing/personal-terms.tsv");
      const bool resetWords = personalDictionary_.clearAutomaticEnglish();
      const bool resetChoices = languagePreferences_.clear();
      const bool resetCounts = automaticWordCounts_.clear();
      if (!resetWords || !resetChoices || !resetCounts) config_.PersonalDictionaryStatus.setValue("無法完整重設，請檢查資料夾寫入權限");
      config_.ClearLanguagePreferences.setValue(false);
    }
    managePersonalDictionary();
    englishLexicon_.reload(EnglishLexicon::configRoot(), *config_.UsePersonalDictionary, *config_.LearnLanguagePreferences);
    populateConfig();
    safeSaveAsIni(config_, "conf/mixed-chewing.conf");
  }

  void updateUI(InputContext *ic);
  void updatePreedit(InputContext *ic);
  Text getPreedit(InputContext *ic);

  void flushBuffer(InputContextEvent &event);
  void doReset(InputContextEvent &event, bool publish = true);

  ChewingContext *context() { return context_.get(); }
  void chooseLanguage(InputContext *ic, bool english);
  void choosePunctuation(InputContext *ic, size_t index);
  void chooseDecoded(InputContext *ic, size_t index);
  void chooseNativeMenu(InputContext *ic, size_t index);
  void commitNativeText(InputContext *ic, const std::string &text);


private:
  mutable MixedChewingPersonalConfig personalView_;
  void managePersonalDictionary();
  void refreshPersonalDictionary();
  PersonalDictionary personalDictionary_;
  std::vector<PersonalTerm> appliedPersonalTerms_;
  bool appliedPersonalEnabled_ = false;
  bool insertNativePunctuation(const std::string &text);
  std::string preferenceKey(const std::string &keys) const;
  void learnConfirmedLanguage();
  void learnAutomaticEnglish(const std::string &word);
  LanguagePreferences languagePreferences_;
  LanguagePreferences automaticWordCounts_;
  std::string manualPreferenceKey_;
  bool reverseDecodedLanguage(KeyEvent &event);
  DecodeLanguage manualLanguage_ = DecodeLanguage::Neutral;
  DecodeLanguage rankedLanguage_ = DecodeLanguage::Neutral;
  std::optional<DecodeAnalysis> reversalChineseChoice_;
  std::string reversalKeys_;
  bool handlePunctuation(const InputMethodEntry &entry, KeyEvent &event);
  std::vector<std::string> pendingPunctuation_;
  size_t punctuationIndex_ = 0;
  bool punctuationMenu_ = false;
  bool terminalContext(InputContext *ic) const;
  bool directInputContext(InputContext *ic) const;
  TrackableObjectReference<InputContext> terminalChineseContext_;
  bool handleDecodedKey(const InputMethodEntry &entry, KeyEvent &event);
  void ensureDecoder();
  void updateDecoded();
  void expandDecodedCandidates();
  bool retainDecodedChinese(InputContext *ic, const DecodeAnalysis &chosen);
  struct NativeMenuChoice { std::string text; int category, index; };
  std::vector<NativeMenuChoice> nativeMenuChoices_;
  size_t nativeMenuIndex_ = 0;
  bool candidateGrid_ = false;
  bool candidateGridSupported() const;
  size_t candidatePageSize() const { return candidateGrid_ ? 25 : 5; }
  KeyList candidateSelectionKeys() const;
  bool openNativeMenu(InputContext *ic);
  bool handleNativeMenuKey(KeyEvent &event);
  void closeNativeMenu();
  std::string decodedPhoneticPreview();
  bool openDecodedChinese(const InputMethodEntry &entry, InputContext *ic, bool showCandidates = true);
  std::string decoderFrozenPrefix_, decoderSelectionRaw_, decoderSelectionPrefix_;
  void commitDecoded(InputContext *ic, bool space = false, bool raw = false, bool confirm = false);
  std::unique_ptr<MixedDecoder> decoder_;
  std::unique_ptr<MixedDecoder> learningProbe_;
  std::string decoderKeys_;
  std::vector<DecodeAnalysis> decoderChoices_;
  size_t decoderIndex_ = 0;
  bool decoderMenuVisible_ = false;
  DecodeLanguage decoderPrior_ = DecodeLanguage::Neutral;
  DecodeLanguage committedPrior_ = DecodeLanguage::Neutral;
  bool decoderNative_ = false;
  bool decoderLiveChinese_ = false;
  bool decoderEnglishStrong_ = false;
  bool decoderWordBoundary_ = false;
  bool decoderChineseBoundary_ = false;
  bool handleMixedKey(const InputMethodEntry &entry, KeyEvent &event);
  void replayEnglish(const InputMethodEntry &entry, InputContext *ic);
  bool commitEnglish(InputContext *ic, const std::string &ending);
  EnglishContext englishContext_;
  std::string punctuationPrefix_;
  std::string choiceEnding_;
  bool choosingLanguage_ = false;
  int languageCursor_ = 0;
  EnglishLexicon englishLexicon_;
  std::string english_;
  bool replaying_ = false;
  bool handleCandidateKeyEvent(const KeyEvent &keyEvent) const;
  void updatePreeditImpl(InputContext *ic);

  FCITX_ADDON_DEPENDENCY_LOADER(chttrans, instance_->addonManager());

  void populateConfig();
  Instance *instance_;
  MixedChewingConfig config_;
  UniqueCPtr<ChewingContext, chewing_delete> context_;
  TrackableObjectReference<InputContext> ic_;
  std::unique_ptr<HandlerTableEntry<EventHandler>> contextKeyWatcher_;
  std::unique_ptr<HandlerTableEntry<EventHandler>> committedTextWatcher_;
};

class MixedChewingEngineFactory : public AddonFactory {
public:
  AddonInstance *create(AddonManager *manager) override {

    return new MixedChewingEngine(manager->instance());
  }
};
} // namespace fcitx

#endif // _FCITX5_CHEWING_EIM_H_
