// SPDX-License-Identifier: LGPL-2.1-or-later
#include <fcitx-utils/utf8.h>
#include <cstdlib>
#include <string>
int main() {
  using namespace fcitx::utf8;
  if (lengthValidated("ABC中文😀") != 6) return 1;
  for (const auto &s : {std::string("\xc0\xaf"), std::string("\xed\xa0\x80"),
                         std::string("\xf4\x90\x80\x80"), std::string("\xe4\xb8"), std::string("\x80")})
    if (lengthValidated(s) != INVALID_LENGTH) return 2;
  if (lengthValidated("") != 0) return 3;
  return 0;
}
