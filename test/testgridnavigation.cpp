// SPDX-License-Identifier: LGPL-2.1-or-later
#include "testdir.h"
#include "testfrontend_public.h"
#include <fcitx-config/rawconfig.h>
#include <fcitx-utils/testing.h>
#include <fcitx-utils/log.h>
#include <fcitx/addonmanager.h>
#include <fcitx/inputmethodgroup.h>
#include <fcitx/inputmethodmanager.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/inputpanel.h>
#include <fcitx/instance.h>
#include <filesystem>
using namespace fcitx;
int main() {
  Log::setLogRule("default=1");
  const auto root = std::filesystem::path(TESTING_BINARY_DIR) / "grid-fixture";
  std::filesystem::remove_all(root);
  setupTestingEnvironment(TESTING_BINARY_DIR, {TESTING_BINARY_DIR "/src", TESTING_BINARY_DIR "/test"}, {TESTING_BINARY_DIR "/test"});
  setenv("MIXED_CHEWING_DATA_HOME", (root / "data").c_str(), 1);
  setenv("FCITX_CONFIG_HOME", (root / "config").c_str(), 1);
  char a[] = "gridtest", b[] = "--disable=all", c[] = "--enable=testim,testfrontend,mixedchewing,mixedgridui", d[] = "--ui=mixedgridui";
  char *argv[] = {a,b,c,d}; MixedTestInstance instance(4, argv);
  instance.addonManager().registerDefaultLoader(nullptr);
  int commits = 0;
  auto watcher = instance.watchEvent(EventType::InputContextCommitString, EventWatcherPhase::PreInputMethod, [&](Event &) { ++commits; });
  instance.eventDispatcher().schedule([&]() {
    FCITX_ASSERT(instance.currentUI() == "mixedgridui");
    auto group = instance.inputMethodManager().currentGroup();
    group.inputMethodList().clear(); group.inputMethodList().emplace_back("keyboard-us"); group.inputMethodList().emplace_back("mixed-chewing");
    group.setDefaultInputMethod(""); instance.inputMethodManager().setGroup(group);
    auto *frontend = instance.addonManager().addon("testfrontend");
    const auto uuid = frontend->call<ITestFrontend::createInputContext>("grid-test");
    auto *ic = instance.inputContextManager().findByUUID(uuid);
    auto key = [&](const char *s) { return frontend->call<ITestFrontend::sendKeyEvent>(uuid, Key(s), false); };
    auto type = [&](const std::string &s) { for (unsigned char c : s) frontend->call<ITestFrontend::sendKeyEvent>(uuid, Key(static_cast<KeySym>(c)), false); };
    key("Control+space"); auto *engine = instance.inputMethodEngine(ic);
    auto reset = [&]() { InputContextEvent event(ic, EventType::InputContextReset); engine->reset(*instance.inputMethodEntry(ic), event); };
    RawConfig config; config.setValueByPath("ExperimentalMixedDecoder", "True"); config.setValueByPath("Layout", "Default Keyboard"); engine->setConfig(config);
    auto menu = [&]() { return std::dynamic_pointer_cast<CommonCandidateList>(ic->inputPanel().candidateList()); };
    type("u3"); key("Down"); FCITX_ASSERT(menu() && menu()->pageSize() == 5);
    const auto text = ic->inputPanel().preedit().toString();
    key("Shift+Down"); FCITX_ASSERT(menu() && menu()->pageSize() == 25 && menu()->size() == 25);
    FCITX_ASSERT(menu()->layoutHint() == CandidateLayoutHint::Horizontal);
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == text);
    key("Right"); FCITX_ASSERT(menu()->cursorIndex() == 1);
    key("Down"); FCITX_ASSERT(menu()->cursorIndex() == 6);
    key("Up"); FCITX_ASSERT(menu()->cursorIndex() == 1);
    key("Left"); FCITX_ASSERT(menu()->cursorIndex() == 0);
    key("Page_Down"); FCITX_ASSERT(menu()->currentPage() == 1 && menu()->cursorIndex() == 0);
    key("Page_Up"); FCITX_ASSERT(menu()->currentPage() == 0);
    const auto last = menu()->candidate(24).text().toString();
    key("o"); FCITX_ASSERT(commits == 0 && !menu());
    FCITX_ASSERT(ic->inputPanel().preedit().toString() == last);
    key("Shift+Down"); FCITX_ASSERT(menu() && menu()->pageSize() == 25);
    key("Shift+Down"); FCITX_ASSERT(menu()->pageSize() == 5);
    key("Escape"); FCITX_ASSERT(!menu() && !ic->inputPanel().preedit().empty());
    reset(); config.setValueByPath("Layout", "Hsu's Keyboard"); engine->setConfig(config);
    type("by"); key("Shift+Down"); FCITX_ASSERT(menu()->pageSize() == 25);
    key("Right"); FCITX_ASSERT(ic->inputPanel().preedit().toString() == "八");
    key("Shift+Down"); FCITX_ASSERT(menu()->pageSize() == 5);
    key("Return"); FCITX_ASSERT(commits == 0);
    key("Shift+Down"); FCITX_ASSERT(menu()->pageSize() == 25);
    int english = -1;
    for (int i = 0; i < menu()->size(); ++i) if (menu()->candidate(i).text().toString() == "by") english = i;
    FCITX_ASSERT(english >= 0); menu()->candidate(english).select(ic);
    FCITX_ASSERT(commits == 0 && ic->inputPanel().preedit().toString() == "by");
    frontend->call<ITestFrontend::pushCommitExpectation>("by "); key("space"); FCITX_ASSERT(commits == 1);
    instance.exit();
  });
  instance.exec();
}
