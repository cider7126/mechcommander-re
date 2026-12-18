#include "upgrades/widescreen/widescreen.h"
#include "logistics/mrblock.h"

#include <cstdio>
#include <cstring>
#include <utility>

#include "Lib/aError.h"
#include "Object/cmponent.h"
#include "Vfx/sprites.h"
#include "Vfx/vfx.h"
#include "Lib/Heap.h"
#include "crt/ftol.h"
#include "crt/x87cmp.h"
#include "gui/afont.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "logistics/invblock.h"
#include "logistics/logdlg.h"
#include "logistics/loggen.h"
#include "main.h"
#include "Sound/soundsys.h"
#include "logistics/ticker.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "logistics/logbri.h"
#include "logistics/loggen.h"
#include "logistics/logrep.h"
#include "logistics/ticker.h"
#include "Sound/soundsys.h"
#include "gui/events.h"

BriefingBoxHooks briefingBoxHooks;
MechRepairHooks mechRepairHooks;
MechRepairBlock* globalMechPurchaseBlock = nullptr;
RepairBlockDrag repairBlockDrag;

// MCX.EXE 2.99.7.2601 @ 0x0071e6c0 ?init@BriefingBox@@QAEXPAVLogMech@@PAVLogVehicle@@@Z
void BriefingBox::init(LogMech* newMech, LogVehicle* newVehicle) {
  mech = newMech;
  vehicle = newVehicle;
  lObject::init(0xd3, 0x16f, 0x1ab + upgrades::widescreen::panelExtra(), 0x6f, nullptr, logFields.labScreen->lport());  // UPGRADE (widescreen): docs/widescreen-screens.md
  if (newMech == nullptr) {
    pane = nullptr;
    return;
  }
  auto* scroll = new ScrollPane;
  pane = scroll;
  scroll->init(0x62, 0x58, 0x143 + upgrades::widescreen::panelExtra(), 0x11, static_cast<const char*>(nullptr));
  if (briefingBoxHooks.setInventory != nullptr) briefingBoxHooks.setInventory(newMech->repairBlock, scroll);
  else static_cast<MechRepairBlock*>(newMech->repairBlock)->setInventory(scroll);
  addChild(scroll);
}

