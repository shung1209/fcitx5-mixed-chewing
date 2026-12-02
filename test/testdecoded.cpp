// SPDX-License-Identifier: LGPL-2.1-or-later
#include "testdir.h"
#include <sstream>
#include <vector>
#include <iostream>
#include <memory>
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
  char *argv[]={a,b,c};Instance instance(3,argv);
  instance.addonManager().registerDefaultLoader(nullptr);
  std::vector<std::string> actualCommits, expectedCommits;
  auto watcher = instance.watchEvent(
      EventType::InputContextCommitString, EventWatcherPhase::PreInputMethod,
      [&](Event &event) {
        const auto text = static_cast<CommitStringEvent &>(event).text();
        if (actualCommits.size() >= expectedCommits.size())
          std::cerr << "UNEXPECTED COMMIT index=" << actualCommits.size() << " text=" << text << std::endl;
        else if (text != expectedCommits[actualCommits.size()])
          std::cerr << "COMMIT MISMATCH expected=" << expectedCommits[actualCommits.size()] << " actual=" << text << std::endl;
        actualCommits.push_back(static_cast<CommitStringEvent &>(event).text());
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
        expect(pair.second); key("Return");
      }
      reset(); type(","); key("BackSpace");
      FCITX_ASSERT(ic->inputPanel().preedit().empty());
      reset(); type("?"); key("Escape");
      FCITX_ASSERT(ic->inputPanel().preedit().empty());
      reset(); type(","); key("Down"); expect("、");
      ic->inputPanel().candidateList()->candidate(2).select(ic);
      reset(); type("hello"); expect("hello"); type(",");
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == ",");
      expect(","); type("x"); key("Escape");
      reset(); type(std::string(layout) == "Default Keyboard" ? "ji3" : "xhf");
      expect("我"); type(",");
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == "，");
      expect("，"); type("x"); key("Escape");
    }
    reset(); config.setValueByPath("Layout", "Default Keyboard"); engine->setConfig(config);
    reset(); const auto beforePhonetic = actualCommits.size(); type("su.3");
    FCITX_ASSERT(actualCommits.size() == beforePhonetic);
    FCITX_ASSERT(utf8::lengthValidated(ic->inputPanel().preedit().toString()) == 1);
    key("Escape");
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
    auto fullSecondPage = ic->inputPanel().preedit().toString();
    FCITX_ASSERT(ic->inputPanel().candidateList()->size() <= 5);
    expect(fullSecondPage); ic->inputPanel().candidateList()->candidate(0).select(ic);
    reset();
    auto before = actualCommits.size();
    type(sample);
    FCITX_ASSERT(actualCommits.size() == before);
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "我等等call你");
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
    expect(earlierCorrection); key("Return");
    reset(); type("su3cl3ji3"); key("Home");
    FCITX_ASSERT(ic->inputPanel().preedit().cursor() == 0);
    key("End"); FCITX_ASSERT(ic->inputPanel().preedit().cursor() == 9);
    key("Escape"); FCITX_ASSERT(ic->inputPanel().preedit().empty());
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
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "我等等call你");
    FCITX_ASSERT(ic->inputPanel().candidateList()->size() > 1);
    ic->inputPanel().candidateList()->candidate(1).select(ic);
    auto corrected = ic->inputPanel().preedit().toString();
    FCITX_ASSERT(corrected.starts_with("我等等call"));
    expect(corrected); key("Return");
    reset(); type(sample); key("Down"); expect(sample); key("Control+Return");
    reset(); type(sample); key("Down"); key("Escape");
    FCITX_ASSERT(ic->inputPanel().preedit().empty());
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
    key("Shift+Down");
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
    reset(); before = actualCommits.size();
    type("e cl ");
    FCITX_ASSERT(actualCommits.size() == before);
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "一聲");
    expect("一聲"); key("Return");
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
    for (int i = 0; i < nativeList->size(); ++i)
      if (nativeList->candidate(i).text().toString() == "註") { zhu = i; break; }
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
    reset(); type("xhfdlfdlfcallnef");
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == "我等等call你");
    expect("我等等call你"); key("Return");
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
    FCITX_ASSERT(actualCommits == expectedCommits);
    instance.exit();
  });
  instance.exec();
}
