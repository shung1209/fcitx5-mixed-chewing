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
#include <regex>
#include <map>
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
struct SentenceRow { std::string kind, keys, text; };
struct Sentence { std::string id, text; std::vector<SentenceRow> rows; };
static std::string unhex(const std::string &value) {
  std::string result;
  for (size_t i = 0; i < value.size(); i += 2)
    result += static_cast<char>(std::stoi(value.substr(i, 2), nullptr, 16));
  return result;
}
static std::vector<std::string> latin(const std::string &text) {
  static const std::regex pattern("[A-Za-z]+");
  std::vector<std::string> result;
  for (auto it = std::sregex_iterator(text.begin(), text.end(), pattern); it != std::sregex_iterator(); ++it)
    result.push_back(it->str());
  return result;
}
static std::string asciiKeys(const std::string &text) {
  std::string result;
  for (unsigned char c : text) if (c < 128 && c != ' ' && c != '\n' && c != '\t') result += c;
  return result;
}
int main() {
  Log::setLogRule("default=1");
  const auto root=std::filesystem::path(TESTING_BINARY_DIR)/"standard-user-sentences-fixture";
  std::filesystem::remove_all(root);
  setupTestingEnvironment(TESTING_BINARY_DIR,{TESTING_BINARY_DIR "/src"},{TESTING_BINARY_DIR "/test"});
  setenv("MIXED_CHEWING_DATA_HOME",(root/"data").c_str(),1);
  setenv("FCITX_CONFIG_HOME",(root/"config").c_str(),1);
  char a[]="teststandardusersentences",b[]="--disable=all",c[]="--enable=testim,testfrontend,mixedchewing";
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
    config.setValueByPath("Layout", "Default Keyboard"); engine->setConfig(config);
    std::vector<Sentence> cases;
    std::ifstream file(std::string(TESTING_SOURCE_DIR) + "/test/corpora/standard-user-sentences/cases.tsv");
    std::string line;
    while (std::getline(file, line)) {
      std::istringstream row(line); std::string kind, a, b;
      std::getline(row, kind, '\t'); std::getline(row, a, '\t'); std::getline(row, b);
      if (kind == "C") cases.push_back({a, unhex(b), {}});
      else cases.back().rows.push_back({kind, unhex(a), unhex(b)});
    }
    FCITX_ASSERT(cases.size() == 8);
    std::map<std::pair<std::string, int>, std::string> priorResults;
    auto watcher2 = instance.watchEvent(EventType::InputContextCommitString, EventWatcherPhase::PreInputMethod,
        [&](Event &event) { frontend->call<ITestFrontend::pushCommitExpectation>(static_cast<CommitStringEvent &>(event).text()); });
    for (int round = 0; round < 20; ++round) {
      for (const auto &sentence : cases) {
        reset(); actualCommits.clear();
        const int prior = round % 3;
        if (prior) { type(prior == 1 ? "hello" : "ji3"); key("Return"); }
        actualCommits.clear();
        for (const auto &row : sentence.rows) {
          if (row.kind == "H" || row.kind == "L" || row.kind == "D") type(row.keys);
          else if (row.kind == "S") { if (!key("space")) actualCommits.push_back(" "); }
          else frontend->call<ITestFrontend::sendKeyEvent>(uuid, Key(Key::keySymFromUnicode(utf8::getChar(row.text.begin(), row.text.end()))), false);
        }
        key("Return");
        FCITX_ASSERT(ic->inputPanel().preedit().empty()) << sentence.id;
        std::string output; for (const auto &part : actualCommits) output += part;
        FCITX_ASSERT(asciiKeys(output) == asciiKeys(sentence.text)) << sentence.id << " residual keys: " << output;
        FCITX_ASSERT(latin(output) == latin(sentence.text)) << sentence.id << " round=" << round << " output=" << output;
        if (sentence.text.find("聽不懂") != std::string::npos) FCITX_ASSERT(output.find("聽不懂") != std::string::npos) << output;
        if (sentence.text.find("範例") != std::string::npos) FCITX_ASSERT(output.find("範例") != std::string::npos) << output;
        const auto identity = std::make_pair(sentence.id, prior);
        if (priorResults.contains(identity)) FCITX_ASSERT(priorResults[identity] == output) << sentence.id;
        else { priorResults[identity] = output; std::cout << sentence.id << " prior=" << prior << " " << output << std::endl; }
      }
    }
    for (int repeat = 0; repeat < 20; ++repeat) {
      reset(); actualCommits.clear();
      type("m3cp3284");
      FCITX_ASSERT(ic->inputPanel().preedit().toString().ends_with("很大")) << ic->inputPanel().preedit().toString();
      key("Return");
      std::string output; for (const auto &part : actualCommits) output += part;
      FCITX_ASSERT(output.ends_with("很大")) << output;
      reset(); actualCommits.clear();
      type("m3cp3284 "); key("Return");
      output.clear(); for (const auto &part : actualCommits) output += part;
      FCITX_ASSERT(output.find("284") == std::string::npos) << output;
    }
    for (const std::string prefix : {"", "m3cp3", "hello\n", "m3cp3\n", "hello "}) {
      for (const std::string literal : {"2024", "2026", "284kg", "204g", "v284", "A284",
                                       "3.14", "28.4", "28%", "2026-12-11", "12:34"}) {
        reset(); actualCommits.clear();
        for (char c : prefix + literal) { if (c == '\n') key("Return"); else type(std::string(1,c)); }
        key("Return");
        std::string output; for (const auto &part : actualCommits) output += part;
        FCITX_ASSERT(output.ends_with(literal)) << literal << " -> " << output;
      }
    }
    std::cout << "160 repeated standard-layout sentence cases preserved only the intended English names" << std::endl;
    instance.exit();
  });
  instance.exec();
}
