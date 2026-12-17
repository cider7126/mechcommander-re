// The original's L:\mcx\Object\Elemntl.cpp (the type). docs/objects.md.
#include "Object/elemntl.h"
#include "iface/iface.h"
#include "network/multplyr.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Camera/camlist.h"
#include "Engine/ceglist.h"
#include "Engine/elements.h"
#include "Engine/crater.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "Lib/cvmath.h"
#include "Object/aictrl.h"
#include "Object/bullet.h"
#include "Object/laser.h"
#include "Object/mech.h"
#include "Object/objque.h"
#include "Object/object.h"
#include "Object/prjlase.h"
#include "Object/artlry.h"
#include "Object/cmponent.h"
#include "Object/contact.h"
#include "Object/elemctrl.h"
#include "Object/group.h"
#include "Object/elemdyn.h"
#include "Object/plyrctrl.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Object/wchunk.h"
#include "Sound/soundsys.h"
#include "Vfx/vfx.h"
#include "Terrain/terrain.h"
#include "ai/move.h"
#include "crt/ftol.h"
#include "crt/x87cmp.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "mission/scenario.h"
#include "sprite/lactor.h"
#include "upgrades/widescreen/battlefield.h"
#include "crt/x87trig.h"


float elmDamageOnImpact = 0.0f;
const uint32_t weaponFXTable[32] = {455, 461, 462, 188, 467, 468, 0xffffffff, 458, 14,  190, 191,
                                    192, 456, 463, 464, 457, 465, 466,        459, 460, 879, 880,
                                    881, 882, 883, 884, 885, 886, 887,        888, 889, 890};

// MCX.EXE 2.99.7.2601 @ 0x0065b4b0 ?createInstance@ElementalType@@UAEPAVBaseObject@@XZ (ElementalType::createInstance)
// A new elemental (its constructors inline), init(type) run; its id given. When init fails: none, its block left in
// objectCache (as the original).
GameObject* ElementalType::createInstance() {
  auto* object = new (0x8d8) Elemental;
  if (object == nullptr) return nullptr;
  std::memcpy(object->name + 0x1c, objectCache->at(BaseObject::blockOf(object)) + 0xe4, 4);  // +0xe4 not written: docs/elementals.md
  object->BaseObject::init();
  object->GameObject::init();
  object->BigGameObject::init();
  object->frame.resetToWorldFrame();
  object->statusChunk.init();
  object->moveChunk.init();
  object->Mover::init();
  object->Elemental::init();
  if (object->init(this) != 0) return nullptr;
  object->field08 = int32_t(NextIdNumber++);
  return object;
}

