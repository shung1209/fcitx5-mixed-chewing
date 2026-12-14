// SPDX-License-Identifier: LGPL-2.1-or-later
#include "testdir.h"
#include "standardwords.h"
#include <chewing.h>
#include <sstream>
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
  Log::setLogRule("default=1");
  const auto root=std::filesystem::path(TESTING_BINARY_DIR)/"standard-fixture";
  std::filesystem::remove_all(root);
  setupTestingEnvironment(TESTING_BINARY_DIR,{TESTING_BINARY_DIR "/src"},{TESTING_BINARY_DIR "/test"});
  setenv("MIXED_CHEWING_DATA_HOME",(root/"data").c_str(),1);
  setenv("FCITX_CONFIG_HOME",(root/"config").c_str(),1);
  char a[]="teststandard",b[]="--disable=all",c[]="--enable=testim,testfrontend,mixedchewing";
  char *argv[]={a,b,c};MixedTestInstance instance(3,argv);
  instance.addonManager().registerDefaultLoader(nullptr);
  std::vector<std::string> actualCommits, expectedCommits;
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
    auto expect=[&](const std::string &s){expectedCommits.push_back(s);frontend->call<ITestFrontend::pushCommitExpectation>(s);};
    key("Control+space");
    auto *engine=instance.inputMethodEngine(ic);
    auto reset=[&](){InputContextEvent e(ic,EventType::InputContextReset);engine->reset(*instance.inputMethodEntry(ic),e);};
    RawConfig config;
    config.setValueByPath("ExperimentalMixedDecoder", "False");
    const auto userdb = (root / "oracle.sqlite3").string();
    std::unique_ptr<ChewingContext, decltype(&chewing_delete)> oracle(
        chewing_new2(nullptr, userdb.c_str(), nullptr, nullptr), chewing_delete);
    FCITX_ASSERT(oracle);
    chewing_set_spaceAsSelection(oracle.get(), 1);
    for (const auto &[layout, nativeLayout, samples] : {
        std::tuple{ "Default Keyboard", "KB_DEFAULT", std::vector<std::string>{"su3cl3", "up ", "zp ", "ji3"}},
        std::tuple{ "Hsu's Keyboard", "KB_HSU", std::vector<std::string>{"e cl ", "en ", "fa ", "xhfdlf"}}}) {
      reset(); config.setValueByPath("Layout", layout); engine->setConfig(config);
      chewing_set_KBType(oracle.get(), chewing_KBStr2Num(nativeLayout));
      for (const auto &keys : samples) {
        reset(); chewing_Reset(oracle.get());
        for (char c : keys) {
          if (c == ' ') chewing_handle_Space(oracle.get()); else chewing_handle_Default(oracle.get(), c);
          type(std::string(1, c));
          char *buffer = chewing_buffer_String(oracle.get());
          char *phonetic = chewing_bopomofo_String(oracle.get());
          std::string expected = std::string(buffer) + phonetic;
          chewing_free(buffer); chewing_free(phonetic);
          FCITX_ASSERT(ic->inputPanel().preedit().toString() == expected) << layout << keys;
        }
        key("Down");
        if (auto list = ic->inputPanel().candidateList(); list && !list->empty()) list->candidate(0).select(ic);
        reset();
      }
    }
    FCITX_ASSERT(actualCommits == expectedCommits);
    std::cout << "Both native layouts match libchewing without any Tab" << std::endl;
    instance.exit();
  });
  instance.exec();
}
