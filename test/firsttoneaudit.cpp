// SPDX-License-Identifier: LGPL-2.1-or-later
#include "testdir.h"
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
  Log::setLogRule("default=1");
  const auto root=std::filesystem::path(TESTING_BINARY_DIR)/"first-tone-audit-fixture";
  std::filesystem::remove_all(root);
  setupTestingEnvironment(TESTING_BINARY_DIR,{TESTING_BINARY_DIR "/src"},{TESTING_BINARY_DIR "/test"});
  setenv("MIXED_CHEWING_DATA_HOME",(root/"data").c_str(),1);
  setenv("FCITX_CONFIG_HOME",(root/"config").c_str(),1);
  char a[]="firsttoneaudit",b[]="--disable=all",c[]="--enable=testim,testfrontend,mixedchewing";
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
    config.setValueByPath("ExperimentalMixedDecoder", "False");
    const auto userdb = (root / "oracle.sqlite3").string();
    std::unique_ptr<ChewingContext, decltype(&chewing_delete)> oracle(
        chewing_new2(nullptr, userdb.c_str(), nullptr, nullptr), chewing_delete);
    FCITX_ASSERT(oracle);
    chewing_set_spaceAsSelection(oracle.get(), 1);
    for (bool mixed : {true}) {
      config.setValueByPath("ExperimentalMixedDecoder", mixed ? "True" : "False");
      for (const auto &[layout, nativeLayout, samples] : {
          std::tuple{ "Default Keyboard", "KB_DEFAULT", std::vector<std::string>{"up", "5jo", "wu0", "e;", "18", "a8", "g/", "vu", "el", "tk", "0", "9", "o"}},
          std::tuple{ "Hsu's Keyboard", "KB_HSU", std::vector<std::string>{"en", "jxa", "tem", "gk", "by", "my", "cl", "ce", "gw", "vg", "m"}}}) {
        reset(); config.setValueByPath("Layout", layout); engine->setConfig(config);
        chewing_set_KBType(oracle.get(), chewing_KBStr2Num(nativeLayout));
        for (const auto &keys : samples) {
          chewing_Reset(oracle.get());
          for (char c : keys) chewing_handle_Default(oracle.get(), c);
          chewing_handle_Space(oracle.get());
          char *buffer = chewing_buffer_String(oracle.get());
          std::string native = buffer; chewing_free(buffer);
          for (int prior : {0,1,2,3}) {
            reset(); actualCommits.clear();
            if (prior == 1) { type("hello"); key("space"); }
            if (prior == 2) type(std::string(nativeLayout)=="KB_HSU" ? "xhf" : "ji3");
            if (prior == 3) type(std::string(nativeLayout)=="KB_HSU" ? "e " : "u ");
            type(keys); key("space");
            std::string committed;
            for (const auto &text : actualCommits) committed += text;
            const bool english = (prior < 2 && (keys == "up" || keys == "by" || keys == "my" || keys == "0" || keys == "9")) ||
                (prior == 1 && (keys == "en" || keys == "gk" || keys == "cl" || keys == "ce" || keys == "gw" || keys == "vg" || keys == "18" || keys == "m" || keys == "o"));
            if (english) {
              FCITX_ASSERT(ic->inputPanel().preedit().empty()) << layout << keys << prior;
              FCITX_ASSERT(committed == (prior == 1 ? "hello " : "") + keys + " ") << committed;
            } else {
              const auto shown = ic->inputPanel().preedit().toString();
              FCITX_ASSERT(utf8::lengthValidated(shown) == (prior >= 2 ? 2 : 1)) << layout << keys << shown;
              FCITX_ASSERT(std::none_of(shown.begin(), shown.end(), [](unsigned char c) { return c < 128; })) << shown;
              FCITX_ASSERT(committed == (prior == 1 ? "hello " : "")) << committed;
            }
            std::cout << "AUDIT\t" << mixed << '\t' << nativeLayout << '\t' << prior << '\t' << keys << '\t' << native << '\t' << ic->inputPanel().preedit().toString() << '\t' << committed << std::endl;
          }
        }
      }
    }

    std::cout << "96 first-tone language decisions passed without Tab" << std::endl;
    instance.exit();
  });
  instance.exec();
}
