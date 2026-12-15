#include "logistics/purchase.h"
#include "crt/fixed.h"
#include "upgrades/widescreen/widescreen.h"

#include <cstdio>
#include <cstring>
#include <new>

#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "Object/cmponent.h"
#include "Object/mover.h"
#include "Object/objtype.h"
#include "Sound/soundsys.h"
#include "Vfx/sprites.h"
#include "Vfx/vfx.h"
#include "gui/afont.h"
#include "gui/aport.h"
#include "gui/events.h"
#include "gui/scrlpane.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "crt/ftol.h"
#include "gui/asystem.h"
#include "logistics/invblock.h"
#include "logistics/logbri.h"
#include "logistics/logdlg.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "logistics/misslog.h"
#include "logistics/ticker.h"
#include "main.h"
#include "logistics/logrep.h"
#include "crt/x87cmp.h"
#include "Object/warrior.h"

using namespace InvDialog;

MechPurchaseDrag mechPurchaseDrag;
PurchaseBlockHooks purchaseBlockHooks;
MechPurchaseBlock* globalPurchaseMechBlock = nullptr;
VehiclePurchaseDrag vehiclePurchaseDrag;
VehiclePurchaseBlock* globalVehiclePurchaseBlock = nullptr;

namespace {
LogInvScreen* labScreen() { return static_cast<LogInvScreen*>(logFields.labScreen); }
const MasterComponent& master(uint8_t id) { return MasterComponentList[id]; }

lPort* newPort() {
  auto* port = new lPort;
  return port;
}
void freePort(lPort* port) {
  if (port != nullptr) {
    port->destroy();
    delete port;
  }
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00726f90 ?loadDescription@PurMechData@@QAEXJ@Z
void PurMechData::loadDescription(int32_t index) {
  if (index < 0) return;
  for (int32_t pass = 0; pass < 3; ++pass) {
    if (description != nullptr) continue;
    auto* file = new FitIniFile;
    char buffer[1024];
    std::snprintf(buffer, sizeof buffer, "%s%s", objectPath, objectDesc);
    uint32_t result = uint32_t(file->open(buffer, READ, 0x32));
    Assert(result == 0, result, "Could not open description file", nullptr);
    const int32_t block = descIndex;
    std::snprintf(buffer, sizeof buffer, "Desc%d", block);
    if (file->seekBlock(buffer) != 0) {
      delete file;
      return;
    }
    result = uint32_t(file->readIdString("DescString", buffer, 0x3ff));
    Assert(result == 0 || result == 0xfada0003, uint32_t(block), "Could not read description string", nullptr);
    const size_t length = std::strlen(buffer);
    char* text = static_cast<char*>(logisticsHeap->malloc(uint32_t(length + 4 + 1)));
    description = text;
    std::snprintf(text, length + 5, "%%fc4%s", buffer);
    text[length + 4] = 0;
    delete file;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00727140 ?calcBR@PurMechData@@QAEJXZ
int32_t PurMechData::calcBR() {
  battleValue = chassisBR;
  for (const LogInventoryItem* item = inventory->head; item != nullptr; item = item->next)
    battleValue = crt_ftol(double(master(item->masterId).CV) * double(item->count) + double(battleValue));
  return battleValue;
}

// MCX.EXE 2.99.7.2601 @ 0x0071fb00 ?init@PurMechList@@QAEXXZ
void PurMechList::init() {
  head = nullptr;
  count = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0071fb10 ?destroy@PurMechList@@QAEXXZ
void PurMechList::destroy() {
  while (head != nullptr) {
    PurMechNode* node = head;
    head = node->next;
    for (PurMechData*& data : node->variant) {
      if (data != nullptr) {
        if (data->inventory != nullptr) {
          data->inventory->destroy();
          delete data->inventory;
          data->inventory = nullptr;
        }
        if (data->description != nullptr) {
          logisticsHeap->free(data->description);
          data->description = nullptr;
        }
        heapObjectDelete(logisticsHeap, data);
        data = nullptr;
      }
    }
    if (node->block != nullptr) {
      delete node->block;
      node->block = nullptr;
    }
    delete node;
  }
  head = nullptr;
  count = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0071fc10 ?addMech@PurMechList@@QAEJPAVPurMech@@PADJ@Z
int32_t PurMechList::addMech(PurMechNode* node, const char* name, int32_t slot) {
  FullPathFileName path;
  FitIniFile file;
  path.init(profilePath, name, ".fit");
  if (file.open(path.fullName, READ, 0x32) != 0) {
    path.init(profilePath, name, ".fit");
    if (file.open(path.fullName, READ, 0x32) != 0) {
      path.init(saveTempPath, name, ".fit");
      if (file.open(path.fullName, READ, 0x32) != 0) {
        path.init(saveTempPath, name, nullptr);
        const uint32_t result = uint32_t(file.open(path.fullName, READ, 0x32));
        Assert(result == 0, result, " could not open mech file ", nullptr);
      }
    }
  }
  auto* data = static_cast<PurMechData*>(heapObjectNew(logisticsHeap, sizeof(PurMechData), 0x148));
  Assert(data != nullptr, 0, "Not enough memory for LogMech", nullptr);
  // FIX (A): docs/fixes.md (PurMechData)
  std::memset(static_cast<void*>(data), 0, sizeof(PurMechData));
  std::strncpy(data->file, name, 0xb);
  data->inventory = new InventoryList;
  Assert(data != nullptr, 0, "Not enough memory for InventoryList", nullptr);
  static const char* const locations[8] = {"Head", "CenterTorso", "LeftTorso", "RightTorso",
                                           "LeftArm", "RightArm", "LeftLeg", "RightLeg"};
  uint32_t result = uint32_t(file.seekBlock("Header"));
  Assert(result == 0, result, "Could not find header in mech file", nullptr);
  char fileType[0x14];
  result = uint32_t(file.readIdString("FileType", fileType, 0x14));
  Assert(result == 0, result, "Could not find filetype string in mech file", nullptr);
  Assert(std::strcmp(fileType, "MechProfile") == 0, 0, "File is not a mech file", nullptr);
  result = uint32_t(file.seekBlock("General"));
  Assert(result == 0, result, "Could not find general block in mech file", nullptr);
  result = uint32_t(file.readIdFloat("CurTonnage", data->tonnage));
  Assert(result == 0, result, "Could not find curTonnage in mech file", nullptr);
  char mechType[0x2c];
  result = uint32_t(file.readIdString("MechType", mechType, 0x28));
  Assert(result == 0, result, "Could not read MechType in mech file", nullptr);
  result = uint32_t(file.readIdLong("NameIndex", data->nameIndex));
  Assert(result == 0, result, "(AddPurMech) could not find NameIndex", nullptr);
  std::memcpy(data->name, mechType, std::strlen(mechType) + 1);
  if (file.readIdLong("ResourcePoints", data->cost) != 0) data->cost = 100;
  if (file.readIdLong("ChassisBR", data->chassisBR) != 0) data->chassisBR = 100;
  data->description = nullptr;
  data->descIndex = -1;
  file.readIdLong("DescIndex", data->descIndex);
  data->loadDescription(data->descIndex);
  char text[0x2c];
  cLoadString(thisInstance, uint32_t(data->descIndex + 300), text, 0x28);
  std::strncpy(data->name, text, 0x28);
  data->name[0x28] = 0;
  result = uint32_t(file.seekBlock("Engine"));
  Assert(result == 0, result, "Could not find Engine block in mech file", nullptr);
  result = uint32_t(file.readIdUChar("MaxRunSpeed", data->maxRunSpeed));
  Assert(result == 0, result, "Could not read MaxRunSpeed in mech file", nullptr);
  result = uint32_t(file.seekBlock("Armor"));
  Assert(result == 0, result, "Could not find Armor block in mech file", nullptr);
  result = uint32_t(file.readIdFloat("Tonnage", data->armorTonnage));
  Assert(result == 0, result, "Could not read Tonnage in mech file", nullptr);
  static const char* const plates[11] = {"Head", "CenterTorso", "LeftTorso", "RightTorso", "LeftArm", "RightArm",
                                         "LeftLeg", "RightLeg", "RearCenterTorso", "RearLeftTorso", "RearRightTorso"};
  result = uint32_t(file.seekBlock("MaxArmorPoints"));
  Assert(result == 0, result, "Could not find MaxArmorPoints block in mech file", nullptr);
  for (int32_t i = 0; i < 11; ++i) {
    char message[96];
    std::snprintf(message, sizeof message, "Could not read %s in maxArmor block in mech file", plates[i]);
    result = uint32_t(file.readIdUChar(plates[i], data->armor[2 * i]));
    Assert(result == 0, result, message, nullptr);
  }
  result = uint32_t(file.seekBlock("CurArmorPoints"));
  Assert(result == 0, result, "Could not find CurArmorPoints block in mech file", nullptr);
  uint8_t last = 0;
  for (int32_t i = 0; i < 11; ++i) {
    char message[96];
    std::snprintf(message, sizeof message, "Could not read %s in curArmorPoins block in mech file", plates[i]);
    result = uint32_t(file.readIdUChar(plates[i], last));
    Assert(result == 0, result, message, nullptr);
    data->armor[2 * i + 1] = last;
  }
  int32_t curArmor = 0;
  for (int32_t i = 0; i < 11; ++i) curArmor += data->armor[2 * i + 1];
  data->cost += curArmor * 0x28;
  result = uint32_t(file.seekBlock("InventoryInfo"));
  Assert(result == 0, result, "Could not find InventoryInfo block in mech file", nullptr);
  result = uint32_t(file.readIdUChar("NumOther", data->numOther));
  Assert(result == 0, result, "Could not read NumOther in mech file", nullptr);
  result = uint32_t(file.readIdUChar("NumWeapons", data->numWeapons));
  Assert(result == 0, result, "Could not read NumWeapons in mech file", nullptr);
  result = uint32_t(file.readIdUChar("NumAmmo", data->numAmmo));
  Assert(result == 0, result, "Could not read NumAmmo in mech file", nullptr);
  std::memset(data->slots, 0xff, sizeof data->slots);
  const int32_t others = data->numOther;
  const int32_t weaponsEnd = others + data->numWeapons;
  const int32_t ammoEnd = weaponsEnd + data->numAmmo;
  int32_t item = 0;
  char key[0x80];
  uint8_t masterId = 0;
  for (; item < others; ++item) {
    std::snprintf(key, sizeof key, "Item:%d", item);
    result = uint32_t(file.seekBlock(key));
    Assert(result == 0, result, "Could not read 'other' item in mech file", nullptr);
    result = uint32_t(file.readIdUChar("MasterID", masterId));
    Assert(result == 0, result, "Could not read 'other' item's MasterID in mech file", nullptr);
    LogInventoryStat* stat = data->inventory->createStat(uint8_t(item), 0, 0, 0, 0, 1, 0xff);
    data->inventory->addItem(masterId, stat, -1);
    data->cost += master(masterId).resourcePoints;
  }
  for (; item < weaponsEnd; ++item) {
    std::snprintf(key, sizeof key, "Item:%d", item);
    result = uint32_t(file.seekBlock(key));
    Assert(result == 0, result, "Could not read 'weapon' item in mech file", nullptr);
    result = uint32_t(file.readIdUChar("MasterID", masterId));
    Assert(result == 0, result, "Could not read 'weapon' item's MasterID in mech file", nullptr);
    uint8_t faces = 0;
    result = uint32_t(file.readIdUChar("FacesForward", faces));
    Assert(result == 0, result, "Could not read 'weapon' item's FacesForward in mech file", nullptr);
    LogInventoryStat* stat = data->inventory->createStat(uint8_t(item), 0, 0, faces, 0, 1, 0xff);
    data->inventory->addItem(masterId, stat, -1);
    data->cost += master(masterId).resourcePoints;
  }
  for (; item < ammoEnd; ++item) {
    std::snprintf(key, sizeof key, "Item:%d", item);
    result = uint32_t(file.seekBlock(key));
    Assert(result == 0, result, "Could not read 'ammo' item in mech file", nullptr);
    result = uint32_t(file.readIdUChar("MasterID", masterId));
    Assert(result == 0, result, "Could not read 'ammo' item's MasterID in mech file", nullptr);
    int32_t amount = 0;
    if (file.readIdLong("Amount", amount) != 0) {
      uint8_t byteAmount = 0;
      result = uint32_t(file.readIdUChar("Amount", byteAmount));
      Assert(result == 0, result, "Could not read 'ammo' item's Amount in mech file", nullptr);
      amount = byteAmount;
    }
    LogInventoryStat* stat = data->inventory->createStat(uint8_t(item), 0, 0, 0, 0, int16_t(amount), 0xff);
    data->inventory->addItem(masterId, stat, -1);
    data->cost += master(masterId).resourcePoints;
  }
  float internalSum = 0.0f;
  for (int32_t loc = 0; loc < 8; ++loc) {
    result = uint32_t(file.seekBlock(locations[loc]));
    Assert(result == 0, result, "Could not find BodyLocation block in mech file", nullptr);
    result = uint32_t(file.readIdUChar("CurInternalStructure", data->internal[loc]));
    Assert(result == 0, result, "Could not read CurInternalStructure in mech file", nullptr);
    internalSum = float(double(data->internal[loc]) + double(internalSum));
    for (int32_t slot = 0; slot < NumLocationCriticalSpaces[loc]; ++slot) {
      char component[0x20];
      std::snprintf(component, sizeof component, "Component:%d", slot);
      uint8_t pair[2] = {0, 0};
      result = uint32_t(file.readIdUCharArray(component, pair, 2));
      Assert(result == 0, result, "Could not read component in mech file", nullptr);
      data->slots[loc][slot][0] = pair[0];
      data->slots[loc][slot][1] = pair[1];
      if (pair[0] < 0xff) {
        if (pair[1] != 0) data->inventory->hitItem(pair[0], pair[1]);
        data->inventory->setStatLoc(pair[0], slot);
      }
    }
  }
  data->cost = crt_ftol(double(internalSum) * 50.0 + double(data->cost));
  data->calcBR();
  node->variant[slot] = data;
  file.close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x007209e0 ?addMech@PurMechList@@QAEJPADJ0J0J@Z
int32_t PurMechList::addMech(const char* a, int32_t aCount, const char* j, int32_t jCount, const char* w, int32_t wCount) {
  auto* node = new PurMechNode{};
  Assert(node != nullptr, 0, " Not enough memory to allocate PurMech", nullptr);
  auto* block = new MechPurchaseBlock;
  node->block = block;
  Assert(block != nullptr, 0, " Not enough memory for repair block ", nullptr);
  block->state = -1;
  addMech(node, a, 0);
  node->variant[0]->stock = aCount;
  addMech(node, w, 1);
  node->variant[1]->stock = wCount;
  addMech(node, j, 2);
  node->variant[2]->stock = jCount;
  if (aCount == 0) {
    if (wCount != 0) {
      block->state = 1;
    } else if (jCount != 0) {
      block->state = 2;
    } else {
      block->state = 0;
    }
  } else {
    block->state = 0;
  }
  block->init(node);
  node->next = head;
  head = node;
  ++count;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00720b40 ?modMech@PurMechList@@QAEJPADJJJ@Z
int32_t PurMechList::modMech(const char* a, int32_t aCount, int32_t jCount, int32_t wCount) {
  for (int32_t i = 0; i < count; ++i) {
    PurMechNode* node = nullptr;
    getMechInfo(i, node);
    if (std::strcmp(node->variant[0]->file, a) != 0) continue;
    node->variant[0]->stock += aCount;
    if (node->variant[0]->stock < 0) node->variant[0]->stock = 0;
    node->variant[1]->stock += wCount;
    if (node->variant[1]->stock < 0) node->variant[1]->stock = 0;
    node->variant[2]->stock += jCount;
    if (node->variant[2]->stock < 0) node->variant[2]->stock = 0;
    return 0;
  }
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x00720c40 ?removeMech@PurMechList@@QAEJE@Z (never called; preserved)
int32_t PurMechList::removeMech(uint8_t) { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x00720c50 ?getMechInfo@PurMechList@@QAEJJAAPAVPurMech@@@Z
int32_t PurMechList::getMechInfo(int32_t index, PurMechNode*& out) {
  if (count <= index) return -1;
  PurMechNode* node = head;
  for (; index > 0; --index) node = node->next;
  out = node;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00720c90 ?init@MechPurchaseBlock@@QAEXPAVPurMech@@@Z
void MechPurchaseBlock::init(PurMechNode* node) {
  picture = nullptr;
  mask = nullptr;
  mech = node;
  lObject::init(0, 0, 0x19a + upgrades::widescreen::panelExtra(), 0x70, nullptr, logFields.purchaseScreen->lport());  // UPGRADE (widescreen): docs/widescreen-screens.md
  nameIndex = mech->variant[state]->nameIndex;
}

// MCX.EXE 2.99.7.2601 @ 0x00720d00 ?destroy@MechPurchaseBlock@@UAEXXZ
void MechPurchaseBlock::destroy() {
  mech = nullptr;
  freePort(picture);
  picture = nullptr;
  freePort(mask);
  mask = nullptr;
  for (char** text : {&weightClass, &armorClass, &speedClass}) {
    if (*text != nullptr) {
      logisticsHeap->free(*text);
      *text = nullptr;
    }
  }
  lObject::destroy();
}

namespace {
char* heapCopy(const char* text) {
  char* copy = static_cast<char*>(logisticsHeap->malloc(uint32_t(std::strlen(text) + 1)));
  std::memcpy(copy, text, std::strlen(text) + 1);
  return copy;
}

// 0x0071faf0's neighbors: the tonnage classes, in string ids 0x4f..0x52
uint32_t classString(float value, float low, float mid, float high) {
  if (low <= value) {
    if (mid <= value) return high <= value ? 0x52 : 0x51;
    return 0x50;
  }
  return 0x4f;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00721810 ?drawBackground@MechPurchaseBlock@@QAEXJ@Z
void MechPurchaseBlock::drawBackground(int32_t atRow) {
  char text[0x100];
  const int32_t wide = upgrades::widescreen::panelExtra();  // UPGRADE (widescreen): docs/widescreen-screens.md
  LogInvScreen* screen = logFields.purchaseScreen;
  lPort* art = newPort();
  lPort* work = newPort();
  lportValue = work;
  work->init(screen->infoPort[0]->width(), screen->infoPort[0]->height(), 1);
  screen->infoPort[0]->copyTo(work->frame(), 0, 0, 0);
  PurMechData** variants = mech->variant;
  PurMechData* v = variants[state];
  std::snprintf(text, sizeof text, "%slogart\\lspflma%02d.tga", artPath, v->nameIndex);
  art->init(text);
  art->copyTo(work->frame(), 5, 4, 1);
  art->destroy();
  std::snprintf(text, sizeof text, "%slogart\\lscdsm%02d.tga", artPath, v->nameIndex);
  art->init(text);
  art->copyTo(work->frame(), 0x13a + wide, 6, 1);
  freePort(art);
  lPort* shape = picture;
  if (shape == nullptr) {
    shape = newPort();
    picture = shape;
    shape->init(0x4b, 100, 1);
    VFX_pane_wipe(shape->frame(), 0x10);
    VFX_shape_lookaside(logFields.lookasideArmor[0]);
    for (int32_t i = 0; i < 8; ++i)
      VFX_shape_translate_draw(shape->frame(), static_cast<const uint8_t*>(logFields.shapes510[v->nameIndex]), i + 0xb, 0, 0);
    VFX_shape_lookaside(logFields.lookasideInternal[0]);
    for (int32_t i = 0; i < 8; ++i)
      VFX_shape_translate_draw(shape->frame(), static_cast<const uint8_t*>(logFields.shapes510[v->nameIndex]), i, 0, 0);
  }
  lPort* temp = newPort();
  if (mask == nullptr) {
    lPort* body = newPort();
    mask = body;
    body->init(0x1e, 0x1e, 1);
    VFX_pane_wipe(body->frame(), 0x10);
    static const int32_t bodyTrans[8] = {7, 6, 4, 5, 0, 1, 2, 3};  // 0x00797758
    for (int32_t number : bodyTrans) AG_shape_draw(body->frame(), logFields.mechShapes[v->nameIndex], number, 3, 0);
  }
  shape->copyTo(work->frame(), 0xed + wide, 6, 1);
  v = variants[state];
  cLoadString(thisInstance, classString(v->tonnage, 40.0f, 60.0f, 80.0f), text, 0xfe);
  weightClass = heapCopy(text);
  v = variants[state];
  {
    const float tons = v->armorTonnage;
    uint32_t id = tons > 2.0f ? (tons > 7.0f ? (tons > 12.0f ? (tons > 17.0f ? 0x66 : 0x51) : 0x65) : 0x4f) : 100;
    cLoadString(thisInstance, id, text, 0xfe);
    armorClass = heapCopy(text);
  }
  {
    int32_t sum = 0;
    for (int32_t i = 0; i < 8; ++i) sum += variants[state]->internal[i];
    uint32_t id = sum < 0x24 ? 100 : sum < 0x38 ? 0x4f : sum < 0x51 ? 0x65 : sum < 0x79 ? 0x51 : 0x66;
    cLoadString(thisInstance, id, text, 0xfe);
    speedClass = heapCopy(text);
  }
  char tons[0x20];
  cLoadString(thisInstance, 0x6e, tons, 0x1e);
  v = variants[state];
  std::snprintf(text, sizeof text, "%s %s", crtFixed(double(v->tonnage), 0).c_str(), tons);
  aFont::writeString(guiFonts.yellowDropFont, work->frame(), 0x51, 0x23, reinterpret_cast<uint8_t*>(text), -1);
  aFont::writeString(guiFonts.yellowDropFont, work->frame(), 0x51, 0x2c, reinterpret_cast<uint8_t*>(weightClass), -1);
  aFont::writeString(guiFonts.yellowDropFont, work->frame(), 0xa7 + wide, 0x23, reinterpret_cast<uint8_t*>(armorClass), -1);
  aFont::writeString(guiFonts.yellowDropFont, work->frame(), 0xa7 + wide, 0x2c, reinterpret_cast<uint8_t*>(speedClass), -1);
  std::snprintf(text, sizeof text, "%d m/s", int32_t(v->maxRunSpeed));
  aFont::writeString(guiFonts.yellowDropFont, work->frame(), 0x51, 0x35, reinterpret_cast<uint8_t*>(text), -1);
  setBar();
  // range[3] +0x74
  // FIX (A): docs/fixes.md (MechPurchaseBlock): the original's three index arrays hold 49 entries.
  int32_t shorts[256], mediums[256], longs[256];
  int32_t shortCount = 0, mediumCount = 0, longCount = 0;
  int32_t ammo = 0;
  int32_t position = 0;
  for (LogInventoryItem* item = v->inventory->head; item != nullptr; item = item->next, ++position) {
    const MasterComponent& m = master(item->masterId);
    if (m.form == 0xb) {
      ammo = item->count;
    } else if (m.form == 7 || m.form == 8 || m.form == 9 || m.form == 6) {
      if (!(m.weapon.range[3] >= 76.0f)) {
        if (shortCount < 256) shorts[shortCount++] = position;
      } else if (!(m.weapon.range[3] >= 151.0f)) {
        if (mediumCount < 256) mediums[mediumCount++] = position;
      } else {
        if (longCount < 256) longs[longCount++] = position;
      }
    }
  }
  int32_t line = 0;
  const auto writeItem = [&](const LogInventoryItem* item) {
    std::snprintf(text, sizeof text, "%d %s", item->count, item->name);
    const int32_t y = (guiFonts.greenFont->height() + 1) * line + 4;
    aFont::writeString(guiFonts.greenFont, work->frame(), 0x14a + wide, y, reinterpret_cast<uint8_t*>(text), -1);
    ++line;
  };
  for (int32_t i = 0; i < shortCount; ++i) writeItem(v->inventory->getItemInfo(shorts[i]));
  for (int32_t i = 0; i < mediumCount; ++i) writeItem(v->inventory->getItemInfo(mediums[i]));
  for (int32_t i = 0; i < longCount; ++i) writeItem(v->inventory->getItemInfo(longs[i]));
  for (LogInventoryItem* item = v->inventory->head; item != nullptr; item = item->next) {
    const int32_t form = master(item->masterId).form;
    if (form == 2 || form == 0x10 || form == 0x11) writeItem(item);
  }
  uint32_t ammoString = 0;
  bool ammoText = true;
  if (ammo == 0) {
    ammoString = 0x6c;
  } else {
    switch ((ammo * 2) / 3) {
      case 0:
      case 1: ammoString = 0x56; break;
      case 2:
      case 3: ammoString = 0x55; break;
      case 4: ammoString = 0x50; break;
      case 5: ammoString = 0x6d; break;
      default: ammoText = false; break;
    }
  }
  if (ammoText) cLoadString(thisInstance, ammoString, text, 0xfe);
  aFont::writeString(guiFonts.yellowDropFont, work->frame(), 0xa7 + wide, 0x35, reinterpret_cast<uint8_t*>(text), -1);
  // 0x007811c0
  const int32_t h = crt_ftol(double(variants[state]->battleValue) * 5.55247084952804e-05 * 80.0);
  PANE* pane = work->frame();
  VFX_line_draw(pane, 0xdb + wide, 0x58, 0xdf + wide, 0x58, 0, 0xe5);
  const int32_t top = 0x57 - h;
  VFX_line_draw(pane, 0xda + wide, top, 0xe0 + wide, top, 0, 0xe3);
  const int32_t base = 0x58 - h;
  VFX_line_draw(pane, 0xda + wide, 0x57, 0xda + wide, base, 0, 0xe3);
  VFX_line_draw(pane, 0xe0 + wide, 0x57, 0xe0 + wide, base, 0, 0xe5);
  for (int32_t x = 0xdb + wide; x <= 0xdf + wide; ++x) VFX_line_draw(pane, x, 0x57, x, base, 0, 0xe4);
  VFX_line_draw(pane, 0xdb + wide, 0x56 - h, 0xdf + wide, 0x56 - h, 0, 0x10);
  VFX_pixel_write(pane, 0xdf + wide, 0x57, 0xe5);
  VFX_pixel_write(pane, 0xdb + wide, base, 0xe3);
  VFX_pixel_write(pane, 0xda + wide, top, 0x10);
  VFX_pixel_write(pane, 0xe0 + wide, top, 0x10);
  lPort* display = nullptr;
  screen->pane->getDisplayPort(display);
  VFX_pane_copy(work->frame(), 0, 0, display->frame(), 0, height() * atRow, -1);
  freePort(work);
  lportValue = nullptr;
  screen->pane->getDisplayPort(display);
  const int32_t s = state;
  PurMechNode* node = mech;
  const int32_t rowY = atRow * 0x70;
  if (s == 0) {
    std::snprintf(text, sizeof text, "%slogart\\lspflma%02d.tga", artPath, v->nameIndex);
    temp->init(text);
    temp->copyTo(display->frame(), 5, rowY + 4, 1);
    temp->destroy();
    std::snprintf(text, sizeof text, "%slogart\\lspbim04.tga", artPath);
  } else {
    std::snprintf(text, sizeof text, node->variant[0]->stock == 0 ? "%slogart\\lspbim07.tga" : "%slogart\\lspbim01.tga", artPath);
  }
  temp->init(text);
  temp->copyTo(display->frame(), 0x9a + wide, rowY + 5, 1);
  if (s == 2) {
    std::snprintf(text, sizeof text, "%slogart\\lspflmj%02d.tga", artPath, v->nameIndex);
    temp->init(text);
    temp->copyTo(display->frame(), 5, rowY + 4, 1);
    temp->destroy();
    std::snprintf(text, sizeof text, "%slogart\\lspbim06.tga", artPath);
  } else {
    std::snprintf(text, sizeof text, node->variant[2]->stock == 0 ? "%slogart\\lspbim09.tga" : "%slogart\\lspbim03.tga", artPath);
  }
  temp->init(text);
  temp->copyTo(display->frame(), 0xbe + wide, rowY + 5, 1);
  if (s == 1) {
    std::snprintf(text, sizeof text, "%slogart\\lspflmw%02d.tga", artPath, v->nameIndex);
    temp->init(text);
    temp->copyTo(display->frame(), 5, rowY + 4, 1);
    temp->destroy();
    std::snprintf(text, sizeof text, "%slogart\\lspbim05.tga", artPath);
  } else {
    std::snprintf(text, sizeof text, node->variant[1]->stock == 0 ? "%slogart\\lspbim08.tga" : "%slogart\\lspbim02.tga", artPath);
  }
  temp->init(text);
  temp->copyTo(display->frame(), 0xac + wide, rowY + 5, 1);
  temp->destroy();
  v = node->variant[s];
  if (v->stock != 0) {
    VFX_pane_copy(mask->frame(), 0, 0, display->frame(), 7, rowY + 0x22, -1);
  } else {
    std::snprintf(text, sizeof text, "%slogart\\lspfdm%02d.tga", artPath, v->nameIndex);
    if (s == 0) {
      std::snprintf(text, sizeof text, "%slogart\\lspfdma%02d.tga", artPath, v->nameIndex);
    } else if (s == 1) {
      std::snprintf(text, sizeof text, "%slogart\\lspfdmw%02d.tga", artPath, v->nameIndex);
    } else if (s == 2) {
      std::snprintf(text, sizeof text, "%slogart\\lspfdmj%02d.tga", artPath, v->nameIndex);
    }
    temp->init(text);
    temp->copyTo(display->frame(), 5, rowY + 4, 1);
    temp->destroy();
    lPort* a = newPort();
    lPort* b = newPort();
    a->init(0x1e, 0x1e, 1);
    VFX_pane_wipe(a->frame(), 0x10);
    VFX_pane_copy(a->frame(), 0, 0, display->frame(), 7, rowY + 0x22, -1);
    a->destroy();
    a->init(0x4b, 100, 1);
    VFX_pane_wipe(a->frame(), 0x10);
    VFX_pane_copy(a->frame(), 0, 0, display->frame(), 0xed + wide, rowY + 5, -1);
    a->destroy();
    AG_shape_draw(display->frame(), logFields.shapes510[v->nameIndex], 0x13, 0xed + wide, rowY + 6);
    freePort(b);
    freePort(a);
  }
  if (v->stock < 0) {
    char format[0x100];
    cLoadString(thisInstance, 0x385, format, 0xfe);
    std::snprintf(text, sizeof text, format, v->stock);
  } else {
    std::snprintf(text, sizeof text, "%d", v->stock);
  }
  aFont::writeString(guiFonts.yellowDropFont, display->frame(), 0x29, rowY + 0x12, reinterpret_cast<uint8_t*>(text), -1);
  std::snprintf(text, sizeof text, "%d", v->cost);
  aFont::writeString(guiFonts.yellowDropFont, display->frame(), 0x52, rowY + 0x12, reinterpret_cast<uint8_t*>(text), -1);
  v = node->variant[s];
  if (v->description == nullptr && v->descIndex >= 0) v->loadDescription(v->descIndex);
  if (node->variant[s]->description != nullptr) {
    temp->destroy();
    temp->init(0xc6 + wide, 0x25, 1);
    VFX_pane_wipe(temp->frame(), 0xff);
    char* description = node->variant[s]->description;
    description[3] = '9';
    application->smuti.process(reinterpret_cast<uint8_t*>(description), temp, 0, 0);
    temp->copyTo(display->frame(), 6, rowY + 0x44, 1);
  }
  freePort(temp);
}

// MCX.EXE 2.99.7.2601 @ 0x00720dd0 ?handleEvent@MechPurchaseBlock@@UAEXPAVaEvent@@@Z
void MechPurchaseBlock::handleEvent(aEvent* event) {
  MechPurchaseDrag& drag = mechPurchaseDrag;
  const int32_t localX = event->x - globalX();
  const int32_t localY = event->y - globalY();
  const int32_t wide = upgrades::widescreen::panelExtra();  // UPGRADE (widescreen): docs/widescreen-screens.md
  if (logFields.currentScreen == logFields.labScreen) return;
  LogInvScreen* screen = logFields.purchaseScreen;
  const auto sample = [](uint32_t id) { logGenHooks.playSample(id); };
  const auto inRect = [&](int32_t left, int32_t top, int32_t right, int32_t bottom) {
    return localX >= left && localX < right && localY >= top && localY < bottom;
  };
  bool hover = drag.dragging == 0;
  if (parent != nullptr && drag.dragging == 0 && drag.pressed == 0 && (event->type == 8 || event->type == 9)) {
    parent->handleEvent(event);
    return;
  }
  if (hover && event->key == 0) {
    char text[0x100];
    uint32_t id = 0x30;
    if (inRect(0x9a + wide, 5, 0xab + wide, 0x15)) id = 0x44;
    else if (inRect(0xac + wide, 5, 0xbd + wide, 0x15)) id = 0x45;
    else if (inRect(0xbe + wide, 5, 0xd0 + wide, 0x15)) id = 0x46;
    else if (inRect(0xd9 + wide, 5, 0xe1 + wide, 0x6a)) id = 0x37;
    cLoadString(thisInstance, id, text, 0xfe);
    logFields.ticker->setString(text);
  }
  const auto dropIcon = [&]() {
    if (logFields.dragIcon != nullptr) delete logFields.dragIcon;
    logFields.dragIcon = nullptr;
  };
  const auto message = [&](uint32_t id) {
    char text[0x100];
    cLoadString(thisInstance, id, text, 0xfe);
    invBlockDialog(kText, 0, 0, 0, text);
    invBlockDialog(kTwoButton, 0);
    invBlockDialog(kClearRoutine);
    invBlockDialog(kOkButton);
    invBlockDialog(kReusableActivate);
  };
  switch (event->type) {
    case 1:
      if (drag.pressed != 0) return;
      [[fallthrough]];
    case 3: {
      if (drag.dragging != 0) return;
      if ((purchaseBlockHooks.checkMaxUnits != nullptr ? purchaseBlockHooks.checkMaxUnits() : checkMaxUnits()) != 0) return;
      if (localX > 0x9a + wide && localX < 0xd0 + wide && localY > 5 && localY < 0x16) {
        state = localX < 0xac + wide ? 0 : localX < 0xbe + wide ? 1 : 2;
        drawBackground(row);
        sample(0xf);
        return;
      }
      if (globalX() <= event->x && event->x <= globalX() + width() && globalY() <= event->y &&
          event->y <= globalY() + height() && mech->variant[state]->stock != 0) {
        if (event->type == 1) drag.dragging = 1;
        else drag.pressed = 1;
        sample(0x35);
        application->showCursor(0);
        application->grab(this);
        drag.x = event->x - 0x10;
        drag.y = event->y - 0x10;
        auto* icon = new DragIcon;
        logFields.dragIcon = icon;
        icon->lObject::init(drag.x, drag.y, 0x20, 0x20, nullptr, nullptr);
        lPort* display = nullptr;
        screen->pane->getDisplayPort(display);
        VFX_pane_copy(display->frame(), 6, row * 0x70 + 0x21, icon->lport()->frame(), 0, 0, -1);
        VFX_line_draw(icon->lport()->frame(), 0, 0, 0x1f, 0, 0, 0xea);
        VFX_line_draw(icon->lport()->frame(), 0, 1, 0, 0x1e, 0, 0xea);
        VFX_line_draw(icon->lport()->frame(), 0x1f, 1, 0x1f, 0x1e, 0, 0xea);
        VFX_line_draw(icon->lport()->frame(), 0, 0x1f, 0x1f, 0x1f, 0, 0xea);
        screen->addChild(icon);
        icon->ShowGUIWindow(-1);
        icon->setDepth(100);
        icon->moveTo(drag.x, drag.y, 0);
        return;
      }
      sample(0x33);
      return;
    }
    case 4:
      if (drag.pressed != 0) return;
      [[fallthrough]];
    case 6: {
      if (drag.dragging != 0 && event->type == 6) return;
      if (application->grabbedObject() == nullptr) return;
      application->showCursor(1);
      application->release();
      drag.pressed = 0;
      drag.dragging = 0;
      dropIcon();
      if (event->type != 6) {
        LogInvScreen* lab = labScreen();
        ScrollPane* list = screen->inventoryPane;
        if (list->globalX() < event->x && event->x < list->globalX() - 0xd + lab->inventoryPane->width() &&
            list->globalY() < event->y && event->y < list->globalY() + lab->inventoryPane->height()) {
        } else {
          ScrollPane* pane = screen->pane;
          if (pane->globalX() < event->x && event->x < pane->globalX() - 0xd + lab->pane->width() && pane->globalY() < event->y &&
              event->y < lab->pane->height() + pane->globalY()) {
            sample(0x34);
            return;
          }
          sample(0x33);
          return;
        }
      }
      PurMechData* v = mech->variant[state];
      if (ResourcePoints < v->cost) {
        sample(0x33);
        message(0x4d);
        return;
      }
      sample(0x34);
      char tonnage[0x100], title[0x100];
      cLoadString(thisInstance, classString(v->tonnage, 40.0f, 60.0f, 80.0f), tonnage, 0xfe);
      globalPurchaseMechBlock = this;
      std::snprintf(title, sizeof title, "%s Ton %s 'Mech", crtFixed(double(v->tonnage), 0).c_str(), tonnage);
      int32_t units = 0x32 - logFields.vehiclesB->count - logFields.mechsB->count - logFields.vehiclesA->count - logFields.mechsA->count;
      if (v->stock < units && v->stock > -1) units = v->stock;
      invBlockDialog(kPurchaseInit, 0, v->cost, units, v->name, title, mask);
      invBlockDialog(kSetPort);
      invBlockDialog(kSetCallback, kMechPurchaseCallback);
      invBlockDialog(kActivate);
      return;
    }
    case 7:
      if (drag.dragging != 0) {
        drag.x = event->x - 0xf;
        drag.y = event->y - 0xf;
        logFields.dragIcon->moveTo(drag.x, drag.y, 0);
      }
      return;
    default: return;
  }
}


// MCX.EXE 2.99.7.2601 @ 0x00722d70 ?init@PurVehicleList@@QAEXXZ
void PurVehicleList::init() {
  head = nullptr;
  count = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00722d80 ?destroy@PurVehicleList@@QAEXXZ
void PurVehicleList::destroy() {
  while (head != nullptr) {
    PurVehicleNode* node = head;
    head = node->next;
    PurVehicleData* data = node->data;
    if (data != nullptr) {
      if (data->name != nullptr) {
        logisticsHeap->free(data->name);
        data->name = nullptr;
      }
      if (data->inventory != nullptr) {
        data->inventory->destroy();
        delete data->inventory;
        data->inventory = nullptr;
      }
      if (data->description != nullptr) {
        logisticsHeap->free(data->description);
        data->description = nullptr;
      }
    }
    if (node->block != nullptr) {
      delete node->block;
      node->block = nullptr;
    }
    delete data;
    heapObjectDelete(logisticsHeap, node);
  }
  head = nullptr;
  count = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00722e60 ?modVehicle@PurVehicleList@@QAEJPADJ@Z
int32_t PurVehicleList::modVehicle(const char* name, int32_t delta) {
  for (int32_t i = 0; i < count; ++i) {
    PurVehicleNode* node = nullptr;
    getVehicleInfo(i, node);
    if (std::strcmp(node->data->file, name) == 0) {
      node->data->stock += delta;
      if (node->data->stock < 0) node->data->stock = 0;
      return 0;
    }
  }
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x007237a0 ?removeVehicle@PurVehicleList@@QAEJE@Z (never called; preserved)
int32_t PurVehicleList::removeVehicle(uint8_t) { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x007237b0 ?getVehicleInfo@PurVehicleList@@QAEJJAAPAVPurVehicle@@@Z
int32_t PurVehicleList::getVehicleInfo(int32_t index, PurVehicleNode*& out) {
  if (count <= index) return -1;
  PurVehicleNode* node = head;
  for (; index > 0; --index) node = node->next;
  out = node;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x007273d0 ?calcVehicleCost@PurVehicle@@QAEXXZ
void PurVehicleNode::calcVehicleCost() {
  PurVehicleData* d = data;
  d->cost = d->points;
  for (LogInventoryItem* item = d->inventory->head; item != nullptr; item = item->next)
    d->cost += master(item->masterId).resourcePoints * item->count;
}

// MCX.EXE 2.99.7.2601 @ 0x00727410 ?loadDescription@PurVehicleData@@QAEXJ@Z
void PurVehicleData::loadDescription(int32_t index) {
  if (index < 0 || description != nullptr) return;
  auto* file = new FitIniFile;
  char buffer[1024];
  std::snprintf(buffer, sizeof buffer, "%s%s", objectPath, objectDesc);
  uint32_t result = uint32_t(file->open(buffer, READ, 0x32));
  Assert(result == 0, result, "Could not open description file", nullptr);
  std::snprintf(buffer, sizeof buffer, "Desc%d", descIndex);
  if (file->seekBlock(buffer) == 0) {
    result = uint32_t(file->readIdString("DescString", buffer, 0x3ff));
    Assert(result == 0 || result == 0xfada0003, result, "Could not read description string", nullptr);
    const size_t length = std::strlen(buffer);
    char* text = static_cast<char*>(logisticsHeap->malloc(uint32_t(length + 4 + 1)));
    description = text;
    std::snprintf(text, length + 5, "%%fc4%s", buffer);
    text[length + 4] = 0;
  }
  delete file;
}

// MCX.EXE 2.99.7.2601 @ 0x00722f00 ?addVehicle@PurVehicleList@@QAEJPADJ@Z
int32_t PurVehicleList::addVehicle(const char* name, int32_t stock) {
  FullPathFileName path;
  path.init(profilePath, name, ".fit");
  auto* file = new FitIniFile;
  Assert(file != nullptr, 0, " no RAM for scenario file ", nullptr);
  if (file->open(path.fullName, READ, 0x32) != 0) {
    path.init(profilePath, name, ".fit");
    if (file->open(path.fullName, READ, 0x32) != 0) {
      path.init(saveTempPath, name, ".fit");
      const uint32_t opened = uint32_t(file->open(path.fullName, READ, 0x32));
      Assert(opened == 0, opened, " could not open vehicle file in scenario ", nullptr);
    }
  }
  auto* node = static_cast<PurVehicleNode*>(heapObjectNew(logisticsHeap, sizeof(PurVehicleNode), 0xc));
  Assert(node != nullptr, 0, "Not enough memory for LogVehicle", nullptr);
  std::memset(static_cast<void*>(node), 0, sizeof(PurVehicleNode));
  auto* data = new PurVehicleData;
  std::memset(static_cast<void*>(data), 0, sizeof(PurVehicleData));
  node->data = data;
  uint32_t result = 0;
  if (file->seekBlock("General") != 0) {
    // FIX (A): docs/fixes.md (PurVehicleList)
    file->seek(0, 0);
    int32_t records = file->readLong();
    uint8_t scratch[0xd0];
    uint8_t text[0x100];
    for (; records > 0 && file->eof() == 0; --records) {
      file->read(scratch, 0xd0);
      int32_t length = 0;
      do {
        text[length] = file->readByte();
        if (text[length] == 0) break;
        ++length;
      } while (length < 0x100);
      char* copy = static_cast<char*>(logisticsHeap->malloc(uint32_t(length + 1)));
      data->name = copy;
      Assert(copy != nullptr, 0, "Not enough memory for LogVehicle name", nullptr);
      std::memcpy(copy, text, size_t(length));
      copy[length] = 0;
      length = 0;
      do {
        text[length] = file->readByte();
        if (text[length] == 0) break;
        ++length;
      } while (length < 0x100);
    }
    return 0;
  }
  result = uint32_t(file->seekBlock("Header"));
  if (result != 0) Assert(0, result, "Could not find Header block in vehicle file", nullptr);
  char fileType[0x80];
  result = uint32_t(file->readIdString("FileType", fileType, 0x7f));
  Assert(result == 0, result, "Could not read filetype in vehicle file", nullptr);
  Assert(std::strcmp(fileType, "GroundVehicleProfile") == 0, 0, "File is not a vehicle file", nullptr);
  result = uint32_t(file->seekBlock("General"));
  Assert(result == 0, result, "Could not find General block in vehicle file", nullptr);
  result = uint32_t(file->readIdLong("NameIndex", data->nameIndex));
  Assert(result == 0, result, "Could not read nameIndex in vehicle profile", nullptr);
  result = uint32_t(file->readIdFloat("CurTonnage", data->tonnage));
  Assert(result == 0, result, "Could not read CurTonnage in vehicle file", nullptr);
  if (file->readIdLong("ResourcePoints", data->points) != 0) data->points = 100;
  data->descIndex = -1;
  data->description = nullptr;
  file->readIdLong("DescIndex", data->descIndex);
  data->loadDescription(data->descIndex);
  char text[0x80];
  cLoadString(thisInstance, uint32_t(data->descIndex + 700), text, 0x7f);
  data->name = heapCopy(text);
  result = uint32_t(file->seekBlock("Engine"));
  Assert(result == 0, result, "Could not find engine block in vehicle file", nullptr);
  result = uint32_t(file->readIdUChar("MaxMoveSpeed", data->maxMoveSpeed));
  Assert(result == 0, result, "Could not read MaxMoveSpeed in vehicle file", nullptr);
  result = uint32_t(file->seekBlock("Armor"));
  Assert(result == 0, result, "Could not find armor block in vehicle file", nullptr);
  result = uint32_t(file->readIdFloat("Tonnage", data->armorTonnage));
  Assert(result == 0, result, "Could not read Tonnage in vehicle file", nullptr);
  result = uint32_t(file->seekBlock("InventoryInfo"));
  Assert(result == 0, result, "Could not find InventoryInfo block in vehicle file", nullptr);
  result = uint32_t(file->readIdUChar("NumOther", data->numOther));
  Assert(result == 0, result, "Could not read NumOther in vehicle file", nullptr);
  result = uint32_t(file->readIdUChar("NumWeapons", data->numWeapons));
  Assert(result == 0, result, "Could not read NumWeapons in vehicle file", nullptr);
  result = uint32_t(file->readIdUChar("NumAmmo", data->numAmmo));
  Assert(result == 0, result, "Could not read NumAmmo in vehicle file", nullptr);
  data->inventory = new InventoryList;
  Assert(data->inventory != nullptr, result, "invalid vehicle file: no inventory", nullptr);
  const int32_t others = data->numOther;
  const int32_t weaponsEnd = data->numWeapons + others;
  int32_t item = 0;
  char block[0x80];
  uint8_t masterId = 0;
  for (; item < others; ++item) {
    std::snprintf(block, sizeof block, "Item:%d", item);
    result = uint32_t(file->seekBlock(block));
    Assert(result == 0, result, "Could not find 'other' inventory block in vehicle file", nullptr);
    result = uint32_t(file->readIdUChar("MasterID", masterId));
    Assert(result == 0, result, "Could not read MasterID in 'other' inventory block in vehicle file", nullptr);
    LogInventoryStat* stat = data->inventory->createStat(uint8_t(item), 0, 0, 0, 0, 1, 0xff);
    data->inventory->addItem(masterId, stat, -1);
  }
  for (; item < weaponsEnd; ++item) {
    std::snprintf(block, sizeof block, "Item:%d", item);
    result = uint32_t(file->seekBlock(block));
    Assert(result == 0, result, "Could not find 'weapon' inventory block in vehicle file", nullptr);
    result = uint32_t(file->readIdUChar("MasterID", masterId));
    Assert(result == 0, result, "Could not read MasterID in 'weapon' inventory block in vehicle file", nullptr);
    uint8_t faces = 0;
    result = uint32_t(file->readIdUChar("FacesForward", faces));
    Assert(result == 0, result, "Could not read FacesForward in 'weapon' inventory block in vehicle file", nullptr);
    LogInventoryStat* stat = data->inventory->createStat(uint8_t(item), 0, 0, faces, 0, 1, 0xff);
    data->inventory->addItem(masterId, stat, -1);
  }
  for (; item < others + data->numAmmo + data->numWeapons; ++item) {
    std::snprintf(block, sizeof block, "Item:%d", item);
    result = uint32_t(file->seekBlock(block));
    Assert(result == 0, result, "Could not find 'ammo' inventory block in vehicle file", nullptr);
    result = uint32_t(file->readIdUChar("MasterID", masterId));
    Assert(result == 0, result, "Could not read MasterID in 'ammo' inventory block in vehicle file", nullptr);
    int32_t amount = 0;
    if (file->readIdLong("Amount", amount) != 0) {
      uint8_t byteAmount = 0;
      result = uint32_t(file->readIdUChar("Amount", byteAmount));
      Assert(result == 0, result, "Could not read amount in 'ammo' inventory block in vehicle file", nullptr);
      amount = byteAmount;
    }
    LogInventoryStat* stat = data->inventory->createStat(uint8_t(item), 0, 0, 0, 0, int16_t(amount), 0xff);
    data->inventory->addItem(masterId, stat, -1);
  }
  data->stock = stock;
  std::strncpy(data->file, name, 9);
  auto* vehicleBlock = new VehiclePurchaseBlock;
  node->block = vehicleBlock;
  vehicleBlock->init(node);
  node->calcVehicleCost();
  PurVehicleNode* at = head;
  PurVehicleNode* before = nullptr;
  if (at == nullptr) {
    head = node;
  } else {
    do {
      if (node->data->tonnage <= at->data->tonnage) break;
      before = at;
      at = at->next;
    } while (at != nullptr);
    if (before == nullptr) head = node;
    else before->next = node;
  }
  node->next = at;
  ++count;
  file->close();
  delete file;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x007237f0 ?init@VehiclePurchaseBlock@@QAEXPAVPurVehicle@@@Z
void VehiclePurchaseBlock::init(PurVehicleNode* node) {
  picture = nullptr;
  vehicle = node;
  lObject::init(0, 0, 0x19a + upgrades::widescreen::panelExtra(), 0x70, nullptr, logFields.purchaseScreen->lport());  // UPGRADE (widescreen): docs/widescreen-screens.md
  PurVehicleData* d = vehicle->data;
  nameIndex = d->nameIndex;
  char text[0x100];
  cLoadString(thisInstance, classString(d->tonnage, 40.0f, 60.0f, 80.0f), text, 0xf);
  weightClass = heapCopy(text);
  const float tons = d->armorTonnage;
  uint32_t id = tons > 2.0f ? (tons > 7.0f ? (tons > 12.0f ? (tons > 17.0f ? 0x66 : 0x51) : 0x65) : 0x4f) : 100;
  cLoadString(thisInstance, id, text, 0xf);
  armorClass = heapCopy(text);
}

// MCX.EXE 2.99.7.2601 @ 0x00723a10 ?destroy@VehiclePurchaseBlock@@UAEXXZ
void VehiclePurchaseBlock::destroy() {
  lportValue = nullptr;
  vehicle = nullptr;
  logisticsHeap->free(weightClass);
  weightClass = nullptr;
  logisticsHeap->free(armorClass);
  armorClass = nullptr;
  if (picture != nullptr) {
    picture->destroy();
    delete picture;
    picture = nullptr;
  }
  lObject::destroy();
}


// MCX.EXE 2.99.7.2601 @ 0x00724270 ?drawBackground@VehiclePurchaseBlock@@QAEXJ@Z
void VehiclePurchaseBlock::drawBackground(int32_t atRow) {
  char text[0x100];
  const int32_t wide = upgrades::widescreen::panelExtra();  // UPGRADE (widescreen): docs/widescreen-screens.md
  LogInvScreen* screen = logFields.purchaseScreen;
  lPort* temp = newPort();
  lPort* work = newPort();
  lportValue = work;
  work->init(screen->infoPort[3]->width(), screen->infoPort[3]->height(), 1);
  screen->infoPort[3]->copyTo(work->frame(), 0, 0, 0);
  char label[0x100];
  cLoadString(thisInstance, 0x6e, label, 0xfe);
  PurVehicleData* d = vehicle->data;
  std::snprintf(text, sizeof text, "%s %s", crtFixed(double(d->tonnage), 0).c_str(), label);
  aFont::writeString(guiFonts.yellowDropFont, work->frame(), 0x52, 0x24, reinterpret_cast<uint8_t*>(text), -1);
  aFont::writeString(guiFonts.yellowDropFont, work->frame(), 0x52, 0x2d, reinterpret_cast<uint8_t*>(weightClass), -1);
  aFont::writeString(guiFonts.yellowDropFont, work->frame(), 0xa7 + wide, 0x24, reinterpret_cast<uint8_t*>(armorClass), -1);
  std::snprintf(text, sizeof text, "%d m/s", int32_t(d->maxMoveSpeed));
  aFont::writeString(guiFonts.yellowDropFont, work->frame(), 0x52, 0x36, reinterpret_cast<uint8_t*>(text), -1);
  // FIX (A): docs/fixes.md (VehiclePurchaseBlock): the original's three index arrays hold 49 entries.
  int32_t shorts[256], mediums[256], longs[256];
  int32_t shortCount = 0, mediumCount = 0, longCount = 0;
  InventoryList* list = d->inventory;
  int32_t position = 0;
  for (LogInventoryItem* item = list->head; item != nullptr; item = item->next, ++position) {
    const MasterComponent& m = master(item->masterId);
    if (m.form == 7 || m.form == 8 || m.form == 9 || m.form == 6) {
      if (!(m.weapon.range[3] >= 76.0f)) {
        if (shortCount < 256) shorts[shortCount++] = position;
      } else if (!(m.weapon.range[3] >= 151.0f)) {
        if (mediumCount < 256) mediums[mediumCount++] = position;
      } else {
        if (longCount < 256) longs[longCount++] = position;
      }
    }
  }
  int32_t line = 0;
  const auto writeItem = [&](const LogInventoryItem* item) {
    std::snprintf(text, sizeof text, "%d %s", item->count, item->name);
    const int32_t y = (guiFonts.greenFont->height() + 1) * line + 4;
    aFont::writeString(guiFonts.greenFont, work->frame(), 0x14a + wide, y, reinterpret_cast<uint8_t*>(text), -1);
    ++line;
  };
  for (int32_t i = 0; i < shortCount; ++i) writeItem(list->getItemInfo(shorts[i]));
  for (int32_t i = 0; i < mediumCount; ++i) writeItem(list->getItemInfo(mediums[i]));
  for (int32_t i = 0; i < longCount; ++i) writeItem(list->getItemInfo(longs[i]));
  for (LogInventoryItem* item = list->head; item != nullptr; item = item->next) {
    const int32_t form = master(item->masterId).form;
    if (form == 2 || form == 0x10 || form == 0x11) writeItem(item);
  }
  if (d->stock == 0) {
    const int32_t index = d->nameIndex;
    std::snprintf(text, sizeof text, "%slogart\\lspfdv%02d.tga", artPath, index);
    temp->init(text);
    temp->copyTo(work->frame(), 5, 4, 1);
    temp->destroy();
    temp->init(0x4b, 100, 1);
    VFX_pane_wipe(temp->frame(), 0x10);
    temp->copyTo(work->frame(), 0xed + wide, 6, -1);
    AG_shape_draw(work->frame(), logFields.shapes570[index], 6, 0xed + wide, 6);
    aFont::writeString(guiFonts.yellowDropFont, work->frame(), 0x25, 0x12, reinterpret_cast<uint8_t*>(const_cast<char*>("0")), -1);
  } else {
    const int32_t index = d->nameIndex;
    std::snprintf(text, sizeof text, "%slogart\\lspflv%02d.tga", artPath, index);
    temp->init(text);
    temp->copyTo(work->frame(), 5, 4, 1);
    if (picture != nullptr) {
      picture->destroy();
      delete picture;
    }
    lPort* shape = newPort();
    picture = shape;
    shape->init(0x4b, 100, 1);
    VFX_pane_wipe(shape->frame(), 0x10);
    VFX_shape_lookaside(logFields.lookasideInternal[0]);
    for (int32_t i = 0; i < 5; ++i)
      VFX_shape_translate_draw(shape->frame(), static_cast<const uint8_t*>(logFields.shapes570[index]), i, 0, 0);
    shape->copyTo(work->frame(), 0xed + wide, 6, 1);
    shape->destroy();
    delete shape;
    lPort* body = newPort();
    picture = body;
    body->init(0x1e, 0x1e, 1);
    VFX_pane_wipe(body->frame(), 0x10);
    for (int32_t i = 0; i < 5; ++i) {
      AG_shape_draw(work->frame(), logFields.vehicleShapes[index], i, 9, 0x22);
      AG_shape_draw(body->frame(), logFields.vehicleShapes[index], i, 4, 0);
    }
    if (d->stock < 1) {
      cLoadString(thisInstance, 0x385, text, 0xfe);
      aFont::writeString(guiFonts.yellowDropFont, work->frame(), 0x25, 0x12, reinterpret_cast<uint8_t*>(text), -1);
    } else {
      std::snprintf(text, sizeof text, "%d", d->stock);
      aFont::writeString(guiFonts.yellowDropFont, work->frame(), 0x25, 0x12, reinterpret_cast<uint8_t*>(text), -1);
    }
  }
  std::snprintf(text, sizeof text, "%d", d->cost);
  aFont::writeString(guiFonts.yellowDropFont, work->frame(), 0x52, 0x12, reinterpret_cast<uint8_t*>(text), -1);
  if (d->description != nullptr) {
    temp->destroy();
    temp->init(0xc6 + wide, 0x26, 1);
    VFX_pane_wipe(temp->frame(), 0xff);
    d->description[3] = '9';
    application->smuti.process(reinterpret_cast<uint8_t*>(d->description), temp, 0, 0);
    temp->copyTo(work->frame(), 6, 0x43, 1);
  }
  VFX_pane_copy(work->frame(), 0, 0, screen->vehiclePort->frame(), 0, height() * atRow, -1);
  freePort(temp);
  freePort(work);
}

// MCX.EXE 2.99.7.2601 @ 0x00723aa0 ?handleEvent@VehiclePurchaseBlock@@UAEXPAVaEvent@@@Z
void VehiclePurchaseBlock::handleEvent(aEvent* event) {
  VehiclePurchaseDrag& drag = vehiclePurchaseDrag;
  const int32_t localX = event->x - globalX();
  const int32_t localY = event->y - globalY();
  const int32_t wide = upgrades::widescreen::panelExtra();  // UPGRADE (widescreen): docs/widescreen-screens.md
  if (logFields.currentScreen == logFields.labScreen) return;
  LogInvScreen* screen = logFields.purchaseScreen;
  const auto sample = [](uint32_t id) { logGenHooks.playSample(id); };
  if (parent != nullptr && drag.dragging == 0 && drag.pressed == 0 && (event->type == 8 || event->type == 9)) {
    parent->handleEvent(event);
    return;
  }
  const auto message = [&](uint32_t id) {
    char text[0x100];
    cLoadString(thisInstance, id, text, 0xfe);
    invBlockDialog(kText, 0, 0, 0, text);
    invBlockDialog(kTwoButton, 0);
    invBlockDialog(kClearRoutine);
    invBlockDialog(kOkButton);
    invBlockDialog(kReusableActivate);
  };
  const int32_t type = event->type;
  switch (type) {
    case 1:
      if (drag.pressed != 0) return;
      [[fallthrough]];
    case 3: {
      if ((drag.dragging != 0 && type == 3) ||
          (purchaseBlockHooks.checkMaxUnits != nullptr ? purchaseBlockHooks.checkMaxUnits() : checkMaxUnits()) != 0)
        return;
      if (((localX < 0x94 + wide || localX > 0xc9 + wide) || (localY < 5 || localY > 0x15)) && globalX() <= event->x &&
          event->x <= globalX() + width() && globalY() <= event->y && event->y <= globalY() + height() &&
          vehicle->data->stock != 0) {
        if (type == 1) drag.dragging = 1;
        else drag.pressed = 1;
        sample(0x35);
        application->showCursor(0);
        application->grab(this);
        drag.x = event->x - 0x10;
        drag.y = event->y - 0x10;
        auto* icon = new DragIcon;
        logFields.dragIcon = icon;
        icon->lObject::init(drag.x, drag.y, 0x20, 0x20, nullptr, nullptr);
        lPort* display = nullptr;
        screen->pane->getDisplayPort(display);
        VFX_pane_copy(display->frame(), 6, row * 0x70 + 0x21, icon->lport()->frame(), 0, 0, -1);
        VFX_line_draw(icon->lport()->frame(), 0, 0, 0x1f, 0, 0, 0xea);
        VFX_line_draw(icon->lport()->frame(), 0, 1, 0, 0x1e, 0, 0xea);
        VFX_line_draw(icon->lport()->frame(), 0x1f, 1, 0x1f, 0x1e, 0, 0xea);
        VFX_line_draw(icon->lport()->frame(), 0, 0x1f, 0x1f, 0x1f, 0, 0xea);
        screen->addChild(icon);
        icon->ShowGUIWindow(-1);
        icon->setDepth(100);
        icon->moveTo(drag.x, drag.y, 0);
        return;
      }
      break;
    }
    case 4:
      if (drag.pressed != 0) return;
      [[fallthrough]];
    case 6: {
      if (drag.dragging != 0 && type == 6) return;
      drag.pressed = 0;
      if (application->grabbedObject() == nullptr) return;
      application->release();
      application->showCursor(1);
      drag.dragging = 0;
      if (logFields.dragIcon != nullptr) delete logFields.dragIcon;
      logFields.dragIcon = nullptr;
      bool buy = type == 6;
      if (!buy) {
        LogInvScreen* lab = labScreen();
        ScrollPane* list = screen->inventoryPane;
        if (list->globalX() < event->x && event->x < list->globalX() - 0xd + lab->inventoryPane->width() &&
            list->globalY() < event->y && event->y < lab->inventoryPane->height() + list->globalY()) {
          buy = true;
        } else {
          ScrollPane* pane = screen->pane;
          if (pane->globalX() < event->x && event->x < pane->globalX() - 0xd + lab->pane->width() && pane->globalY() < event->y &&
              event->y < lab->pane->height() + pane->globalY()) {
            sample(0x34);
            return;
          }
        }
      }
      if (!buy) break;
      PurVehicleData* d = vehicle->data;
      if (ResourcePoints < d->cost) {
        sample(0x33);
        message(0x4d);
        return;
      }
      sample(0x34);
      int32_t units = 0x32 - logFields.vehiclesB->count - logFields.mechsB->count - logFields.vehiclesA->count - logFields.mechsA->count;
      if (d->stock < units && d->stock > -1) units = d->stock;
      globalVehiclePurchaseBlock = this;
      invBlockDialog(kPurchaseInit, 6, d->cost, units, d->name, nullptr, picture);
      invBlockDialog(kSetPort);
      invBlockDialog(kSetCallback, kVehiclePurchaseCallback);
      invBlockDialog(kActivate);
      return;
    }
    case 7:
      if (drag.dragging != 0) {
        drag.y = event->y - 0xf;
        drag.x = event->x - 0xf;
        logFields.dragIcon->moveTo(drag.x, drag.y, 0);
        return;
      }
      if (event->key == 0) {
        char text[0x100];
        cLoadString(thisInstance, 0x30, text, 0xfe);
        logFields.ticker->setString(text);
      }
      return;
    default: return;
  }
  sample(0x33);
}

// MCX.EXE 2.99.7.2601 @ 0x0071faf0 (operator new(8) and PurMechList::PurMechList): the CampaignHooks default
PurMechList* campaignNewMechList() { return new PurMechList; }
// MCX.EXE 2.99.7.2601 @ 0x0071fb10: the CampaignHooks default
void campaignDestroyMechList(PurMechList* list) { list->destroy(); }
// MCX.EXE 2.99.7.2601 @ 0x0071fb10 and operator delete: the CampaignHooks default
void campaignDeleteMechList(PurMechList* list) {
  list->destroy();
  delete list;
}
// MCX.EXE 2.99.7.2601 @ 0x0071fb00: the CampaignHooks default
void campaignInitMechList(PurMechList* list) { list->init(); }
// MCX.EXE 2.99.7.2601 @ 0x007209e0: the CampaignHooks default
void campaignAddPurMech(PurMechList* list, const char* a, int32_t aCount, const char* j, int32_t jCount, const char* w,
                        int32_t wCount) {
  list->addMech(a, aCount, j, jCount, w, wCount);
}
// MCX.EXE 2.99.7.2601 @ 0x00720b40: the CampaignHooks default
void campaignModPurMech(PurMechList* list, const char* a, int32_t aCount, int32_t jCount, int32_t wCount) {
  list->modMech(a, aCount, jCount, wCount);
}
// MCX.EXE 2.99.7.2601 @ 0x00720c80 (PurMechList::getMechCount): the LogBridgeHooks default
int32_t bridgeMechCount() { return logFields.purchaseMechs->getMechCount(); }
// MCX.EXE 2.99.7.2601 @ 0x00720c50 (PurMechList::getMechInfo): the LogBridgeHooks default
void bridgeMechInfo(int32_t index, PurMechRow* row) {
  PurMechNode* node = nullptr;
  logFields.purchaseMechs->getMechInfo(index, node);
  for (int32_t i = 0; i < 3; ++i) {
    row->file[i] = node->variant[i]->file;
    row->available[i] = node->variant[i]->stock;
  }
}
// MCX.EXE 2.99.7.2601 @ 0x00722d60 (operator new(8) and PurVehicleList::PurVehicleList): the CampaignHooks default
PurVehicleList* campaignNewVehicleList() { return new PurVehicleList; }
// MCX.EXE 2.99.7.2601 @ 0x00722d80: the CampaignHooks default
void campaignDestroyVehicleList(PurVehicleList* list) { list->destroy(); }
// MCX.EXE 2.99.7.2601 @ 0x00722d80 and operator delete: the CampaignHooks default
void campaignDeleteVehicleList(PurVehicleList* list) {
  list->destroy();
  delete list;
}
// MCX.EXE 2.99.7.2601 @ 0x00722d70: the CampaignHooks default
void campaignInitVehicleList(PurVehicleList* list) { list->init(); }
// MCX.EXE 2.99.7.2601 @ 0x00722f00: the CampaignHooks default
void campaignAddPurVehicle(PurVehicleList* list, const char* name, int32_t count) { list->addVehicle(name, count); }
// MCX.EXE 2.99.7.2601 @ 0x00722e60: the CampaignHooks default
void campaignModPurVehicle(PurVehicleList* list, const char* name, int32_t count) { list->modVehicle(name, count); }
// MCX.EXE 2.99.7.2601 @ 0x007237e0 (PurVehicleList::getVehicleCount): the LogBridgeHooks default
int32_t bridgeVehicleCount() { return logFields.purchaseVehicles->getVehicleCount(); }
// MCX.EXE 2.99.7.2601 @ 0x007237b0 (PurVehicleList::getVehicleInfo): the LogBridgeHooks default
void bridgeVehicleInfo(int32_t index, PurVehicleRow* row) {
  PurVehicleNode* node = nullptr;
  logFields.purchaseVehicles->getVehicleInfo(index, node);
  row->file = node->data->file;
  row->available = node->data->stock;
}

PilotPurchaseDrag pilotPurchaseDrag;
PilotPurchaseBlock* globalPilotPurchaseBlock = nullptr;
CompPurchaseDrag compPurchaseDrag;
LogInventoryItem* globalCompPurchaseItem = nullptr;

namespace {
using namespace InvDialog;
enum { kAddWarrior = 1, kReorder, kCreatePilotInv, kSetUpPilotInv, kRemovePilot, kSetUpPilotPurchase, kSetScrollPos, kCreateCompInv, kSetUpCompInv, kCompInvDraw,
       kAddMech, kReorderMechs, kCreateMechInv, kSetUpMechInv, kMechDraw, kAddVehicle, kReorderVehicles, kCreateVhclInv, kSetUpVhclInv, kVehicleDraw };

void dialog(int32_t what, int32_t a = 0, int32_t b = 0, int32_t c = 0, const char* s1 = nullptr, const char* s2 = nullptr,
            lPort* port = nullptr) {
  if (purchaseBlockHooks.dialog != nullptr) {
    purchaseBlockHooks.dialog(what, a, b, c, s1, s2, port);
    return;
  }
  auto* purchase = static_cast<PurchaseDlg*>(logFields.lobbyScreen);
  ReusableDialog* reusable = logFields.reusableDialog;
  switch (what) {
    case kPurchaseInit: purchase->init(a, b, c, s1, s2, port); break;
    case kSetPort: purchase->setPort(static_cast<lObject*>(logFields.currentScreen)->lport()); break;
    case kSetCallback: purchase->setCallback(a == 4 ? CompPurchaseCallback : PilotPurchaseCallback); break;
    case kActivate: purchase->activate(); break;
    case kText: reusable->setText(s1); break;
    case kTwoButton: reusable->setTwoButton(a); break;
    case kClearRoutine: reusable->callbackRoutine = nullptr; break;
    case kOkButton: {
      lButton* button = reusable->button1;
      button->setUpPicture("bh_okay.tga");
      button->setDownPicture("bg_okay.tga");
      button->disabled = 0;
      button->draw();
      break;
    }
    case kReusableActivate: reusable->activate(); break;
    default: break;
  }
}

void screenCall(int32_t what, int32_t a = 0, float f = 0.0f, const char* text = nullptr, void* block = nullptr) {
  if (purchaseBlockHooks.calls != nullptr) {
    purchaseBlockHooks.calls(what, a, f, text);
    return;
  }
  LogInvScreen* screen = logFields.purchaseScreen;
  switch (what) {
    case kAddWarrior: logFields.warriorsA->addWarrior(text, a); break;
    case kReorder: {
      Logistics log;
      log.reorderWarriors();
      break;
    }
    case kCreatePilotInv: screen->createPilotInvBlock(); break;
    case kSetUpPilotInv: screen->setUpPilotInv(1, 1); break;
    case kRemovePilot: screen->removePilot(a); break;
    case kSetUpPilotPurchase: screen->setUpPilotPurchase(); break;
    case kSetScrollPos: screen->pane->setScrollPos(f); break;
    case kCreateCompInv: screen->createCompInvBlock(); break;
    case kSetUpCompInv: screen->setUpCompInv(0, 1); break;
    case kCompInvDraw: static_cast<CompInventoryBlock*>(block)->drawBackground(); break;
    case kAddMech: logFields.mechsA->addMech(text, 0, 1, 1); break;
    case kReorderMechs: {
      Logistics log;
      log.reorderMechs();
      break;
    }
    case kCreateMechInv: screen->createMechInvBlock(); break;
    case kSetUpMechInv: screen->setUpMechInv(1, 1); break;
    case kMechDraw: static_cast<MechPurchaseBlock*>(block)->drawBackground(a); break;
    case kAddVehicle: logFields.vehiclesA->addVehicle(text, 0, 1, 1); break;
    case kReorderVehicles: {
      Logistics log;
      log.reorderVehicles();
      break;
    }
    case kCreateVhclInv: screen->createVhclInvBlock(); break;
    case kSetUpVhclInv: screen->setUpVhclInv(1, 1); break;
    case kVehicleDraw: static_cast<VehiclePurchaseBlock*>(block)->drawBackground(a); break;
    default: break;
  }
}

void speakPilot(const char* audio, int32_t packet) {
  if (invBlockHooks.playPilotSpeech != nullptr)
    invBlockHooks.playPilotSpeech(audio, packet);
  else
    soundSystem->playPilotSpeech(audio, packet);
}
}

namespace {
int32_t unitCount() {
  return logFields.vehiclesB->count + logFields.mechsB->count + logFields.vehiclesA->count + logFields.mechsA->count;
}

void unitsDialog(const char* text) {
  dialog(kText, 0, 0, 0, text);
  dialog(kTwoButton, 0);
  dialog(kClearRoutine);
  dialog(kOkButton);
  dialog(kReusableActivate);
}
}

// MCX.EXE 2.99.7.2601 @ 0x0071f3f0 checkMaxUnits
int32_t checkMaxUnits() {
  if (0x31 < unitCount()) {
    logGenHooks.playSample(0x33);
    char text[256];
    cLoadString(thisInstance, 0x374, text, 0xfe);
    unitsDialog(text);
    return 1;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0071f520 checkNumUnits
void checkNumUnits() {
  const int32_t units = unitCount();
  if (0x27 < units) {
    char text[256], format[256];
    if (units == 0x32) {
      cLoadString(thisInstance, 0x374, text, 0xfe);
    } else {
      cLoadString(thisInstance, 0x372, format, 0xfe);
      std::snprintf(text, sizeof text, format, units, 0x32);
    }
    logGenHooks.playSample(0x33);
    unitsDialog(text);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0071f670 ?MechPurchaseCallback@@YAXHJ@Z
void MechPurchaseCallback(int32_t bought, int32_t count) {
  if (bought == 0 || globalPurchaseMechBlock == nullptr || count == 0) return;
  PurMechData* variant = globalPurchaseMechBlock->mech->variant[globalPurchaseMechBlock->state];
  for (int32_t left = count; 0 < left; --left) screenCall(kAddMech, 0, 0.0f, variant->file);
  screenCall(kReorderMechs);
  screenCall(kCreateMechInv);
  screenCall(kSetUpMechInv);
  variant = globalPurchaseMechBlock->mech->variant[globalPurchaseMechBlock->state];
  variant->stock = variant->stock - count;
  screenCall(kMechDraw, globalPurchaseMechBlock->row, 0.0f, nullptr, globalPurchaseMechBlock);
  ResourcePoints = ResourcePoints - static_cast<PurchaseDlg*>(logFields.lobbyScreen)->price * count;
  checkNumUnits();
}

// MCX.EXE 2.99.7.2601 @ 0x0071fa30 ?VehiclePurchaseCallback@@YAXHJ@Z
void VehiclePurchaseCallback(int32_t bought, int32_t count) {
  if (bought == 0) return;
  PurVehicleData* vehicle = globalVehiclePurchaseBlock->vehicle->data;
  for (int32_t left = count; 0 < left; --left) screenCall(kAddVehicle, 0, 0.0f, vehicle->file);
  screenCall(kReorderVehicles);
  screenCall(kCreateVhclInv);
  screenCall(kSetUpVhclInv);
  vehicle->stock = vehicle->stock - count;
  screenCall(kVehicleDraw, globalVehiclePurchaseBlock->row, 0.0f, nullptr, globalVehiclePurchaseBlock);
  ResourcePoints = ResourcePoints - static_cast<PurchaseDlg*>(logFields.lobbyScreen)->price * count;
  checkNumUnits();
}

// MCX.EXE 2.99.7.2601 @ 0x00725cd0 ?init@PilotPurchaseBlock@@QAEXPAVPurPilotData@@@Z
void PilotPurchaseBlock::init(PurPilotData* data) {
  pilot = data;
  lObject::init(0, 0, 0x19a + upgrades::widescreen::panelExtra(), 0x70, nullptr, logFields.purchaseScreen->lport());  // UPGRADE (widescreen): docs/widescreen-screens.md
}

// MCX.EXE 2.99.7.2601 @ 0x00725d10 ?destroy@PilotPurchaseBlock@@UAEXXZ
void PilotPurchaseBlock::destroy() {
  pilot = nullptr;
  lObject::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x007271a0 ?calcRank@PurPilotData@@QAEXXZ
void PurPilotData::calcRank() {
  double weighted = double(float(int32_t(piloting))) * double(SkillWeightings[0]);
  weighted = weighted + double(float(int32_t(jumping))) * double(SkillWeightings[1]);
  weighted = weighted + double(float(int32_t(sensors))) * double(SkillWeightings[2]);
  weighted = weighted + double(float(int32_t(gunnery))) * double(SkillWeightings[3]);
  double total = double(SkillWeightings[3]) + double(SkillWeightings[2]);
  total = total + double(SkillWeightings[1]);
  total = total + double(SkillWeightings[0]);
  const float average = float(weighted / total);
  for (int32_t i = 0; i < 4; ++i) {
    if (x87Below(double(average), double(WarriorRankScale[i]))) {
      rank = i;
      return;
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00727250 ?loadDescription@PurPilotData@@QAEXJ@Z
void PurPilotData::loadDescription(int32_t index) {
  if (-1 < index && description == nullptr) {
    auto* file = new FitIniFile;
    char buffer[1024];
    std::snprintf(buffer, sizeof buffer, "%s%s", objectPath, objectDesc);
    uint32_t result = uint32_t(file->open(buffer, READ, 0x32));
    Assert(result == 0, result, "Could not open description file", nullptr);
    std::snprintf(buffer, sizeof buffer, "Desc%d", descIndex);
    if (file->seekBlock(buffer) == 0) {
      result = uint32_t(file->readIdString("DescString", buffer, 0x3ff));
      Assert(result == 0 || result == 0xfada0003, result, "Could not read description string", nullptr);
      const size_t length = std::strlen(buffer);
      char* text = static_cast<char*>(logisticsHeap->malloc(uint32_t(length + 5)));
      description = text;
      std::snprintf(text, length + 5, "%%fc4%s", buffer);
      text[length + 4] = 0;
    }
    delete file;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00726960 ?destroy@PurPilotList@@QAEXXZ
void PurPilotList::destroy() {
  PurPilotData* node = head;
  while (node != nullptr) {
    LogPaneBlock* block = node->block;
    head = node->next;
    if (block != nullptr) {
      delete block;
      node->block = nullptr;
    }
    if (node->description != nullptr) {
      logisticsHeap->free(node->description);
      node->description = nullptr;
    }
    delete node;
    node = head;
  }
  head = nullptr;
  count = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x007269d0 ?addPilot@PurPilotList@@QAEJPADJ@Z
int32_t PurPilotList::addPilot(const char* profile, int32_t status) {
  FullPathFileName path;
  path.init(warriorPath, profile, ".fit");
  auto* file = new FitIniFile;
  Assert(file != nullptr, 0, " no RAM for pilot file ", nullptr);
  if (file->open(path.fullName, READ, 0x32) != 0) {
    path.init(profilePath, profile, ".fit");
    if (file->open(path.fullName, READ, 0x32) != 0) {
      path.init(saveTempPath, profile, ".fit");
      if (file->open(path.fullName, READ, 0x32) != 0) {
        path.init(saveTempPath, profile, nullptr);
        const uint32_t opened = uint32_t(file->open(path.fullName, READ, 0x32));
        Assert(opened == 0, opened, " could not open scenario file ", nullptr);
      }
    }
  }
  auto* data = new PurPilotData{};
  auto* block = new PilotPurchaseBlock;
  data->block = block;
  block->init(data);
  std::strncpy(data->profile, profile, 0xc);
  uint32_t found = uint32_t(file->seekBlock("General"));
  Assert(found == 0, found, " could not find general block in pilot file ", nullptr);
  found = uint32_t(file->readIdLong("NameIndex", data->nameIndex));
  Assert(found == 0, found, "could not read NameIndex in pilot profile", nullptr);
  char callsign[128];
  found = uint32_t(file->readIdString("Callsign", callsign, 0x14));
  Assert(found == 0, found, " could not read callsign in pilot file ", nullptr);
  std::memcpy(data->callsign, callsign, std::strlen(callsign) + 1);
  found = uint32_t(file->readIdString("pilotAudio", data->audio, 0xff));
  Assert(found == 0, found, " Could not find pilotAudio in General Block ", nullptr);
  data->descIndex = -1;
  data->description = nullptr;
  file->readIdLong("DescIndex", data->descIndex);
  data->loadDescription(data->descIndex);
  found = uint32_t(file->seekBlock("Skills"));
  Assert(found == 0, found, " could not find skills block in pilot file ", nullptr);
  found = uint32_t(file->readIdChar("Piloting", data->piloting));
  Assert(found == 0, found, " could not read Piloting in pilot file ", nullptr);
  found = uint32_t(file->readIdChar("Gunnery", data->gunnery));
  Assert(found == 0, found, " could not read Gunnery in pilot file ", nullptr);
  found = uint32_t(file->readIdChar("Jumping", data->jumping));
  Assert(found == 0, found, " could not read Jumping in pilot file ", nullptr);
  found = uint32_t(file->readIdChar("Sensors", data->sensors));
  Assert(found == 0, found, " could not read Sensors in pilot file ", nullptr);
  found = uint32_t(file->seekBlock("Status"));
  Assert(found == 0, found, " could not find status block in pilot file ", nullptr);
  found = uint32_t(file->readIdChar("Wounds", data->wounds));
  Assert(found == 0, found, " could not read Wounds in pilot file ", nullptr);
  data->wounds = char(6 - data->wounds);
  data->rank = 0;
  data->calcRank();
  data->cost = logFields.pilotCost[data->rank];
  data->status = status;
  PurPilotData* previous = nullptr;
  PurPilotData* at = head;
  if (at == nullptr) {
    data->next = nullptr;
  } else {
    PurPilotData* before = nullptr;
    bool stopped = false;
    do {
      previous = at;
      if (data->rank <= at->rank) {
        stopped = true;
        break;
      }
      at = at->next;
      before = previous;
    } while (at != nullptr);
    if (stopped) {
      previous = before;
      while (at != nullptr) {
        if (std::strcmp(at->callsign, data->callsign) >= 0) break;
        before = at;
        at = at->next;
        previous = before;
      }
    }
    data->next = at;
  }
  if (previous != nullptr)
    previous->next = data;
  else
    head = data;
  ++count;
  file->close();
  delete file;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00726ea0 ?removePilot@PurPilotList@@QAEJJ@Z
int32_t PurPilotList::removePilot(int32_t index) {
  const int32_t before = count;
  if (before <= index) return -1;
  PurPilotData* node = head;
  PurPilotData* previous = nullptr;
  for (int32_t left = index; 0 < left; --left) {
    previous = node;
    node = node->next;
  }
  if (previous != nullptr)
    previous->next = node->next;
  else
    head = node->next;
  delete node;
  count = before - 1;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00726f00 ?setPilotStatus@PurPilotList@@QAEXJJ@Z
void PurPilotList::setPilotStatus(int32_t descIndex, int32_t newStatus) {
  PurPilotData* node = head;
  for (int32_t at = 0; at < count; ++at, node = node->next) {
    if (node->descIndex == descIndex) {
      node->status = newStatus;
      return;
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00726f40 ?getPilotInfo@PurPilotList@@QAEJJAAPAVPurPilotData@@@Z
int32_t PurPilotList::getPilotInfo(int32_t index, PurPilotData*& out) {
  if (count <= index) return -1;
  PurPilotData* node = head;
  for (int32_t left = index; 0 < left; --left) node = node->next;
  out = node;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00725d20 ?handleEvent@PilotPurchaseBlock@@UAEXPAVaEvent@@@Z
void PilotPurchaseBlock::handleEvent(aEvent* event) {
  PilotPurchaseDrag& d = pilotPurchaseDrag;
  globalX();
  globalY();
  if (logFields.currentScreen == logFields.labScreen) return;
  if (parent != nullptr && d.leftDown == 0 && d.rightDown == 0 && (event->type == 8 || event->type == 9)) {
    parent->handleEvent(event);
    return;
  }
  LogInvScreen* purchase = logFields.purchaseScreen;
  LogInvScreen* lab = static_cast<LogInvScreen*>(logFields.labScreen);
  const int32_t type = event->type;
  switch (type) {
    case 1:
      if (d.rightDown != 0) return;
      [[fallthrough]];
    case 3: {
      if (d.leftDown != 0) return;
      const int32_t ex = event->x;
      const int32_t ey = event->y;
      if (globalX() <= ex && ex <= globalX() + width() && globalY() <= ey && ey <= globalY() + height()) {
        if (type == 1)
          d.leftDown = 1;
        else
          d.rightDown = 1;
        speakPilot(pilot->audio, 10);
        application->grab(this);
        d.iconY = ey - 0x10;
        d.iconX = ex - 0x10;
        auto* icon = new DragIcon;
        logFields.dragIcon = icon;
        icon->lObject::init(d.iconX, d.iconY, 0x20, 0x20, nullptr, nullptr);
        lPort* shown = nullptr;
        purchase->pane->getDisplayPort(shown);
        VFX_pane_copy(shown->frame(), 6, row * 0x70 + 0x25, logFields.dragIcon->lport()->frame(), 0, 0, -1);
        VFX_line_draw(logFields.dragIcon->lport()->frame(), 0, 0, 0x1f, 0, 0, 0xea);
        VFX_line_draw(logFields.dragIcon->lport()->frame(), 0, 1, 0, 0x1e, 0, 0xea);
        VFX_line_draw(logFields.dragIcon->lport()->frame(), 0x1f, 1, 0x1f, 0x1e, 0, 0xea);
        VFX_line_draw(logFields.dragIcon->lport()->frame(), 0, 0x1f, 0x1f, 0x1f, 0, 0xea);
        purchase->addChild(logFields.dragIcon);
        logFields.dragIcon->ShowGUIWindow(1);
        logFields.dragIcon->setDepth(100);
        logFields.dragIcon->moveTo(d.iconX, d.iconY, 0);
      }
      return;
    }
    case 4:
      if (d.rightDown != 0) return;
      [[fallthrough]];
    case 6: {
      if (d.leftDown != 0 && type == 6) return;
      d.rightDown = 0;
      if (application->grabbedObject() == nullptr) return;
      application->release();
      d.leftDown = 0;
      if (logFields.dragIcon != nullptr) delete logFields.dragIcon;
      logFields.dragIcon = nullptr;
      if (type != 6) {
        const int32_t ex = event->x;
        const int32_t ey = event->y;
        ScrollPane* hereList = purchase->inventoryPane;
        ScrollPane* thereList = lab->inventoryPane;
        bool inside = false;
        if (hereList->globalX() < ex && ex < hereList->globalX() - 0xd + thereList->width() && hereList->globalY() < ey &&
            ey < hereList->globalY() + thereList->height())
          inside = true;
        if (!inside) {
          ScrollPane* hereOwn = purchase->pane;
          ScrollPane* thereOwn = lab->pane;
          if (hereOwn->globalX() < ex && ex < hereOwn->globalX() - 0xd + thereOwn->width() && hereOwn->globalY() < ey &&
              ey < hereOwn->globalY() + thereOwn->height()) {
            logGenHooks.playSample(0x34);
            return;
          }
          logGenHooks.playSample(0x33);
          return;
        }
      }
      if (ResourcePoints < pilot->cost) {
        logGenHooks.playSample(0x33);
        char text[256];
        cLoadString(thisInstance, 0x4d, text, 0xfe);
        dialog(kText, 0, 0, 0, text);
        dialog(kTwoButton, 0);
        dialog(kClearRoutine);
        dialog(kOkButton);
        dialog(kReusableActivate);
        return;
      }
      globalPilotPurchaseBlock = this;
      auto* first = new lPort;
      auto* second = new lPort;
      char path[256];
      std::snprintf(path, sizeof path, "%slogart\\pilot%02d.tga", artPath, pilot->nameIndex);
      first->init(path);
      dialog(kPurchaseInit, 2, pilot->cost, 1, pilot->callsign, nullptr, first);
      first->destroy();
      delete first;
      second->destroy();
      delete second;
      dialog(kSetPort);
      dialog(kSetCallback, 3);
      dialog(kActivate);
      return;
    }
    case 7: {
      if (d.leftDown != 0) {
        d.iconY = event->y - 0xf;
        d.iconX = event->x - 0xf;
        logFields.dragIcon->moveTo(d.iconX, d.iconY, 0);
        return;
      }
      if (event->key == 0) {
        char text[256];
        cLoadString(thisInstance, 0x30, text, 0xfe);
        logFields.ticker->setString(text);
      }
      return;
    }
    default: return;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00726510 ?drawBackground@PilotPurchaseBlock@@QAEXJ@Z
void PilotPurchaseBlock::drawBackground(int32_t atRow) {
  PurPilotData* data = pilot;
  const int32_t wide = upgrades::widescreen::panelExtra();  // UPGRADE (widescreen): docs/widescreen-screens.md
  if (data->wounds == 0) return;
  auto* port = new lPort;
  lportValue = port;
  LogInvScreen* purchase = logFields.purchaseScreen;
  port->init(purchase->infoPort[1]->width(), purchase->infoPort[1]->height(), 1);
  purchase->infoPort[1]->copyTo(port->frame(), 0, 0, 0);
  auto* art = new lPort;
  char text[256];
  std::snprintf(text, sizeof text, "%slogart\\lspflp%02d.tga", artPath, data->nameIndex);
  art->init(text);
  art->copyTo(port->frame(), 5, 4, 1);
  art->destroy();
  std::snprintf(text, sizeof text, "%slogart\\pilot%02d.tga", artPath, data->nameIndex);
  art->init(text);
  art->copyTo(port->frame(), 7, 0x26, 1);
  art->destroy();
  std::snprintf(text, sizeof text, "%d", data->cost);
  aFont::writeString(guiFonts.yellowDropFont, port->frame(), 0x1f, 0x12, reinterpret_cast<uint8_t*>(text), -1);
  switch (data->rank) {
    case 0: cLoadString(thisInstance, 0x70, text, 0xfe); break;
    case 1: cLoadString(thisInstance, 0x71, text, 0xfe); break;
    case 2: cLoadString(thisInstance, 0x72, text, 0xfe); break;
    case 3: cLoadString(thisInstance, 0x73, text, 0xfe); break;
    default: break;
  }
  aFont::writeString(guiFonts.yellowDropFont, port->frame(), 0x9a + wide, 0x2a, reinterpret_cast<uint8_t*>(text), -1);
  Logistics log;
  log.drawPilotSkillBar(int32_t(data->gunnery), 0x54, 0x22, 0, 0x36, 4, port);
  log.drawPilotSkillBar(int32_t(data->piloting), 0x54, 0x2b, 0, 0x36, 4, port);
  log.drawPilotSkillBar(int32_t(data->jumping), 0x54, 0x34, 0, 0x36, 4, port);
  log.drawPilotSkillBar(int32_t(data->sensors), 0x54, 0x3d, 0, 0x36, 4, port);
  int32_t x = 0xe;
  for (int32_t wounds = int32_t(pilot->wounds); 0 < wounds; --wounds) {
    VFX_pixel_write(port->frame(), x, 0x22, 0xcf);
    VFX_pixel_write(port->frame(), x + 1, 0x22, 0xcf);
    VFX_pixel_write(port->frame(), x + 1, 0x23, 0xee);
    VFX_pixel_write(port->frame(), x, 0x23, 0xcf);
    x += 3;
  }
  if (uint8_t* description = reinterpret_cast<uint8_t*>(pilot->description)) {
    art->destroy();
    art->init(0xc6 + wide, 0x25, 1);
    VFX_pane_wipe(art->frame(), 0xff);
    description[3] = 0x39;
    application->smuti.process(description, art, 0, 0);
    art->copyTo(port->frame(), 8, 0x48, 1);
  }
  port->copyTo(purchase->pilotPort->frame(), 0, heightValue * atRow, 1);
  art->destroy();
  delete art;
  port->destroy();
  delete port;
  lportValue = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00724bd0 ?init@CompPurchaseBlock@@QAEXPAU_LogInventoryItem@@@Z
void CompPurchaseBlock::init(LogInventoryItem* data) {
  item = data;
  lObject::init(0, 0, 0x19a + upgrades::widescreen::panelExtra(), 0x70, nullptr, logFields.purchaseScreen->lport());  // UPGRADE (widescreen): docs/widescreen-screens.md
  const MasterComponent& master = MasterComponentList[item->masterId];
  const int32_t form = master.form;
  char text[256];
  auto put = [this](size_t at, const char* from) {
    size_t n = std::strlen(from) + 1;
    if (n > 0x590 - at) n = 0x590 - at;  // FIX (A): docs/fixes.md (CompPurchaseBlock)
    std::memcpy(texts + (at - 0x4c4), from, n);
    if (at + n == 0x590) texts[0xcb] = 0;  // FIX (A): docs/fixes.md (CompPurchaseBlock)
  };
  cLoadString(thisInstance, 0x27f, text, 0xfe);
  char shown[256];
  crtTonFormat(shown, sizeof shown, text, double(master.tonnage), "");  // FIX (A): docs/fixes.md (CompPurchaseBlock::init, tonnage)
  put(0x4f7, shown);
  if (form != 7 && form != 8 && form != 9) {
    cLoadString(thisInstance, 0x6c, text, 0xfe);
    if (form == 0x11) {
      put(0x4c4, text);
    } else {
      float value = 0.0f;  // FIX (A): docs/fixes.md (CompPurchaseBlock)
      if (form == 0x10 || form == 2) value = master.sensor.range;
      std::snprintf(shown, sizeof shown, "%s m", crtFixed(double(value), 1).c_str());
      put(0x4c4, shown);
    }
    put(0x55d, text);
    put(0x52a, text);
    return;
  }
  const float longRange = master.weapon.range[3];
  uint32_t id = longRange >= 76.0f ? (longRange >= 151.0f ? 0x6d : 0x50) : 0x55;
  cLoadString(thisInstance, id, text, 0xfe);
  put(0x4c4, text);
  float damage = master.weapon.damage;
  if (master.weapon.flags == 4) damage = damage * 3.0f;
  if (1.0f <= damage) {
    if (3.0f <= damage) {
      if (5.0f <= damage)
        id = 7.0f <= damage ? (9.0f <= damage ? 0x67 : 0x66) : 0x51;
      else
        id = 0x65;
    } else {
      id = 0x4f;
    }
  } else {
    id = 100;
  }
  cLoadString(thisInstance, id, text, 0xfe);
  std::snprintf(shown, sizeof shown, "%s (%s)", crtFixed(double(damage), 2).c_str(), text);
  put(0x55d, shown);
  const float recycle = master.weapon.recycleTime;
  if (x87Below(recycle, 2.0f))  // 0x724f64
    id = 0x68;
  else if (3.0f <= recycle)
    id = recycle < 5.0f ? 0x65 : recycle < 8.0f ? 0x6a : 0x6b;
  else
    id = 0x69;
  cLoadString(thisInstance, id, text, 0xfe);
  std::snprintf(shown, sizeof shown, "%s s (%s)", crtFixed(double(recycle), 2).c_str(), text);
  put(0x52a, shown);
}

// MCX.EXE 2.99.7.2601 @ 0x00725040 ?destroy@CompPurchaseBlock@@UAEXXZ
void CompPurchaseBlock::destroy() { lObject::destroy(); }

// MCX.EXE 2.99.7.2601 @ 0x00725050 ?handleEvent@CompPurchaseBlock@@UAEXPAVaEvent@@@Z
void CompPurchaseBlock::handleEvent(aEvent* event) {
  CompPurchaseDrag& d = compPurchaseDrag;
  if (logFields.currentScreen == logFields.labScreen) return;
  if (parent != nullptr && d.leftDown == 0 && d.rightDown == 0 && (event->type == 8 || event->type == 9)) {
    parent->handleEvent(event);
    return;
  }
  globalX();
  globalY();
  LogInvScreen* purchase = logFields.purchaseScreen;
  LogInvScreen* lab = static_cast<LogInvScreen*>(logFields.labScreen);
  const int32_t type = event->type;
  bool buy = false;
  switch (type) {
    case 1:
    case 3: {
      if (d.leftDown != 0) return;
      if (d.rightDown != 0) return;
      const int32_t ex = event->x;
      const int32_t ey = event->y;
      if (globalX() <= ex && ex <= globalX() + width() && globalY() <= ey && ey <= globalY() + height() && item->count != 0) {
        if (type == 1)
          d.leftDown = 1;
        else
          d.rightDown = 1;
        logGenHooks.playSample(0x35);
        application->showCursor(1);
        application->grab(this);
        d.iconY = ey - 0x10;
        d.iconX = ex - 0x10;
        auto* icon = new DragIcon;
        logFields.dragIcon = icon;
        icon->lObject::init(d.iconX, d.iconY, 0x20, 0x20, nullptr, nullptr);
        lPort* shown = nullptr;
        purchase->pane->getDisplayPort(shown);
        VFX_pane_copy(shown->frame(), 6, row * 0x70 + 0x21, logFields.dragIcon->lport()->frame(), 0, 0, -1);
        VFX_line_draw(logFields.dragIcon->lport()->frame(), 0, 0, 0x1f, 0, 0, 0xea);
        VFX_line_draw(logFields.dragIcon->lport()->frame(), 0, 1, 0, 0x1e, 0, 0xea);
        VFX_line_draw(logFields.dragIcon->lport()->frame(), 0x1f, 1, 0x1f, 0x1e, 0, 0xea);
        VFX_line_draw(logFields.dragIcon->lport()->frame(), 0, 0x1f, 0x1f, 0x1f, 0, 0xea);
        purchase->addChild(logFields.dragIcon);
        logFields.dragIcon->ShowGUIWindow(1);
        logFields.dragIcon->setDepth(100);
        logFields.dragIcon->moveTo(d.iconX, d.iconY, 0);
        return;
      }
      logGenHooks.playSample(0x33);
      return;
    }
    case 7: {
      if (d.leftDown != 0) {
        d.iconY = event->y - 0xf;
        d.iconX = event->x - 0xf;
        logFields.dragIcon->moveTo(d.iconX, d.iconY, 0);
        return;
      }
      if (event->key == 0) {
        char text[256];
        cLoadString(thisInstance, 0x30, text, 0xfe);
        logFields.ticker->setString(text);
      }
      return;
    }
    case 4:
      if (d.rightDown != 0) return;
      [[fallthrough]];
    case 6: {
      if (d.leftDown != 0 && type == 6) return;
      if (application->grabbedObject() == nullptr) return;
      application->showCursor(1);
      application->release();
      d.leftDown = 0;
      d.rightDown = 0;
      if (logFields.dragIcon != nullptr) delete logFields.dragIcon;
      logFields.dragIcon = nullptr;
      if (type == 6) {
        buy = true;
      } else {
        const int32_t ex = event->x;
        const int32_t ey = event->y;
        ScrollPane* hereList = purchase->inventoryPane;
        ScrollPane* thereList = lab->inventoryPane;
        if (hereList->globalX() < ex && ex < hereList->globalX() - 0xd + thereList->width() && hereList->globalY() < ey &&
            ey < hereList->globalY() + thereList->height()) {
          buy = true;
        } else {
          ScrollPane* hereOwn = purchase->pane;
          ScrollPane* thereOwn = lab->pane;
          if (hereOwn->globalX() < ex && ex < hereOwn->globalX() - 0xd + thereOwn->width() && hereOwn->globalY() < ey &&
              ey < hereOwn->globalY() + thereOwn->height()) {
            logGenHooks.playSample(0x34);
            return;
          }
        }
      }
      if (!buy) {
        logGenHooks.playSample(0x33);
        return;
      }
      if (MasterComponentList[item->masterId].resourcePoints <= ResourcePoints) {
        logGenHooks.playSample(0x34);
        globalCompPurchaseItem = item;
        auto* first = new lPort;
        char path[256];
        std::snprintf(path, sizeof path, "%slogart\\lscicc%02d.tga", artPath, item->field30);
        first->init(path);
        dialog(kPurchaseInit, 4, MasterComponentList[item->masterId].resourcePoints, item->count,
               MasterComponentList[item->masterId].name, nullptr, first);
        first->destroy();
        delete first;
        dialog(kSetPort);
        dialog(kSetCallback, 4);
        dialog(kActivate);
        return;
      }
      char text[256];
      cLoadString(thisInstance, 0x4d, text, 0xfe);
      dialog(kText, 0, 0, 0, text);
      dialog(kTwoButton, 0);
      dialog(kClearRoutine);
      dialog(kOkButton);
      dialog(kReusableActivate);
      logGenHooks.playSample(0x33);
      return;
    }
    default: return;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00725860 ?drawBackground@CompPurchaseBlock@@QAEXJJ@Z
void CompPurchaseBlock::drawBackground(int32_t atRow, int32_t) {
  const int32_t wide = upgrades::widescreen::panelExtra();  // UPGRADE (widescreen): docs/widescreen-screens.md
  auto* port = new lPort;
  lportValue = port;
  LogInvScreen* purchase = logFields.purchaseScreen;
  port->init(purchase->infoPort[2]->width(), purchase->infoPort[2]->height(), 1);
  purchase->infoPort[2]->copyTo(port->frame(), 0, 0, 0);
  char shown[256];
  char text[1024];
  if (item->count < 0) {
    cLoadString(thisInstance, 0x385, shown, 0xfe);
    std::snprintf(text, sizeof text, shown, item->count);
  } else {
    std::snprintf(text, sizeof text, "%d", item->count);
  }
  aFont::writeString(guiFonts.yellowDropFont, port->frame(), 0x26, 0x12, reinterpret_cast<uint8_t*>(text), -1);
  std::snprintf(text, sizeof text, "%d", MasterComponentList[item->masterId].resourcePoints);
  aFont::writeString(guiFonts.yellowDropFont, port->frame(), 0x52, 0x12, reinterpret_cast<uint8_t*>(text), -1);
  auto* art = new lPort;
  const char* last;
  if (item->count == 0) {
    art->init(0x1e, 0x1e, 1);
    VFX_pane_wipe(art->frame(), 0x10);
    art->copyTo(port->frame(), 7, 0x22, 1);
    art->destroy();
    std::snprintf(text, sizeof text, "%slogart\\lspidc%02d.tga", artPath, item->field30);
    art->init(text);
    art->copyTo(port->frame(), 0xed + wide, 6, 1);
    last = "%slogart\\lspfdc%02d.tga";
  } else {
    std::snprintf(text, sizeof text, "%slogart\\lscicc%02d.tga", artPath, item->field30);
    art->init(text);
    art->copyTo(port->frame(), 7, 0x22, 1);
    art->destroy();
    std::snprintf(text, sizeof text, "%slogart\\lspilc%02d.tga", artPath, item->field30);
    art->init(text);
    art->copyTo(port->frame(), 0xed + wide, 6, 1);
    last = "%slogart\\lspflc%02d.tga";
  }
  std::snprintf(text, sizeof text, last, artPath, item->field30);
  art->destroy();
  art->init(text);
  art->copyTo(port->frame(), 5, 4, 1);
  aFont::writeString(guiFonts.yellowDropFont, port->frame(), 0x52, 0x35, reinterpret_cast<uint8_t*>(texts), -1);
  aFont::writeString(guiFonts.yellowDropFont, lportValue->frame(), 0x52, 0x2c, reinterpret_cast<uint8_t*>(texts + 0x99), -1);
  aFont::writeString(guiFonts.yellowDropFont, lportValue->frame(), 0x52, 0x23, reinterpret_cast<uint8_t*>(texts + 0x66), -1);
  if (uint8_t* description = reinterpret_cast<uint8_t*>(item->description)) {
    art->destroy();
    art->init(0xc6 + wide, 0x25, 1);
    VFX_pane_wipe(art->frame(), 0xff);
    description[3] = 0x39;
    application->smuti.process(description, art, 0, 0);
    art->copyTo(lportValue->frame(), 6, 0x44, 1);
  }
  lportValue->copyTo(purchase->componentPort->frame(), 0, heightValue * atRow, 1);
  art->destroy();
  delete art;
  lportValue->destroy();
  delete lportValue;
  lportValue = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0071f8a0 ?CompPurchaseCallback@@YAXHJ@Z
void CompPurchaseCallback(int32_t bought, int32_t count) {
  if (bought == 0) return;
  LogInventoryItem* stock = globalCompPurchaseItem;
  stock->count = stock->count - count;
  CompPurchaseBlock* block = stock->purchase;
  block->drawBackground(block->row, stock->masterId);
  InventoryList* own = logFields.inventory;
  for (LogInventoryItem* have = own->head; have != nullptr; have = have->next) {
    if (have->masterId != globalCompPurchaseItem->masterId) continue;
    if (have->count == 0) {
      have->count = count;
      screenCall(kCreateCompInv);
      screenCall(kSetUpCompInv);
    } else {
      have->count = have->count + count;
      screenCall(kCompInvDraw, have->masterId, 0.0f, nullptr, have->inventory);
    }
    ResourcePoints = ResourcePoints - static_cast<PurchaseDlg*>(logFields.lobbyScreen)->price * count;
    return;
  }
  LogInventoryStat* stat = own->createStat(own->statCounter, 0, 0, 0, 0, 1, 0xff);
  own->addItem(globalCompPurchaseItem->masterId, stat, -1);
  LogInventoryItem* have = own->getItemInfo(own->getIndexFromMasterID(globalCompPurchaseItem->masterId));
  have->count = count;
  have->inventory = new CompInventoryBlock;
  have->inventory->init(have);
  have->inventory->listIndex = logFields.inventory->count - 1;
  screenCall(kCreateCompInv);
  screenCall(kSetUpCompInv);
  ResourcePoints = ResourcePoints - static_cast<PurchaseDlg*>(logFields.lobbyScreen)->price * count;
}

// MCX.EXE 2.99.7.2601 @ 0x0071f760 ?PilotPurchaseCallback@@YAXHJ@Z
void PilotPurchaseCallback(int32_t bought, int32_t) {
  if (bought == 0) return;
  const float scroll = logFields.purchaseScreen->pane->scrollPos;
  screenCall(kAddWarrior, 1, 0.0f, globalPilotPurchaseBlock->pilot->profile);
  screenCall(kReorder);
  screenCall(kCreatePilotInv);
  screenCall(kSetUpPilotInv);
  PurPilotData* data = globalPilotPurchaseBlock->pilot;
  data->wounds = 0;
  logFields.purchasePilots->setPilotStatus(data->descIndex, 1);
  screenCall(kRemovePilot, static_cast<LogPaneBlock*>(globalPilotPurchaseBlock->pilot->block)->row);
  screenCall(kSetUpPilotPurchase);
  ResourcePoints = ResourcePoints - static_cast<PurchaseDlg*>(logFields.lobbyScreen)->price;
  speakPilot(globalPilotPurchaseBlock->pilot->audio, 2);
  screenCall(kSetScrollPos, 0, scroll);
}
