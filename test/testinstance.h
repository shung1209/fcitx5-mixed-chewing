// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include <fcitx-utils/eventdispatcher.h>
#include <fcitx/instance.h>
namespace fcitx {
// Instance::eventDispatcher() is newer than the supported 5.1.7 baseline.
// Keep the same test scheduling on both versions, with dispatcher lifetime
// ending before the base Instance destroys its event loop.
class MixedTestInstance : public Instance {
public:
  using Instance::Instance;
  EventDispatcher &eventDispatcher() {
    if (!dispatcher_.eventLoop()) dispatcher_.attach(&eventLoop());
    return dispatcher_;
  }
private:
  EventDispatcher dispatcher_;
};
}
