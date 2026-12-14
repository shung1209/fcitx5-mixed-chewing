// SPDX-License-Identifier: LGPL-2.1-or-later
#include "testdir.h"
#include "mixeddecoder.h"
#include <chewing.h>
#include <sstream>
#include <algorithm>
#include <fcitx-utils/utf8.h>
#include <vector>
#include <iostream>
#include <memory>
#include <tuple>
#include <fcitx-config/rawconfig.h>
#include "testfrontend_public.h"
#include <fcitx-utils/eventdispatcher.h>
#include <fcitx-utils/log.h>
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
  using L = DecodeLanguage;
  FCITX_ASSERT(MixedDecoder::committedLanguage("中文 abc.") == L::English);
  FCITX_ASSERT(MixedDecoder::committedLanguage("abc 中文。123😊") == L::Chinese);
  FCITX_ASSERT(MixedDecoder::committedLanguage("123, 😊", L::Chinese) == L::Chinese);
  FCITX_ASSERT(MixedDecoder::committedLanguage("123", L::English) == L::English);
  FCITX_ASSERT(MixedDecoder::committedLanguage("中文\n") == L::Neutral);
  FCITX_ASSERT(MixedDecoder::committedLanguage("中文\nhello") == L::English);
  FCITX_ASSERT(MixedDecoder::committedLanguage("𠀀") == L::Chinese);
  FCITX_ASSERT(MixedDecoder::committedLanguage("ＡＢＣ") == L::English);
  FCITX_ASSERT(MixedDecoder::committedLanguage(std::string(1, '\xff'), L::Chinese) == L::Neutral);
  Log::setLogRule("default=1");
  const auto root=std::filesystem::path(TESTING_BINARY_DIR)/"committed-context-fixture";
  std::filesystem::remove_all(root);
  setupTestingEnvironment(TESTING_BINARY_DIR,{TESTING_BINARY_DIR "/src"},{TESTING_BINARY_DIR "/test"});
  setenv("MIXED_CHEWING_DATA_HOME",(root/"data").c_str(),1);
  setenv("FCITX_CONFIG_HOME",(root/"config").c_str(),1);
  char a[]="testcommittedcontext",b[]="--disable=all",c[]="--enable=testim,testfrontend,mixedchewing";
  char *argv[]={a,b,c};MixedTestInstance instance(3,argv);
  instance.addonManager().registerDefaultLoader(nullptr);
  std::vector<std::string> actualCommits;
  auto watcher = instance.watchEvent(
      EventType::InputContextCommitString, EventWatcherPhase::PreInputMethod,
      [&](Event &event) {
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
    key("Control+space");
    auto *engine=instance.inputMethodEngine(ic);
    auto reset=[&](){InputContextEvent e(ic,EventType::InputContextReset);engine->reset(*instance.inputMethodEntry(ic),e);};
    RawConfig config;
    config.setValueByPath("ExperimentalMixedDecoder", "True");
    std::string stage;
    auto empty = [&]() { FCITX_ASSERT(ic->inputPanel().preedit().empty()) << stage << " " << ic->inputPanel().preedit().toString(); };
    auto commitText = [&](const std::string &text) {
      frontend->call<ITestFrontend::pushCommitExpectation>(text);
      ic->commitString(text);
    };
    for (bool hsu : {true, false}) {
      reset(); config.setValueByPath("Layout", hsu ? "Hsu's Keyboard" : "Default Keyboard");
      engine->setConfig(config);
      const std::string ambiguous = hsu ? "by" : "up";
      auto chineseNext = [&]() {
        type(ambiguous); key("space");
        const auto shown = ic->inputPanel().preedit().toString();
        FCITX_ASSERT(utf8::lengthValidated(shown) == 1) << shown << ambiguous;
        FCITX_ASSERT(static_cast<unsigned char>(shown.front()) >= 128) << shown;
        frontend->call<ITestFrontend::pushCommitExpectation>(shown); key("Return"); empty();
      };
      auto englishNext = [&]() {
        type(ambiguous);
        frontend->call<ITestFrontend::pushCommitExpectation>(ambiguous + " "); key("space"); empty();
      };
      if (hsu) {
        for (const std::string prefix : {"", "我"}) {
          reset(); if (!prefix.empty()) commitText(prefix); type("m"); key("space");
          FCITX_ASSERT(ic->inputPanel().preedit().toString() == "安") << ic->inputPanel().preedit().toString();
          frontend->call<ITestFrontend::pushCommitExpectation>("安"); key("Return"); empty();
        }
        reset(); type("xhfxhf"); type("m"); key("space");
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "我我安") << ic->inputPanel().preedit().toString();
        frontend->call<ITestFrontend::pushCommitExpectation>("我我安"); key("Return"); empty();
      }
      const std::string weak = hsu ? "ck" : "gp";
      auto weakChineseNext = [&]() {
        type(weak); key("space");
        const auto shown = ic->inputPanel().preedit().toString();
        FCITX_ASSERT(utf8::lengthValidated(shown) == 1 && static_cast<unsigned char>(shown.front()) >= 128) << shown;
        frontend->call<ITestFrontend::pushCommitExpectation>(shown); key("Return"); empty();
      };
      reset(); commitText("今天準備開會"); type("meeting");
      frontend->call<ITestFrontend::pushCommitExpectation>("meeting "); key("space"); empty();
      weakChineseNext();
      reset(); commitText("今天準備開會 review the report，"); chineseNext();
      reset(); commitText("今天準備開會 review the report "); englishNext();
      reset(); commitText("今天準備開會 meeting ");
      type("Stephen"); frontend->call<ITestFrontend::pushCommitExpectation>("Stephen "); key("space"); empty();
      reset(); commitText("今天準備開會 meeting，"); key("Left"); englishNext();
      for (const std::string prefix : {"", "測試", "測試 ", "hello ", "今天準備開會 meeting，"}) {
        for (const std::string word : {"a", "i", "I", "A", "am", "an", "is", "in"}) {
          reset(); if (!prefix.empty()) commitText(prefix); type(word);
          FCITX_ASSERT(ic->inputPanel().preedit().toString() == word) << hsu << prefix << word << ic->inputPanel().preedit().toString();
        }
        reset(); if (!prefix.empty()) commitText(prefix); type("a");
        frontend->call<ITestFrontend::pushCommitExpectation>("a"); key("Return");
        FCITX_ASSERT(ic->inputPanel().preedit().empty()) << hsu << prefix << " -> " << ic->inputPanel().preedit().toString();
      }
      stage = "article committed";
      reset(); commitText("測試"); type("a");
      frontend->call<ITestFrontend::pushCommitExpectation>("a "); key("space"); empty();
      stage = "raining"; type("raining"); frontend->call<ITestFrontend::pushCommitExpectation>("raining "); key("space"); empty();
      stage = "day"; type("day"); frontend->call<ITestFrontend::pushCommitExpectation>("day"); key("Return"); empty();
      stage = "article live"; reset();
      type(hsu ? "xhfxhf" : "ji3ji3"); type("a");
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == "我我a") << ic->inputPanel().preedit().toString();
      frontend->call<ITestFrontend::pushCommitExpectation>("我我a "); key("space"); empty();
      stage = "Chinese control"; reset(); type(hsu ? "xhfxhf" : "ji3ji3"); type(hsu ? "en" : "a8");
      FCITX_ASSERT(ic->inputPanel().preedit().toString() == (hsu ? "我我ㄧㄣ" : "我我a8")) << ic->inputPanel().preedit().toString();
      key("space");
      const auto chineseControl = ic->inputPanel().preedit().toString();
      FCITX_ASSERT(utf8::lengthValidated(chineseControl) == 3) << chineseControl;
      frontend->call<ITestFrontend::pushCommitExpectation>(chineseControl); key("Return"); empty();
      // Real Enter confirms Chinese, removes preedit, and keeps its evidence.
      reset(); type(hsu ? "xhf" : "ji3");
      frontend->call<ITestFrontend::pushCommitExpectation>("我"); key("Return"); empty();
      chineseNext();
      reset(); type("hello"); frontend->call<ITestFrontend::pushCommitExpectation>("hello"); key("Return"); empty();
      englishNext();
      for (const auto &text : {"message 中文。", "中文😊", "中文 123！"}) {
        reset(); commitText(text); empty(); chineseNext();
      }
      for (const auto &text : {"中文 message.", "hello 123!", "hello 😊"}) {
        reset(); commitText(text); empty(); englishNext();
      }
      reset(); commitText("中文"); commitText("， 123 😊"); chineseNext();
      reset(); commitText("中文 "); englishNext();
      for (auto movement : {"Left", "BackSpace", "Control+v", "Return", "Escape"}) {
        reset(); commitText("中文"); key(movement); englishNext();
      }
      reset(); commitText("中文"); reset(); englishNext();
      reset(); commitText("中文"); type("desktop");
      frontend->call<ITestFrontend::pushCommitExpectation>("desktop "); key("space"); empty();
    }
    std::cout << "Committed Chinese/English context survives Enter and clears on external editing" << std::endl;
    instance.exit();
  });
  instance.exec();
}
