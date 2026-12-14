// SPDX-License-Identifier: LGPL-2.1-or-later
#include "testdir.h"
#include "dailywords.h"
#include "powerwords.h"
#include "standardwords.h"
#include <sstream>
#include <iostream>
#include <vector>
#include <utility>
#include <fcitx-utils/log.h>
#include "testfrontend_public.h"
#include <fcitx-config/rawconfig.h>
#include <fcitx-utils/eventdispatcher.h>
#include <fcitx-utils/testing.h>
#include <fcitx/addonmanager.h>
#include <fcitx/inputmethodgroup.h>
#include <fcitx/inputmethodmanager.h>
#include <fcitx/inputpanel.h>
#include <fcitx/instance.h>
#include <filesystem>
#include <fstream>
using namespace fcitx;
int main() {
  Log::setLogRule("default=1");
  std::filesystem::remove_all(TESTING_BINARY_DIR "/isolated-testmixed.cpp");
  setupTestingEnvironment(TESTING_BINARY_DIR, {TESTING_BINARY_DIR "/src"},
                          {TESTING_BINARY_DIR "/test"});

  setenv("MIXED_CHEWING_DATA_HOME",
         TESTING_BINARY_DIR "/isolated-testmixed.cpp/data", 1);
  setenv("FCITX_CONFIG_HOME",
         TESTING_BINARY_DIR "/isolated-testmixed.cpp/config", 1);

  const auto userConfig = std::filesystem::path(TESTING_BINARY_DIR) /
      "isolated-testmixed.cpp/config/mixed-chewing";
  std::filesystem::create_directories(userConfig);
  std::ofstream(userConfig / "english.txt") << "pathsentinel\n";

  char a[] = "testmixed", b[] = "--disable=all",
       c[] = "--enable=testim,testfrontend,mixedchewing";
  char *argv[] = {a, b, c};
  MixedTestInstance instance(3, argv);
  instance.addonManager().registerDefaultLoader(nullptr);
  std::vector<std::string> actualCommits, expectedCommits;
  auto commitWatcher = instance.watchEvent(
      EventType::InputContextCommitString, EventWatcherPhase::PreInputMethod,
      [&](Event &event) {
        actualCommits.push_back(static_cast<CommitStringEvent &>(event).text());
      });
  instance.eventDispatcher().schedule([&]() {
    auto *engine = instance.addonManager().addon("mixedchewing", true);
    FCITX_ASSERT(engine);
    auto group = instance.inputMethodManager().currentGroup();
    group.inputMethodList().clear();
    group.inputMethodList().emplace_back("keyboard-us");
    group.inputMethodList().emplace_back("mixed-chewing");
    group.setDefaultInputMethod("");
    instance.inputMethodManager().setGroup(group);
    auto *frontend = instance.addonManager().addon("testfrontend");
    auto uuid = frontend->call<ITestFrontend::createInputContext>("mixed-test");
    auto *ic = instance.inputContextManager().findByUUID(uuid);
    auto key = [&](const char *s) {
      return frontend->call<ITestFrontend::sendKeyEvent>(uuid, Key(s), false);
    };
    auto type = [&](std::string_view s) {
      for (auto c : s) {
        FCITX_ASSERT(frontend->call<ITestFrontend::sendKeyEvent>(
            uuid, Key(static_cast<KeySym>(c)), false));
      }
    };
    auto expect = [&](const std::string &s) {
      expectedCommits.push_back(s);
      frontend->call<ITestFrontend::pushCommitExpectation>(s);
    };
    FCITX_ASSERT(key("Control+space"));
    FCITX_ASSERT(instance.inputMethod(ic) == "mixed-chewing");
    RawConfig config;
    config.setValueByPath("ExperimentalMixedDecoder", "True");
    engine->setConfig(config);
    auto verifyWords = [&](std::string_view data) {
      std::istringstream words{std::string(data)};
      std::string word; size_t count = 0;
      while (words >> word) {
        type(word);
        if (word.size() == 1) {
          // A single letter can be a complete Chinese syllable. Exercise the
          // explicit raw exit instead of demanding an impossible distinction.
          expect(word); key("Control+Return"); expect(" "); key("space");
        } else { expect(word + " "); key("space"); }
        FCITX_ASSERT(ic->inputPanel().preedit().empty()) << word;
        ++count;
      }
      return count;
    };
    FCITX_ASSERT(verifyWords(standardEnglishWords) == 107648);
    FCITX_ASSERT(verifyWords(dailyEnglishWords) == 2398);
    FCITX_ASSERT(verifyWords(powerEnglishWords) == 1173);
    for (auto word : {"qzxvblorp", "a1b2", "python3", "tea's", "don't", "open-minded"}) {
      type(word); expect(std::string(word) + " "); key("space");
    }
    type("qzxv"); key("BackSpace"); type("m"); expect("qzxm"); key("Return");
    type("qzxv"); key("Escape"); FCITX_ASSERT(ic->inputPanel().preedit().empty());
    FCITX_ASSERT(actualCommits == expectedCommits);
    std::cout << "107648 standard + 2398 daily + 1173 power forms checked in experimental mode" << std::endl;
    instance.exit();
  });
  instance.exec();
}
