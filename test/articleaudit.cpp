// SPDX-License-Identifier: LGPL-2.1-or-later
#include "testdir.h"
#include "testfrontend_public.h"
#include <fcitx-config/rawconfig.h>
#include <fcitx-utils/eventdispatcher.h>
#include <fcitx-utils/log.h>
#include <fcitx-utils/testing.h>
#include <fcitx/addonmanager.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/inputmethodgroup.h>
#include <fcitx/inputmethodmanager.h>
#include <fcitx/inputpanel.h>
#include <fcitx/instance.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <vector>
using namespace fcitx;
std::string unhex(const std::string &s) {
  std::string out;
  for (size_t i=0;i<s.size();i+=2) out += static_cast<char>(std::stoul(s.substr(i,2),nullptr,16));
  return out;
}
std::string hex(const std::string &s) {
  const char *digits="0123456789abcdef";std::string out;
  for(unsigned char c:s){out+=digits[c>>4];out+=digits[c&15];}return out;
}
uint32_t codepoint(const std::string &s) {
  auto first=static_cast<unsigned char>(s[0]);
  uint32_t value=first<128?first:first & (first<224?31:first<240?15:7);
  for(size_t i=1;i<s.size();++i)value=(value<<6)|(static_cast<unsigned char>(s[i])&63);
  return value;
}
struct Row {std::string kind,standard,hsu,original;};
int main(int argc,char **argv) {
  if(argc < 4 || argc > 6)return 2;
  const bool nativeHan = argc == 6 && std::string(argv[5]) == "native-han";
  if (argc == 6 && !nativeHan) return 2;
  const std::string requested=argv[3];
  const std::filesystem::path corpus=argv[1],output=argv[2];
  std::filesystem::create_directories(output);
  const std::string stem = argc >= 5 ? argv[4] : "life-reflection";
  std::vector<Row> rows;std::ifstream file(corpus/(stem+"-keystrokes.tsv"));
  std::string line;
  while(std::getline(file,line)){
    std::istringstream in(line);Row r;std::string a,b,c;
    std::getline(in,r.kind,'\t');std::getline(in,a,'\t');std::getline(in,b,'\t');std::getline(in,c);
    r.standard=unhex(a);r.hsu=unhex(b);r.original=unhex(c);rows.push_back(r);
  }
  FCITX_ASSERT(!rows.empty());
  Log::setLogRule("default=1");
  auto root=std::filesystem::absolute(output)/("context-"+requested);
  std::filesystem::remove_all(root);
  setupTestingEnvironment(TESTING_BINARY_DIR,{TESTING_BINARY_DIR "/src"},{TESTING_BINARY_DIR "/test"});
  setenv("MIXED_CHEWING_DATA_HOME",(root/"data").c_str(),1);
  setenv("FCITX_CONFIG_HOME",(root/"config").c_str(),1);
  char a[]="articleaudit",b[]="--disable=all",c[]="--enable=testim,testfrontend,mixedchewing";
  char *args[]={a,b,c};MixedTestInstance instance(3,args);instance.addonManager().registerDefaultLoader(nullptr);
  instance.eventDispatcher().schedule([&]{
    auto group=instance.inputMethodManager().currentGroup();group.inputMethodList().clear();
    group.inputMethodList().emplace_back("keyboard-us");group.inputMethodList().emplace_back("mixed-chewing");
    group.setDefaultInputMethod("");instance.inputMethodManager().setGroup(group);
    auto *frontend=instance.addonManager().addon("testfrontend");
    auto uuid=frontend->call<ITestFrontend::createInputContext>("article-audit");
    auto *ic=instance.inputContextManager().findByUUID(uuid);
    std::string delivered;
    auto watcher=instance.watchEvent(EventType::InputContextCommitString,EventWatcherPhase::PreInputMethod,[&](Event&e){
      auto text=static_cast<CommitStringEvent&>(e).text();delivered+=text;
      frontend->call<ITestFrontend::pushCommitExpectation>(text);
    });
    auto key=[&](Key k){return frontend->call<ITestFrontend::sendKeyEvent>(uuid,k,false);};
    auto type=[&](const std::string&s){for(unsigned char ch:s)if(!key(Key(static_cast<KeySym>(ch))))delivered+=ch;};
    key(Key("Control+space"));auto *engine=instance.inputMethodEngine(ic);
    auto reset=[&]{InputContextEvent event(ic,EventType::InputContextReset);engine->reset(*instance.inputMethodEntry(ic),event);};
    for(auto layout:{"Default Keyboard","Hsu's Keyboard"}){
      bool hsu=std::string(layout)=="Hsu's Keyboard";
      if ((hsu ? "hsu" : "standard") != requested) continue;
      RawConfig config;config.setValueByPath("Layout",layout);config.setValueByPath("ExperimentalMixedDecoder", nativeHan ? "False" : "True");engine->setConfig(config);
      reset();delivered.clear();size_t checkpoints=0;
      for(const auto&r:rows){
        if(nativeHan && r.kind!="H") { key(Key("Return")); continue; }
        if(r.kind=="H")type(hsu?r.hsu:r.standard);
        else if(r.kind=="L" || r.kind=="D")type(r.original);
        else if(r.kind=="S"){if(!key(Key("space")))delivered+=' ';}
        else if(r.kind=="N"){
          bool accepted=key(Key("Return"));
          if(accepted)accepted=key(Key("Return"));
          if(!accepted)delivered+='\n';
        }else{
          if(!key(Key(Key::keySymFromUnicode(codepoint(r.original)))))delivered+=r.original;
        }
        ++checkpoints;
      }
      key(Key("Return"));
      std::ofstream(output/(hsu?"hsu-full.txt":"standard-full.txt"))<<delivered;
      std::ofstream(output/(hsu?"hsu-pending.txt":"standard-pending.txt"))<<ic->inputPanel().preedit().toString();
      std::ofstream isolated(output/(hsu?"hsu-english.tsv":"standard-english.tsv"));
      for(const auto&r:rows)if(!nativeHan && (r.kind=="L" || r.kind=="D")){
        reset();delivered.clear();type(r.original);key(Key("space"));
        isolated<<hex(r.original)<<'\t'<<hex(delivered)<<'\t'<<hex(ic->inputPanel().preedit().toString())<<'\n';
      }
      std::cout<<(hsu?"hsu":"standard")<<" physical/mixed rows: "<<checkpoints<<std::endl;
    }
    instance.exit();
  });instance.exec();
}
