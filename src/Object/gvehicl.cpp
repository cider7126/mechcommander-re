// The original's L:\mcx\Object\Gvehicl.cpp (the type). docs/objects.md.
#include "Object/gvehicl.h"
#include "crt/fixed.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "Appear/apprtype.h"
#include "Lib/Cident.h"
#include "Lib/Heap.h"
#include "Lib/cvmath.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "Camera/camera.h"
#include "Camera/camlist.h"
#include "Engine/ceglist.h"
#include "Engine/elements.h"
#include "Object/aictrl.h"
#include "Object/artlry.h"
#include "Object/bridge.h"
#include "Object/bullet.h"
#include "Object/group.h"
#include "Object/laser.h"
#include "Object/prjlase.h"
#include "Object/collsn.h"
#include "Object/cmponent.h"
#include "Object/contact.h"
#include "Object/elemntl.h"
#include "Object/explode.h"
#include "Object/gvehctrl.h"
#include "Object/gvehdyn.h"
#include "Object/mech.h"
#include "Object/netctrl.h"
#include "Object/object.h"
#include "Object/objque.h"
#include "Object/plyrctrl.h"
#include "Object/smoke.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Vfx/vfx.h"
#include "crt/acos.h"
#include "gui/aobject.h"
#include "Object/wchunk.h"
#include "ai/move.h"
#include "crt/ftol.h"
#include "crt/x87cmp.h"
#include "fixes/fixes.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "iface/iface.h"
#include "main.h"
#include "mission/scenario.h"
#include "network/multplyr.h"
#include "sprite/gvactor.h"
#include "sprite/lactor.h"
#include "sprite/puactor.h"
#include "upgrades/widescreen/battlefield.h"
#include "crt/x87trig.h"

int32_t DefaultGroundVehicleCrashAvoidSelf = 1;
int32_t DefaultGroundVehicleCrashAvoidPath = 1;
int32_t DefaultGroundVehicleCrashBlockSelf = 1;
int32_t DefaultGroundVehicleCrashBlockPath = 1;
float DefaultGroundVehicleCrashYieldTime = 2.0f;
float gvWalkSpeed = 0.0f;  // 0x007de51c
float TileThrottleMultiplier[177];
float OverlayThrottleMultiplier[225];
float gvSweepTime = 0.0f;
int32_t GroundVehicleAttackerMoveModifier[4] = {0, 10, 100, 0};  // 0x0078fd50
float gvCollisionThreshold = 0.0f;                               // 0x007de508
float gvObjectCollisionThreshold = 0.0f;                         // 0x007de50c
float gvTonnageCollisionThreshold = 0.0f;                        // 0x007de510
float gvTreeDeflection = 0.0f;                                   // 0x007de514
float gvHillSpeedFactor = 0.0f;  // 0x007de520
float WarpFactor = 0.0f;         // 0x007a9e30
int32_t MineSweepThrottle = 0;
int32_t MineLayThrottle = 0;

namespace {
[[maybe_unused]] const bool throttleTablesFilled = [] {
  std::fill(std::begin(TileThrottleMultiplier), std::end(TileThrottleMultiplier), 1.0f);
  std::fill(std::begin(OverlayThrottleMultiplier), std::end(OverlayThrottleMultiplier), 1.0f);
  return true;
}();
}  // namespace
int32_t DefaultPilotId = 653;
char marineProfileName[80] = "PEM00001";
int32_t NumMarines = 0;
int32_t GroundVehicleCriticalHitTable[11] = {63, 1, 1, 1, 1, 1, 1, 6, 8, 11, 6};  // 0x0078fd60

