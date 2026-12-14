// SPDX-License-Identifier: LGPL-2.1-or-later
#include "testdir.h"
#include "personaldictionary.h"
#include "englishlexicon.h"
#include <sstream>
#include <functional>
#include <vector>
#include <iostream>
#include <memory>
#include <set>
#include <fcitx-config/rawconfig.h>
#include "testfrontend_public.h"
#include <fcitx-utils/eventdispatcher.h>
#include <fcitx-utils/log.h>
#include <fcitx-utils/utf8.h>
#include <fcitx-utils/testing.h>
#include <fcitx/addonmanager.h>
#include <fcitx/inputmethodgroup.h>
#include <fcitx/inputmethodmanager.h>
#include <fcitx/inputpanel.h>
#include <fcitx/instance.h>
#include <fcitx/inputmethodengine.h>
#include <filesystem>
#include <fstream>
using namespace fcitx;
int main() {
  Log::setLogRule("default=1");
  const auto root=std::filesystem::path(TESTING_BINARY_DIR)/"decoded-fixture";
  std::filesystem::remove_all(root);
  setupTestingEnvironment(TESTING_BINARY_DIR,{TESTING_BINARY_DIR "/src"},{TESTING_BINARY_DIR "/test"});
  setenv("MIXED_CHEWING_DATA_HOME",(root/"data").c_str(),1);
  setenv("FCITX_CONFIG_HOME",(root/"config").c_str(),1);
  char a[]="testdecoded",b[]="--disable=all",c[]="--enable=testim,testfrontend,mixedchewing";
  char *argv[]={a,b,c};MixedTestInstance instance(3,argv);
  instance.addonManager().registerDefaultLoader(nullptr);
  std::vector<std::string> actualCommits, expectedCommits;
  bool observeCommitOrder = false, sawCommit = false, clearedBeforeCommit = false;
  auto watcher = instance.watchEvent(
      EventType::InputContextCommitString, EventWatcherPhase::PreInputMethod,
      [&](Event &event) {
        if (observeCommitOrder) sawCommit = true;
        const auto text = static_cast<CommitStringEvent &>(event).text();
        if (actualCommits.size() >= expectedCommits.size())
          std::cerr << "UNEXPECTED COMMIT index=" << actualCommits.size() << " text=" << text << std::endl;
        else if (text != expectedCommits[actualCommits.size()])
          std::cerr << "COMMIT MISMATCH expected=" << expectedCommits[actualCommits.size()] << " actual=" << text << std::endl;
        actualCommits.push_back(static_cast<CommitStringEvent &>(event).text());
      });
  auto preeditWatcher = instance.watchEvent(
      EventType::InputContextUpdatePreedit, EventWatcherPhase::PreInputMethod,
      [&](Event &event) {
        auto *context = static_cast<InputContextEvent &>(event).inputContext();
        if (observeCommitOrder && !sawCommit && context->inputPanel().preedit().empty() &&
            context->inputPanel().clientPreedit().empty()) clearedBeforeCommit = true;
      });
  instance.eventDispatcher().schedule([&]() {
    auto group=instance.inputMethodManager().currentGroup();
    group.inputMethodList().clear();
    group.inputMethodList().emplace_back("keyboard-us");
    group.inputMethodList().emplace_back("mixed-chewing");
    group.setDefaultInputMethod("");instance.inputMethodManager().setGroup(group);
    auto *frontend=instance.addonManager().addon("testfrontend");
    auto uuid=frontend->call<ITestFrontend::createInputContext>("context-test");
    auto *ic=instance.inputContextManager().findByUUID(uuid);
    auto key=[&](const char *s){return frontend->call<ITestFrontend::sendKeyEvent>(uuid,Key(s),false);};
    auto type=[&](const std::string &s){for(unsigned char c:s)frontend->call<ITestFrontend::sendKeyEvent>(uuid,Key(static_cast<KeySym>(c)),false);};
    auto expect=[&](const std::string &s){expectedCommits.push_back(s);frontend->call<ITestFrontend::pushCommitExpectation>(s);};
    key("Control+space");
    auto *engine=instance.inputMethodEngine(ic);
    auto reset=[&](){InputContextEvent e(ic,EventType::InputContextReset);engine->reset(*instance.inputMethodEntry(ic),e);};
    RawConfig config;
    config.setValueByPath("Layout", "Default Keyboard");
    config.setValueByPath("ExperimentalMixedDecoder", "True");
    engine->setConfig(config);
    // Management fields stay persisted but are absent from the main UI schema.
    std::function<bool(const RawConfig &,const std::string &)> hasField;
    hasField = [&](const RawConfig &node,const std::string &name) {
      if (node.get(name)) return true;
      for (const auto &child : node.subItems()) if (hasField(*node.get(child),name)) return true;
      return false;
    };
    RawConfig mainSchema; engine->getConfig()->dumpDescription(mainSchema);
    FCITX_ASSERT(hasField(mainSchema,"LearnLanguagePreferences"));
    FCITX_ASSERT(hasField(mainSchema,"PersonalManagement"));
    for (auto name : {"PersonalTermText","PersonalTermReading","PersonalDictionaryAction",
                      "PersonalDictionaryStatus","PersonalDictionaryList","ClearLanguagePreferences","UsePersonalDictionary"})
      FCITX_ASSERT(!hasField(mainSchema,name)) << name;
    const auto *personalPage = engine->getSubConfig("personal"); FCITX_ASSERT(personalPage);
    RawConfig personalSchema; personalPage->dumpDescription(personalSchema);
    FCITX_ASSERT(hasField(personalSchema,"PersonalTermText"));
    FCITX_ASSERT(hasField(personalSchema,"ClearLanguagePreferences"));
    FCITX_ASSERT(!hasField(personalSchema,"Layout"));
    FCITX_ASSERT(!engine->getSubConfig("unknown"));
    reset(); config.setValueByPath("Layout", "Hsu's Keyboard"); engine->setConfig(config);
    type("eofmadeof");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "有沒有") << ic->inputPanel().preedit().toString();
    expect("有沒有"); key("Return");
    reset(); type("made"); expect("made "); key("space");
    // Shift+Down must work after Chinese has moved into native Chewing,
    // including with experimental mixing disabled.
    for (bool mixed : {false, true}) {
      for (auto layout : {"Default Keyboard", "Hsu's Keyboard"}) {
        reset(); config.setValueByPath("ExperimentalMixedDecoder", mixed ? "True" : "False");
        config.setValueByPath("Layout", layout); engine->setConfig(config);
        type(std::string(layout) == "Default Keyboard" ? "u3u3" : "efef");
        key("Home");
        const auto original = ic->inputPanel().preedit().toString();
        const auto committedBefore = actualCommits.size();
        FCITX_ASSERT(utf8::lengthValidated(original) == 2);
        FCITX_ASSERT(key("Shift+Down"));
        auto list = ic->inputPanel().candidateList();
        FCITX_ASSERT(list && list->size() > 1);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == original);
        FCITX_ASSERT(actualCommits.size() == committedBefore);
        list->candidate(1).select(ic);
        const auto corrected = ic->inputPanel().preedit().toString();
        FCITX_ASSERT(utf8::lengthValidated(corrected) == 2);
        FCITX_ASSERT(corrected.substr(3) == original.substr(3));
        expect(corrected); key("Return");
        reset();
        FCITX_ASSERT(!key("Shift+Down")); // Leave application shortcuts alone when empty.
        type(std::string(layout) == "Default Keyboard" ? "u " : "e ");
        const auto firstTone = ic->inputPanel().preedit().toString();
        FCITX_ASSERT(!firstTone.empty());
        const auto firstToneCommits = actualCommits.size();
        FCITX_ASSERT(key("Shift+Down"));
        FCITX_ASSERT(ic->inputPanel().candidateList());
        FCITX_ASSERT(actualCommits.size() == firstToneCommits);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == firstTone);
      }
    }
    reset(); config.setValueByPath("ExperimentalMixedDecoder", "True");
    config.setValueByPath("Layout", "Hsu's Keyboard"); engine->setConfig(config);
    // Hsu by is both English and 八. Present each text once, and replay
    // the inferred first-tone key when Chinese is explicitly selected.
    reset(); type("by"); key("Shift+Down");
    auto byCandidates = ic->inputPanel().candidateList(); FCITX_ASSERT(byCandidates);
    int baIndex = -1; std::set<std::string> byLabels;
    for (int i = 0; i < byCandidates->size(); ++i) {
      auto label = byCandidates->candidate(i).text().toString();
      FCITX_ASSERT(byLabels.insert(label).second);
      if (label == "八") baIndex = i;
    }
    FCITX_ASSERT(baIndex >= 0); expect("八"); byCandidates->candidate(baIndex).select(ic); key("Return");
    reset(); type("by"); expect("by "); key("space");
    reset(); type("by"); expect("by"); key("Control+Return");
    for (auto menuKey : {"Down", "Shift+Down"}) {
      reset(); type("by"); key(menuKey);
      auto list = ic->inputPanel().candidateList(); FCITX_ASSERT(list);
      FCITX_ASSERT(list->size() >= 2 && list->size() <= 5);
      FCITX_ASSERT(list->candidate(0).text().toString() == "by");
      FCITX_ASSERT(list->candidate(1).text().toString() == "八");
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == "by");
      key("Down"); expect("八"); key("Return"); key("Return");
    }
    reset(); type("by"); key("Shift+Down"); key("Right"); key("Left"); key("Right");
    auto secondPage = ic->inputPanel().candidateList(); FCITX_ASSERT(secondPage);
    FCITX_ASSERT(secondPage->size() <= 5);
    const auto secondPageFirst = secondPage->candidate(0).text().toString();
    FCITX_ASSERT(secondPageFirst != "by" && secondPageFirst != "八");
    expect(secondPageFirst); key("1"); key("Return");
    for (auto layout : {"Hsu's Keyboard", "Default Keyboard"}) {
      reset(); config.setValueByPath("Layout", layout); engine->setConfig(config);
      type(std::string(layout) == "Hsu's Keyboard" ? "ef" : "u3"); key("Shift+Down");
      auto homophones = ic->inputPanel().candidateList(); FCITX_ASSERT(homophones);
      FCITX_ASSERT(homophones->size() <= 5);
      int chair = -1;
      for (int i = 0; i < homophones->size(); ++i)
        if (homophones->candidate(i).text().toString() == "以") chair = i;
      FCITX_ASSERT(chair >= 0); expect("以"); homophones->candidate(chair).select(ic); key("Return");
    }
    reset(); config.setValueByPath("Layout", "Hsu's Keyboard"); engine->setConfig(config);
    reset(); type("te"); key("Down");
    auto teList = ic->inputPanel().candidateList(); FCITX_ASSERT(teList);
    std::set<std::string> teLabels;
    for (int i = 0; i < teList->size(); ++i)
      FCITX_ASSERT(teLabels.insert(teList->candidate(i).text().toString()).second);
    reset();
    reset(); type("xhfmade"); expect("我made "); key("space");
    type("nef"); expect("你"); key("Return");
    reset(); config.setValueByPath("Layout", "Default Keyboard"); engine->setConfig(config);
    // Completed Chinese is refreshed before Enter, using the same native
    // context that will commit it; typing alone never publishes client text.
    for (auto layout : {"Default Keyboard", "Hsu's Keyboard"}) {
      reset(); config.setValueByPath("Layout", layout); engine->setConfig(config);
      const bool standard = std::string(layout) == "Default Keyboard";
      const std::vector<std::string> syllables = standard
          ? std::vector<std::string>{"su3", "cl3", "ji3", "su3", "cl3"}
          : std::vector<std::string>{"nef", "dlf", "xhf", "nef", "dlf"};
      std::vector<std::string> references;
      config.setValueByPath("ExperimentalMixedDecoder", "False"); engine->setConfig(config);
      for (const auto &syllable : syllables) {
        type(syllable); references.push_back(ic->inputPanel().preedit().toString());
      }
      key("Escape"); reset();
      config.setValueByPath("ExperimentalMixedDecoder", "True"); engine->setConfig(config);
      const auto beforeLive = actualCommits.size();
      for (size_t i = 0; i < syllables.size(); ++i) {
        type(syllables[i]);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == references[i]);
        FCITX_ASSERT(actualCommits.size() == beforeLive);
        FCITX_ASSERT(!ic->inputPanel().candidateList());
      }
      expect(ic->inputPanel().preedit().toString()); key("Return");
      reset();
    }
    config.setValueByPath("Layout", "Default Keyboard"); engine->setConfig(config);
    // Pure phonetic punctuation must not be mistaken for sentence punctuation
    // after earlier syllables. Use native preedit as a reference without learning.
    for (auto phonetics : {"vu84dk4c.4y94hk4g4", "u.3g.3", "dj;4dj;4", "1u,6u,4", "5j;4dj;4", "fm,4", "ru/4", "fm,4ru/4"}) {
      reset(); config.setValueByPath("ExperimentalMixedDecoder", "False"); engine->setConfig(config);
      type(phonetics);
      const auto nativeReference = ic->inputPanel().preedit().toString();
      FCITX_ASSERT(!nativeReference.empty());
      key("Escape"); reset();
      config.setValueByPath("ExperimentalMixedDecoder", "True"); engine->setConfig(config);
      const auto beforePhoneticParity = actualCommits.size();
      type(phonetics);
      FCITX_ASSERT(actualCommits.size() == beforePhoneticParity);
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == nativeReference)
          << phonetics << " expected=" << nativeReference << " actual=" << ic->inputPanel().preedit().toString();
      expect(nativeReference); key("Return");
    }
    // Digits can spell a whole standard syllable. A second tone distinguishes
    // 但是 (204g4) from an English number or measurement (204, 204g).
    for (auto phonetics : {"204g4", "294g6", "204su3", "204g.3"}) {
      reset(); config.setValueByPath("ExperimentalMixedDecoder", "False"); engine->setConfig(config);
      type(phonetics);
      const auto native = ic->inputPanel().preedit().toString();
      FCITX_ASSERT(utf8::lengthValidated(native) == 2);
      if (std::string(phonetics) == "204g4") FCITX_ASSERT(native == "但是");
      key("Escape");
      config.setValueByPath("ExperimentalMixedDecoder", "True"); engine->setConfig(config);
      for (auto boundary : {"", "space", "Return"}) {
        reset();
        if (*boundary) {
          type("hello"); expect(std::string(boundary) == "space" ? "hello " : "hello");
          key(boundary);
        }
        const auto before = actualCommits.size();
        type(phonetics);
        FCITX_ASSERT(actualCommits.size() == before);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == native) << phonetics << " after " << boundary;
        expect(native); key("Return");
      }
    }
    reset(); type("204g4"); expect("204g4"); key("Control+Return");
    reset(); type("ji3"); expect("我"); key("Return");
    type("204g4"); expect("但是"); key("Return");
    reset(); type("ji3,204g4"); expect("我，但是"); key("Return");
    for (auto literal : {"g4", "G4", "204", "204g", "204s", "v3.2"}) {
      reset(); type("hello"); expect("hello "); key("space");
      type(literal);
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == literal) << literal;
      expect(literal); key("Return");
    }
    reset(); type("g4"); expect("是"); key("Return");
    reset(); type("G4"); expect("G4"); key("Return");
    // Tone-delimited Chinese followed by a decimal is not a version identifier.
    for (auto prefix : {"u.3", "c.4", "vu04"}) {
      reset(); config.setValueByPath("ExperimentalMixedDecoder", "False"); engine->setConfig(config);
      type(prefix); const auto nativePrefix = ic->inputPanel().preedit().toString();
      key("Escape"); reset();
      config.setValueByPath("ExperimentalMixedDecoder", "True"); engine->setConfig(config);
      for (auto literal : {"16.25", "73.6%"}) {
        reset(); type(std::string(prefix) + literal);
        expect(nativePrefix + literal); key("Return");
      }
    }
    for (auto version : {"v3.2", "v3.2.1", "Q4.1"}) {
      reset(); type(version); expect(std::string(version) + " "); key("space");
    }
    for (auto layout : {"Default Keyboard", "Hsu's Keyboard"}) {
      reset(); config.setValueByPath("Layout", layout); engine->setConfig(config);
      const bool hsu = std::string(layout) == "Hsu's Keyboard";
      for (auto unit : {"48MP", "30FPS"}) {
        reset(); type(std::string(hsu ? "xhf" : "ji3") + unit + (hsu ? "nef" : "su3"));
        expect(std::string("我") + unit + "你"); key("Return");
      }
    }
    reset(); config.setValueByPath("Layout", "Default Keyboard"); engine->setConfig(config);
    // Ensure the client sees committed English before an empty preedit update.
    const auto initialFlags = ic->capabilityFlags();
    for (bool inlinePreedit : {false, true}) {
      ic->setCapabilityFlags(inlinePreedit ? initialFlags | CapabilityFlag::Preedit :
          initialFlags & ~CapabilityFlags(CapabilityFlag::Preedit));
      for (auto confirmation : {"space", "Return", "Control+Return"}) {
        reset(); type("english");
        expect(std::string("english") + (std::string(confirmation) == "space" ? " " : ""));
        observeCommitOrder = true; sawCommit = false; clearedBeforeCommit = false;
        key(confirmation);
        observeCommitOrder = false;
        FCITX_ASSERT(sawCommit && !clearedBeforeCommit);
      }
      reset(); type("english"); const auto beforeCancel = actualCommits.size(); key("Escape");
      FCITX_ASSERT(actualCommits.size() == beforeCancel);
      FCITX_ASSERT(ic->inputPanel().preedit().empty());
      FCITX_ASSERT(ic->inputPanel().clientPreedit().empty());
    }
    ic->setCapabilityFlags(initialFlags);
    // Punctuation is editable until confirmed or followed by another key.
    for (auto layout : {"Default Keyboard", "Hsu's Keyboard"}) {
      config.setValueByPath("Layout", layout); engine->setConfig(config);
      for (auto pair : {std::pair{",", "，"}, {".", "。"}, {"?", "？"},
                        {"!", "！"}, {";", "；"}, {":", "："}}) {
        reset(); const auto beforeSymbol = actualCommits.size();
        type(pair.first);
        FCITX_ASSERT(actualCommits.size() == beforeSymbol);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == pair.first);
        FCITX_ASSERT(!ic->inputPanel().candidateList());
        key("Down");
        FCITX_ASSERT(ic->inputPanel().candidateList()->size() >= 2);
        key("Down");
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == pair.second);
        key("Return");
        FCITX_ASSERT(actualCommits.size() == beforeSymbol);
        expect(pair.second); key("Return");
      }
      reset(); type(","); key("BackSpace");
      FCITX_ASSERT(ic->inputPanel().preedit().empty());
      reset(); type("?"); key("Escape");
      FCITX_ASSERT(ic->inputPanel().preedit().empty());
      reset(); type(","); key("Down");
      ic->inputPanel().candidateList()->candidate(2).select(ic);
      expect("、"); key("Return");
      reset(); type("hello"); expect("hello"); type(",");
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == ",");
      expect(","); type("x"); key("Escape");
      reset(); type(std::string(layout) == "Default Keyboard" ? "ji3" : "xhf");
      const auto beforeChinesePunctuation = actualCommits.size();
      type(",");
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == "我，");
      key("Return");
      FCITX_ASSERT(actualCommits.size() == beforeChinesePunctuation);
      type(std::string(layout) == "Default Keyboard" ? "su3" : "nef");
      key("Home");
      FCITX_ASSERT(ic->inputPanel().preedit().cursor() == 0);
      key("Down"); FCITX_ASSERT(ic->inputPanel().candidateList());
      ic->inputPanel().candidateList()->candidate(0).select(ic);
      FCITX_ASSERT(ic->inputPanel().preedit().toString().find("，") != std::string::npos);
      FCITX_ASSERT(actualCommits.size() == beforeChinesePunctuation);
      expect(ic->inputPanel().preedit().toString()); key("Return");
    }
    reset(); config.setValueByPath("Layout", "Default Keyboard"); engine->setConfig(config);
    reset(); const auto beforePhonetic = actualCommits.size(); type("su.3");
    FCITX_ASSERT(actualCommits.size() == beforePhonetic);
    FCITX_ASSERT(utf8::lengthValidated(ic->inputPanel().preedit().toString()) == 1);
    key("Escape");
    for (auto policy : {"Clear", "Commit default selection", "Commit current preedit"}) {
      reset(); config.setValueByPath("SwitchInputMethodBehavior", policy); engine->setConfig(config);
      type("ji3"); type(",");
      if (std::string(policy) != "Clear") expect("我，");
      key("Control+space"); key("Control+space");
      FCITX_ASSERT(ic->inputPanel().preedit().empty());
    }
    // Explicit reversal changes interpretation without losing keys or committing.
    for (auto layout : {"Default Keyboard", "Hsu's Keyboard"}) {
      config.setValueByPath("Layout", layout); engine->setConfig(config);
      reset(); const auto beforeReverse = actualCommits.size();
      const std::string ambiguous = std::string(layout) == "Default Keyboard" ? "u" : "my";
      type(ambiguous); key("Control+Shift+Return");
      FCITX_ASSERT(ic->inputPanel().preedit().toString() != ambiguous);
      key("Control+Shift+Return");
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == ambiguous);
      FCITX_ASSERT(actualCommits.size() == beforeReverse);
      expect(ambiguous); key("Return");
    }
    reset(); config.setValueByPath("Layout", "Default Keyboard"); engine->setConfig(config);
    config.setValueByPath("Layout", "Hsu's Keyboard"); engine->setConfig(config);
    reset(); type("my"); key("Control+Shift+Return"); key("space");
    const auto beforeNativeReverse = actualCommits.size();
    key("Control+Shift+Return");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "my");
    FCITX_ASSERT(actualCommits.size() == beforeNativeReverse);
    expect("my"); key("Return");
    reset(); type("e "); type("en"); expect("一en"); key("Control+Return");
    reset(); type("e "); type("my"); key("Control+Shift+Return");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "一my");
    expect("一my"); key("Return");
    reset(); type("xhfdlfdlf");
    const auto multiChinese = ic->inputPanel().preedit().toString();
    key("Control+Shift+Return");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "xhfdlfdlf");
    key("Control+Shift+Return");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == multiChinese);
    expect(multiChinese); key("Return");
    // Unknown Latin text alone must not become strong evidence against a first tone.
    config.setValueByPath("Layout", "Hsu's Keyboard"); engine->setConfig(config);
    reset(); type("qzxvblorp"); expect("qzxvblorp "); key("space");
    type("gk"); key("space");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "剛");
    expect("剛"); key("Return");
    // Learning requires confirmation; toggling then cancelling does not teach.
    config.setValueByPath("LearnLanguagePreferences", "True"); engine->setConfig(config);
    reset(); type("my"); key("Control+Shift+Return"); key("Escape");
    reset(); type("my"); FCITX_ASSERT(ic->inputPanel().preedit().toString() == "my"); key("Escape");
    for (int repeat = 0; repeat < 3; ++repeat) {
      reset(); type("my"); key("Control+Shift+Return");
      auto chosenChinese = ic->inputPanel().preedit().toString();
      expect(chosenChinese); key("Return");
    }
    reset(); type("my");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() != "my");
    expect("my"); key("Control+Return"); // Raw exit remains available even with a learned choice.
    config.setValueByPath("ClearLanguagePreferences", "True"); engine->setConfig(config);
    config.setValueByPath("ClearLanguagePreferences", "False");
    reset(); type("my"); FCITX_ASSERT(ic->inputPanel().preedit().toString() == "my"); key("Escape");
    for (int repeat = 0; repeat < 3; ++repeat) {
      reset(); type("gk"); key("Control+Shift+Return"); key("Control+Shift+Return");
      expect("gk "); key("space");
    }
    reset(); type("gk"); expect("gk "); key("space");
    config.setValueByPath("ClearLanguagePreferences", "True"); engine->setConfig(config);
    config.setValueByPath("ClearLanguagePreferences", "False");
    // Both layouts learn only explicitly confirmed reversals, including
    // standard tone digits. Default Enter and cancellation are not feedback.
    for (auto layout : {"Default Keyboard", "Hsu's Keyboard"}) {
      reset(); config.setValueByPath("Layout", layout);
      config.setValueByPath("ClearLanguagePreferences", "True"); engine->setConfig(config);
      config.setValueByPath("ClearLanguagePreferences", "False");
      const std::string ambiguous = std::string(layout) == "Default Keyboard" ? "g4" : "my";
      type(ambiguous); const auto original = ic->inputPanel().preedit().toString(); key("Escape");
      for (int repeat = 0; repeat < 4; ++repeat) {
        reset(); type(ambiguous); expect(original); key("Return");
      }
      FCITX_ASSERT(!std::filesystem::exists(root / "config/mixed-chewing/language-preferences.tsv"));
      reset(); type(ambiguous);
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == original); key("Escape");
      std::string learned;
      for (int repeat = 0; repeat < 3; ++repeat) {
        reset(); type(ambiguous); key("Control+Shift+Return");
        learned = ic->inputPanel().preedit().toString();
        FCITX_ASSERT(learned != original);
        expect(learned); key("Return");
      }
      reset(); type(ambiguous);
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == learned);
      key("Control+Shift+F12");
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == original);
      key("Escape");
      // Turning learning off must neither apply nor accumulate corrections.
      config.setValueByPath("LearnLanguagePreferences", "False"); engine->setConfig(config);
      for (int repeat = 0; repeat < 3; ++repeat) {
        reset(); type(ambiguous); key("Control+Shift+Return");
        expect(ic->inputPanel().preedit().toString()); key("Return");
      }
      config.setValueByPath("LearnLanguagePreferences", "True"); engine->setConfig(config);
      reset(); type(ambiguous);
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == original); key("Escape");
    }
    // Normal typing learns an unambiguous unknown word after three commits,
    // without reversal, candidate selection, or visiting the dictionary UI.
    for (auto layout : {"Default Keyboard", "Hsu's Keyboard"}) {
      reset(); config.setValueByPath("Layout",layout);
      config.setValueByPath("ClearLanguagePreferences","True"); engine->setConfig(config);
      config.setValueByPath("ClearLanguagePreferences","False");
      const auto file = root / "config/mixed-chewing/personal-terms.tsv";
      for (int i = 0; i < 3; ++i) {
        reset(); type("qzxvblorp"); expect("qzxvblorp "); key("space");
        PersonalDictionary learned; learned.load(file);
        bool found = false;
        for (const auto &t : learned.terms()) if (t.kind == 'A' && t.text == "qzxvblorp") found = true;
        FCITX_ASSERT(found == (i == 2)) << layout << i;
      }
      EnglishLexicon learnedLexicon;
      learnedLexicon.reload(root / "config",true,true);
      FCITX_ASSERT(learnedLexicon.isPersonalWord("qzxvblorp"));
      learnedLexicon.reload(root / "config",true,false);
      FCITX_ASSERT(!learnedLexicon.isPersonalWord("qzxvblorp"));
      for (int i = 0; i < 3; ++i) {
        reset(); type("qzxv42"); expect("qzxv42 "); key("space");
        reset(); type("qzxvcancel"); key("Escape");
      }
      if (std::string(layout) == "Default Keyboard")
        for (int i = 0; i < 3; ++i) { reset(); type("hwf"); expect("hwf "); key("space"); }
      PersonalDictionary rejected; rejected.load(file);
      for (const auto &t : rejected.terms()) {
        FCITX_ASSERT(t.text != "hwf"); // Valid 好 in Hsu, never auto-share as English.

        FCITX_ASSERT(t.text != "qzxv42"); FCITX_ASSERT(t.text != "qzxvcancel");
      }
      // Deleting an automatic word is negative feedback, not an invitation to
      // immediately add it again from its old frequency count.
      RawConfig removeWord; removeWord.setValueByPath("PersonalDictionaryAction","移除英文詞");
      removeWord.setValueByPath("PersonalTermText","qzxvblorp");
      engine->setSubConfig("personal",removeWord);
      for (int i = 0; i < 3; ++i) { reset(); type("qzxvblorp"); expect("qzxvblorp "); key("space"); }
      PersonalDictionary removed; removed.load(file);
      FCITX_ASSERT(removed.blockedAutomatic("qzxvblorp"));
      config.setValueByPath("LearnLanguagePreferences","False"); engine->setConfig(config);
      for (int i = 0; i < 3; ++i) { reset(); type("qzxvother"); expect("qzxvother "); key("space"); }
      removed.load(file);
      for (const auto &t : removed.terms()) FCITX_ASSERT(t.text != "qzxvother");
      config.setValueByPath("LearnLanguagePreferences","True");
      config.setValueByPath("ClearLanguagePreferences","True"); engine->setConfig(config);
      config.setValueByPath("ClearLanguagePreferences","False");
      removed.load(file); FCITX_ASSERT(!removed.blockedAutomatic("qzxvblorp"));
    }
    // Clicking an explicit pure-English interpretation also teaches, while
    // the default Enter path above does not. This exercises candidate feedback.
    reset(); config.setValueByPath("Layout", "Default Keyboard");
    config.setValueByPath("ClearLanguagePreferences", "True"); engine->setConfig(config);
    config.setValueByPath("ClearLanguagePreferences", "False");
    for (int repeat = 0; repeat < 3; ++repeat) {
      reset(); type("g4"); key("Shift+Down");
      auto list = ic->inputPanel().candidateList(); FCITX_ASSERT(list);
      int englishIndex = -1;
      for (int i = 0; i < list->size(); ++i)
        if (list->candidate(i).text().toString() == "g4") { englishIndex = i; break; }
      FCITX_ASSERT(englishIndex >= 0);
      expect("g4"); list->candidate(englishIndex).select(ic);
    }
    reset(); type("g4");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "g4"); key("Escape");
    config.setValueByPath("ClearLanguagePreferences", "True"); engine->setConfig(config);
    config.setValueByPath("ClearLanguagePreferences", "False");
    config.setValueByPath("LearnLanguagePreferences", "False");
    config.setValueByPath("Layout", "Default Keyboard"); engine->setConfig(config);
    reset();
    // Hold-out literal formats must survive without artificial word separators.
    for (auto layout : {"Default Keyboard", "Hsu's Keyboard"}) {
      config.setValueByPath("Layout", layout); engine->setConfig(config);
      const bool hsu = std::string(layout) == "Hsu's Keyboard";
      for (auto literal : {"2027", "08:45", "13.75", "25%", "sensor_19", "v1.3.7", "720p", "8K"}) {
        reset(); type(std::string(hsu ? "xhf" : "ji3") + literal + (hsu ? "nef" : "su3"));
        expect(std::string("我") + literal + "你"); key("Return");
      }
      reset(); type(std::string(hsu ? "xhf" : "ji3") + "coffee" + (hsu ? "nef" : "su3"));
      expect("我coffee你"); key("Return");
    }
    reset(); config.setValueByPath("Layout", "Default Keyboard"); engine->setConfig(config);
    // Explicit edits above may teach another native homophone; compare
    // automatic conversion with the same native dictionary, not a fixed glyph.
    reset(); config.setValueByPath("ExperimentalMixedDecoder", "False"); engine->setConfig(config);
    type("18"); key("space"); const auto nativeEight = ic->inputPanel().preedit().toString();
    reset(); config.setValueByPath("ExperimentalMixedDecoder", "True"); engine->setConfig(config);
    type("18"); key("space");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == nativeEight); key("Escape");
    reset(); type("hello"); expect("hello "); key("space");
    for (auto number : {"18", "2/3", "2", "0.95"}) {
      type(number); expect(std::string(number) + " "); key("space");
    }
    reset(); type("18"); expect("18"); key("Control+Return");
    // A completed English word must not donate its ending to a first tone
    // merely because Space is pressed after Chinese context.
    config.setValueByPath("Layout", "Hsu's Keyboard"); engine->setConfig(config);
    for (auto word : {"station", "diagram", "voltage", "packet", "thank", "camera", "garden", "weather", "oxygen"}) {
      reset(); type("e "); type(word);
      expect(std::string("一") + word + " "); key("space");
    }
    reset(); type("hello"); expect("hello "); key("space");
    type("new-comer"); expect("new-comer "); key("space");
    for (auto past : {"opened", "reviewed", "scanned", "uploaded", "limited", "benched", "delayed", "packed", "painted", "signed"}) {
      reset(); type(std::string("xhf") + past + "nef");
      expect(std::string("我") + past + "你"); key("Return");
    }
    reset(); type("hellogk"); expect("hello剛"); key("space");
    reset(); type("e "); type("qzxvblorp"); expect("一qzxvblorp "); key("space");
    reset(); config.setValueByPath("Layout", "Default Keyboard"); engine->setConfig(config);
    // Long candidate labels stay bounded; their payload remains complete.
    type(std::string(140, 'z'));
    FCITX_ASSERT(!ic->inputPanel().candidateList());
    FCITX_ASSERT(ic->inputPanel().auxDown().empty());
    key("Shift+Down");
    auto compactList = ic->inputPanel().candidateList();
    FCITX_ASSERT(compactList->layoutHint() == CandidateLayoutHint::Vertical);
    FCITX_ASSERT(compactList->candidate(0).text().toString().size() < 60);
    expect(std::string(140, 'z')); compactList->candidate(0).select(ic);
    reset();
    const std::string sample = "ji32/32/3callsu3";
    std::string longMixed;
    for (int i = 0; i < 4; ++i) longMixed += sample;
    type(longMixed);
    FCITX_ASSERT(!ic->inputPanel().candidateList());
    key("Shift+Down"); key("Shift+Up");
    FCITX_ASSERT(utf8::lengthValidated(ic->inputPanel().preedit().toString()) > 24);
    FCITX_ASSERT(ic->inputPanel().candidateList()->size() <= 5);
    for (int i = 0; i < ic->inputPanel().candidateList()->size(); ++i)
      FCITX_ASSERT(utf8::lengthValidated(ic->inputPanel().candidateList()->candidate(i).text().toString()) <= 29);
    for (int i = 0; i < 5; ++i) key("Shift+Down");
    auto fullSelectedCandidate = ic->inputPanel().preedit().toString();
    FCITX_ASSERT(ic->inputPanel().candidateList()->size() <= 5);
    auto selectedList = ic->inputPanel().candidateList();
    expect(fullSelectedCandidate); selectedList->candidate(selectedList->cursorIndex()).select(ic);
    reset();
    auto before = actualCommits.size();
    type(sample);
    FCITX_ASSERT(actualCommits.size() == before);
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "我等等call你") << ic->inputPanel().preedit().toString();
    expect("我等等call你"); key("Return");
    reset(); type(sample); expect("我等等call你"); key("space");
    FCITX_ASSERT(ic->inputPanel().preedit().empty());
    reset(); type(sample); expect(sample); key("Control+Return");
    // Unknown words ending in a plausible first-tone key stay literal at space.
    for (auto word : {"qzxvblorp", "qzxvblork", "qzxvblorx"}) {
      reset(); type(word); expect(std::string(word) + " "); key("space");
    }
    // Buffer limits preserve the entire original input rather than dropping keys.
    reset(); type(std::string(140, 'z')); expect(std::string(140, 'z')); key("Control+Return");
    reset(); type("ji3");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "我");
    key("BackSpace"); FCITX_ASSERT(ic->inputPanel().preedit().toString() == "ji");
    type("3"); FCITX_ASSERT(ic->inputPanel().preedit().toString() == "我");
    key("Escape"); FCITX_ASSERT(ic->inputPanel().preedit().empty());
    reset(); type(sample); key("Shift+Down");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "我等等call你");
    key("Shift+Down");
    const auto alternative = ic->inputPanel().preedit().toString();
    FCITX_ASSERT(alternative != "我等等call你");
    expect(alternative); key("Return");
    reset(); before = actualCommits.size(); type("su3cl3ji3");
    FCITX_ASSERT(!ic->inputPanel().candidateList());
    key("Left"); key("Left");
    FCITX_ASSERT(actualCommits.size() == before);
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "你好我");
    FCITX_ASSERT(ic->inputPanel().preedit().cursor() == 3);
    FCITX_ASSERT(!ic->inputPanel().candidateList());
    key("Down");
    FCITX_ASSERT(ic->inputPanel().candidateList()->size() > 1);
    ic->inputPanel().candidateList()->candidate(1).select(ic);
    const auto earlierCorrection = ic->inputPanel().preedit().toString();
    FCITX_ASSERT(earlierCorrection.ends_with("好我"));
    key("End"); type("ji3");
    const auto afterContinuation = ic->inputPanel().preedit().toString();
    FCITX_ASSERT(afterContinuation.starts_with(earlierCorrection.substr(0, 3)));
    FCITX_ASSERT(actualCommits.size() == before);
    expect(afterContinuation); key("Return");
    reset(); type("su3cl3ji3"); key("Home");
    FCITX_ASSERT(ic->inputPanel().preedit().cursor() == 0);
    key("End"); FCITX_ASSERT(ic->inputPanel().preedit().cursor() == 9);
    key("Escape"); FCITX_ASSERT(ic->inputPanel().preedit().empty());
    // Latin navigation commits before forwarding the movement to the client,
    // without inserting a separator or swallowing the following word.
    for (auto layout : {"Default Keyboard", "Hsu's Keyboard"}) {
      reset(); config.setValueByPath("Layout", layout); engine->setConfig(config);
      for (auto word : {"hello", "desktop", "qzxvblorp", "48MP"}) {
        reset(); type(word); expect(word);
        FCITX_ASSERT(!key("Right"));
        FCITX_ASSERT(ic->inputPanel().preedit().empty());
        expect("world "); type("world ");
      }
    }
    // Cursor moves at the right edge must stay inside the composition.
    for (auto layout : {"Default Keyboard", "Hsu's Keyboard"}) {
      reset(); config.setValueByPath("Layout", layout); engine->setConfig(config);
      before = actualCommits.size();
      type(std::string(layout) == "Default Keyboard" ? "su3cl3ji3" : "xhfdlfdlf");
      const auto original = ic->inputPanel().preedit().toString();
      FCITX_ASSERT(key("Right"));
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == original) << layout << " before=" << original << " after=" << ic->inputPanel().preedit().toString();
      key("Left");
      const auto nativeText = ic->inputPanel().preedit().toString();
      FCITX_ASSERT(key("Right"));
      FCITX_ASSERT(key("Right"));
      FCITX_ASSERT(actualCommits.size() == before);
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == nativeText);
      FCITX_ASSERT(ic->inputPanel().preedit().cursor() == nativeText.size());
      key("Home"); FCITX_ASSERT(key("Left"));
      FCITX_ASSERT(ic->inputPanel().preedit().cursor() == 0);
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == nativeText);
      key("Escape");
    }
    reset(); config.setValueByPath("Layout", "Default Keyboard"); engine->setConfig(config);
    // Down opens native Chinese candidates without Tab or early commits.
    reset(); type(sample); before = actualCommits.size(); key("Down");
    FCITX_ASSERT(actualCommits.size() == before);
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "我等等call你") << ic->inputPanel().preedit().toString();
    FCITX_ASSERT(ic->inputPanel().candidateList()->size() > 1);
    ic->inputPanel().candidateList()->candidate(1).select(ic);
    auto corrected = ic->inputPanel().preedit().toString();
    FCITX_ASSERT(corrected.starts_with("我等等call"));
    expect(corrected); key("Return");
    reset(); type(sample); key("Down"); expect(sample); key("Control+Return");
    reset(); type(sample); key("Down");
    const auto beforeClosingMenu = ic->inputPanel().preedit().toString();
    key("Escape");
    FCITX_ASSERT(!ic->inputPanel().candidateList());
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == beforeClosingMenu);
    key("Escape"); FCITX_ASSERT(ic->inputPanel().preedit().empty());
    reset(); type("ji3"); key("Down");
    FCITX_ASSERT(ic->inputPanel().candidateList()->size() > 1);
    ic->inputPanel().candidateList()->candidate(1).select(ic);
    corrected = ic->inputPanel().preedit().toString(); expect(corrected); key("Return");
    reset(); type(sample); key("Down");
    ic->inputPanel().candidateList()->candidate(0).select(ic);
    key("BackSpace");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "我等等call") << ic->inputPanel().preedit().toString();
    for (int i = 0; i < 5; ++i) key("BackSpace");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "我等");
    expect("我等"); key("Return");
    reset(); type(sample); key("Down");
    auto beforePaste = ic->inputPanel().preedit().toString();
    expect(beforePaste); key("Control+v");
    FCITX_ASSERT(ic->inputPanel().preedit().empty());
    reset(); type(sample);
    key("Shift+Down"); key("Shift+Down");
    auto clicked = ic->inputPanel().preedit().toString();
    expect(clicked); ic->inputPanel().candidateList()->candidate(1).select(ic);
    for (auto layout : {"Default Keyboard", "Hsu's Keyboard"}) {
      reset(); config.setValueByPath("Layout", layout); engine->setConfig(config);
      for (auto word : {"bed", "qzxvblorp", "xyz987", "iccpcustom42", "python3", "desktop"}) {
        reset(); type(word);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == word) << layout << word;
        expect(std::string(word) + " "); key("space");
      }
      expect(" "); key("space");
      reset(); type("qzxv"); key("BackSpace"); type("m");
      expect("qzxm"); key("Return");
    }
    reset(); before = actualCommits.size(); type("xhfdlfdlf");
    FCITX_ASSERT(!ic->inputPanel().candidateList());
    key("Left"); key("Left");
    FCITX_ASSERT(actualCommits.size() == before);
    FCITX_ASSERT(ic->inputPanel().preedit().toString().ends_with("等等"));
    FCITX_ASSERT(utf8::lengthValidated(ic->inputPanel().preedit().toString()) == 3);
    FCITX_ASSERT(ic->inputPanel().preedit().cursor() == 3);
    key("Down"); FCITX_ASSERT(ic->inputPanel().candidateList());
    ic->inputPanel().candidateList()->candidate(0).select(ic);
    auto hsuRevised = ic->inputPanel().preedit().toString();
    expect(hsuRevised); key("Return");
    reset(); before = actualCommits.size(); type("e "); type("en");
    key("Left");
    FCITX_ASSERT(actualCommits.size() == before);
    FCITX_ASSERT(ic->inputPanel().preedit().cursor() == 3);
    FCITX_ASSERT(utf8::lengthValidated(ic->inputPanel().preedit().toString()) == 2);
    key("Escape"); FCITX_ASSERT(ic->inputPanel().preedit().empty());
    reset(); type("gk"); key("space");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "剛");
    expect("剛"); key("Return");
    reset(); type("Gk"); expect("Gk "); key("space");
    reset(); type("gk"); expect("gk"); key("Control+Return");
    reset(); type("e"); key("space"); type("gk"); key("space");
    FCITX_ASSERT(utf8::lengthValidated(ic->inputPanel().preedit().toString()) == 2);
    FCITX_ASSERT(ic->inputPanel().preedit().toString().find("gk") == std::string::npos);
    expect(ic->inputPanel().preedit().toString()); key("Return");
    reset(); type("my"); expect("my "); key("space");
    reset(); type("hello"); expect("hello "); key("space");
    type("my"); expect("my "); key("space");
    type("gk"); expect("gk "); key("space");
    reset(); type("e"); key("space"); type("my"); key("space");
    FCITX_ASSERT(utf8::lengthValidated(ic->inputPanel().preedit().toString()) == 2);
    FCITX_ASSERT(ic->inputPanel().preedit().toString().find("my") == std::string::npos);
    expect(ic->inputPanel().preedit().toString()); key("Return");
    // A real separator after a first tone must not open candidates and swallow English.
    for (auto layout : {"Default Keyboard", "Hsu's Keyboard"}) {
      reset(); config.setValueByPath("Layout", layout); engine->setConfig(config);
      const bool hsu = std::string(layout) == "Hsu's Keyboard";
      type(hsu ? "cek " : "vu; ");
      auto xiang = ic->inputPanel().preedit().toString();
      FCITX_ASSERT(!xiang.empty());
      expect(xiang + " "); key("space");
      FCITX_ASSERT(!ic->inputPanel().candidateList());
      type("support"); expect("support "); key("space");
      type("coffee"); expect("coffee "); key("space");
      reset(); type("e"); expect("e"); key("Control+Return");
      for (auto word : {"me", "up"}) {
        reset(); type(word); expect(std::string(word) + " "); key("space");
      }
    }
    reset(); config.setValueByPath("Layout", "Default Keyboard"); engine->setConfig(config);
    type("English"); expect("English "); key("space");
    type("wu0 "); FCITX_ASSERT(ic->inputPanel().preedit().toString() == "天");
    expect("天"); key("Return");
    reset(); config.setValueByPath("Layout", "Hsu's Keyboard"); engine->setConfig(config);
    expect("，"); frontend->call<ITestFrontend::sendKeyEvent>(uuid, Key(Key::keySymFromUnicode(0xff0c)), false);
    type("mafemt "); FCITX_ASSERT(ic->inputPanel().preedit().toString() == "每天");
    expect("每天"); key("Return");
    reset(); expect("，"); frontend->call<ITestFrontend::sendKeyEvent>(uuid, Key(Key::keySymFromUnicode(0xff0c)), false);
    expect(" "); key("space"); type("me");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "me");
    expect("me "); key("space");
    // First-tone spaces must form native Chinese and keep phrase selection.
    reset(); config.setValueByPath("ExperimentalMixedDecoder", "False"); engine->setConfig(config);
    type("e cl ");
    const auto firstToneReference = ic->inputPanel().preedit().toString();
    FCITX_ASSERT(utf8::lengthValidated(firstToneReference) == 2);
    reset(); config.setValueByPath("ExperimentalMixedDecoder", "True"); engine->setConfig(config);
    reset(); before = actualCommits.size();
    type("e cl ");
    FCITX_ASSERT(actualCommits.size() == before);
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == firstToneReference)
        << ic->inputPanel().preedit().toString() << " native=" << firstToneReference;
    expect(firstToneReference); key("Return");
    reset(); type("e "); type("desktop");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "一desktop");
    expect("一desktop "); key("space");
    reset(); type("e "); key("BackSpace");
    FCITX_ASSERT(ic->inputPanel().preedit().empty());
    type("bed"); expect("bed "); key("space");
    reset(); type("e "); type("qzxvblorp");
    expect("一qzxvblorp "); key("space");
    reset(); config.setValueByPath("Layout", "Default Keyboard"); engine->setConfig(config);
    type("u "); FCITX_ASSERT(ic->inputPanel().preedit().toString() == "一");
    expect("一"); key("Return");
    reset(); config.setValueByPath("Layout", "Hsu's Keyboard"); engine->setConfig(config);
    reset(); type("e "); key("Down");
    FCITX_ASSERT(ic->inputPanel().candidateList());
    FCITX_ASSERT(ic->inputPanel().candidateList()->size() > 1);
    ic->inputPanel().candidateList()->candidate(1).select(ic);
    auto nativeChoice = ic->inputPanel().preedit().toString();
    FCITX_ASSERT(!nativeChoice.empty()); expect(nativeChoice); key("Return");
    reset(); type("jxj"); key("Down");
    auto nativeList = ic->inputPanel().candidateList();
    int zhu = -1;
    std::string previousHead;
    for (int page = 0; page < 128 && zhu < 0; ++page) {
      nativeList = ic->inputPanel().candidateList(); FCITX_ASSERT(nativeList && nativeList->size() <= 5);
      const auto head = nativeList->candidate(0).text().toString();
      if (head == previousHead) break;
      previousHead = head;
      for (int i = 0; i < nativeList->size(); ++i)
        if (nativeList->candidate(i).text().toString() == "註") { zhu = i; break; }
      if (zhu < 0) key("Right");
    }
    FCITX_ASSERT(zhu >= 0);
    nativeList->candidate(zhu).select(ic); key("End");
    type("en");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "註ㄧㄣ") << ic->inputPanel().preedit().toString();
    key("space");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "註音") << ic->inputPanel().preedit().toString();
    expect("註音"); key("Return");
    type("en");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "ㄧㄣ");
    FCITX_ASSERT(!ic->inputPanel().candidateList());
    expect("音"); key("Return");
    type("en"); expect("en"); key("Control+Return");
    // Provisional phonetics must not consume a genuine English continuation.
    reset(); type("e "); auto nativePrefix = ic->inputPanel().preedit().toString();
    type("english"); expect(nativePrefix + "english "); key("space");
    // English context protects lowercase abbreviations that can be Zhuyin.
    type("English"); expect("English "); key("space");
    type("cl"); expect("cl "); key("space");
    // Earlier manual selections may have taught the native user dictionary.
    // The live preview must honor that same dictionary, including before English.
    reset(); config.setValueByPath("ExperimentalMixedDecoder", "False"); engine->setConfig(config);
    type("xhfdlfdlf");
    const auto learnedPrefix = ic->inputPanel().preedit().toString();
    key("Escape"); reset();
    config.setValueByPath("ExperimentalMixedDecoder", "True"); engine->setConfig(config);
    type("xhfdlfdlfcallnef");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == learnedPrefix + "call你") << ic->inputPanel().preedit().toString();
    expect(learnedPrefix + "call你"); key("Return");
    reset(); type("bedcallfaj");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "鼻call費");
    expect("鼻call費"); key("Return");
    type("xnjted");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "問題") << ic->inputPanel().preedit().toString();
    expect("問題"); key("Return");
    // Chinese direction persists, while reset restores neutral English choice.
    type("bed"); FCITX_ASSERT(ic->inputPanel().preedit().toString() == "鼻");
    expect("鼻"); key("Return");
    reset(); type("bed"); expect("bed"); key("Return");
    reset(); type("fa"); key("Tab"); key("space");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "非");
    expect("非"); key("Return");
    for (auto policy : {"Clear", "Commit default selection", "Commit current preedit"}) {
      reset(); config.setValueByPath("SwitchInputMethodBehavior", policy); engine->setConfig(config);
      type("bedcallfaj");
      if (std::string(policy) != "Clear") expect("鼻call費");
      key("Control+space"); key("Control+space");
      FCITX_ASSERT(ic->inputPanel().preedit().empty());
      type("bed"); expect("bed"); key("Return");
      reset(); type("xhfdlfdlfcallnef"); key("Down");
      auto selectedPreedit = ic->inputPanel().preedit().toString();
      if (std::string(policy) != "Clear") expect(selectedPreedit);
      key("Control+space"); key("Control+space");
      FCITX_ASSERT(ic->inputPanel().preedit().empty());
    }
    reset(); type("bedcallfaj"); expect("鼻call費"); key("Control+v");
    // Disabling the preview restores the original Hsu input path.
    reset(); config.setValueByPath("ExperimentalMixedDecoder", "False"); engine->setConfig(config);
    type("fa"); key("space");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "非");
    expect("非"); key("Return");
    // Protected contexts pass keys through without composition or commits.
    const auto normalFlags = ic->capabilityFlags();
    for (auto flag : {CapabilityFlag::Terminal, CapabilityFlag::Password, CapabilityFlag::Sensitive}) {
      reset();
      const auto commitsBefore = actualCommits.size();
      ic->setCapabilityFlags(normalFlags | flag);
      KeyEvent protectedKey(ic, Key("a"));
      engine->keyEvent(*instance.inputMethodEntry(ic), protectedKey);
      FCITX_ASSERT(!protectedKey.accepted());
      FCITX_ASSERT(ic->inputPanel().preedit().empty());
      FCITX_ASSERT(ic->inputPanel().clientPreedit().empty());
      FCITX_ASSERT(!ic->inputPanel().candidateList());
      FCITX_ASSERT(actualCommits.size() == commitsBefore);
      ic->setCapabilityFlags(normalFlags);
    }
    // Wayland may report the desktop application ID instead of the binary name.
    for (auto program : {"konsole", "org.kde.konsole", "org.kde.konsole.desktop"}) {
      auto terminalUuid = frontend->call<ITestFrontend::createInputContext>(program);
      auto *terminalIc = instance.inputContextManager().findByUUID(terminalUuid);
      const auto commitsBefore = actualCommits.size();
      for (auto sym : {"a", "space", "Return"}) {
        KeyEvent terminalKey(terminalIc, Key(sym));
        engine->keyEvent(*instance.inputMethodEntry(ic), terminalKey);
        FCITX_ASSERT(!terminalKey.accepted());
        FCITX_ASSERT(terminalIc->inputPanel().preedit().empty());
        FCITX_ASSERT(terminalIc->inputPanel().clientPreedit().empty());
        FCITX_ASSERT(!terminalIc->inputPanel().candidateList());
      }
      FCITX_ASSERT(actualCommits.size() == commitsBefore);
    }
    // Terminal Chinese is opt-in for this focus session, with no implicit commit.
    for (auto experimental : {"False", "True"}) {
      config.setValueByPath("ExperimentalMixedDecoder", experimental); engine->setConfig(config);
      reset();
      auto terminalUuid = frontend->call<ITestFrontend::createInputContext>("org.kde.konsole");
      auto *terminalIc = instance.inputContextManager().findByUUID(terminalUuid);
      auto terminalKey = [&](const char *sym) {
        KeyEvent event(terminalIc, Key(sym));
        engine->keyEvent(*instance.inputMethodEntry(ic), event);
        return event.accepted();
      };
      const auto commitsBefore = actualCommits.size();
      FCITX_ASSERT(!terminalKey("a"));
      FCITX_ASSERT(terminalKey("Control+Shift+space"));
      terminalKey("x"); terminalKey("h"); terminalKey("f");
      FCITX_ASSERT(!terminalIc->inputPanel().preedit().empty());
      FCITX_ASSERT(terminalKey("Control+Shift+space"));
      FCITX_ASSERT(terminalIc->inputPanel().preedit().empty());
      FCITX_ASSERT(!terminalKey("a"));
      FCITX_ASSERT(terminalKey("Control+Shift+space"));
      InputContextEvent leave(terminalIc, EventType::InputContextFocusOut);
      engine->deactivate(*instance.inputMethodEntry(ic), leave);
      FCITX_ASSERT(!terminalKey("a"));
      terminalIc->setCapabilityFlags(CapabilityFlag::Password);
      FCITX_ASSERT(terminalKey("Control+Shift+space"));
      FCITX_ASSERT(!terminalKey("a"));
      FCITX_ASSERT(terminalIc->inputPanel().preedit().empty());
      FCITX_ASSERT(actualCommits.size() == commitsBefore);
    }
    config.setValueByPath("ExperimentalMixedDecoder", "False"); engine->setConfig(config);
    config.setValueByPath("TerminalDirectInput", "False"); engine->setConfig(config);
    ic->setCapabilityFlags(normalFlags | CapabilityFlag::Terminal);
    type("fa"); key("space");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "非");
    expect("非"); key("Return");
    ic->setCapabilityFlags(normalFlags);
    // Explicit personal terms survive config reload and are shared by layouts.
    reset(); config.setValueByPath("ExperimentalMixedDecoder", "True");
    config.setValueByPath("UsePersonalDictionary", "True");
    auto manage = [&](const char *action, const char *text, const char *reading = "") {
      reset(); config.setValueByPath("PersonalDictionaryAction", action);
      config.setValueByPath("PersonalTermText", text);
      config.setValueByPath("PersonalTermReading", reading);
      RawConfig operation;
      operation.setValueByPath("PersonalDictionaryAction", action);
      operation.setValueByPath("PersonalTermText", text);
      operation.setValueByPath("PersonalTermReading", reading);
      engine->setSubConfig("personal", operation);
      config.setValueByPath("PersonalDictionaryAction", "不操作");
      config.setValueByPath("PersonalTermText", ""); config.setValueByPath("PersonalTermReading", "");
    };
    manage("新增英文詞", "gk");
    manage("新增英文詞", "ICCP-site_42");
    manage("新增中文詞", "妳好", "ㄋㄧˇ ㄏㄠˇ");
    for (auto layout : {"Default Keyboard", "Hsu's Keyboard"}) {
      reset(); config.setValueByPath("Layout", layout); engine->setConfig(config);
      type("gk"); FCITX_ASSERT(ic->inputPanel().preedit().toString() == "gk");
      expect("gk "); key("space");
      reset(); type("ICCP-site_42");
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == "ICCP-site_42");
      expect("ICCP-site_42 "); key("space");
      reset(); type((std::string(layout) == "Default Keyboard" ? "ji3" : "xhf") +
          std::string("ICCP-site_42") + (std::string(layout) == "Default Keyboard" ? "su3" : "nef"));
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == "我ICCP-site_42你") << ic->inputPanel().preedit().toString();
      expect("我ICCP-site_42你"); key("Return");
      reset(); type(std::string(layout) == "Default Keyboard" ? "su3cl3" : "nefhwf");
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == "妳好") << layout << ic->inputPanel().preedit().toString();
      expect("妳好"); key("Return");
      reset(); config.setValueByPath("ExperimentalMixedDecoder", "False"); engine->setConfig(config);
      type(std::string(layout) == "Default Keyboard" ? "su3cl3" : "nefhwf");
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == "妳好");
      expect("妳好"); key("Return");
      config.setValueByPath("ExperimentalMixedDecoder", "True"); engine->setConfig(config);

    }
    engine->reloadConfig();
    reset(); type("nefhwf"); FCITX_ASSERT(ic->inputPanel().preedit().toString() == "妳好"); key("Escape");
    manage("移除中文詞", "妳好", "ㄋㄧˇ ㄏㄠˇ");
    for (auto layout : {"Default Keyboard", "Hsu's Keyboard"}) {
      reset(); config.setValueByPath("Layout", layout); engine->setConfig(config);
      type(std::string(layout) == "Default Keyboard" ? "su3cl3" : "nefhwf");
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == "你好") << ic->inputPanel().preedit().toString();
      key("Escape");
    }
    config.setValueByPath("UsePersonalDictionary", "False"); engine->setConfig(config);
    reset(); type("gk"); key("space"); FCITX_ASSERT(ic->inputPanel().preedit().toString() == "剛"); key("Escape");
    config.setValueByPath("UsePersonalDictionary", "True"); engine->setConfig(config);
    reset(); type("gk"); expect("gk "); key("space");
    manage("移除英文詞", "gk"); manage("移除英文詞", "ICCP-site_42");
    reset(); type("gk"); key("space"); FCITX_ASSERT(ic->inputPanel().preedit().toString() == "剛"); key("Escape");
    RawConfig disablePersonal; disablePersonal.setValueByPath("UsePersonalDictionary", "False");
    disablePersonal.setValueByPath("Layout", "Default Keyboard"); // Outside subpage, ignored.
    engine->setSubConfig("personal",disablePersonal);
    RawConfig afterSubpage; engine->getConfig()->save(afterSubpage);
    FCITX_ASSERT(*afterSubpage.valueByPath("Layout") == "Hsu's Keyboard");
    RawConfig onlyMain; onlyMain.setValueByPath("LearnLanguagePreferences","False");
    engine->setConfig(onlyMain);
    RawConfig savedSettings; engine->getConfig()->save(savedSettings);
    FCITX_ASSERT(*savedSettings.valueByPath("UsePersonalDictionary") == "False");
    FCITX_ASSERT(*savedSettings.valueByPath("Layout") == "Hsu's Keyboard");
    for (auto layout : {"Hsu's Keyboard", "Default Keyboard"}) {
      reset(); config.setValueByPath("ExperimentalMixedDecoder", "True");
      config.setValueByPath("Layout", layout); engine->setConfig(config);
      const bool hsu = std::string(layout) == "Hsu's Keyboard";
      type(hsu ? "e " : "u ");
      const auto firstWord = ic->inputPanel().preedit().toString();
      type(hsu ? "by" : "18");
      const auto beforeSelection = actualCommits.size();
      key("Shift+Down");
      auto menu = ic->inputPanel().candidateList(); FCITX_ASSERT(menu);
      int eight = -1;
      for (int i = 0; i < menu->size(); ++i)
        if (menu->candidate(i).text().toString() == "八") eight = i;
      FCITX_ASSERT(eight >= 0); menu->candidate(eight).select(ic);
      FCITX_ASSERT(actualCommits.size() == beforeSelection);
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == firstWord + "八") << layout << " actual=" << ic->inputPanel().preedit().toString();
      FCITX_ASSERT(ic->inputPanel().preedit().cursor() == static_cast<int>((firstWord + "八").size()));
      key("Home"); key("Shift+Down");
      auto previous = ic->inputPanel().candidateList(); FCITX_ASSERT(previous && previous->size() > 1);
      FCITX_ASSERT(previous->size() <= 5 && previous->layoutHint() == CandidateLayoutHint::Vertical);
      key("Right"); key("Left");
      FCITX_ASSERT(actualCommits.size() == beforeSelection);
      previous = ic->inputPanel().candidateList();
      previous->candidate(1).select(ic);
      const auto corrected = ic->inputPanel().preedit().toString();
      FCITX_ASSERT(corrected.ends_with("八"));
      FCITX_ASSERT(actualCommits.size() == beforeSelection);
      key("End"); key("Left"); key("Shift+Down");
      FCITX_ASSERT(ic->inputPanel().candidateList());
      key("Escape"); expect(corrected); key("Return");
    }
    reset(); config.setValueByPath("Layout", "Hsu's Keyboard"); engine->setConfig(config);
    for (auto layout : {"Hsu's Keyboard", "Default Keyboard"}) {
      for (auto openKey : {"Down", "Shift+Down"}) {
        reset(); config.setValueByPath("ExperimentalMixedDecoder", "True");
        config.setValueByPath("Layout", layout); engine->setConfig(config);
        const std::string raw = std::string(layout) == "Hsu's Keyboard" ? "tem" : "wu0";
        type(raw); key("space"); // Complete first tone and enter native Chinese.
        const auto chinese = ic->inputPanel().preedit().toString();
        FCITX_ASSERT(utf8::lengthValidated(chinese) == 1);
        key("Home");
        const auto beforeEnglish = actualCommits.size();
        key(openKey);
        auto menu = ic->inputPanel().candidateList(); FCITX_ASSERT(menu && menu->size() <= 5);
        int english = -1;
        for (int i = 0; i < menu->size(); ++i)
          if (menu->candidate(i).text().toString() == raw) english = i;
        FCITX_ASSERT(english >= 0) << layout << " missing=" << raw;
        menu->candidate(english).select(ic);
        FCITX_ASSERT(actualCommits.size() == beforeEnglish);
        FCITX_ASSERT(!ic->inputPanel().candidateList());
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == raw);
        expect(raw + " "); key("space");
      }
    }
    FCITX_ASSERT(actualCommits == expectedCommits);
    instance.exit();
  });
  instance.exec();
}
