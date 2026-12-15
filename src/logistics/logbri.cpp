#include "upgrades/widescreen/widescreen.h"
#include "logistics/logbri.h"

#include <cstdio>

#include "Lib/aError.h"
#include "Object/cmponent.h"
#include "Vfx/vfx.h"
#include "crt/ftol.h"
#include "crt/x87cmp.h"
#include "gui/afont.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "Lib/Cident.h"
#include "Lib/Inifile.h"
#include "Smacker/smacker.h"
#include "Sound/soundsys.h"
#include "Vfx/sprites.h"
#include "Vfx/vfx3d.h"
#include "gui/awindow.h"
#include "gui/events.h"
#include "gui/winput.h"
#include "logistics/logdlg.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "logistics/mrblock.h"
#include "logistics/ticker.h"
#include "HonorB.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "network/multplyr.h"

BriefingHooks briefingHooks;
void briefDrawScreenButtons() { Logistics().drawScreenButtons(); }
void briefSetUpPurchaseScreen(int32_t slide) { Logistics().setUpPurchaseScreen(slide); }
void briefSetUpRepairScreen(int32_t slide) { Logistics().setUpRepairScreen(slide); }
void briefSetUpMainScreen(int32_t keepPrevious) { Logistics().setUpMainScreen(keepPrevious); }
void briefSetUpBriefingScreen(int32_t slide) { Logistics().setUpBriefingScreen(slide); }
void briefStartScenario(char* name) { events.mission->StartScenario(name); }
int32_t briefIsChannelPlaying(int32_t channel) { return soundSystem->isChannelPlaying(channel); }
// 0x006dd35d to 0x006dd36b, 0x006dd034 to 0x006dd047.
// FIX (A): docs/fixes.md (BriefingScreen::setUpMission, setUpOperation): no chat window, no call (the original calls through 0).
void briefShowSessionScreen(int32_t show) {
  if (logFields.chatWindow != nullptr) logFields.chatWindow->ShowGUIWindow(show);
}
// 0x006dcfb8 to 0x006dd012.
// FIX (A): docs/fixes.md (BriefingScreen::setUpMission, setUpOperation): no purchase or lab screen, skipped (the original reads
// through 0).
void briefRemoveLobbyTimers() {
  auto* purchase = logFields.purchaseScreen;
  if (purchase != nullptr && purchase->timerOn != 0) {
    application->RemoveTimer(purchase, 7);
    purchase->timerOn = 0;
  }
  auto* lab = static_cast<LogInvScreen*>(logFields.labScreen);
  if (lab != nullptr && lab->timerOn != 0) {
    application->RemoveTimer(lab, 8);
    lab->timerOn = 0;
  }
}

BriefingScreenHooks briefingScreenHooks;
MechBriefDrag mechBriefDrag;