// MCX.EXE 2.99.7.2601 @ 0x006692e0 ?init@GroundVehicleType@@QAEXXZ (GroundVehicleType::init)
void GroundVehicleType::init() {
  crashAvoidSelf = DefaultGroundVehicleCrashAvoidSelf;
  crashAvoidPath = DefaultGroundVehicleCrashAvoidPath;
  crashBlockSelf = DefaultGroundVehicleCrashBlockSelf;
  crashBlockPath = DefaultGroundVehicleCrashBlockPath;
  id = 0;
  name = nullptr;
  alignment = 0;
  chassis = 0;
  tonnageClass = 0;
  field40 = 0;
  field44 = 0;
  field48 = 0;
  field54 = 0;
  field60 = 0;
  ammoTruck = 0;
  mineSweeper = 0;
  refitPoints = 0;
  minesToLay = 0;
  elementalCarrier = 0;
  crashYieldTime = DefaultGroundVehicleCrashYieldTime;
  seats = 0;
  explosionDamage = 0;
  explosionRadius = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0066a220 ?createInstance@GroundVehicleType@@UAEPAVBaseObject@@XZ (GroundVehicleType::createInstance)
GameObject* GroundVehicleType::createInstance() {
  auto* object = new (0x948) GroundVehicle;
  if (object == nullptr) return nullptr;
  object->BaseObject::init();
  object->GameObject::init();
  object->BigGameObject::init();
  object->frame.resetToWorldFrame();
  object->statusChunk.init();
  object->moveChunk.init();
  object->Mover::init();
  object->GroundVehicle::init();
  if (object->init(this) != 0) return nullptr;
  object->field08 = int32_t(NextIdNumber++);
  return object;
}

// MCX.EXE 2.99.7.2601 @ 0x00669860 ?handleCollision@GroundVehicleType@@UAEHPAVGameObject@@0@Z (GroundVehicleType::handleCollision)
int32_t GroundVehicleType::handleCollision(GameObject* collidee, GameObject* collider) {
  if (objectTypeHooks.handleCollision != nullptr) return hookCollision(this, collidee, collider);
  if (inNetworkGame() && !isNetworkServer()) return 0;  // MPlayer +0x2e8
  GameObject* const self = collidee;
  auto turn = [self](double angle) {
    const float s = float(crtSin(angle)), c = float(crtCos(angle));
    frame_of_ref f = self->getFrame();
    const vector_3d oldI = f.i;
    f.i = f.i * c + f.j * s;
    f.j = f.j * c - oldI * s;
    self->setFrame(f);
  };
  auto stillFree = [self, collider]() {
    return self->getCollisionFreeFrom() == collider &&
           double(self->getCollisionFreeTime()) >= double(events.scenarioTime);  // (NaN: not free, 0x6698d6)
  };
  auto freeFrom = [self, collider]() {
    self->setCollisionFreeFrom(collider);
    self->setCollisionFreeTime(float(double(events.scenarioTime) + 2.0));
  };
  auto shotBy = [self, collider](float damage) {
    _WeaponShotInfo shot;
    const int32_t hitLocation = self->calcHitLocation(collider, -1, 1, 0);
    const float angle = self->relFacingTo(collider->getPosition(), -1);
    shot.init(collider, -1, damage, hitLocation, angle);
    self->handleWeaponHit(&shot, inNetworkGame() ? 1 : 0);
  };
  const double halfPi = 1.5707963267910001;  // 0x0077cb50
  const float speed = static_cast<GroundVehicleDynamicsType*>(dynamics)->maxVelocity;  // +0x5c +0x14
  const bool moves = speed < 0.0f || speed > 0.0f;  // (C3: 0 or NaN, 0x669912)
  switch (collider->objectClass) {
    case 0x1d:  // 0x006698b3
      if (stillFree()) return 0;
      freeFrom();
      if (moves) {
        turn(halfPi);
        self->getVelocity();
      }
      static_cast<Mover*>(self)->bounceToAdjCell();
      break;
    case 2:
    case 3:
    case 4: {  // 0x00669a30
      MechWarrior* mine = self->getPilot();
      MechWarrior* theirs = collider->getPilot();
      // FIX (A): docs/fixes.md (GroundVehicleType::handleCollision): either with no pilot, nothing (the original
      // reads the pilots' +0x68 through address 0).
      if (mine == nullptr || theirs == nullptr) return 0;
      const bool sameSide = mine->alignment == theirs->alignment;
      if (collider->objectClass == 4 && static_cast<Elemental*>(collider)->typeCanJump == 0) return 0;  // +0x8cc
      if (sameSide) return 0;
      if (mine->curTacOrder.getRamTarget() != collider && theirs->curTacOrder.getRamTarget() != self) return 0;
      if (stillFree()) return 0;
      freeFrom();
      if (moves) {
        turn(halfPi);
        self->getVelocity();
        static_cast<Mover*>(self)->bounceToAdjCell();
      }
      shotBy(1.0f);  // 0x3f800000
      break;
    }
    case 0x10:
    case 0x1b: {  // 0x00669cad
      if (stillFree()) return 0;
      freeFrom();
      // 45 degrees (0x0077d420), 135 (0x0077d41c) for a building past the threshold (C0 or C3: 45)
      const float degrees = collider->getObjectType()->extentRadius > gvObjectCollisionThreshold ? 135.0f : 45.0f;
      turn(double(degrees) * 0.0174532925199);  // 0x0077c2a0
      static_cast<Mover*>(self)->bounceToAdjCell();
      shotBy(float(double(collider->getTonnage()) * 0.01 + 0.5));  // 0x0077c0c8, 0x0077aa30
      break;
    }
    case 0x15: {  // 0x00669ed0
      if (stillFree()) return 0;
      freeFrom();
      collider->getObjectType();
      double deflection = 0.0;
      if (!(double(tonnageClass) >= double(gvTonnageCollisionThreshold)))  // +0x3c
        deflection = double(gvTonnageCollisionThreshold) / double(tonnageClass) * double(gvTreeDeflection);
      if (deflection > 0.0) turn(deflection * 0.0174532925199);
      break;
    }
    default:
      return 0;
  }
  // FIX (A): docs/fixes.md (GroundVehicleType::handleCollision): no sound system, no sound.
  if (soundSystem != nullptr) soundSystem->playDigitalSample(4, 1, self, 0, 0);  // 0x0066a0dd
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0066a120 ?handleDestruction@GroundVehicleType@@UAEHPAVGameObject@@0@Z (GroundVehicleType::handleDestruction)
// FIX (A): no pilot, none told (the original tells address 0 after its Fatal); no home team, an enemy's. docs/fixes.md.
int32_t GroundVehicleType::handleDestruction(GameObject* collidee, GameObject* collider) {
  Mover* vehicle = static_cast<Mover*>(collidee);
  MechWarrior* pilot = vehicle->getPilot();
  if (pilot == nullptr) Fatal(0, " No Pilot in this vehicle! ");
  if (vehicle->getPoint() == vehicle) vehicle->group->setPoint(nullptr);  // 0x66a152
  if (vehicle->sensor != nullptr) vehicle->sensor->disable();
  vehicle->field794 = 0.0f;
  if (vehicle->checkMapEdge != 0) {
    if (pilot != nullptr) pilot->triggerAlarm(8, 0);
  } else {
    if (pilot != nullptr) pilot->triggerAlarm(7, collider != nullptr ? uint32_t(collider->partId) : 0u);
    std::memset(vehicle->field798, 0, sizeof vehicle->field798);
    vehicle->status = 2;
    if (homeTeam != nullptr && vehicle->getAlignment() == homeTeam->alignment)
      friendlyDestroyed = 1;
    else
      enemyDestroyed = 1;
  }
  interfaceRemoveMech(vehicle->partId);  // 0x6d05f0
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00669360 ?destroy@GroundVehicleType@@UAEXXZ (GroundVehicleType::destroy)
void GroundVehicleType::destroy() {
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

// MCX.EXE 2.99.7.2601 @ 0x006693b0 ?init@GroundVehicleType@@UAEJPAVFile@@K@Z (GroundVehicleType::init)
// Header's FileType must be "GroundVehicleType" (else -1); Dynamics' Type must be 2 (else -0x5fffd). The ammo
// truck, refit, mine and carrier keys are read without checking.
int32_t GroundVehicleType::init(File* objFile, uint32_t fileSize) {
  static const char* const kStructure[5] = {"Front", "Left", "Right", "Rear", "Turret"};
  FitIniFile fit;
  int32_t result = fit.open(objFile, fileSize, 50);
  if (result != 0) return result;
  if ((result = fit.seekBlock("Header")) != 0) return result;
  char fileType[128];
  if ((result = fit.readIdString("FileType", fileType, 127)) != 0) return result;
  if (std::strcmp(fileType, "GroundVehicleType") != 0) return -1;
  if ((result = fit.seekBlock("General")) != 0) return result;
  if ((result = fit.readIdULong("ID", id)) != 0) return result;
  uint8_t type = 0;
  if ((result = fit.readIdUChar("Alignment", type)) != 0) return result;
  alignment = unitAlignmentByte(type);
  // FIX (A): the original copies its uninitialized buffer when Name is missing (every unit on the disc has one).
  char unitName[128] = {};
  fit.readIdString("Name", unitName, 127);
  name = copyUnitName(unitName);
  if ((result = fit.readIdUChar("Chassis", chassis)) != 0) return result;
  if ((result = fit.readIdFloat("TonnageClass", tonnageClass)) != 0) return result;
  fit.readIdBoolean("AmmoTruck", ammoTruck);
  fit.readIdLong("RefitPoints", refitPoints);
  fit.readIdBoolean("MineSweeper", mineSweeper);
  fit.readIdLong("MinesToLay", minesToLay);
  fit.readIdBoolean("ElementalCarrier", elementalCarrier);
  fit.readIdUChar("Seats", seats);
  Assert(seats < 5, seats, "Too many seats");
  if (fit.readIdFloat("ExplosionRadius", explosionRadius) != 0) explosionRadius = 0.0f;
  if (fit.readIdFloat("ExplosionDamage", explosionDamage) != 0) explosionDamage = 0.0f;
  if ((result = fit.seekBlock("InternalStructure")) != 0) return result;
  for (int i = 0; i < 5; i++) {
    if ((result = fit.readIdUChar(kStructure[i], internalStructure[i])) != 0) return result;
  }
  if ((result = fit.seekBlock("Dynamics")) != 0) return result;
  uint32_t dynamicsType = 0;
  if ((result = fit.readIdULong("Type", dynamicsType)) != 0) return result;
  if (dynamicsType != 2) return -0x5fffd;
  dynamics = new (0x1c) GroundVehicleDynamicsType;
  if (dynamics == nullptr) return -0x5fffe;
  if ((result = dynamics->init(&fit)) != 0) return result;
  if (fit.seekBlock("MovementSystem") == 0) {
    int32_t value = 0;
    if (fit.readIdLong("CrashAvoidSelf", value) == 0) crashAvoidSelf = value;
    if (fit.readIdLong("CrashAvoidPath", value) == 0) crashAvoidPath = value;
    if (fit.readIdLong("CrashBlockSelf", value) == 0) crashBlockSelf = value;
    if (fit.readIdLong("CrashBlockPath", value) == 0) crashBlockPath = value;
    float yield = 0.0f;
    if (fit.readIdFloat("CrashYieldTime", yield) == 0) crashYieldTime = yield;
  }
  return ObjectType::init(&fit);
}

// MCX.EXE 2.99.7.2601 @ 0x0066a340 ?isCaptureable@GroundVehicle@@UAEHXZ (GroundVehicle::isCaptureable)
// One that was captured or leaves salvage, not yet captured and not destroyed.
int32_t GroundVehicle::isCaptureable() {
  if (field8c4 != 0 || salvage != nullptr) {
    if (isCaptured() == 0 && isDestroyed() == 0) return 1;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0066a390 ?getRefitPoints@GroundVehicle@@UAEMXZ (GroundVehicle::getRefitPoints)
// A refit vehicle's points left (its fifth armor location's), none for another. FIX (A): no armor block, none.
float GroundVehicle::getRefitPoints() {
  if (canRefit == 0 || armor == nullptr) return 0.0f;
  return static_cast<const MoverArmorLocation*>(armor)[4].cur;
}

// MCX.EXE 2.99.7.2601 @ 0x0066a3b0 ?burnRefitPoints@GroundVehicle@@UAEHM@Z (GroundVehicle::burnRefitPoints)
// Spends the points when it has that many: 1, else 0 and nothing spent. FIX (A): no armor block, none spent.
int32_t GroundVehicle::burnRefitPoints(float points) {
  if (canRefit == 0 || armor == nullptr) return 0;
  float& left = static_cast<MoverArmorLocation*>(armor)[4].cur;
  if (points > left) return 0;
  left = left - points;
  return 1;
}

// ---- GroundVehicle.

namespace {

// The Mover bytes +0xdc, +0xe4 and +0xe8 sit inside its name (+0xc8).
uint8_t* nameAt(Mover* m, int32_t offset) { return reinterpret_cast<uint8_t*>(m->name) + (offset - 0xc8); }

// An item's fields init(FitIniFile) gives every kind alike (0x66b055, 0x66b1f3, 0x66b3da).
void startItem(MoverInventoryItem& item) {
  item.health = uint8_t(MasterComponentList[item.masterId].health);
  item.broken = 0;
  item.amount = 1;
  item.ammoType = -1;
  item.readyTime = 0.0f;
  item.field14 = 0xff;
}

}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x0066a5b0 ?init@GroundVehicle@@UAEXXZ (GroundVehicle::init)
void GroundVehicle::init() {
  objectClass = 3;
  body = static_cast<MoverBodyLocation*>(heapObjectNew(objectCache, sizeof(MoverBodyLocation) * 5, 100));
  numBodyLocations = 5;
  armor = objectCache->malloc(0x28);
  field8a4 = 1;
  field8a8 = 1;
  field8b4 = 1;
  numArmorLocations = 5;
  turretRotation = 0.0f;
  field8b0 = 0;
  smoke = nullptr;
  statusWindow = 0;
  field8c4 = 0;
  std::memset(field7c4, 0, 4);
  refitPartner = nullptr;
  canRefit = 0;
  refitting = 0;
  field8d4 = -1.0f;
  layingMines = 0;
  minesToLay = 0;
  canCarry = 0;
  for (GameObject*& carriedUnit : carried) carriedUnit = nullptr;
  for (MechWarrior*& seatPilot : seatPilots) seatPilot = nullptr;
  seats = 0;
  field78 = 0;
  field8e4 = -1;
  field8e0 = -1;
  field934 = 0;
  mineWaitTime = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0066a6b0 ?init@GroundVehicle@@UAEJPAVObjectType@@@Z (GroundVehicle::init)
int32_t GroundVehicle::init(ObjectType* objType) {
  int32_t result = GameObject::init(objType);
  if (result != 0) return result;
  auto* type = static_cast<GroundVehicleType*>(objType);
  field24 = 1;
  for (int32_t i = 0; i < 5; ++i) {
    body[i].maxStructure = type->internalStructure[i];  // 0x66a6da
    *reinterpret_cast<int32_t*>(body[i].field00) = 0;
    body[i].state = 0;
    body[i].data = nullptr;
  }
  alignment = type->alignment;
  *reinterpret_cast<int32_t*>(nameAt(this, 0xe8)) = type->field48;
  crashBlockSelf = type->crashBlockSelf;
  *nameAt(this, 0xdc) = type->chassis;
  std::memcpy(field7c4, &type->ammoTruck, 4);
  crashAvoidSelf = type->crashAvoidSelf;
  std::memcpy(nameAt(this, 0xe4), &type->tonnageClass, 4);
  crashAvoidPath = type->crashAvoidPath;
  crashBlockPath = type->crashBlockPath;
  crashYieldTime = type->crashYieldTime;
  if (type->refitPoints != 0) canRefit = 1;
  mineSweeper = type->mineSweeper;
  minesToLay = type->minesToLay;
  if (minesToLay > 0) layingMines = 1;
  canCarry = type->elementalCarrier;
  seats = type->seats;
  control = nullptr;
  DynamicsType* dynamicsType = type->dynamics;
  dynamics = dynamicsType != nullptr ? dynamicsType->createInstance() : nullptr;  // FIX (A): 0x66a7ab, no type
  if (dynamics == nullptr) return -0x5fff8;
  if ((result = dynamics->init(dynamicsType, this)) != 0) return result;
  // FIX (A): no appearance type list (0x66a7e2).
  AppearanceType* appType =
      appearanceTypeList != nullptr ? appearanceTypeList->getAppearance(uint32_t(type->appearanceType), 0) : nullptr;
  if (appType == nullptr) return -0x2fff7;
  const uint32_t appearanceClass = uint32_t(type->appearanceType) & 0xff000000;
  if (appearanceClass == 0x5000000) {
    auto* actor = new GVAppearance;
    appearance = actor;
    if (actor == nullptr) return -0x2ffff;
    if ((appType->appearanceNum & 0xff000000) != 0x5000000) return -0x2fff6;
    if ((result = actor->init(appType, this)) != 0) return result;
    field8b8 = 1;
    field8b4 = 1;
  } else if (appearanceClass == 0x9000000) {
    auto* actor = new PUAppearance;
    appearance = actor;
    if (actor == nullptr) return -0x2ffff;
    if ((appType->appearanceNum & 0xff000000) != 0x9000000) return -0x2fff6;
    if ((result = actor->init(appType, this)) != 0) return result;
    field8b8 = 0;
    field8b4 = 0;
  }
  objectClass = 3;
  field7c8 = 1000.0f;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0066a970 ?setControl@GroundVehicle@@UAEJKKJ@Z (GroundVehicle::setControl)
int32_t GroundVehicle::setControl(uint32_t controlType, uint32_t dataType, int32_t) {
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
    auto* ai = new (0x14) GroundVehicleAIControl;
    control = ai;
    if (ai == nullptr) return -0x5fffc;
    if ((result = ai->init(this)) != 0) return result;
  } else if (controlType == 3) {
    dropControl();
    auto* net = new (0x14) GroundVehicleNetControl;
    control = net;
    if (net == nullptr) return -0x5fffc;
    if ((result = net->init(this)) != 0) return result;
  } else {
    return -0x5fffb;
  }
  if (dataType != 2 && dataType != 0xffffffff) return -0x5fff9;
  ControlData* data = new (0x18) GroundVehicleControlData;
  control->data = data;
  if (data == nullptr) return -0x5fffa;
  return data->init(0);
}

// MCX.EXE 2.99.7.2601 @ 0x0066ab80 ?init@GroundVehicle@@UAEJPAVFitIniFile@@@Z (GroundVehicle::init)
int32_t GroundVehicle::init(FitIniFile* file) {
  static const char* const kBlocks[5] = {"Front", "Left", "Right", "Rear", "Turret"};
  int32_t result = file->seekBlock("Header");
  if (result != 0) return result;
  char text[256];
  if ((result = file->readIdString("FileType", text, 0x7f)) != 0) return result;
  if (std::strcmp(text, "GroundVehicleProfile") != 0) return -1;
  if ((result = file->seekBlock("General")) != 0) return result;
  // FIX (A): the buffer starts empty (the original's is uninitialized, 0x66ac53).
  char crewName[128] = {};
  file->readIdString("Crew", crewName, 0x7f);
  crew = static_cast<char*>(systemHeap->malloc(uint32_t(std::strlen(crewName) + 1)));
  if (crew != nullptr) std::strcpy(crew, crewName);  // FIX (A): no test of 0x66ac6e's answer in the original
  if (file->readIdBoolean("NotMineYet", notMineYet) != 0) notMineYet = 1;
  if (file->readIdLong("DescIndex", descIndex) != 0) descIndex = -1;
  std::memset(text, 0, sizeof text);
  cLoadString(nullptr, uint32_t(descIndex + 700), text, 0xfe);
  ifaceName = static_cast<char*>(systemHeap->malloc(uint32_t(std::strlen(text) + 1)));
  if (ifaceName != nullptr) std::strcpy(ifaceName, text);  // FIX (A): no test of 0x66ad13's answer in the original
  if ((result = file->readIdLong("NameIndex", nameIndex)) != 0) return result;
  if ((result = file->readIdFloat("CurTonnage", tonnage)) != 0) return result;
  char statusByte = 0;
  if ((result = file->readIdChar("Status", statusByte)) != 0) return result;
  status = int32_t(statusByte);
  if ((result = file->readIdString("icon", name, 0x13)) != 0) return result;
  if (file->readIdLong("BattleRating", battleRating) != 0) battleRating = -1;
  if ((result = file->seekBlock("Engine")) != 0) return result;
  float engineTonnage = 0.0f;
  std::memcpy(&engineTonnage, field150 + 0x18, 4);
  result = file->readIdFloat("Tonnage", engineTonnage);
  std::memcpy(field150 + 0x18, &engineTonnage, 4);
  if (result != 0) return result;
  uint32_t rating = 0;
  std::memcpy(&rating, field150 + 0x1c, 4);
  result = file->readIdULong("Rating", rating);
  std::memcpy(field150 + 0x1c, &rating, 4);
  if (result != 0) return result;
  uint8_t speed = 0;
  if ((result = file->readIdUChar("MaxMoveSpeed", speed)) != 0) return result;
  maxMoveSpeed = float(speed);
  if (file->seekBlock("MovementSystem") == 0) {
    int32_t value = 0;
    if (file->readIdLong("CrashAvoidSelf", value) == 0) crashAvoidSelf = value;
    if (file->readIdLong("CrashAvoidPath", value) == 0) crashAvoidPath = value;
    if (file->readIdLong("CrashBlockSelf", value) == 0) crashBlockSelf = value;
    if (file->readIdLong("CrashBlockPath", value) == 0) crashBlockPath = value;
    float yield = 0.0f;
    if (file->readIdFloat("CrashYieldTime", yield) == 0) crashYieldTime = yield;
  }
  if ((result = file->seekBlock("Armor")) != 0) return result;
  if ((result = file->readIdUChar("Type", field104[0])) != 0) return result;
  float armorTonnage = 0.0f;
  std::memcpy(&armorTonnage, field104 + 4, 4);
  result = file->readIdFloat("Tonnage", armorTonnage);
  std::memcpy(field104 + 4, &armorTonnage, 4);
  if (result != 0) return result;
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
  field150[0] = 0;
  char blockName[128];
  int32_t i = 0;
  for (; i < numOther; ++i) {
    std::snprintf(blockName, sizeof blockName, "Item:%d", i);
    if ((result = file->seekBlock(blockName)) != 0) return result;
    MoverInventoryItem& item = inventory[i];
    if ((result = file->readIdUChar("MasterID", item.masterId)) != 0) return result;
    startItem(item);
    item.data = nullptr;
    switch (MasterComponentList[item.masterId].form) {
      case 1:
        field134[0] = uint8_t(i);
        break;
      case 2: {
        field134[3] = uint8_t(i);
        SensorSystem* newSensor = sensorSystemManager->newSensor();
        sensor = newSensor;
        if (newSensor == nullptr) break;  // FIX (A): no test of 0x66b0cb's answer in the original
        newSensor->owner = this;
        newSensor->setRange(MasterComponentList[inventory[i].masterId].sensor.range);
        break;
      }
      case 4:
        field134[1] = uint8_t(i);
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
    else std::memset(ratings, 0, size_t(NumRangeRatings) * 8);  // FIX (A): the original goes on after 0x66b293
    // FIX (A): an effect number outside weaponFXTable loads nothing (0x66b2e8).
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
  for (int32_t location = 0; location < 5; ++location) {
    if ((result = file->seekBlock(kBlocks[location])) != 0) return result;
    MoverBodyLocation& spot = body[location];
    *reinterpret_cast<int32_t*>(spot.field00) = 0;
    uint8_t structure = 0;
    if ((result = file->readIdUChar("CurInternalStructure", structure)) != 0) return result;
    spot.curStructure = float(structure);
    const double fraction = double(structure) / double(spot.maxStructure);
    if (x87Equal(fraction, 0.0)) spot.state = 2;  // 0x66b4af
    else if (x87Below(0.5, fraction)) spot.state = 0;  // 0x66b4c4
    else spot.state = 1;
    auto* plate = static_cast<MoverArmorLocation*>(armor) + location;
    if ((result = file->readIdUChar("MaxArmorPoints", plate->max)) != 0) return result;
    uint8_t armorPoints = 0;
    if ((result = file->readIdUChar("CurArmorPoints", armorPoints)) != 0) return result;
    plate->cur = float(armorPoints);
    spot.data = nullptr;
  }
  calcAmmoTotals();
  auto findAmmoType = [this](MoverInventoryItem& item) {
    const uint8_t ammo = MasterComponentList[item.masterId].weapon.ammoMasterId;
    // FIX (A): no ammo totals table, no match (0x66b5b6 reads it unchecked).
    for (int32_t k = 0; ammoTypeTotals != nullptr && k < numAmmoTypes; ++k) {
      if (ammoTypeTotals[k * 3] == ammo) {
        item.ammoType = int16_t(k);
        break;
      }
    }
  };
  for (int32_t w = numOther; w < numOther + numWeapons; ++w) findAmmoType(inventory[w]);
  for (int32_t o = 0; o < numOther; ++o)
    if (inventory[o].masterId == MasterClanAntiMissileSystemID ||
        inventory[o].masterId == MasterInnerSphereAntiMissileSystemID)
      findAmmoType(inventory[o]);
  calcLongestRangeWeapon();
  calcWeaponEffectiveness(1);
  calcWeaponEffectiveness(0);
  maxCV = calcCV(1);
  curCV = calcCV(0);
  if (canRefit != 0) {  // 0x66b69e
    const uint8_t points = uint8_t(static_cast<GroundVehicleType*>(objectType)->refitPoints);
    auto* fifth = static_cast<MoverArmorLocation*>(armor) + 4;
    fifth->max = points;
    fifth->cur = float(points);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0066b8b0 ?destroy@GroundVehicle@@UAEXXZ (GroundVehicle::destroy)
void GroundVehicle::destroy() {
  systemHeap->free(crew);
  crew = nullptr;
  if (statusWindow != 0) {
    closeStatusWindow();  // 0x66b8dd, slot +0xf4
    statusWindow = 0;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0066b710 ?calcCV@GroundVehicle@@UAEJH@Z (GroundVehicle::calcCV)
int32_t GroundVehicle::calcCV(int maximum) {
  if (battleRating != -1) return battleRating;
  const MasterComponent* parts = MasterComponentList;
  double weapons = 0.0;
  for (int32_t i = numOther; i < numOther + numWeapons; ++i)
    if (maximum != 0 || inventory[i].broken == 0) weapons += double(parts[inventory[i].masterId].CV);
  const double speedFactor = (double(maxMoveSpeed) - 18.0) * (1.0 / 18.0) + 1.0;
  const double weaponValue = weapons * speedFactor;
  double value = 0.0;
  for (int32_t k = 0; k < 5; ++k)
    value += maximum != 0 ? double(body[k].maxStructure) : double(body[k].curStructure);
  for (int32_t k = 0; k < 5; ++k) {
    const auto* plate = static_cast<const MoverArmorLocation*>(armor) + k;
    value += maximum != 0 ? double(plate->max) : double(plate->cur);
  }
  float tonnageClass;
  std::memcpy(&tonnageClass, nameAt(this, 0xe4), 4);
  value += double(tonnageClass);
  int32_t row = 0;
  while (row < 5 && x87Below(double(TargetMoveModifierTable[row][0]), double(maxMoveSpeed))) ++row;  // 0x66b824
  // FIX (A): past the table's last row (0x66b82d) the next global's bits, read by name.
  int32_t modifier;
  if (row < 5)
    modifier = TargetMoveModifierTable[row][1];
  else
    std::memcpy(&modifier, &MechClassWeights[1], 4);
  value += double(int32_t(uint32_t(modifier) * 10u));
  for (int32_t k = 0; k < numOther; ++k)
    if (maximum != 0 || inventory[k].broken == 0) value += double(parts[inventory[k].masterId].CV);
  return crt_ftol(value + weaponValue);
}

// MCX.EXE 2.99.7.2601 @ 0x00672520 ?getTotalEffectiveness@GroundVehicle@@UAEMXZ (GroundVehicle::getTotalEffectiveness)
float GroundVehicle::getTotalEffectiveness() {
  if (isDestroyed() != 0 || isDisabled() != 0) return 0.0f;
  static const float kWounds[7] = {1.0f, 0.95f, 0.85f, 0.75f, 0.5f, 0.3f, 0.0f};
  const float speed = x87Equal(double(maxWeaponEffectiveness), 0.0)
                          ? 1.0f
                          : float(double(weaponEffectiveness) / double(maxWeaponEffectiveness));
  const auto* plates = static_cast<const MoverArmorLocation*>(armor);
  float part[5];
  for (int32_t k = 0; k < 4; ++k)
    part[k] = float(double(plates[k].cur) / double(plates[k].max) * 0.6 + 0.4);
  part[4] = 1.0f;
  if (!x87Equal(double(plates[4].max), 0.0)) part[4] = float(double(plates[4].cur) / double(plates[4].max) * 0.6 + 0.4);
  // FIX (A): no pilot (0x672661) and a wounds index outside kWounds (0x67266a) clamp to its ends.
  int32_t index = 0;
  if (MechWarrior* crewPilot = getPilot()) {
    index = crt_ftol(double(crewPilot->wounds));
    if (crewPilot->wounds != crewPilot->wounds) index = 0;
    if (index < 0) index = 0;
    if (index > 6) index = 6;
  }
  return float(double(kWounds[index]) * double(part[4]) * double(part[3]) * double(part[2]) * double(part[1]) *
               double(part[0]) * double(speed));
}

// MCX.EXE 2.99.7.2601 @ 0x0066d830 ?disable@GroundVehicle@@UAEXJ@Z (GroundVehicle::disable)
void GroundVehicle::disable(int32_t cause) {
  Mover::disable(cause);
  field794 = 0.0f;
  smoke = createObject(0x1c2);
  if (smoke != nullptr) {
    auto* puff = static_cast<Smoke*>(smoke);
    puff->setOwner(this);
    puff->setOwnerPosition(position);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0066dc40 ?createVehiclePilot@GroundVehicle@@QAEXXZ (GroundVehicle::createVehiclePilot)
void GroundVehicle::createVehiclePilot() {
  marine = static_cast<Mover*>(createObject(DefaultPilotId));
  if (marine == nullptr) {
    Fatal(uint32_t(-1), " Couldnt create Marine for vehicle ", nullptr);
    return;  // FIX (A): 0x66dc6d is Fatal, the original goes on
  }
  Mover* unit = marine;
  unit->setAwake(1);
  FullPathFileName name;
  name.init(profilePath, marineProfileName, ".fit");
  FitIniFile file;
  if (const int32_t err = file.open(name, READ, 50); err != 0)
    Fatal(uint32_t(err), " Unable to open Vehicle Marine Profile ", nullptr);
  if (static_cast<GameObject*>(unit)->init(&file) != 0) Fatal(uint32_t(-1), " Bad Vehicle Marine Profile File ", nullptr);
  file.close();
  MechWarrior* crewPilot = pilot;
  unit->setPilot(crewPilot);
  if (crewPilot != nullptr) {  // FIX (A): no test of the pilot at 0x66dd04 or at the tail (0x66de75)
    crewPilot->setVehicle(unit);
    crewPilot->lobotomy();
  }
  unit->setControl(2, 3, -1);
  unit->setTeam(getTeam());
  unit->setPosition(position);
  unit->setLastValidPosition(position);
  unit->setFrame(frame);
  if (auto* actor = static_cast<ElementalActor*>(static_cast<Appearance*>(unit->getAppearance()))) {
    actor->setGesture(0);
    actor->paletteIndex = getAlignment() == -1 ? 0x1d : 0x20;
  }
  unit->field08 = field08 + 1000;
  unit->setPartId(0xfff - NumMarines++);
  unit->setAlignment(getAlignment());
  if (ObjectQueueNode* list = getAlignment() == -1 ? clanMechList : innerSphereMechList)
    list->addNode(unit);
  unit->setExists(1);
  unit->setPotentialContact(0);
  GameObjectMap->addObject(unit);
  if (crewPilot != nullptr) {
    crewPilot->clearAttackOrders();
    crewPilot->clearMoveOrders();
    crewPilot->orderMoveToPoint(0, 1, 0, vector_3d{0.0f, 0.0f, 0.0f}, -1, 1);
  }
}

// ---- GroundVehicle movement.

namespace {

GroundVehicleControlData* controlOf(GroundVehicle* v) {
  return v->control != nullptr && v->control->data != nullptr ? static_cast<GroundVehicleControlData*>(v->control->data)
                                                                : nullptr;
}

// The type's dynamics rate at an offset (+4 turret, +8 yaw, +0xc pivot, +0x18 turret yaw limit).
// FIX (A): no type or dynamics, 0 (the original reads through 0).
int32_t dynamicsRate(GroundVehicle* v, int32_t GroundVehicleDynamicsType::*rate) {
  auto* type = static_cast<GroundVehicleType*>(v->objectType);
  if (type == nullptr || type->dynamics == nullptr) return 0;
  return static_cast<GroundVehicleDynamicsType*>(type->dynamics)->*rate;
}

// A network game (MPlayer set), and this machine not its server (its +0x2e8 clear).
bool networkGame() { return inNetworkGame(); }
bool networkClient() { return networkGame() && !isNetworkServer(); }

int32_t runningFlag(GroundVehicle* v, MechWarrior* pilot) {
  if (networkClient()) return v->moveChunk.run;
  return pilot != nullptr ? pilot->moveOrders.running : 0;
}

// The path point a step index names. FIX (A): an index outside the list, none (the original reads past it).
const vector_3d* stepPoint(const MovePath* path, int32_t index) {
  if (path == nullptr || index < 0 || index >= MAX_STEPS_PER_MOVEPATH) return nullptr;
  return &path->stepList[index].destination;
}

const vector_3d* currentPoint(const MovePath* path) {
  if (path == nullptr || path->numStepsWhenNotPaused <= 0 || path->curStep >= path->numStepsWhenNotPaused)
    return nullptr;
  return stepPoint(path, path->curStep);
}

// The byte at the original's +0x7bc (which way pivotTo turns toward a target, -1 not chosen yet).
int8_t& turnSide(GroundVehicle* v) { return *reinterpret_cast<int8_t*>(&v->field7bc); }

int8_t low8(int32_t value) { return int8_t(value & 0xff); }

}  // namespace

namespace {
// The word at the appearance's +0x74: a GVAppearance's state, or a PUAppearance's shapeHeight bits.
int32_t appearanceWord(GroundVehicle* v) {
  int32_t state;
  if (v->field8b8 != 0) {
    state = static_cast<GVAppearance*>(v->appearance)->state;
  } else {
    const float height = static_cast<PUAppearance*>(v->appearance)->shapeHeight;
    std::memcpy(&state, &height, sizeof state);
  }
  return state;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x0066c4e0 ?getSpeedState@GroundVehicle@@UAEJXZ (GroundVehicle::getSpeedState)
// 2 while its appearance's +0x74 is 1 (a GVAppearance's state), else 0. FIX (A): no appearance, 0.
int32_t GroundVehicle::getSpeedState() {
  if (appearance == nullptr) return 0;
  return appearanceWord(this) == 1 ? 2 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0066a310 ?getBodyState@GroundVehicle@@UAEJXZ (GroundVehicle::getBodyState)
// FIX (A): no appearance, -1 (Mover's).
int32_t GroundVehicle::getBodyState() {
  if (appearance == nullptr) return -1;
  return appearanceWord(this);
}

// MCX.EXE 2.99.7.2601 @ 0x0066a330 ?getThrottle@GroundVehicle@@UAEJXZ (GroundVehicle::getThrottle)
int32_t GroundVehicle::getThrottle() {
  // FIX (A): no control or orders, 0 (the original reads the throttle through address 0).
  GroundVehicleControlData* orders = controlOf(this);
  return orders != nullptr ? orders->throttle : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0066c3f0 ?calcThrottleLimits@GroundVehicle@@QAEXAAJ0@Z (GroundVehicle::calcThrottleLimits)
// Both limits scaled by the tile the vehicle stands on, then by the tile's overlay, each result cut to 16 bits.
// FIX (A): no position or map, or a tile off the map, the limits stay; a table entry past the table, 1.0.
void GroundVehicle::calcThrottleLimits(int32_t& low, int32_t& high) {
  if (objPosition == nullptr || GameMap == nullptr || GameMap->map == nullptr) return;
  const int64_t cell = int64_t(objPosition->row) * GameMap->width + objPosition->col;
  if (cell < 0 || cell >= int64_t(GameMap->width) * GameMap->height) return;
  const MapTile& tile = GameMap->map[cell];
  const uint32_t chassis = *nameAt(this, 0xdc);
  const uint32_t tileIndex = (tile.word0 & 0x7f) + chassis * 0x3b;
  const uint32_t overlayIndex = (tile.word1 & 0x7f) + chassis * 0x4b;
  const float tileScale = tileIndex < 177 ? TileThrottleMultiplier[tileIndex] : 1.0f;
  const float overlayScale = overlayIndex < 225 ? OverlayThrottleMultiplier[overlayIndex] : 1.0f;
  auto scaled = [](int32_t value, float scale) {
    return int32_t(int16_t(crt_ftol(std::floor(double(value) * double(scale)))));
  };
  const int32_t newHigh = scaled(high, tileScale);
  high = newHigh;
  const int32_t newLow = scaled(low, tileScale);
  low = newLow;
  high = scaled(newHigh, overlayScale);
  low = scaled(newLow, overlayScale);
}

// MCX.EXE 2.99.7.2601 @ 0x0066c500 ?updateMoveStateGoal@GroundVehicle@@QAEXXZ (GroundVehicle::updateMoveStateGoal)
// Chooses whether the next move step is driven forward or backward: it asks for the other way (moveModeGoal 2 or 1)
// once, when the step is more than the type's turret yaw limit off the vehicle's bearing and nearer the opposite one.
void GroundVehicle::updateMoveStateGoal() {
  MechWarrior* const p = pilot;
  if (p == nullptr) return;  // FIX (A): no pilot, nothing to choose
  MovePath* const path = p->getMovePath();
  const int32_t goal = p->moveOrders.moveModeGoal;
  if (path == nullptr || path->numSteps <= 0) {
    if (goal != 5 && goal != 3 && goal != 4) p->moveOrders.moveModeGoal = 1;
    return;
  }
  if (runningFlag(this, p) != 0) {
    p->moveOrders.moveModeGoal = 1;
    return;
  }
  vector_3d target;
  if (GameObject* object = p->getLastTarget()) {
    target = object->getPosition();
  } else if (p->curTacOrder.code == 0x11) {
    target = p->attackOrders.targetPoint;
  } else {
    p->moveOrders.moveModeGoal = 1;
    return;
  }
  const vector_3d* point = currentPoint(path);
  if (point == nullptr) return;
  const double delta = relFacingDelta(*point, target);
  const double maxYaw = double(dynamicsRate(this, &GroundVehicleDynamicsType::maxTurretYaw));
  if (p->moveOrders.moveModeGoal == 1) {
    if (!(delta > maxYaw) || !(180.0 - delta <= maxYaw) || p->moveOrders.field1dc0 != 0) return;
    p->moveOrders.field1dc0 = 1;
    p->moveOrders.moveModeGoal = 2;
  } else {
    if (!x87Below(maxYaw, 180.0 - delta) || delta > maxYaw || p->moveOrders.field1dc0 != 0) return;
    p->moveOrders.field1dc0 = 1;
    p->moveOrders.moveModeGoal = 1;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0066cdb0 ?updateTurret@GroundVehicle@@QAEXM@Z (GroundVehicle::updateTurret)
// Turns the turret toward the target (or the attack point), the vehicle's own turn (yawDelta) taken off; the
// turret's order is a share of the type's turret rate, none while within 2 degrees.
void GroundVehicle::updateTurret(float yawDelta) {
  MechWarrior* const p = pilot;
  GameObject* const target = p != nullptr ? p->getLastTarget() : nullptr;
  double angle;
  if (target != nullptr) {
    angle = double(relFacingTo(target->getPosition(), -1)) + double(turretRotation) + double(yawDelta);
  } else if (p != nullptr && p->curTacOrder.code == 0x11) {
    angle = double(relFacingTo(p->attackOrders.targetPoint, -1)) + double(turretRotation) + double(yawDelta);
  } else {
    angle = double(turretRotation);
  }
  if (x87Below(angle, -180.0))
    angle += 360.0;
  else if (angle > 180.0)
    angle -= 360.0;
  if (!(x87Below(angle, -2.0) || angle > 2.0)) return;
  GroundVehicleControlData* const orders = controlOf(this);
  if (orders == nullptr) return;  // FIX (A): no control or orders
  const double wanted = -angle;
  const float limit = float(double(dynamicsRate(this, &GroundVehicleDynamicsType::maxTurretYawRate)) *
                            double(shell.frameLength));
  double share = wanted;
  if (x87Below(double(limit), std::fabs(wanted))) share = x87Below(wanted, 0.0) ? -double(limit) : double(limit);
  orders->field08 = low8(crt_ftol(share / double(limit) * 64.0));
}

// MCX.EXE 2.99.7.2601 @ 0x0066bd90 ?pivotTo@GroundVehicle@@QAEHXZ (GroundVehicle::pivotTo)
// Turns the vehicle on the spot (throttle 0, steering, turret) while its move mode is a pivot (3 toward the next
// path point, 4 away from it, 5 toward the target); 1 while it does, 0 when the move goes on.
int32_t GroundVehicle::pivotTo() {
  MechWarrior* const p = pilot;
  if (p == nullptr) return 0;  // FIX (A): no pilot, nothing to pivot for
  MovePath* const path = p->getMovePath();
  const int32_t goal = p->moveOrders.moveModeGoal;
  const int32_t mode = p->moveOrders.moveMode;
  const int32_t running = runningFlag(this, p);
  vector_3d targetPoint;
  float targetFacing = 0.0f;
  int32_t hasTarget = 0;
  GameObject* const target = p->getLastTarget();
  const double pivotRate = double(dynamicsRate(this, &GroundVehicleDynamicsType::maxVehiclePivotRate));
  const float maxRate = float(pivotRate * double(shell.frameLength));
  if (target != nullptr) {
    targetPoint = target->getPosition();
    targetFacing = relFacingTo(targetPoint, -1);
    hasTarget = 1;
  } else if (p->curTacOrder.code == 0x11) {
    targetPoint = p->attackOrders.targetPoint;
    targetFacing = relFacingTo(targetPoint, -1);
    hasTarget = 1;
  }
  GroundVehicleControlData* const orders = controlOf(this);

  auto pivot = [&](float turn) {
    const double limit = pivotRate * double(shell.frameLength);
    if (x87Below(limit, std::fabs(double(turn)))) turn = turn > 0.0f ? float(limit) : float(-limit);
    if (orders != nullptr) {
      orders->field0a = low8(crt_ftol(double(turn) / limit * 64.0));
      orders->field10 = 1;
    }
    updateTurret(turn);
    return 1;
  };
  auto side = [&]() {
    if (turnSide(this) == -1) turnSide(this) = x87Below(targetFacing, 0.0) ? 0 : 1;
    return turnSide(this);
  };
  auto zeroThrottle = [&] {
    if (orders != nullptr) orders->throttle = 0;
  };

  if (mode == 3) {
    if (goal != 3 && goal != 1) {
      p->moveOrders.moveMode = 1;
    } else if (const vector_3d* point = currentPoint(path); point == nullptr) {
      p->moveOrders.moveModeGoal = 1;
    } else {
      zeroThrottle();
      const float facing = relFacingTo(*point, -1);
      if (!(x87Below(facing, -45.0) || facing > 45.0)) {
        p->moveOrders.moveMode = 1;
        if (p->moveOrders.field1dc0 != 0) p->moveOrders.field1dc0 = 0;
      } else {
        float turn = -facing;
        if (hasTarget != 0 && running == 0) {
          if (side() == 0) {
            if (!x87Below(facing, 0.0)) turn = float(360.0 - double(facing));
          } else if (x87Below(facing, 0.0)) {
            turn = float(-360.0 - double(facing));
          }
        }
        return pivot(turn);
      }
    }
  } else if (mode == 4) {
    if (goal != 4 && goal != 2) {
      p->moveOrders.moveMode = 1;
    } else if (const vector_3d* point = currentPoint(path); point == nullptr) {
      p->moveOrders.moveModeGoal = 1;
    } else {
      zeroThrottle();
      const float facing = relFacingTo(*point, -1);
      if (facing > -135.0 && x87Below(facing, 135.0)) {
        double wanted;
        if (hasTarget != 0 && running == 0)
          wanted = (side() == 0 ? 180.0 : -180.0) - double(facing);
        else
          wanted = (x87Below(facing, 0.0) ? -180.0 : 180.0) - double(facing);
        return pivot(float(wanted));
      }
      if (p->moveOrders.field1dc0 != 0) p->moveOrders.field1dc0 = 0;
      if (goal == 2)
        p->moveOrders.moveMode = 2;
      else
        p->moveOrders.moveModeGoal = 1;
    }
  } else if (mode == 5) {
    if (goal != 5) {
      p->moveOrders.moveMode = 1;
    } else if (running == 0 && hasTarget != 0) {
      zeroThrottle();
      const float facing = relFacingTo(targetPoint, -1);
      const double arc = double(getFireArc());
      if ((-arc > double(facing)) || (double(facing) > arc)) {
        float turn = -facing;
        double share = -double(facing);
        if (x87Below(double(maxRate), std::fabs(share))) {
          turn = share > 0.0 ? maxRate : -maxRate;
          share = double(turn);
        }
        if (orders != nullptr) {
          orders->field0a = low8(crt_ftol(share / double(maxRate) * 64.0));
          orders->field10 = 1;
        }
        updateTurret(turn);
        return 1;
      }
      p->moveOrders.moveModeGoal = 1;
    } else {
      p->moveOrders.moveModeGoal = 1;
    }
  } else if (goal == 5 || goal == 3 || goal == 4) {
    p->moveOrders.moveMode = goal;
  }
  if (!(p->moveOrders.yieldUntil > -1.0) && !(p->moveOrders.waitUntil > -1.0)) p->resumePath();
  turnSide(this) = -1;
  return 0;
}

namespace {
int32_t followMovePath(GroundVehicle* v, MechWarrior* p, MovePath* path, int8_t& steer, int8_t& throttle, float& turn,
                       int32_t& newMode) {
  int32_t done = 0;
  auto pause = [&](int32_t mode) {
    p->pausePath();
    newMode = mode;
  };
  if (path == nullptr || path->numSteps <= 0) {
    throttle = 0;
    return done;
  }
  if (path->curStep == path->numSteps) {
    done = 1;
    return done;
  }
  const vector_3d* step = stepPoint(path, path->curStep);
  if (step == nullptr) {  // FIX (A): a step past the list, no steps left
    throttle = 0;
    return done;
  }
  vector_3d point = *step;
  v->lastValidPosition = point;
  const float distance = v->distanceFrom(point);
  const float margin = MoveMarginOfError[path->curStep == path->numSteps - 1 ? 1 : 0];
  MaxVelocityMag = float(double(worldUnitsPerMeter) * 100.0);
  if (x87Below(double(distance), double(margin))) {
    p->moveOrders.rerouteTime = events.scenarioTime;
    path->curStep++;
    if (path->curStep >= path->numSteps) {
      done = 1;
      MaxVelocityMag = float(double(worldUnitsPerMeter) * double(distance));
      return done;
    }
    step = stepPoint(path, path->curStep);
    if (step == nullptr) {  // FIX (A)
      throttle = 0;
      return done;
    }
    point = *step;
  }
  const float facing = v->relFacingTo(point, -1);
  const int32_t mode = p->moveOrders.moveMode;
  const int32_t goal = p->moveOrders.moveModeGoal;
  if (mode == 1) {
    if (goal == 1) {
      throttle = 100;
      if (x87Below(facing, -5.0) || facing > 5.0) {
        turn = -facing;
        const double limit = double(dynamicsRate(v, &GroundVehicleDynamicsType::maxVehicleYawRate)) *
                             double(shell.frameLength);
        const float limitF = float(limit);
        if (x87Below(limit, std::fabs(double(turn)))) turn = turn > 0.0f ? limitF : -limitF;
        steer = low8(crt_ftol(double(turn) / double(limitF) * 64.0));
      }
    } else if (goal == 3) {
      pause(3);
    } else if (goal == 2 || goal == 4) {
      pause(4);
    } else {
      pause(1);
    }
  } else if (mode == 2) {
    if (goal == 1 || goal == 3) {
      pause(3);
    } else if (goal == 2) {
      throttle = -100;
      turn = x87Below(facing, 0.0) ? float(-(double(facing) + 180.0)) : float(-(double(facing) - 180.0));
      const double limit = double(dynamicsRate(v, &GroundVehicleDynamicsType::maxVehicleYawRate)) *
                           double(shell.frameLength);
      if (x87Below(limit, std::fabs(double(turn)))) {
        turn = turn > 0.0f ? float(limit) : float(-limit);
        throttle = -50;
      }
      steer = low8(crt_ftol(double(turn) / limit * 64.0));
    } else if (goal == 4) {
      pause(4);
    } else {
      pause(1);
    }
  } else if (goal == 1 || goal == 3) {
    pause(3);
  } else if (goal == 2 || goal == 4) {
    pause(4);
  }
  return done;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x0066c6f0 ?updateMovePath@GroundVehicle@@QAEHAAD0AAMAAJ22@Z (GroundVehicle::updateMovePath)
// Follows the path one step: the throttle and steering the next point asks for (mode and goal of the move), the
// hold or release of the path when this vehicle yields to the one it escorts, and the mine throttles. 1 when the
// path is done. low and high are the throttle limits; newMode is the move mode to take (-1 none).
int32_t GroundVehicle::updateMovePath(int8_t& steer, int8_t& throttle, float& turn, int32_t& newMode, int32_t&,
                                      int32_t& high) {
  MechWarrior* const p = pilot;
  if (p == nullptr) return 0;  // FIX (A): no pilot, no path
  GroundVehicleControlData* const orders = controlOf(this);
  MovePath* const path = p->getMovePath();
  throttle = orders != nullptr ? orders->throttle : int8_t(0);
  const int32_t running = p->moveOrders.running;
  turn = 0.0f;
  updateHustleTime();
  const bool hustling = x87Below(double(events.scenarioTime), double(lastHustleTime) + 2.0);
  Mover* const escorted = p->getPoint();
  const bool groupMove = p->curTacOrder.isGroupOrder() != 0 && p->curTacOrder.isMoveOrder() != 0;

  MechWarrior* other = nullptr;
  if (running == 0 && !hustling && escorted != nullptr && escorted->isDisabled() == 0 && escorted != this && groupMove) {
    other = escorted->getPilot();  // FIX (A): no pilot to compare with, no yielding
  }
  if (other != nullptr) {
    other->getMovePath();
    const float otherLeft = float(other->getMoveDistanceLeft());
    const double ownLeft = p->getMoveDistanceLeft();
    if (x87Below(ownLeft, double(otherLeft))) {
      if (getSpeedState() == 2) {
        if (!(p->moveOrders.waitUntil > -1.0)) p->moveOrders.waitUntil = float(double(events.scenarioTime) + 5.0);
      } else if (x87Below(double(p->moveOrders.waitUntil), double(events.scenarioTime))) {
        p->pausePath();
        const uint32_t held = 0x497423f0;
        std::memcpy(&p->moveOrders.waitUntil, &held, sizeof held);
      }
    } else {
      p->moveOrders.waitUntil = -1.0f;
      if (!(p->moveOrders.yieldUntil > -1.0)) p->resumePath();
    }
  } else {
    p->moveOrders.waitUntil = -1.0f;
  }

  int32_t done = followMovePath(this, p, path, steer, throttle, turn, newMode);

  if (mineSweeper != 0 && 0.0 < double(field8d4) && x87Below(double(field8d4), double(gvSweepTime)))
    high = MineSweepThrottle;
  if (layingMines != 0 && p->curTacOrder.fieldf0 == 1) high = MineLayThrottle;

  if (done != 0) {
    MovePath* const first = p->moveOrders.movePath[0];
    if (p->moveOrders.routeKind == 2 && first->globalStep < int32_t(p->moveOrders.numRouteSteps) - 1) done = 0;
    first->clear();
    throttle = 0;
  }
  return done;
}

// MCX.EXE 2.99.7.2601 @ 0x0066cca0 ?setNextMovePath@GroundVehicle@@QAEXAAD@Z (GroundVehicle::setNextMovePath)
void GroundVehicle::setNextMovePath(int8_t& throttle) {
  MechWarrior* const p = pilot;
  if (p == nullptr) return;  // FIX (A): no pilot
  if (p->fieldd74 != 0 && p->curTacOrder.isMoveOrder() != 0) {
    if (MovePath* path = p->moveOrders.movePath[0]) path->clear();
    return;
  }
  p->clearMoveOrders();
  throttle = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0066ccf0 ?setControlSettings@GroundVehicle@@QAEXAAD0AAMAAJ2@Z (GroundVehicle::setControlSettings)
// Hands the control its throttle (cut to the limits, none while it is -1) and steering, and whether to walk.
void GroundVehicle::setControlSettings(int8_t& steer, int8_t& throttle, float&, int32_t& low, int32_t& high) {
  MechWarrior* const p = pilot;  // FIX (A): no pilot, no path and not running
  MovePath* const path = p != nullptr ? p->getMovePath() : nullptr;
  const int32_t running = runningFlag(this, p);
  GroundVehicleControlData* const orders = controlOf(this);
  if (path == nullptr || path->numSteps == 0) throttle = 0;
  if (throttle != -1) {
    if (int32_t(throttle) < low)
      throttle = low8(low);
    else if (int32_t(throttle) > high)
      throttle = low8(high);
    if (orders != nullptr) orders->throttle = throttle;
  }
  if (steer != 0 && orders != nullptr) orders->field0a = steer;
  if (orders != nullptr) orders->field14 = running != 0 ? 0 : 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0066cf10 ?updateMovement@GroundVehicle@@UAEXXZ (GroundVehicle::updateMovement)
// Every frame: a disable, shutdown or start-up asked for sets the throttle and status; otherwise the pivot or the
// path followed sets the control's throttle, steering and turret.
void GroundVehicle::updateMovement() {
  GroundVehicleControlData* const orders = controlOf(this);
  if (orders == nullptr) return;  // FIX (A): no control or orders
  if (disableThisFrame != 0) {
    disableThisFrame = 0;
    shutDownThisFrame = 0;
    startUpThisFrame = 0;
    status = 1;
    orders->throttle = 0;
    return;
  }
  if (shutDownThisFrame != 0) {
    orders->throttle = 0;
    shutDownThisFrame = 0;
    startUpThisFrame = 0;
    status = 5;
    return;
  }
  if (startUpThisFrame != 0) {
    orders->throttle = 100;
    startUpThisFrame = 0;
    status = 0;
    return;
  }
  if (isCaptured() != 0 || isDisabled() != 0 || pilot == nullptr) {  // FIX (A): no pilot, no movement
    orders->throttle = 0;
    return;
  }
  if (double(field170) > -1.0) return;
  if (pivotTo() != 0) return;
  int32_t low = -100, high = 100, newMode = -1;
  int8_t steer = 0, throttle = 0;
  float turn = 0.0f;
  calcThrottleLimits(low, high);
  updateMoveStateGoal();
  if (updateMovePath(steer, throttle, turn, newMode, low, high) != 0) setNextMovePath(throttle);
  if (newMode != -1) pilot->moveOrders.moveMode = newMode;
  setControlSettings(steer, throttle, turn, low, high);
  updateTurret(turn);
}

// MCX.EXE 2.99.7.2601 @ 0x0066fb60 ?buildStatusChunk@GroundVehicle@@UAEJXZ (GroundVehicle::buildStatusChunk)
int32_t GroundVehicle::buildStatusChunk() {
  StatusChunk* const chunk = &statusChunk;
  chunk->field1a = -1;
  chunk->field1c = -1;
  chunk->field04 = 0;
  chunk->field08 = 0;
  chunk->field0c = 0;
  chunk->field10 = 0;
  chunk->field14 = 0;
  chunk->field18 = 0;
  chunk->field20 = 0;
  chunk->field24 = 0;
  chunk->field28 = 0;
  const int32_t body = getBodyState();
  statusChunk.field04 = body < 0 || body > 3 ? 0 : body;
  if (pilot != nullptr) {
    if (GameObject* target = pilot->getLastTarget()) {
      const int32_t objectClass = target->objectClass;
      switch (objectClass) {
        case 1:
        case 0x10:
        case 0x13:
        case 0x15:
        case 0x16:
        case 0x17:
        case 0x18:
        case 0x19:
        case 0x1b:
        case 0x1e:
        case 0x1f:
        case 0x20: {
          const int32_t part = target->partId;
          chunk->field08 = 2;
          chunk->field0c = part;
          const int32_t offset = part - 0x1000;
          chunk->field10 = offset / 0xc80;
          const int32_t rest = offset % 0xc80;
          chunk->field14 = rest / 8;
          chunk->field18 = uint8_t(uint8_t(rest) - uint8_t(chunk->field14 * 8));
          break;
        }
        case 2:
        case 3:
        case 4:
          chunk->field08 = 1;
          chunk->field0c = static_cast<Mover*>(target)->netRosterIndex;
          break;
        case 0x1c: {
          const int32_t part = target->partId;
          chunk->field08 = 3;
          chunk->field0c = part;
          chunk->field10 = 0x80;
          chunk->field14 = int32_t(uint32_t(part) - 0x802c8u);
          break;
        }
        case 0x1d: {
          const int32_t part = target->partId;
          chunk->field08 = 3;
          chunk->field0c = part;
          const int32_t offset = part - 0x7d000;
          chunk->field10 = offset / 100;
          chunk->field14 = offset % 100;
          break;
        }
        default: Fatal(uint32_t(objectClass), " GroundVehicle.buildStatusChunk: bad target object class ", nullptr);
      }
    }
  }
  statusChunk.field20 = field790;
  statusChunk.pack(this);
  StatusChunk copy;
  copy.field28 = statusChunk.field28;
  copy.unpack(this);
  if (statusChunk.equalTo(&copy) == 0) Fatal(0, " BAD Statuschunk: save stchunk.dbg file! ", nullptr);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0066fd90 ?handleStatusChunk@GroundVehicle@@UAEJJK@Z (GroundVehicle::handleStatusChunk)
int32_t GroundVehicle::handleStatusChunk(int32_t, uint32_t word) {
  StatusChunk* const chunk = &statusChunk;
  chunk->field1a = -1;
  chunk->field1c = -1;
  chunk->field28 = 0;
  chunk->field04 = 0;
  chunk->field08 = 0;
  chunk->field0c = 0;
  chunk->field10 = 0;
  chunk->field14 = 0;
  chunk->field18 = 0;
  chunk->field20 = 0;
  chunk->field24 = 0;
  chunk->field28 = int32_t(word);
  chunk->unpack(this);
  if (StatusChunkUnpackErr != 0) return 0;
  int32_t part = 0;
  if (chunk->field24 == 0 && int8_t(chunk->field08) > 0) {
    if (chunk->field08 == 1) {
      // FIX (A): a roster index outside the table, or an empty slot, names no part.
      const Mover* roster = chunk->field0c >= 0 && chunk->field0c < 24
                                ? static_cast<Mover*>(networkRosterMover(chunk->field0c))
                                : nullptr;
      part = roster != nullptr ? roster->partId : 0;
    } else if (int8_t(chunk->field08) > 1 && int8_t(chunk->field08) < 4) {
      part = chunk->field0c;
    }
  }
  if (pilot == nullptr) return 0;
  bool set = true;
  GameObject* target = nullptr;
  if (part != 0) {
    GameObject* last = pilot->getLastTarget();
    if (last != nullptr && last->partId == part) {
      set = false;
    } else {
      // FIX (A): no list of objects, none found.
      target = objectList != nullptr ? static_cast<GameObject*>(objectList->findObjectFromPart(part)) : nullptr;
    }
  }
  if (set) pilot->setLastTarget(target, 0, 0);
  if (field790 == 0 && chunk->field20 != 0) {
    field790 = 1;
    handleEjection();
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0066fea0 ?buildMoveChunk@GroundVehicle@@UAEJXZ (GroundVehicle::buildMoveChunk)
int32_t GroundVehicle::buildMoveChunk() {
  MechWarrior* const p = pilot;
  moveChunk.init();
  if (p != nullptr) {
    p->getMovePath();
    moveChunk.build(this, p->moveOrders.movePath[0], p->moveOrders.movePath[1]);
  }
  moveChunk.pack(this);
  MoveChunk copy;
  copy.init();
  copy.data = moveChunk.data;
  copy.unpack(this);
  if (MoveChunkUnpackErr != 0) {
    moveChunk.init();
    moveChunk.build(this, nullptr, nullptr);
    moveChunk.pack(this);
    return 0;
  }
  if (moveChunk.equalTo(this, &copy) == 0) Fatal(0, " Bad gvehicl movechunk: save mvchunk.dbg file! ", nullptr);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0066ff80 ?handleMoveChunk@GroundVehicle@@UAEJK@Z (GroundVehicle::handleMoveChunk)
int32_t GroundVehicle::handleMoveChunk(uint32_t word) {
  moveChunk.init();
  moveChunk.data = word;
  moveChunk.unpack(this);
  if (MoveChunkUnpackErr != 0) return 0;
  // FIX (A): no pilot, no path to set.
  if (MechWarrior* const p = getPilot()) {
    MovePath* const path = p->getMovePath();
    if (path != nullptr) {
      path->setMoveChunk(&moveChunk);
      if (path->numStepsWhenNotPaused > 1) {
        int32_t step = path->numStepsWhenNotPaused - 1;
        while (step > 0) {
          const float left = distanceFrom(path->stepList[step].destination);
          if (!(left > MapCellDiagonal)) break;
          step--;
        }
        path->curStep = step;
      }
    }
  }
  statusChunk.data = 1;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0066a460 ?handleStaticCollision@GroundVehicle@@UAEXXZ (GroundVehicle::handleStaticCollision)
void GroundVehicle::handleStaticCollision() {
  if (field24 == 0) return;
  if (dynamics == nullptr || !(dynamics->getVelocity() > 0.0f)) return;  // FIX (A): no dynamics
  int32_t block = 0, vertex = 0;
  getBlockAndVertexNumber(block, vertex);
  char name[12];
  std::snprintf(name, sizeof name, "TBlk%d", block);
  ObjectQueueNode* list = objectList != nullptr ? objectList->findList(name) : nullptr;
  Assert(list != nullptr, uint32_t(block), " Could not find objlist for blockNumber ");
  if (list == nullptr) return;  // FIX (A): no list of that name, the original reads through address 0
  for (BaseObject* other = list->head; other != nullptr;) {
    auto* object = static_cast<GameObject*>(other);
    if (object->getObjectType() == nullptr) {
      // An object with no type: the original's loop never moved on and the game hung. FIX (bug): on to the next.
      if (!mcfix::bugFixes()) continue;
      other = other->queueNext;
      continue;
    }
    int32_t otherBlock = -1, otherVertex = -1;
    int32_t hit = 0;
    switch (object->objectClass) {
      case 0x10:
      case 0x15:
      case 0x16:
      case 0x1b:
        object->getBlockAndVertexNumber(otherBlock, otherVertex);
        hit = object->field24;
        break;
      case 0x18:
        getBlockAndVertexNumber(otherBlock, otherVertex);
        if (uint32_t(static_cast<MiscTerrainObject*>(object)->kind) >= 7) hit = 1;
        break;
      default: break;
    }
    if (vertex == otherVertex && hit != 0) CollisionSystem::detectStaticCollision(this, object);
    other = other->queueNext;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0066d890 ?crashAvoidanceSystem@GroundVehicle@@UAEHXZ (GroundVehicle::crashAvoidanceSystem)
int32_t GroundVehicle::crashAvoidanceSystem() {
  if (networkClient()) return 0;
  MechWarrior* const p = pilot;
  if (p == nullptr) return 0;  // FIX (A): no pilot
  MovePath* const path = p->getMovePath();
  if (path == nullptr || path->numStepsWhenNotPaused == 0) return 0;
  if (double(p->moveOrders.waitUntil) > 999990.0) return 0;
  const float speed = dynamics != nullptr ? dynamics->getVelocity() : 0.0f;  // FIX (A): no dynamics
  const float behind = -speed;
  frame_of_ref turned = frame;
  turn45(turned);
  const vector_3d ahead = turned.j;
  const double frameTime = double(shell.frameLength), toWorld = double(worldUnitsPerMeter);
  const double x = (double(ahead.x) * double(behind) * frameTime) * toWorld;
  const float y = float(double(float(double(float(double(ahead.y) * double(behind))) * frameTime)) * toWorld);
  const float z = float(double(float(double(float(double(ahead.z) * double(behind))) * frameTime)) * toWorld);
  const vector_3d point{float(x + double(position.x)), float(double(y) + double(position.y)),
                        float(double(z) + double(position.z))};
  int32_t tileRow, tileCol, cellRow, cellCol;
  if (GameMap != nullptr) GameMap->worldToMapPos(point, tileRow, tileCol, cellRow, cellCol);
  int32_t diagonalLocked = 0;
  const int32_t step = path->curStep;
  const int32_t direction = step >= 0 && step < MAX_STEPS_PER_MOVEPATH ? path->stepList[step].direction : 0;
  if (direction == 1 || direction == 3 || direction == 5 || direction == 7) {
    if (objPosition != nullptr) {  // FIX (A): no position record
      const int32_t first = getAdjacentCellPathLocked(objPosition->row, objPosition->col, objPosition->cellRow,
                                                      objPosition->cellCol, adjClippedCell[direction][0]);
      const int32_t second = getAdjacentCellPathLocked(objPosition->row, objPosition->col, objPosition->cellRow,
                                                       objPosition->cellCol, adjClippedCell[direction][1]);
      diagonalLocked = first != 0 && second != 0;
    }
  }
  int32_t lockedToEnd = 0, blockedToEnd = 0;
  const int32_t locked = getPathRangeLock(crashAvoidPath, &lockedToEnd);
  const int32_t blocked = getPathRangeBlocked(crashAvoidPath, &blockedToEnd);
  const int32_t gates = path->crossesClosedGate(-1, 2);
  MechWarrior* const again = pilot;
  const bool clear = locked == 0 && blocked == 0 && diagonalLocked == 0 && !(gates > 1);
  if (again->moveOrders.yieldUntil > -1.0f) {
    if (clear) {
      again->resumePath();
      again->moveOrders.yieldUntil = -1.0f;
      return 0;
    }
    again->pausePath();
    return 1;
  }
  if (clear) return 0;
  if (lockedToEnd == 0 && blockedToEnd == 0) {
    again->pausePath();
    again->moveOrders.yieldUntil = float(double(events.scenarioTime) + double(crashYieldTime));
  } else {
    again->rethinkPath(0);
  }
  if (control != nullptr && control->data != nullptr) control->data->brake();  // FIX (A): no control
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0066b8f0 ?mineCheck@GroundVehicle@@UAEXXZ (GroundVehicle::mineCheck)
void GroundVehicle::mineCheck() {
  if (networkClient()) return;
  // FIX (A): no map, or no position record, nothing to check (the original reads them through address 0).
  if (GameMap == nullptr || GameMap->map == nullptr || objPosition == nullptr) return;
  ScenarioMap* const map = GameMap;
  const int32_t row = objPosition->row, col = objPosition->col;
  const int32_t cellRow = objPosition->cellRow, cellCol = objPosition->cellCol;
  const int32_t side = alignment != -1;
  auto tileWord = [&](int32_t r, int32_t c) -> uint32_t* {  // FIX (A): a tile outside the map's cells
    MapTile* tile = map->tileAt(r, c);
    return tile != nullptr ? &tile->word1 : nullptr;
  };
  auto sendMine = [&](int32_t r, int32_t c, int32_t size, int32_t kind) {
    if (networkGame() && artilleryHooks.addMineChunk != nullptr) artilleryHooks.addMineChunk(r, c, side, size, kind);
  };
  if (field934 != 0) {
    uint32_t* word = tileWord(row, col);
    const uint32_t bits = ((word != nullptr ? *word : 0) >> (alignment == -1 ? 0xb : 0xd)) & 3;
    if (bits == 0) {
      field934 = 0;
      if (word != nullptr) *word = getAlignment() == -1 ? (*word & 0xffffefff) | 0x800 : (*word & 0xffffbfff) | 0x2000;
      sendMine(row * 3, col * 3, 1, 0);
    }
  }
  const uint32_t mine = alignment == -1 ? map->getInnerSphereMine(row, col, cellRow, cellCol)
                                        : map->getClanMine(row, col, cellRow, cellCol);
  if (mine == 0) return;
  int32_t rowStart = std::max(row - 1, 0), colStart = std::max(col - 1, 0);
  const int32_t limit = Terrain::verticesBlockSide * Terrain::blocksMapSide;
  if (colStart + 3 >= limit) colStart = limit - 1;
  if (rowStart + 3 >= limit) rowStart = limit - 1;
  for (int32_t r = rowStart; r < rowStart + 3; r++) {
    for (int32_t c = colStart; c < colStart + 3; c++) {
      Assert(r > -1 && r < map->height && c > -1 && c < map->width, 0, " Map Tile out of bounds ");
      uint32_t* word = tileWord(r, c);
      if (word == nullptr) continue;
      const int32_t shift = getAlignment() == -1 ? 0x19 : 0x1b;
      uint32_t level = ((*word >> shift) & 3) + 1;
      if (level > 3) level = 3;
      if (getAlignment() == -1)
        *word = (*word & 0xf9ffffff) | level << 0x19;
      else
        *word = (*word & 0xe7ffffff) | level << 0x1b;
    }
  }
  auto markGoneOff = [&] {
    if (uint32_t* word = tileWord(row, col)) *word |= getAlignment() == -1 ? 0x1800u : 0x6000u;
  };
  auto* const armorLocations = static_cast<MoverArmorLocation*>(armor);
  if (mineSweeper != 0) {
    field8d4 = 0.0f;
    vector_3d at = getPosition();
    CreateExplosion(MineExplosion, at, 0.0f, 0.0f);
    if (armorLocations != nullptr) armorLocations[0].cur = float(double(armorLocations[0].cur) - 1.0);  // FIX (A)
    if (networkGame()) {
      _WeaponShotInfo shot;
      shot.init(nullptr, -2, 1.0f, 0, 0.0f);
      sendWeaponHitChunk(this, &shot, 0);
    }
    if (armorLocations != nullptr && x87Equal(double(armorLocations[0].cur), 0.0)) {
      mineSweeper = 0;
      field8d4 = -1.0f;
      if (pilot != nullptr) pilot->clearCurTacOrder(1, 0);  // FIX (A): no pilot
    }
    markGoneOff();
    sendMine(row * 3 + cellRow, col * 3 + cellCol, 3, 1);
  } else if (layingMines == 0) {
    vector_3d at = getPosition();
    CreateExplosion(MineExplosion, at, MineSplashDamage, float(double(worldUnitsPerMeter) * double(MineSplashRange)));
    _WeaponShotInfo shot;
    shot.init(nullptr, -2, MineDamage, calcHitLocation(nullptr, -1, 3, 0), 0.0f);
    handleWeaponHit(&shot, networkGame());
    if (getPilot() != nullptr) getPilot()->radioMessage(0x16, 1);
    if (pilot != nullptr) pilot->pausePath();  // FIX (A): no pilot
    markGoneOff();
    sendMine(row * 3 + cellRow, col * 3 + cellCol, 3, 2);
  }
  field934 = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0066d080 ?netUpdateMovePath@GroundVehicle@@QAEHAAD0AAMAAJ22@Z (GroundVehicle::netUpdateMovePath)
// updateMovePath without the escort's wait and without clearing a finished path: a vehicle a network game moves.
// (The original also asks distanceFrom of the path's own first bytes and drops the answer.)
int32_t GroundVehicle::netUpdateMovePath(int8_t& steer, int8_t& throttle, float& turn, int32_t& newMode, int32_t&,
                                         int32_t& high) {
  MechWarrior* const p = pilot;
  if (p == nullptr) return 0;  // FIX (A): no pilot, no path
  GroundVehicleControlData* const orders = controlOf(this);
  MovePath* const path = p->getMovePath();
  throttle = orders != nullptr ? orders->throttle : int8_t(0);
  turn = 0.0f;
  const int32_t done = followMovePath(this, p, path, steer, throttle, turn, newMode);
  if (mineSweeper != 0 && 0.0 < double(field8d4) && x87Below(double(field8d4), double(gvSweepTime)))
    high = MineSweepThrottle;
  if (layingMines != 0 && p->curTacOrder.fieldf0 == 1) high = MineLayThrottle;
  return done;
}

// MCX.EXE 2.99.7.2601 @ 0x0066d470 ?netUpdateMovement@GroundVehicle@@UAEXXZ (GroundVehicle::netUpdateMovement)
// updateMovement for a vehicle a network game moves: the same controls, a stop at the path's last point, and no new path.
void GroundVehicle::netUpdateMovement() {
  GroundVehicleControlData* const orders = controlOf(this);
  MechWarrior* const p = pilot;
  if (orders == nullptr || p == nullptr) return;  // FIX (A): no control or orders, no pilot
  MovePath* const path = p->getMovePath();
  const vector_3d* const last = path != nullptr ? stepPoint(path, path->curStep) : nullptr;
  if (last != nullptr) {  // FIX (A): no path or step, no stop at its end
    vector_3d point = *last;
    const double distance = distanceFrom(point);
    if (path->curStep == path->numSteps - 1 && x87Below(distance, double(MoveMarginOfError[1]))) {
      getBodyState();
      if (statusChunk.field04 == 0) {
        p->clearMoveOrders();
        orders->throttle = 0;
      }
    }
  }
  if (disableThisFrame != 0) {
    disableThisFrame = 0;
    shutDownThisFrame = 0;
    startUpThisFrame = 0;
    status = 1;
    orders->throttle = 0;
    return;
  }
  if (shutDownThisFrame != 0) {
    orders->throttle = 0;
    shutDownThisFrame = 0;
    startUpThisFrame = 0;
    status = 5;
    return;
  }
  if (startUpThisFrame != 0) {
    orders->throttle = 100;
    startUpThisFrame = 0;
    status = 0;
    return;
  }
  if (isCaptured() != 0 || isDisabled() != 0) {
    orders->throttle = 0;
    return;
  }
  if (double(field170) > -1.0) return;
  if (pivotTo() != 0) return;
  int32_t low = -100, high = 100, newMode = -1;
  int8_t steer = 0, throttle = 0;
  float turn = 0.0f;
  calcThrottleLimits(low, high);
  updateMoveStateGoal();
  netUpdateMovePath(steer, throttle, turn, newMode, low, high);
  if (newMode != -1) pilot->moveOrders.moveMode = newMode;
  setControlSettings(steer, throttle, turn, low, high);
  updateTurret(turn);
}

// MCX.EXE 2.99.7.2601 @ 0x0066d670 ?onScreen@GroundVehicle@@UAEHXZ (GroundVehicle::onScreen)
int32_t GroundVehicle::onScreen() {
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
    const double sx = double(v.y) * camera->projCos + double(v.x) * camera->projCos + camera->halfWidth;
    screenPos.x = float(sx);
    const float sy = float(((double(v.x) * camera->projSin + camera->halfHeight) - double(v.y) * camera->projSin) - v.z);
    screenPos.y = sy;
    windowsVisible = (x87Below(sx, 0.0) || x87Below(double(sy), 0.0) || sx > double(camera->width) ||
                      double(sy) > double(camera->height))
                         ? 0
                         : 1;
  }
  if (appearance != nullptr && appearance->recalcBounds(camera) != 0) {
    windowsVisible = events.turn;
    return 1;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0066df10 ?update@GroundVehicle@@UAEJXZ (GroundVehicle::update)
int32_t GroundVehicle::update() {
  MechWarrior* const crew = pilot;
  const bool ejected = crew != nullptr && crew->field34 == 2;  // FIX (A): no pilot
  if (checkMapEdge != 0 && ejected) {
    field24 = 0;
    return 1;
  }
  vector_3d normal{0.0f, 0.0f, 0.0f};  // FIX (A): no terrain: the original called through it
  if (land != nullptr) normal = land->getTerrainNormal(position);
  positionNormal = normal;
  updatePathLock(0);
  if (potentialContact != nullptr && team != nullptr) {  // FIX (A): no team
    Team* other;
    if (team->id == 1) {
      potentialContact->updateStatus(innerSphereTeam);
      other = alliedTeam;
    } else if (team->id == 0) {
      potentialContact->updateStatus(clanTeam);
      other = alliedTeam;
    } else {
      potentialContact->updateStatus(innerSphereTeam);
      other = clanTeam;
    }
    potentialContact->updateStatus(other);
  }
  if (timeToClearSelection != 0.0f && timeToClearSelection < events.scenarioTime) {
    timeToClearSelection = 0.0f;
    selected = 0;
  }
  auto showSmoke = [&]() {
    auto* puff = static_cast<Smoke*>(smoke);
    puff->setOwner(this);
    puff->setOwnerPosition(position);
    puff->setOwnerVelocity(velocity);
    puff->update();
  };
  auto letSmokeGo = [&]() {
    delete static_cast<Smoke*>(smoke);
    smoke = nullptr;
  };
  if (isDestroyed() != 0 && x87Below(double(field794), 0.0)) {  // 0x66e024
    if (appearance != nullptr) {
      appearance->field08 = onScreen();
      appearance->update();
    }
    if (smoke == nullptr) return 1;
    showSmoke();
    const double left = double(field794) - double(shell.frameLength);
    field794 = float(left);
    if (left > -30.0) return 1;  // 0x66e0c9
    letSmokeGo();
    return 1;
  }
  if (isDestroyed() == 0 || x87Below(double(field794), 0.0)) {  // 0x66e115
    if (getAwake() == 0 || isDisabled() != 0 ||
        x87Below(double(field7c8), double(Terrain::metersPerVertex))) {  // 0x66e215
      if (isDisabled() != 0 && !x87Equal(double(field794), 0.0) && smoke != nullptr) {  // 0x66e2ac
        showSmoke();
        const double left = double(field794) - double(shell.frameLength);
        field794 = float(left);
        if (!(left > -30.0)) letSmokeGo();  // 0x66e332
      }
    } else {
      const float sight = artilleryHooks.scenarioSightRange != nullptr ? artilleryHooks.scenarioSightRange() : 0.0f;
      if (land != nullptr && (alignment == 1 || alignment == -1)) {  // FIX (A): no terrain
        const float range = float(double(getProbeEffect()) + double(sight));
        land->markSeen(position, frame.j, 360.0f, range, alignment == 1 ? uint8_t(1) : uint8_t(2));
      }
      field7c8 = 0.0f;
    }
  } else {
    const double left = double(field794) - double(shell.frameLength);
    field794 = float(left);
    if (x87Below(left, 0.0)) {  // 0x66e138
      if (field8b8 == 0) {
        if (appearance != nullptr) static_cast<PUAppearance*>(appearance)->setDestroyed();  // FIX (A): no appearance
      } else if (appearance != nullptr) {
        static_cast<GVAppearance*>(appearance)->setTypeId(2);
      }
      if (appearance != nullptr) {
        appearance->field08 = onScreen();
        appearance->update();
      }
      auto* vehicleType = static_cast<GroundVehicleType*>(objectType);
      vehicleType->createExplosion(position, vehicleType->explosionDamage, vehicleType->explosionRadius);
      field798[0] = 1;
      field798[1] = field798[2] = field798[3] = 0;
      smoke = createObject(0x1c2);
      field24 = 0;
      if (networkGame()) return 1;
      if (getAwake() == 0) return 1;
      createVehiclePilot();
      return 1;
    }
  }
  // FIX (A): no control or dynamics: the original called through them
  if (control != nullptr) {
    const int32_t result = control->update();
    if (result != 1) return result;
  }
  if (dynamics != nullptr) {
    const int32_t result = dynamics->update();
    if (result != 1) return result;
  }
  int32_t avoiding = 0;
  if (isDisabled() == 0) avoiding = crashAvoidanceSystem();
  float speed = 0.0f;
  if (avoiding == 0 && dynamics != nullptr) speed = dynamics->getVelocity();
  if (field8b8 != 0 && appearance != nullptr) {  // FIX (A): no appearance
    auto* gvAppearance = static_cast<GVAppearance*>(appearance);
    if (x87Equal(double(speed), 0.0)) {
      gvAppearance->setTypeId(refitting == 0 ? 0 : 3);
    } else {
      gvAppearance->setTypeId(1);
    }
  }
  int32_t seen = 0;
  int32_t seenThen = 0;  // UPGRADE (widescreen): docs/widescreen.md
  if (appearance != nullptr) {
    appearance->update();
    if (checkMapEdge != 0 && upgrades::widescreen::enabled())  // UPGRADE (widescreen): docs/widescreen.md
      seenThen = upgrades::widescreen::originalView([this] { return onScreen(); });
    seen = onScreen();
    appearance->field08 = seen;
    if (field8b8 == 0) {
      GameObject* const target = crew != nullptr ? crew->getLastTarget() : nullptr;  // FIX (A): no pilot
      const int32_t combat = (target == nullptr && (crew == nullptr || crew->curTacOrder.code != 0x11)) ? 0 : 1;
      field8b4 = static_cast<PUAppearance*>(appearance)->setCombatMode(combat) == 2 ? 1 : 0;
    }
  }
  if (checkMapEdge != 0 && (upgrades::widescreen::enabled() ? seenThen : seen) == 0 && !ejected)  // UPGRADE (widescreen): docs/widescreen.md
    objectType->handleDestruction(this, nullptr);

  float v = -speed;
  const vector_3d iOld = frame.i, jOld = frame.j;
  vector_3d groundNormal{0.0f, 0.0f, 0.0f};  // FIX (A): no terrain
  if (land != nullptr) groundNormal = land->getTerrainNormal(position);
  vector_3d along = jOld;
  const double length = magnitude(along);
  if (!x87Equal(length, 0.0)) {
    along.x = float(double(along.x) / length);
    along.y = float(double(along.y) / length);
    along.z = float(double(along.z) / length);
  }
  normalize(groundNormal);
  const double degrees = crt_acos(along | groundNormal) * 57.2957795132;
  if (!x87Equal(degrees, 90.0))
    v = float(double(v) - crtCos(degrees * kDegreesToRadians) * double(gvHillSpeedFactor) * double(v));
  const float sine = float(crtSin(0.7853981633955001));
  const float cosine = float(crtCos(0.7853981633955001));
  const vector_3d turnedJ = (jOld * cosine) - (iOld * sine);
  velocity.x = float(double(turnedJ.x) * double(v));
  velocity.y = float(double(turnedJ.y) * double(v));
  velocity.z = float(double(turnedJ.z) * double(v));
  const double frameTime = shell.frameLength;
  float stepX = float(double(velocity.x) * frameTime * double(worldUnitsPerMeter));
  float stepY = float(double(float(double(velocity.y) * frameTime)) * double(worldUnitsPerMeter));
  float stepZ = float(double(float(double(velocity.z) * frameTime)) * double(worldUnitsPerMeter));
  if (statusChunk.data != 0) {
    if (statusChunk.field24 == 0) {
      const int32_t row = moveChunk.stepCoords[0][0], col = moveChunk.stepCoords[0][1];
      vector_3d target;
      mapTileCellToWorldPos(row, col, moveChunk.stepCoords[0][2], moveChunk.stepCoords[0][3], target);
      const double dx = double(position.x) - double(target.x);
      const double dy = double(position.y) - double(target.y);
      const float negZ = -target.z;
      const double distance = std::sqrt((dx * dx + dy * dy) + double(negZ) * double(negZ));
      if (distance > double(WarpFactor)) {
        stepX = float(double(target.x) - double(position.x));
        stepY = float(double(target.y) - double(position.y));
        stepZ = target.z;
      }
      if (GameMap == nullptr ||  // FIX (A): no map (the original reads its height at 0x66e789)
          row <= -1 || row >= GameMap->height || col <= -1 || col >= GameMap->width)
        Fatal(0, " gvehicl.update: newMoveChunk stepPos not on map! ", nullptr);
    }
    statusChunk.data = 0;
  }
  field7c8 = float(std::sqrt((double(stepX) * stepX + double(stepY) * stepY) + double(stepZ) * stepZ) +
                   double(field7c8));
  setPosition(vector_3d{float(double(stepX) + double(position.x)), float(double(stepY) + double(position.y)),
                        float(double(stepZ) + double(position.z))});
  if (isDisabled() == 0) updatePathLock(1);
  field8d4 = float(double(shell.frameLength) + double(field8d4));
  mineCheck();
  if (!networkClient() && layingMines != 0 && crew != nullptr && crew->curTacOrder.fieldf0 == 1) {  // FIX (A): no pilot
    _ObjectPosition* where = getObjPosition();
    if (where != nullptr && (where->col != field8e0 || where->row != field8e4)) {  // FIX (A): no place
      mineWaitTime = float(double(shell.frameLength) + double(mineWaitTime));
      if ((where->cellCol == 1 && where->cellRow == 1) || double(mineWaitTime) > double(MineWaitTime)) {
        field8e0 = where->col;
        const int32_t mineRow = where->row;
        field8e4 = mineRow;
        mineWaitTime = 0.0f;
        if (GameMap != nullptr) {  // FIX (A): no map
          if (MapTile* tile = GameMap->tileAt(mineRow, field8e0))
            tile->word1 = alignment == -1 ? ((tile->word1 & 0xffffdfffu) | 0x4000u) : ((tile->word1 & 0xfffff7ffu) | 0x1000u);
        }
        if (networkGame() && artilleryHooks.addMineChunk != nullptr)
          artilleryHooks.addMineChunk(mineRow * 3, field8e0 * 3, alignment == -1 ? 1 : 0, 2, 0);
      }
    }
  }
  if (land != nullptr) position.z = land->getTerrainElevation(position);  // FIX (A): no terrain
  const double blockSize = double(Terrain::verticesBlockSide) * double(Terrain::metersPerVertex);
  const float blockCol = float((double(position.x) - double(Terrain::mapTopLeft3d100.x)) / blockSize);
  const double blockRow = (double(Terrain::mapTopLeft3d100.y) + double(position.y)) / blockSize;
  const int32_t rowIndex = crt_ftol(std::floor(blockRow));
  const int32_t colIndex = crt_ftol(std::floor(double(blockCol)));
  addMoverToList(colIndex + rowIndex * Terrain::blocksMapSide);
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0066ea70 ?render@GroundVehicle@@UAEXXZ (GroundVehicle::render)
void GroundVehicle::render() {
  if (events.gamePaused != 0) onScreen();
  MechWarrior* const crew = pilot;
  if (checkMapEdge != 0 && crew != nullptr && crew->field34 == 2) return;  // FIX (A): no pilot
  int32_t tagged = 0;
  if (homeTeam != nullptr) {  // FIX (A): no home team
    if (alignment == homeTeam->alignment) {
      if (windowsVisible == events.turn) {
        if (getAwake() == 0) {
          if (isRevealed() != 0 && appearance != nullptr) appearance->render(0);  // FIX (A): no appearance
        } else if (appearance != nullptr) {
          appearance->render(0);
        }
        if (smoke != nullptr) smoke->render();
      }
    } else {
      const int32_t contact = getContactType(homeTeam->id, tagged);
      if (contact == 1) {
        if (windowsVisible == events.turn) {
          if (appearance != nullptr) appearance->render(isDestroyed() == 0 && isDisabled() == 0 ? 0 : 0x96);
          if (smoke != nullptr) smoke->render();
        }
      } else if (contact == 2 && eye != nullptr && events.scenario != nullptr && ElementList != nullptr) {  // FIX (A)
        const int32_t big = getTonnage() > 50.0f ? 0 : (getTonnage() > 35.0f ? 2 : 4);
        const int32_t index = big + (eye->cameraScale == 1 ? 1 : 0);
        static const char* const blips[6] = {"vblip2", "vblip1", "vblip4", "vblip3", "vblip6", "vblip5"};
        uint8_t* const shape = events.scenario->sensorShapes[index];
        if (shape != nullptr) {
          if (VFX_shape_count(shape) <= field78) {
            if (soundSystem != nullptr && useSound != 0) soundSystem->playDigitalSample(0x14, 1, this, 0, 1);
            field78 = 0;
          }
          ElementList->openGroup(-100000, 1);
          auto* blip = new VFXElement(shape, screenPos.x, screenPos.y, field78, 0, nullptr, 0, 1);
          std::strcpy(blip->name, blips[index]);
          ElementList->add(blip);
          const double time = double(shell.frameLength) + double(field7c);
          field7c = float(time);
          if (time > 0.067) {
            field78 = crt_ftol(time * 14.925373134328357 + double(field78) + 0.5);
            field7c = 0.0f;
          }
        }
      }
    }
  }
  auto project = [&](float x, float y, float z) -> vector_2d {
    const float scale = eye->cameraScale == 1 ? 0.5f : 1.0f;
    const float vx = float(double(x) - double(eye->position.x)) * scale;
    const float vy = float(double(y) - double(eye->position.y)) * scale;
    const float vz = float(double(z) - double(eye->position.z)) * scale;
    return {float(double(vx) * eye->projCos + double(vy) * eye->projCos + eye->halfWidth),
            float(((double(vx) * eye->projSin + eye->halfHeight) - double(vy) * eye->projSin) - double(vz))};
  };
  if (drawExtents != 0 && eye != nullptr && ElementList != nullptr) {  // FIX (A): no camera or element list
    float radius = getExtentRadius();
    if (eye->cameraScale == 1) radius = float(double(radius) * 0.5);
    const vector_2d center = project(position.x, position.y, position.z);
    ElementList->openGroup(-50000, 1);
    ElementList->add(new EllipseElement(center, vector_2d{radius, radius}, 0xfe, -50000));
  }
  if (events.drawTerrainGrid != 0 && crew != nullptr && eye != nullptr && ElementList != nullptr) {  // FIX (A)
    MovePath* const path = crew->getMovePath();
    const int32_t steps = path->numSteps;
    for (int32_t i = 0; i < steps; ++i) {
      if (i == steps - 1) continue;
      vector_3d from = path->stepList[i].destination, to = path->stepList[i + 1].destination;
      if (land != nullptr) {  // FIX (A): no terrain
        from.z = land->getTerrainElevation(from);
        to.z = land->getTerrainElevation(to);
      }
      const vector_2d a = project(from.x, from.y, from.z), b = project(to.x, to.y, to.z);
      ElementList->openGroup(-100000, 1);
      ElementList->add(new LineElement(a, b, 0xfd, nullptr, -100000, -1));
    }
  }
  if (waypointMarkers != nullptr && selected != 0 && crew != nullptr && eye != nullptr && ElementList != nullptr) {
    const int32_t waiting = crew->getTacOrderQueue(nullptr);
    if (waiting > 0) {
      // The sixteen queued orders and the player's one beyond them, with the order unpacked into where the original's
      // stack put it: on the seventeenth entry's first 0x18 bytes (0x0066f44a, 0x0066f458, 0x0066f5d2).
      static_assert(sizeof(QueuedTacOrder) == 0x18, "a queued order is the original's 0x18 bytes");
      alignas(TacticalOrder) unsigned char queueFrame[sizeof(QueuedTacOrder) * PILOT_QUEUE_LEN + sizeof(TacticalOrder)];
      TacticalOrder& order = *::new (static_cast<void*>(queueFrame + sizeof(QueuedTacOrder) * PILOT_QUEUE_LEN)) TacticalOrder;
      order.init();
      QueuedTacOrder* const queue = reinterpret_cast<QueuedTacOrder*>(queueFrame);
      const int32_t count = crew->getTacOrderQueue(queue);
      const float scale = eye->cameraScale == 1 ? 0.5f : 1.0f;
      auto marker = [&](float x, float y, float z) -> vector_2d {
        const float vx = float(double(x) - double(eye->position.x)) * scale;
        const float vy = float(double(y) - double(eye->position.y)) * scale;
        const float vz = float(double(z) - double(eye->position.z));
        return {float(double(vx) * eye->projCos + double(vy) * eye->projCos + eye->halfWidth),
                float(((double(vx) * eye->projSin + eye->halfHeight) - double(vy) * eye->projSin) - double(scale) * double(vz))};
      };
      vector_2d previous = marker(position.x, position.y, position.z);
      const int32_t joined = field89c;
      for (int32_t i = 0; i < count; ++i) {
        const vector_2d at = marker(queue[i].firstWayPoint.x, queue[i].firstWayPoint.y, queue[i].firstWayPoint.z);
        order.field130 = queue[i].packed[0];
        order.field134 = queue[i].packed[1];
        order.unpack();
        int32_t frameNumber = (order.code == 4 || order.code == 5) ? 4 : int32_t(order.fieldd8) << 1;
        if (joined != 0) {
          ElementList->openGroup(-99999, 1);
          ElementList->add(new LineElement(previous, at, 0xeb, nullptr, -100000, -1));
          previous = at;
          frameNumber += 1;
        }
        const int32_t bounds = int32_t(VFX_shape_bounds(waypointMarkers, frameNumber));
        ElementList->openGroup(-100000, 1);
        auto* mark = new VFXElement(waypointMarkers, float((bounds >> 16) / 2) + at.x,
                                    at.y - float((bounds >> 1) & 0x7fff), frameNumber, 1, nullptr, 1, 0);
        std::strcpy(mark->name, "gwp");
        ElementList->add(mark);
      }
      order.destroy();
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006723d0 ?openStatusWindow@GroundVehicle@@UAEJJJJJ@Z (GroundVehicle::openStatusWindow)
int32_t GroundVehicle::openStatusWindow(int32_t x, int32_t y, int32_t w, int32_t h) {
  auto* window = new GroundVehicleStatusWindow;
  statusWindow = window;
  if (window != nullptr) {  // FIX (A): the interface heap full, where the original called init on 0
    window->init(x, y, w, h, this);
    window->setBackColor(0);
    window->draw();
    if (events.screenWindow != nullptr) events.screenWindow->addChild(window);  // FIX (A): no screen window
  }
  if (pilot != nullptr) pilot->openStatusWindow(x + 0x1e, y + 0x1e, w, h);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006726a0 ?init@GroundVehicleStatusWindow@@QAEXJJJJPAVGroundVehicle@@@Z (GroundVehicleStatusWindow::init)
void GroundVehicleStatusWindow::init(int32_t x, int32_t y, int32_t w, int32_t h, GroundVehicle* forVehicle) {
  aTitleWindow::init(x, y, w, h, nullptr);
  if (titleBar != nullptr) titleBar->showCloseButton(1);
  vehicle = forVehicle;
}

// MCX.EXE 2.99.7.2601 @ 0x006726f0 ?handleEvent@GroundVehicleStatusWindow@@UAEXPAVaEvent@@@Z (GroundVehicleStatusWindow::handleEvent)
void GroundVehicleStatusWindow::handleEvent(aEvent* event) {
  if (event->type == 0xd) vehicle->closeStatusWindow();
  aObject::handleEvent(event);
}

// MCX.EXE 2.99.7.2601 @ 0x00672720 ?resize@GroundVehicleStatusWindow@@UAEXJJ@Z (GroundVehicleStatusWindow::resize)
void GroundVehicleStatusWindow::resize(int32_t w, int32_t h) { aTitleWindow::resize(w, h); }

namespace {
void setVehicleTitle(GroundVehicleStatusWindow* window) {
  static const char* const sides[3] = {"Clan", "Neutral", "Inner Sphere"};
  GroundVehicle* vehicle = window->vehicle;
  MechWarrior* pilot = vehicle->getPilot();
  const int32_t side = vehicle->getAlignment();
  // FIX (A): an alignment past -1..1 reads the stack past the original's table, a vehicle with no pilot reads address 4.
  const char* sideName = side >= -1 && side <= 1 ? sides[side + 1] : sides[1];
  const char* callsign = pilot != nullptr ? pilot->callsign : nullptr;
  char text[0x100];
  std::snprintf(text, sizeof text, "%s %s (%s)", sideName, vehicle->ifaceName != nullptr ? vehicle->ifaceName : "(null)",
                callsign != nullptr ? callsign : "(null)");
  window->setTitle(text);
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00672740 ?display@GroundVehicleStatusWindow@@UAEXXZ (GroundVehicleStatusWindow::display)
void GroundVehicleStatusWindow::display() {
  VFX_pane_wipe(portValue->frame(), backColorValue);
  if (vehicle != nullptr) setVehicleTitle(this);
  aObject::display();
}

// MCX.EXE 2.99.7.2601 @ 0x006727e0 ?draw@GroundVehicleStatusWindow@@UAEXXZ (GroundVehicleStatusWindow::draw)
void GroundVehicleStatusWindow::draw() {
  if (vehicle != nullptr) setVehicleTitle(this);
  aTitleWindow::draw();
}

// MCX.EXE 2.99.7.2601 @ 0x006724b0 ?closeStatusWindow@GroundVehicle@@UAEJXZ (GroundVehicle::closeStatusWindow)
// FIX (A): none open, none destroyed (the original called through 0).
int32_t GroundVehicle::closeStatusWindow() {
  if (pilot != nullptr) pilot->closeStatusWindow();
  if (statusWindow != nullptr) statusWindow->destroy();
  statusWindow = nullptr;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006724e0 ?getVitalInfo@GroundVehicle@@UAEJPAX@Z (GroundVehicle::getVitalInfo)
int32_t GroundVehicle::getVitalInfo(void* info) {
  const int32_t size = Mover::getVitalInfo(nullptr);
  if (info != nullptr) {
    Mover::getVitalInfo(info);
    static_cast<char*>(info)[size] = char(field8a4);
  }
  return size + 1;
}

// ---- Hits and damage (docs/vehicles.md, "Hits and damage").

// MCX.EXE 2.99.7.2601 @ 0x0066f730 ?relFacingTo@GroundVehicle@@UAEMVvector_3d@@J@Z (GroundVehicle::relFacingTo)
float GroundVehicle::relFacingTo(vector_3d goal, int32_t isMover) {
  double facing = double(Mover::relFacingTo(goal, -1));
  if (isMover == 4) facing += double(turretRotation);
  if (facing < -180.0 || std::isnan(facing)) return float(facing + 360.0);
  if (facing > 180.0) facing -= 360.0;
  return float(facing);
}

// MCX.EXE 2.99.7.2601 @ 0x0066a2e0 ?relViewFacingTo@GroundVehicle@@UAEMVvector_3d@@@Z (GroundVehicle::relViewFacingTo)
float GroundVehicle::relViewFacingTo(vector_3d goal) { return relFacingTo(goal, 4); }

// MCX.EXE 2.99.7.2601 @ 0x006700a0 ?weaponLocked@GroundVehicle@@UAEMJVvector_3d@@@Z (GroundVehicle::weaponLocked)
float GroundVehicle::weaponLocked(int32_t, vector_3d goal) { return relFacingTo(goal, 4); }

// MCX.EXE 2.99.7.2601 @ 0x0066f790 ?calcAttackChance@GroundVehicle@@UAEMPAVGameObject@@JMJMPAJPAVvector_3d@@@Z (GroundVehicle::calcAttackChance)
float GroundVehicle::calcAttackChance(GameObject* target, int32_t aimLocation, float range, int32_t weapon,
                                      float modifiers, int32_t* rangeClass, vector_3d* targetPoint) {
  if (weapon >= numOther && weapon < numOther + numWeapons) {
    return Mover::calcAttackChance(target, aimLocation, range, weapon, modifiers, rangeClass, targetPoint);
  }
  return -1000.0f;
}

// MCX.EXE 2.99.7.2601 @ 0x0066f7e0 ?calcHitLocation@GroundVehicle@@UAEJPAVGameObject@@JJJ@Z (GroundVehicle::calcHitLocation)
// relFacingTo's second word is a stack slot the caller never pushes: the -1 left from the getPosition call (0x66f83c),
// so never 4 (the turret's rotation is not added); here -1.
int32_t GroundVehicle::calcHitLocation(GameObject* attacker, int32_t, int32_t attackSource, int32_t) {
  if (attackSource == 2) return 0;
  const int32_t first = RandomNumber(100);
  const int32_t second = RandomNumber(100);
  if ((first + second) / 2 >= 0x46) return 4;
  double facing = 0.0;
  if (attacker != nullptr) facing = double(relFacingTo(attacker->getPosition(), -1));
  const bool unordered = std::isnan(facing);
  if (!(unordered || facing < -45.0) && !(facing > 45.0)) return 0;
  if (!unordered && facing > -135.0 && facing < -45.0) return 1;
  if (!unordered && facing > 45.0 && facing < 135.0) return 2;
  return 3;
}

// MCX.EXE 2.99.7.2601 @ 0x0066f8e0 ?hitInventoryItem@GroundVehicle@@UAEHJH@Z (GroundVehicle::hitInventoryItem)
int32_t GroundVehicle::hitInventoryItem(int32_t, int) {
  Fatal(0, " Vehicles should never suffer inventory item hit ", nullptr);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0066fad0 ?injureBodyLocation@GroundVehicle@@UAEHJM@Z (GroundVehicle::injureBodyLocation)
// FIX (A): no body locations, nothing is hurt (the original reads through 0).
int32_t GroundVehicle::injureBodyLocation(int32_t location, float damage) {
  if (body == nullptr) return 0;
  MoverBodyLocation& part = body[location];
  if (!(damage < part.curStructure) && !std::isnan(damage) && !std::isnan(part.curStructure)) {  // 0x66faee: C0
    part.curStructure = 0.0f;
    return 1;
  }
  part.curStructure = float(double(part.curStructure) - double(damage));
  const double ratio = double(part.curStructure) / double(part.maxStructure);
  if (ratio == 0.0 || std::isnan(ratio)) {
    part.state = 2;
    return 0;
  }
  part.state = ratio > 0.5 ? 0 : 1;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0066f910 ?calcCriticalHitV@GroundVehicle@@UAEHAAJ@Z (GroundVehicle::calcCriticalHitV)
// FIX (A): no pilot, no inventory (or its part not in it), nothing is done to them (the original reads through 0).
int32_t GroundVehicle::calcCriticalHitV(int32_t& critical) {
  if (networkClient()) return 0;
  int32_t roll = RandomNumber(100);
  critical = 0;
  do {
    if (roll < GroundVehicleCriticalHitTable[critical]) break;
    roll -= GroundVehicleCriticalHitTable[critical];
    ++critical;
  } while (critical < 11);
  if (networkGame()) addCriticalHitChunk(0, 0, critical);
  switch (critical) {
    case 1:
    case 2: return 1;
    case 3:
      if (pilot != nullptr) pilot->injure(6.0f, 1);
      return 0;
    case 4:
      if (inventory != nullptr && field134[1] != 0xff) {
        inventory[field134[1]].health = 0;
        inventory[field134[1]].broken = 1;
      }
      field8a4 = 0;
      return 0;
    case 5:
      if (inventory == nullptr) return 0;
      if (!(inventory[numOther].readyTime >= events.scenarioTime)) startWeaponRecycle(numOther);
      inventory[numOther].readyTime = float(double(inventory[numOther].readyTime) + 10.0);
      return 0;
    case 7: field8a4 = 0; return 0;
    case 9:
      if (*nameAt(this, 0xdc) != 2) {
        critical = 0;
        return 0;
      }
      [[fallthrough]];
    case 8:
      maxMoveSpeed = float(double(maxMoveSpeed) - 10.0);
      if (!(maxMoveSpeed > 0.0f)) {
        maxMoveSpeed = 0.0f;
        field8a4 = 0;
      }
      return 0;
    case 10: field8a8 = 0; return 0;
    default: return 0;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006700d0 ?handleWeaponHit@GroundVehicle@@UAEJPAU_WeaponShotInfo@@H@Z (GroundVehicle::handleWeaponHit)
// FIX (A): no pilot, no armor block, no type, none of them is touched; no network chunk without a network game; a hit
// location outside the five answers after the Fatal (the original goes on through the armor table past its end).
int32_t GroundVehicle::handleWeaponHit(_WeaponShotInfo* shot, int32_t addMultiplayChunk) {
  if (!networkGame() && events.CantTouchThis != 0 && pilot != nullptr && pilot->onHomeTeam() != 0) return 0;
  if (shot == nullptr) return 0;
  if (addMultiplayChunk != 0) sendWeaponHitChunk(this, shot, 0);
  if (!(shot->damage > 0.0f)) return 0;
  if (isDestroyed() != 0) return 0;
  const _WeaponShotInfo saved = *shot;
  const int32_t location = shot->hitLocation;
  if (location < 0 || location > 4) {
    char who[32];
    if (shot->attacker == nullptr) {
      std::strcpy(who, "attacker?");
    } else {
      const int32_t cls = shot->attacker->objectClass;
      if (cls == 2 || cls == 3 || cls == 4 || cls == 8) {
        const char* name = static_cast<Mover*>(shot->attacker)->ifaceName;
        std::snprintf(who, sizeof who, "%s", name != nullptr ? name : "(null)");
      } else {
        std::snprintf(who, sizeof who, "ID:%d", shot->attacker->partId);
      }
    }
    char text[128];
    std::snprintf(text, sizeof text, "GVehicle.handleWeaponHit: [%s]%d for %s at %d", who, shot->masterId,
                  crtFixed(double(shot->damage), 2).c_str(), location);
    Fatal(0, text, nullptr);
    return 0;
  }
  auto* plates = static_cast<MoverArmorLocation*>(armor);
  if (plates != nullptr && plates[location].cur > 0.0f) {
    if (shot->damage <= plates[location].cur) {
      plates[location].cur = float(double(plates[location].cur) - double(shot->damage));
      shot->setDamage(0.0f);
    } else {
      shot->setDamage(float(double(shot->damage) - double(plates[location].cur)));
      plates[location].cur = 0.0f;
    }
    if (shot->hitLocation == 0) mineSweeper = 0;
  }
  const int32_t wasDisabled = isDisabled();
  const float damage = shot->damage;
  if (damage > 0.0f && injureBodyLocation(shot->hitLocation, damage) != 0) {
    if (pilot != nullptr) pilot->handleOwnVehicleIncapacitation(0);
    if (objectType != nullptr) objectType->handleDestruction(this, nullptr);
  }
  curCV = calcCV(0);
  if (wasDisabled == 0 && isDisabled() != 0) {
    GameObject* attacker = shot->attacker;
    if (attacker != nullptr) {
      const int32_t cls = attacker->objectClass;
      if (cls == 2 || cls == 3 || cls == 4 || cls == 8) {
        MechWarrior* theirs = attacker->getPilot();
        if (theirs != nullptr) theirs->triggerAlarm(0xc, uint32_t(partId));
      }
    }
  } else {
    GameObject* attacker = shot->attacker;
    int32_t alarm = 1;
    uint32_t cause = 0;
    if (attacker == nullptr) {
      if (shot->masterId != -4 && shot->masterId < 0) cause = uint32_t(shot->masterId);
    } else {
      cause = uint32_t(attacker->partId);
      if (shot->masterId < 0 && shot->masterId != -4) alarm = 10;
    }
    if (pilot != nullptr) pilot->triggerAlarm(alarm, cause);
  }
  shot->init(saved.attacker, saved.masterId, saved.damage, saved.hitLocation, saved.entryAngle);
  return 0;
}

// The server's record of a shot for the other machines (0x6708f8 to 0x670aba, 0x6713b7 to 0x671487 and the three
// like it): its chunk packed, unpacked into a copy and compared, queued and logged.
void checkFireChunk(BigGameObject* self, WeaponFireChunk& chunk, const char* message) {
  chunk.pack(self);
  WeaponFireChunk copy;
  copy.init();
  copy.data = chunk.data;
  copy.unpack(self);
  if (chunk.equalTo(&copy) == 0) Fatal(0, message, nullptr);
}

void recordFireChunk(Mover* self, WeaponFireChunk& chunk, GameObject* target, const char* message) {
  checkFireChunk(self, chunk, message);
  self->addWeaponFireChunk(0, &chunk);
  LogWeaponFireChunk(&chunk, self, target);
}

namespace {
const char* const badChunk = " GVehicle.fireWeapon: Bad WeaponFireChunk (save wfchunk.dbg file now) ";  // 0x7908f4
const char* const badMissChunk = " GVehicl.fireWeapon: Bad WeaponFireChunk (save wfchunk.dbg file now) ";  // 0x7908ac
}

// The chunk's target by what the target is (0x67093e to 0x670a22, 0x670d9b to 0x670e8b): a unit, a train, a camera drone,
// terrain, or with none the point.
void buildFireTarget(WeaponFireChunk& chunk, GameObject* target, vector_3d* point, int32_t weaponIndex, float facing,
                     int32_t numMissiles, int32_t numMissilesHit, int32_t numAntiMissiles, int32_t hitLocation) {
  if (target == nullptr) {
    chunk.buildLocationTarget(point != nullptr ? *point : vector_3d{}, weaponIndex, 1, numMissiles);
    return;
  }
  const int32_t cls = target->objectClass;
  if (cls == 2 || cls == 3 || cls == 4 || cls == 8)
    chunk.buildMoverTarget(static_cast<BigGameObject*>(target), weaponIndex, 1, facing, numMissiles, numMissilesHit, numAntiMissiles, hitLocation);
  else if (cls == 0x1d)
    chunk.buildTrainTarget(static_cast<BigGameObject*>(target), weaponIndex, 1, facing, numMissiles);
  else if (cls == 0x1c)
    chunk.buildCameraDroneTarget(static_cast<BigGameObject*>(target), weaponIndex, 1, facing, numMissiles);
  else
    chunk.buildTerrainTarget(static_cast<BigGameObject*>(target), weaponIndex, 1, numMissiles);
}

// The point a shot lands at when it misses (0x6712c6 to 0x67135e, 0x6715c9 to 0x67166d): up to 25 from a target, 5 from a
// point, in x and y, in the plane of the target's or the point's z. A missile's is that much either side of it; one
// shot's adds the radius back (0x67162f to 0x671644), so it lands that far one way.
vector_3d missPoint(GameObject* target, vector_3d* point, bool missiles) {
  const double r = target != nullptr ? 25.0 : 5.0;
  float x = float(double(RandomNumber(crt_ftol(r * 2.0))) - double(float(r)));
  float y = float(double(RandomNumber(crt_ftol(r * 2.0))) - double(float(r)));
  float z = float(double(RandomNumber(crt_ftol(0.0 * 2.0))) - 0.0);
  if (!missiles) {
    x = float(double(float(r)) + double(x));
    y = float(double(float(r)) + double(y));
    z = float(double(z) + 0.0);
  }
  const vector_3d base = target != nullptr ? target->getPosition() : (point != nullptr ? *point : vector_3d{});
  return {float(double(x) + double(base.x)), float(double(y) + double(base.y)), float(double(z) + double(base.z))};
}

// What a shot leaves for its target's pilot, and the sides' view of it (0x67186d to 0x67195f, 0x6722a1 to 0x6723bf).
void markShotSeen(GameObject* self, vector_3d& facing, bool radius) {
  if (self->alignment == 1 || self->alignment == -1) {
    ObjectQueueNode* list = self->alignment == 1 ? clanMechList : innerSphereMechList;
    if (list != nullptr && events.scenario != nullptr && land != nullptr) {  // FIX (A): no list, scenario or land
      for (BaseObject* mech = list->head; mech != nullptr; mech = mech->queueNext) {
        if (double(events.scenario->sightRange) > double(self->distanceFrom(static_cast<GameObject*>(mech)->getPosition()))) {
          if (radius)
            land->markRadiusSeen(self->position, facing, 360.0f, events.scenario->field27c, self->alignment == 1 ? 2 : 1);
          else
            land->markSeen(self->position, facing, 360.0f, events.scenario->field27c, self->alignment == 1 ? 2 : 1);
          break;
        }
      }
    }
  }
}

void finishFire(Mover* self, MechWarrior* targetPilot) {
  if (targetPilot != nullptr) targetPilot->triggerAlarm(0, uint32_t(self->partId));
  markShotSeen(self, self->frame.j, true);
  if (self->group != nullptr) self->group->handleMateFiredWeapon(uint32_t(self->partId));
}

namespace {

void bumpTally(MechWarrior* pilot, int32_t offset) {
  if (pilot == nullptr) return;  // FIX (A): no pilot
  int32_t tally;
  std::memcpy(&tally, pilot->field6c + offset, 4);
  tally++;
  std::memcpy(pilot->field6c + offset, &tally, 4);
}

}

GameObject* makeFireFx(const MasterComponent& master) {
  GameObject* fx = makeWeaponFx(master);
  if (fx == nullptr) Fatal(uint32_t(-1), " couldnt create weapon FX ", nullptr);  // 0x670833
  return fx;
}

// MCX.EXE 2.99.7.2601 @ 0x006703a0 ?fireWeapon@GroundVehicle@@UAEJPAVGameObject@@MJJJPAVvector_3d@@@Z
// FIX (A): a target with no pilot (0x6705e1), a missing effect (0x670833), a miss point past the target's or the
// point's, and the lists, scenario and land the end reads, are guarded (the original calls and writes through 0).
int32_t GroundVehicle::fireWeapon(GameObject* target, float, int32_t weapon, int32_t attackType,
                                  int32_t aimLocation, vector_3d* targetPoint) {
  if (status != 0) return 1;  // 0x6703ae
  if (isWeaponIndex(weapon) == 0) return 2;  // 0x6703cb
  if (isWeaponReady(weapon) == 0) return 3;  // 0x6703e8
  float distance;
  if (target != nullptr) {
    if (target->objectClass == 0x1c &&
        double(static_cast<CameraDrone*>(target)->startTime) + 2.0 > double(events.scenarioTime))
      return 4;  // 0x67040d
    if (target->isDestroyed() != 0) return 4;  // 0x670430
    if (lineOfSight(target) == 0) return 4;  // 0x670443
    distance = distanceFrom(target->getPosition());  // 0x670461
  } else {
    if (targetPoint == nullptr) return 4;
    if (lineOfSight(*targetPoint) == 0) return 4;  // 0x670492
    distance = distanceFrom(*targetPoint);  // 0x6704a4
  }
  const int32_t inRange = weaponInRange(weapon, distance);  // 0x6704b6
  if (!(inNetworkGame() && !isNetworkServer()) && inRange == 0) return 4;  // 0x6704bc
  const uint8_t masterId = inventory[weapon].masterId;
  const MasterComponent& master = MasterComponentList[masterId];
  if (master.weapon.missileType != 1 && master.weapon.missileType != 2 && master.weapon.missileType != 3) {  // 0x670513
    if (target != nullptr) {
      if (lineOfFire(target) == 0) return 4;  // 0x670528
    } else {
      if (targetPoint == nullptr) return 4;
      if (lineOfFire(*targetPoint) == 0) return 4;  // 0x670563
    }
  }
  if (field8b4 == 0) return 5;  // 0x670571
  int32_t shots = getWeaponShots(weapon);  // 0x67058e
  if (shots == 0) return 4;
  MechWarrior* targetPilot = nullptr;
  if (target != nullptr) {
    const int32_t cls = target->objectClass;
    if (cls == 2 || cls == 3 || cls == 4 || cls == 8) {
      targetPilot = target->getPilot();  // 0x6705c8
      if (targetPilot != nullptr) targetPilot->updateAttackerStatus(uint32_t(partId), events.scenarioTime);  // 0x6705e1
    }
  }
  float facing = 0.0f;
  if (target != nullptr) facing = target->relFacingTo(position, -1);  // 0x670605
  const int32_t streak = master.weapon.flags & 1;  // 0x67062c
  int32_t rangeClass = 0;
  double exact = -1000.0;
  if (isWeaponIndex(weapon) != 0) exact = attackChanceExact(target, aimLocation, weapon, 0.0f, &rangeClass, targetPoint);  // 0x670651
  int32_t chance = crt_ftol(exact);  // 0x670657
  const int32_t roll = RandomNumber(100);  // 0x670661
  if (target != nullptr && target->getAlignment() == -1) bumpTally(pilot, 0x1c);  // 0x670674, +0x88
  if (aimLocation != -1) {  // 0x67068b
    const vector_3d v = getVelocity();
    const double speed = std::sqrt((double(v.x) * double(v.x) + double(v.y) * double(v.y)) + double(v.z) * double(v.z));
    if (speed > 0.0) chance = 0;  // 0x6706cc
  }
  int32_t hitLocation = -1;  // 0x6706d5
  if (target != nullptr && roll < chance) {  // 0x6706e4
    if (target->getAlignment() == -1) bumpTally(pilot, 0x3c);  // 0x6706ec, +0xa8
    if (aimLocation != -1) hitLocation = aimLocation;  // 0x67070b
  }
  startWeaponRecycle(weapon);  // 0x670713
  const bool server = inNetworkGame() && isNetworkServer();
  if (roll < chance) {  // 0x670721
    if (shots != 9999) deductWeaponShot(weapon, 1);  // 0x670737
    GameObject* fx = nullptr;
    _WeaponShotInfo shot;
    int32_t bodyPart = 0;
    int32_t missiles = 0, shotDown = 0, count = 0;
    if (master.form == 9) {  // 0x67075e
      const int32_t numMissiles = master.weapon.numMissiles;
      if (streak != 0) {
        missiles = numMissiles;
      } else {
        missiles = crt_ftol(double(numMissiles) * 0.5 + 0.5);  // 0x670796
        if (missiles < 1) missiles = 1;
        if (missiles > numMissiles) missiles = numMissiles;
      }
      count = missiles;
      if (target != nullptr) {
        count = target->fireAntiMissileSystem(missiles, shotDown);  // 0x6707d1
        if (shotDown > 0) target->reduceAntiMissileAmmo(shotDown);  // 0x6707e3
      }
      if (count == 0) {  // 0x6707eb
        finishFire(this, targetPilot);
        return 0;
      }
      fx = makeFireFx(master);  // 0x67081c
      if (target != nullptr) {
        if (aimLocation == -1) hitLocation = target->calcHitLocation(this, weapon, 0, attackType);  // 0x670858
        if (target->objectClass == 2) bodyPart = bodyPartOf(target, hitLocation);  // 0x670876
      }
      Assert(hitLocation != -2, 0, " GroundVehicle.FireWeapon: Bad Hit Location ");  // 0x670897
      shot.init(this, masterId, float(double(master.weapon.damage) * double(count)), hitLocation, facing);  // 0x6708d2
      if (server) {
        WeaponFireChunk chunk;
        chunk.init();
        buildFireTarget(chunk, target, targetPoint, weapon - numOther, facing, missiles, count, shotDown, hitLocation);
        recordFireChunk(this, chunk, target, badChunk);  // 0x670a95
      }
    } else {
      if (target != nullptr) {
        if (aimLocation == -1) hitLocation = target->calcHitLocation(this, weapon, 0, attackType);  // 0x670cf4
      } else {
        hitLocation = -1;
      }
      Assert(hitLocation != -2, 0, " GroundVehicle.FireWeapon: Bad Hit Location ");  // 0x670d18
      shot.init(this, masterId, master.weapon.damage, hitLocation, facing);  // 0x670d52
      if (server) {
        WeaponFireChunk chunk;
        chunk.init();
        buildFireTarget(chunk, target, targetPoint, weapon - numOther, facing, 0, 0, 0, hitLocation);
        recordFireChunk(this, chunk, target, badChunk);  // 0x670ef6
      }
      fx = makeFireFx(master);  // 0x670f50
      if (target != nullptr && target->objectClass == 2) bodyPart = bodyPartOf(target, hitLocation);  // 0x670f98
    }
    if (fx != nullptr) {
      if (target != nullptr) {
        addBulletShot(fx, shot);
        connectWeaponFx(fx, this, target, bodyPart, shot);  // 0x670b37, 0x670b96, 0x670be7, 0x671007 to 0x6710af
      } else if (targetPoint != nullptr) {  // FIX (A): no point
        addBulletShot(fx, shot);
        connectMissedFx(fx, this, *targetPoint, &shot);  // 0x670c55, 0x670c79, 0x670c96
        if (pilot != nullptr) pilot->clearCurTacOrder(1, 0);  // 0x670ca5
      }
      listWeaponFx(fx);  // 0x670caa
    }
  } else if (streak == 0) {  // 0x6711a6
    if (shots != 9999) deductWeaponShot(weapon, 1);  // 0x6711c1
    _WeaponShotInfo shot;
    if (master.form == 9) {  // 0x6711ef
      const int32_t numMissiles = master.weapon.numMissiles;
      int32_t count = crt_ftol(double(numMissiles) * 0.5 + 0.5);  // 0x67120d
      if (count < 1) count = 1;
      if (count > numMissiles) count = numMissiles;
      if (count != 0) {  // 0x671233
        GameObject* fx = makeFireFx(master);  // 0x67126f
        shot.init(this, masterId, float(double(master.weapon.damage) * double(count)), -1, facing);  // 0x6712af
        const vector_3d at = missPoint(target, targetPoint, true);
        if (server) {
          WeaponFireChunk chunk;
          chunk.init();
          chunk.buildLocationTarget(at, weapon - numOther, 0, count);  // 0x6713d0
          recordFireChunk(this, chunk, target, badMissChunk);  // 0x671467
        }
        if (fx != nullptr) {
          addBulletShot(fx, shot);
          connectMissedFx(fx, this, at, &shot);  // 0x6714e5, 0x671511, 0x67152c
          listWeaponFx(fx);  // 0x67184d
        }
      }
    } else {
      shot.init(this, masterId, master.weapon.damage, -1, facing);  // 0x67157e
      GameObject* fx = makeFireFx(master);  // 0x67159e
      const vector_3d at = missPoint(target, targetPoint, false);
      if (server) {
        WeaponFireChunk chunk;
        chunk.init();
        chunk.buildLocationTarget(at, weapon - numOther, 0, 0);  // 0x6716df
        recordFireChunk(this, chunk, target, badMissChunk);  // 0x671776
      }
      if (fx != nullptr) {
        addBulletShot(fx, shot);
        connectMissedFx(fx, this, at, &shot);  // 0x6717f4, 0x671818, 0x671837
        listWeaponFx(fx);  // 0x67184d
      }
    }
  }
  finishFire(this, targetPilot);  // 0x67186d
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006719a0 ?handleWeaponFire@GroundVehicle@@UAEJJPAVGameObject@@PAVvector_3d@@HMJJJJ@Z
// FIX (A): the same guards as fireWeapon, and a hit with neither a target nor a point makes no effect.
int32_t GroundVehicle::handleWeaponFire(int32_t weapon, GameObject* target, vector_3d* targetPoint, int hit,
                                        float entryAngle, int32_t numMissiles, int32_t numMissilesHit,
                                        int32_t numAntiMissiles, int32_t hitLocation) {
  const int32_t shots = getWeaponShots(weapon);  // 0x6719b1
  startWeaponRecycle(weapon);  // 0x6719bf
  const uint8_t masterId = inventory[weapon].masterId;
  const MasterComponent& master = MasterComponentList[masterId];
  const int32_t streak = master.weapon.flags & 1;  // 0x6719eb
  if (hit != 0) {  // 0x6719fa
    if (shots != 9999) deductWeaponShot(weapon, 1);  // 0x671a10
    GameObject* fx = nullptr;
    _WeaponShotInfo shot;
    int32_t bodyPart = 0;
    if (master.form == 9) {  // 0x671a30
      if (numAntiMissiles > 0 && target != nullptr) target->reduceAntiMissileAmmo(numAntiMissiles);  // 0x671a48
      if (numMissilesHit != 0) {  // 0x671a75
        fx = makeFireFx(master);  // 0x671a8c
        Assert(hitLocation != -2, uint32_t(TargetRolo), " GroundVehicle.handleWeaponFire: Bad Hit Location ");  // 0x671ac6
        if (target != nullptr && target->objectClass == 2) bodyPart = bodyPartOf(target, hitLocation);  // 0x671aeb
        shot.init(this, masterId, float(double(master.weapon.damage) * double(numMissilesHit)), hitLocation, entryAngle);  // 0x671b13
      }
    } else {  // 0x671cce
      shot.init(this, masterId, master.weapon.damage, hitLocation, entryAngle);  // 0x671cee
      fx = makeFireFx(master);  // 0x671d24
      if (target != nullptr && target->objectClass == 2) bodyPart = bodyPartOf(target, hitLocation);  // 0x671d6d
    }
    if (fx != nullptr) {
      if (target != nullptr) {
        addBulletShot(fx, shot);
        connectWeaponFx(fx, this, target, bodyPart, shot);  // 0x671b95, 0x671bf7, 0x671c48, 0x671dc6 to 0x671e8c
      } else if (targetPoint != nullptr) {  // FIX (A): no point
        addBulletShot(fx, shot);
        connectMissedFx(fx, this, *targetPoint, &shot);  // 0x671cad, 0x671f05, 0x671f21
        if (pilot != nullptr) pilot->clearCurTacOrder(1, 0);  // 0x671f42
      }
      listWeaponFx(fx);  // 0x671f47
    }
  } else {  // 0x671f71
    Assert(target == nullptr, 0, " GVehicl.handleWeaponFire: target should be NULL with network miss! ");  // 0x671f85
    Assert(targetPoint != nullptr, 0, " GVehicl.handleWeaponFire: MUST have targetpoint with network miss! ");  // 0x671f9e
    if (streak != 0) {  // 0x671fab
      CurMoverWeaponFireChunk.unpack(this);
      DebugWeaponFireChunk(&CurMoverWeaponFireChunk, nullptr, this);  // 0x671fc0
      Assert(0, 0, " GVehicl.handleWeaponFire: streaks shouldn't miss! ");  // 0x671fd0
    }
    if (shots != 9999) deductWeaponShot(weapon, 1);  // 0x671fe8
    if (master.form == 9) {  // 0x672007
      if (numMissiles > 0) {  // 0x672017
        GameObject* fx = makeFireFx(master);  // 0x672048
        _WeaponShotInfo shot;
        shot.init(this, masterId, float(double(master.weapon.damage) * double(numMissiles)), -1, entryAngle);  // 0x672088
        if (fx != nullptr && targetPoint != nullptr) {
          addBulletShot(fx, shot);
          connectMissedFx(fx, this, *targetPoint, &shot);  // 0x6720f0, 0x672113, 0x67212f
          listWeaponFx(fx);  // 0x672134
        }
      }
    } else {  // 0x67215e
      _WeaponShotInfo shot;
      shot.init(this, masterId, master.weapon.damage, -1, entryAngle);  // 0x67217e
      GameObject* fx = makeFireFx(master);  // 0x6721b4
      if (fx != nullptr && targetPoint != nullptr) {
        addBulletShot(fx, shot);
        connectMissedFx(fx, this, *targetPoint, &shot);  // 0x672238, 0x67225b, 0x672277
        listWeaponFx(fx);  // 0x67227c
      }
    }
  }
  MechWarrior* targetPilot = nullptr;
  if (target != nullptr) {  // 0x6722a1
    const int32_t cls = target->objectClass;
    if (cls == 2 || cls == 3 || cls == 4 || cls == 8) {
      targetPilot = target->getPilot();  // 0x6722c1
      if (targetPilot != nullptr) {  // FIX (A): no pilot
        targetPilot->updateAttackerStatus(uint32_t(partId), events.scenarioTime);  // 0x6722d6
        targetPilot->triggerAlarm(0, uint32_t(partId));  // 0x6722e0
      }
    }
  }
  finishFire(this, nullptr);  // 0x6722e5
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00669110 ?loadGroundVehicleGameSystem@@YAJPAVFitIniFile@@@Z (loadGroundVehicleGameSystem)
int32_t loadGroundVehicleGameSystem(FitIniFile* gameSystemFile) {
  FitIniFile* const f = gameSystemFile;
  int32_t result = f->seekBlock("GroundVehicle:FireWeapon");
  if (result != 0) return result;
  if ((result = f->readIdLongArray("AttackerMoveModifier", GroundVehicleAttackerMoveModifier, 4)) != 0) return result;
  if ((result = f->seekBlock("GroundVehicle:Damage")) != 0) return result;
  if ((result = f->readIdLongArray("CriticalHitTable", GroundVehicleCriticalHitTable, 0xb)) != 0) return result;
  if ((result = f->seekBlock("GroundVehicle:Collision")) != 0) return result;
  if ((result = f->readIdFloat("collisionThreshold", gvCollisionThreshold)) != 0) return result;
  if ((result = f->readIdFloat("objectThreshold", gvObjectCollisionThreshold)) != 0) return result;
  if ((result = f->readIdFloat("tonnageThreshold", gvTonnageCollisionThreshold)) != 0) return result;
  if ((result = f->readIdFloat("treeDeflection", gvTreeDeflection)) != 0) return result;
  if ((result = f->seekBlock("GroundVehicle:Movement")) != 0) return result;
  int32_t value = 0;
  if (f->readIdLong("CrashAvoidSelf", value) == 0) DefaultGroundVehicleCrashAvoidSelf = value;
  if (f->readIdLong("CrashAvoidPath", value) == 0) DefaultGroundVehicleCrashAvoidPath = value;
  if (f->readIdLong("CrashBlockSelf", value) == 0) DefaultGroundVehicleCrashBlockSelf = value;
  if (f->readIdLong("CrashBlockPath", value) == 0) DefaultGroundVehicleCrashBlockPath = value;
  float yield = 0.0f;
  if (f->readIdFloat("CrashYieldTime", yield) == 0) DefaultGroundVehicleCrashYieldTime = yield;
  if ((result = f->readIdFloat("SweeperSlowTime", gvSweepTime)) != 0) return result;
  if ((result = f->readIdFloat("WalkSpeed", gvWalkSpeed)) != 0) return result;
  return f->readIdFloat("HillSpeedFactor", gvHillSpeedFactor);
}

// MCX.EXE 2.99.7.2601 @ 0x006c1738 (MoveMap::setUp: the moving vehicle's +0x8d0)
int32_t groundVehicleSkipsMines(GameObject* vehicle) { return static_cast<GroundVehicle*>(vehicle)->mineSweeper; }

// MCX.EXE 2.99.7.2601 @ 0x006c1b20 (MoveMap::setUp: the moving vehicle's +0x8d8, its pilot's +0xa3c)
int32_t groundVehicleSeeksMiddles(GameObject* vehicle) {
  auto* v = static_cast<GroundVehicle*>(vehicle);
  if (v->layingMines == 0) return 0;
  if (v->pilot == nullptr) return 0;  // FIX (A): docs/fixes.md (groundVehicleSeeksMiddles)
  return v->pilot->curTacOrder.fieldf0 == 1;
}
