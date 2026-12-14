// SPDX-License-Identifier: LGPL-2.1-or-later
#include <fcitx/addonfactory.h>
#include <fcitx/addoninstance.h>
#include <fcitx/userinterface.h>
class GridTestUI : public fcitx::UserInterface {
public:
  void update(fcitx::UserInterfaceComponent, fcitx::InputContext *) override {}
  bool available() override { return true; }
  void suspend() override {}
  void resume() override {}
};
class GridTestFactory : public fcitx::AddonFactory {
public:
  fcitx::AddonInstance *create(fcitx::AddonManager *) override { return new GridTestUI; }
};
#ifdef FCITX_ADDON_FACTORY_V2
FCITX_ADDON_FACTORY_V2(mixedgridui, GridTestFactory);
#else
FCITX_ADDON_FACTORY(GridTestFactory);
#endif