namespace {
// Windows' PtInRect 0x77a2ac: right and bottom outside. FIX (A): docs/fixes.md (InterfaceObject::handleEvent).
bool ptInRect(const GuiRect& r, int32_t x, int32_t y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }

LogMechList* mechList() { return logFields.mechsB; }
LogVehicleList* vehicleList() { return logFields.vehiclesB; }
LogWarriorList* warriorList() { return logFields.warriorsB; }

void setUpDeploy() { logFields.briefingScreen->setUpDeploy(); }
void calcTonnages() { logFields.briefingScreen->calcTonnages(); }

// The dialog the refusals show (0x006de02f and 0x006de3eb on): its text, one button.
void fillDialog(char* text) {
  ReusableDialog* dialog = logFields.reusableDialog;
  dialog->setText(text);
  dialog->setTwoButton(0);
  dialog->callbackRoutine = nullptr;
  dialog->button1->setUpPicture("bh_okay.tga");
  dialog->button1->setDownPicture("bg_okay.tga");
  dialog->button1->disabled = 0;
  dialog->button1->draw();
  dialog->activate();
}

double tonnageAfter(float tonnage) { return double(curDeployTonnage) + double(tonnage); }
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006dd7c0 ?init@MechBriefBlock@@QAEXPAVLogMech@@PAVlObject@@JJ@Z
void MechBriefBlock::init(LogMech* newMech, lObject* owner, int32_t atX, int32_t atY) {
  lObject::init(atX, atY, 0x34, 0x2e, nullptr, owner->lport());
  mech = newMech;
  newMech->field24c = this;
  owner->addChild(this);
  drawBackground();
}

// MCX.EXE 2.99.7.2601 @ 0x006dd810 ?init@MechBriefBlock@@QAEXPAVLogVehicle@@PAVlObject@@JJ@Z
void MechBriefBlock::init(LogVehicle* newVehicle, lObject* owner, int32_t atX, int32_t atY) {
  lObject::init(atX, atY, 0x34, 0x2e, nullptr, owner->lport());
  vehicle = newVehicle;
  newVehicle->field0c8 = this;
  owner->addChild(this);
  drawBackground();
}

// MCX.EXE 2.99.7.2601 @ 0x006dd860 ?destroy@MechBriefBlock@@UAEXXZ
void MechBriefBlock::destroy() {
  mech = nullptr;
  vehicle = nullptr;
  lObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006deb90 ?drawBackground@MechBriefBlock@@QAEXXZ
void MechBriefBlock::drawBackground() {
  auto* art = new lPort;
  char text[0x100];
  Logistics log;
  if (mech == nullptr) {
    std::snprintf(text, sizeof text, "%slogart\\lscupv00.tga", artPath);
    art->init(text);
    std::snprintf(text, sizeof text, "%s", vehicle->name);
    const int32_t textWidth = guiFonts.greenFont->width(reinterpret_cast<uint8_t*>(text));
    aFont::writeString(guiFonts.greenFont, art->frame(), (width() - textWidth) / 2, 3, reinterpret_cast<uint8_t*>(text), -1);
    auto* body = new lPort;
    body->init(art->width(), art->height(), -1);
    VFX_pane_wipe(body->frame(), 0xff);
    for (int32_t location = 0; location < 5; ++location) log.drawVehicleBodyLoc(vehicle, location, body, 0xd, 0xe);
    body->copyTo(art->frame(), 0, 0, -1);
    delete body;
  } else {
    std::snprintf(text, sizeof text, "%slogart\\lscupm00.tga", artPath);
    art->init(text);
    LogWarrior* pilot = nullptr;
    if (mech->field84 == 0)
      pilot = mech->warrior;
    else
      warriorList()->getWarriorInfo(mech->pilot, pilot);
    // FIX (A): docs/fixes.md (MechBriefBlock): no warrior at all (the original reads address 0x1c).
    std::snprintf(text, sizeof text, "%s", pilot != nullptr ? pilot->callsign : "");
    const int32_t textWidth = guiFonts.greenFont->width(reinterpret_cast<uint8_t*>(text));
    aFont::writeString(guiFonts.greenFont, art->frame(), (width() - textWidth) / 2, 3, reinterpret_cast<uint8_t*>(text), -1);
    auto* body = new lPort;
    body->init(0x19, 0x1e, -1);
    VFX_pane_wipe(body->frame(), 0x10);
    for (int32_t location = 0; location < 8; ++location) log.drawMechBodyLoc(mech, location, body, 0, 0);
    body->copyTo(art->frame(), 2, 0xe, -1);
    if (pilot == nullptr)
      std::snprintf(text, sizeof text, "%spilot%02d.tga", artPath, mech->pilot);
    else
      std::snprintf(text, sizeof text, "%s%s", artPath, pilot->picture);
    auto* face = new lPort;
    face->init(text);
    face->copyTo(art->frame(), 0x1c, 0xe, -1);
    delete body;
    delete face;
    VFX_line_draw(art->frame(), 3, 0xb, 0x19, 0xb, 0, 0x12);
    VFX_line_draw(art->frame(), 3, 0xc, 0x19, 0xc, 0, 0x12);
    if (!(mech->condition == 0.0f) && mech->condition == mech->condition) {
      int32_t color;
      if (mech->condition < 0.5) {
        color = 0xf2;
        if (mech->condition <= 0.2) color = 0xef;
      } else {
        color = 0xb;
      }
      const int32_t end = crt_ftol(double(mech->condition) * 23.0) + 3;
      VFX_line_draw(art->frame(), 3, 0xb, end, 0xb, 0, color);
      VFX_line_draw(art->frame(), 3, 0xc, end, 0xc, 0, color);
    }
    if (pilot != nullptr && x87Below(pilot->health, 6.0f)) {
      VFX_line_draw(art->frame(), crt_ftol(double(pilot->health) * 3.0 + 31.0), 0xb, 0x2f, 0xb, 0, 0x10);
      VFX_line_draw(art->frame(), crt_ftol(double(pilot->health) * 3.0 + 31.0), 0xc, 0x2f, 0xc, 0, 0x10);
    }
  }
  if (events.MPlayer != nullptr) {
    const int32_t index = mech == nullptr ? vehicleList()->getVehicleIndex(vehicle) : mechList()->getMechIndex(mech);
    if (index < 0) log.darken(0, logisticFadeTable, art);
  }
  aObject* owner = parent;
  if (owner != nullptr) {
    if (static_cast<void*>(owner) == static_cast<void*>(logFields.briefingScreen)) {
      VFX_line_draw(art->frame(), 0, 0, width() - 1, 0, 0, 0x32);
      VFX_line_draw(art->frame(), 0, 1, 0, height() - 2, 0, 0x32);
      VFX_line_draw(art->frame(), 0, height() - 1, width() - 1, height() - 1, 0, 0x15);
      VFX_line_draw(art->frame(), width() - 1, 0, width() - 1, height() - 2, 0, 0x15);
    }
    art->copyTo(static_cast<lObject*>(owner)->lport()->frame(), x(), y(), -1);
  }
  delete art;
}

// MCX.EXE 2.99.7.2601 @ 0x006dd880 ?handleEvent@MechBriefBlock@@UAEXPAVaEvent@@@Z
void MechBriefBlock::handleEvent(aEvent* event) {
  MechBriefDrag& drag = mechBriefDrag;
  char text[0x100];
  if (drag.dragging == 0 && drag.pressed == 0) {
    if (event->x < globalX()) return;
    if (globalX() + 1 + width() < event->x) return;
    if (event->y < globalY()) return;
    if (globalY() + 1 + height() < event->y) return;
  }
  aObject* const owner = parent;
  if (owner != nullptr && drag.dragging == 0 && (event->type == 8 || event->type == 9)) {
    owner->handleEvent(event);
    return;
  }
  const int32_t type = event->type;
  const auto screen = [] { return logFields.briefingScreen; };
  const auto atScreen = [&](aObject* object) { return static_cast<void*>(object) == static_cast<void*>(screen()); };
  Logistics log;

  if (type == 4 || type == 6) {
    if (type == 6 && drag.dragging != 0) return;
    if (drag.pressed != 0 && type == 4) return;
    if (application->grabbedObject() == nullptr) {
      drag.pressed = 0;
      return;
    }
    application->release();
    drag.pressed = 0;
    drag.dragging = 0;
    if (logFields.dragIcon != nullptr) delete logFields.dragIcon;
    logFields.dragIcon = nullptr;

    int32_t row = 0, column = 0;
    int32_t dropX = 0, dropY = 0;  // FIX (A): the right button's scan reads stack the original never set
    bool placed = false;
    LogMech* const m = mech;
    LogVehicle* const v = vehicle;

    const auto finishPlacement = [&](int32_t r, int32_t c) {
      if (parent != nullptr) parent->removeChild(this);
      screen()->addChild(this);
      moveTo(screen()->slots[r * 4 + c].left, screen()->slots[r * 4 + c].top, 0);
      drawBackground();
      calcTonnages();
    };
    const auto tooHeavy = [&]() {
      cLoadString(thisInstance, 0x4c, text, 0xfe);
      fillDialog(text);
      eventHooks.playBettySample(0);
      screen()->drawTonnageBar();
    };
    const auto addMechTo = [&](int32_t r, int32_t c, bool setPilot) {
      if (briefingHooks.sendAddMech != nullptr) briefingHooks.sendAddMech(m, r, c);
      logGenHooks.playSample(0x34);
      logFields.deployedMech[r * 4 + c][0] = mechList()->getMechIndex(m);
      curDeployTonnage = crt_ftol(tonnageAfter(m->curTonnage));
      m->deployed = -1;
      if (setPilot) warriorList()->setDeployed(m->pilot, -1);
    };
    const auto addVehicleTo = [&](int32_t r, int32_t c, bool clearMech) {
      if (briefingHooks.sendAddVehicle != nullptr) briefingHooks.sendAddVehicle(v, r, c);
      logGenHooks.playSample(0x34);
      if (clearMech) logFields.deployedMech[r * 4 + c][0] = -1;
      logFields.deployedMech[r * 4 + c][1] = vehicleList()->getVehicleIndex(v);
      curDeployTonnage = crt_ftol(tonnageAfter(v->curTonnage));
      v->deployed = -1;
    };
    // The free slot's test (0x006de3a7): true when it took the block.
    const auto placeInFree = [&](int32_t r, int32_t c) {
      if (m != nullptr) {
        if (tonnageAfter(m->curTonnage) <= double(maxDeployTonnage) || logFields.noTonnageLimit != 0) {
          if (briefingHooks.sendAddMech != nullptr) briefingHooks.sendAddMech(m, r, c);
          logGenHooks.playSample(0x34);
          logFields.deployedMech[r * 4 + c][0] = mechList()->getMechIndex(m);
          curDeployTonnage = crt_ftol(tonnageAfter(m->curTonnage));
          m->deployed = -1;
          warriorList()->setDeployed(m->pilot, -1);
          return true;
        }
        return false;
      }
      if (tonnageAfter(v->curTonnage) <= double(maxDeployTonnage) || logFields.noTonnageLimit != 0) {
        addVehicleTo(r, c, false);
        return true;
      }
      return false;
    };

    if (type != 6) {
      dropX = event->x;
      dropY = event->y;
      row = 0;
    } else if (drag.fromSlot == 0) {
      int32_t choice = -1;
      if (winput::asyncKeyState(0x31) < 0)
        choice = 0;
      else if (winput::asyncKeyState(0x32) < 0)
        choice = 1;
      else if (winput::asyncKeyState(0x33) < 0)
        choice = 2;
      bool taken = false;
      if (choice < 0) {
        for (int32_t r = 0; r < 3 && !taken; ++r)
          for (int32_t c = 0; c < 4; ++c)
            if (logFields.deploySlot[r * 4 + c] != 0 && logFields.deployedMech[r * 4 + c][0] == -1 &&
                logFields.deployedMech[r * 4 + c][1] == -1) {
              row = r, column = c, taken = true;
              break;
            }
        if (!taken) row = 3;
      } else {
        row = choice;
      }
      if (!taken) {
        for (column = 0; column < 4; ++column) {
          if (logFields.deployFlag(row * 4 + column) == 0) break;
          if (logFields.deployedMech[row * 4 + column][0] == -1 && logFields.deployedMech[row * 4 + column][1] == -1) {
            taken = true;
            break;
          }
        }
      }
      if (taken) {
        if (placeInFree(row, column)) {
          finishPlacement(row, column);
          setUpDeploy();
          return;
        }
        tooHeavy();
        ++row;
      } else {
        row = 3;
      }
    } else {
      row = 3;
    }

    // The slots the block was dropped on (0x006de4d4): from `row` on, each row's four slots.
    for (; row < 3 && !placed; ++row) {
      for (column = 0; column < 4; ++column) {
        const int32_t slot = row * 4 + column;
        if (logFields.deploySlot[slot] == 0 || !ptInRect(screen()->slots[slot], dropX, dropY)) continue;
        auto* temp = new lPort;
        temp->init(0x34, 0x2e, -1);
        VFX_pane_wipe(temp->frame(), 0x10);
        screen()->slotPort->copyTo(temp->frame(), 0, 0, -1);
        temp->copyTo(screen()->lport()->frame(), screen()->slots[slot].left, screen()->slots[slot].top, 0);
        delete temp;
        if (logFields.deployedMech[slot][0] >= 0) {
          LogMech* old = nullptr;
          mechList()->getMechInfo(logFields.deployedMech[slot][0], &old);
          curDeployTonnage = crt_ftol(double(curDeployTonnage) - double(old->curTonnage));
          old->deployed = 0;
          if (old->field24c != nullptr) delete static_cast<MechBriefBlock*>(old->field24c);
          old->field24c = nullptr;
          logFields.deployedMech[slot][0] = -1;
          if (m != nullptr) {
            if (x87Below(double(maxDeployTonnage), tonnageAfter(m->curTonnage))) {
              tooHeavy();
              break;
            }
            addMechTo(row, column, false);
          } else {
            if (x87Below(double(maxDeployTonnage), tonnageAfter(v->curTonnage))) {
              tooHeavy();
              break;
            }
            addVehicleTo(row, column, true);
          }
          finishPlacement(row, column);
          placed = true;
          break;
        }
        if (logFields.deployedMech[slot][1] < 0) {
          if (placeInFree(row, column)) {
            finishPlacement(row, column);
            placed = true;
            break;
          }
          tooHeavy();
          break;
        }
        LogVehicle* oldVehicle = nullptr;
        vehicleList()->getVehicleInfo(logFields.deployedMech[slot][1], oldVehicle);
        curDeployTonnage = crt_ftol(double(curDeployTonnage) - double(oldVehicle->curTonnage));
        oldVehicle->deployed = 0;
        if (oldVehicle->field0c8 != nullptr) delete static_cast<MechBriefBlock*>(oldVehicle->field0c8);
        oldVehicle->field0c8 = nullptr;
        logFields.deployedMech[slot][1] = -1;
        if (m == nullptr) {
          if (tonnageAfter(v->curTonnage) <= double(maxDeployTonnage)) {
            addVehicleTo(row, column, false);
            finishPlacement(row, column);
            placed = true;
            break;
          }
          tooHeavy();
          break;
        }
        if (x87Below(double(maxDeployTonnage), tonnageAfter(m->curTonnage))) {
          tooHeavy();
          break;
        }
        if (briefingHooks.sendAddMech != nullptr) briefingHooks.sendAddMech(m, row, column);
        logGenHooks.playSample(0x34);
        logFields.deployedMech[slot][1] = -1;
        logFields.deployedMech[slot][0] = mechList()->getMechIndex(m);
        curDeployTonnage = crt_ftol(tonnageAfter(m->curTonnage));
        m->deployed = -1;
        warriorList()->setDeployed(m->pilot, -1);
        finishPlacement(row, column);
        placed = true;
        break;
      }
    }
    if (placed) {
      setUpDeploy();
      return;
    }

    uint32_t sample = 0x34;
    if (drag.fromSlot == 0) {
      ScrollPane* pane = screen()->mechPane;
      sample = 0x33;
      if (pane->globalX() < event->x && event->x < pane->globalX() + pane->width() && pane->globalY() < event->y &&
          event->y < pane->globalY() + pane->height())
        sample = 0x34;
    }
    logGenHooks.playSample(sample);
    if (mech == nullptr) {
      vehicle->deployed = 0;
    } else {
      mech->deployed = 0;
      warriorList()->setDeployed(mech->pilot, 0);
    }
    if (parent != nullptr) parent->removeChild(this);
    screen()->mechPane->addChild(this);
    setUpDeploy();
    return;
  }

  if (type == 7) {
    if (drag.dragging != 0) {
      drag.dragY = event->y - 0x17;
      drag.dragX = event->x - 0x1a;
      logFields.dragIcon->moveTo(drag.dragX, drag.dragY, 0);
      return;
    }
    if (application->grabbedObject() == nullptr && event->key == 0) {
      cLoadString(thisInstance, globalX() < 0xd1 ? 0x22 : 0x21, text, 0xfe);
      logFields.ticker->setString(text);
    }
    return;
  }

  if (type == 1) {
    if (drag.pressed != 0) return;
  } else if (type == 3) {
    if (drag.dragging != 0) return;
    drag.pressed = -1;
  } else {
    return;
  }

  BriefingBox* shown = screen()->shownBox;
  if (shown != nullptr && shown->parent != nullptr) shown->parent->removeChild(shown);
  int32_t stateFlag;
  if (mech == nullptr) {
    auto* box = static_cast<BriefingBox*>(vehicle->briefingBox);
    screen()->addChild(box);
    screen()->shownBox = box;
    box->drawBackground();
    stateFlag = vehicle->field84;
  } else {
    auto* box = static_cast<BriefingBox*>(mech->briefingBox);
    screen()->addChild(box);
    screen()->shownBox = box;
    box->drawBackground();
    stateFlag = mech->field84;
  }
  if (stateFlag == 0 || screen()->field4c8 != 0) return;

  drag.fromSlot = atScreen(owner) ? 1 : 0;
  auto* spare = new lPort;
  auto* portB = new lPort;
  spare->init(0x1ad, 0x70, -1);
  portB->init(0x72, 0x57, -1);
  VFX_pane_wipe(portB->frame(), 0x10);
  logGenHooks.playSample(0x35);
  application->grab(this);
  if (type == 1) drag.dragging = -1;
  drag.dragX = globalX();
  drag.dragY = globalY();
  auto* icon = new DragIcon;
  logFields.dragIcon = icon;
  icon->init(drag.dragX, drag.dragY, 0x34, 0x2e, nullptr, nullptr);
  int32_t scrollOffset = 0;
  if (!atScreen(owner)) scrollOffset = screen()->mechPane->getScrollOffset();
  VFX_pane_copy(static_cast<lObject*>(owner)->lport()->frame(), x(), y() + scrollOffset, logFields.dragIcon->lport()->frame(),
                0, 0, -1);
  VFX_line_draw(logFields.dragIcon->lport()->frame(), 0, 0, 0x33, 0, 0, 0xea);
  VFX_line_draw(logFields.dragIcon->lport()->frame(), 0, 1, 0, 0x2d, 0, 0xea);
  VFX_line_draw(logFields.dragIcon->lport()->frame(), 0, 0x2d, 0x33, 0x2d, 0, 0xea);
  VFX_line_draw(logFields.dragIcon->lport()->frame(), 0x33, 0, 0x33, 0x2d, 0, 0xea);
  spare->destroy();
  if (atScreen(owner)) {
    auto* temp = new lPort;
    temp->init(0x34, 0x2e, -1);
    VFX_pane_wipe(temp->frame(), 0x10);
    screen()->slotPort->copyTo(temp->frame(), 0, 0, -1);
    temp->copyTo(screen()->lport()->frame(), x(), y(), 0);
    delete temp;
  } else {
    spare->init(0x34, 0x2e, -1);
    VFX_pane_wipe(spare->frame(), 0x10);
    VFX_pane_copy(spare->frame(), 0, 0, static_cast<lObject*>(owner)->lport()->frame(), x(), y(), -1);
  }
  delete spare;
  delete portB;

  if (atScreen(owner)) {
    bool found = false;
    for (int32_t row = 0; row < 3; ++row) {
      for (int32_t column = 0; column < 4; ++column) {
        const int32_t slot = row * 4 + column;
        if (logFields.deploySlot[slot] == 0 || !ptInRect(screen()->slots[slot], event->x, event->y)) continue;
        if (mech != nullptr) {
          mech->deployed = 0;
          logFields.deployedMech[slot][0] = -1;
          curDeployTonnage = crt_ftol(double(curDeployTonnage) - double(mech->curTonnage));
          warriorList()->setDeployed(mech->pilot, 0);
        } else {
          vehicle->deployed = 0;
          logFields.deployedMech[slot][1] = -1;
          curDeployTonnage = crt_ftol(double(curDeployTonnage) - double(vehicle->curTonnage));
        }
        calcTonnages();
        if (briefingHooks.sendRemoveForce != nullptr) briefingHooks.sendRemoveForce(row, column);
        found = true;
        row = 3;
        break;
      }
    }
    Assert(found, 0, "Could not find the slot this item occupied", nullptr);
  } else if (mech != nullptr) {
    LogInventoryItem* item = mech->inventory->head;
    while (item != nullptr && MasterComponentList[item->masterId].form != 4) item = item->next;
    // FIX (A): docs/fixes.md (MechBriefBlock): a mech with no item of that form passes (the original reads address 0x38).
    const uint32_t refusal = item != nullptr && item->stats->hit != 0 ? 0x35d
                             : (mech->part[0x101 - 0xc8] == 0 || mech->part[0x103 - 0xc8] == 0 ||
                                mech->part[0x105 - 0xc8] == 0 || mech->part[0x107 - 0xc8] == 0 ||
                                mech->part[0x109 - 0xc8] == 0 || mech->part[0x10b - 0xc8] == 0 ||
                                mech->part[0x10d - 0xc8] == 0 || mech->part[0x10f - 0xc8] == 0)
                                   ? 0x364
                                   : 0;
    if (refusal != 0) {
      cLoadString(thisInstance, refusal, text, 0xfe);
      application->release();
      drag.dragging = 0;
      drag.pressed = 0;
      setUpDeploy();
      fillDialog(text);
      return;
    }
    mech->deployed = -1;
    warriorList()->setDeployed(mech->pilot, -1);
    setUpDeploy();
  } else {
    vehicle->deployed = -1;
    setUpDeploy();
  }
  screen()->addChild(logFields.dragIcon);
  logFields.dragIcon->ShowGUIWindow(-1);
  logFields.dragIcon->setDepth(100);
}

namespace {
void loadArt(lPort* port, const char* name) {
  char path[0x100];
  std::snprintf(path, sizeof path, "%slogart\\%s", artPath, name);
  port->init(path);
}

bool multiplayer() { return events.MPlayer != nullptr; }
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006da4b0 ?init@BriefingScreen@@QAEXXZ
void BriefingScreen::init() {
  state = 1;
  curDeployTonnage = 0;
  shownBox = nullptr;
  movieSeen = 0;
  field4c8 = 0;
  chatTimer = 0;
  chatBlinking = 0;
  field4d4 = 0;
  // UPGRADE (widescreen): docs/widescreen-screens.md
  uint32_t error = uint32_t(lObject::init(0, 0, 0x280 + upgrades::widescreen::panelExtra(), 0x1e0, nullptr, nullptr));
  Assert(error == 0, error, "Unable to init briefing screen", nullptr);
  char path[0x100];
  std::snprintf(path, sizeof path, "%slogart\\lsbbk00.tga", artPath);
  error = uint32_t(lport()->init(path));
  Assert(error == 0, error, "Unable to init repair screen image", nullptr);
  missionPane = new ScrollPane;
  Assert(missionPane != nullptr, 0, " Not enough memory for missionScroll ", nullptr);
  std::snprintf(path, sizeof path, "%slogart\\lsbbk01.tga", artPath);
  missionPane->init(0xb9, 0xdb, 7, 0x6b, path);
  missionPane->setDisplayPort(nullptr, -1, -1);
  mechPane = new ScrollPane;
  Assert(mechPane != nullptr, 0, " Not enough memory for deployScroll ", nullptr);
  mechPane->init(0xc4, 0x7a, 7, 0x15e, static_cast<const char*>(nullptr));
  missionPort = new lPort;
  Assert(missionPort != nullptr, 0, " Not enough memory for missionPort ", nullptr);
  missionPort->init(0xad, 0xdd, -1);
  VFX_pane_wipe(missionPort->frame(), 0x10);
  chatBlinkPort = new lPort;
  Assert(chatBlinkPort != nullptr, 0, " Not enough memory for chatBlinker ", nullptr);
  std::snprintf(path, sizeof path, "%slogart\\lsbdw08.tga", artPath);
  chatBlinkPort->init(path);
  chatRegularPort = new lPort;
  Assert(chatRegularPort != nullptr, 0, " Not enough memory for chatRegular ", nullptr);
  std::snprintf(path, sizeof path, "%slogart\\lsbdw03.tga", artPath);
  chatRegularPort->init(path);
  movieEndPort = nullptr;
  mechIndex = nullptr;
  addChild(missionPane);
  addChild(mechPane);
  ShowGUIWindow(0);
  events.screenWindow->addChild(this);
  static const int32_t rects[12][4] = {{0xdf, 0x28, 0x113, 0x56},  {0x115, 0x28, 0x149, 0x56}, {0xdf, 0x58, 0x113, 0x86},
                                       {0x115, 0x58, 0x149, 0x86}, {0xdf, 0x98, 0x113, 0xc6}, {0x115, 0x98, 0x149, 0xc6},
                                       {0xdf, 200, 0x113, 0xf6},   {0x115, 200, 0x149, 0xf6}, {0xdf, 0x108, 0x113, 0x136},
                                       {0x115, 0x108, 0x149, 0x136}, {0xdf, 0x138, 0x113, 0x166}, {0x115, 0x138, 0x149, 0x166}};
  for (int32_t i = 0; i < 12; ++i) slots[i] = GuiRect{rects[i][0], rects[i][1], rects[i][2], rects[i][3]};
  smack = nullptr;
  movieWindow = nullptr;
  slotPort = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006da9c0 ?drawBackground@BriefingScreen@@QAEXXZ
void BriefingScreen::drawBackground() {
  auto* art = new lPort;
  loadArt(art, "lsbbk00.tga");
  VFX_pane_copy(art->frame(), 0, 0, lport()->frame(), 0, 0, -1);
  if (slotPort == nullptr) {
    slotPort = new lPort;
    slotPort->init(0x34, 0x2e, -1);
    VFX_pane_wipe(slotPort->frame(), 0xff);
    VFX_pane_copy(art->frame(), slots[0].left, slots[0].top, slotPort->frame(), 0, 0, -1);
  }
  art->destroy();
  loadArt(art, "lsbdf06.tga");
  {
    int32_t offset = 0x240;
    for (int32_t row = 0; offset < 0x270; ++row, offset += 0x10) {
      for (int32_t column = 0; column < 4; ++column) {
        if (logFields.deployFlag((offset - 0x240) / 4 + column) == 0)
          art->copyTo(lport()->frame(), slots[row * 4 + column].left + 1, slots[row * 4 + column].top + 1, -1);
      }
    }
  }
  art->destroy();
  FullPathFileName terrainTga, terrainFit;
  terrainTga.init(terrainPath, logFields.missionName, ".log.tga");
  terrainFit.init(terrainPath, logFields.missionName, ".fit");
  FitIniFile fit;
  int32_t error = fit.open(terrainFit.fullName, READ, 0x32);
  Assert(error == 0, uint32_t(error), "Could not find terrain file from .TGA ", nullptr);
  error = fit.seekBlock("TerrainData");
  Assert(error == 0, uint32_t(error), "Could not find TerrainData block in terrain .FIT file", nullptr);
  int32_t verticesBlockSide = 0, blocksMapSide = 0;
  float metersPerVertex = 0.0f;
  error = fit.readIdLong("VerticesBlockSide", verticesBlockSide);
  Assert(error == 0, uint32_t(error), "Could not find variable VerticesBlockSide in terrain .FIT file", nullptr);
  error = fit.readIdLong("BlocksMapSide", blocksMapSide);
  Assert(error == 0, uint32_t(error), "Could not find variable BlocksMapSide in terrain .FIT file", nullptr);
  error = fit.readIdFloat("MetersPerVertex", metersPerVertex);
  Assert(error == 0, uint32_t(error), "Could not find variable MetersPerVertex in terrain .FIT file", nullptr);
  const int32_t vertices = blocksMapSide * verticesBlockSide;
  fit.close();
  const uint32_t mapError = uint32_t(art->init(terrainTga.fullName));
  if (mapError != 0) Fatal(mapError, " Unable to create Port for TacMap ", nullptr);
  const int32_t xMax = art->frame()->window->x_max;
  const int32_t yMax = art->frame()->window->y_max;
  SCRNVERTEX quad[4] = {};
  // UPGRADE (widescreen): docs/widescreen-screens.md: the map in the middle of its wider field.
  const int32_t mapShift = upgrades::widescreen::panelExtra() / 2;
  quad[0].vx = 0x159 + mapShift, quad[0].vy = 0x1a;
  quad[1].vx = 0x273 + mapShift, quad[1].vy = 0x1a, quad[1].u = uint32_t(xMax) << 16;
  quad[2].vx = 0x273 + mapShift, quad[2].vy = 0x134, quad[2].u = uint32_t(xMax) << 16, quad[2].v = uint32_t(yMax) << 16;
  quad[3].vx = 0x159 + mapShift, quad[3].vy = 0x134, quad[3].v = uint32_t(yMax) << 16;
  VFX_map_polygon(lport()->frame(), 4, quad, art->frame()->window, 2);
  loadArt(art, "lsbdf02.tga");
  art->copyTo(lport()->frame(), 0xd6, 0x18, -1);
  art->destroy();
  if (multiplayer()) {
    const double n = double(vertices);
    const float scale = float(std::sqrt(n * n + n * n) * double(metersPerVertex) * 0.0017667844522968198);
    const int32_t first = networkTeam() == 1 ? 6 : 0;
    const auto marker = [&](int32_t zone, int32_t rowY) {
      const float x = logFields.mpPosition(first + 2 * zone), y = logFields.mpPosition(first + 2 * zone + 1);
      const double k = 0.7071067690849304;
      const float yk = float(double(y) * k);
      const double sum = double(x) * k + double(yk);
      const float d = float(double(yk) - double(x) * k);
      const float d2 = float(double(d) / double(scale));
      const float px = float(sum / double(scale) + 490.0 + double(mapShift));  // UPGRADE (widescreen): docs/widescreen-screens.md
      const float py = float(141.0 - double(d2) + 31.0);
      const int32_t xm = crt_ftol((double(px) - 351.0 - double(mapShift)) * 0.5 + 351.0 + double(mapShift));
      VFX_line_draw(lport()->frame(), 0x157 + mapShift, rowY, xm, rowY, 0, 0x1f);
      const int32_t iy = crt_ftol(double(py));
      const int32_t ix = crt_ftol(double(px));
      VFX_line_draw(lport()->frame(), xm, rowY, ix, iy, 0, 0x1f);
      const int32_t left = crt_ftol(double(px) - 2.0);
      const int32_t right = crt_ftol(double(px) + 2.0);
      VFX_line_draw(lport()->frame(), left, iy, right, iy, 0, 0x1f);
      const int32_t top = crt_ftol(double(py) - 2.0);
      const int32_t bottom = crt_ftol(double(py) + 2.0);
      VFX_line_draw(lport()->frame(), ix, top, ix, bottom, 0, 0x1f);
      const int32_t above = crt_ftol(double(py) - 1.0);
      const int32_t before = crt_ftol(double(px) - 1.0);
      AG_pixel_write(lport()->frame(), before, above, 0x1f);
      const int32_t after = crt_ftol(double(px) + 1.0);
      AG_pixel_write(lport()->frame(), after, above, 0x1f);
      const int32_t below = crt_ftol(double(py) + 1.0);
      AG_pixel_write(lport()->frame(), after, below, 0x1f);
      AG_pixel_write(lport()->frame(), before, below, 0x1f);
    };
    marker(0, 0x24);
    if (logFields.deployFlag(4) != 0 || multiplayer()) {
      loadArt(art, "lsbdf03.tga");
      art->copyTo(lport()->frame(), 0xd6, 0x88, -1);
      art->destroy();
      marker(1, 0x94);
      if (logFields.deployFlag(8) != 0 || multiplayer()) {
        loadArt(art, "lsbdf04.tga");
        art->copyTo(lport()->frame(), 0xd6, 0xf8, -1);
        art->destroy();
        marker(2, 0x104);
      }
    }
  }
  delete art;
  setUpMission();
}

// MCX.EXE 2.99.7.2601 @ 0x006db5b0 ?display@BriefingScreen@@UAEXXZ
void BriefingScreen::display() {
  if (showing == 0) return;
  lObject::display();
  if (shell.movieOver == 0) {
    if (logFields.movieRequested != 0) {
      if (field5c8 != 0) {
        setUpOperation();
        return;
      }
      field5c8 = 1;
    }
  } else if (InDemo == 0) {
    movieSeen = 0;
    removeChild(movieWindow);
    auto* port = new lPort;
    loadArt(port, "lsb_op6.tga");
    port->copyTo(lport()->frame(), 0xc, 0x6f, -1);
    delete port;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006db6e0 ?destroy@BriefingScreen@@UAEXXZ
void BriefingScreen::destroy() {
  StopSmackerMovies();
  events.screenWindow->removeChild(this);
  const auto drop = [](lPort*& port) {
    if (port != nullptr) {
      delete port;
      port = nullptr;
    }
  };
  drop(chatBlinkPort);
  drop(chatRegularPort);
  drop(slotPort);
  if (mechIndex != nullptr) {
    ::operator delete(mechIndex);
    mechIndex = nullptr;
  }
  drop(missionPort);
  if (smack != nullptr) {
    logisticsHeap->free(smack);
    smack = nullptr;
  }
  if (movieWindow != nullptr) {
    delete movieWindow;
    movieWindow = nullptr;
  }
  if (mechPane != nullptr) {
    delete mechPane;
    mechPane = nullptr;
  }
  if (missionPane != nullptr) {
    missionPane->setDisplayPort(nullptr, 0, -1);
    delete missionPane;
    missionPane = nullptr;
  }
  drop(movieEndPort);
  lObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006db880 ?mpCalcTonnages@BriefingScreen@@QAEXXZ
void BriefingScreen::mpCalcTonnages() {
  auto* art = new lPort;
  curDeployTonnage = 0;
  for (int32_t group = 0; group < 3;) {
    int32_t total = 0;
    LogMech* mech = nullptr;
    LogVehicle* vehicle = nullptr;
    const bool home = group == 1 && networkHomeTeamCount() == 2;
    const auto sum = [&]() {
      for (int32_t i = 0; i < 4; ++i) {
        const int32_t slot = group * 4 + i;
        if (logFields.deployedMech[slot][0] < 0) {
          if (logFields.deployedMech[slot][1] >= 0) {
            logFields.vehiclesB->getVehicleInfo(logFields.deployedMech[slot][1], vehicle);
            total = crt_ftol(double(total) + double(vehicle->curTonnage));
          }
        } else {
          logFields.mechsB->getMechInfo(logFields.deployedMech[slot][0], &mech);
          total = crt_ftol(double(total) + double(mech->curTonnage));
        }
      }
    };
    if (home) {
      sum();
      curDeployTonnage += total;
    } else {
      for (int32_t i = 0; i < 4; ++i) {
        const int32_t slot = group * 4 + i;
        LogMech* found = nullptr;
        LogVehicle* foundVehicle = nullptr;
        if (logFields.deployedMech[slot][0] < 0) {
          if (logFields.deployedMech[slot][1] >= 0) {
            logFields.vehiclesB->getVehicleInfo(logFields.deployedMech[slot][1], foundVehicle);
            if (foundVehicle != nullptr) {
              sum();
              curDeployTonnage += total;
              break;
            }
          }
        } else {
          logFields.mechsB->getMechInfo(logFields.deployedMech[slot][0], &found);
          if (found != nullptr) {
            sum();
            curDeployTonnage += total;
            break;
          }
        }
      }
    }
    int32_t rowY = 0x18;
    int32_t number = 2;
    if (group == 1) rowY = 0x88, number = 3;
    if (group == 2) rowY = 0xf8, number = 4;
    char text[0x100];
    std::snprintf(text, sizeof text, "%slogart\\lsbdf0%d.tga", artPath, number);
    art->destroy();
    art->init(text);
    art->copyTo(lport()->frame(), 0xd6, rowY, -1);
    std::snprintf(text, sizeof text, "%d", total);
    const int32_t width = guiFonts.blueFont->width(reinterpret_cast<uint8_t*>(text));
    aFont::writeString(guiFonts.blackFont, lport()->frame(), 0x13f - width, rowY + 4, reinterpret_cast<uint8_t*>(text), -1);
    ++group;
  }
  art->destroy();
  delete art;
  drawTonnageBar();
}

// MCX.EXE 2.99.7.2601 @ 0x006dbb10 ?calcTonnages@BriefingScreen@@QAEXXZ
void BriefingScreen::calcTonnages() {
  if (multiplayer()) {
    mpCalcTonnages();
    return;
  }
  int32_t total = 0;
  auto* art = new lPort;
  char text[0x100];
  loadArt(art, "lsbdf02.tga");
  art->copyTo(lport()->frame(), 0xd6, 0x18, -1);
  const auto sumGroup = [&](int32_t group) {
    total = 0;
    for (int32_t i = 0; i < 4; ++i) {
      const int32_t slot = group * 4 + i;
      if (logFields.deployedMech[slot][0] < 0) {
        if (logFields.deployedMech[slot][1] >= 0) {
          LogVehicle* vehicle = nullptr;
          logFields.vehiclesB->getVehicleInfo(logFields.deployedMech[slot][1], vehicle);
          total = crt_ftol(double(total) + double(vehicle->curTonnage));
        }
      } else {
        LogMech* mech = nullptr;
        logFields.mechsB->getMechInfo(logFields.deployedMech[slot][0], &mech);
        total = crt_ftol(double(total) + double(mech->curTonnage));
      }
    }
  };
  sumGroup(0);
  curDeployTonnage = total;
  std::snprintf(text, sizeof text, "%d", total);
  int32_t width = guiFonts.blackFont->width(reinterpret_cast<uint8_t*>(text));
  aFont::writeString(guiFonts.blackFont, lport()->frame(), 0x13f - width, 0x1c, reinterpret_cast<uint8_t*>(text), -1);
  if (logFields.deployFlag(4) != 0) {
    art->destroy();
    loadArt(art, "lsbdf03.tga");
    art->copyTo(lport()->frame(), 0xd6, 0x88, -1);
    sumGroup(1);
    std::snprintf(text, sizeof text, "%d", total);
    width = guiFonts.blueFont->width(reinterpret_cast<uint8_t*>(text));
    aFont::writeString(guiFonts.blackFont, lport()->frame(), 0x13f - width, 0x8c, reinterpret_cast<uint8_t*>(text), -1);
    curDeployTonnage += total;
    if (logFields.deployFlag(8) != 0) {
      art->destroy();
      loadArt(art, "lsbdf04.tga");
      art->copyTo(lport()->frame(), 0xd6, 0xf8, -1);
      sumGroup(2);
      std::snprintf(text, sizeof text, "%d", total);
      width = guiFonts.blueFont->width(reinterpret_cast<uint8_t*>(text));
      aFont::writeString(guiFonts.blackFont, lport()->frame(), 0x13f - width, 0xfc, reinterpret_cast<uint8_t*>(text), -1);
      curDeployTonnage += total;
    }
  }
  drawTonnageBar();
}

// MCX.EXE 2.99.7.2601 @ 0x006dbee0 ?drawTonnageBar@BriefingScreen@@QAEXXZ
void BriefingScreen::drawTonnageBar() {
  auto* art = new lPort;
  char text[0x100];
  loadArt(art, "lsbdf07.tga");
  art->copyTo(lport()->frame(), 0x157, 0x13f, 0);
  art->destroy();
  std::snprintf(text, sizeof text, "%d", maxDeployTonnage);
  int32_t width = guiFonts.blueFont->width(reinterpret_cast<uint8_t*>(text));
  aFont* font = logFields.noTonnageLimit == 0 ? guiFonts.yellowDropFont : guiFonts.redFont;
  aFont::writeString(font, lport()->frame(), 0x1d9 - width, 0x13f, reinterpret_cast<uint8_t*>(text), -1);
  std::snprintf(text, sizeof text, "%d", curDeployTonnage);
  if (maxDeployTonnage < curDeployTonnage) {
    width = guiFonts.redFont->width(reinterpret_cast<uint8_t*>(text));
    font = guiFonts.redFont;
  } else {
    width = guiFonts.blueFont->width(reinterpret_cast<uint8_t*>(text));
    font = guiFonts.yellowDropFont;
  }
  aFont::writeString(font, lport()->frame(), 0x1d9 - width, 0x149, reinterpret_cast<uint8_t*>(text), -1);
  auto* bar = new lPort;
  int32_t length = crt_ftol(double(curDeployTonnage) / double(maxDeployTonnage) * 149.0);
  if (length != 0) {
    if (length > 0x95) length = 0x95;
    bar->init(length, 0xe, -1);
    loadArt(art, "lsbdf05.tga");
    art->copyTo(bar->frame(), 0, 0, 0);
    bar->copyTo(lport()->frame(), 0x15b, 0x155, -1);
  }
  if (field4c8 == 0) {
    art->destroy();
    const char* name = "lsbdf00.tga";
    if (curDeployTonnage < 1) {
      name = "lsbdf00a.tga";
    } else if (maxDeployTonnage < curDeployTonnage) {
      if (logFields.noTonnageLimit == 0) name = "lsbdf00a.tga";
    } else if (Logistics().requiredAssigned() == 0) {
      if (logFields.noTonnageLimit == 0) name = "lsbdf00a.tga";
    }
    loadArt(art, name);
    art->copyTo(lport()->frame(), 0x20d + upgrades::widescreen::panelExtra(), 0x148, -1);  // UPGRADE (widescreen): docs/widescreen-screens.md
  }
  delete art;
  delete bar;
}

// MCX.EXE 2.99.7.2601 @ 0x006dcef0 ?ShowGUIWindow@BriefingScreen@@UAEXH@Z
void BriefingScreen::ShowGUIWindow(int32_t show) {
  const bool over = shell.movieOver != 0;
  showing = show;
  if (over) missionPane->ShowGUIWindow(show);
  mechPane->ShowGUIWindow(show);
}

// MCX.EXE 2.99.7.2601 @ 0x006dd3b0 ?StopSmackerMovies@BriefingScreen@@QAEXXZ
void BriefingScreen::StopSmackerMovies() {
  if (movieWindow != nullptr) {
    removeChild(movieWindow);
    movieWindow->endSmackerMovie();
    delete movieWindow;
    movieWindow = nullptr;
    movieSeen = 0;
    smack = nullptr;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006dd290 ?setUpMission@BriefingScreen@@QAEXXZ
void BriefingScreen::setUpMission() {
  auto* art = new lPort;
  loadArt(art, multiplayer() ? "lsbdw03.tga" : "lsbdw01.tga");
  art->copyTo(lport()->frame(), 0xc4, 0x65, 0);
  delete art;
  state = 2;
  if (multiplayer()) {
    if (briefingScreenHooks.showSessionScreen != nullptr) briefingScreenHooks.showSessionScreen(0);
  } else {
    StopSmackerMovies();
  }
  missionPane->setDisplayPort(missionPort, 0, 0);
  missionPane->ShowGUIWindow(-1);
}

// MCX.EXE 2.99.7.2601 @ 0x006dcf30 ?setUpOperation@BriefingScreen@@QAEXXZ
void BriefingScreen::setUpOperation() {
  logFields.movieRequested = 0;
  shell.movieOver = 0;
  auto* art = new lPort;
  const char* name;
  if (!multiplayer()) {
    loadArt(art, "lsb_op0.tga");
    art->copyTo(lport()->frame(), 0xc, 0x6f, -1);
    art->destroy();
    name = "lsbdw00.tga";
    if (movieSeen == 0) application->AddTimer(this, 6, 500, 0, 0, 0);
  } else {
    shell.movieOver = -1;
    if (chatTimer != 0) {
      application->RemoveTimer(this, 5);
      field4d4 = 0;
      chatTimer = 0;
    }
    if (briefingScreenHooks.removeLobbyTimers != nullptr) briefingScreenHooks.removeLobbyTimers();
    chatBlinking = 0;
    name = "lsbdw02.tga";
    if (briefingScreenHooks.showSessionScreen != nullptr) briefingScreenHooks.showSessionScreen(-1);
  }
  loadArt(art, name);
  art->copyTo(lport()->frame(), 0xc4, 0x65, 0);
  delete art;
  missionPane->ShowGUIWindow(0);
  StopSmackerMovies();
  state = 1;
  if (movieSeen != 0 && !multiplayer()) {
    if (movieEndPort != nullptr) {
      movieEndPort->copyTo(lport()->frame(), 0xc, 0x6f, -1);
      eventHooks.playBettySample(0x1a);
      while (briefingScreenHooks.isChannelPlaying(0xe) != 0)
        logGenHooks.updateDisplay();
      if (multiplayer()) return;
    }
    if (logFields.movieName != nullptr) {
      FullPathFileName movie;
      movie.init(moviePath, logFields.movieName, ".smk");
      Smack* opened = SmackOpen(movie.fullName, 0xfe000, 0xffffffff);
      smack = opened;
      if (opened == nullptr) return;  // FIX (A): docs/fixes.md (BriefingScreen::setUpOperation)
      auto* window = new aSmackerWindow;
      GuiRect rect{0xc, 0x6f, int32_t(opened->Width), int32_t(opened->Height)};
      movieWindow = window;
      window->init(&rect, nullptr);
      addChild(window);
      window->startSmackerMovie(smack, 0);
      window->draw();
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006dd410 ?setUpDeploy@BriefingScreen@@QAEXXZ
void BriefingScreen::setUpDeploy() {
  ScrollPane* pane = mechPane;
  for (int32_t n = pane->numberOfChildren(); n > 0; --n) pane->removeChild(pane->child(0));
  if (mechIndex != nullptr) {
    ::operator delete(mechIndex);
    mechIndex = nullptr;
  }
  mechCount = 0;
  LogVehicle* vehicleHead = logFields.vehiclesB->head;
  for (LogMech* mech = logFields.mechsB->head; mech != nullptr; mech = mech->next) {
    if (mech->pilot < 0) continue;
    auto* block = static_cast<MechBriefBlock*>(mech->field24c);
    if (mech->deployed == 0) {
      if (block != nullptr) {
        delete block;
        mech->field24c = nullptr;
      }
      ++mechCount;
    } else if (block != nullptr) {  // FIX (A): docs/fixes.md (BriefingScreen::setUpDeploy)
      block->drawBackground();
    }
  }
  for (LogVehicle* vehicle = vehicleHead; vehicle != nullptr; vehicle = vehicle->next) {
    auto* block = static_cast<MechBriefBlock*>(vehicle->field0c8);
    if (vehicle->deployed == 0) {
      if (block != nullptr) {
        delete block;
        vehicle->field0c8 = nullptr;
      }
    } else if (block != nullptr) {  // FIX (A): docs/fixes.md (BriefingScreen::setUpDeploy)
      block->drawBackground();
    }
  }
  const int32_t count = mechCount;
  mechIndex = static_cast<int32_t*>(::operator new(size_t(count) * 4));
  int32_t at = 0, index = 0;
  for (LogMech* mech = logFields.mechsB->head; mech != nullptr; mech = mech->next, ++index)
    if (mech->pilot >= 0 && mech->deployed == 0) mechIndex[at++] = index;
  auto* port = new lPort;
  const int32_t total = logFields.vehiclesB->getVehicleCount() + count;
  int32_t height;
  if (total < 7) {
    height = pane->height();
  } else {
    height = (total / 3 + 1) * 0x34;
    if (total % 3 == 0) height -= 0x34;
  }
  port->init(0xc5, height, -1);
  VFX_pane_wipe(port->frame(), 0x10);
  const int32_t slider = pane->sliderTop;
  pane->setDisplayPort(port, -1, -1);
  int32_t place = 0;
  for (int32_t i = 0; i < count; ++i, ++place) {
    LogMech* mech = nullptr;
    logFields.mechsB->getMechInfo(mechIndex[i], &mech);
    auto* block = new MechBriefBlock;
    block->init(mech, pane, (place % 3) * 0x38 + 4, (place / 3) * 0x34 + 3);
  }
  for (LogVehicle* vehicle = logFields.vehiclesB->head; vehicle != nullptr; vehicle = vehicle->next) {
    if (vehicle->deployed != 0) continue;
    auto* block = new MechBriefBlock;
    block->init(vehicle, pane, (place % 3) * 0x38 + 4, (place / 3) * 0x34 + 3);
    ++place;
  }
  pane->setSliderPos(slider);
}

// MCX.EXE 2.99.7.2601 @ 0x006dc270 ?handleEvent@BriefingScreen@@UAEXPAVaEvent@@@Z
void BriefingScreen::handleEvent(aEvent* event) {
  if (logFields.currentScreen != this) return;
  char text[0x100];
  const auto say = [&](uint32_t id) {
    cLoadString(thisInstance, id, text, 0xfe);
    logFields.ticker->setString(text);
  };
  const auto inside = [](int32_t left, int32_t top, int32_t right, int32_t bottom, int32_t x, int32_t y) {
    return ptInRect(GuiRect{left, top, right, bottom}, x, y);
  };
  const auto stamp = [&](lPort* port, int32_t x, int32_t y) { port->copyTo(lport()->frame(), x, y, -1); };
  if (event->key == 0 && event->type != 0x13) {
    application->SetCurrentCursor(0);
    if (briefingScreenHooks.drawScreenButtons != nullptr) briefingScreenHooks.drawScreenButtons();
    const int32_t x = event->x, y = event->y;
    if (inside(2, 2, 0xd0, 0xd, x, y)) {
      say(0x1d);
    } else if (inside(2, 0x10, 0xd0, 0x21, x, y)) {
      say(0x286);
      stamp(multiplayer() ? logFields.mainHoverMP : logFields.mainHover, 2, 0x10);
    } else if (inside(2, 0x22, 0xd0, 0x33, x, y)) {
      say(0x1e);
    } else if (inside(2, 0x34, 0xd0, 0x45, x, y)) {
      say(0x41);
      if (field4c8 == 0) stamp(logFields.purchaseHover, 2, 0x34);
    } else if (inside(2, 0x46, 0xd0, 0x57, x, y)) {
      say(0x42);
      if (field4c8 == 0) stamp(logFields.repairHover, 2, 0x46);
    } else if (inside(0x20c + upgrades::widescreen::panelExtra(), 2, 0x24d + upgrades::widescreen::panelExtra(), 0xd, x, y)) {
      say(0x1f);
    } else {
      bool done = false;
      if (inside(0xde, 0x1a, 0x14a, 0x164, x, y)) {
        for (int32_t row = 0; row < 3 && !done; ++row) {
          for (int32_t column = 0; column < 4; ++column) {
            if (logFields.deployFlag(row * 4 + column) == 0) break;
            if (!ptInRect(slots[row * 4 + column], x, y)) continue;
            if (logFields.deployedMech[row * 4 + column][0] < 0 && logFields.deployedMech[row * 4 + column][1] < 0)
              say(0x20);
            else
              say(0x21);
            done = true;
            break;
          }
        }
      }
      if (!done) {
        if (inside(0x20d + upgrades::widescreen::panelExtra(), 0x148, 0x26a + upgrades::widescreen::panelExtra(), 0x15a, x, y)) {
          say(0x22);
        } else if (inside(0xd3, 0x16f, 0x27f + upgrades::widescreen::panelExtra(), 0x1df, x, y)) {
          say(0x23);
        } else if (inside(7, 0x15d, 0xcb, 0x1d8, x, y)) {
          say(0x24);
        } else if (inside(0xc2, 0x67, 0xcf, 0xde, x, y)) {
          say(state == 1 ? 0x26 : 0x27);
        } else if (inside(0xc2, 0xe0, 0xcf, 0x14a, x, y)) {
          if (state != 2) say(0x28);
        } else {
          logFields.ticker->setString(nullptr);
        }
      }
    }
  }

  const int32_t type = event->type;
  if (type == 9) {
    const bool both = winput::asyncKeyState(0x11) != 0 && winput::asyncKeyState(0x12) != 0;
    if (!multiplayer() && events.cheatsOn != 0 && int32_t(event->key) == -0x45 && both) ResourcePoints += 1000;  // 0x006dc8ea cmp ecx, -0x45
  }
  switch (type) {
    case 1: {
      mechBriefDrag.mouseDown = -1;
      const int32_t x = event->x - globalX();
      const int32_t y = event->y - globalY();
      if (field4c8 == 0 && inside(2, 0x34, 0xd1, 0x45, x, y)) {
        if (briefingScreenHooks.setUpPurchaseScreen != nullptr) briefingScreenHooks.setUpPurchaseScreen(-1);
        return;
      }
      if (field4c8 == 0 && inside(2, 0x46, 0xd1, 0x57, x, y)) {
        if (briefingScreenHooks.setUpRepairScreen != nullptr) briefingScreenHooks.setUpRepairScreen(-1);
        return;
      }
      if (inside(2, 0x10, 0xd1, 0x21, x, y)) {
        if (!multiplayer()) {
          StopSmackerMovies();
          logGenHooks.playSample(0x36);
          if (briefingScreenHooks.setUpMainScreen != nullptr) briefingScreenHooks.setUpMainScreen(0);
          return;
        }
        if (briefingScreenHooks.checkExit != nullptr) briefingScreenHooks.checkExit();
        return;
      }
      if (inside(0xc2, 0x67, 0xd1, 0xde, x, y)) {
        logGenHooks.playSample(0x36);
        setUpOperation();
        return;
      }
      if (inside(0xc2, 0xdf, 0xd1, 0x14a, x, y)) {
        logGenHooks.playSample(0x36);
        setUpMission();
        return;
      }
      if (field4c8 == 0 && inside(0x205 + upgrades::widescreen::panelExtra(), 0x14a, 0x270 + upgrades::widescreen::panelExtra(), 0x15c, x, y)) {
        if (curDeployTonnage == 0 ||
            ((maxDeployTonnage < curDeployTonnage || Logistics().requiredAssigned() == 0) && logFields.noTonnageLimit == 0)) {
          eventHooks.playBettySample(0x1b);
          return;
        }
        auto* art = new lPort;
        loadArt(art, "lsbdf01.tga");
        art->copyTo(lport()->frame(), 0x20d + upgrades::widescreen::panelExtra(), 0x148, -1);  // UPGRADE (widescreen): docs/widescreen-screens.md
        logGenHooks.updateDisplay();
        delete art;
        if (!multiplayer()) {
          const int32_t force = logFields.vehiclesB->count + logFields.mechsB->count + logFields.vehiclesA->count +
                                logFields.mechsA->count;
          if (force < 0x33) {
            logGenHooks.playSample(0x3a);
            if (briefingScreenHooks.startScenario != nullptr)
              briefingScreenHooks.startScenario(events.mission->scenarios[events.mission->scenarioId]);
            return;
          }
          logGenHooks.playSample(0x33);
          char format[0x100];
          cLoadString(thisInstance, 0x373, format, 0xfe);
          char message[0x100];
          std::snprintf(message, sizeof message, format, force, 0x32, force - 0x32);
          ReusableDialog* dialog = logFields.reusableDialog;
          dialog->setText(message);
          dialog->setTwoButton(0);
          dialog->callbackRoutine = nullptr;
          dialog->button1->setUpPicture("bh_okay.tga");
          dialog->button1->setDownPicture("bg_okay.tga");
          dialog->button1->disabled = 0;
          dialog->button1->draw();
          dialog->activate();
          return;
        }
        field4c8 = -1;
        if (briefingScreenHooks.sendReadyForBattle != nullptr) briefingScreenHooks.sendReadyForBattle();
        char format[0xc8];
        cLoadString(thisInstance, 0x379, format, 199);
        char message[0x100];
        const char* name = networkLocalPlayerName();
        std::snprintf(message, sizeof message, format, name);
        if (briefingScreenHooks.sendChat != nullptr) briefingScreenHooks.sendChat(0, message);
        return;
      }
      break;
    }
    case 4:
      mechBriefDrag.mouseDown = 0;
      globalX();
      globalY();
      return;
    case 8:
      if (event->key == 0x1b && shell.movieOver == 0) {
        StopSmackerMovies();
        return;
      }
      if (briefingScreenHooks.processCheatCode != nullptr) briefingScreenHooks.processCheatCode(event->scanCode);
      return;
    case 0x13:
      if (event->wParam == 6) {
        movieSeen = -1;
        application->RemoveTimer(this, 6);
        setUpOperation();
        return;
      }
      if (event->wParam == 5) {
        if (chatBlinking != 0) {
          chatBlinking = 0;
          chatRegularPort->copyTo(lport()->frame(), 0xc4, 0x65, -1);
          return;
        }
        chatBlinking = -1;
        chatBlinkPort->copyTo(lport()->frame(), 0xc5, 0x65, -1);
      }
      return;
    default: break;
  }
}