// MCX.EXE 2.99.7.2601 @ 0x0065ac00 ?handleCollision@ElementalType@@UAEHPAVGameObject@@0@Z (ElementalType::handleCollision)
int32_t ElementalType::handleCollision(GameObject* collidee, GameObject* collider) {
  GameObject* const self = collidee;
  // 0x0065ac26: the frame turned by angle in its i,j plane.
  auto turn = [self](float s, float c) {
    frame_of_ref f = self->getFrame();
    const vector_3d oldI = f.i;
    f.i = f.i * c + f.j * s;
    f.j = f.j * c - oldI * s;
    self->setFrame(f);
  };
  auto stillFree = [self, collider]() {
    return self->getCollisionFreeFrom() == collider &&
           double(self->getCollisionFreeTime()) >= double(events.scenarioTime);  // (NaN: not free, 0x65ac50)
  };
  auto freeFrom = [self, collider]() {
    self->setCollisionFreeFrom(collider);
    self->setCollisionFreeTime(float(double(events.scenarioTime) + 2.0));
  };
  const double halfPi = 1.5707963267910001;  // 0x0077cb50
  switch (collider->objectClass) {
    case 2:
    case 3: {  // 0x0065ad82
      MechWarrior* mine = self->getPilot();
      MechWarrior* theirs = collider->getPilot();
      bool rammed = false;
      // FIX (A): docs/fixes.md (ElementalType::handleCollision): no pilot, no ram (the original reads address 0x68).
      if (mine != nullptr && theirs != nullptr && mine->alignment != theirs->alignment) {
        GameObject* myRam = mine->curTacOrder.getRamTarget();
        GameObject* theirRam = theirs->curTacOrder.getRamTarget();
        if ((myRam == collider || theirRam == self) &&
            (self->getCollisionFreeFrom() != collider ||
             !(double(self->getCollisionFreeTime()) >= double(events.scenarioTime))))  // 0x65adf9
          rammed = true;
      }
      if (!rammed && static_cast<Elemental*>(self)->typeCanJump != 0) return 0;  // +0x8cc
      freeFrom();
      turn(float(crtSin(halfPi)), float(crtCos(halfPi)));
      self->getVelocity();
      const float angle = self->relFacingTo(collider->getPosition(), -1);
      _WeaponShotInfo shot;
      shot.init(collider, -1, 5.0f, 0, angle);
      self->handleWeaponHit(&shot, 0);
      return 0;
    }
    case 0x10:
    case 0x1b: {  // 0x0065af8a
      if (stillFree()) return 0;
      freeFrom();
      const double degrees = collider->getObjectType()->extentRadius > objectCollisionThreshold ? 135.0 : 45.0;
      const double a = degrees * 0.0174532925199;  // 0x0077c2a0
      turn(float(crtSin(a)), float(crtCos(a)));
      self->getVelocity();
      const int32_t hitLocation = self->calcHitLocation(collider, -1, 1, 0);
      const float angle = self->relFacingTo(collider->getPosition(), -1);
      const int32_t damage = crt_ftol(double(collider->getTonnage()) * 0.1 + 0.5);  // 0x0077d1f0, 0x0077aa30
      _WeaponShotInfo shot;
      shot.init(collider, -1, float(damage), hitLocation, angle);
      self->handleWeaponHit(&shot, 0);
      break;
    }
    case 0x15: {  // 0x0065b182
      if (stillFree()) return 0;
      freeFrom();
      collider->getObjectType();
      float deflection = 0.0f;
      if (!(double(self->getTonnage()) >= double(tonnageCollisionThreshold)))
        deflection = float(double(tonnageCollisionThreshold) / double(self->getTonnage()) * double(treeDeflection));
      if (double(deflection) > 0.0) {
        const double a = double(deflection) * 0.0174532925199;
        turn(float(crtSin(a)), float(crtCos(a)));
      }
      break;
    }
    case 0x1d:  // 0x0065ac2d
      if (stillFree()) return 0;
      freeFrom();
      turn(float(crtSin(halfPi)), float(crtCos(halfPi)));
      self->getVelocity();
      return 0;
    default:
      return 0;
  }
  // FIX (A): docs/fixes.md (ElementalType::handleCollision): no sound system, no sound.
  if (soundSystem != nullptr) soundSystem->playDigitalSample(4, 1, self, 0, 0);  // 0x0065b35a
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0065b3b0 ?handleDestruction@ElementalType@@UAEHPAVGameObject@@0@Z (ElementalType::handleDestruction)
int32_t ElementalType::handleDestruction(GameObject* collidee, GameObject* collider) {
  if (objectTypeHooks.handleDestruction != nullptr) return hookDestruction(this, collidee, collider);
  Mover* elemental = static_cast<Mover*>(collidee);
  MechWarrior* pilot = elemental->getPilot();
  if (pilot == nullptr) Fatal(0, " No Pilot in this elemental! ");
  if (elemental->getPoint() == elemental) elemental->group->setPoint(nullptr);  // 0x65b3e2
  if (elemental->sensor != nullptr) elemental->sensor->disable();
  // FIX (A): docs/fixes.md (ElementalType::handleDestruction): no pilot, none told.
  if (elemental->checkMapEdge != 0) {
    elemental->field794 = 0.0f;
    if (pilot != nullptr) pilot->triggerAlarm(8, 0);
  } else {
    elemental->field794 = 0.8f;  // 0x3f4ccccd
    if (pilot != nullptr) pilot->triggerAlarm(7, collider != nullptr ? uint32_t(collider->partId) : 0u);
  }
  elemental->status = 2;
  static_cast<Elemental*>(elemental)->field8b8 = 0;
  std::memset(elemental->field798, 0, sizeof elemental->field798);
  interfaceRemoveMech(elemental->partId);  // 0x6d05f0
  // FIX (A): docs/fixes.md (ElementalType::handleDestruction): no home team, an enemy's.
  if (homeTeam != nullptr && uint32_t(alignment) == uint32_t(homeTeam->alignment))
    friendlyDestroyed = 1;
  else
    enemyDestroyed = 1;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0065a920 ?destroy@ElementalType@@UAEXXZ (ElementalType::destroy)
void ElementalType::destroy() {
  if (name != nullptr) {
    systemHeap->free(name);
    name = nullptr;
  }
  if (dynamics != nullptr) {
    dynamics->DynamicsType::destroy();
    delete dynamics;
    dynamics = nullptr;
  }
  ObjectType::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x0065a980 ?init@ElementalType@@UAEJPAVFile@@K@Z (ElementalType::init)
// Header's FileType must be "ElementalType" (else -1); Dynamics' Type must be 3 (else -0x5fffd).
int32_t ElementalType::init(File* objFile, uint32_t fileSize) {
  FitIniFile fit;
  int32_t result = fit.open(objFile, fileSize, 50);
  if (result != 0) return result;
  if ((result = fit.seekBlock("Header")) != 0) return result;
  char fileType[128];
  if ((result = fit.readIdString("FileType", fileType, 127)) != 0) return result;
  if (std::strcmp(fileType, "ElementalType") != 0) return -1;
  if ((result = fit.seekBlock("General")) != 0) return result;
  if ((result = fit.readIdULong("ID", id)) != 0) return result;
  if (fit.readIdBoolean("CanJump", canJump) != 0) canJump = 1;
  uint8_t type = 0;
  if ((result = fit.readIdUChar("Type", type)) != 0) return result;
  alignment = unitAlignmentByte(type);
  // FIX (A): the original copies its uninitialized buffer when Name is missing (every unit on the disc has one).
  char unitName[128] = {};
  fit.readIdString("Name", unitName, 127);
  name = copyUnitName(unitName);
  if ((result = fit.readIdUChar("MaxHealth", maxHealth)) != 0) return result;
  if ((result = fit.seekBlock("Dynamics")) != 0) return result;
  uint32_t dynamicsType = 0;
  if ((result = fit.readIdULong("Type", dynamicsType)) != 0) return result;
  if (dynamicsType != 3) return -0x5fffd;
  dynamics = new (0x10) ElementalDynamicsType;
  if (dynamics == nullptr) return -0x5fffe;
  if ((result = dynamics->init(&fit)) != 0) return result;
  return ObjectType::init(&fit);
}

// ---- Elemental. docs/elementals.md.

// MCX.EXE 2.99.7.2601 @ 0x0065bcb0 ?init@Elemental@@UAEXXZ (Elemental::init)
void Elemental::init() {
  objectClass = 4;
  jumpRange = 0.0f;
  field8a4 = -100.0f;
  jumping = 0;
  jumpGoal = {0.0f, 0.0f, 0.0f};
  field8b8 = 0;
  maxHealth = 11;
  curHealth = 11;
  field8c8 = 0;
  typeCanJump = 1;
  carrier = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0065bd10 ?init@Elemental@@UAEJPAVObjectType@@@Z (Elemental::init)
// From its type: its side, health and jumping, its dynamics and its appearance (an ElementalActor on the type's
// elemental appearance, class 8; else -0x5fff6). The dynamics' or appearance's own failure is its answer.
int32_t Elemental::init(ObjectType* objType) {
  int32_t result = GameObject::init(objType);
  if (result != 0) return result;
  auto* type = static_cast<ElementalType*>(objType);
  alignment = type->alignment;
  field24 = 1;
  maxHealth = type->maxHealth;
  control = nullptr;
  DynamicsType* dynamicsType = type->dynamics;
  dynamics = dynamicsType->createInstance();
  if (dynamics == nullptr) return -0x5fff8;
  if ((result = dynamics->init(dynamicsType, this)) != 0) return result;
  AppearanceType* appType =
      appearanceTypeList != nullptr ? appearanceTypeList->getAppearance(uint32_t(type->appearanceType), 0) : nullptr;
  if (appType == nullptr) return -0x2fff7;
  auto* actor = new ElementalActor;
  appearance = actor;
  if (actor == nullptr) return -0x2ffff;
  if ((appType->appearanceNum & 0xff000000) != 0x8000000) return -0x5fff6;
  if ((result = actor->init(appType, this)) != 0) return result;
  objectClass = 4;
  field7c8 = 1000.0f;
  field8d0 = 0;
  typeCanJump = type->canJump;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0065bf00 ?setControl@Elemental@@UAEJKK@Z (Elemental::setControl)
// Its control: 1 the player's, 2 the AI's (the old one let go), 3 the one it has; its orders an ElementalControlData
// (dataType 3, else -0x5fff9). The control's or orders' init answers.
int32_t Elemental::setControl(uint32_t controlType, uint32_t dataType, int32_t) {
  auto dropControl = [this]() {
    if (control != nullptr) {
      control->Control::destroy();
      Control::operator delete(static_cast<void*>(control));
    }
  };
  int32_t result = 0;
  if (controlType == 1) {
    dropControl();
    control = new (0xc) PlayerControl;
    if (control == nullptr) return -0x5fffc;
    if ((result = control->init(this, 0)) != 0) return result;
  } else if (controlType == 2) {
    dropControl();
    auto* ai = new (0x14) ElementalAIControl;
    control = ai;
    if (ai == nullptr) return -0x5fffc;
    if ((result = ai->init(this)) != 0) return result;
  } else if (controlType != 3) {
    return -0x5fffb;
  }
  if (dataType != 3) return -0x5fff9;
  // FIX (A): kept (3) with no control, the orders go nowhere (the original writes them through address 8).
  if (control == nullptr) return -0x5fffa;
  ControlData* data = new (0x14) ElementalControlData;
  control->data = data;
  if (data == nullptr) return -0x5fffa;
  return data->init(0);
}

namespace {

void startItem(MoverInventoryItem& item) {
  item.health = uint8_t(MasterComponentList[item.masterId].health);
  item.broken = 0;
  item.amount = 1;
  item.ammoType = -1;
  item.readyTime = 0.0f;
  item.field14 = 0xff;
}

}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x0065c0b0 ?init@Elemental@@UAEJPAVFitIniFile@@@Z (Elemental::init)
// From its profile (FileType "ElementalProfile", else -1): its name, tonnage, health, icon, speed and jump range;
// then its inventory (the other items, the weapons, the ammo, each "Item:<n>"), the ammo totals, its weapons' ranges
// and effectiveness and its combat values (50000 for a marine). A missing entry's error is the answer; -2 with no
// memory for the inventory. docs/elementals.md, "The profile".
int32_t Elemental::init(FitIniFile* file) {
  int32_t result = file->seekBlock("Header");
  if (result != 0) return result;
  char text[128];
  if ((result = file->readIdString("FileType", text, 0x7f)) != 0) return result;
  if (std::strcmp(text, "ElementalProfile") != 0) return -1;
  if ((result = file->seekBlock("General")) != 0) return result;
  // FIX (A): the original copies its uninitialized buffer when Name is missing (every profile on the disc has one).
  char unitName[128] = {};
  file->readIdString("Name", unitName, 0x7f);
  ifaceName = static_cast<char*>(systemHeap->malloc(uint32_t(std::strlen(unitName) + 1)));
  if (ifaceName != nullptr) std::strcpy(ifaceName, unitName);  // FIX (A): no memory, no name (the original copies to 0)
  if ((result = file->readIdFloat("CurTonnage", tonnage)) != 0) return result;
  if ((result = file->readIdLong("CurHealth", curHealth)) != 0) return result;
  if ((result = file->readIdString("icon", name, 0x13)) != 0) return result;
  if ((result = file->seekBlock("Engine")) != 0) return result;
  uint8_t speed = 0;
  if ((result = file->readIdUChar("MaxMoveSpeed", speed)) != 0) return result;
  maxMoveSpeed = float(speed);
  if ((result = file->readIdFloat("JumpRange", jumpRange)) != 0) return result;
  if ((result = file->seekBlock("InventoryInfo")) != 0) return result;
  if ((result = file->readIdUChar("NumOther", numOther)) != 0) return result;
  if ((result = file->readIdUChar("NumWeapons", numWeapons)) != 0) return result;
  if ((result = file->readIdUChar("NumAmmo", numAmmos)) != 0) return result;
  const int32_t count = numOther + numWeapons + numAmmos;
  void* block = heapObjectNew(objectCache, sizeof(MoverInventoryItem) * size_t(count), uint32_t(count * 0x1c));
  if (block == nullptr) {
    inventory = nullptr;
    return -2;
  }
  inventory = new (block) MoverInventoryItem[size_t(count)];
  uint8_t& numAntiMissiles = field150[0];  // +0x150, then their inventory indices from +0x151
  auto addAntiMissile = [&](int32_t i) {
    if (numAntiMissiles == 0x10) Fatal(0, "Too many Anti-Missile Systems");
    if (uint8_t* at = originalByte(0x151 + int32_t(int8_t(numAntiMissiles)))) *at = uint8_t(i);
    ++numAntiMissiles;
  };
  auto isAntiMissile = [](int32_t id) {
    return id == MasterClanAntiMissileSystemID || id == MasterInnerSphereAntiMissileSystemID;
  };
  numAntiMissiles = 0;
  char blockName[128];
  int32_t i = 0;
  for (; i < numOther; ++i) {
    std::snprintf(blockName, sizeof blockName, "Item:%d", i);
    if ((result = file->seekBlock(blockName)) != 0) return result;
    MoverInventoryItem& item = inventory[i];
    if ((result = file->readIdUChar("MasterID", item.masterId)) != 0) return result;
    startItem(item);
    item.data = nullptr;
    const MasterComponent& part = MasterComponentList[item.masterId];
    switch (part.form) {
      case 1:
        field134[0] = uint8_t(i);
        break;
      case 2: {
        field134[3] = uint8_t(i);
        SensorSystem* newSensor = sensorSystemManager->newSensor();
        sensor = newSensor;
        if (newSensor == nullptr) break;  // FIX (A): no sensor left, none set (the original writes through 0)
        newSensor->owner = this;
        newSensor->setRange(MasterComponentList[inventory[i].masterId].sensor.range);
        break;
      }
      case 4:
        field134[1] = uint8_t(i);
        break;
      case 8:
        if (isAntiMissile(item.masterId)) addAntiMissile(i);
        break;
      case 0xd:
        field134[2] = uint8_t(i);
        break;
      case 0x10:
        ecmItem = uint8_t(i);
        break;
      case 0x11:
        field139 = uint8_t(i);
        break;
    }
  }
  for (; i < numOther + numWeapons; ++i) {
    std::snprintf(blockName, sizeof blockName, "Item:%d", i);
    if ((result = file->seekBlock(blockName)) != 0) return result;
    MoverInventoryItem& item = inventory[i];
    if ((result = file->readIdUChar("MasterID", item.masterId)) != 0) return result;
    if ((result = file->readIdUChar("FacesForward", item.facesForward)) != 0) return result;
    startItem(item);
    const MasterComponent& part = MasterComponentList[item.masterId];
    item.effectiveness = int16_t(crt_ftol(double(part.weapon.damage) * 10.0 / double(part.weapon.recycleTime)));
    item.effectiveness = int16_t(crt_ftol(double(part.weapon.range[3]) * double(item.effectiveness) *
                                          double(float(1.0 / 24.0))));
    void* ratings = objectCache->malloc(uint32_t(NumRangeRatings * 8));
    item.data = ratings;
    if (ratings == nullptr) Fatal(0, " No RAM for Weapon Range Ratings ");
    else std::memset(ratings, 0, size_t(NumRangeRatings) * 8);  // FIX (A): none, nothing cleared
    if (part.form == 8 && isAntiMissile(item.masterId)) addAntiMissile(i);
    // FIX (A): an effect number outside the table loads nothing (the original reads past it).
    const int32_t fx = int8_t(MasterComponentList[inventory[i].masterId].weapon.field);
    if (fx >= 0 && fx < int32_t(sizeof weaponFXTable / sizeof weaponFXTable[0]))
      objectTypeManager->load(int32_t(weaponFXTable[fx]), 1);
  }
  for (; i < count; ++i) {
    std::snprintf(blockName, sizeof blockName, "Item:%d", i);
    if ((result = file->seekBlock(blockName)) != 0) return result;
    MoverInventoryItem& item = inventory[i];
    if ((result = file->readIdUChar("MasterID", item.masterId)) != 0) return result;
    int32_t amount = 0;
    if (file->readIdLong("Amount", amount) != 0) {
      uint8_t small = 0;
      if ((result = file->readIdUChar("Amount", small)) != 0) return result;
      amount = small;
    }
    if (amount == -1) amount = MasterComponentList[item.masterId].count.amount;
    item.amount = int16_t(amount);
    item.startAmount = int16_t(amount);
    item.ammoType = -1;
    item.health = uint8_t(MasterComponentList[item.masterId].health);
    item.broken = 0;
    item.readyTime = 0.0f;
    item.field14 = 0xff;
    item.data = nullptr;
  }
  calcAmmoTotals();
  auto findAmmoType = [this](MoverInventoryItem& item) {
    const uint8_t ammo = MasterComponentList[item.masterId].weapon.ammoMasterId;
    // FIX (A): no table (calcAmmoTotals had no room), no match; the original reads near address 0. docs/fixes.md.
    for (int32_t k = 0; ammoTypeTotals != nullptr && k < numAmmoTypes; ++k) {
      if (ammoTypeTotals[k * 3] == ammo) {
        item.ammoType = int16_t(k);
        break;
      }
    }
  };
  for (int32_t w = numOther; w < numOther + numWeapons; ++w) findAmmoType(inventory[w]);
  for (int32_t o = 0; o < numOther; ++o)
    if (isAntiMissile(inventory[o].masterId)) findAmmoType(inventory[o]);
  calcLongestRangeWeapon();
  calcWeaponEffectiveness(1);
  calcWeaponEffectiveness(0);
  maxCV = calcCV(1);
  curCV = calcCV(0);
  if (typeCanJump == 0) curCV = maxCV = 50000;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0065c9c0 ?calcCV@Elemental@@UAEJH@Z (Elemental::calcCV)
// Its combat value, its whole one with maximum (else what still works): its weapons' values times its speed's factor
// ((speed - 18) / 18 + 1), plus its health, the float in its icon name's bytes 0x1c to 0x1f (a kept quirk), ten
// times the target-movement modifier for its speed, and its other items' values. docs/elementals.md, "Combat value".
int32_t Elemental::calcCV(int maximum) {
  const MasterComponent* parts = MasterComponentList;
  double weapons = 0.0;
  for (int32_t i = numOther; i < numOther + numWeapons; ++i)
    if (maximum != 0 || inventory[i].broken == 0) weapons += double(parts[inventory[i].masterId].CV);
  const double speedFactor = (double(maxMoveSpeed) - 18.0) * (1.0 / 18.0) + 1.0;
  const double weaponValue = weapons * speedFactor;
  float nameBytes;
  std::memcpy(&nameBytes, name + 0x1c, 4);  // (+0xe4: inside the name, never a number of its own)
  double value = double(maximum != 0 ? maxHealth : curHealth) + double(nameBytes);
  int32_t row = 0;
  while (row < 5 && !(double(TargetMoveModifierTable[row][0]) >= double(maxMoveSpeed))) ++row;
  // FIX (A): a speed past the table's last row (or NaN) reads the word after it, MechClassWeights[1]'s bits (the
  // original's next global); the port reads that global by name.
  int32_t modifier;
  if (row < 5)
    modifier = TargetMoveModifierTable[row][1];
  else
    std::memcpy(&modifier, &MechClassWeights[1], 4);
  value += double(int32_t(uint32_t(modifier) * 10u));
  for (int32_t i = 0; i < numOther; ++i)
    if (maximum != 0 || inventory[i].broken == 0) value += double(parts[inventory[i].masterId].CV);
  return crt_ftol(value + weaponValue);
}

// MCX.EXE 2.99.7.2601 @ 0x0065caf0 ?isJumping@Elemental@@UAEHPAVvector_3d@@@Z (Elemental::isJumping)
int32_t Elemental::isJumping(vector_3d* goal) {
  if (goal != nullptr) *goal = jumpGoal;
  return jumping;
}

// MCX.EXE 2.99.7.2601 @ 0x0065cb20 ?getJumpRange@Elemental@@UAEMPAJ0@Z (Elemental::getJumpRange)
// One whose type can jump: 32 offsets at a cost of 20, a vertex's width; else 0 (the counts left).
float Elemental::getJumpRange(int32_t* numOffsets, int32_t* jumpCost) {
  if (typeCanJump == 0) return 0.0f;
  if (numOffsets != nullptr) *numOffsets = 0x20;
  if (jumpCost != nullptr) *jumpCost = 0x14;
  return float(double(metersPerWorldUnit) * double(Terrain::metersPerVertex));
}

// MCX.EXE 2.99.7.2601 @ 0x0065bbe0 ?getThrottle@Elemental@@UAEJXZ (Elemental::getThrottle)
int32_t Elemental::getThrottle() {
  // FIX (A): no control or orders, 0 (the original reads through 0).
  if (control == nullptr || control->data == nullptr) return 0;
  return static_cast<ElementalControlData*>(control->data)->throttle;
}

namespace {

ElementalControlData* ordersOf(Elemental* e) {
  return e->control != nullptr && e->control->data != nullptr ? static_cast<ElementalControlData*>(e->control->data)
                                                              : nullptr;
}

ElementalActor* actorOf(Elemental* e) { return static_cast<ElementalActor*>(e->appearance); }

// FIX (A): no type or dynamics, 0 (the original reads through 0).
int32_t yawRateOf(Elemental* e) {
  auto* type = static_cast<ElementalType*>(e->objectType);
  if (type == nullptr || type->dynamics == nullptr) return 0;
  return static_cast<ElementalDynamicsType*>(type->dynamics)->maxElementalYawRate;
}

int8_t low8(int32_t value) { return int8_t(value & 0xff); }

// pivotTo's 0x65cdfa, 0x65cf4a, 0x65d0c7 (_ftol, cdq: the abs) and 0x65ce29 (* 64.0)
int8_t pivotSteer(Elemental* e, double w) {
  const double exact = double(yawRateOf(e)) * double(shell.frameLength);
  const float limit = x87BelowOrEqual(exact, 180.0) ? float(exact) : 180.0f;
  const int32_t whole = crt_ftol(w);
  const int32_t magnitude = whole < 0 ? int32_t(0u - uint32_t(whole)) : whole;
  if (double(magnitude) > double(limit)) w = w > 0.0 ? double(limit) : -double(limit);
  return low8(crt_ftol(w / double(limit) * 64.0));
}

// updateMovePath's 0x65d550 (* 64.0)
int8_t pathSteer(Elemental* e, float& turn) {
  const double exact = double(yawRateOf(e)) * double(shell.frameLength);
  const double limit = x87BelowOrEqual(exact, 180.0) ? exact : 180.0;
  if (x87Below(limit, std::fabs(double(turn)))) turn = turn > 0.0f ? float(limit) : float(-limit);
  return low8(crt_ftol(double(turn) / limit * 64.0));
}

}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x0065cb70 ?updateJump@Elemental@@UAEHXZ (Elemental::updateJump)
// While jumping: turns toward the landing point by the yaw rate (the steering byte), asks for the jump once the
// actor has it ready and, when the actor is done, takes the path's next step. Answers 1 while jumping, else 0.
int32_t Elemental::updateJump() {
  if (isJumping(nullptr) == 0) return 0;
  ElementalControlData* const orders = ordersOf(this);
  ElementalActor* const actor = actorOf(this);
  if (orders == nullptr || actor == nullptr) return 0;  // FIX (A): no control orders or actor (read through 0)
  if (actor->jumping == 0) {
    if (actor->jumpReady == 0) {
      jumping = 0;
      // FIX (A): no pilot or path, none stepped.
      if (MovePath* path = movePathOf(pilot)) {
        path->numSteps = path->numStepsWhenNotPaused;
        path->curStep++;
      }
      lastValidPosition = position;
      return 1;
    }
    orders->field08 = 1;
    orders->field0c = distanceFrom(jumpGoal);
    orders->throttle = 0;
    return 1;
  }
  const float facing = relFacingTo(jumpGoal, -1);
  const double yaw = double(yawRateOf(this));
  const double top = x87BelowOrEqual(yaw, 180.0) ? yaw : 180.0;
  if (!(x87Below(facing, -5.0) || facing > 5.0)) return 1;
  double w = -(double(facing) / double(shell.frameLength));
  if (x87BelowOrEqual(w, top)) {
    const float lowest = float(-top);
    if (x87Below(w, double(lowest))) w = double(lowest);
  } else {
    w = top;
  }
  orders->field11 = low8(crt_ftol(w / top * 64.0));
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0065ccf0 ?pivotTo@Elemental@@UAEHXZ (Elemental::pivotTo)
// Turns on the spot (throttle 0, steering) while its move mode is a pivot: 3 toward the next path point, 4 away from
// it, 5 toward the target. 1 while it does, 0 when the move goes on.
int32_t Elemental::pivotTo() {
  MechWarrior* const p = pilot;
  if (p == nullptr) return 0;  // FIX (A): no pilot, nothing to pivot for
  MovePath* const path = p->getMovePath();
  const int32_t mode = p->moveOrders.moveMode;
  const int32_t goal = p->moveOrders.moveModeGoal;
  ElementalControlData* const orders = ordersOf(this);
  ElementalActor* const actor = actorOf(this);

  auto done = [&]() {  // 0x65d157
    if (!(p->moveOrders.yieldUntil > -1.0)) {
      MovePath* first = p->getMovePath();
      MovePath* second = p->getMovePath();
      if (first != nullptr && second != nullptr) second->numSteps = first->numStepsWhenNotPaused;  // FIX (A)
    }
    return 0;
  };
  auto turnBy = [&](double w) {
    if (orders != nullptr) orders->field11 = pivotSteer(this, w);
    return 1;
  };
  auto standStill = [&] {
    if (actor != nullptr) actor->setGestureGoal(0);
  };
  auto noPoint = [&] {
    return path == nullptr || path->numStepsWhenNotPaused <= 0 || path->curStep >= path->numStepsWhenNotPaused;
  };

  if (mode == 3) {
    if (goal != 3 && goal != 1) {
      p->moveOrders.moveMode = 1;
      return done();
    }
    if (noPoint()) {
      p->moveOrders.moveModeGoal = 1;
      return done();
    }
    const vector_3d point = path->step(path->curStep).destination;
    standStill();
    if (orders != nullptr) orders->throttle = 0;
    const float facing = relFacingTo(point, -1);
    if (!(x87Below(facing, -15.0) || facing > 15.0)) {
      p->moveOrders.moveMode = 1;
      return done();
    }
    return turnBy(-double(facing));
  }
  if (mode == 4) {
    if (goal != 4 && goal != 2) {
      p->moveOrders.moveMode = 1;
      return done();
    }
    if (noPoint()) {
      p->moveOrders.moveModeGoal = 1;
      return done();
    }
    const vector_3d point = path->step(path->curStep).destination;
    standStill();
    // 0x65cec3: +0x9, not the throttle (docs/elementals.md, "Movement")
    if (orders != nullptr) reinterpret_cast<uint8_t*>(&orders->field08)[1] = 0;
    const float facing = relFacingTo(point, -1);
    if (facing > -165.0 && facing < 165.0) {
      const double turned = x87Below(facing, 0.0) ? double(facing) + 180.0 : double(facing) - 180.0;
      return turnBy(-turned);
    }
    if (goal == 2)
      p->moveOrders.moveMode = 2;
    else
      p->moveOrders.moveModeGoal = 1;
    return done();
  }
  if (mode == 5) {
    if (goal != 5) {
      p->moveOrders.moveMode = 1;
      return done();
    }
    vector_3d point;
    if (GameObject* target = p->getLastTarget()) {
      point = target->getPosition();
    } else if (p->curTacOrder.code == 0x11) {
      point = p->attackOrders.targetPoint;
    } else {
      p->moveOrders.moveModeGoal = 1;
      MovePath* first = p->getMovePath();
      MovePath* second = p->getMovePath();
      if (first != nullptr && second != nullptr) second->numSteps = first->numStepsWhenNotPaused;  // FIX (A)
      return 0;
    }
    standStill();
    if (orders != nullptr) orders->throttle = 0;
    const float facing = relFacingTo(point, -1);
    const double arc = double(getFireArc());
    if (-arc > double(facing) || double(facing) > arc) return turnBy(-double(facing));
    p->moveOrders.moveModeGoal = 1;
    return done();
  }
  if (goal == 5 || goal == 3 || goal == 4) p->moveOrders.moveMode = goal;
  return done();
}

// MCX.EXE 2.99.7.2601 @ 0x0065d190 ?updateMoveStateGoal@Elemental@@UAEXXZ (Elemental::updateMoveStateGoal)
// With steps left, or the goal anything but a pivot to the target (5) or toward the point (3): back to walking (1).
void Elemental::updateMoveStateGoal() {
  MechWarrior* const p = pilot;
  if (p == nullptr) return;  // FIX (A): no pilot
  MovePath* const path = p->getMovePath();
  const int32_t goal = p->moveOrders.moveModeGoal;
  const int32_t steps = path != nullptr ? path->numSteps : 0;  // FIX (A): no path, no steps
  if (steps > 0 || (goal != 5 && goal != 3)) p->moveOrders.moveModeGoal = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0065d1d0 ?updateMovePath@Elemental@@UAEHAAD0AAMAAJ222@Z (Elemental::updateMovePath)
// Follows the path a step: the throttle and steering the next point asks for (by the move mode and its goal), the
// move mode to take (newMode, -1 none), and jump: 1 following, 2 the next step is a jump, 0 no path. 1 when the path
// is done.
int32_t Elemental::updateMovePath(int8_t& steer, int8_t& throttle, float& turn, int32_t& jump, int32_t& newMode,
                                  int32_t&, int32_t&) {
  MechWarrior* const p = pilot;
  if (p == nullptr) return 0;  // FIX (A): no pilot, no path
  ElementalControlData* const orders = ordersOf(this);
  MovePath* const path = p->getMovePath();
  int32_t done = 0;
  throttle = orders != nullptr ? orders->throttle : int8_t(0);  // FIX (A): no orders
  turn = 0.0f;
  if (path == nullptr || path->numSteps <= 0) {
    jump = 0;
    return done;
  }
  auto finish = [&]() {  // 0x65d22c
    done = 1;
    MovePath* const first = p->moveOrders.movePath[0];
    if (p->moveOrders.routeKind == 2 && first != nullptr && first->globalStep < int32_t(p->moveOrders.numRouteSteps) - 1)
      done = 0;
    if (first != nullptr) first->clear();
    return done;
  };
  if (path->curStep == path->numSteps) return finish();
  jump = 1;
  const PathStep step = path->step(path->curStep);
  vector_3d point = step.destination;
  lastValidPosition = point;
  const float distance = distanceFrom(point);
  distanceFrom(path->goal);  // 0x65d2cc: its answer is dropped
  const double margin = double(MoveMarginOfError[path->curStep == path->numSteps - 1 ? 1 : 0]);
  if (x87Below(double(distance), margin)) {
    p->moveOrders.rerouteTime = events.scenarioTime;
    path->curStep++;
    if (path->curStep >= path->numSteps) return finish();
    const PathStep next = path->step(path->curStep);
    if (next.direction > 7) {
      jump = 2;
      return 0;
    }
    point = next.destination;
  } else if (step.direction > 7) {
    jump = 2;
    return 0;
  }
  const float facing = relFacingTo(point, -1);
  const int32_t mode = p->moveOrders.moveMode;
  const int32_t goal = p->moveOrders.moveModeGoal;
  auto pause = [&](int32_t next) {
    if (MovePath* current = p->getMovePath()) current->numSteps = 0;  // FIX (A): no path
    newMode = next;
    return done;
  };
  if (mode == 1) {
    if (goal == 1) {
      jump = 1;
      throttle = 100;
      if (!(x87Below(facing, -5.0) || facing > 5.0)) return done;
      turn = -facing;
      steer = pathSteer(this, turn);
      return done;
    }
    if (goal == 2 || goal == 4) return pause(4);
    if (goal == 3) return pause(3);
    return pause(1);
  }
  if (mode == 2) {
    if (goal == 1 || goal == 3) return pause(3);
    if (goal == 2) {
      jump = 1;
      throttle = -100;
      turn = x87Below(facing, 0.0) ? float(-(double(facing) + 180.0)) : float(-(double(facing) - 180.0));
      steer = pathSteer(this, turn);
      return done;
    }
    if (goal == 4) return pause(4);
    return pause(1);
  }
  if (goal == 1 || goal == 3) return pause(3);
  if (goal == 2 || goal == 4) return pause(4);
  return done;
}

// MCX.EXE 2.99.7.2601 @ 0x0065d640 ?setNextMovePath@Elemental@@UAEXAADAAJ@Z (Elemental::setNextMovePath)
// The path is done: the next way point is the goal, its path asked for; with none left the move orders are cleared
// and jump is 0. The throttle isn't touched.
void Elemental::setNextMovePath(int8_t&, int32_t& jump) {
  MechWarrior* const p = pilot;
  if (p == nullptr) return;  // FIX (A): no pilot
  vector_3d wayPoint;
  if (p->getNextWayPoint(wayPoint, 1) != 0) {
    p->setMoveGoal(0, &wayPoint, nullptr);
    p->requestMovePath(p->curTacOrder.field124, 1, 0);
    return;
  }
  p->clearMoveOrders();
  jump = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0065d6a0 ?setControlSettings@Elemental@@UAEXAAD0AAMAAJ22@Z (Elemental::setControlSettings)
// Hands the orders the throttle (jump 0 stop, 1 run, 2 a jump begins: stop; -1 leave it) cut to the limits, and the
// steering; a jump (asked for by the path or by the order) is set going.
void Elemental::setControlSettings(int8_t& steer, int8_t& throttle, float&, int32_t& jump, int32_t& low,
                                   int32_t& high) {
  ElementalActor* const actor = actorOf(this);
  if (jumping != 0 && actor != nullptr && actor->jumping == 0) {  // FIX (A): no actor
    jumping = 0;
    if (MovePath* path = movePathOf(pilot)) path->numSteps = path->numStepsWhenNotPaused;  // FIX (A): no pilot
  }
  if (jump == 2) {
    if (MovePath* path = movePathOf(pilot)) {  // FIX (A): no pilot or path, the goal as it was
      const int32_t at = path->curStep;
      path->numSteps = 0;
      jumpGoal = path->step(at).destination;
    }
    if (actor != nullptr) actor->setJumpParameters(distanceFrom(jumpGoal));  // FIX (A): no actor
  }
  MechWarrior* const p = pilot;
  if (p != nullptr && p->curTacOrder.isJumpOrder() != 0 && jumping == 0) {  // FIX (A): no pilot
    jump = 2;
    jumpGoal = p->curTacOrder.wayPoints[0];
    if (actor != nullptr) actor->setJumpParameters(distanceFrom(jumpGoal));  // FIX (A): no actor
  }
  ElementalControlData* const orders = ordersOf(this);  // FIX (A): no orders, none written
  if (jump != -1) {
    if (jump == 2) jumping = 1;
    if (jump == 2 || jump == 0)
      throttle = 0;
    else if (jump == 1)
      throttle = 100;
    if (int32_t(throttle) < low)
      throttle = low8(low);
    else if (int32_t(throttle) > high)
      throttle = low8(high);
    if (orders != nullptr) orders->throttle = throttle;
  }
  if (steer != 0 && orders != nullptr) orders->field11 = steer;
}

// MCX.EXE 2.99.7.2601 @ 0x0065d7f0 ?updateMovement@Elemental@@UAEXXZ (Elemental::updateMovement)
// Each frame: a disable, shut down or start up asked for stands it still and clears the asks; otherwise, unless it is
// captured, disabled or dead, a jump or a pivot takes the frame, else the path gives the throttle and steering (a
// marine with no path wanders to a point within 200 of where it stands).
void Elemental::updateMovement() {
  ElementalControlData* const orders = ordersOf(this);  // FIX (A): no orders, none written
  if (disableThisFrame != 0 || shutDownThisFrame != 0 || startUpThisFrame != 0) {
    ElementalActor* const actor = actorOf(this);
    if (actor == nullptr || actor->setGestureGoal(0) == 0) {  // FIX (A): no actor, as if it answered 0
      disableThisFrame = 0;
      shutDownThisFrame = 0;
      startUpThisFrame = 0;
    }
    if (orders != nullptr) orders->throttle = 0;
    return;
  }
  if (isCaptured() != 0) return;
  if (status == 4 || status == 5 || status == 1) return;
  if (updateJump() != 0) return;
  if (pivotTo() != 0) return;
  int8_t steer = 0;
  int8_t throttle = orders != nullptr ? orders->throttle : int8_t(0);
  float turn = 0.0f;
  int32_t jump = -1;
  int32_t newMode = -1;
  int32_t low = -100;
  int32_t high = 100;
  if (typeCanJump == 0 && pilot != nullptr) {  // FIX (A): no pilot
    MovePath* const path = pilot->getMovePath();
    if (path != nullptr && path->numSteps == 0) {  // FIX (A): no path
      float x = position.x;
      float y = position.y;
      const float z = position.z;
      if (RollDice(100) > 0x32)
        x = float(double(RandomNumber(200)) + double(x));
      else
        x = float(double(x) - double(RandomNumber(200)));
      if (RollDice(100) > 0x32)
        y = float(double(RandomNumber(200)) + double(y));
      else
        y = float(double(y) - double(RandomNumber(200)));
      pilot->orderMoveToPoint(0, 1, 0, vector_3d{x, y, z}, -1, 1);
    }
  }
  updateMoveStateGoal();
  if (updateMovePath(steer, throttle, turn, jump, newMode, low, high) != 0) setNextMovePath(throttle, jump);
  if (newMode != -1 && pilot != nullptr) pilot->moveOrders.moveMode = newMode;  // FIX (A): no pilot
  setControlSettings(steer, throttle, turn, jump, low, high);
}

// MCX.EXE 2.99.7.2601 @ 0x0065da40 ?onScreen@Elemental@@UAEHXZ (Elemental::onScreen)
int32_t Elemental::onScreen() {
  Camera* const camera = cameraList != nullptr ? cameraList->findCameraFromIDNumber(1) : nullptr;  // FIX (A): no list
  screenPos = {0.0f, 0.0f};
  if (camera == nullptr || camera->active == 0) return 0;
  if (useOldProject == 0) {
    vector_2d at100{}, at50{};  // FIX (A): no terrain: the original used two uninitialized stack vectors
    if (land != nullptr) land->projectTerrain(position, at100, at50);
    if (camera->cameraScale == 1) {
      screenPos.x = float(double(at50.x) - camera->screen50.x + camera->halfWidth);
      screenPos.y = float(double(at50.y) - camera->screen50.y + camera->halfHeight);
    } else {
      screenPos.x = float(double(at100.x) - camera->screen100.x + camera->halfWidth);
      screenPos.y = float(double(at100.y) - camera->screen100.y + camera->halfHeight);
    }
  } else {
    const float scale = camera->cameraScale == 1 ? 0.5f : 1.0f;
    vector_3d v{float(double(position.x) - camera->position.x), float(double(position.y) - camera->position.y),
                float(double(position.z) - camera->position.z)};
    v.x = v.x * scale;
    v.y = v.y * scale;
    v.z = v.z * scale;
    screenPos.x = float(double(v.y) * camera->projCos + double(v.x) * camera->projCos + camera->halfWidth);
    screenPos.y = float(((double(v.x) * camera->projSin + camera->halfHeight) - double(v.y) * camera->projSin) - v.z);
  }
  if (appearance != nullptr && appearance->recalcBounds(camera) != 0) {
    windowsVisible = events.turn;
    return 1;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0065dbb0 ?update@Elemental@@UAEJXZ (Elemental::update)
// Each frame: a mover riding a carrier does nothing. A live one lets its selection lapse, shows the ground it sees,
// updates its control and dynamics (answering their answer when it isn't 1), jumps when the orders ask, and moves
// along its heading turned 45 degrees at its speed. Off the map it is destroyed, and a marine that isn't on screen
// dies. A dead one burns out (an explosion and a crater) and is let go. Answers 1.
int32_t Elemental::update() {
  if (inTransport() != 0) return 1;
  if (isDestroyed() == 0) {
    if (!x87Equal(double(timeToClearSelection), 0.0) && double(events.scenarioTime) > double(timeToClearSelection)) {
      timeToClearSelection = 0.0f;
      selected = 0;
    }
    if (getAwake() != 0 && isDisabled() == 0 && !x87Below(double(field7c8), double(Terrain::metersPerVertex))) {
      int32_t who = 0;
      if (alignment == 1)
        who = 1;
      else if (alignment == -1)
        who = 2;
      if (who != 0 && land != nullptr) {  // FIX (A): no land
        const double sight = events.scenario != nullptr ? double(events.scenario->sightRange) : 0.0;  // FIX (A)
        land->markSeen(position, frame.j, 360.0f, float(double(getProbeEffect()) + sight), uint8_t(who));
      }
      field7c8 = 0.0f;
    }
    // FIX (A): no control, orders or dynamics (read through 0).
    if (control == nullptr || control->data == nullptr || dynamics == nullptr) return 1;
    int32_t answer = control->update();
    if (answer != 1) return answer;
    answer = dynamics->update();
    if (answer != 1) return answer;
    ElementalControlData* const orders = static_cast<ElementalControlData*>(control->data);
    ElementalActor* const actor = actorOf(this);  // FIX (A): no actor, no jump set and no velocity of its own
    if (orders->field08 != 0) {
      if (actor != nullptr) actor->setJumpParameters(orders->field0c);
      orders->throttle = 0;
    }
    float speed = actor != nullptr ? actor->getVelocityMagnitude() : 0.0f;
    if ((actor != nullptr ? actor->gesture : 0) != 2) {
      speed = dynamics->getVelocity();
      field24 = 1;
    } else {
      field24 = 0;
    }
    // 0x65dd46, 0x65dd6f: 0x77c2e0 (45 degrees in radians)
    const vector_3d axisI = frame.i;
    const vector_3d axisJ = frame.j;
    speed = float(-double(speed));
    const double angle = 45.0 * kDegreesToRadians;
    const float sine = float(crtSin(angle));
    const float cosine = float(crtCos(angle));
    const vector_3d heading = axisJ * cosine - axisI * sine;
    velocity.x = float(double(heading.x) * double(speed));
    velocity.y = float(double(heading.y) * double(speed));
    velocity.z = float(double(heading.z) * double(speed));
    const double frameLength = double(shell.frameLength);
    const float stepX = float(double(velocity.x) * frameLength * double(worldUnitsPerMeter));
    const float stepY = float(double(float(double(velocity.y) * frameLength)) * double(worldUnitsPerMeter));
    const float stepZ = float(double(float(double(velocity.z) * frameLength)) * double(worldUnitsPerMeter));
    const vector_3d moved{float(double(stepX) + double(position.x)), float(double(stepY) + double(position.y)),
                          float(double(stepZ) + double(position.z))};
    setPosition(moved);
    field7c8 = float(std::sqrt(double(stepX) * double(stepX) + double(stepY) * double(stepY) +
                               double(stepZ) * double(stepZ)) +
                     double(field7c8));
    position.z = land != nullptr ? land->getTerrainElevation(position) : 0.0f;  // FIX (A): no land, 0
    // UPGRADE (widescreen): docs/widescreen.md
    const int32_t visibleThen =
        upgrades::widescreen::enabled() ? upgrades::widescreen::originalView([this] { return onScreen(); }) : 0;
    const int32_t visible = onScreen();
    if ((upgrades::widescreen::enabled() ? visibleThen : visible) == 0) {
      if (checkMapEdge != 0) {
        objectType->handleDestruction(this, nullptr);
        field8d0 = 1;
      }
      if (typeCanJump == 0) {
        field794 = 0.8f;
        // FIX (A): no pilot, none told (the original calls its function on address 0).
        if (MechWarrior* told = getPilot()) told->triggerAlarm(7, 0);
        status = 2;
        field8b8 = 0;
        std::memset(field798, 0, sizeof field798);
        interfaceRemoveMech(partId);  // 0x6d05f0
        field8d0 = 1;
      }
    }
    if (appearance != nullptr) {
      appearance->field08 = visible;
      appearance->update();
    }
  } else {
    if (field8d0 != 0) return 1;
    const double left = double(field794) - double(shell.frameLength);
    field794 = float(left);
    int32_t burning;
    std::memcpy(&burning, field798, sizeof burning);
    if (x87Below(left, 0.4) && burning == 0 && checkMapEdge == 0) {
      objectType->createExplosion(position, 0.0f, 0.0f);
      if (craterManager != nullptr) craterManager->addCrater(7, position, 0);  // FIX (A): no crater manager
      const int32_t lit = 1;
      std::memcpy(field798, &lit, sizeof lit);
      return 1;
    }
    if (x87Below(left, 0.0)) return 1;
  }
  const double blockWidth = double(Terrain::verticesBlockSide) * double(Terrain::metersPerVertex);
  const float column = float((double(position.x) - double(Terrain::mapTopLeft3d100.x)) / blockWidth);
  const double rowValue = (double(Terrain::mapTopLeft3d100.y) + double(position.y)) / blockWidth;
  const int32_t row = crt_ftol(std::floor(rowValue));
  const int32_t block = crt_ftol(std::floor(double(column))) + row * Terrain::blocksMapSide;
  addMoverToList(block);
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0065e600 ?handleWeaponHit@Elemental@@UAEJPAU_WeaponShotInfo@@H@Z (Elemental::handleWeaponHit)
// A hit (no shot, no damage, no hit location or already destroyed: nothing) takes its damage off its health; at none
// left its pilot is told, and a marine dies there (the interface lets it go) while a jumper is its type's to destroy.
// Its pilot hears of the hit (alarm 10 for a shot with no weapon, else 1); its combat value is worked out again.
// Answers 0.
int32_t Elemental::handleWeaponHit(_WeaponShotInfo* shot, int32_t) {
  if (shot == nullptr) return 0;
  GameObject* attacker = shot->attacker;
  BadGuy = attacker;
  if (!(shot->damage > 0.0f) || shot->hitLocation == -1) return 0;
  if (isDestroyed() != 0) return 0;
  curHealth = crt_ftol(double(curHealth) - double(shot->damage));
  if (curHealth < 1) {
    // FIX (A): no pilot, none told (the original calls the pilot's functions on address 0).
    if (pilot != nullptr) pilot->handleOwnVehicleIncapacitation(0);
    if (typeCanJump == 0) {
      field794 = 0.0f;
      MechWarrior* told = getPilot();
      if (told != nullptr) told->triggerAlarm(7, 0);  // FIX (A): as above
      field8b8 = 0;
      std::memset(field798, 0, sizeof field798);
      status = 2;
      interfaceRemoveMech(partId);  // 0x6d05f0
    } else {
      objectType->handleDestruction(this, nullptr);
    }
  }
  damageRateTally = float(double(shot->damage) + double(damageRateTally));
  field_f4 = float(double(shot->damage) + double(field_f4));
  int32_t alarm = 1;
  uint32_t cause = 0;
  if (attacker != nullptr) {
    cause = uint32_t(attacker->partId);
    if (shot->masterId < 0) alarm = 10;
  }
  if (pilot != nullptr) pilot->triggerAlarm(alarm, cause);  // FIX (A): as above
  curCV = calcCV(0);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0065f720 ?getVitalInfo@Elemental@@UAEJPAX@Z (Elemental::getVitalInfo)
// Mover's record, then its jump range, field8bc and its health, whole and now (each word as it is). Answers the
// size.
int32_t Elemental::getVitalInfo(void* info) {
  const int32_t size = Mover::getVitalInfo(nullptr);
  if (info != nullptr) {
    Mover::getVitalInfo(info);
    uint8_t* tail = static_cast<uint8_t*>(info) + size;
    std::memcpy(tail, &jumpRange, 4);
    std::memcpy(tail + 4, &field8bc, 4);
    std::memcpy(tail + 8, &maxHealth, 4);
    std::memcpy(tail + 0xc, &curHealth, 4);
  }
  return size + 0x10;
}

// MCX.EXE 2.99.7.2601 @ 0x0065e070 ?render@Elemental@@UAEXXZ (Elemental::render)
void Elemental::render() {
  int32_t tagged = 0;
  if (isDestroyed() == 0 && homeTeam != nullptr) {  // FIX (A): no home team
    if (alignment == homeTeam->alignment) {
      if (windowsVisible == events.turn && appearance != nullptr) appearance->render(0);  // FIX (A): no appearance
    } else {
      const int32_t contact = getContactType(homeTeam->id, tagged);
      if (contact == 1) {
        if (windowsVisible == events.turn && appearance != nullptr) appearance->render(0);
      } else if (contact != 2) {
        if (typeCanJump == 0) {
          if (windowsVisible == 0) onScreen();
          if (windowsVisible == events.turn) {
            if (isRevealed() != 0 && appearance != nullptr) appearance->render(0);
          } else {
            field794 = 0.8f;
            if (MechWarrior* told = getPilot()) told->triggerAlarm(7, 0);  // FIX (A): no pilot, none told
            status = 2;
            field8b8 = 0;
            std::memset(field798, 0, sizeof field798);
            interfaceRemoveMech(partId);  // 0x6d05f0
            field8d0 = 1;
          }
        }
      } else if (ElementList != nullptr && events.scenario != nullptr) {  // FIX (A): no element list or scenario
        const int32_t index = !x87BelowOrEqual(double(getTonnage()), 50.0) ? 0
                              : (x87BelowOrEqual(double(getTonnage()), 35.0) ? 4 : 2);
        uint8_t* const shape = events.scenario->sensorShapes[index];
        if (shape != nullptr) {
          if (field78 >= VFX_shape_count(shape)) {
            if (soundSystem != nullptr && useSound != 0) soundSystem->playDigitalSample(0x14, 1, this, 0, 1);
            field78 = 0;
          }
          ElementList->openGroup(-100000, 1);
          ElementList->add(new VFXElement(shape, screenPos.x, screenPos.y, field78, 0, nullptr, 0, 0));
          field78++;
        }
      }
    }
  }
  if (events.drawTerrainGrid != 0 && pilot != nullptr && eye != nullptr && ElementList != nullptr) {  // FIX (A)
    MovePath* const path = pilot->getMovePath();
    const int32_t steps = path->numSteps;
    auto project = [&](const vector_3d& at) -> vector_2d {
      const float scale = eye->cameraScale == 1 ? 0.5f : 1.0f;
      const float dy = float(double(at.y) - double(eye->position.y));
      const float dz = float(double(at.z) - double(eye->position.z));
      const float sx = float((double(at.x) - double(eye->position.x)) * double(scale));
      const float sy = float(double(dy) * double(scale));
      const double high = double(scale) * double(dz);
      return {float(double(sy) * eye->projCos + double(sx) * eye->projCos + eye->halfWidth),
              float(((double(sx) * eye->projSin + eye->halfHeight) - double(sy) * eye->projSin) - high)};
    };
    for (int32_t i = 0; i < steps; ++i) {
      if (i == steps - 1) continue;
      vector_3d from = path->stepList[i].destination, to = path->stepList[i + 1].destination;
      if (land != nullptr) {  // FIX (A): no terrain
        from.z = land->getTerrainElevation(from);
        to.z = land->getTerrainElevation(to);
      }
      const vector_2d a = project(from), b = project(to);
      ElementList->openGroup(-100000, 1);
      ElementList->add(new LineElement(a, b, 0xfe, nullptr, -100000, -1));
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0065e590 ?calcAttackChance@Elemental@@UAEMPAVGameObject@@JMJMPAJPAVvector_3d@@@Z
float Elemental::calcAttackChance(GameObject* target, int32_t aimLocation, float range, int32_t weapon,
                                  float modifiers, int32_t* rangeClass, vector_3d* targetPoint) {
  if (weapon >= numOther && weapon < numOther + numWeapons) {
    return Mover::calcAttackChance(target, aimLocation, range, weapon, modifiers, rangeClass, targetPoint);
  }
  return -1000.0f;
}

namespace {
// The missiles a shot sends and how many each carries (0x65eb64 on, 0x65f068 on): an SRM's or LRM's in clusters of its
// size, anything else in one. FIX (A): a cluster size of 0 (the original divides by it) sends none.
int32_t missileClusters(uint8_t type, int32_t missiles, int32_t& cluster) {
  cluster = 1;
  if (type != 1 && type != 2) return 1;
  const int32_t size = type == 1 ? ClusterSizeSRM : ClusterSizeLRM;
  if (size == 0) return 0;
  int32_t count = missiles / size;
  if (missiles % size != 0) count++;
  cluster = size;
  return count;
}

}

// 0x65efd4: the effect put at the end of weaponList. FIX (A): no weaponList.
void listWeaponFx(GameObject* fx) {
  if (fx != nullptr && weaponList != nullptr) weaponList->addNode(fx);
}

// The effect made for a master part's weapon FX number (0x65ebdc). FIX (A): a number past the table makes none.
GameObject* makeWeaponFx(const MasterComponent& master) {
  const uint32_t number = master.weapon.field;
  return number < 32 ? createObject(int32_t(weaponFXTable[number])) : nullptr;
}

// One shot added to a bullet's (up to 5) shots (0x65ecd1, 0x65ef0d, 0x65f174, 0x65f3fd).
void addBulletShot(GameObject* fx, const _WeaponShotInfo& shot) {
  if (fx->objectClass != 0x12) return;
  auto* bullet = static_cast<Bullet*>(fx);
  if (bullet->numShots == 5) return;
  _WeaponShotInfo copy = shot;
  _WeaponShotInfo& slot = bullet->shots[bullet->numShots++];
  slot.init(copy.attacker, copy.masterId, copy.damage, copy.hitLocation, copy.entryAngle);
}

// The effect joined to its owner and target (0x65ed30 to 0x65edf3, 0x65eec5 to 0x65efcf).
void connectWeaponFx(GameObject* fx, GameObject* owner, GameObject* target, int32_t bodyPart, const _WeaponShotInfo& shot,
                     uint32_t ownerHotSpot) {
  if (fx->objectClass == 0x12) {
    auto* bullet = static_cast<Bullet*>(fx);
    bullet->owner = owner;
    bullet->target = target;
    bullet->ownerHotSpot = ownerHotSpot;
    bullet->targetHotSpot = uint32_t(bodyPart);
  } else if (fx->objectClass == 0xe) {
    auto* laser = static_cast<Laser*>(fx);
    laser->owner.setWatcher(owner);
    laser->target.setWatcher(target);
    laser->ownerHotSpot = ownerHotSpot;
    laser->fieldA0 = bodyPart;
    laser->shot.init(shot.attacker, shot.masterId, shot.damage, shot.hitLocation, shot.entryAngle);
  } else {
    auto* beam = static_cast<ProjectileLaser*>(fx);
    beam->owner = owner;
    beam->target = target;
    beam->ownerHotSpot = ownerHotSpot;
    beam->targetHotSpot = uint32_t(bodyPart);
    beam->shot.init(shot.attacker, shot.masterId, shot.damage, shot.hitLocation, shot.entryAngle);
  }
}

// The effect joined to a point it misses at (0x65f26e, 0x65f3fd).
void connectMissedFx(GameObject* fx, GameObject* owner, vector_3d point, _WeaponShotInfo* shot, uint32_t ownerHotSpot) {
  if (fx->objectClass == 0x12)
    static_cast<Bullet*>(fx)->connect(owner, point, int32_t(ownerHotSpot));
  else if (fx->objectClass == 0xe)
    static_cast<Laser*>(fx)->connect(owner, point, shot, int32_t(ownerHotSpot));
  else
    static_cast<ProjectileLaser*>(fx)->connect(owner, point, shot, int32_t(ownerHotSpot));
}

// The hit location's body part (0x65ec80): its location's byte at +0x10. FIX (A): none past the unit's locations.
int32_t bodyPartOf(GameObject* target, int32_t hitLocation) {
  auto* unit = static_cast<Mover*>(target);
  if (unit->body == nullptr || hitLocation < 0 || hitLocation >= unit->numBodyLocations) return 0;
  return unit->body[hitLocation].field10;
}

// MCX.EXE 2.99.7.2601 @ 0x0065e730 ?fireWeapon@Elemental@@UAEJPAVGameObject@@MJJJPAVvector_3d@@@Z
// 1 status 1, 2, 4 or 5, 3 the weapon not ready, 4 no shot (sight, range, line of fire, no shots left, an aimed
// missile), 0 fired. FIX (A) (the original dereferences a null target at 0x65e992): none, 4.
int32_t Elemental::fireWeapon(GameObject* target, float, int32_t weapon, int32_t attackType, int32_t aimLocation,
                              vector_3d* targetPoint) {
  if (status == 5 || status == 4 || status == 1 || status == 2) return 1;
  if (isWeaponReady(weapon) == 0) return 3;
  float distance;
  if (target != nullptr) {
    if (target->objectClass == 0x1c &&
        double(static_cast<CameraDrone*>(target)->startTime) + 2.0 > double(events.scenarioTime))
      return 4;
    if (target->isDestroyed() != 0) return 4;
    if (lineOfSight(target) == 0) return 4;
    distance = distanceFrom(target->getPosition());
  } else {
    if (targetPoint == nullptr) return 4;
    if (lineOfSight(*targetPoint) == 0) return 4;
    distance = distanceFrom(*targetPoint);
  }
  const int32_t inRange = weaponInRange(weapon, distance);
  if (!(inNetworkGame() && !isNetworkServer()) && inRange == 0) return 4;
  const uint8_t masterId = inventory[weapon].masterId;
  const MasterComponent& master = MasterComponentList[masterId];
  if (master.weapon.missileType != 1 && master.weapon.missileType != 2 && master.weapon.missileType != 3) {
    if (target != nullptr) {
      if (lineOfFire(target) == 0) return 4;
    } else {
      if (targetPoint == nullptr) return 4;
      if (lineOfFire(*targetPoint) == 0) return 4;
    }
  }
  const int32_t shots = getWeaponShots(weapon);
  if (shots == 0) return 4;
  if (aimLocation != -1 && master.form == 9) return 4;
  if (target == nullptr) return 4;
  const float facing = target->relFacingTo(position, -1);
  const int32_t streak = master.weapon.flags & 1;
  int32_t rangeClass = 0;
  double exact = -1000.0;
  if (weapon >= numOther && weapon < numOther + numWeapons)
    exact = attackChanceExact(target, aimLocation, weapon, 0.0f, &rangeClass, nullptr);
  int32_t chance = crt_ftol(exact);
  const int32_t roll = RandomNumber(100);
  int32_t hitLocation = -2;
  if (pilot != nullptr) {
    int32_t tally;
    std::memcpy(&tally, pilot->field6c + 0x1c, 4);  // +0x88
    tally++;
    std::memcpy(pilot->field6c + 0x1c, &tally, 4);
  }
  if (roll < chance) {
    if (pilot != nullptr) {
      int32_t tally;
      std::memcpy(&tally, pilot->field6c + 0x3c, 4);  // +0xa8
      tally++;
      std::memcpy(pilot->field6c + 0x3c, &tally, 4);
    }
    if (aimLocation != -1) hitLocation = aimLocation;
  }
  MechWarrior* targetPilot = nullptr;
  const int32_t targetClass = target->objectClass;
  if (targetClass == 2 || targetClass == 3 || targetClass == 4 || targetClass == 8) {
    targetPilot = target->getPilot();
    if (targetPilot != nullptr) targetPilot->updateAttackerStatus(uint32_t(partId), events.scenarioTime);  // FIX (A): no pilot
  }
  if (aimLocation != -1) {
    const vector_3d v = getVelocity();
    const double speed = std::sqrt((double(v.x) * double(v.x) + double(v.y) * double(v.y)) + double(v.z) * double(v.z));
    if (speed > 0.0) chance = 0;
  }
  startWeaponRecycle(weapon);
  if (roll < chance) {
    if (shots != 9999) deductWeaponShot(weapon, 1);
    GameObject* fx = nullptr;
    _WeaponShotInfo shot;
    int32_t bodyPart = 0;
    if (master.form == 9) {
      int32_t missiles = master.weapon.numMissiles;
      if (streak == 0) missiles = crt_ftol(double(missiles) * 0.5 + 0.5);
      int32_t shotDown = 0;
      if (target != nullptr) {
        missiles = target->fireAntiMissileSystem(missiles, shotDown);
        if (shotDown > 0) target->reduceAntiMissileAmmo(shotDown);
      }
      int32_t cluster;
      const int32_t count = missileClusters(master.weapon.missileType, missiles, cluster);
      if (count != 0 && (fx = makeWeaponFx(master)) != nullptr) {
        for (int32_t i = 0; i < count; i++) {
          if (cluster > missiles) cluster = missiles;
          missiles -= cluster;
          if (aimLocation == -1) hitLocation = target->calcHitLocation(this, weapon, 0, attackType);
          Assert(hitLocation != -2, 0, " Elemental.FireWeapon: Bad Hit Location ");
          if (i == 0 && target->objectClass == 2) bodyPart = bodyPartOf(target, hitLocation);
          shot.init(this, masterId, float(double(master.weapon.damage) * double(cluster)), hitLocation, facing);
          addBulletShot(fx, shot);
        }
        connectWeaponFx(fx, this, target, bodyPart, shot);
        listWeaponFx(fx);
      }
    } else {
      if (aimLocation == -1) hitLocation = target->calcHitLocation(this, weapon, 0, attackType);
      Assert(hitLocation != -2, 0, " Elemental.FireWeapon: Bad Hit Location ");
      shot.init(this, masterId, master.weapon.damage, hitLocation, facing);
      fx = makeWeaponFx(master);
      if (fx != nullptr) {
        if (target->objectClass == 2) bodyPart = bodyPartOf(target, hitLocation);
        addBulletShot(fx, shot);
        connectWeaponFx(fx, this, target, bodyPart, shot);
        listWeaponFx(fx);
      }
    }
  } else if (streak == 0) {
    if (shots != 9999) deductWeaponShot(weapon, 1);
    _WeaponShotInfo shot;
    if (master.form == 9) {
      int32_t missiles = crt_ftol(double(master.weapon.numMissiles) * 0.5 + 0.5);
      int32_t cluster;
      const int32_t count = missileClusters(master.weapon.missileType, missiles, cluster);
      GameObject* fx;
      if (count != 0 && (fx = makeWeaponFx(master)) != nullptr) {
        for (int32_t i = 0; i < count; i++) {
          if (cluster > missiles) cluster = missiles;
          missiles -= cluster;
          shot.init(this, masterId, float(double(master.weapon.damage) * double(cluster)), -1, facing);
          addBulletShot(fx, shot);
        }
        const float x = float(double(RandomNumber(50)) - 25.0);
        const float y = float(double(RandomNumber(crt_ftol(25.0 * 2.0))) - 25.0);
        const float z = float(double(RandomNumber(crt_ftol(0.0 * 2.0))) - 0.0);
        const vector_3d at = target->getPosition();
        connectMissedFx(fx, this, {float(double(x) + double(at.x)), float(double(y) + double(at.y)),
                                   float(double(z) + double(at.z))}, &shot);
        listWeaponFx(fx);
      }
    } else {
      shot.init(this, masterId, master.weapon.damage, -1, facing);
      GameObject* fx = makeWeaponFx(master);
      const float x = float(double(RandomNumber(50)) - 25.0);
      const float y = float(double(RandomNumber(crt_ftol(25.0 * 2.0))) - 25.0);
      const float z = float(double(RandomNumber(crt_ftol(0.0 * 2.0))) - 0.0);
      const vector_3d at = target->getPosition();
      if (fx != nullptr) {
        addBulletShot(fx, shot);
        connectMissedFx(fx, this, {float(double(at.x) + double(float(25.0 + double(x)))),
                                   float(double(at.y) + double(float(double(y) + 25.0))),
                                   float(double(at.z) + double(float(0.0 + double(z))))}, &shot);
        listWeaponFx(fx);
      }
    }
  }
  if (targetPilot != nullptr) targetPilot->triggerAlarm(0, uint32_t(partId));
  if ((alignment == 1 || alignment == -1) && isRevealed() == 0) {
    ObjectQueueNode* list = alignment == 1 ? clanMechList : innerSphereMechList;
    if (list != nullptr && events.scenario != nullptr && land != nullptr) {  // FIX (A): no list, scenario or land
      for (BaseObject* mech = list->head; mech != nullptr; mech = mech->queueNext) {
        if (double(events.scenario->sightRange) > double(distanceFrom(static_cast<GameObject*>(mech)->getPosition()))) {
          land->markRadiusSeen(position, frame.j, 360.0f, events.scenario->field27c, alignment == 1 ? 2 : 1);
          break;
        }
      }
    }
  }
  if (group != nullptr) group->handleMateFiredWeapon(uint32_t(partId));
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0065a8b0 ?loadElementalGameSystem@@YAJPAVFitIniFile@@@Z (loadElementalGameSystem)
// gamesys.fit's elemental figures: the damage of a collision and the range under which a target isn't jumped to.
int32_t loadElementalGameSystem(FitIniFile* gameSystemFile) {
  int32_t result = gameSystemFile->seekBlock("Elemental:Collision");
  if (result != 0) return result;
  if ((result = gameSystemFile->readIdFloat("DamageOnImpact", elmDamageOnImpact)) != 0) return result;
  if ((result = gameSystemFile->seekBlock("Elemental:Combat")) != 0) return result;
  result = gameSystemFile->readIdFloat("NoJumpRange", ElementalTargetNoJumpDistance);
  Assert(result == 0, 0, " Unable to find Elemental NoJumpRange in gamesys.fit ");
  return 0;
}
