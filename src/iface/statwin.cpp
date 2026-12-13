#include "iface/statwin.h"

#include <cstdio>

#include "Object/cmponent.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Vfx/vfx.h"
#include "gui/afont.h"
#include "gui/aport.h"
#include "gui/display.h"

// MCX.EXE 2.99.7.2601 @ 0x00694d00 ?init@InfoWindow@@QAEJJJJJJ@Z (InfoWindow::init)
// FIX (A): docs/fixes.md (InfoWindow): no title bar: the original calls showZoomButtons on address 0.
int32_t InfoWindow::init(int32_t x, int32_t y, int32_t w, int32_t h, int32_t forPart) {
  const int32_t result = aTitleWindow::init(x, y, w, h, nullptr);
  if (result != 0) return result;
  if (titleBar != nullptr) titleBar->showCloseButton(-1);
  if (resizeButton != nullptr) resizeButton->ShowGUIWindow(-1);
  if (titleBar != nullptr) titleBar->showZoomButtons(0);
  setBackColor(2);
  partId = forPart;
  lastTick = ::display.tickCount();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00694d80 ?display@InfoWindow@@UAEXXZ (InfoWindow::display)
void InfoWindow::display() {
  if (IsShowing() == 0) return;
  if (IsHidden() != 0 && slide == 0) return;
  if (lastTick + 0x1f4 < ::display.tickCount()) {
    draw();
    lastTick = ::display.tickCount();
  }
  aObject::display();
}

// MCX.EXE 2.99.7.2601 @ 0x00694de0 ?DrawMechInfo@@YAXPAVaObject@@@Z (DrawMechInfo)
// FIX (A): docs/fixes.md (InfoWindow): an object that is not a mover, or a part number past the names or the master list,
// is not drawn; the lines stay inside their 256 bytes (the original reads past its names and writes past its line).
void DrawMechInfo(aObject* object) {
  static const char* const names[9] = {"Head", "Center Torso", "Left Torso", "Right Torso", "Left Arm",
                                       "Right Arm", "Left Leg", "Right Leg", nullptr};
  PANE* const frame = object->port()->frame();
  VFX_pane_wipe(frame, object->backColor());
  if (objectList == nullptr) return;
  BaseObject* const found = objectList->findObjectFromPart(static_cast<InfoWindow*>(object)->partId);
  if (found == nullptr) return;
  const int32_t cls = found->objectClass;
  if (cls != 2 && cls != 3 && cls != 4 && cls != 8) return;
  auto* mover = static_cast<Mover*>(found);
  char line[0x100];
  std::snprintf(line, sizeof line, "Damaged bits of %s", mover->ifaceName != nullptr ? mover->ifaceName : "(null)");
  aFont::writeString(guiFonts.whiteFont, frame, 2, 10, reinterpret_cast<uint8_t*>(line), -1);
  int32_t count = int32_t(mover->numAmmos) + int32_t(mover->numWeapons) + int32_t(mover->numOther);
  int32_t y = 0x1e;
  if (count <= 0) return;
  const MoverInventoryItem* item = mover->inventory;
  for (; count > 0; --count, ++item) {
    if (item->broken == 0) continue;
    const uint8_t where = item->field14;
    if (where > 8 || int32_t(item->masterId) >= NumMasterComponents) continue;
    std::snprintf(line, sizeof line, "%s %s", names[where] != nullptr ? names[where] : "(null)",
                  MasterComponentList[item->masterId].abbreviation);
    aFont::writeString(guiFonts.whiteFont, frame, 10, y, reinterpret_cast<uint8_t*>(line), -1);
    y += 10;
  }
}