// MCX.EXE 2.99.7.2601 @ 0x0071e780 ?destroy@BriefingBox@@UAEXXZ
void BriefingBox::destroy() {
  if (pane != nullptr) {
    delete pane;
    pane = nullptr;
  }
  lObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x0071e7b0 ?drawBackground@BriefingBox@@QAEXXZ
void BriefingBox::drawBackground() {
  auto* art = new lPort;
  art->init(0x1ab + upgrades::widescreen::panelExtra(), 0x6f, -1);
  if (mech == nullptr) {
    if (briefingBoxHooks.vehicleDrawBackground != nullptr)
      briefingBoxHooks.vehicleDrawBackground(vehicle->repairBlock, -1, art);
    else
      static_cast<VehicleRepairBlock*>(vehicle->repairBlock)->drawBackground(-1, art);
  } else {
    void* repair = mech->repairBlock;
    if (briefingBoxHooks.mechDrawBackground != nullptr) briefingBoxHooks.mechDrawBackground(repair, -1, art);
    else static_cast<MechRepairBlock*>(repair)->drawBackground(-1, art);
    ScrollPane* scroll = pane;
    if (briefingBoxHooks.setInventory != nullptr) briefingBoxHooks.setInventory(repair, scroll);
    else static_cast<MechRepairBlock*>(repair)->setInventory(scroll);
    auto* view = new lPort;
    view->init(0x62, 0x58, -1);
    VFX_pane_copy(scroll->fullPort->frame(), 0, crt_ftol(double(scroll->scrollPos) * double(scroll->scale)), view->frame(), 0,
                  0, -1);
    VFX_pane_copy(view->frame(), 0, 0, art->frame(), 0x143 + upgrades::widescreen::panelExtra(), 0x11, -1);
    VFX_pane_copy(scroll->barPort->frame(), 0, 0, art->frame(), scroll->width() + 0x136 + upgrades::widescreen::panelExtra(), 0x11, -1);
    const int32_t bar = crt_ftol(double(mech->weaponTonnage) / double(mech->freeTonnage) * 55.0);
    const int32_t wide = upgrades::widescreen::panelExtra();  // UPGRADE (widescreen): docs/widescreen-screens.md
    PANE* frame = art->frame();
    VFX_line_draw(frame, 0x16d + wide, 9, 0x1a1 + wide, 9, 0, 0xed);
    VFX_line_draw(art->frame(), 0x16c + wide, 10, 0x1a1 + wide, 10, 0, 0xce);
    VFX_line_draw(art->frame(), 0x16c + wide, 11, 0x1a1 + wide, 11, 0, 0xce);
    VFX_line_draw(art->frame(), 0x16d + wide, 12, 0x1a1 + wide, 12, 0, 0xae);
    VFX_line_draw(art->frame(), 0x1a2 + wide, 10, 0x1a2 + wide, 11, 0, 0xae);
    if (bar != 0) {
      const int32_t end = bar + 0x16c + wide;
      VFX_line_draw(art->frame(), 0x16d + wide, 9, end, 9, 0, 0xe3);
      VFX_line_draw(art->frame(), 0x16c + wide, 10, 0x16c + wide, 11, 0, 0xe3);
      VFX_line_draw(art->frame(), 0x16d + wide, 12, end, 12, 0, 0xe5);
      VFX_line_draw(art->frame(), end + 1, 10, end + 1, 11, 0, 0xe5);
      VFX_line_draw(art->frame(), 0x16d + wide, 10, end, 10, 0, 0xe4);
      VFX_line_draw(art->frame(), 0x16d + wide, 11, end, 11, 0, 0xe4);
      VFX_line_draw(art->frame(), end + 2, 10, end + 2, 11, 0, 0x10);
      VFX_pixel_write(art->frame(), end + 1, 9, 0x10);
      VFX_pixel_write(art->frame(), end + 1, 0xc, 0x10);
    }
    delete view;
  }
  Logistics log;
  log.darken(0, logisticFadeTable, art);
  VFX_pane_copy(art->frame(), 0, 0, logFields.briefingScreen->lport()->frame(), 0xd3, 0x16f, -1);
  delete art;
}

// MCX.EXE 2.99.7.2601 @ 0x0071eba0 ?drawVehicleBackground@BriefingBox@@QAEXXZ (never called; preserved)
void BriefingBox::drawVehicleBackground() {}

// MCX.EXE 2.99.7.2601 @ 0x0071ebb0 ?display@BriefingBox@@UAEXXZ
void BriefingBox::display() {}

// MCX.EXE 2.99.7.2601 @ 0x0071ebc0 ?handleEvent@BriefingBox@@UAEXPAVaEvent@@@Z
void BriefingBox::handleEvent(aEvent* event) {
  aObject* first = child(0);
  if (parent != nullptr && (event->type == 8 || event->type == 9)) {
    parent->handleEvent(event);
    return;
  }
  if (first != nullptr) first->handleEvent(event);
}

// MCX.EXE 2.99.7.2601 @ 0x0071ec10 ?draw@BriefingBox@@UAEXXZ
void BriefingBox::draw() {
  if (mech == nullptr) return;
  auto* view = new lPort;
  view->init(0x62, 0x58, -1);
  ScrollPane* scroll = pane;
  VFX_pane_copy(scroll->fullPort->frame(), 0, crt_ftol(double(scroll->scrollPos) * double(scroll->scale)), view->frame(), 0, 0,
                -1);
  VFX_pane_copy(scroll->barPort->frame(), 0, 0, view->frame(), scroll->width() - 0xd, 0, -1);
  Logistics log;
  log.darken(0, logisticFadeTable, view);
  VFX_pane_copy(view->frame(), 0, 0, logFields.briefingScreen->lport()->frame(), 0x216 + upgrades::widescreen::panelExtra(), 0x180, -1);
  delete view;
}

namespace {
uint8_t partByte(const LogMech* m, int32_t offset) { return m->part[offset - 0xc8]; }

LogInvScreen* labScreen() { return static_cast<LogInvScreen*>(logFields.labScreen); }

lPort* newPort() { return new lPort; }

void freePort(lPort* port) { delete port; }

int32_t damageCode(int32_t current, int32_t maximum) {
  // FIX (A): docs/fixes.md (MechRepairBlock)
  const int32_t percent = maximum == 0 ? 0 : current * 100 / maximum;
  if (percent > 0x32) return percent <= 0x4b ? 2 : 1;
  if (percent > 0x19) return 3;
  return percent != 0 ? 4 : 0;
}

void line(lPort* port, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint8_t color) {
  VFX_line_draw(port->frame(), x0, y0, x1, y1, 0, color);
}

// UPGRADE (widescreen): docs/widescreen-screens.md (MC1-347): the mech bay card's buttons and bars are half the extra longer
// (the picture area keeps its width, the payload list takes the other half).
int32_t barExtra() { return upgrades::widescreen::panelExtra() / 2; }

// The slider's place on the longer bar: the logical x (the original's, 0xec to 0x127) scaled over the bar's 61 + extra.
int32_t sliderX(int32_t logical) { return 0xec + (logical - 0xec) * (61 + barExtra()) / 61; }
int32_t sliderLogical(int32_t shown) { return 0xec + (shown - 0xec) * 61 / (61 + barExtra()); }

// A button or bar art copied `extra` columns longer (column cut - 1 repeated); at no extra, a plain copy.
void copyStretched(lPort* art, lPort* to, int32_t x, int32_t y, int32_t cut) {
  const int32_t extra = barExtra();
  std::vector<uint8_t> wider;
  const uint8_t* pixels = art->frame()->window->buffer;
  if (extra <= 0 || !upgrades::widescreen::stretchColumns(pixels, art->width(), art->height(), cut, extra, wider)) {
    art->copyTo(to->frame(), x, y, -1);
    return;
  }
  lPort* longer = new lPort;
  longer->init(art->width() + extra, art->height(), -1);
  std::memcpy(longer->frame()->window->buffer, wider.data(), wider.size());
  longer->copyTo(to->frame(), x, y, -1);
  longer->destroy();
  delete longer;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00715f20 ?init@MechRepairBlock@@QAEXPAVLogMech@@@Z
void MechRepairBlock::init(LogMech* newMech) {
  mech = newMech;
  smallWeapons = mediumWeapons = longWeapons = otherItems = hitFlags = nullptr;
  smallCount = mediumCount = longCount = otherCount = hitCount = 0;
  bodyPort = nullptr;
  lPort* display = nullptr;
  labScreen()->pane->getDisplayPort(display);
  lObject::init(0, 0, 0x19a + upgrades::widescreen::panelExtra(), 0x70, nullptr, display);  // UPGRADE (widescreen): docs/widescreen-screens.md
  nameIndex = mech->nameIndex;
  auto* scroll = new ScrollPane;
  pane = scroll;
  scroll->init(0x62 + barExtra(), 0x58, 0x135 + barExtra(), 0x11, static_cast<const char*>(nullptr));
  addChild(scroll);
  char path[0x104];
  field4f8 = -1;
  std::snprintf(path, sizeof path, "%slogart\\lsrupm05.tga", artPath);
  spare = newPort();
  spare->init(path);
  int32_t sum = 0;
  for (int32_t at = 0; at < 0x16; at += 2) {
    sum += partByte(mech, 0xc9 + at);
    armorCur[at / 2] = partByte(mech, 0xca + at);
  }
  armorScale = float(61.0 / double(sum));
  sum = 0;
  for (int32_t at = 0; at < 0x10; at += 2) {
    sum += partByte(mech, 0x100 + at);
    internalCur[at / 2] = partByte(mech, 0x101 + at);
  }
  internalScale = float(61.0 / double(sum));
  if (mechRepairHooks.setEngineSlider != nullptr) mechRepairHooks.setEngineSlider(this, -1);
  else setEngineSlider(-1);
  if (mechRepairHooks.setArmorSlider != nullptr) mechRepairHooks.setArmorSlider(this, -1);
  else setArmorSlider(-1);
  if (mechRepairHooks.setInternalSlider != nullptr) mechRepairHooks.setInternalSlider(this, -1);
  else setInternalSlider(-1);
  LogInventoryItem* item = mech->inventory->head;
  // FIX (A): docs/fixes.md (MechRepairBlock)
  while (item != nullptr && MasterComponentList[item->masterId].form != 4) item = item->next;
  engineStats = item != nullptr ? item->stats : nullptr;
  field53c = field508;
  field574 = field540;
  field57c = field578;
}

// MCX.EXE 2.99.7.2601 @ 0x007191b0 ?drawBackground@MechRepairBlock@@QAEXJPAVlPort@@@Z
void MechRepairBlock::drawBackground(int32_t atRow, lPort* port) {
  lPort* art = newPort();
  int32_t standalone = 0;
  lPort* work = newPort();
  lportValue = work;
  char text[0x50] = {};
  int32_t rowForCopy = 0;
  if (atRow < 0) {
    std::snprintf(text, sizeof text, "%slogart\\lsbbkm00.tga", artPath);
    work->init(text);
    rowForCopy = 0;
    standalone = 1;
  } else {
    lPort* backdrop = logFields.unnamedPorts[P10e8];
    work->init(backdrop->width(), backdrop->height(), -1);
    backdrop->copyTo(work->frame(), 0, 0, -1);
    rowForCopy = atRow;
  }
  LogMech* m = mech;
  switch (m->nameVariant) {
    case 0: std::snprintf(text, sizeof text, "%slogart\\lscflma%02d.tga", artPath, m->nameIndex); break;
    case 1: std::snprintf(text, sizeof text, "%slogart\\lscflmw%02d.tga", artPath, m->nameIndex); break;
    case 2: std::snprintf(text, sizeof text, "%slogart\\lscflmj%02d.tga", artPath, m->nameIndex); break;
    default: break;
  }
  art->init(text);
  art->copyTo(work->frame(), 5, 4, -1);
  art->destroy();
  std::snprintf(text, sizeof text, "%slogart\\lscdsm%02d.tga", artPath, m->nameIndex);
  art->init(text);
  art->copyTo(work->frame(), standalone != 0 ? 0xdc : 0xd6, 8, -1);
  freePort(art);
  char format[0x100];
  char label[0x100];
  cLoadString(thisInstance, 0x4e, format, 0xfe);
  crtTonFormat(label, sizeof label, format, double(m->curTonnage), m->weightClass);
  aFont::writeString(guiFonts.blueDropFont, work->frame(), 6, 0x12, reinterpret_cast<uint8_t*>(label), -1);
  LogInvScreen* lab = labScreen();
  if (logFields.currentScreen == lab && lab->selectedMech == m) {
    line(work, 1, 0, width() + 1, 0, 0xf2);
    line(work, 1, 0, 1, height() - 2, 0xf2);
    line(work, 1, height() - 2, width() + 1, height() - 2, 0xf2);
    line(work, width() + 1, 0, width() + 1, height() - 2, 0xf2);
  }
  lPort* target = port;
  lPort* finished = work;
  if (atRow >= 0) {
    labScreen()->pane->getDisplayPort(target);
  }
  VFX_pane_copy(finished->frame(), 0, 0, target->frame(), 0, height() * rowForCopy, -1);
  freePort(finished);
  lportValue = nullptr;
  if (m->pilot >= 0 || m->warrior != nullptr) {
    if (logisticsHooks.setPilotStats != nullptr) logisticsHooks.setPilotStats(this, port);
    else setPilotStats(port);
    if (logisticsHooks.setPilotHealth != nullptr) logisticsHooks.setPilotHealth(this, port);
    else setPilotHealth(port);
  }
  drawButtons(port);
  drawDamageDiagram(port);
  drawBR(port);
  drawArmorSlider(port);
  drawInternalSlider(port);
  drawEngineSlider(port);
  if (port == nullptr) {
    if (invBlockHooks.setInventory != nullptr) invBlockHooks.setInventory(this, nullptr);
    else setInventory(nullptr);
    drawInventory(nullptr);
    if (labScreen()->selectedMech != mech) {
      Logistics log;
      log.darken(atRow, logisticFadeTable, nullptr);
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00719630 ?drawButtons@MechRepairBlock@@QAEXPAVlPort@@@Z
void MechRepairBlock::drawButtons(lPort* port) {
  int32_t rowIndex = 0;
  int32_t standalone = 0;
  if (port == nullptr) {
    labScreen()->pane->getDisplayPort(port);
    rowIndex = row;
  } else {
    standalone = 1;
  }
  lPort* work = newPort();
  lportValue = work;
  work->init(width(), height(), -1);
  VFX_pane_wipe(work->frame(), 0xff);
  LogMech* m = mech;
  hurt = 0;
  LogInventoryItem* item = m->inventory->head;
  if (standalone == 0) {
    while (item != nullptr) {
      if (hurt != 0) break;
      const int32_t form = MasterComponentList[item->masterId].form;
      if (form == 2 || form == 7 || form == 8 || form == 9 || form == 0x10 || form == 0x11 || form == 0x12) {
        for (LogInventoryStat* stat = item->stats; stat != nullptr; stat = stat->next) {
          if (stat->hit != 0) {
            hurt = 1;
            break;
          }
        }
      }
      item = item->next;
    }
  }
  if (hurt != 0) {
    copyStretched(logFields.unnamedPorts[P110c], work, 0xea, 3, 62);
  } else {
    if (standalone != 0) logFields.unnamedPorts[P1118]->copyTo(work->frame(), 0xf8 + upgrades::widescreen::panelExtra(), 3, -1);
    else copyStretched(logFields.unnamedPorts[P1118], work, 0xea, 3, 62);
  }
  refit = 0;
  if (standalone == 0) {
    // FIX (A): docs/fixes.md (MechRepairBlock)
    if (engineStats != nullptr && engineStats->hit != 0) {
      refit = 1;
    } else {
      int32_t odd = 0;
      int32_t even = 0;
      for (int32_t at = 0x101; at <= 0x10f; at += 2) odd += partByte(m, at);
      for (int32_t at = 0x100; at <= 0x10e; at += 2) even += partByte(m, at);
      if (odd != even) {
        refit = 1;
      } else {
        int32_t evenInternal = 0;
        int32_t oddInternal = 0;
        for (int32_t at = 0xca; at <= 0xde; at += 2) evenInternal += partByte(m, at);
        for (int32_t at = 0xc9; at <= 0xdd; at += 2) oddInternal += partByte(m, at);
        if (evenInternal != oddInternal) refit = 1;
      }
    }
  }
  if (refit != 0) {
    copyStretched(logFields.unnamedPorts[P1114], work, 0xea, 0x17, 62);
  } else {
    if (standalone != 0) logFields.unnamedPorts[P111c]->copyTo(work->frame(), 0xf8 + upgrades::widescreen::panelExtra(), 0x17, -1);
    else copyStretched(logFields.unnamedPorts[P111c], work, 0xea, 0x17, 62);
  }
  lPort* finished = lportValue;
  finished->copyTo(port->frame(), 0, height() * rowIndex, -1);
  freePort(finished);
  lportValue = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00719a50 ?drawDamageDiagram@MechRepairBlock@@QAEXPAVlPort@@@Z
void MechRepairBlock::drawDamageDiagram(lPort* port) {
  int32_t rowIndex = 0;
  int32_t atX;
  if (port == nullptr) {
    labScreen()->pane->getDisplayPort(port);
    atX = 0x88;
    rowIndex = row;
  } else {
    atX = 0x8e;
  }
  lPort* backdrop = newPort();
  backdrop->init(0x4b, 0x64, -1);
  VFX_pane_wipe(backdrop->frame(), 0x10);
  backdrop->copyTo(port->frame(), atX, rowIndex * 0x70 + 8, -1);
  freePort(backdrop);
  LogMech* m = mech;
  int32_t code[8];
  for (int32_t i = 0; i < 8; ++i) code[i] = damageCode(partByte(m, 0x101 + 2 * i), partByte(m, 0x100 + 2 * i));
  for (int32_t category = 0; category < 5; ++category) {
    VFX_shape_lookaside(logFields.lookasideArmor[(category + 4) % 5]);
    for (int32_t i = 0; i < 8; ++i) {
      if (code[i] == category)
        VFX_shape_translate_draw(port->frame(), static_cast<const uint8_t*>(logFields.shapes510[m->nameIndex]), i + 0xb, atX,
                                 height() * rowIndex + 8);
    }
  }
  for (int32_t i = 0; i < 8; ++i) code[i] = damageCode(partByte(m, 0xca + 2 * i), partByte(m, 0xc9 + 2 * i));
  for (int32_t category = 0; category < 5; ++category) {
    VFX_shape_lookaside(logFields.lookasideInternal[(category + 4) % 5]);
    for (int32_t i = 0; i < 8; ++i) {
      if (code[i] == category)
        VFX_shape_translate_draw(port->frame(), static_cast<const uint8_t*>(logFields.shapes510[m->nameIndex]), i, atX,
                                 height() * rowIndex + 8);
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00719db0 ?drawBR@MechRepairBlock@@QAEXPAVlPort@@@Z
void MechRepairBlock::drawBR(lPort* port) {
  mech->calcBR();
  int32_t rowIndex = 0;
  if (port == nullptr) {
    labScreen()->pane->getDisplayPort(port);
    rowIndex = row;
  }
  lPort* work = newPort();
  lportValue = work;
  work->init(width(), height(), -1);
  VFX_pane_wipe(work->frame(), 0xff);
  LogMech* m = mech;
  double rating = double(m->br);
  if (!(rating <= 18010.0)) rating = 18010.0;
  const int32_t capped = crt_ftol(rating);
  const int32_t bar = crt_ftol(double(capped) * 5.55247084952804e-05 * 80.0);
  lPort* art = newPort();
  char path[0x110];
  std::snprintf(path, sizeof path, "%slogart\\lsrupm09.tga", artPath);
  art->init(path);
  art->copyTo(work->frame(), 0x72, 5, 0);
  freePort(art);
  line(work, 0x74, 0x58, 0x78, 0x58, 0xe5);
  const int32_t top = 0x57 - bar;
  line(work, 0x74, top, 0x78, top, 0xe3);
  int32_t bottom = 0x58 - bar;
  line(work, 0x73, 0x57, 0x73, bottom, 0xe3);
  line(work, 0x79, 0x57, 0x79, bottom, 0xe5);
  for (int32_t x = 0x74; x <= 0x78; ++x) line(work, x, 0x57, x, bottom, 0xe4);
  line(work, 0x74, 0x56 - bar, 0x78, 0x56 - bar, 0x10);
  VFX_pixel_write(work->frame(), 0x73, top, 0x10);
  VFX_pixel_write(work->frame(), 0x79, top, 0x10);
  const int32_t modifier = m->pilotModifier;
  if (modifier != 0) {
    if (modifier > 0) {
      const double base = double(modifier + capped) <= 18010.0 ? double(modifier) : 18010.0 - double(capped);
      const int32_t clipped = crt_ftol(base);
      const int32_t grown = crt_ftol(double(clipped) * 5.55247084952804e-05 * 80.0);
      bottom = 0x58 - grown - bar;
      if (bottom < 7) bottom = 0x52 - bar;
      if (bottom != 0) {
        line(work, 0x73, top, 0x73, bottom, 0xec);
        for (int32_t x = 0x74; x <= 0x78; ++x) line(work, x, top, x, bottom, 0xc);
        line(work, 0x79, top, 0x79, bottom, 0x54);
        --bottom;
        line(work, 0x74, bottom, 0x78, bottom, 0xec);
      }
    } else {
      int32_t shrunk = ~crt_ftol(double(modifier) * 5.55247084952804e-05 * 80.0);
      if (shrunk > bar) shrunk = bar;
      if (shrunk != 0) {
        line(work, 0x74, top, 0x78, top, 0xae);
        const int32_t reach = shrunk - bar + 0x58;
        line(work, 0x73, bottom, 0x73, reach, 0xae);
        for (int32_t x = 0x74; x <= 0x78; ++x) line(work, x, bottom, x, reach, 0xce);
        line(work, 0x79, bottom, 0x79, reach, 0xed);
      }
    }
  }
  lPort* finished = lportValue;
  finished->copyTo(port->frame(), 0, height() * rowIndex, -1);
  freePort(finished);
  lportValue = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0071a370 ?drawArmorSlider@MechRepairBlock@@QAEXPAVlPort@@@Z
void MechRepairBlock::drawArmorSlider(lPort* port) { drawSlider(port, 0); }

// MCX.EXE 2.99.7.2601 @ 0x0071a840 ?drawInternalSlider@MechRepairBlock@@QAEXPAVlPort@@@Z
void MechRepairBlock::drawInternalSlider(lPort* port) { drawSlider(port, 1); }

// MCX.EXE 2.99.7.2601 @ 0x0071a860 ?drawEngineSlider@MechRepairBlock@@QAEXPAVlPort@@@Z
void MechRepairBlock::drawEngineSlider(lPort* port) { drawSlider(port, 2); }

// MCX.EXE 2.99.7.2601 @ 0x0071a390 ?drawSlider@MechRepairBlock@@QAEXPAVlPort@@J@Z
void MechRepairBlock::drawSlider(lPort* port, int32_t which) {
  int32_t current;
  int32_t base;
  int32_t y;
  switch (which) {
    case 0: current = field53c; base = field508; y = 0x37; break;
    case 1: current = field574; base = field540; y = 0x4c; break;
    case 2: current = field57c; base = field578; y = 0x61; break;
    default: return;  // FIX (A): docs/fixes.md (MechRepairBlock)
  }
  int32_t rowIndex = 0;
  int32_t standalone = 0;
  if (port == nullptr) {
    labScreen()->pane->getDisplayPort(port);
    rowIndex = row;
  } else {
    standalone = 1;
  }
  lPort* work = newPort();
  lportValue = work;
  work->init(width(), height(), -1);
  VFX_pane_wipe(work->frame(), 0xff);
  lPort* art = newPort();
  char path[0x118];
  std::snprintf(path, sizeof path, "%slogart\\lsrupm%d.tga", artPath, which + 0xb);
  art->init(path);
  if (standalone != 0) art->copyTo(work->frame(), 0xf8 + upgrades::widescreen::panelExtra(), y, -1);
  else copyStretched(art, work, 0xea, y, 62);
  freePort(art);
  const int32_t off = standalone != 0 ? 0xe + upgrades::widescreen::panelExtra() : 0;
  const auto sx = [&](int32_t logical) { return standalone != 0 ? logical : sliderX(logical); };  // "+ off" below shows it
  if (base > 0xec) {
    int32_t left = off + 0xec;
    int32_t reach = sx(current) + off;
    if (left < reach - 1) {
      line(work, left, y + 1, reach - 1, y + 1, 0xe3);
      for (int32_t k = 2; k <= 6; ++k) line(work, left, y + k, reach - 1, y + k, 0xe4);
      line(work, left, y + 7, reach - 1, y + 7, 0xe5);
      --left;
      line(work, left, y + 2, left, y + 6, 0xe3);
    }
    if (base > current) {
      int32_t start = reach;
      const int32_t end = off + sx(base) - 1;
      if (start < 0xec) start = 0xec;
      line(work, start, y + 1, end, y + 1, 0xec);
      for (int32_t k = 2; k <= 6; ++k) line(work, start, y + k, end, y + k, 0xc);
      line(work, start, y + 7, end, y + 7, 0x87);
      --start;
      line(work, start, y + 2, start, y + 6, 0xec);
    }
  }
  VFX_pane_copy(spare->frame(), 0, 0, work->frame(), off + sx(base), y, -1);
  lPort* finished = lportValue;
  finished->copyTo(port->frame(), 0, height() * rowIndex, -1);
  freePort(finished);
  lportValue = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0071a8b0 ?drawInventory@MechRepairBlock@@QAEXPAVlPort@@@Z
void MechRepairBlock::drawInventory(lPort* port) {
  int32_t rowIndex = 0;
  if (port == nullptr) {
    labScreen()->pane->getDisplayPort(port);
    rowIndex = row;
  }
  if (mech->assigned != 0) {
    lPort* view = newPort();
    auto* scroll = static_cast<ScrollPane*>(child(0));
    view->init(scroll->width(), 0x58, -1);  // UPGRADE (widescreen): docs/widescreen-screens.md
    VFX_pane_copy(scroll->fullPort->frame(), 0, crt_ftol(double(scroll->scrollPos) * double(scroll->scale)), view->frame(), 0, 0,
                  -1);
    VFX_pane_copy(view->frame(), 0, 0, port->frame(), 0x135 + barExtra(), height() * rowIndex + 0x11, -1);
    VFX_pane_copy(scroll->barPort->frame(), 0, 0, port->frame(), scroll->width() + 0x128 + barExtra(), height() * rowIndex + 0x11, -1);
    freePort(view);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00715d80 ?RefitItemCallback@@YAXXZ
void RefitItemCallback() {
  LogMech* m = globalMechPurchaseBlock->mech;
  LogInventoryItem* item = m->inventory->head;
  while (item != nullptr) {
    const int32_t form = MasterComponentList[item->masterId].form;
    LogInventoryStat* stat = nullptr;
    if (form == 2 || form == 7 || form == 8 || form == 9 || form == 0x10 || form == 0x11) stat = item->stats;
    bool finished = false;
    while (stat != nullptr) {
      if (stat->hit == 0) {
        stat = stat->next;
        continue;
      }
      const uint8_t id = item->masterId;
      const uint8_t statId = stat->id;
      const int32_t count = item->count;
      if (count == 1) item = item->next;
      const MasterComponent& entry = MasterComponentList[id];
      float tons = entry.tonnage;
      if (entry.form == 8 || entry.form == 9) {
        const uint8_t partner = reinterpret_cast<const uint8_t*>(&entry)[0x65];
        tons = float(double(MasterComponentList[partner].tonnage) + double(tons));
        m->inventory->removeItem(partner, -1);
      }
      m->weight = float(double(m->weight) - double(tons));
      m->weaponTonnage = float(double(m->weaponTonnage) - double(tons));
      m->inventory->removeItem(id, statId);
      if (item == nullptr) {
        finished = true;
        break;
      }
      stat = item->stats;
    }
    if (finished) break;
    item = item->next;
  }
  globalMechPurchaseBlock->drawBackground(globalMechPurchaseBlock->row, nullptr);
  logFields.purchaseScreen->createCompInvBlock();
  labScreen()->setUpCompInv(0, -1);
  globalMechPurchaseBlock = nullptr;
}

namespace {
uint8_t& partRef(LogMech* m, int32_t offset) { return m->part[offset - 0xc8]; }

void freeWeaponList(int32_t*& list, int32_t& count) {
  if (list != nullptr) {
    logisticsHeap->free(list);
    count = 0;
    list = nullptr;
  }
}

// fild; fidiv; fstp dword (the ratio of two bytes).
float ratio(const LogMech* m, int32_t maxOffset, double adjust) {
  const double whole = double(m->part[maxOffset + 1 - 0xc8]) / double(m->part[maxOffset - 0xc8]);
  float result = float(whole);
  if (adjust != 0.0 && whole < 1.0) result = float(double(result) - double(result) * adjust);
  return result;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00716180 ?destroy@MechRepairBlock@@UAEXXZ
void MechRepairBlock::destroy() {
  if (pane != nullptr) delete pane;
  pane = nullptr;
  if (spare != nullptr) {
    freePort(spare);
    spare = nullptr;
  }
  freeWeaponList(smallWeapons, smallCount);
  freeWeaponList(mediumWeapons, mediumCount);
  freeWeaponList(longWeapons, longCount);
  freeWeaponList(otherItems, otherCount);
  freeWeaponList(hitFlags, hitCount);
  lObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x007162a0 ?undeployMech@MechRepairBlock@@QAEXXZ
void MechRepairBlock::undeployMech() {
  LogMech* m = mech;
  if (m->deployed == 0) return;
  for (int32_t r = 0; r < 3; ++r) {
    for (int32_t c = 0; c < 4; ++c) {
      int32_t& slot = logFields.deployedMech[c + r * 4][0];
      if (slot < 0 || slot != row) continue;
      if (events.MPlayer != nullptr && briefingHooks.sendRemoveForce != nullptr) briefingHooks.sendRemoveForce(r, c);
      auto* object = static_cast<aObject*>(m->field24c);
      object->parent->removeChild(object);
      object->ShowGUIWindow(0);
      slot = -1;
      r = c = 5;
    }
  }
  m->deployed = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0071a880 ?draw@MechRepairBlock@@UAEXXZ
void MechRepairBlock::draw() {
  if (labScreen()->selectedMech == mech) drawInventory(nullptr);
}

// MCX.EXE 2.99.7.2601 @ 0x0071ad30 ?setBar@MechRepairBlock@@QAEXPAVlPort@@@Z
void MechRepairBlock::setBar(lPort* port) {
  const float status = mech->calcStatus();
  int32_t offsetRow = 0;
  if (port == nullptr) {
    labScreen()->pane->getDisplayPort(port);
    offsetRow = row;
  }
  const bool briefing = logFields.currentScreen == logFields.briefingScreen;
  lPort* bar = newPort();
  bar->init(width(), height(), -1);
  VFX_pane_wipe(bar->frame(), 0xff);
  uint8_t color = 0xb;
  if (x87Below(status, 0.5)) color = x87BelowOrEqual(status, 0.2) ? 0xef : 0xf2;
  const int32_t start = briefing ? 0x8e : 0x88;
  const int32_t stop = briefing ? 0xd8 : 0xd2;
  for (int32_t y = 2; y <= 5; ++y) line(bar, start, y, stop, y, 0x13);
  mech->condition = status;
  if (!x87Equal(status, 0.0)) {
    const int32_t end = crt_ftol(double(status) * 74.0 + (briefing ? 142.0 : 136.0));
    for (int32_t y = 2; y <= 5; ++y) line(bar, start, y, end, y, color);
  }
  bar->copyTo(port->frame(), 0, height() * offsetRow, -1);
  freePort(bar);
}

// MCX.EXE 2.99.7.2601 @ 0x0071b0a0 ?setEngineSlider@MechRepairBlock@@QAEXJ@Z
void MechRepairBlock::setEngineSlider(int32_t value) {
  if (value >= 0) return;
  LogInventoryItem* item = mech->inventory->getItemInfo(0);
  // FIX (A): docs/fixes.md (MechRepairBlock)
  while (item != nullptr && MasterComponentList[item->masterId].form != 4) item = item->next;
  if (item == nullptr) return;
  LogInventoryStat* stats = item->stats;
  if (stats->hit > 3) stats->hit = 3;
  switch (stats->hit) {
    case 0: field578 = 0x127; return;
    case 1: field578 = 0x113; return;
    case 2: field578 = 0xff; return;
    case 3: field578 = 0xeb; return;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0071b170 ?setInternalSlider@MechRepairBlock@@QAEXJ@Z
void MechRepairBlock::setInternalSlider(int32_t value) {
  if (value >= 0) return;
  uint32_t max = 0, cur = 0;
  for (int32_t at = 0x100; at < 0x110; at += 2) {
    max += partByte(mech, at);
    cur += partByte(mech, at + 1);
  }
  field540 = int32_t(0xeau - uint32_t(crt_ftol(double(cur) / double(max) * -61.0)));
}

// MCX.EXE 2.99.7.2601 @ 0x0071b1e0 ?setArmorSlider@MechRepairBlock@@QAEXJ@Z
void MechRepairBlock::setArmorSlider(int32_t value) {
  if (value >= 0) return;
  uint32_t max = 0, cur = 0;
  for (int32_t at = 0xc9; at < 0xdf; at += 2) {
    max += partByte(mech, at);
    cur += partByte(mech, at + 1);
  }
  field508 = int32_t(0xeau - uint32_t(crt_ftol(double(cur) / double(max) * -61.0)));
}

// MCX.EXE 2.99.7.2601 @ 0x0071b300 ?clearPilot@MechRepairBlock@@QAEXXZ
void MechRepairBlock::clearPilot() {
  lPort* art = newPort();
  lPort* port = nullptr;
  labScreen()->pane->getDisplayPort(port);
  char path[256];
  std::snprintf(path, sizeof path, "%slogart\\lsrupm10.tga", artPath);
  art->init(path);
  art->copyTo(port->frame(), 6, row * 0x70 + 0x21, -1);
  freePort(art);
}

// MCX.EXE 2.99.7.2601 @ 0x0071b3e0 ?setPilotStats@MechRepairBlock@@QAEXPAVlPort@@@Z
void MechRepairBlock::setPilotStats(lPort* port) {
  LogMech* m = mech;
  if (m->pilot < 0 && m->warrior == nullptr) return;
  int32_t offsetRow = row;
  if (port == nullptr) labScreen()->pane->getDisplayPort(port);
  else offsetRow = 0;
  LogWarrior* warrior = nullptr;
  if (m->field84 == 0) warrior = m->warrior;
  else logFields.warriorsB->getWarriorInfo(m->pilot, warrior);
  char path[256];
  if (warrior == nullptr) std::snprintf(path, sizeof path, "%slogart\\pilot%02d.tga", artPath, m->pilot);
  else std::snprintf(path, sizeof path, "%slogart\\%s", artPath, warrior->picture);
  lPort* art = newPort();
  art->init(0x19d, 0x70, -1);
  VFX_pane_wipe(art->frame(), 0xff);
  setBar(art);
  const int32_t blockHeight = heightValue;
  const int32_t top = blockHeight * offsetRow;
  art->copyTo(port->frame(), 0, top, -1);
  art->destroy();
  art->init(path);
  art->copyTo(port->frame(), 6, top + 0x26, -1);
  freePort(art);
  // FIX (A): docs/fixes.md (MechRepairBlock)
  if (warrior == nullptr) return;
  aFont::writeString(guiFonts.yellowDropFont, port->frame(), 0x2d, offsetRow * 0x70 + 0x2a, reinterpret_cast<uint8_t*>(warrior->callsign), -1);
  switch (warrior->rank) {
    case 0: cLoadString(thisInstance, 0x70, path, 0xfe); break;
    case 1: cLoadString(thisInstance, 0x71, path, 0xfe); break;
    case 2: cLoadString(thisInstance, 0x72, path, 0xfe); break;
    case 3: cLoadString(thisInstance, 0x73, path, 0xfe); break;
    default: break;
  }
  aFont::writeString(guiFonts.yellowDropFont, port->frame(), 0x2d, offsetRow * 0x70 + 0x3c, reinterpret_cast<uint8_t*>(path), -1);
  Logistics log;
  log.drawPilotSkillBar(warrior, 3, 0x2e, 0x4a, offsetRow, 0x36, blockHeight, port);
  log.drawPilotSkillBar(warrior, 0, 0x2e, 0x53, offsetRow, 0x36, blockHeight, port);
  log.drawPilotSkillBar(warrior, 1, 0x2e, 0x5c, offsetRow, 0x36, blockHeight, port);
  log.drawPilotSkillBar(warrior, 2, 0x2e, 0x65, offsetRow, 0x36, blockHeight, port);
}

// MCX.EXE 2.99.7.2601 @ 0x0071b940 ?setPilotHealth@MechRepairBlock@@QAEXPAVlPort@@@Z
void MechRepairBlock::setPilotHealth(lPort* port) {
  LogMech* m = mech;
  if (m->pilot < 0 && m->warrior == nullptr) return;
  LogWarrior* warrior = nullptr;
  if (m->field84 == 0) warrior = m->warrior;
  else logFields.warriorsB->getWarriorInfo(m->pilot, warrior);
  if (warrior == nullptr) return;
  int32_t offsetRow = row;
  int32_t x = 0xc;
  if (port == nullptr) labScreen()->pane->getDisplayPort(port);
  else offsetRow = 0;
  for (int32_t n = crt_ftol(double(warrior->health)); n > 0; --n) {
    const int32_t top = offsetRow * 0x70 + 0x22, bottom = offsetRow * 0x70 + 0x23;
    AG_pixel_write(port->frame(), x, top, 0xcf);
    AG_pixel_write(port->frame(), x + 1, top, 0xcf);
    AG_pixel_write(port->frame(), x + 1, bottom, 0xee);
    AG_pixel_write(port->frame(), x, bottom, 0xcf);
    x += 3;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0071baa0 ?setMechStats@MechRepairBlock@@QAEXPAVlPort@@@Z
void MechRepairBlock::setMechStats(lPort*) {}

// MCX.EXE 2.99.7.2601 @ 0x0071bab0 ?setWeaponLists@MechRepairBlock@@QAEXXZ
void MechRepairBlock::setWeaponLists() {
  freeWeaponList(smallWeapons, smallCount);
  freeWeaponList(mediumWeapons, mediumCount);
  freeWeaponList(longWeapons, longCount);
  freeWeaponList(otherItems, otherCount);
  freeWeaponList(hitFlags, hitCount);
  LogInventoryItem* first = mech->inventory->head;
  for (LogInventoryItem* item = first; item != nullptr; item = item->next) {
    const MasterComponent& entry = MasterComponentList[item->masterId];
    if (entry.form == 7 || entry.form == 8 || entry.form == 9) {
      if (x87Below(entry.weapon.range[3], 76.0f)) smallCount += item->count;
      else if (x87Below(entry.weapon.range[3], 151.0f)) mediumCount += item->count;
      else longCount += item->count;
    } else if (entry.form == 2 || entry.form == 0x10 || entry.form == 0x11) {
      otherCount += item->count;
    }
  }
  if (smallCount != 0) smallWeapons = static_cast<int32_t*>(logisticsHeap->malloc(uint32_t(smallCount) * 4));
  if (mediumCount != 0) mediumWeapons = static_cast<int32_t*>(logisticsHeap->malloc(uint32_t(mediumCount) << 2));
  if (longCount != 0) longWeapons = static_cast<int32_t*>(logisticsHeap->malloc(uint32_t(longCount) * 4));
  if (otherCount != 0) otherItems = static_cast<int32_t*>(logisticsHeap->malloc(uint32_t(otherCount) * 4));
  hitCount = longCount + mediumCount + smallCount + otherCount;
  if (hitCount != 0) hitFlags = static_cast<int32_t*>(logisticsHeap->malloc(uint32_t(hitCount) * 4));
  int32_t small = 0, medium = 0, large = 0, other = 0, ordinal = 0;
  for (LogInventoryItem* item = first; item != nullptr; item = item->next) {
    const MasterComponent& entry = MasterComponentList[item->masterId];
    LogInventoryStat* stat = item->stats;
    if (entry.form == 7 || entry.form == 8 || entry.form == 9) {
      if (!x87Below(entry.weapon.range[3], 76.0f)) {
        if (!x87Below(entry.weapon.range[3], 151.0f)) {
          for (int32_t n = 0; n < item->count; ++n) {
            longWeapons[large] = ordinal;
            hitFlags[smallCount + mediumCount + large] = stat->hit;
            ++large;
            stat = stat->next;
          }
        } else {
          for (int32_t n = 0; n < item->count; ++n) {
            mediumWeapons[medium] = ordinal;
            hitFlags[smallCount + medium] = stat->hit;
            ++medium;
            stat = stat->next;
          }
        }
      } else if (item->count > 0) {
        int32_t* flag = hitFlags + small;
        int32_t left = item->count;
        int32_t* slot = smallWeapons + small;
        for (int32_t n = left; n != 0; --n) *slot++ = ordinal;
        small += left;
        do {
          const uint8_t hit = stat->hit;
          stat = stat->next;
          *flag++ = hit;
          --left;
        } while (left != 0);
      }
    } else if ((entry.form == 2 || entry.form == 0x10 || entry.form == 0x11) && item->count > 0) {
      for (int32_t n = 0; n < item->count; ++n) {
        otherItems[other] = ordinal;
        hitFlags[longCount + smallCount + mediumCount + other] = stat->hit;
        ++other;
        stat = stat->next;
      }
    }
    ++ordinal;
  }
  sortWeaponList(smallWeapons, smallCount);
  sortWeaponList(mediumWeapons, mediumCount);
  sortWeaponList(longWeapons, longCount);
}

// MCX.EXE 2.99.7.2601 @ 0x0071bf50 ?sortWeaponList@MechRepairBlock@@QAEXPAJJ@Z
void MechRepairBlock::sortWeaponList(int32_t* list, int32_t count) {
  int32_t base = 0;
  if (list == mediumWeapons) base = smallCount;
  else if (list == longWeapons) base = mediumCount + smallCount;
  if (count == 1 || count - 1 < 0) return;
  for (int32_t i = 1; i <= count - 1; ++i, ++list, ++base) {
    InventoryList* inventory = mech->inventory;
    int32_t* other = list;
    int32_t at = base;
    for (int32_t left = count - i; left != 0; --left) {
      ++at;
      ++other;
      const int32_t first = *list;
      const float damage = MasterComponentList[inventory->getMasterIDFromIndex(first)].weapon.damage;
      const int32_t second = *other;
      if (x87Below(MasterComponentList[inventory->getMasterIDFromIndex(second)].weapon.damage, damage)) {
        *list = second;
        *other = first;
        std::swap(hitFlags[base], hitFlags[at]);
      }
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0071c090 ?getInvItem@MechRepairBlock@@QAEPAU_LogInventoryItem@@PAJJPAE@Z
LogInventoryItem* MechRepairBlock::getInvItem(int32_t* list, int32_t index, uint8_t* order) {
  int32_t at = index - 1;
  if (at >= 0) {
    int32_t* look = list + at;
    do {
      if (*look != list[index]) break;
      --at;
      --look;
    } while (at >= 0);
  }
  int32_t skip = index - at - 1;
  LogInventoryItem* item = mech->inventory->getItemInfo(list[index]);
  LogInventoryStat* stat = item->stats;
  if (skip > 0) {
    do {
      stat = stat->next;
      --skip;
    } while (skip != 0);
  }
  *order = uint8_t(stat->field14);
  return item;
}

// MCX.EXE 2.99.7.2601 @ 0x0071c0f0 ?repairArmor@MechRepairBlock@@QAEXJ@Z
void MechRepairBlock::repairArmor(int32_t points) {
  LogMech* m = mech;
  if (points < 0) {
    for (int32_t at = 0xc9; at < 0xdf; at += 2) partRef(m, at + 1) = partRef(m, at);
    return;
  }
  int32_t missing = int32_t(partByte(m, 0xc9)) - int32_t(partByte(m, 0xca));
  if (missing != 0) {
    const int8_t step = int8_t(points < missing ? points : missing);
    partRef(m, 0xca) = uint8_t(partRef(m, 0xca) + step);
    points -= missing;
  }
  if (points <= 0) return;
  float ratios[11];
  ratios[2] = ratio(m, 0xcd, 0.0);
  ratios[3] = ratio(m, 0xcf, 0.0);
  ratios[4] = ratio(m, 0xd1, 0.0);
  ratios[5] = ratio(m, 0xd3, 0.0);
  ratios[6] = ratio(m, 0xd5, 0.0);
  ratios[7] = ratio(m, 0xd7, 0.0);
  ratios[1] = ratio(m, 0xcb, 0.2);
  ratios[8] = ratio(m, 0xd9, 0.4);
  ratios[9] = ratio(m, 0xdb, 0.3);
  ratios[10] = ratio(m, 0xdd, 0.3);
  int32_t pick = 1;
  do {
    for (int32_t k = 1; k <= 10; ++k) {
      if (x87Below(ratios[k], ratios[pick])) pick = k;
    }
    uint8_t& current = partRef(m, 0xca + pick * 2);
    current = uint8_t(current + 1);
    const uint8_t maximum = partRef(m, 0xc9 + pick * 2);
    if (current < maximum) {
      const double whole = double(current) / double(maximum);
      ratios[pick] = float(whole);
      switch (pick) {
        case 1: ratios[pick] = float(whole - whole * 0.2); break;
        case 8: ratios[pick] = float(whole - whole * 0.4); break;
        case 9:
        case 10: ratios[pick] = float(whole - whole * 0.3); break;
        default: break;
      }
    } else {
      ratios[pick] = 1.0f;
    }
    --points;
  } while (points != 0);
}

// MCX.EXE 2.99.7.2601 @ 0x0071c510 ?repairInternal@MechRepairBlock@@QAEXJ@Z
void MechRepairBlock::repairInternal(int32_t points) {
  LogMech* m = mech;
  if (points < 0) {
    for (int32_t at = 0x100; at < 0x110; at += 2) partRef(m, at + 1) = partRef(m, at);
    return;
  }
  float ratios[8];
  ratios[4] = ratio(m, 0x108, 0.0);
  ratios[5] = ratio(m, 0x10a, 0.0);
  ratios[0] = ratio(m, 0x100, 0.3);
  ratios[1] = ratio(m, 0x102, 0.5);
  ratios[2] = ratio(m, 0x104, 0.2);
  ratios[3] = ratio(m, 0x106, 0.2);
  ratios[6] = ratio(m, 0x10c, 0.4);
  ratios[7] = ratio(m, 0x10e, 0.4);
  int32_t pick = 1;
  if (points <= 0) return;
  do {
    for (int32_t k = 0; k <= 7; ++k) {
      if (x87Below(ratios[k], ratios[pick])) pick = k;
    }
    uint8_t& current = partRef(m, 0x101 + pick * 2);
    current = uint8_t(current + 1);
    const uint8_t maximum = partRef(m, 0x100 + pick * 2);
    if (current < maximum) {
      const double whole = double(current) / double(maximum);
      ratios[pick] = float(whole);
      switch (pick) {
        case 0: ratios[pick] = float(whole - whole * 0.3); break;
        case 1: ratios[pick] = float(whole - whole * 0.5); break;
        case 2:
        case 3: ratios[pick] = float(whole - whole * 0.2); break;
        case 6:
        case 7: ratios[pick] = float(whole - whole * 0.4); break;
        default: break;
      }
    } else {
      ratios[pick] = 1.0f;
    }
    --points;
  } while (points != 0);
}

// MCX.EXE 2.99.7.2601 @ 0x0071c8b0 ?setInventory@MechRepairBlock@@QAEXPAVScrollPane@@@Z
void MechRepairBlock::setInventory(ScrollPane* scroll) {
  if (events.MPlayer != nullptr) {
    LogMech* m = mech;
    const int32_t index = logFields.mechsB->getMechIndex(m);
    if (index < 0 && m->briefingBox != logFields.briefingScreen->shownBox) return;
  }
  int32_t barX;
  const bool card = scroll == nullptr;
  if (scroll == nullptr) {
    scroll = pane;
    barX = 0x15e + barExtra();  // UPGRADE (widescreen): docs/widescreen-screens.md
  } else {
    barX = 0x169 + upgrades::widescreen::panelExtra();
  }
  const int32_t barLen = 0x35 + (card ? barExtra() : 0);  // UPGRADE (widescreen): docs/widescreen-screens.md
  lPort* list = newPort();
  int32_t lines = 0;
  for (LogInventoryItem* item = mech->inventory->head; item != nullptr; item = item->next) {
    const int32_t form = MasterComponentList[item->masterId].form;
    if (form == 7 || form == 8 || form == 9 || form == 2 || form == 0x10 || form == 0x11) lines += item->count;
  }
  const int32_t rowHeight = guiFonts.greenFont->height() + 2;
  int32_t listHeight = rowHeight * (lines + 4) + 4;
  if (listHeight < scroll->height()) listHeight = scroll->height();
  list->init(scroll->width() - 0xd, listHeight, -1);
  VFX_pane_wipe(list->frame(), 0x10);
  setWeaponLists();
  char text[256];
  auto band = [&](int32_t top, uint8_t color, bool closed, uint32_t title, int32_t titleX, int32_t titleY) {
    int32_t y = top;
    if (rowHeight > 0) {
      do {
        VFX_line_draw(list->frame(), 0, y, list->width() - 2, y, 0, color);
        ++y;
      } while (y < top + rowHeight);
    }
    if (closed) VFX_line_draw(list->frame(), 0, y, list->width() - 2, y, 0, 0x10);
    cLoadString(thisInstance, title, text, 0xfe);
    aFont::writeString(guiFonts.whiteFont, list->frame(), titleX, titleY, reinterpret_cast<uint8_t*>(text), -1);
  };
  band(0, 0xe, true, 0x55, 1, 2);
  const int32_t afterSmall = smallCount + 1;
  band(rowHeight * afterSmall + 1, 0xe5, true, 0x50, 1, rowHeight * afterSmall + 3);
  const int32_t afterMedium = mediumCount + smallCount;
  band(rowHeight * (afterMedium + 2) + 2, 0xee, true, 0x6d, 1, rowHeight * (afterMedium + 2) + 4);
  const int32_t afterLong = longCount + mediumCount + smallCount;
  band(rowHeight * (afterLong + 3) + 3, 0x14, false, 0x6f, 1, rowHeight * (afterLong + 3) + 5);
  int32_t at = 1;
  InventoryList* inventory = mech->inventory;
  auto weaponLine = [&](const int32_t* items, const int32_t* flags, int32_t count, int32_t mark, int32_t gap) {
    for (int32_t k = 0; k < count; ++k) {
      const int32_t id = inventory->getMasterIDFromIndex(items[k]);
      // FIX (A): docs/fixes.md (MechRepairBlock)
      char name[0x50];
      std::snprintf(name, sizeof name, "%c %s", (MasterComponentList[id].techBase != 1 ? 0x5e : 0) + mark, MasterComponentList[id].name);
      aFont* font = flags[k] == 0 ? guiFonts.blueFont : guiFonts.greyFont;
      const int32_t y = (flags[k] == 0 ? guiFonts.greenFont->height() : guiFonts.greyFont->height()) + 2;
      ++at;
      aFont::writeString(font, list->frame(), 2, y * (at - 1) + gap, reinterpret_cast<uint8_t*>(name), -1);
    }
  };
  if (smallCount > 0) weaponLine(smallWeapons, hitFlags, smallCount, 0x1d, 2);
  ++at;
  if (mediumCount > 0) weaponLine(mediumWeapons, hitFlags + smallCount, mediumCount, 0x1e, 3);
  ++at;
  if (longCount > 0) weaponLine(longWeapons, hitFlags + afterMedium, longCount, 0x1f, 4);
  if (otherCount > 0) {
    const int32_t* flags = hitFlags + afterLong;
    for (int32_t k = 0; k < otherCount; ++k) {
      ++at;
      const int32_t id = inventory->getMasterIDFromIndex(otherItems[k]);
      aFont* font = flags[k] == 0 ? guiFonts.blueFont : guiFonts.greyFont;
      aFont::writeString(font, list->frame(), 2, (guiFonts.greenFont->height() + 2) * at + 5,
                         reinterpret_cast<uint8_t*>(MasterComponentList[id].name), -1);
    }
  }
  scroll->setDisplayPort(list, -1, 0);
  lPort* view = newPort();
  lportValue = view;
  view->init(width(), height(), -1);
  VFX_pane_wipe(view->frame(), 0xff);
  // 0x0071d243: * 53.0; UPGRADE (widescreen): docs/widescreen-screens.md
  const int32_t bar = crt_ftol(double(mech->weaponTonnage) / double(mech->freeTonnage) * double(barLen));
  line(view, barX + 1, 9, barX + barLen, 9, 0xed);
  line(view, barX, 10, barX + barLen, 10, 0xce);
  line(view, barX, 11, barX + barLen, 11, 0xce);
  line(view, barX + 1, 12, barX + barLen, 12, 0xae);
  line(view, barX + barLen + 1, 10, barX + barLen + 1, 11, 0xae);
  if (bar != 0) {
    const int32_t end = bar + barX;
    line(view, barX + 1, 9, end, 9, 0xe3);
    line(view, barX, 10, barX, 11, 0xe3);
    line(view, barX + 1, 12, end, 12, 0xe5);
    line(view, end + 1, 10, end + 1, 11, 0xe5);
    line(view, barX + 1, 10, end, 10, 0xe4);
    line(view, barX + 1, 11, end, 11, 0xe4);
    line(view, end + 2, 10, end + 2, 11, 0x10);
    VFX_pixel_write(view->frame(), end + 1, 9, 0x10);
    VFX_pixel_write(view->frame(), end + 1, 12, 0x10);
  }
  lPort* target;
  int32_t destX, destY;
  if (card) {
    labScreen()->pane->getDisplayPort(target);
    destX = 0;
    destY = height() * row;
  } else {
    target = logFields.briefingScreen->lport();
    destX = 0xd7;
    destY = 0x187;
  }
  lportValue->copyTo(target->frame(), destX, destY, -1);
  freePort(lportValue);
  lportValue = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0071ed40 ?getItemFromScrollPane@MechRepairBlock@@QAEPAU_LogInventoryItem@@PAVScrollPane@@JPAE@Z
LogInventoryItem* MechRepairBlock::getItemFromScrollPane(ScrollPane*, int32_t lineNumber, uint8_t* order) {
  if (smallCount < lineNumber) {
    if (mediumCount + 1 + smallCount < lineNumber) {
      if (longCount + mediumCount + 2 + smallCount < lineNumber) {
        if (lineNumber <= otherCount + longCount + mediumCount + 3 + smallCount) {
          const int32_t k = lineNumber - 3 - longCount - mediumCount - smallCount;
          if (k != 0) return getInvItem(otherItems, k - 1, order);
        }
      } else {
        const int32_t k = lineNumber - 2 - mediumCount - smallCount;
        if (k != 0) return getInvItem(longWeapons, k - 1, order);
      }
    } else {
      const int32_t k = lineNumber - 1 - smallCount;
      if (k != 0) return getInvItem(mediumWeapons, k - 1, order);
    }
  } else if (lineNumber != 0) {
    return getInvItem(smallWeapons, lineNumber - 1, order);
  }
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0071ee40 ?setUpItemDragIcon@MechRepairBlock@@QAEXPAU_LogInventoryItem@@EPAVaEvent@@PAJ3@Z
void MechRepairBlock::setUpItemDragIcon(LogInventoryItem* item, uint8_t order, aEvent* event, int32_t* index, int32_t* count) {
  const int32_t x = event->x;
  const int32_t y = event->y;
  const uint8_t masterId = item->masterId;
  logFields.dragIcon = new DragIcon;
  LogInventoryStat* stat = item->stats;
  while (stat->field14 != order) stat = stat->next;
  labScreen()->drawBlankInvInfoBlock(2);
  char path[256];
  std::snprintf(path, sizeof path, "%slogart\\lscicc%02d.tga", artPath, item->field30);
  lPort* art = newPort();
  art->init(path);
  logFields.dragIcon->lObject::init(x - 0x10, y - 0x10, 0x20, 0x20, nullptr, nullptr);
  art->copyTo(logFields.dragIcon->lport()->frame(), 1, 1, -1);
  freePort(art);
  line(logFields.dragIcon->lport(), 0, 0, 0x1f, 0, 0xea);
  line(logFields.dragIcon->lport(), 0x1f, 0, 0x1f, 0x1f, 0xea);
  line(logFields.dragIcon->lport(), 0x1f, 0x1f, 0, 0x1f, 0xea);
  line(logFields.dragIcon->lport(), 0, 0x1f, 0, 0, 0xea);
  art = newPort();
  art->init(path);
  const MasterComponent& entry = MasterComponentList[masterId];
  const bool pair = entry.form == 8 || entry.form == 9;
  float tons = entry.tonnage;
  if (pair) {
    const uint8_t partner = entry.weapon.ammoMasterId;
    tons = float(double(MasterComponentList[partner].tonnage) + double(tons));
    mech->inventory->removeItem(partner, -1);
  }
  LogMech* m = mech;
  InventoryList* inventory = m->inventory;
  *index = inventory->getIndexFromMasterID(masterId);
  LogInventoryItem* info = inventory->getItemInfo(*index);
  LogInventoryStat* found = info->stats;
  m->weight = float(double(m->weight) - double(tons));
  m->weaponTonnage = float(double(m->weaponTonnage) - double(tons));
  while (found->field14 != order) {
    found = found->next;
    if (found == nullptr) return;
  }
  *count = found->hit;
  if (found->hit != 0) {
    Logistics log;
    log.darken(0, logisticFadeTable, logFields.dragIcon->lport());
  }
  if (item->inventory == nullptr) {
    item->inventory = new CompInventoryBlock;
    item->inventory->init(item);
    inventory->loadDescription(0, item);
  }
  VFX_pane_copy(art->frame(), 0, 0, logFields.labScreen->lport()->frame(), 9, 0x191, -1);
  CompInventoryBlock* block = item->inventory;
  aFont::writeString(guiFonts.yellowDropFont, logFields.labScreen->lport()->frame(), 0x53, 0x1a5, reinterpret_cast<uint8_t*>(block->label), -1);
  aFont::writeString(guiFonts.yellowDropFont, logFields.labScreen->lport()->frame(), 0x53, 0x19c, reinterpret_cast<uint8_t*>(block->label + 0x24), -1);
  aFont::writeString(guiFonts.yellowDropFont, logFields.labScreen->lport()->frame(), 0x53, 0x193, reinterpret_cast<uint8_t*>(block->label + 0x18), -1);
  art->destroy();
  art->init(0xc5, 0x26, -1);
  VFX_pane_wipe(art->frame(), 0xff);
  if (item->description != nullptr) {
    uint8_t* description = reinterpret_cast<uint8_t*>(item->description);
    description[3] = '9';
    application->smuti.process(description, art, 0, 0);
    art->copyTo(logFields.labScreen->lport()->frame(), 8, 0x1b3, -1);
  }
  freePort(art);
  inventory->removeItem(masterId, found->id);
  labScreen()->setUpCompInv(0, 0);
  setInventory(nullptr);
  drawInventory(nullptr);
  mech->calcBR();
  drawBR(nullptr);
  setBar(nullptr);
  drawButtons(nullptr);
  logFields.labScreen->addChild(logFields.dragIcon);
  logFields.dragIcon->ShowGUIWindow(-1);
  logFields.dragIcon->setDepth(100);
}

// MCX.EXE 2.99.7.2601 @ 0x0071f3e0 ?DebugFunction1@MechRepairBlock@@QAEJXZ (never called; preserved)
int32_t MechRepairBlock::DebugFunction1() { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x0071d4d0 ?init@VehicleRepairBlock@@QAEXPAVLogVehicle@@@Z (VehicleRepairBlock::init)
void VehicleRepairBlock::init(LogVehicle* newVehicle) {
  vehicle = newVehicle;
  lPort* display = nullptr;
  labScreen()->pane->getDisplayPort(display);
  lObject::init(0, 0, 0x19a + upgrades::widescreen::panelExtra(), 0x70, nullptr, display);  // UPGRADE (widescreen): docs/widescreen-screens.md
}

// MCX.EXE 2.99.7.2601 @ 0x0071d520 ?destroy@VehicleRepairBlock@@UAEXXZ (VehicleRepairBlock::destroy)
void VehicleRepairBlock::destroy() { lObject::destroy(); }

// MCX.EXE 2.99.7.2601 @ 0x0071ddc0 ?drawDamageDiagram@VehicleRepairBlock@@QAEXPAVlPort@@@Z (VehicleRepairBlock::drawDamageDiagram)
void VehicleRepairBlock::drawDamageDiagram(lPort* port) {
  LogVehicle* v = vehicle;
  int32_t code[5];
  for (int32_t i = 0; i < 5; ++i) code[i] = damageCode(v->curArmor[i], v->maxArmor[i]);
  for (int32_t category = 0; category < 5; ++category) {
    VFX_shape_lookaside(logFields.lookasideInternal[(category + 4) % 5]);
    for (int32_t i = 0; i < 5; ++i) {
      if (code[i] == category)
        VFX_shape_translate_draw(port->frame(), static_cast<const uint8_t*>(logFields.shapes570[v->nameIndex]), i, 0, 0);
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0071df00 ?drawBackground@VehicleRepairBlock@@QAEXJPAVlPort@@@Z (VehicleRepairBlock::drawBackground)
void VehicleRepairBlock::drawBackground(int32_t atRow, lPort* port) {
  char text[0x100];
  std::snprintf(text, sizeof text, atRow < 0 ? "%slogart\\lsbbkv00.tga" : "%slogart\\lsrupv00.tga", artPath);
  lPort* art = newPort();
  lPort* work = newPort();
  lportValue = work;
  work->init(text);
  std::snprintf(text, sizeof text, "%slogart\\lscflv%02d.tga", artPath, vehicle->nameIndex);
  art->init(text);
  art->copyTo(work->frame(), 5, 4, -1);
  freePort(art);
  lPort* mask = newPort();
  std::snprintf(text, sizeof text, "%slogart\\vmask%02d.tga", artPath, vehicle->nameIndex);
  mask->init(text);
  drawDamageDiagram(mask);
  const int32_t atX = (atRow < 0 ? 0x124 : 0x11d) + upgrades::widescreen::panelExtra();  // UPGRADE (widescreen): docs/widescreen-screens.md
  mask->copyTo(work->frame(), atX, 8, -1);
  freePort(mask);
  setBar(work, atX);
  LogVehicle* v = vehicle;
  int32_t shown = 0;
  for (int32_t i = 0; i < v->inventory->count; ++i) {
    const int32_t form = MasterComponentList[v->inventory->getMasterIDFromIndex(i)].form;
    if (form == 2 || form == 0x10 || form == 0x11 || form == 7 || form == 8 || form == 9 || form == 6) {
      LogInventoryItem* item = v->inventory->getItemInfo(i);
      std::snprintf(text, sizeof text, "%d %s", item->count, item->name);
      const int32_t y = (guiFonts.greenFont->height() + 1) * shown + 0x16;
      aFont::writeString(guiFonts.greenFont, work->frame(), 0x8e, y, reinterpret_cast<uint8_t*>(text), -1);
      ++shown;
    }
  }
  char format[0x100];
  cLoadString(thisInstance, 0x53, format, 0xfe);
  const char* weight = static_cast<VehicleInventoryBlock*>(v->block)->weightText;
  crtTonFormat(text, sizeof text, format, double(v->curTonnage), weight);
  aFont::writeString(guiFonts.blueFont, work->frame(), 6, 0x11, reinterpret_cast<uint8_t*>(text), -1);
  std::snprintf(text, sizeof text, "%d m/s", int32_t(v->maxMoveSpeed));
  aFont::writeString(guiFonts.yellowDropFont, work->frame(), 6, 0x29, reinterpret_cast<uint8_t*>(text), -1);
  aFont::writeString(guiFonts.yellowDropFont, work->frame(), 6, 0x3b,
                     reinterpret_cast<uint8_t*>(static_cast<VehicleInventoryBlock*>(v->block)->weightText), -1);
  int32_t atY = 0;
  if (atRow >= 0) {
    if (labScreen()->selectedVehicle == v) {
      line(work, 1, 0, width(), 0, 0xf2);
      line(work, 1, 0, 1, height() - 3, 0xf2);
      line(work, 1, height() - 3, width(), height() - 3, 0xf2);
      line(work, width(), 0, width(), height() - 3, 0xf2);
    } else {
      Logistics log;
      log.darken(0, logisticFadeTable, work);
    }
    labScreen()->pane->getDisplayPort(port);
    atY = height() * atRow;
  }
  work->copyTo(port->frame(), 0, atY, -1);
  freePort(work);
  lportValue = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0071e410 ?setBar@VehicleRepairBlock@@QAEXPAVlPort@@J@Z (VehicleRepairBlock::setBar)
void VehicleRepairBlock::setBar(lPort* port, int32_t x) {
  LogVehicle* v = vehicle;
  double unhit = 0.0;
  double total = 0.0;
  for (LogInventoryItem* item = v->inventory->head; item != nullptr; item = item->next) {
    const MasterComponent& master = MasterComponentList[item->masterId];
    if ((master.form == 7 || master.form == 8 || master.form == 9) && item->stats != nullptr) {
      const int16_t shots = int16_t(crt_ftol(double(master.weapon.damage) * 10.0 / double(master.weapon.recycleTime)));
      const int16_t power = int16_t(crt_ftol(double(shots) * double(master.weapon.range[3]) * double(0.0416666679084301f)));
      for (LogInventoryStat* stat = item->stats; stat != nullptr; stat = stat->next) {
        if (stat->hit == 0) unhit += double(power);
        total += double(power);
      }
    }
  }
  double share = total != 0.0 ? unhit / total : 1.0;
  const auto fraction = [&](int32_t i) { return double(v->curArmor[i]) / double(v->maxArmor[i]) * 0.6 + 0.4; };
  double last = 1.0;
  if (double(v->maxArmor[4]) != 0.0) last = double(v->curArmor[4]) / double(v->maxArmor[4]) * 0.6 + 0.4;
  const double condition = last * fraction(3) * fraction(2) * fraction(1) * fraction(0) * share;
  uint8_t color = 0xb;  // the x87 compares: a NaN counts as below (0x0071e5e0, 0x0071e5f4)
  if (!(condition >= 0.5)) color = !(condition > 0.2) ? 0xef : 0xf2;
  const int32_t end = crt_ftol(condition * 74.0 + double(x));
  for (int32_t y = 2; y <= 5; ++y) VFX_line_draw(port->frame(), x, y, end, y, 0, color);
}

// MCX.EXE 2.99.7.2601 @ 0x0071d530 ?handleEvent@VehicleRepairBlock@@UAEXPAVaEvent@@@Z (VehicleRepairBlock::handleEvent)
void VehicleRepairBlock::handleEvent(aEvent* event) {
  RepairBlockDrag& drag = repairBlockDrag;
  if (logFields.currentScreen == logFields.purchaseScreen) return;
  if (parent != nullptr && drag.dragging == 0 && drag.selling == 0 && (event->type == 8 || event->type == 9)) {
    parent->handleEvent(event);
    return;
  }
  globalX();
  globalY();
  LogInvScreen* screen = labScreen();
  const auto dropIcon = [&]() {
    if (logFields.dragIcon != nullptr) delete logFields.dragIcon;
    logFields.dragIcon = nullptr;
  };
  // 0x0071dd20: a pilot dropped on the inventory pane goes back to the pilots
  const auto pilotBack = [&]() {
    Logistics log;
    log.reorderWarriors();
    screen->createPilotInvBlock();
    screen->setUpPilotInv(-1, -1);
    log.shiftPilots(-1, -1);  // DAT_007a0000 is -1
    drawBackground(row, nullptr);
    soundSystem->playPilotSpeech(drag.pilot->audio, 2);
    drag.pilot = nullptr;
  };
  const auto overInventory = [&]() {
    ScrollPane* list = screen->inventoryPane;
    return list->globalX() < event->x && event->x < list->globalX() - 0xd + list->width() && list->globalY() < event->y &&
           event->y < list->globalY() + list->height();
  };
  switch (event->type) {
    case 1:
      if (drag.selling != 0) return;
      [[fallthrough]];
    case 3: {
      if (drag.dragging != 0) return;
      if (screen->selectedVehicle != vehicle) {
        static_cast<RepairScreen*>(screen)->selectVehicle(vehicle);
        return;
      }
      if (globalX() <= event->x && event->x <= globalX() + width() && globalY() <= event->y &&
          event->y <= globalY() + height()) {
        logGenHooks.playSample(0x35);
        application->showCursor(0);
        application->grab(this);
        drag.grabbed = -1;
        if (event->type == 1) drag.dragging = -1;
        else drag.selling = 1;
        drag.y = event->y - 0xf;
        drag.x = event->x - 0xf;
        auto* icon = new DragIcon;
        logFields.dragIcon = icon;
        icon->lObject::init(drag.x, drag.y, 0x1e, 0x1e, nullptr, nullptr);
        VFX_pane_wipe(icon->lport()->frame(), 0x10);
        Logistics log;
        for (int32_t i = 0; i < 5; ++i) log.drawVehicleBodyLoc(vehicle, i, icon->lport(), 2, 0);
        lPort* ignored = nullptr;
        screen->pane->getDisplayPort(ignored);
        screen->addChild(icon);
        VFX_line_draw(icon->lport()->frame(), 0, 0, 0x1d, 0, 0, 0xea);
        VFX_line_draw(icon->lport()->frame(), 0, 1, 0, 0x1c, 0, 0xea);
        VFX_line_draw(icon->lport()->frame(), 0x1d, 1, 0x1d, 0x1c, 0, 0xea);
        VFX_line_draw(icon->lport()->frame(), 0, 0x1d, 0x1d, 0x1d, 0, 0xea);
        icon->ShowGUIWindow(-1);
        icon->setDepth(100);
        icon->moveTo(drag.x, drag.y, 0);
        return;
      }
      logGenHooks.playSample(0x33);
      return;
    }
    case 4:
      if (drag.selling != 0) return;
      [[fallthrough]];
    case 6: {
      if (drag.dragging != 0 && event->type == 6) return;
      drag.selling = 0;
      if (application->grabbedObject() == nullptr) return;
      application->showCursor(-1);
      logGenHooks.playSample(0x34);
      if (drag.grabbed != 0) {
        drag.grabbed = 0;
        application->release();
        drag.dragging = 0;
        dropIcon();
        if (event->type != 6) {
          ScrollPane* list = screen->inventoryPane;
          if (event->x <= list->globalX()) return;
          if (list->globalX() - 0xd + list->width() <= event->x) return;
          if (event->y <= list->globalY()) return;
          if (list->globalY() + list->height() <= event->y) return;
        }
        Logistics log;
        for (int32_t slot = 0; slot < 12; ++slot) {
          int32_t& placed = logFields.deployedMech[slot][1];
          if (placed >= 0) {
            if (placed == row - logFields.mechsB->getMechCount()) {
              Assert(vehicle != nullptr, 0, "Vehicle is NULL", nullptr);
              auto* brief = static_cast<lObject*>(vehicle->field0c8);
              Assert(brief != nullptr, 0, "vehicleBrief is NULL", nullptr);
              if (brief->parent != nullptr) brief->parent->removeChild(brief);
              brief->ShowGUIWindow(0);
              placed = -1;
            } else {
              placed = placed - 1;
            }
          }
        }
        LogVehicle* gone = vehicle;
        gone->deployed = 0;
        gone->assigned = 0;
        if (gone == screen->selectedVehicle) screen->selectedVehicle = nullptr;
        log.reorderVehicles();
        auto* block = static_cast<aObject*>(gone->repairBlock);
        if (block->parent != nullptr) block->parent->removeChild(block);
        static_cast<RepairScreen*>(screen)->removeVehicleFromList(gone);
        screen->createVhclInvBlock();
        screen->setUpVhclInv(-1, -1);
        return;
      }
      application->release();
      drag.dragging = 0;
      dropIcon();
      if (event->type == 6) {
        pilotBack();
      } else if (overInventory()) {
        pilotBack();
      } else if (drag.pilot != nullptr) {
        LogWarrior* pilot = drag.pilot;
        pilot->assigned = -1;
        static_cast<PilotInventoryBlock*>(pilot->block)->vehicle = vehicle;
        drawBackground(row, nullptr);
        return;
      }
      return;
    }
    case 7: {
      if (drag.dragging != 0) {
        drag.y = event->y - 0xf;
        drag.x = event->x - 0xf;
        logFields.dragIcon->moveTo(drag.x, drag.y, 0);
      }
      if (event->key == 0) {
        char text[0x100];
        cLoadString(thisInstance, 0x34, text, 0xfe);
        logFields.ticker->setString(text);
      }
      return;
    }
    default: return;
  }
}

MechRepairDrag mechRepairDrag;

namespace {
void deleteLPort(lPort* port) {
  if (port != nullptr) {
    port->destroy();
    delete port;
  }
}

void speakPilot(const char* audio, int32_t packet) {
  if (invBlockHooks.playPilotSpeech != nullptr)
    invBlockHooks.playPilotSpeech(audio, packet);
  else
    soundSystem->playPilotSpeech(audio, packet);
}

void dragIconFrame(lPort* icon) {
  VFX_line_draw(icon->frame(), 0, 0, 0x1f, 0, 0, 0xea);
  VFX_line_draw(icon->frame(), 0, 1, 0, 0x1e, 0, 0xea);
  VFX_line_draw(icon->frame(), 0x1f, 1, 0x1f, 0x1e, 0, 0xea);
  VFX_line_draw(icon->frame(), 0, 0x1f, 0x1f, 0x1f, 0, 0xea);
}


enum { kRefitText = 1, kRefitTwo, kRefitClear, kRefitOk, kRefitCancel, kRefitActivate, kReusableText, kReusableTwo, kReusableClear, kReusableOk, kReusableActivate };
void dialog(int32_t what, int32_t a = 0, const char* text = nullptr) {
  if (mechRepairHooks.dialog != nullptr) {
    mechRepairHooks.dialog(what, a, text);
    return;
  }
  auto* refit = static_cast<RefitDialog*>(logFields.dialog18b0);
  ReusableDialog* reusable = logFields.reusableDialog;
  switch (what) {
    case kRefitText: refit->setText(text); break;
    case kRefitTwo: refit->setTwoButton(a); break;
    case kRefitClear: refit->callbackRoutine = nullptr; break;
    case kRefitOk:
      refit->button1->setUpPicture("bh_okay.tga");
      refit->button1->setDownPicture("bg_okay.tga");
      refit->button1->callback()->setExec(RefitItemCallback);
      break;
    case kRefitCancel:
      refit->button2->setUpPicture("bh_cancl.tga");
      refit->button2->setDownPicture("bg_cancl.tga");
      break;
    case kRefitActivate: refit->activate(); break;
    case kReusableText: reusable->setText(text); break;
    case kReusableTwo: reusable->setTwoButton(a); break;
    case kReusableClear: reusable->callbackRoutine = nullptr; break;
    case kReusableOk:
      reusable->button1->setUpPicture("bh_okay.tga");
      reusable->button1->setDownPicture("bg_okay.tga");
      reusable->button1->disabled = 0;
      reusable->button1->draw();
      break;
    case kReusableActivate: reusable->activate(); break;
    default: break;
  }
}

LogInvScreen* lab() { return static_cast<LogInvScreen*>(logFields.labScreen); }
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00716350 ?handleEvent@MechRepairBlock@@UAEXPAVaEvent@@@Z
void MechRepairBlock::handleEvent(aEvent* event) {
  MechRepairDrag& d = mechRepairDrag;
  Logistics log;
  const int32_t ex = event->x;
  const int32_t ey = event->y;
  int32_t x = ex - globalX();
  int32_t y = ey - globalY();
  const int32_t bar = barExtra();  // UPGRADE (widescreen): docs/widescreen-screens.md
  if (logFields.currentScreen == logFields.purchaseScreen) return;
  bool hover = false;
  if (parent == nullptr) {
    hover = d.dragging == 0;
  } else if (d.dragging == 0) {
    if (d.pressed == 0 && (event->type == 8 || event->type == 9)) {
      parent->handleEvent(event);
      return;
    }
    hover = true;
  }
  char text[256];
  if (hover && event->key == 0) {
    auto inRect = [&](int32_t left, int32_t top, int32_t right, int32_t bottom) { return x >= left && x < right && y >= top && y < bottom; };
    uint32_t id = 0;
    if (inRect(1, 0x1c, 0x6a, 0x6c)) id = mech->pilot < 0 ? 0x35 : 0x36;
    else if (inRect(0x72, 5, 0x7a, 0x6a)) id = 0x37;
    else if (inRect(0x88, 2, 0xd2, 5)) id = 0x38;
    else if (inRect(0xea, 3, 299 + bar, 0x12)) id = 0x39;
    else if (inRect(0xea, 0x17, 299 + bar, 0x26)) id = 0x3a;
    else if (inRect(0xea, 0x37, 299 + bar, 0x3f)) id = 0x3b;
    else if (inRect(0xea, 0x4c, 299 + bar, 0x54)) id = 0x3c;
    else if (inRect(0xea, 0x61, 299 + bar, 0x69)) id = 0x3d;
    else if (inRect(0x134 + bar, 6, 0x195 + upgrades::widescreen::panelExtra(), 0xf)) id = 0x3e;
    else if (inRect(0x134 + bar, 0x11, 0x195 + upgrades::widescreen::panelExtra(), 0x69)) id = 0x3f;
    else if (inRect(0x81, 6, 0xe6, 0x6c)) id = 0x40;
    if (id != 0) cLoadString(thisInstance, id, text, 0xfe);
    logFields.ticker->setString(id != 0 ? text : nullptr);
  }
  LogWarrior* warrior = nullptr;
  logFields.warriorsB->getWarriorInfo(mech->pilot, warrior);
  const int32_t type = event->type;
  LogInventoryItem* item = nullptr;
  char name[0x54];
  auto itemUnder = [&](ScrollPane* list) {
    const int32_t line = ((ey - list->globalY()) + list->getScrollOffset()) / (guiFonts.greenFont->height() + 2);
    return getItemFromScrollPane(list, line, &d.order);
  };
  auto overPane = [&]() {
    ScrollPane* list = lab()->inventoryPane;
    return list->globalX() < ex && ex < list->globalX() + list->width() - 0xd && list->globalY() < ey && ey < list->globalY() + list->height();
  };

  switch (type) {
    case 1:
      if (d.pressed != 0) return;
      break;
    case 3:
      if (d.dragging != 0) return;
      if (DebugFunction1() != 0) return;
      d.pressed = 1;
      break;
    case 4:
      if (d.pressed != 0) return;
      [[fallthrough]];
    case 6: {
      if (d.dragging != 0 && type == 6) return;
      d.pressed = 0;
      if (d.refitDown != 0 && mech == lab()->selectedMech) {
        drawButtons(nullptr);
        d.refitDown = 0;
      }
      if (application->grabbedObject() == nullptr) return;
      application->showCursor(-1);
      application->release();
      d.dragging = 0;
      drawButtons(nullptr);
      if (logFields.dragIcon != nullptr) delete logFields.dragIcon;
      logFields.dragIcon = nullptr;
      if (d.itemDrag == 0) {
        if (d.sliderDrag != 0) {
          d.sliderDrag = 0;
          application->release();
          drawArmorSlider(nullptr);
          drawInternalSlider(nullptr);
          drawEngineSlider(nullptr);
          setBar(nullptr);
          drawButtons(nullptr);
          return;
        }
        if (d.mechDrag == 0) {
          application->release();
          d.dragging = 0;
          if (logFields.dragIcon != nullptr) delete logFields.dragIcon;
          logFields.dragIcon = nullptr;
          LogWarrior* held = nullptr;
          logFields.warriorsB->getWarriorInfo(mech->pilot, held);
          if (held != nullptr && (type == 6 || overPane())) {
            if (mech->deployed != 0) undeployMech();
            LogMech* from = mech;
            log.shiftPilots(from->pilot, -1);
            const int32_t at = row;
            held->assigned = 0;
            log.setPilot(at, -1);
            log.reorderWarriors();
            from->calcBR();
            from->calcPilotModifier();
            auto* block = static_cast<MechRepairBlock*>(from->repairBlock);
            block->drawBackground(block->row, nullptr);
            drawBackground(at, nullptr);
            lab()->createPilotInvBlock();
            lab()->setUpPilotInv(-1, -1);
            speakPilot(held->audio, 2);
            return;
          }
          logGenHooks.playSample(0x33);
          auto* block = static_cast<MechRepairBlock*>(mech->repairBlock);
          block->drawBackground(block->row, nullptr);
          return;
        }
        d.mechDrag = 0;
        if (type == 6 || overPane()) {
          if (mech->deployed != 0) undeployMech();
          if (logScreenHooks.selectMech != nullptr) logScreenHooks.selectMech(lab(), nullptr);
          logGenHooks.playSample(0x34);
          LogMech* from = mech;
          if (-1 < from->pilot) {
            LogWarrior* held = nullptr;
            logFields.warriorsB->getWarriorInfo(from->pilot, held);
            // FIX (A): docs/fixes.md (MechRepairBlock)
            if (held != nullptr) held->assigned = 0;
            log.shiftPilots(from->pilot, -1);
            log.setPilot(row, -1);
            log.reorderWarriors();
            lab()->createPilotInvBlock();
            lab()->setUpPilotInv(-1, -1);
          }
          auto* child = static_cast<aObject*>(from->field24c);
          if (child != nullptr && child->parent != nullptr) {
            child->parent->removeChild(child);
            child->ShowGUIWindow(0);
          }
          for (int32_t k = 0; k < 12; ++k) {
            int32_t& slot = logFields.deployedMech[k][0];
            if (-1 < slot) {
              if (slot == row) slot = -1;
              else if (row < slot) slot = slot - 1;
            }
          }
          from->deployed = 0;
          from->assigned = 0;
          if (from == lab()->selectedMech) lab()->selectedMech = nullptr;
          log.reorderMechs();
          auto* box = static_cast<MechRepairBlock*>(from->repairBlock);
          if (box != nullptr && box->parent != nullptr) box->parent->removeChild(box);
          if (mechRepairHooks.removeMechFromList != nullptr) mechRepairHooks.removeMechFromList(lab(), from);
          else static_cast<RepairScreen*>(lab())->removeMechFromList(from);
          static_cast<MechInventoryBlock*>(from->block)->deleteDiagram();
          lab()->createMechInvBlock();
          lab()->setUpMechInv(-1, -1);
          return;
        }
        logGenHooks.playSample(0x33);
        return;
      }
      d.itemDrag = 0;
      lab()->drawBlankInvInfoBlock(-1);
      if (type == 6 || overPane()) {
        if (mech->deployed != 0) undeployMech();
        logGenHooks.playSample(0x34);
        if (d.itemHit == 0) {
          InventoryList* inventory = logFields.inventory;
          item = inventory->getItemInfo(inventory->getIndexFromMasterID(d.masterId));
          if (item == nullptr) {
            LogInventoryStat* stat = inventory->createStat(d.masterId, 0, 0, 1, 0, 0, 0xff);
            inventory->addItem(d.masterId, stat, -1);
            item = inventory->getItemInfo(inventory->getIndexFromMasterID(d.masterId));
            auto* block = new CompInventoryBlock;
            item->inventory = block;
            block->init(item);
            item->inventory->listIndex = logFields.inventory->count - 1;
          }
          if (item->count != 0) {
            item->count = item->count + 1;
            item->inventory->drawBackground();
          } else {
            item->count = 1;
            lab()->createCompInvBlock();
            lab()->setUpCompInv(0, -1);
          }
        }
      } else {
        LogMech* selected = lab()->selectedMech;
        const int32_t form = MasterComponentList[d.masterId].form;
        const bool pair = form == 8 || form == 9;
        logGenHooks.playSample(0x34);
        InventoryList* inventory = selected->inventory;
        LogInventoryStat* stat = inventory->createStat(d.order, uint8_t(d.itemHit), 0, 0, 0, 1, 0xff);
        inventory->addItem(d.masterId, stat, -1);
        float tons = MasterComponentList[d.masterId].tonnage;
        if (pair) {
          const uint8_t partner = MasterComponentList[d.masterId].weapon.ammoMasterId;
          stat = inventory->createStat(inventory->statCounter, 0, 0, 0, -1, -1, 0xff);
          inventory->addItem(partner, stat, -1);
          tons = MasterComponentList[partner].tonnage + tons;
        }
        selected->weight = tons + selected->weight;
        selected->weaponTonnage = tons + selected->weaponTonnage;
        selected->calcBR();
        auto* block = static_cast<MechRepairBlock*>(selected->repairBlock);
        block->drawBackground(block->row, nullptr);
        block->setBar(nullptr);
        lab()->setUpCompInv(0, -1);
      }
      d.itemIndex = -1;
      drawButtons(nullptr);
      return;
    }
    case 7: {
      ScrollPane* list = static_cast<ScrollPane*>(child(0));
      bool pictured = false;
      if (list->globalX() < ex) {
        if (ex < list->globalX() + list->width() - 0xd && list->globalY() < ey && ey < list->globalY() + list->height()) {
          list = static_cast<ScrollPane*>(child(0));
          item = itemUnder(list);
          if (item != nullptr) {
            auto* art = new lPort;
            lab()->drawBlankInvInfoBlock(2);
            std::snprintf(text, sizeof text, "%slogart\\lscicc%02d.tga", artPath, item->field30);
            art->init(text);
            VFX_pane_copy(art->frame(), 0, 0, lab()->lport()->frame(), 9, 0x191, -1);
            if (item->inventory == nullptr) {
              auto* block = new CompInventoryBlock;
              item->inventory = block;
              block->init(item);
              mech->inventory->loadDescription(0, item);
            }
            CompInventoryBlock* block = item->inventory;
            aFont::writeString(guiFonts.yellowDropFont, lab()->lport()->frame(), 0x53, 0x1a5, reinterpret_cast<uint8_t*>(block->label), -1);
            aFont::writeString(guiFonts.yellowDropFont, lab()->lport()->frame(), 0x53, 0x19c, reinterpret_cast<uint8_t*>(block->label + 0x24), -1);
            aFont::writeString(guiFonts.yellowDropFont, lab()->lport()->frame(), 0x53, 0x193, reinterpret_cast<uint8_t*>(block->label + 0x18), -1);
            art->destroy();
            art->init(0xc5, 0x26, -1);
            VFX_pane_wipe(art->frame(), 0xff);
            if (item->description != nullptr) {
              uint8_t* description = reinterpret_cast<uint8_t*>(item->description);
              description[3] = '9';
              application->smuti.process(description, art, 0, 0);
              art->copyTo(lab()->lport()->frame(), 8, 0x1b3, -1);
            }
            deleteLPort(art);
            return;
          }
          pictured = true;
        }
      }
      if (!pictured && ex < list->globalX()) {
        auto* art = new lPort;
        lab()->drawBlankInvInfoBlock(0);
        lPort* body = bodyPort;
        if (body == nullptr) {
          body = new lPort;
          bodyPort = body;
          body->init(0x1c, 0x1e, -1);
          VFX_pane_wipe(body->frame(), 0x10);
          for (int32_t location = 0; location < 8; ++location) log.drawMechBodyLoc(mech, location, body, 2, 0);
          static const uint64_t scaleBits = 0x3f0d1c6674f499a1ULL;  // 0x007811c0
          double scale;
          std::memcpy(&scale, &scaleBits, sizeof scale);
          const int32_t bar = 0x1b - crt_ftol(double(mech->br) * scale * 26.0);
          VFX_line_draw(body->frame(), 0, 0x1b, 0, bar, 0, 0xe4);
          VFX_line_draw(body->frame(), 1, 0x1b, 1, bar, 0, 0xe4);
        }
        body->copyTo(lab()->lport()->frame(), 0xb, 0x191, -1);
        char kind[0x1e];
        cLoadString(thisInstance, 0x6e, kind, 0x1e);
        LogMech* shown = mech;
        crtTonFormat(name, sizeof name, "%.0f %s", double(shown->curTonnage), kind);
        aFont::writeString(guiFonts.yellowDropFont, lab()->lport()->frame(), 0x53, 0x193, reinterpret_cast<uint8_t*>(name), -1);
        aFont::writeString(guiFonts.yellowDropFont, lab()->lport()->frame(), 0x53, 0x19c, reinterpret_cast<uint8_t*>(shown->weightClass), -1);
        aFont::writeString(guiFonts.yellowDropFont, lab()->lport()->frame(), 0xa8, 0x193, reinterpret_cast<uint8_t*>(shown->armorClass), -1);
        aFont::writeString(guiFonts.yellowDropFont, lab()->lport()->frame(), 0xa8, 0x19c, reinterpret_cast<uint8_t*>(shown->armorText), -1);
        aFont::writeString(guiFonts.yellowDropFont, lab()->lport()->frame(), 0xa8, 0x1a5, reinterpret_cast<uint8_t*>(shown->ammoText), -1);
        std::snprintf(name, sizeof name, "%d m/s", int32_t(shown->part[0]));
        aFont::writeString(guiFonts.yellowDropFont, lab()->lport()->frame(), 0x53, 0x1a5, reinterpret_cast<uint8_t*>(name), -1);
        art->destroy();
        art->init(0xc3, 0x26, -1);
        VFX_pane_wipe(art->frame(), 0xff);
        if (shown->description != nullptr) {
          uint8_t* description = reinterpret_cast<uint8_t*>(shown->description);
          description[3] = '9';
          application->smuti.process(description, art, 0, 0);
          art->copyTo(lab()->lport()->frame(), 8, 0x1b3, -1);
        }
        deleteLPort(art);
      }
      if (d.dragging != 0) {
        d.iconX = ex - 0xf;
        d.iconY = ey - 0xf;
        logFields.dragIcon->moveTo(d.iconX, d.iconY, 0);
        return;
      }
      if (d.sliderDrag == 0) return;
      if (mech->deployed != 0) undeployMech();
      if (bodyPort != nullptr) {
        deleteLPort(bodyPort);
        bodyPort = nullptr;
      }
      x = x < 0xec ? x : sliderLogical(x);  // UPGRADE (widescreen): docs/widescreen-screens.md
      if (x > 0x127) x = 0x127;
      LogMech* m7 = mech;
      if (objectDrag.lastY == 0) {
        if (x < field53c) {
          x = field53c;
          drawArmorSlider(nullptr);
          drawDamageDiagram(nullptr);
          setBar(nullptr);
        }
        int32_t before = 0;
        for (int32_t at = 0xca; at <= 0xde; at += 2) before += m7->part[at - 0xc8];
        for (int32_t k = 0; k < 11; ++k) m7->part[0xca - 0xc8 + 2 * k] = uint8_t(armorCur[k]);
        int32_t after = 0;
        for (int32_t at = 0xca; at <= 0xde; at += 2) after += m7->part[at - 0xc8];
        const int32_t cost = logFields.armorCost;
        ResourcePoints = ResourcePoints + (before - after) * cost;
        int32_t amount;
        if (x < 0x127) {
          amount = crt_ftol(double(x - field53c) / double(armorScale));
        } else {
          int32_t maximum = 0;
          for (int32_t at = 0xc9; at <= 0xdd; at += 2) maximum += m7->part[at - 0xc8];
          amount = maximum - after;
        }
        const int32_t affordable = ResourcePoints / cost;
        if (amount < affordable) {
          repairArmor(amount);
          field508 = x;
          ResourcePoints = ResourcePoints - logFields.armorCost * amount;
        } else {
          repairArmor(affordable);
          field508 = crt_ftol(double(affordable) * double(armorScale) + double(field53c));
          ResourcePoints = ResourcePoints - logFields.armorCost * affordable;
        }
        drawArmorSlider(nullptr);
      } else if (objectDrag.lastY == 1) {
        if (x < field574) {
          x = field574;
          drawArmorSlider(nullptr);
          drawDamageDiagram(nullptr);
          setBar(nullptr);
        }
        int32_t before = 0;
        for (int32_t at = 0x101; at <= 0x10f; at += 2) before += m7->part[at - 0xc8];
        for (int32_t k = 0; k < 8; ++k) m7->part[0x101 - 0xc8 + 2 * k] = uint8_t(internalCur[k]);
        int32_t after = 0;
        for (int32_t at = 0x101; at <= 0x10f; at += 2) after += m7->part[at - 0xc8];
        const int32_t cost = logFields.internalCost;
        ResourcePoints = ResourcePoints + (before - after) * cost;
        int32_t amount;
        if (x < 0x127) {
          amount = crt_ftol(double(x - field574) / double(internalScale));
        } else {
          int32_t maximum = 0;
          for (int32_t at = 0x100; at <= 0x10e; at += 2) maximum += m7->part[at - 0xc8];
          amount = maximum - after;
        }
        const int32_t affordable = ResourcePoints / cost;
        if (amount < affordable) {
          repairInternal(amount);
          field540 = x;
          ResourcePoints = ResourcePoints - logFields.internalCost * amount;
        } else {
          repairInternal(affordable);
          field540 = crt_ftol(double(affordable) * double(internalScale) + double(field574));
          ResourcePoints = ResourcePoints - logFields.internalCost * affordable;
        }
        drawInternalSlider(nullptr);
      } else if (objectDrag.lastY == 2) {
        if (engineStats->hit != 0 && m7->deployed != 0) {
          for (int32_t outer = 0; outer < 3; ++outer) {
            for (int32_t inner = 0; inner < 4; ++inner) {
              int32_t& slot = logFields.deployedMech[outer * 4 + inner][0];
              if (-1 < slot && slot == row) {
                auto* child = static_cast<aObject*>(m7->field24c);
                child->parent->removeChild(child);
                child->ShowGUIWindow(0);
                slot = -1;
                inner = 5;
                outer = 5;
              }
            }
          }
          m7->deployed = 0;
        }
        int32_t at = x;
        if (x < field57c) {
          drawArmorSlider(nullptr);
          drawDamageDiagram(nullptr);
          setBar(nullptr);
          at = field57c;
        }
        const int32_t engineCost = logFields.engineCost;
        if (at < 0xf5) {
          x = 0xeb;
          const uint8_t old = engineStats->hit;
          engineStats->hit = 3;
          ResourcePoints = ResourcePoints + (3 - int32_t(old)) * engineCost;
        } else if (at < 0x109) {
          x = 0xff;
          const int32_t delta = (2 - int32_t(engineStats->hit)) * engineCost;
          if (delta < 0 && (-ResourcePoints != delta && ResourcePoints <= -delta)) return;
          engineStats->hit = 2;
          ResourcePoints = ResourcePoints + delta;
        } else if (at < 0x11d) {
          x = 0x113;
          const int32_t delta = (1 - int32_t(engineStats->hit)) * engineCost;
          if (delta < 0 && (-ResourcePoints != delta && ResourcePoints <= -delta)) return;
          engineStats->hit = 1;
          ResourcePoints = ResourcePoints + delta;
        } else {
          x = 0x127;
          const int32_t delta = engineCost * int32_t(engineStats->hit);
          if (delta - ResourcePoints != 0 && ResourcePoints <= delta) return;
          ResourcePoints = ResourcePoints - delta;
          engineStats->hit = 0;
        }
        field578 = x;
        drawEngineSlider(nullptr);
        setBar(nullptr);
        objectDrag.lastX = x;
        mech->calcBR();
        drawBR(nullptr);
        return;
      } else {
        objectDrag.lastX = x;
        mech->calcBR();
        drawBR(nullptr);
        return;
      }
      drawDamageDiagram(nullptr);
      setBar(nullptr);
      objectDrag.lastX = x;
      mech->calcBR();
      drawBR(nullptr);
      return;
    }
    default:
      return;
  }

  if (lab()->selectedMech != mech) {
    if (logScreenHooks.selectMech != nullptr) logScreenHooks.selectMech(lab(), mech);
    d.selected = -1;
    d.pressed = 0;
    return;
  }
  ScrollPane* list = static_cast<ScrollPane*>(child(0));
  if (list->globalX() - 0xd + list->width() <= ex && ex <= list->globalX() + list->width() && list->globalY() <= ey &&
      ey <= list->globalY() + list->height()) {
    list->handleEvent(event);
    drawInventory(nullptr);
    return;
  }
  if (list->globalX() < ex && ex < list->globalX() + list->width() - 0xd && list->globalY() < ey && ey < list->globalY() + list->height()) {
    item = itemUnder(static_cast<ScrollPane*>(child(0)));
    if (item != nullptr) {
      application->showCursor(0);
      d.masterId = item->masterId;
      d.itemDrag = -1;
      logGenHooks.playSample(0x35);
      application->grab(this);
      if (type == 1) d.dragging = -1;
      setUpItemDragIcon(item, d.order, event, &d.itemIndex, &d.itemHit);
      return;
    }
    logGenHooks.playSample(0x33);
    return;
  }
  if (0 < x && x < 100 && 0x1c < y && y < 0x6d && -1 < mech->pilot) {
    // FIX (A): docs/fixes.md (MechRepairBlock)
    if (warrior != nullptr) speakPilot(warrior->audio, 10);
    application->showCursor(0);
    application->grab(this);
    if (type == 1) d.dragging = -1;
    d.iconY = heightValue * row + 0x25;
    d.iconX = 5;
    auto* icon = new DragIcon;
    logFields.dragIcon = icon;
    icon->lObject::init(ex - 0xf, ey - 0xf, 0x20, 0x20, nullptr, nullptr);
    lPort* display = nullptr;
    lab()->pane->getDisplayPort(display);
    VFX_pane_copy(display->frame(), d.iconX, d.iconY, logFields.dragIcon->lport()->frame(), 0, 0, -1);
    auto* art = new lPort;
    std::snprintf(text, sizeof text, "%slogart\\lsrupm10.tga", artPath);
    art->init(text);
    art->copyTo(display->frame(), 6, row * 0x70 + 0x21, -1);
    deleteLPort(art);
    lab()->addChild(logFields.dragIcon);
    dragIconFrame(logFields.dragIcon->lport());
    logFields.dragIcon->ShowGUIWindow(-1);
    logFields.dragIcon->setDepth(100);
    d.iconX = d.iconX + globalX();
    d.iconY = globalY() + 0x26;
    logFields.dragIcon->moveTo(ex - 0xf, ey - 0xf, 0);
    return;
  }
  if (x < 0xe7) {
    if (globalX() <= ex && ex <= globalX() + width() && globalY() <= ey && ey <= globalY() + height()) {
      logGenHooks.playSample(0x35);
      application->showCursor(0);
      application->grab(this);
      d.mechDrag = -1;
      if (type == 1) d.dragging = -1;
      d.iconY = ey - 0x10;
      d.iconX = ex - 0x10;
      auto* icon = new DragIcon;
      logFields.dragIcon = icon;
      icon->lObject::init(d.iconX, d.iconY, 0x20, 0x20, nullptr, nullptr);
      VFX_pane_wipe(logFields.dragIcon->lport()->frame(), 0x10);
      for (int32_t location = 0; location < 8; ++location) log.drawMechBodyLoc(mech, location, logFields.dragIcon->lport(), 2, 1);
      lPort* display = nullptr;
      lab()->pane->getDisplayPort(display);
      lab()->addChild(logFields.dragIcon);
      dragIconFrame(logFields.dragIcon->lport());
      logFields.dragIcon->ShowGUIWindow(-1);
      logFields.dragIcon->setDepth(100);
      logFields.dragIcon->moveTo(d.iconX, d.iconY, 0);
    }
    return;
  }
  if (events.MPlayer != nullptr) return;
  int32_t slider = field508;
  if (x < sliderX(slider) - 2 || sliderX(slider) + 6 < x || y < 0x36 || 0x3d < y) {
    slider = field540;
    if (x < sliderX(slider) - 2 || sliderX(slider) + 6 < x || y < 0x4b || 0x52 < y) {
      slider = field578;
      if (x < sliderX(slider) - 2 || sliderX(slider) + 6 < x || y < 0x60 || 0x67 < y) {
        if (x < 0xea || 299 + bar < x) return;
        if (lab()->selectedMech != mech) return;
        d.refitDown = -1;
        bool unaffordable = false;
        lPort* display = nullptr;
        lab()->pane->getDisplayPort(display);
        if (y < 0x17 || 0x26 < y || refit == 0) {
          if (y < 3 || 0x12 < y || hurt == 0) return;
          if (mech->deployed != 0) undeployMech();
          text[0] = '\0';
          d.refitDown = -1;
          logGenHooks.playSample(0x35);
          const int32_t top = heightValue * row;
          logFields.unnamedPorts[P1108]->copyTo(display->frame(), 0xea, top + 3, -1);
          logGenHooks.updateDisplay();
          for (LogInventoryItem* part = mech->inventory->head; part != nullptr; part = part->next) {
            const int32_t form = MasterComponentList[part->masterId].form;
            for (LogInventoryStat* stat = part->stats; stat != nullptr; stat = stat->next) {
              switch (form) {
                case 2:
                case 7:
                case 8:
                case 9:
                case 0x10:
                case 0x11:
                  if (stat->hit != 0) {
                    InventoryList* shop = logFields.inventory;
                    LogInventoryItem* stocked = shop->getItemInfo(shop->getIndexFromMasterID(part->masterId));
                    if (stocked == nullptr || stocked->count == 0) {
                      // FIX (A): docs/fixes.md (MechRepairBlock)
                      std::snprintf(name, sizeof name, unaffordable ? ",%s" : "%s", stocked != nullptr ? stocked->name : part->name);
                      std::strcat(text, name);
                      unaffordable = true;
                    } else {
                      stocked->count = stocked->count - 1;
                      stocked->inventory->drawBackground();
                      stat->hit = 0;
                      stat->field04 = -1;
                    }
                  }
                  break;
                default:
                  if (form != 4 && stat->hit != 0) {
                    stat->hit = 0;
                    stat->field04 = 0;
                  }
              }
            }
          }
          log.reIndexInventory();
          if (unaffordable) {
            logFields.unnamedPorts[P110c]->copyTo(display->frame(), 0xeb, top + 4, -1);
            application->release();
            d.dragging = 0;
            globalMechPurchaseBlock = this;
            dialog(kRefitText, 0, text);
            dialog(kRefitClear);
            dialog(kRefitTwo, -1);
            dialog(kRefitOk);
            dialog(kRefitCancel);
            dialog(kRefitActivate);
            logGenHooks.playSample(0x33);
            drawBackground(row, nullptr);
            return;
          }
          logFields.purchaseScreen->createCompInvBlock();
          lab()->setUpCompInv(0, -1);
          drawBackground(row, nullptr);
          return;
        }
        if (mech->deployed != 0) undeployMech();
        if (bodyPort != nullptr) {
          deleteLPort(bodyPort);
          bodyPort = nullptr;
        }
        logGenHooks.playSample(0x35);
        logFields.unnamedPorts[P1110]->copyTo(display->frame(), 0xea, heightValue * row + 0x17, -1);
        logGenHooks.updateDisplay();
        LogInventoryStat* engine = engineStats;
        if (engine->hit != 0) {
          const int32_t engineCost = logFields.engineCost;
          do {
            if (ResourcePoints < engineCost) {
              unaffordable = true;
              goto repaired;
            }
            const uint8_t next = uint8_t(engine->hit - 1);
            ResourcePoints = ResourcePoints - engineCost;
            engine->hit = next;
            mech->status = 0;
          } while (engine->hit != 0);
        }
        {
          LogMech* m8 = mech;
          int32_t missing = int32_t(m8->part[0x10e - 0xc8]) - int32_t(m8->part[0x10f - 0xc8]);
          for (int32_t at = 0x10d; at >= 0x101; at -= 2) missing -= m8->part[at - 0xc8];
          for (int32_t at = 0x10c; at >= 0x100; at -= 2) missing += m8->part[at - 0xc8];
          if (ResourcePoints < missing * logFields.internalCost) {
            missing = ResourcePoints / logFields.internalCost;
            repairInternal(missing);
            unaffordable = true;
          } else {
            repairInternal(-1);
          }
          ResourcePoints = ResourcePoints - logFields.internalCost * missing;
          if (!unaffordable) {
            m8 = mech;
            int32_t gone = int32_t(m8->part[0xdd - 0xc8]) - int32_t(m8->part[0xde - 0xc8]);
            for (int32_t at = 0xdc; at >= 0xca; at -= 2) gone -= m8->part[at - 0xc8];
            for (int32_t at = 0xdb; at >= 0xc9; at -= 2) gone += m8->part[at - 0xc8];
            if (ResourcePoints < logFields.armorCost * gone) {
              gone = ResourcePoints / logFields.armorCost;
              repairArmor(gone);
              unaffordable = true;
            } else {
              repairArmor(-1);
            }
            ResourcePoints = ResourcePoints - logFields.armorCost * gone;
          }
        }
      repaired:
        setArmorSlider(-1);
        setInternalSlider(-1);
        setEngineSlider(-1);
        drawBackground(row, nullptr);
        if (unaffordable) {
          logFields.unnamedPorts[P1114]->copyTo(display->frame(), 0xeb, heightValue * row + 0x1a, -1);
          application->release();
          d.dragging = 0;
          cLoadString(thisInstance, 0x57, text, 0xfe);
          dialog(kReusableText, 0, text);
          dialog(kReusableTwo, 0);
          dialog(kReusableClear);
          dialog(kReusableOk);
          dialog(kReusableActivate);
          logGenHooks.playSample(0x33);
        }
        drawBackground(row, nullptr);
        return;
      }
      logGenHooks.playSample(0x35);
      objectDrag.lastY = 2;
    } else {
      logGenHooks.playSample(0x35);
      objectDrag.lastY = 1;
    }
  } else {
    logGenHooks.playSample(0x35);
    objectDrag.lastY = 0;
  }
  d.sliderDrag = -1;
  objectDrag.lastX = slider;
  application->grab(this);
}
