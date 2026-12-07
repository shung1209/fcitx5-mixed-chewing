// SPDX-License-Identifier: LGPL-2.1-or-later
#include "englishlexicon.h"
#include "testdir.h"
#include <fcitx-utils/log.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
using namespace fcitx;
int main() {
  const auto root = std::filesystem::path(TESTING_BINARY_DIR) / "path-fixture";
  std::filesystem::remove_all(root);
  const auto xdg = root / "xdg";
  const auto fcitx = xdg / "fcitx5";
  std::filesystem::create_directories(fcitx / "mixed-chewing");
  setenv("XDG_CONFIG_HOME", xdg.c_str(), 1);
  unsetenv("FCITX_CONFIG_HOME");
  unsetenv("SKIP_FCITX_USER_PATH");
  FCITX_ASSERT(EnglishLexicon::configRoot() == fcitx);
  std::ofstream(fcitx / "mixed-chewing/english.txt") << "pathsentinel\n-english\n";
  EnglishLexicon lexicon;
  lexicon.reload();
  FCITX_ASSERT(lexicon.isWord("pathsentinel"));
  FCITX_ASSERT(!lexicon.isWord("english"));
  PersonalDictionary personal;
  const auto termsFile = fcitx / "mixed-chewing/personal-terms.tsv";
  personal.load(termsFile);
  FCITX_ASSERT(personal.change('E',"ICCP-site_42",{},false));
  FCITX_ASSERT(personal.change('C',"妳好","ㄋㄧˇ ㄏㄠˇ",false));
  FCITX_ASSERT(!personal.change('E',"bad\tword",{},false));
  FCITX_ASSERT(!personal.change('Z',"bogus",{},false));
  FCITX_ASSERT(!personal.change('C',"妳好","ㄋㄧˇ",false));
  FCITX_ASSERT(!personal.change('C',"妳好","ˇ ˇ",false));
  FCITX_ASSERT(!personal.change('C',"你好","ㄋㄧˇ ㄏㄠˇ",true));
  lexicon.reload();
  FCITX_ASSERT(lexicon.isPersonalWord("iccp-SITE_42"));
  FCITX_ASSERT(lexicon.isPersonalPrefix("ICCP-"));
  lexicon.reload(fcitx,false);
  FCITX_ASSERT(!lexicon.isPersonalWord("ICCP-site_42"));
  PersonalDictionary reopened; reopened.load(termsFile);
  FCITX_ASSERT(reopened.terms().size() == 2);
  FCITX_ASSERT(reopened.change('C',"妳好","ㄋㄧˇ ㄏㄠˇ",true));
  FCITX_ASSERT(reopened.change('E',"ICCP-site_42",{},true));
  lexicon.reload(); FCITX_ASSERT(!lexicon.isPersonalWord("ICCP-site_42"));
  PersonalDictionary deleted; deleted.load(termsFile);
  FCITX_ASSERT(deleted.terms().size() == 1 && deleted.terms()[0].kind == 'D');
  FCITX_ASSERT(deleted.change('A',"autowordx",{},false));
  FCITX_ASSERT(deleted.change('E',"pinnedword",{},false));
  lexicon.reload(fcitx,true,true); FCITX_ASSERT(lexicon.isPersonalWord("autowordx"));
  lexicon.reload(fcitx,true,false); FCITX_ASSERT(!lexicon.isPersonalWord("autowordx"));
  FCITX_ASSERT(lexicon.isPersonalWord("pinnedword"));
  FCITX_ASSERT(deleted.change('E',"autowordx",{},true));
  PersonalDictionary blockedWord; blockedWord.load(termsFile);
  FCITX_ASSERT(blockedWord.blockedAutomatic("autowordx"));
  FCITX_ASSERT(!blockedWord.change('A',"autowordx",{},false));
  FCITX_ASSERT(blockedWord.clearAutomaticEnglish());
  FCITX_ASSERT(!blockedWord.blockedAutomatic("autowordx"));
  lexicon.reload(); FCITX_ASSERT(lexicon.isPersonalWord("pinnedword"));
  FCITX_ASSERT(blockedWord.change('E',"pinnedword",{},true));
  const auto blocked = root / "blocked";
  { std::ofstream file(blocked); file << "blocked"; }
  PersonalDictionary unavailable; unavailable.load(blocked / "terms.tsv");
  FCITX_ASSERT(!unavailable.change('E',"notstored",{},false));
  FCITX_ASSERT(unavailable.terms().empty());
  // Editing the actual default path, then reloading, must change behavior.
  std::ofstream(fcitx / "mixed-chewing/english.txt") << "english\n-pathsentinel\n";
  lexicon.reload();
  FCITX_ASSERT(lexicon.isWord("english"));
  FCITX_ASSERT(!lexicon.isWord("pathsentinel"));
  const auto userFile = fcitx / "mixed-chewing/english.txt";
  std::ofstream(userFile) << "sentinela\n";
  lexicon.reload();
  const auto savedTime = std::filesystem::last_write_time(userFile);
  std::ofstream(userFile) << "sentinelb\n";
  std::filesystem::last_write_time(userFile, savedTime);
  lexicon.reload();
  FCITX_ASSERT(!lexicon.isWord("sentinela"));
  FCITX_ASSERT(lexicon.isWord("sentinelb"));
  // The unchanged-file cache must retain additions on repeated activation.
  lexicon.reload();
  FCITX_ASSERT(lexicon.isWord("sentinelb"));
  const auto override = root / "custom-fcitx";
  std::filesystem::create_directories(override / "mixed-chewing");
  std::ofstream(override / "mixed-chewing/english.txt") << "overridesentinel\n-english\n";
  setenv("FCITX_CONFIG_HOME", override.c_str(), 1);
  FCITX_ASSERT(EnglishLexicon::configRoot() == override);
  lexicon.reload();
  FCITX_ASSERT(lexicon.isWord("overridesentinel"));
  FCITX_ASSERT(!lexicon.isWord("english"));
}
