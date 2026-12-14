// SPDX-License-Identifier: LGPL-2.1-or-later
#include "testdir.h"
#include "englishcontext.h"
#include "languagepreferences.h"
#include "testfrontend_public.h"
#include <fcitx-config/rawconfig.h>
#include <fcitx-utils/eventdispatcher.h>
#include <fcitx-utils/log.h>
#include <fcitx-utils/testing.h>
#include <fcitx-utils/utf8.h>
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
  EnglishContext context;
  FCITX_ASSERT(!context.preferEnglish("to"));
  FCITX_ASSERT(context.preferEnglish("a1"));
  FCITX_ASSERT(context.preferEnglish("I"));
  context.english("want"); FCITX_ASSERT(context.preferEnglish("to"));
  context.english("to"); FCITX_ASSERT(context.preferEnglish("go"));
  context.clear(); FCITX_ASSERT(!context.preferEnglish("go"));
  Log::setLogRule("default=1");
  const auto root=std::filesystem::path(TESTING_BINARY_DIR)/"context-fixture";
  std::filesystem::remove_all(root);
  LanguagePreferences preferences;
  const auto preferenceFile = root / "preferences.tsv";
  preferences.load(preferenceFile);
  FCITX_ASSERT(preferences.record("hsu:neutral:my", true));
  FCITX_ASSERT(preferences.preference("hsu:neutral:my") == 0);
  FCITX_ASSERT(preferences.record("hsu:neutral:my", true));
  FCITX_ASSERT(preferences.record("hsu:neutral:my", true));
  FCITX_ASSERT(preferences.preference("hsu:neutral:my") == 1);
  FCITX_ASSERT(preferences.preference("hsu:english:my") == 0);
  std::ifstream stored(preferenceFile);
  const std::string contents((std::istreambuf_iterator<char>(stored)), {});
  FCITX_ASSERT(contents.find("my") == std::string::npos);
  const auto permissions = std::filesystem::status(preferenceFile).permissions();
  FCITX_ASSERT((permissions & std::filesystem::perms::group_read) == std::filesystem::perms::none);
  LanguagePreferences reloaded; reloaded.load(preferenceFile);
  FCITX_ASSERT(reloaded.preference("hsu:neutral:my") == 1);
  FCITX_ASSERT(reloaded.record("hsu:neutral:my", false));
  FCITX_ASSERT(reloaded.preference("hsu:neutral:my") == 0);
  for (int i = 0; i < 3; ++i) FCITX_ASSERT(reloaded.record("standard:neutral:g4", false));
  FCITX_ASSERT(reloaded.preference("standard:neutral:g4") == -1);
  FCITX_ASSERT(reloaded.preference("hsu:neutral:g4") == 0);
  FCITX_ASSERT(reloaded.forget("standard:neutral:g4"));
  LanguagePreferences forgotten; forgotten.load(preferenceFile);
  FCITX_ASSERT(forgotten.preference("standard:neutral:g4") == 0);
  FCITX_ASSERT(!forgotten.record("", true));
  const auto blocked = root / "not-a-directory";
  { std::ofstream file(blocked); file << "blocked"; }
  LanguagePreferences unavailable; unavailable.load(blocked / "preferences.tsv");
  for (int i = 0; i < 3; ++i) FCITX_ASSERT(!unavailable.record("unsaved", true));
  FCITX_ASSERT(unavailable.preference("unsaved") == 0);
  FCITX_ASSERT(reloaded.clear());
  FCITX_ASSERT(!std::filesystem::exists(preferenceFile));
  setupTestingEnvironment(TESTING_BINARY_DIR,{TESTING_BINARY_DIR "/src"},{TESTING_BINARY_DIR "/test"});
  setenv("MIXED_CHEWING_DATA_HOME",(root/"data").c_str(),1);
  setenv("FCITX_CONFIG_HOME",(root/"config").c_str(),1);
  char a[]="testcontext",b[]="--disable=all",c[]="--enable=testim,testfrontend,mixedchewing";
  char *argv[]={a,b,c};MixedTestInstance instance(3,argv);
  instance.addonManager().registerDefaultLoader(nullptr);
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
    auto expect=[&](const std::string &s){frontend->call<ITestFrontend::pushCommitExpectation>(s);};
    key("Control+space");
    auto *engine=instance.inputMethodEngine(ic);
    auto reset=[&](){InputContextEvent e(ic,EventType::InputContextReset);engine->reset(*instance.inputMethodEntry(ic),e);};
    RawConfig config;
    config.setValueByPath("ExperimentalMixedDecoder", "True"); engine->setConfig(config);
    type("bedcallfaj"); expect("鼻call費"); key("Return");
    type("bed"); expect("鼻"); key("Return");
    reset(); type("bed"); expect("bed"); key("Return");
    key("Control+space"); key("Control+space");
    type("bed"); expect("bed"); key("Return");
    reset(); type("qzxvblorp"); expect("qzxvblorp"); key("Control+Return");
    type("xyz987"); expect("xyz987 "); key("space");
    // Compare with this system's native phrase ranking, rather than pinning
    // a homophone chosen by one distribution's dictionary frequencies.
    reset(); config.setValueByPath("ExperimentalMixedDecoder", "False"); engine->setConfig(config);
    type("e cl ");
    const auto firstToneReference = ic->inputPanel().preedit().toString();
    FCITX_ASSERT(utf8::lengthValidated(firstToneReference) == 2);
    reset(); config.setValueByPath("ExperimentalMixedDecoder", "True"); engine->setConfig(config);
    type("e ");
    config.setValueByPath("ExperimentalMixedDecoder", "False"); engine->setConfig(config);
    type("cl "); FCITX_ASSERT(ic->inputPanel().preedit().toString() == firstToneReference)
        << ic->inputPanel().preedit().toString() << " native=" << firstToneReference;
    expect(firstToneReference); key("Return");
    type("en"); FCITX_ASSERT(ic->inputPanel().preedit().toString() == "ㄧㄣ");
    key("Escape"); reset();
    instance.exit();
  });
  instance.exec();
}
