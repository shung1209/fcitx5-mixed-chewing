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
  const auto root=std::filesystem::path(TESTING_BINARY_DIR)/"commit-lifecycle-fixture";
  std::filesystem::remove_all(root);
  setupTestingEnvironment(TESTING_BINARY_DIR,{TESTING_BINARY_DIR "/src"},{TESTING_BINARY_DIR "/test"});
  setenv("MIXED_CHEWING_DATA_HOME",(root/"data").c_str(),1);
  setenv("FCITX_CONFIG_HOME",(root/"config").c_str(),1);
  char a[]="testcommitlifecycle",b[]="--disable=all",c[]="--enable=testim,testfrontend,mixedchewing";
  char *argv[]={a,b,c};MixedTestInstance instance(3,argv);
  instance.addonManager().registerDefaultLoader(nullptr);
  std::vector<std::string> actualCommits;
  bool acceptChunks = false;
  AddonInstance *chunkFrontend = nullptr;
  auto watcher = instance.watchEvent(
      EventType::InputContextCommitString, EventWatcherPhase::PreInputMethod,
      [&](Event &event) {
        const auto text = static_cast<CommitStringEvent &>(event).text();
        if (acceptChunks) chunkFrontend->call<ITestFrontend::pushCommitExpectation>(text);
        actualCommits.push_back(text);
      });
  instance.eventDispatcher().schedule([&]() {
    auto group=instance.inputMethodManager().currentGroup();
    group.inputMethodList().clear();
    group.inputMethodList().emplace_back("keyboard-us");
    group.inputMethodList().emplace_back("mixed-chewing");
    group.setDefaultInputMethod("");instance.inputMethodManager().setGroup(group);
    auto *frontend=instance.addonManager().addon("testfrontend");
    chunkFrontend = frontend;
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
    auto expect = [&](const std::string &text) { frontend->call<ITestFrontend::pushCommitExpectation>(text); };
    auto unchanged = [&](size_t count) { FCITX_ASSERT(actualCommits.size() == count); };
    size_t rounds = 0;
    for (bool hsu : {true, false}) {
      config.setValueByPath("Layout", hsu ? "Hsu's Keyboard" : "Default Keyboard");
      engine->setConfig(config);
      for (int repeat = 0; repeat < 50; ++repeat) {
        reset();
        for (const std::string word : {"desktop", "a", "2024", "284kg", "Stephen", "python3"}) {
          const auto before = actualCommits.size();
          type(word); expect(word + " "); key("space");
          FCITX_ASSERT(actualCommits.size() == before + 1); empty();
          frontend->call<ITestFrontend::sendKeyEvent>(uuid, Key("space"), true);
          key("Return"); unchanged(before + 1);
        }
        reset(); auto before = actualCommits.size();
        type("Cancelled"); key("Escape"); reset(); reset(); key("Return"); unchanged(before);
        type("Fresh"); expect("Fresh"); key("Return"); unchanged(before + 1); empty();
        reset(); before = actualCommits.size();
        type("Repeatx"); key("BackSpace"); expect("Repeat"); key("Return"); unchanged(before + 1);
        key("Return"); unchanged(before + 1); empty();
        reset(); before = actualCommits.size();
        type(hsu ? "xhfxhf" : "ji3ji3"); type("meeting");
        expect("我我meeting "); key("space"); unchanged(before + 1); empty();
        key("Return"); unchanged(before + 1);
        reset(); before = actualCommits.size();
        type(hsu ? "xhfxhf" : "ji3ji3"); key("Home"); key("End"); unchanged(before);
        expect("我我"); key("Return"); unchanged(before + 1); empty();
        key("Return"); unchanged(before + 1);
        reset(); before = actualCommits.size();
        FCITX_ASSERT(!key("@")); // @ passes to the client once, no preedit/IME commit.
        empty(); key("Return"); unchanged(before);
        acceptChunks = true;
        type("User@example.com"); key("Return");
        acceptChunks = false;
        std::string email;
        for (size_t i = before; i < actualCommits.size(); ++i) email += actualCommits[i];
        FCITX_ASSERT(email == "User@example.com") << email;
        empty();
        for (const auto policy : {"Clear", "Commit default selection", "Commit current preedit"}) {
          reset(); config.setValueByPath("SwitchInputMethodBehavior", policy); engine->setConfig(config);
          before = actualCommits.size(); type("desktop");
          if (std::string(policy) != "Clear") expect("desktop");
          key("Control+space"); key("Control+space"); empty();
          unchanged(before + (std::string(policy) != "Clear"));
          const auto afterSwitch = actualCommits.size();
          type("After"); expect("After"); key("Return"); unchanged(afterSwitch + 1); empty();
        }
        ++rounds;
      }
    }
    std::cout << rounds << " lifecycle rounds; commits=" << actualCommits.size() << "; no duplicate or resurrected output" << std::endl;
    instance.exit();
  });
  instance.exec();
}
