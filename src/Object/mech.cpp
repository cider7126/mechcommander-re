// The original's L:\mcx\Object\Mech.cpp (the type). docs/objects.md.
#include "Object/mech.h"
#include "Object/jet.h"
#include "iface/iface.h"
#include "network/multplyr.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <new>
#include <string>
#include <vector>

#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Camera/camlist.h"
#include "Engine/ceglist.h"
#include "Engine/elements.h"
#include "Object/comndr.h"
#include "Object/team.h"
#include "Vfx/vfx.h"
#include "crt/assert.h"
#include "crt/fixed.h"
#include "gui/afont.h"
#include "gui/aobject.h"
#include "gui/aport.h"
#include "mission/scenario.h"
#include "Engine/crater.h"
#include "Object/artlry.h"
#include "Object/collsn.h"
#include "Object/explode.h"
#include "Object/object.h"
#include "Object/objque.h"
#include "Object/prjlase.h"
#include "Object/bridge.h"
#include "Object/wchunk.h"
#include "Terrain/terrain.h"
#include "fixes/fixes.h"
#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/cvmath.h"
#include "Lib/Packet.h"
#include "Lib/aError.h"
#include "Object/aictrl.h"
#include "Object/cmponent.h"
#include "Object/contact.h"
#include "Object/debris.h"
#include "Object/elemntl.h"
#include "Object/gvehicl.h"
#include "Object/mechctrl.h"
#include "Object/mechdyn.h"
#include "Object/netctrl.h"
#include "Object/plyrctrl.h"
#include "Object/smoke.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Sound/soundsys.h"
#include "abl/abldbug.h"
#include "ai/move.h"
#include "crt/ftol.h"
#include "crt/x87cmp.h"
#include "gui/aobject.h"
#include "gui/aport.h"
#include "gui/events.h"
#include "main.h"
#include "mission/scenario.h"
#include "sprite/mactor.h"
#include "upgrades/widescreen/battlefield.h"

int32_t DefaultMechCrashAvoidSelf = 1;
int32_t DefaultMechCrashAvoidPath = 1;
int32_t DefaultMechCrashBlockSelf = 1;
int32_t DefaultMechCrashBlockPath = 1;
float DefaultMechCrashYieldTime = 2.0f;
int32_t MechPilotCheckConditions[2] = {25, 25};                // 0x00790e2c
int32_t MechPilotCheckTerrainEffect[64] = {};                  // 0x007de54c
// MCX.EXE 2.99.7.2601 @ 0x0067afa0 (startCk's initializer): never read; preserved
int64_t startCk = 0;  // 0x007de540
// MCX.EXE 2.99.7.2601 @ 0x0067afc0 (endCk's initializer): never read; preserved
int64_t endCk = 0;  // 0x007de538
int32_t AttackerMoveModifier[9] = {0, 0, 10, 20, 10, 5, 30, 0, 0};  // 0x00790d30
float mechCollisionThreshold = 0.0f;                           // 0x007de64c
float objectCollisionThreshold = 0.0f;                         // 0x007de650
float tonnageCollisionThreshold = 0.0f;                        // 0x007de654
float treeDeflection = 0.0f;                                   // 0x007de658
float mechPivotAngle = 0.0f;                                   // 0x007de65c
float mechPivotThrottle = 0.0f;                                // 0x007de660
float MaxVelocityMag = 0.0f;
int32_t DefaultMechJumpCost = 5000;
int32_t MechJumpOffsets[7] = {8, 16, 40, 56, 72, 88, 104};  // 0x00790e58
BattleMechHooks battleMechHooks;
const int8_t MechStateByGesture[28] = {0, 1, 1, 2, 2, 2, 2, 3, 3, 4, 4, 5, 2, 2,
                                       8, 7, 8, 7, 8, 7, 6, 7, 7, 7, 8, 0, 0, 0};
const int32_t MechHitSectionTable[5] = {1, 1, 0, 2, 1};  // 0x00790bfc
int8_t CriticalHitTable[4] = {58, 83, 97, 100};                     // 0x00790d54
int8_t MechTransferHitTable[8] = {1, -1, 1, 1, 2, 3, 2, 3};             // 0x00790e18
int8_t MechArmorToBodyLocation[11] = {0, 1, 2, 3, 4, 5, 6, 7, 1, 2, 3};  // 0x00790e20
int8_t MechHitLocationTable[12][11] = {  // 0x00790d94
    {30, 20, 25, 25, 0, 0, 0, 0, 0, 0, 0},  {30, 0, 0, 0, 0, 0, 0, 0, 20, 25, 25},
    {20, 15, 25, 0, 0, 0, 0, 0, 15, 25, 0},  {20, 15, 0, 25, 0, 0, 0, 0, 15, 0, 25},
    {0, 20, 20, 20, 20, 20, 0, 0, 0, 0, 0},  {0, 0, 0, 0, 20, 20, 0, 0, 20, 20, 20},
    {0, 0, 25, 0, 50, 0, 0, 0, 0, 25, 0},    {0, 0, 0, 25, 0, 50, 0, 0, 0, 0, 25},
    {0, 10, 0, 0, 0, 0, 45, 45, 0, 0, 0},    {0, 0, 0, 0, 0, 0, 45, 45, 10, 0, 0},
    {0, 0, 0, 0, 0, 0, 100, 0, 0, 0, 0},     {0, 0, 0, 0, 0, 0, 0, 100, 0, 0, 0}};

// MCX.EXE 2.99.7.2601 @ 0x00674db0 ?init@BattleMechType@@QAEXXZ (BattleMechType::init)
void BattleMechType::init() {
  rightArmPiece = uint32_t(-1);
  leftArmPiece = uint32_t(-1);
  destroyedPiece = uint32_t(-1);
  crashAvoidSelf = DefaultMechCrashAvoidSelf;
  crashAvoidPath = DefaultMechCrashAvoidPath;
  crashBlockSelf = DefaultMechCrashBlockSelf;
  crashBlockPath = DefaultMechCrashBlockPath;
  id = 0;
  name = nullptr;
  alignment = 0;
  chassis = 0;
  tonnageClass = 0;
  endoSteel = 0;
  internalStructureTonnage = 0;
  field50 = 0;
  hotSpotTable = nullptr;
  hotSpots = nullptr;
  jumpData = nullptr;
  footprintType = 1;
  outlines = nullptr;
  weapons = nullptr;
  numFramesPerHotSpot = nullptr;
  numWeapons = 0;
  numOthers = 0;
  numHotSpotPackets = 0;
  dynamics = nullptr;
  crashYieldTime = DefaultMechCrashYieldTime;
  explosionDamage = 0;
  explosionRadius = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00676820 ?createInstance@BattleMechType@@UAEPAVBaseObject@@XZ (BattleMechType::createInstance)
GameObject* BattleMechType::createInstance() {
  auto* object = new (0x958) BattleMech;
  if (object == nullptr) return nullptr;
  object->BaseObject::init();
  object->GameObject::init();
  object->BigGameObject::init();
  object->frame.resetToWorldFrame();
  object->statusChunk.init();
  object->moveChunk.init();
  object->Mover::init();
  object->BattleMech::init();
  if (object->init(this) != 0) return nullptr;
  object->field08 = int32_t(NextIdNumber++);
  return object;
}

// MCX.EXE 2.99.7.2601 @ 0x00675380 ?handleCollision@BattleMechType@@UAEHPAVGameObject@@0@Z (BattleMechType::handleCollision)
int32_t BattleMechType::handleCollision(GameObject* collidee, GameObject* collider) {
  if (objectTypeHooks.handleCollision != nullptr) return hookCollision(this, collidee, collider);
  if (inNetworkGame() && !isNetworkServer()) return 0;  // MPlayer +0x2e8
  GameObject* const self = collidee;
  const double halfPi = 1.5707963267910001;  // 0x0077cb50
  // 0x0067543a: the frame turned in its i,j plane.
  auto turn = [self](double angle) {
    const float s = float(std::sin(angle)), c = float(std::cos(angle));
    frame_of_ref f = self->getFrame();
    const vector_3d oldI = f.i;
    f.i = f.i * c + f.j * s;
    f.j = f.j * c - oldI * s;
    self->setFrame(f);
  };
  auto stillFree = [self, collider]() {
    return self->getCollisionFreeFrom() == collider &&
           double(self->getCollisionFreeTime()) >= double(events.scenarioTime);  // (NaN: not free, 0x6756c1)
  };
  auto freeFrom = [self, collider]() {
    self->setCollisionFreeFrom(collider);
    self->setCollisionFreeTime(float(double(events.scenarioTime) + 2.0));
  };
  auto shotBy = [](GameObject* target, GameObject* attacker, int32_t attackSource, double scale) {
    _WeaponShotInfo shot;
    const int32_t hitLocation = target->calcHitLocation(attacker, -1, attackSource, 0);
    const float angle = target->relFacingTo(attacker->getPosition(), -1);
    shot.init(attacker, -1, float(double(attacker->getTonnage()) * scale + 0.5), hitLocation, angle);
    target->handleWeaponHit(&shot, inNetworkGame() ? 1 : 0);
    return shot;
  };
  int32_t sameSide = 0;
  int32_t selfJumped = static_cast<Mover*>(self)->isJumping(nullptr);
  int32_t otherJumped = 0;
  int32_t sound = 4;
  switch (collider->objectClass) {
    case 2:
    case 3: {  // 0x0067554a, 0x00675612
      MechWarrior* mine = self->getPilot();
      MechWarrior* theirs = collider->getPilot();
      // FIX (A): docs/fixes.md (BattleMechType::handleCollision): either with no pilot, nothing (the original reads
      // the pilots' +0x68 through address 0).
      if (mine == nullptr || theirs == nullptr) return 0;
      if (collider->objectClass == 2) {
        if (mine->alignment != theirs->alignment) {
          if (theirs->curTacOrder.code == 0x10)
            theirs->fielde8++;
          else if (theirs->curTacOrder.code == 4 && mine->curTacOrder.getJumpTarget() == self)
            mine->fieldf0++;
        }
        otherJumped = static_cast<Mover*>(collider)->isJumping(nullptr);
        auto* other = static_cast<BattleMech*>(collider);
        if (otherJumped == 0 && double(other->field8b0) >= 0.0)  // +0x8b0
          otherJumped = !(double(events.scenarioTime) - double(other->field8b0) >= 0.5) ? 1 : 0;
      }
      auto* me = static_cast<BattleMech*>(self);
      int32_t jumped = 1;
      if (selfJumped == 0) {
        jumped = otherJumped != 0;
        if (double(me->field8b0) >= 0.0) {
          const double since = double(events.scenarioTime) - double(me->field8b0);
          me->field8b0 = -1.0f;
          if (!(since >= 0.5)) selfJumped = 1, jumped = 1;
        }
      }
      if (mine->alignment == theirs->alignment) {
        sameSide = 1;
        if (jumped == 0) return 0;
      } else if (jumped == 0) {
        if (mine->curTacOrder.getRamTarget() != collider && theirs->curTacOrder.getRamTarget() != self) return 0;
      }
      if (stillFree()) return 0;
      freeFrom();
      turn(halfPi);
      self->getVelocity();
      const double scale = sameSide != 0 ? 0.01 : 0.1;  // 0x0077c0c8, 0x0077d1f0
      if (jumped != 0) {
        if (selfJumped != 0) {
          shotBy(self, collider, 3, scale);
          _WeaponShotInfo shot;  // 0x00675937
          const int32_t hitLocation = collider->calcHitLocation(self, -1, 2, 0);
          const float angle = collider->relFacingTo(self->getPosition(), -1);
          shot.init(self, -1, float(double(collider->getTonnage()) * scale + 0.5), hitLocation, angle);
          collider->handleWeaponHit(&shot, inNetworkGame() ? 1 : 0);
          vector_3d at = collider->getPosition();
          CreateExplosion(0x290, at, 0.0f, 0.0f);
        }
      } else {
        shotBy(self, collider, 1, scale);
      }
      static_cast<Mover*>(self)->bounceToAdjCell();
      if (sameSide != 0) return 0;
      break;
    }
    case 4: {  // 0x00675b06
      MechWarrior* mine = self->getPilot();
      MechWarrior* theirs = collider->getPilot();
      if (mine == nullptr || theirs == nullptr) return 0;  // FIX (A): docs/fixes.md (BattleMechType::handleCollision)
      if (mine->alignment == theirs->alignment) return 0;
      if (mine->curTacOrder.getRamTarget() != collider && theirs->curTacOrder.getRamTarget() != self) return 0;
      if (stillFree()) return 0;
      if (collider->isMarine() != 0) return 0;
      freeFrom();
      self->getVelocity();
      _WeaponShotInfo shot;
      const int32_t hitLocation = self->calcHitLocation(collider, -1, 1, 0);
      const float angle = self->relFacingTo(collider->getPosition(), -1);
      shot.init(collider, -1, elmDamageOnImpact, hitLocation, angle);
      self->handleWeaponHit(&shot, inNetworkGame() ? 1 : 0);
      sound = 0x1e;
      break;
    }
    case 0x10:
    case 0x1b: {  // 0x00675c49
      if (stillFree()) return 0;
      freeFrom();
      const vector_3d v = self->getVelocity();
      double sum = double(v.x) * v.x;
      sum += double(v.z) * v.z;
      sum += double(v.y) * v.y;
      if (!(std::sqrt(sum) > double(mechCollisionThreshold))) static_cast<Mover*>(self)->bounceToAdjCell();
      _WeaponShotInfo shot = shotBy(self, collider, 1, 0.1);
      collider->handleWeaponHit(&shot, inNetworkGame() ? 1 : 0);
      break;
    }
    case 0x15: {  // 0x00675d81
      if (stillFree()) return 0;
      freeFrom();
      frame_of_ref f = self->getFrame();
      collider->getObjectType();
      double deflection = 0.0;
      if (!(double(tonnageClass) >= double(tonnageCollisionThreshold)))  // +0x3c
        deflection = double(tonnageCollisionThreshold) / double(tonnageClass) * double(treeDeflection);
      if (deflection > 0.0) {
        const double a = deflection * 0.0174532925199;  // 0x0077c2a0
        const float s = float(std::sin(a));
        const double c = std::cos(a);
        const vector_3d i = f.i, j = f.j;
        f.i.x = float(c * i.x + double(s) * j.x);
        f.i.y = float(double(float(c * i.y)) + double(float(s * j.y)));
        f.i.z = float(double(float(c * i.z)) + double(float(s * j.z)));
        f.j.x = float(double(float(c * j.x)) - double(float(i.x * s)));
        f.j.y = float(double(float(c * j.y)) - double(float(i.y * s)));
        f.j.z = float(c * j.z - double(float(i.z * s)));
        self->setFrame(f);
      }
      break;
    }
    case 0x1d:  // 0x006753e1
      if (stillFree()) return 0;
      freeFrom();
      turn(halfPi);
      self->getVelocity();
      static_cast<Mover*>(self)->bounceToAdjCell();
      break;
    default:
      return 0;
  }
  // FIX (A): docs/fixes.md (BattleMechType::handleCollision): no sound system, no sound.
  if (soundSystem != nullptr) soundSystem->playDigitalSample(uint32_t(sound), 1, self, 0, 0);  // 0x00675f2e
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00675f80 ?handleDestruction@BattleMechType@@UAEHPAVGameObject@@0@Z (BattleMechType::handleDestruction)
int32_t BattleMechType::handleDestruction(GameObject* collidee, GameObject* collider) {
  if (objectTypeHooks.handleDestruction != nullptr) return hookDestruction(this, collidee, collider);
  auto* mech = static_cast<BattleMech*>(collidee);
  MechWarrior* pilot = mech->getPilot();
  if (pilot == nullptr) {
    Fatal(0, " No Pilot in this mech! ");
    return 1;  // FIX (A): docs/fixes.md (BattleMechType::handleDestruction)
  }
  if (mech->getPoint() == mech) mech->group->setPoint(nullptr);  // 0x675faf
  if (mech->sensor != nullptr) mech->sensor->disable();
  mech->field794 = 0.8f;  // 0x3f4ccccd
  if (mech->checkMapEdge != 0) {
    pilot->handleAlarm(8, 0);
    interfaceRemoveMech(mech->partId);  // 0x6d05f0
    return 1;
  }
  pilot->handleAlarm(7, collider != nullptr ? uint32_t(collider->partId) : 0u);
  mech->status = 2;
  mech->field8ec = 0;
  std::memset(mech->field798, 0, sizeof mech->field798);
  for (int32_t i = 0; i < mech->numBodyLocations; ++i) mech->destroyBodyLocation(i);
  // FIX (A): docs/fixes.md (BattleMechType::handleDestruction): no home team, an enemy's.
  if (homeTeam != nullptr && mech->getAlignment() == homeTeam->alignment)
    friendlyDestroyed = 1;
  else
    enemyDestroyed = 1;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00675330 ?destroy@BattleMechType@@UAEXXZ (BattleMechType::destroy)
// The hot spot data stays in the types' heap (the heap goes with the table).
void BattleMechType::destroy() {
  if (name != nullptr) {
    systemHeap->free(name);
    name = nullptr;
  }
  if (dynamics != nullptr) {
    dynamics->DynamicsType::destroy();
    delete dynamics;
  }
  dynamics = nullptr;
  ObjectType::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x00674e50 ?init@BattleMechType@@UAEJPAVFile@@K@Z (BattleMechType::init)
// Header's FileType must be "MechType" (else -1); Dynamics' Type must be 1 (else -0x5fffd). A CrashYieldTime read
// is replaced by the last crash number read (docs/discoveries.md; no mech on the disc has a MovementSystem block).
int32_t BattleMechType::init(File* objFile, uint32_t fileSize) {
  static const char* const kStructure[8] = {"Head",    "CenterTorso", "LeftTorso", "RightTorso",
                                            "LeftArm", "RightArm",    "LeftLeg",   "RightLeg"};
  FitIniFile fit;
  int32_t result = fit.open(objFile, fileSize, 50);
  if (result != 0) return result;
  if ((result = fit.seekBlock("Header")) != 0) return result;
  char fileType[128];
  if ((result = fit.readIdString("FileType", fileType, 127)) != 0) return result;
  if (std::strcmp(fileType, "MechType") != 0) return -1;
  if ((result = fit.seekBlock("General")) != 0) return result;
  if ((result = fit.readIdULong("ID", id)) != 0) return result;
  uint8_t type = 0;
  if ((result = fit.readIdUChar("Type", type)) != 0) return result;
  alignment = unitAlignmentByte(type);
  // FIX (A): the original copies its uninitialized buffer when Name is missing (every unit on the disc has one).
  char unitName[128] = {};
  fit.readIdString("Name", unitName, 127);
  name = copyUnitName(unitName);
  if ((result = fit.readIdUChar("Chassis", chassis)) != 0) return result;
  if ((result = fit.readIdFloat("TonnageClass", tonnageClass)) != 0) return result;
  if (fit.readIdFloat("ExplosionRadius", explosionRadius) != 0) explosionRadius = 0.0f;
  if (fit.readIdFloat("ExplosionDamage", explosionDamage) != 0) explosionDamage = 0.0f;
  uint8_t endo = 0;
  if ((result = fit.readIdUChar("EndoSteel", endo)) != 0) return result;
  endoSteel = endo;
  if ((result = fit.readIdFloat("InternalStructureTonnage", internalStructureTonnage)) != 0) return result;
  if ((result = fit.seekBlock("InternalStructure")) != 0) return result;
  for (int i = 0; i < 8; i++) {
    if ((result = fit.readIdUChar(kStructure[i], internalStructure[i])) != 0) return result;
  }
  if ((result = fit.seekBlock("Debris")) != 0) return result;
  if ((result = fit.readIdULong("RightArmPiece", rightArmPiece)) != 0) return result;
  if ((result = fit.readIdULong("LeftArmPiece", leftArmPiece)) != 0) return result;
  if ((result = fit.readIdULong("DestroyedPiece", destroyedPiece)) != 0) return result;
  if ((result = fit.seekBlock("Dynamics")) != 0) return result;
  uint32_t dynamicsType = 0;
  if ((result = fit.readIdULong("Type", dynamicsType)) != 0) return result;
  if (dynamicsType != 1) return -0x5fffd;
  dynamics = new (0x28) MechDynamicsType;
  if (dynamics == nullptr) return -0x5fffe;
  if ((result = dynamics->init(&fit)) != 0) return result;
  if (fit.seekBlock("MovementSystem") == 0) {
    int32_t value = 0;
    if (fit.readIdLong("CrashAvoidSelf", value) == 0) crashAvoidSelf = value;
    if (fit.readIdLong("CrashAvoidPath", value) == 0) crashAvoidPath = value;
    if (fit.readIdLong("CrashBlockSelf", value) == 0) crashBlockSelf = value;
    if (fit.readIdLong("CrashBlockPath", value) == 0) crashBlockPath = value;
    float yield = 0.0f;
    if (fit.readIdFloat("CrashYieldTime", yield) == 0) crashYieldTime = float(value);
  }
  if ((result = loadHotSpots(&fit)) != 0) return result;
  return ObjectType::init(&fit);
}

// MCX.EXE 2.99.7.2601 @ 0x006760a0 ?loadHotSpots@BattleMechType@@QAEJPAVFitIniFile@@@Z (BattleMechType::loadHotSpots)
// HotSpots' HotSpotFileName names four files in shapesPath: .hsp (a packet per gesture, then the gestures' table),
// .out (a packet per gesture), .inf (Info and Gesture%d blocks) and .jmp (read whole). docs/objects.md.
int32_t BattleMechType::loadHotSpots(FitIniFile* mechFile) {
  if (mechFile == nullptr) return 0;
  int32_t result = mechFile->seekBlock("HotSpots");
  if (result != 0) return result;
  char fileName[80];
  if ((result = mechFile->readIdString("HotSpotFileName", fileName, 79)) != 0) return result;
  int32_t footprint = 0;
  if ((result = mechFile->readIdLong("FootprintType", footprint)) != 0) return result;
  footprintType = footprint;
  FullPathFileName hspName, outName, infName, jmpName;
  hspName.init(shapesPath, fileName, ".hsp");
  outName.init(shapesPath, fileName, ".out");
  infName.init(shapesPath, fileName, ".inf");
  jmpName.init(shapesPath, fileName, ".jmp");
  PacketFile hsp;
  if ((result = hsp.open(hspName.fullName, READ, 50)) != 0) return result;
  PacketFile out;
  if ((result = out.open(outName.fullName, READ, 50)) != 0) return result;
  FitIniFile inf;
  if ((result = inf.open(infName.fullName, READ, 50)) != 0) return result;
  File jmp;
  if ((result = jmp.open(jmpName.fullName, READ, 50)) != 0) return result;
  if ((result = inf.seekBlock("Info")) != 0) return result;
  if ((result = inf.readIdULong("numHotSpotPackets", numHotSpotPackets)) != 0) return result;
  if ((result = inf.readIdULong("numWeapons", numWeapons)) != 0) return result;
  if ((result = inf.readIdULong("numOthers", numOthers)) != 0) return result;

  const int32_t weaponCount = int32_t(numWeapons);
  weapons = reinterpret_cast<uint32_t*>(typeHeapMalloc(numWeapons * 4));
  if (weapons == nullptr) return -0x5fff4;
  char key[20];
  for (int32_t i = 0; i < weaponCount; i++) {
    std::snprintf(key, sizeof key, "weapon%d", i);
    if ((result = mechFile->readIdULong(key, weapons[i])) != 0) return result;
  }

  const uint32_t tableSize = numHotSpotPackets << 5;
  hotSpotTable = typeHeapMalloc(tableSize);
  if (hotSpotTable == nullptr) return -0x5fff5;
  std::memset(hotSpotTable, 0, tableSize);
  const int32_t gestures = int32_t(numHotSpotPackets);
  if (hsp.seekPacket(gestures) == 0) {
    if (uint32_t(hsp.getPacketSize()) != tableSize) return -0x5fff3;
    hsp.readPacket(gestures, hotSpotTable);
  }
  const uint32_t listSize = uint32_t(gestures) * 4 + 4;
  hotSpots = reinterpret_cast<uint32_t*>(typeHeapMalloc(listSize));
  if (hotSpots == nullptr) return -0x5fff4;
  std::memset(hotSpots, 0, listSize);
  outlines = reinterpret_cast<uint32_t*>(typeHeapMalloc(numHotSpotPackets * 4 + 4));
  if (outlines == nullptr) return -0x5fff1;
  std::memset(outlines, 0, numHotSpotPackets * 4 + 4);
  numFramesPerHotSpot = reinterpret_cast<uint32_t*>(typeHeapMalloc(numHotSpotPackets * 4 + 4));
  // FIX (A): the original doesn't test this one and writes through null when the heap is full. docs/fixes.md.
  if (numFramesPerHotSpot == nullptr && numHotSpotPackets != 0) return -0x5fff4;
  for (int32_t i = 0; i < int32_t(numHotSpotPackets); i++) {
    std::snprintf(key, sizeof key, "Gesture%d", i);
    if ((result = inf.seekBlock(key)) != 0) return result;
    if ((result = inf.readIdULong("numFramesPerHotSpot", numFramesPerHotSpot[i])) != 0) return result;
    if (hsp.seekPacket(i) != 0) return -0x5fff2;
    uint8_t* packet = typeHeapMalloc(uint32_t(hsp.getPacketSize()));
    hotSpots[i] = ObjectTypeManager::objectTypeCache->addressOf(packet);
    if (packet == nullptr) return -0x5fff4;
    hsp.readPacket(i, packet);
    if (out.seekPacket(i) == 0 && out.getPacketSize() != 0) {
      uint8_t* outline = typeHeapMalloc(uint32_t(out.getPacketSize()));
      outlines[i] = ObjectTypeManager::objectTypeCache->addressOf(outline);
      if (outline == nullptr) return -0x5fff1;
      out.readPacket(i, outline);
    }
  }
  const uint32_t jumpSize = jmp.fileSize();
  jumpData = typeHeapMalloc(jumpSize);
  if (jumpData == nullptr) return -0x5fff4;
  std::memset(jumpData, 0, jmp.fileSize());
  jmp.read(jumpData, int32_t(jmp.fileSize()));
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006785b0 ?calcLegStatus@BattleMech@@QAEJXZ (BattleMech::calcLegStatus)
// The legs' state from the two leg locations (6 and 7): both destroyed 3 (and the pilot's alarm 6, only with a pilot:
// 0x6785dd), one 2 and the radio message 0x1e. With location 7 the one destroyed the message is said once (the
// original tests the state 2 first, 0x6785f4); with only location 6 destroyed it is said on every call (0x678617
// skips that test). FIX (A): no pilot, no radio message (the original calls it through 0, 0x6785fc).
int32_t BattleMech::calcLegStatus() {
  if (body == nullptr) return legStatus;  // FIX (A): no body (init() had no memory; 0x6785bc reads through 0)
  const uint8_t left = body[6].state, right = body[7].state;
  if (right == 2) {
    if (left == 2) {
      legStatus = 3;
      if (pilot != nullptr) pilot->triggerAlarm(6, 0x42);
      return legStatus;
    }
    if (legStatus == 2) return legStatus;
  } else {
    if (left != 2) {
      legStatus = 0;
      return legStatus;
    }
  }
  if (pilot != nullptr) pilot->radioMessage(0x1e, 0);
  legStatus = 2;
  return 2;
}

// MCX.EXE 2.99.7.2601 @ 0x00678630 ?calcTorsoStatus@BattleMech@@QAEJXZ (BattleMech::calcTorsoStatus)
// 1 when the center torso's structure is damaged (location 1's state 1), else 0.
int32_t BattleMech::calcTorsoStatus() {
  if (body == nullptr) return torsoStatus;  // FIX (A): no body (0x678639 reads through 0)
  torsoStatus = body[1].state == 1 ? 1 : 0;
  return torsoStatus;
}

// MCX.EXE 2.99.7.2601 @ 0x00682a80 ?isCaptureable@BattleMech@@UAEHXZ (BattleMech::isCaptureable)
// Left whole for salvage, on the home team's side, and not destroyed. FIX (A): no home team, no capture (the
// original reads it through 0).
int32_t BattleMech::isCaptureable() {
  if (captureable != 0 && homeTeam != nullptr && alignment == homeTeam->alignment && isDestroyed() == 0) return 1;
  return 0;
}

namespace {

uint8_t* nameAt(Mover* m, int32_t offset) { return reinterpret_cast<uint8_t*>(m->name) + (offset - 0xc8); }
int32_t& caseOf(MoverBodyLocation& location) { return *reinterpret_cast<int32_t*>(location.field00); }
int32_t& spacesUsed(MoverBodyLocation& location) { return *reinterpret_cast<int32_t*>(location.field00 + 4); }

}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00676b60 ?init@BattleMech@@UAEXXZ (BattleMech::init)
void BattleMech::init() {
  objectClass = 2;
  body = static_cast<MoverBodyLocation*>(heapObjectNew(objectCache, sizeof(MoverBodyLocation) * 8, 0xa0));
  numBodyLocations = 8;
  for (int32_t i = 0; body != nullptr && i < 8; ++i) {  // FIX (A): no body, none cleared (0x676b8e writes through 0)
    caseOf(body[i]) = 0;
    spacesUsed(body[i]) = 0;
    body[i].data = nullptr;
    body[i].curStructure = 0.0f;
    body[i].field10 = 0;
    body[i].maxStructure = 0;
    body[i].state = 0;
  }
  armor = objectCache->malloc(0x58);
  numArmorLocations = 0xb;
  mechClass = 1;
  legStatus = 0;
  torsoStatus = 0;
  numJumpJets = 0;
  field8b0 = -100.0f;
  jumping = 0;
  jumpGoal.z = 0.0f;
  jumpGoal.y = 0.0f;
  jumpGoal.x = 0.0f;
  field8c4 = -1.0f;
  field8c8 = 0;
  field8cc = 0;
  torsoRotation = 0.0f;
  leftArmRotation = 0.0f;
  rightArmRotation = 0.0f;
  field8d0 = 0;
  field8d4 = 0;
  field8d8 = 0;
  field8dc = 0;
  field8ec = 0;
  field8f0 = 0;
  statusWindow = nullptr;
  field78 = 0;
  overlayWeightClass = 1;
  captureable = 0;
  field948 = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00676c70 ?init@BattleMech@@UAEJPAVObjectType@@@Z (BattleMech::init)
int32_t BattleMech::init(ObjectType* objType) {
  int32_t result = GameObject::init(objType);
  if (result != 0) return result;
  auto* type = static_cast<BattleMechType*>(objType);
  field24 = 1;
  for (int32_t i = 0; body != nullptr && i < 8; ++i)  // FIX (A): no body, none set (0x676c9d)
    body[i].maxStructure = type->internalStructure[i];
  *nameAt(this, 0xdc) = type->chassis;
  alignment = type->alignment;
  std::memcpy(nameAt(this, 0xe0), &type->endoSteel, 4);
  std::memcpy(nameAt(this, 0xe8), &type->internalStructureTonnage, 4);
  std::memcpy(nameAt(this, 0xe4), &type->tonnageClass, 4);
  crashAvoidSelf = type->crashAvoidSelf;
  crashBlockSelf = type->crashBlockSelf;
  crashAvoidPath = type->crashAvoidPath;
  crashBlockPath = type->crashBlockPath;
  crashYieldTime = type->crashYieldTime;
  control = nullptr;
  DynamicsType* dynamicsType = type->dynamics;
  dynamics = dynamicsType != nullptr ? dynamicsType->createInstance() : nullptr;  // FIX (A): 0x676d1f, no type
  if (dynamics == nullptr) return -0x5fff8;
  if ((result = dynamics->init(dynamicsType, this)) != 0) return result;
  // FIX (A): no appearance type list (0x676d56).
  AppearanceType* appType =
      appearanceTypeList != nullptr ? appearanceTypeList->getAppearance(uint32_t(type->appearanceType), 0) : nullptr;
  if (appType == nullptr) return -0x5fff7;
  auto* actor = new MechActor;
  appearance = actor;
  if (actor == nullptr) return -0x5ffff;
  actor->mech = this;
  if ((appType->appearanceNum & 0xff000000) != 0x1000000) return -0x5fff6;
  if ((result = actor->init(appType, this)) != 0) return result;
  objectClass = 2;
  for (int32_t i = 0; i < 4; i++) {
    smoke[i] = nullptr;
    smokeHotSpot[i] = 0;
    smokeTime[i] = 0.0f;
  }
  jets[1] = nullptr;
  jets[0] = nullptr;
  field7c8 = 1000.0f;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00676eb0 ?setControl@BattleMech@@UAEJKKJ@Z (BattleMech::setControl)
int32_t BattleMech::setControl(uint32_t controlType, uint32_t dataType, int32_t) {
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
    auto* ai = new (0x14) MechAIControl;
    control = ai;
    if (ai == nullptr) return -0x5fffc;
    if ((result = ai->init(this)) != 0) return result;
  } else if (controlType == 3) {
    dropControl();
    auto* net = new (0x14) MechNetControl;
    control = net;
    if (net == nullptr) return -0x5fffc;
    if ((result = net->init(this)) != 0) return result;
  } else {
    return -0x5fffb;
  }
  if (dataType != 1 && dataType != 0xffffffff) return -0x5fff9;
  ControlData* data = new (0x28) MechControlData;
  control->data = data;
  if (data == nullptr) return -0x5fffa;
  return data->init(0);
}

// MCX.EXE 2.99.7.2601 @ 0x006770c0 ?init@BattleMech@@UAEJPAVFitIniFile@@@Z (BattleMech::init)
int32_t BattleMech::init(FitIniFile* file) {
  static const char* const kLocations[8] = {"Head",    "CenterTorso", "LeftTorso", "RightTorso",
                                            "LeftArm", "RightArm",    "LeftLeg",   "RightLeg"};
  static const char* const kPlates[11] = {"Head",      "CenterTorso",     "LeftTorso",     "RightTorso",
                                          "LeftArm",   "RightArm",        "LeftLeg",       "RightLeg",
                                          "RearCenterTorso", "RearLeftTorso", "RearRightTorso"};
  int32_t result = file->seekBlock("Header");
  if (result != 0) return result;
  char text[128];
  if ((result = file->readIdString("FileType", text, 0x7f)) != 0) return result;
  if (std::strcmp(text, "MechProfile") != 0) return -1;
  if ((result = file->seekBlock("General")) != 0) return result;
  // FIX (A): the buffer starts empty (the original's is uninitialized, 0x6771a8).
  char mechName[128] = {};
  file->readIdString("Name", mechName, 0x7f);
  ifaceName = static_cast<char*>(systemHeap->malloc(uint32_t(std::strlen(mechName) + 1)));
  if (ifaceName != nullptr) std::strcpy(ifaceName, mechName);  // FIX (A): no test of 0x6771c3's answer
  if (file->readIdLong("ChassisBR", chassisBR) != 0) chassisBR = 100;
  if ((result = file->readIdFloat("CurTonnage", tonnage)) != 0) return result;
  if (file->readIdLong("DescIndex", descIndex) != 0) descIndex = -1;
  char desc[256] = {};
  cLoadString(nullptr, uint32_t(descIndex + 300), desc, 0xfe);
  ifaceString = static_cast<char*>(systemHeap->malloc(uint32_t(std::strlen(desc) + 1)));
  if (ifaceString != nullptr) std::strcpy(ifaceString, desc);  // FIX (A): no test of 0x677282's answer
  if ((result = file->readIdLong("NameIndex", nameIndex)) != 0) return result;
  if ((result = file->readIdLong("NameVariant", nameVariant)) != 0) return result;
  if (file->readIdLong("Pilot", pilotId) != 0) pilotId = -1;
  status = 0;
  if ((result = file->readIdString("icon", name, 0x13)) != 0) return result;
  if (file->readIdBoolean("NotMineYet", notMineYet) != 0) notMineYet = 1;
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
  if ((result = file->readIdUChar("MaxRunSpeed", speed)) != 0) return result;
  maxMoveSpeed = float(speed);
  if (file->seekBlock("MovementSystem") == 0) {
    int32_t value = 0;
    if (file->readIdLong("CrashAvoidSelf", value) == 0) crashAvoidSelf = value;
    if (file->readIdLong("CrashAvoidPath", value) == 0) crashAvoidPath = value;
    if (file->readIdLong("CrashBlockSelf", value) == 0) crashBlockSelf = value;
    if (file->readIdLong("CrashBlockPath", value) == 0) crashBlockPath = value;
    float yield = 0.0f;
    // 0x677467: the last crash number read, not the yield time (docs/discoveries.md).
    if (file->readIdFloat("CrashYieldTime", yield) == 0) crashYieldTime = float(value);
  }
  if ((result = file->seekBlock("Armor")) != 0) return result;
  if ((result = file->readIdUChar("Type", field104[0])) != 0) return result;
  float armorTonnage = 0.0f;
  std::memcpy(&armorTonnage, field104 + 4, 4);
  result = file->readIdFloat("Tonnage", armorTonnage);
  std::memcpy(field104 + 4, &armorTonnage, 4);
  if (result != 0) return result;
  if ((result = file->seekBlock("MaxArmorPoints")) != 0) return result;
  auto* plates = static_cast<MoverArmorLocation*>(armor);
  MoverArmorLocation spare[11] = {};
  if (plates == nullptr) plates = spare;  // FIX (A): no armor block, the points read into none (0x6774d4)
  for (int32_t k = 0; k < 11; ++k)
    if ((result = file->readIdUChar(kPlates[k], plates[k].max)) != 0) return result;
  if ((result = file->seekBlock("CurArmorPoints")) != 0) return result;
  for (int32_t k = 0; k < 11; ++k) {
    uint8_t points = 0;
    if ((result = file->readIdUChar(kPlates[k], points)) != 0) return result;
    plates[k].cur = float(points);
  }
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
  uint8_t& numAntiMissiles = field150[0];
  numAntiMissiles = 0;
  char blockName[128];
  int32_t i = 0;
  for (; i < numOther; ++i) {
    std::snprintf(blockName, sizeof blockName, "Item:%d", i);
    if ((result = file->seekBlock(blockName)) != 0) return result;
    MoverInventoryItem& item = inventory[i];
    if ((result = file->readIdUChar("MasterID", item.masterId)) != 0) return result;
    item.health = uint8_t(MasterComponentList[item.masterId].health);
    item.broken = 0;
    item.amount = 1;
    item.ammoType = -1;
    item.readyTime = 0.0f;
    item.field14 = 0xff;
    item.data = nullptr;
    if (MasterComponentList[item.masterId].form == COMPONENT_FORM_JUMPJET) ++numJumpJets;
  }
  for (; i < numOther + numWeapons; ++i) {
    std::snprintf(blockName, sizeof blockName, "Item:%d", i);
    if ((result = file->seekBlock(blockName)) != 0) return result;
    MoverInventoryItem& item = inventory[i];
    if ((result = file->readIdUChar("MasterID", item.masterId)) != 0) return result;
    if ((result = file->readIdUChar("FacesForward", item.facesForward)) != 0) return result;
    item.health = uint8_t(MasterComponentList[item.masterId].health);
    item.broken = 0;
    item.amount = 1;
    item.ammoType = -1;
    item.readyTime = 0.0f;
    item.field14 = 0xff;
    const MasterComponent& part = MasterComponentList[item.masterId];
    item.effectiveness = int16_t(crt_ftol(double(part.weapon.damage) * 10.0 / double(part.weapon.recycleTime)));
    item.effectiveness = int16_t(crt_ftol(double(part.weapon.range[3]) * double(item.effectiveness) *
                                          double(float(1.0 / 24.0))));
    void* ratings = objectCache->malloc(uint32_t(NumRangeRatings * 8));
    item.data = ratings;
    if (ratings == nullptr) Fatal(0, " No RAM for Weapon Range Ratings ");
    else std::memset(ratings, 0, size_t(NumRangeRatings) * 8);  // FIX (A): none, nothing cleared (0x677a7c)
    // FIX (A): an effect number outside weaponFXTable loads nothing (0x677aa3).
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
    item.ammoType = -1;
    item.startAmount = item.amount;
    item.health = uint8_t(MasterComponentList[item.masterId].health);
    item.broken = 0;
    item.readyTime = 0.0f;
    item.field14 = 0xff;
    item.data = nullptr;
  }
  auto isAntiMissile = [](int32_t id) {
    return id == MasterClanAntiMissileSystemID || id == MasterInnerSphereAntiMissileSystemID;
  };
  // 0x677d4d: one buffer for every location's arrays, as the original's stack slot (FIX (A): it starts at 0).
  uint8_t pair[2] = {};
  for (int32_t location = 0; location < 8; ++location) {
    if ((result = file->seekBlock(kLocations[location])) != 0) return result;
    uint8_t caseValue = 0;
    if ((result = file->readIdUChar("CASE", caseValue)) != 0) return result;
    // FIX (A): no body (init had no memory): the location read into none (0x677c70).
    MoverBodyLocation none{};
    MoverBodyLocation& spot = body != nullptr ? body[location] : none;
    caseOf(spot) = caseValue;
    uint8_t structure = 0;
    if ((result = file->readIdUChar("CurInternalStructure", structure)) != 0) return result;
    spot.curStructure = float(structure);
    if ((result = file->readIdUChar("HotSpotNumber", spot.field10)) != 0) return result;
    const double fraction = double(spot.curStructure) / double(spot.maxStructure);
    if (x87Equal(fraction, 0.0)) spot.state = 2;  // 0x677cb5
    else if (x87BelowOrEqual(fraction, 0.5)) spot.state = 1;  // 0x677cca
    else spot.state = 0;
    const int32_t spaces = NumLocationCriticalSpaces[location];
    spot.data = objectCache->malloc(uint32_t(spaces * 8));
    spacesUsed(spot) = 0;
    if (spot.data == nullptr) return -3;
    for (int32_t j = 0; j < spaces; ++j) {
      std::snprintf(blockName, sizeof blockName, "Component:%d", j);
      if ((result = file->readIdUCharArray(blockName, pair, 2)) != 0) return result;
      MechCriticalSpace& space = static_cast<MechCriticalSpace*>(spot.data)[j];
      space.item = pair[0];
      space.field04 = pair[1];
      if (pair[0] == 0xff) continue;
      if (pair[0] >= count) continue;  // FIX (A): an item past the inventory, none marked (0x677da9 writes past it)
      MoverInventoryItem& item = inventory[pair[0]];
      item.field14 = uint8_t(location);
      spacesUsed(spot) += MasterComponentList[item.masterId].size;
      const int32_t id = item.masterId;
      switch (MasterComponentList[id].form) {
        case COMPONENT_FORM_COCKPIT:
          field134[0] = pair[0];
          break;
        case COMPONENT_FORM_SENSOR: {
          field134[3] = pair[0];
          SensorSystem* newSensor = sensorSystemManager->newSensor();
          sensor = newSensor;
          if (newSensor == nullptr) break;  // FIX (A): no sensor left, none set (0x677e3e writes through 0)
          newSensor->owner = this;
          newSensor->setRange(MasterComponentList[inventory[field134[3]].masterId].sensor.range);
          break;
        }
        case COMPONENT_FORM_ACTUATOR:
          if (id == MasterArmActuatorID) {
            if (location == 4) armActuator[0] = pair[0];
            else if (location == 5) armActuator[1] = pair[0];
          } else if (id == MasterLegActuatorID) {
            if (location == 6) legActuator[0] = pair[0];
            else if (location == 7) legActuator[1] = pair[0];
          }
          break;
        case COMPONENT_FORM_ENGINE:
          field134[1] = pair[0];
          break;
        case COMPONENT_FORM_HEATSINK:
        case COMPONENT_FORM_WEAPON:
        case COMPONENT_FORM_WEAPON_ENERGY:
        case COMPONENT_FORM_WEAPON_MISSILE:
        case COMPONENT_FORM_AMMO:
          item.field14 = uint8_t(location);
          break;
        case COMPONENT_FORM_WEAPON_BALLISTIC:
          item.field14 = uint8_t(location);
          if (isAntiMissile(id)) {
            if (numAntiMissiles == 0x10) Fatal(0, "Too many Anti-Missile Systems");
            // 0x677ec7: the count read as a signed byte, as Elemental::init's (docs/elementals.md).
            if (uint8_t* at = originalByte(0x151 + int32_t(int8_t(numAntiMissiles)))) *at = pair[0];
            ++numAntiMissiles;
          }
          break;
        case COMPONENT_FORM_LIFESUPPORT:
          field134[2] = pair[0];
          break;
        case COMPONENT_FORM_GYROSCOPE:
          gyro = pair[0];
          break;
        case COMPONENT_FORM_ECM:
          ecmItem = pair[0];
          break;
        case COMPONENT_FORM_PROBE:
          field139 = pair[0];
          break;
        case COMPONENT_FORM_JAMMER:
          jammerItem = pair[0];
          break;
        default:
          break;
      }
    }
  }
  calcAmmoTotals();
  // FIX (A): no ammo totals table, no match (0x678029 reads it unchecked).
  auto findAmmoType = [this](MoverInventoryItem& item, uint32_t ammo) {
    for (int32_t k = 0; ammoTypeTotals != nullptr && k < numAmmoTypes; ++k) {
      if (uint32_t(ammoTypeTotals[k * 3]) == ammo) {
        item.ammoType = int16_t(k);
        break;
      }
    }
  };
  for (int32_t w = numOther; w < numOther + numWeapons; ++w)
    findAmmoType(inventory[w], MasterComponentList[inventory[w].masterId].weapon.ammoMasterId);
  for (int32_t a = numOther + numWeapons; a < numOther + numWeapons + numAmmos; ++a)
    findAmmoType(inventory[a], inventory[a].masterId);
  for (int32_t o = 0; o < numOther; ++o)
    if (isAntiMissile(inventory[o].masterId))
      findAmmoType(inventory[o], MasterComponentList[inventory[o].masterId].weapon.ammoMasterId);
  calcLongestRangeWeapon();
  calcLegStatus();
  calcTorsoStatus();
  maxCV = calcCV(1);
  curCV = calcCV(0);
  maxTargetDamage = calcMaxTargetDamage();
  // FIX (A): no type, no explosion loaded (0x6781a0 reads through 0).
  if (objectType != nullptr && objectType->explosionObject > 0) objectTypeManager->load(objectType->explosionObject, 1);
  mechClass = uint8_t(getMechClass());
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00678230 ?write@BattleMech@@UAEJPAVFile@@@Z (BattleMech::write)
int32_t BattleMech::write(File* file) {
  BigGameObject::write(file);
  file->writeString(ifaceName != nullptr ? ifaceName : "");  // FIX (A): no profile, no name (0x67824d reads 0)
  file->writeString(name);
  file->writeByte(*nameAt(this, 0xdc));
  int32_t word;
  std::memcpy(&word, nameAt(this, 0xe0), 4);
  file->writeLong(word);
  float value;
  std::memcpy(&value, nameAt(this, 0xe4), 4);
  file->writeFloat(value);
  std::memcpy(&value, nameAt(this, 0xe8), 4);
  file->writeFloat(value);
  static const uint8_t kNoSpaces[12 * 8] = {};
  for (int32_t i = 0; body != nullptr && i < 8; ++i) {  // FIX (A): no body, none written (0x6782a5)
    MoverBodyLocation& spot = body[i];
    file->writeLong(caseOf(spot));
    // FIX (A): no critical spaces (no profile read): zeros in their place (0x6782be writes from 0).
    const int32_t length = NumLocationCriticalSpaces[i] * 8;
    if (spot.data != nullptr) file->write(static_cast<const uint8_t*>(spot.data), length);
    else for (int32_t done = 0; done < length; done += int32_t(sizeof kNoSpaces))
      file->write(kNoSpaces, std::min(length - done, int32_t(sizeof kNoSpaces)));
    file->writeFloat(spot.curStructure);
    file->writeByte(spot.maxStructure);
    file->writeByte(spot.field10);
  }
  file->writeByte(field104[0]);
  std::memcpy(&value, field104 + 4, 4);
  file->writeFloat(value);
  if (armor != nullptr) file->write(static_cast<const uint8_t*>(armor), 0x58);  // FIX (A): no armor block (0x67831e)
  else file->write(kNoSpaces, 0x58);
  file->writeLong(numOther);
  file->writeLong(numWeapons);
  file->writeLong(numAmmos);
  // Each group from the first item (0x678363, 0x6783c5, 0x67842b; docs/discoveries.md).
  for (int32_t group : {int32_t(numOther), int32_t(numWeapons), int32_t(numAmmos)}) {
    for (int32_t k = 0; k < group; ++k) {
      const MoverInventoryItem& item = inventory[k];
      file->writeByte(item.masterId);
      file->writeByte(item.health);
      file->writeByte(item.broken == 1 ? 1 : 0);
      file->writeByte(item.facesForward);
      file->writeShort(item.amount);
      file->writeByte(item.field14);
    }
  }
  file->writeByte(field134[0]);
  file->writeByte(field134[1]);
  file->writeByte(field134[2]);
  file->writeByte(field134[3]);
  file->writeByte(ecmItem);
  file->writeByte(field139);
  file->writeByte(jammerItem);
  file->writeByte(field150[0]);
  file->write(field150 + 1, 0x10);
  file->writeFloat(maxMoveSpeed);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00678530 ?calcCV@BattleMech@@UAEJH@Z (BattleMech::calcCV)
int32_t BattleMech::calcCV(int maximum) {
  double value = double(chassisBR);
  const int32_t count = numOther + numWeapons + numAmmos;
  for (int32_t i = 0; i < count; ++i)
    if (maximum != 0 || inventory[i].broken == 0) value += double(MasterComponentList[inventory[i].masterId].CV);
  return crt_ftol(value);
}

// MCX.EXE 2.99.7.2601 @ 0x00678830 ?destroy@BattleMech@@UAEXXZ (BattleMech::destroy)
void BattleMech::destroy() {
  systemHeap->free(ifaceString);
  ifaceString = nullptr;
  if (statusWindow != nullptr) {
    closeStatusWindow();  // 0x67885d, slot +0xf4
    statusWindow = nullptr;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006768e0 ?getWeaponHeat@BattleMech@@UAEMJ@Z (BattleMech::getWeaponHeat)
float BattleMech::getWeaponHeat(int32_t item) { return MasterComponentList[inventory[item].masterId].weapon.heat; }

// MCX.EXE 2.99.7.2601 @ 0x00682ac0 ?calcMaxTargetDamage@BattleMech@@UAEMXZ (BattleMech::calcMaxTargetDamage)
float BattleMech::calcMaxTargetDamage() {
  double total = 0.0;
  for (int32_t i = numOther; i < numOther + numWeapons; ++i) {
    const MasterComponent& part = MasterComponentList[inventory[i].masterId];
    int32_t clusters = 1, size = 1;
    if (part.form == COMPONENT_FORM_WEAPON_MISSILE) {
      const int32_t missiles = part.weapon.numMissiles / 2;
      if (part.weapon.missileType == 1 || part.weapon.missileType == 2) {
        size = part.weapon.missileType == 1 ? ClusterSizeSRM : ClusterSizeLRM;
        if (size == 0) {
          clusters = 0;  // FIX (A): a cluster size of 0 counts no damage (0x682b4c divides by it)
        } else {
          clusters = missiles / size;
          if (missiles % size != 0) ++clusters;
        }
      }
    }
    const double damage =
        double(int32_t(uint32_t(size) * uint32_t(clusters))) * double(part.weapon.damage) * double(10.0f) /
        double(part.weapon.recycleTime) * double(100.0f);
    if (!x87BelowOrEqual(damage, 0.0)) total += damage;  // 0x682b8d
  }
  maxTargetDamage = float(total);
  return float(total);
}

// MCX.EXE 2.99.7.2601 @ 0x00682bd0 ?calcExpectedTargetDamage@BattleMech@@UAEMPAVGameObject@@@Z (BattleMech::calcExpectedTargetDamage)
float BattleMech::calcExpectedTargetDamage(GameObject* target) {
  float total = 0.0f;
  if (getPilot() == nullptr) return 0.0f;
  float time;
  if (target == nullptr) {
    target = getPilot()->getLastTarget();
    if (target == nullptr) return 0.0f;
    time = getPilot()->targetSetTime;  // +0x1e2c
  } else {
    time = getPilot()->getLastTarget() == target ? getPilot()->targetSetTime : 0.0f;
  }
  const float distance = distanceFrom(target->getPosition());
  if (x87Below(getFireRange(-2), distance)) return 0.0f;  // 0x682c97
  for (int32_t i = numOther; i < numOther + numWeapons; ++i) {
    if (isWeaponWorking(i) == 0) continue;
    const MasterComponent& part = MasterComponentList[inventory[i].masterId];
    int32_t clusters = 1, size = 1;
    if (part.form == COMPONENT_FORM_WEAPON_MISSILE) {
      const int32_t missiles = part.weapon.numMissiles / 2;
      if (part.weapon.missileType == 1 || part.weapon.missileType == 2) {
        size = part.weapon.missileType == 1 ? ClusterSizeSRM : ClusterSizeLRM;
        if (size == 0) {
          clusters = 0;  // FIX (A): a cluster size of 0 counts no damage (0x682d36 divides by it)
        } else {
          clusters = missiles / size;
          if (missiles % size != 0) ++clusters;
        }
      }
    }
    const float damage = float(double(int32_t(uint32_t(size) * uint32_t(clusters))) * double(part.weapon.damage) *
                               double(10.0f) / double(part.weapon.recycleTime));
    int32_t aim = -1;
    if (pilot != nullptr && pilot->curTacOrder.isCombatOrder() != 0) aim = pilot->curTacOrder.field104;  // +0xa50
    int32_t rangeClass;
    const double expected = double(calcAttackChance(target, aim, time, i, 0.0f, &rangeClass, nullptr)) * double(damage);
    if (expected > 0.0) total = float(double(total) + expected);  // 0x682dc3
  }
  maxTargetDamage = total;
  return total;
}

// MCX.EXE 2.99.7.2601 @ 0x00683000 ?damageLoadedComponents@BattleMech@@QAEXXZ (BattleMech::damageLoadedComponents)
void BattleMech::damageLoadedComponents() {
  for (int32_t location = 0; location < 8; ++location) {
    const int32_t spaces = NumLocationCriticalSpaces[location];
    // FIX (A): no body or critical spaces (no profile read), nothing hit (0x683028 reads through 0).
    if (body == nullptr || body[location].data == nullptr) continue;
    for (int32_t j = 0; j < spaces; ++j) {
      const MechCriticalSpace& space = static_cast<const MechCriticalSpace*>(body[location].data)[j];
      if (space.field04 != 0) hitInventoryItem(space.item, 1);
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0067ad50 ?getPositionFromHS@BattleMech@@UAE?AVvector_3d@@K@Z (BattleMech::getPositionFromHS)
vector_3d BattleMech::getPositionFromHS(uint32_t hotSpot) {
  auto* type = static_cast<BattleMechType*>(objectType);
  auto* actor = static_cast<MechActor*>(appearance);
  // FIX (A): no type or appearance (init(ObjectType) failed), or a type with no hot spots: where it stands
  // (0x67ad5d, 0x67ad7c read through 0).
  if (type == nullptr || actor == nullptr || type->hotSpots == nullptr || type->numFramesPerHotSpot == nullptr)
    return position;
  if (hotSpot >= type->numWeapons + type->numOthers) hotSpot = 0;
  const uint32_t gesture = actor->getHotSpotIndex(uint32_t(actor->gesture));
  // FIX (A): a gesture past the type's hot spots (0x67ad91 reads the table's zero slack, then through it)
  if (gesture >= type->numHotSpotPackets || type->hotSpots[gesture] == 0) return position;
  const uint32_t table = type->hotSpots[gesture];
  const int32_t frames = int32_t(type->numFramesPerHotSpot[gesture]);
  int32_t step = actor->frames[0];
  if (!(step < frames)) step = frames - 1;
  const int32_t index = int32_t(uint32_t(frames) * hotSpot + uint32_t(step));
  vector_3d point;
  std::memcpy(&point, ObjectTypeManager::objectTypeCache->at(table + uint32_t(index) * 12u), sizeof point);
  const float facing =
      float((double(UnitX.z) * double(frame.i.z) + double(UnitX.y) * double(frame.i.y)) +
            double(UnitX.x) * double(frame.i.x));
  double angle = frame.myAcos(facing) * 57.2957795132;
  if (x87Below(frame.i.y, 0.0)) angle = -angle;  // 0x67ae02
  const float angleF = float(angle);
  double turn = angle;
  if (hotSpot < type->numWeapons) {
    switch (type->weapons[hotSpot]) {
      case 1: turn = double(angleF) + double(torsoRotation); break;
      case 2: turn = (double(leftArmRotation) + double(torsoRotation)) + double(angleF); break;
      case 3: turn = (double(rightArmRotation) + double(torsoRotation)) + double(angleF); break;
      default: break;
    }
  } else if (hotSpot < type->numWeapons + 3) {
    turn = double(angleF) + double(torsoRotation);
  }
  const float rotation = float(-(double(crt_ftol(turn * 0.08888888888888889)) * 11.25));
  double sine;
  float cosine;
  if (x87Equal(rotation, 45.0)) {  // 0x67ae88
    sine = double(0.70710677f), cosine = 0.70710677f;
  } else if (x87Equal(rotation, -45.0)) {  // 0x67aea7
    sine = double(-0.70710677f), cosine = 0.70710677f;
  } else {
    const double radians = double(rotation) * 0.0174532925199;
    sine = std::sin(radians);
    cosine = float(std::cos(double(float(radians))));
  }
  const float x = float(double(cosine) * double(point.x) + sine * double(point.y));
  const double y = double(cosine) * double(point.y) - sine * double(point.x);
  const float scaledX = float(double(x) * 20.0);
  const float scaledZ = float(double(point.z) * 20.0);
  return {float(double(scaledX) + double(position.x)), float(y * 20.0 + double(position.y)),
          float(double(scaledZ) + double(position.z))};
}

// ---- Movement. docs/mechs.md, "Movement".

namespace {

bool networkClient() {
  return inNetworkGame() && !isNetworkServer();
}

// 0x678e9c, 0x67951b: the move chunk's run on a client of a network game, the pilot's otherwise.
int32_t runningFlag(BattleMech* m, MechWarrior* p) {
  if (networkClient()) return m->moveChunk.run;
  return p != nullptr ? p->moveOrders.running : 0;
}

// FIX (A): an index outside the list, none (the original reads past it).
const vector_3d* stepPoint(const MovePath* path, int32_t index) {
  if (path == nullptr || index < 0 || index >= MAX_STEPS_PER_MOVEPATH) return nullptr;
  return &path->stepList[index].destination;
}

const vector_3d* currentPoint(const MovePath* path) {
  if (path == nullptr || path->numStepsWhenNotPaused <= 0 || path->curStep >= path->numStepsWhenNotPaused)
    return nullptr;
  return stepPoint(path, path->curStep);
}

// The byte at +0x7bc.
int8_t& turnSide(BattleMech* m) { return *reinterpret_cast<int8_t*>(&m->field7bc); }

int8_t low8(int32_t value) { return int8_t(value & 0xff); }

MechControlData* ordersOf(BattleMech* m) {
  return m->control != nullptr && m->control->data != nullptr ? static_cast<MechControlData*>(m->control->data)
                                                              : nullptr;
}

MechActor* actorOf(BattleMech* m) { return static_cast<MechActor*>(m->appearance); }

// FIX (A): no type or dynamics, 0 (the original reads through 0).
int32_t dynamicsRate(BattleMech* m, int32_t MechDynamicsType::*rate) {
  auto* type = static_cast<BattleMechType*>(m->objectType);
  if (type == nullptr || type->dynamics == nullptr) return 0;
  return static_cast<MechDynamicsType*>(type->dynamics)->*rate;
}

float frameRate(BattleMech* m, int32_t MechDynamicsType::*rate) {
  return float(double(dynamicsRate(m, rate)) * double(shell.frameLength));
}

// 0x679b51, 0x679cf0
int32_t walkThrottle(BattleMech* m, int32_t throttle) {
  if (m->getBodyState() != 2) return 100;
  const int32_t percent = m->pilot->moveOrders.spritePercent;
  if (throttle < percent - 10) return throttle + 10;
  if (throttle < percent) return percent;
  if (throttle < percent + 10) return percent;
  return throttle - 10;
}

// 0x67a1c1, 0x67a335
int32_t powerDownGesture(BattleMech* m) {
  int32_t gesture = RandomNumber(2) != 0 ? 7 : 8;
  if (m->field8c8 != 0)
    gesture = 7;
  else if (m->field8cc != 0)
    gesture = 8;
  return gesture;
}

}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006794d0 ?getSpeedState@BattleMech@@UAEJXZ (BattleMech::getSpeedState)
int32_t BattleMech::getSpeedState() {
  MechActor* const actor = actorOf(this);
  // FIX (A): no actor, or a gesture past the table (the original reads past it), 0.
  if (actor == nullptr || uint32_t(actor->gesture) >= sizeof mechSpeedStateArray) return 0;
  return mechSpeedStateArray[actor->gesture];
}

// MCX.EXE 2.99.7.2601 @ 0x0067e360 ?getBodyState@BattleMech@@UAEJXZ (BattleMech::getBodyState)
int32_t BattleMech::getBodyState() {
  MechActor* const actor = actorOf(this);
  // FIX (A): no actor, or a gesture past the table (the original reads past it), 0.
  if (actor == nullptr || uint32_t(actor->gesture) >= sizeof MechStateByGesture) return 0;
  return MechStateByGesture[actor->gesture];
}

// MCX.EXE 2.99.7.2601 @ 0x00682770 ?calcMaxSpeed@BattleMech@@UAEMXZ (BattleMech::calcMaxSpeed)
float BattleMech::calcMaxSpeed() {
  MechActor* const actor = actorOf(this);
  if (legStatus > 2) return 0.0f;
  if (actor == nullptr) return 0.0f;  // FIX (A): no actor
  if (legStatus == 0) return actor->getVelocityOfGesture(7);
  if (legStatus < 2) return actor->getVelocityOfGesture(4);
  return actor->getVelocityOfGesture(0xb);
}

// MCX.EXE 2.99.7.2601 @ 0x006827c0 ?calcSlowSpeed@BattleMech@@UAEMXZ (BattleMech::calcSlowSpeed)
float BattleMech::calcSlowSpeed() {
  if (legStatus < 2) return float(double(maxMoveSpeed) * 0.25);
  if (legStatus == 2) return float(double(maxMoveSpeed) * 0.2);
  return 0.0f;
}

// MCX.EXE 2.99.7.2601 @ 0x006827f0 ?calcModerateSpeed@BattleMech@@UAEMXZ (BattleMech::calcModerateSpeed)
float BattleMech::calcModerateSpeed() {
  if (legStatus < 2) return float(double(maxMoveSpeed) * 0.4);
  if (legStatus == 2) return float(double(maxMoveSpeed) * 0.3);
  return 0.0f;
}

// MCX.EXE 2.99.7.2601 @ 0x00682820 ?calcSpriteSpeed@BattleMech@@UAEJMKAAJ0@Z (BattleMech::calcSpriteSpeed)
int32_t BattleMech::calcSpriteSpeed(float speed, uint32_t flags, int32_t& state, int32_t& percent) {
  state = 3;
  percent = 100;
  MechActor* const actor = actorOf(this);
  // FIX (A): no actor, both speeds 0.
  const float walk = actor != nullptr ? actor->getVelocityOfGesture(4) : 0.0f;
  const float run = actor != nullptr ? actor->getVelocityOfGesture(7) : 0.0f;
  if (x87Equal(speed, 0.0)) {
    state = 1;
    return 0;
  }
  if (double(walk) * 0.5 > double(speed)) {
    state = 2;
    percent = 50;
    return 1;
  }
  if (x87BelowOrEqual(speed, walk)) {
    state = 2;
    percent = crt_ftol(double(speed) / double(walk) * 100.0);
    return 0;
  }
  if (x87Below(speed, run)) {
    if ((flags & 1) != 0) {
      state = 2;
      percent = crt_ftol(double(speed) / double(walk) * 100.0);
      return 2;
    }
    state = 3;
    return 2;
  }
  if (x87BelowOrEqual(speed, run)) return 0;
  state = 3;
  return 3;
}

// MCX.EXE 2.99.7.2601 @ 0x00679e60 ?updateTorso@BattleMech@@QAEXM@Z (BattleMech::updateTorso)
void BattleMech::updateTorso(float yawDelta) {
  MechWarrior* const p = pilot;
  GameObject* const target = p != nullptr ? p->getLastTarget() : nullptr;  // FIX (A): no pilot, no target
  double angle;
  if (target != nullptr) {
    angle = double(relFacingTo(target->getPosition(), -1)) + double(torsoRotation) + double(yawDelta);
  } else if (p != nullptr && p->curTacOrder.code == 0x11) {
    angle = double(relFacingTo(p->attackOrders.targetPoint, -1)) + double(torsoRotation) + double(yawDelta);
  } else {
    angle = double(torsoRotation);
  }
  if (x87Below(angle, -180.0))
    angle += 360.0;
  else if (angle > 180.0)
    angle -= 360.0;
  if (!(x87Below(angle, -2.0) || angle > 2.0)) return;
  const double wanted = -angle;
  const float limit = frameRate(this, &MechDynamicsType::maxTorsoYawRate);
  double share = wanted;
  if (x87Below(double(limit), std::fabs(wanted))) share = x87Below(wanted, 0.0) ? -double(limit) : double(limit);
  MechControlData* const orders = ordersOf(this);
  if (orders == nullptr) return;  // FIX (A): no control or orders
  orders->field08 = low8(crt_ftol(share / double(limit) * 64.0));
}

// MCX.EXE 2.99.7.2601 @ 0x00678e70 ?pivotTo@BattleMech@@QAEHXZ (BattleMech::pivotTo)
int32_t BattleMech::pivotTo() {
  MechWarrior* const p = pilot;
  if (p == nullptr) return 0;  // FIX (A): no pilot, nothing to pivot for
  MovePath* const path = p->getMovePath();
  const int32_t goal = p->moveOrders.moveModeGoal;
  const int32_t mode = p->moveOrders.moveMode;
  const int32_t running = runningFlag(this, p);
  int32_t hasTarget = 0;
  float targetFacing = 0.0f;
  GameObject* const target = p->getLastTarget();
  const float maxRate = frameRate(this, &MechDynamicsType::maxMechPivotRate);
  if (target != nullptr) {
    targetFacing = relFacingTo(target->getPosition(), -1);
    hasTarget = 1;
  } else if (p->curTacOrder.code == 0x11) {
    targetFacing = relFacingTo(p->attackOrders.targetPoint, -1);
    hasTarget = 1;
  }
  MechControlData* const orders = ordersOf(this);  // FIX (A): no orders, none written
  MechActor* const actor = actorOf(this);

  auto standStill = [&] {
    if (actor != nullptr) actor->setGestureGoal(1);  // FIX (A): no actor
    if (orders != nullptr) orders->throttle = 100;
  };
  // 0x6790f5, 0x679296, 0x6793c9
  auto pivot = [&](double wanted) {
    float turn = float(wanted);
    double share = wanted;
    if (x87Below(double(maxRate), std::fabs(wanted))) {
      turn = wanted > 0.0 ? maxRate : -maxRate;
      share = double(turn);
    }
    if (orders != nullptr) {
      orders->field0a = low8(crt_ftol(share / double(maxRate) * 64.0));
      orders->field24 = 1;
    }
    updateTorso(turn);
    return 1;
  };
  auto side = [&]() {
    if (turnSide(this) == -1) turnSide(this) = x87Below(targetFacing, 0.0) ? 0 : 1;
    return turnSide(this);
  };

  if (mode == 3) {
    if (goal != 3 && goal != 1) {
      p->moveOrders.moveMode = 1;
    } else if (const vector_3d* point = currentPoint(path); point == nullptr) {
      p->moveOrders.moveModeGoal = 1;
    } else {
      const vector_3d at = *point;
      standStill();
      const float facing = relFacingTo(at, -1);
      if (!(x87Below(facing, -15.0) || facing > 15.0)) {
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
        return pivot(double(turn));
      }
    }
  } else if (mode == 4) {
    if (goal != 4 && goal != 2) {
      p->moveOrders.moveMode = 1;
    } else if (const vector_3d* point = currentPoint(path); point == nullptr) {
      p->moveOrders.moveModeGoal = 1;
    } else {
      const vector_3d at = *point;
      standStill();
      const float facing = relFacingTo(at, -1);
      if (facing > -165.0 && x87Below(facing, 165.0)) {
        double wanted;
        if (hasTarget != 0 && running == 0)
          wanted = (side() != 0 ? -180.0 : 180.0) - double(facing);
        else
          wanted = (x87Below(facing, 0.0) ? -180.0 : 180.0) - double(facing);
        return pivot(wanted);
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
      standStill();
      const double arc = double(getFireArc());
      if (-arc > double(targetFacing) || double(targetFacing) > arc) return pivot(-double(targetFacing));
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

// MCX.EXE 2.99.7.2601 @ 0x006794f0 ?updateMoveStateGoal@BattleMech@@QAEXXZ (BattleMech::updateMoveStateGoal)
void BattleMech::updateMoveStateGoal() {
  MechWarrior* const p = pilot;
  if (p == nullptr) return;  // FIX (A): no pilot
  MovePath* const path = p->getMovePath();
  const int32_t goal = p->moveOrders.moveModeGoal;
  if (path == nullptr || path->numSteps <= 0) {  // FIX (A): no path
    if (goal != 5 && goal != 3 && goal != 4) p->moveOrders.moveModeGoal = 1;
    return;
  }
  if (runningFlag(this, p) != 0 || legStatus == 2) {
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
  const double maxYaw = double(dynamicsRate(this, &MechDynamicsType::maxTorsoYaw));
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

// MCX.EXE 2.99.7.2601 @ 0x006796f0 ?updateMovePath@BattleMech@@QAEHAAD0AAMAAJ222@Z (BattleMech::updateMovePath)
int32_t BattleMech::updateMovePath(int8_t& steer, int8_t& throttle, float& turn, int32_t& gesture, int32_t& newMode,
                                   int32_t&, int32_t&) {
  MechWarrior* const p = pilot;
  if (p == nullptr) return 0;  // FIX (A): no pilot, no path
  MechControlData* const orders = ordersOf(this);
  MovePath* const path = p->getMovePath();
  const int32_t running = legStatus == 0 && p->moveOrders.running != 0 ? 1 : 0;
  throttle = orders != nullptr ? orders->throttle : int8_t(0);  // FIX (A): no orders
  turn = 0.0f;
  updateHustleTime();
  const bool hustling = x87Below(double(events.scenarioTime), double(lastHustleTime) + 2.0);
  Mover* const escorted = p->getPoint();
  const bool groupMove = p->curTacOrder.isGroupOrder() != 0 && p->curTacOrder.isMoveOrder() != 0;

  MechWarrior* other = nullptr;
  if (running == 0 && !hustling && escorted != nullptr && escorted->isDisabled() == 0 && escorted != this && groupMove) {
    other = escorted->getPilot();  // FIX (A): no pilot to compare with, no waiting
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
        p->moveOrders.waitUntil = 999999.0f;
      }
    } else {
      p->moveOrders.waitUntil = -1.0f;
      if (!(p->moveOrders.yieldUntil > -1.0)) p->resumePath();
    }
  } else {
    p->moveOrders.waitUntil = -1.0f;
  }

  int32_t done = 0;
  if (legStatus != 0 && legStatus != 1 && legStatus != 2) {
    gesture = 1;
    return done;
  }
  if (path == nullptr || path->numSteps <= 0) {  // FIX (A): no path
    gesture = 1;
    return done;
  }
  auto finish = [&]() {  // 0x679918
    done = 1;
    MovePath* const first = p->moveOrders.movePath[0];
    if (p->moveOrders.routeKind == 2 && first->globalStep < int32_t(p->moveOrders.numRouteSteps) - 1) done = 0;
    first->clear();
    return done;
  };
  if (path->curStep == path->numSteps) return finish();
  const vector_3d* step = stepPoint(path, path->curStep);
  if (step == nullptr) {  // FIX (A): a step past the list, none left
    gesture = 1;
    return done;
  }
  vector_3d point = *step;
  lastValidPosition = point;
  const float distance = distanceFrom(point);
  distanceFrom(path->goal);  // 0x6799af: its answer is dropped
  const float margin = MoveMarginOfError[path->curStep == path->numSteps - 1 ? 1 : 0];
  if (x87Below(double(distance), double(margin))) {
    p->moveOrders.rerouteTime = events.scenarioTime;
    path->curStep++;
    if (path->curStep >= path->numSteps) return finish();
    step = stepPoint(path, path->curStep);
    if (step == nullptr) {  // FIX (A)
      gesture = 1;
      return done;
    }
    if (path->stepList[path->curStep].direction > 7) {
      gesture = 6;
      return 0;
    }
    point = *step;
  } else if (path->stepList[path->curStep].direction > 7) {
    gesture = 6;
    return 0;
  }
  const float facing = relFacingTo(point, 6);
  const int32_t mode = p->moveOrders.moveMode;
  const int32_t goal = p->moveOrders.moveModeGoal;
  auto pause = [&](int32_t next) {
    p->pausePath();
    newMode = next;
    return done;
  };
  // FIX (A): no orders, the throttle given.
  auto orderedThrottle = [&]() { return orders != nullptr ? int32_t(orders->throttle) : int32_t(throttle); };
  if (mode == 1) {
    if (goal == 1) {
      if (legStatus == 2) {
        gesture = 5;
        throttle = 100;
      } else if (running != 0) {
        throttle = 100;
        gesture = 3;
      } else {
        gesture = 2;
      }
      if (!(x87Below(facing, -5.0) || facing > 5.0)) return done;
      const double wanted = -double(facing);
      turn = float(wanted);
      const float limit = frameRate(this, &MechDynamicsType::maxMechYawRate);
      if (x87Below(double(limit), std::fabs(wanted)))
        turn = x87BelowOrEqual(wanted, 0.0) ? -limit : limit;
      else if (gesture == 2)
        throttle = low8(walkThrottle(this, orderedThrottle()));
      steer = low8(crt_ftol(std::floor(double(turn) / double(limit) * 64.0)));
      return done;
    }
    if (goal == 2) return pause(4);
    if (goal == 3) return pause(3);
    if (goal == 4) return pause(4);
    return pause(1);
  }
  if (mode == 2) {
    if (goal == 1) return pause(3);
    if (goal == 2) {
      gesture = 4;
      const double wanted = x87Below(facing, 0.0) ? double(facing) + 180.0 : double(facing) - 180.0;
      turn = float(-wanted);
      const float limit = frameRate(this, &MechDynamicsType::maxMechYawRate);
      int32_t next;
      if (x87Below(double(limit), std::fabs(double(turn)))) {
        turn = x87BelowOrEqual(double(turn), 0.0) ? -limit : limit;
        next = orderedThrottle() - 10;
      } else {
        next = walkThrottle(this, orderedThrottle());
      }
      throttle = low8(next);
      steer = low8(crt_ftol(double(turn) / double(limit) * 64.0));
      return done;
    }
    if (goal == 3) return pause(3);
    if (goal == 4) return pause(4);
    return pause(1);
  }
  if (goal == 1 || goal == 3) return pause(3);
  if (goal == 2 || goal == 4) return pause(4);
  return done;
}

// MCX.EXE 2.99.7.2601 @ 0x00679e10 ?setNextMovePath@BattleMech@@QAEXAADAAJ@Z (BattleMech::setNextMovePath)
void BattleMech::setNextMovePath(int8_t&, int32_t& gesture) {
  MechWarrior* const p = pilot;
  if (p == nullptr) return;  // FIX (A): no pilot
  if (p->fieldd74 != 0 && p->curTacOrder.isMoveOrder() != 0) {
    if (MovePath* path = p->moveOrders.movePath[0]) path->clear();
    return;
  }
  p->clearMoveOrders();
  gesture = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00679f90 ?setControlSettings@BattleMech@@QAEXAAD0AAMAAJ22@Z (BattleMech::setControlSettings)
void BattleMech::setControlSettings(int8_t& steer, int8_t& throttle, float&, int32_t& gesture, int32_t& low,
                                    int32_t& high) {
  MechActor* const actor = actorOf(this);
  MechWarrior* const p = pilot;
  if (jumping != 0 && actor != nullptr && actor->jumping == 0) {  // FIX (A): no actor
    jumping = 0;
    if (p != nullptr) p->resumePath();  // FIX (A): no pilot
  }
  if (gesture == 6) {
    if (p != nullptr) {  // FIX (A): no pilot, the goal as it was
      MovePath* const path = p->getMovePath();
      p->pausePath();
      if (const vector_3d* point = stepPoint(path, path != nullptr ? path->curStep : -1)) jumpGoal = *point;
    }
    if (actor != nullptr) actor->setJumpParameters(jumpGoal, 0);  // FIX (A): no actor
  }
  if (networkClient()) {
    if (statusChunk.field24 != 0 && jumping == 0) {
      mapCellToWorldPos(statusChunk.field1a, statusChunk.field1c, jumpGoal);
      if (distanceFrom(jumpGoal) > 8.0) {
        gesture = 6;
        if (actor != nullptr) actor->setJumpParameters(jumpGoal, 0);  // FIX (A): no actor
      }
    }
  } else if (p != nullptr && p->curTacOrder.isJumpOrder() != 0 && jumping == 0) {  // FIX (A): no pilot
    jumpGoal = p->curTacOrder.wayPoints[0];
    gesture = 6;
    if (actor != nullptr) actor->setJumpParameters(jumpGoal, 0);  // FIX (A): no actor
  }
  MechControlData* const orders = ordersOf(this);  // FIX (A): no orders, none written
  const int32_t asked = gesture;
  if (asked != -1 && actor != nullptr && actor->inTransition == 0) {  // FIX (A): no actor
    if (actor->setGestureGoal(asked) == 0) {
      if (asked == 6) jumping = 1;
      if (asked != 2 && orders != nullptr) orders->throttle = 100;
    } else if (actor->inTransition == 0 && actor->state == 2 && throttle != -1) {
      if (int32_t(throttle) < low)
        throttle = low8(low);
      else if (int32_t(throttle) > high)
        throttle = low8(high);
      if (orders != nullptr) orders->throttle = throttle;
    }
  }
  if (steer != 0 && orders != nullptr) orders->field0a = steer;
}

// MCX.EXE 2.99.7.2601 @ 0x0067a190 ?updateMovement@BattleMech@@UAEXXZ (BattleMech::updateMovement)
void BattleMech::updateMovement() {
  MechControlData* const orders = ordersOf(this);  // FIX (A): no orders, none written
  MechActor* const actor = actorOf(this);
  int32_t low = 0x23;
  int32_t high = 100;
  auto fullThrottle = [&] {
    if (orders != nullptr) orders->throttle = low8(high);
  };
  // FIX (A): no actor, as if it answered 0.
  auto ask = [&](int32_t g) { return actor != nullptr ? actor->setGestureGoal(g) : 0; };
  auto sound = [&](uint32_t bite) {
    if (soundSystem != nullptr) soundSystem->playDigitalSample(bite, 1, this, 0, 0);  // FIX (A): no sound system
  };
  if (disableThisFrame != 0) {
    if (ask(powerDownGesture(this)) == 0) {
      disableThisFrame = 0;
      shutDownThisFrame = 0;
      startUpThisFrame = 0;
      field8cc = 0;
      field8c8 = 0;
    }
    fullThrottle();
    return;
  }
  if (shutDownThisFrame != 0) {
    const uint32_t r = uint32_t(ask(0));
    sound(0x3c);
    if (r == 0 || r == 0xeade0001u) {
      shutDownThisFrame = 0;
      startUpThisFrame = 0;
      if (r == 0xeade0001u) status = 5;
    }
    fullThrottle();
    return;
  }
  if (startUpThisFrame != 0) {
    const uint32_t r = uint32_t(ask(1));
    sound(0x3d);
    if (r == 0 || r == 0xeade0001u) {
      startUpThisFrame = 0;
      shutDownThisFrame = 0;
      if (r == 0xeade0001u) status = 0;
    }
    fullThrottle();
    return;
  }
  if (status == 4 || status == 5 || status == 1) return;
  if (isCaptured() != 0) return;
  if (double(field170) > -1.0) return;
  if (field1a8 != 0) {
    const uint32_t r = uint32_t(ask(powerDownGesture(this)));
    if (r == 0 || r == 0xeade0001u) field1a8 = 0;
    fullThrottle();
    return;
  }
  if (updateJump() != 0) return;
  if (pivotTo() != 0) return;
  int8_t steer = 0;
  int8_t throttle = -1;
  float turn = 0.0f;
  int32_t gesture = -1;
  int32_t newMode = -1;
  updateMoveStateGoal();
  if (updateMovePath(steer, throttle, turn, gesture, newMode, low, high) != 0) setNextMovePath(throttle, gesture);
  if (newMode != -1) pilot->moveOrders.moveMode = newMode;
  setControlSettings(steer, throttle, turn, gesture, low, high);
  updateTorso(turn);
}

// ---- Network games. docs/mechs.md, "Network games".

// MCX.EXE 2.99.7.2601 @ 0x0067a440 ?netUpdateMovePath@BattleMech@@QAEHAAD0AAMAAJ222@Z (BattleMech::netUpdateMovePath)
int32_t BattleMech::netUpdateMovePath(int8_t& steer, int8_t& throttle, float& turn, int32_t& gesture,
                                      int32_t& newMode, int32_t&, int32_t&) {
  MechWarrior* const p = pilot;
  if (p == nullptr) return 0;  // FIX (A): no pilot, no path
  MechControlData* const orders = ordersOf(this);
  MovePath* const path = p->getMovePath();
  const int8_t leg = legStatus;
  const int32_t running = leg == 0 && moveChunk.run != 0 ? 1 : 0;
  // FIX (A): no orders, a throttle of 0.
  const int8_t ordered = orders != nullptr ? orders->throttle : int8_t(0);
  throttle = ordered;
  turn = 0.0f;
  if ((leg != 0 && leg != 1 && leg != 2) || path == nullptr || path->numSteps < 1) {  // FIX (A): no path
    gesture = 1;
    return 0;
  }
  if (path->curStep == path->numSteps) return 1;
  const vector_3d* step = stepPoint(path, path->curStep);
  if (step == nullptr) {  // FIX (A): a step past the list, none left
    gesture = 1;
    return 0;
  }
  vector_3d point = *step;
  lastValidPosition = point;
  const float distance = distanceFrom(point);
  distanceFrom(path->goal);  // 0x67a525: its answer is dropped
  const float margin = MoveMarginOfError[path->curStep == path->numSteps - 1 ? 1 : 0];
  if (x87Below(double(distance), double(margin))) {
    p->moveOrders.rerouteTime = events.scenarioTime;
    path->curStep++;
    if (path->curStep >= path->numSteps) return 1;
    step = stepPoint(path, path->curStep);
    if (step == nullptr) {  // FIX (A)
      gesture = 1;
      return 0;
    }
    if (path->stepList[path->curStep].direction > 7) {
      gesture = 6;
      return 0;
    }
    point = *step;
  } else if (path->stepList[path->curStep].direction > 7) {
    gesture = 6;
    return 0;
  }
  const float facing = relFacingTo(point, 6);
  const int32_t mode = p->moveOrders.moveMode;
  const int32_t goal = p->moveOrders.moveModeGoal;
  auto pause = [&](int32_t next) {
    p->pausePath();
    newMode = next;
    return 0;
  };
  const float limit = float(dynamicsRate(this, &MechDynamicsType::maxMechYawRate));
  auto steerTo = [&]() { steer = low8(crt_ftol(double(turn) / double(limit) * 64.0)); };
  if (mode == 1) {
    if (goal == 1) {
      if (leg == 2) {
        gesture = 5;
        throttle = 100;
      } else if (running != 0) {
        throttle = 100;
        gesture = 3;
      } else {
        gesture = 2;
      }
      if (!(x87Below(double(facing), -5.0) || double(facing) > 5.0)) return 0;
      const double wanted = -(double(facing) / double(shell.frameLength));
      turn = float(wanted);
      if (wanted > double(limit)) {
        turn = limit;
      } else if (x87Below(double(float(wanted)), -double(limit))) {
        turn = -limit;
      } else if (gesture == 2) {
        throttle = low8(walkThrottle(this, ordered));
      }
      steerTo();
      return 0;
    }
    if (goal == 2) return pause(4);
    if (goal == 3) return pause(3);
    if (goal == 4) return pause(4);
    return pause(1);
  }
  if (mode == 2) {
    if (goal == 1) return pause(3);
    if (goal == 2) {
      gesture = 4;
      const double back = x87Below(double(facing), 0.0) ? double(facing) + 180.0 : double(facing) - 180.0;
      turn = float(-(back / double(shell.frameLength)));
      if (double(turn) > double(limit)) {
        turn = limit;
        throttle = low8(int32_t(ordered) - 10);
      } else if (-double(limit) > double(turn)) {
        turn = -limit;
        throttle = low8(int32_t(ordered) - 10);
      } else {
        throttle = low8(walkThrottle(this, ordered));
      }
      steerTo();
      return 0;
    }
    if (goal == 3) return pause(3);
    if (goal == 4) return pause(4);
    return pause(1);
  }
  if (goal == 1 || goal == 3) return pause(3);
  if (goal == 2 || goal == 4) return pause(4);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0067a990 ?netUpdateMovement@BattleMech@@UAEXXZ (BattleMech::netUpdateMovement)
void BattleMech::netUpdateMovement() {
  MechControlData* const orders = ordersOf(this);  // FIX (A): no orders, none written
  MechActor* const actor = actorOf(this);
  MechWarrior* const p = pilot;
  int32_t low = 0x23;
  int32_t high = 100;
  auto fullThrottle = [&] {
    if (orders != nullptr) orders->throttle = low8(high);
  };
  // FIX (A): no actor, as if it answered 0.
  auto ask = [&](int32_t g) { return actor != nullptr ? actor->setGestureGoal(g) : 0; };
  auto sound = [&](uint32_t bite) {
    if (soundSystem != nullptr) soundSystem->playDigitalSample(bite, 1, this, 0, 0);  // FIX (A): no sound system
  };
  auto clear = [&] {
    if (p != nullptr) p->clearMoveOrders();  // FIX (A): no pilot
  };
  const int32_t body = getBodyState();
  MovePath* const path = p != nullptr ? p->getMovePath() : nullptr;  // FIX (A): no pilot, no path
  const vector_3d* const step = stepPoint(path, path != nullptr ? path->curStep : -1);
  if (step != nullptr) {  // FIX (A): no path or step, no stop at its end
    const float distance = distanceFrom(*step);
    if (path->numStepsWhenNotPaused > 0 && body == 0) startUpThisFrame = 1;
    if (path->curStep >= path->numSteps - 1 && x87Below(double(distance), double(MoveMarginOfError[1]))) {
      startUpThisFrame = 0;
      int32_t wanted = -1;
      switch (statusChunk.field04) {
        case 1:
          if (body != 1) {
            if (body == 0) sound(0x3d);
            wanted = 1;
          }
          break;
        case 2:
          if (body != 0) {
            sound(0x3c);
            wanted = 0;
          }
          break;
        case 3:
          if (body != 8) wanted = 8;
          break;
        case 4:
          if (body != 7) wanted = 7;
          break;
        default: break;
      }
      if (wanted != -1) {
        clear();
        ask(wanted);
        fullThrottle();
        return;
      }
    }
  }
  if (disableThisFrame != 0) {
    if (ask(powerDownGesture(this)) == 0) {
      disableThisFrame = 0;
      shutDownThisFrame = 0;
      startUpThisFrame = 0;
      field8cc = 0;
      field8c8 = 0;
    }
    fullThrottle();
    return;
  }
  if (shutDownThisFrame != 0) {
    const uint32_t r = uint32_t(ask(0));
    if (r == 0 || r == 0xeade0001u) {
      shutDownThisFrame = 0;
      startUpThisFrame = 0;
      if (r == 0xeade0001u) status = 5;
    }
    fullThrottle();
    return;
  }
  if (startUpThisFrame != 0) {
    const uint32_t r = uint32_t(ask(1));
    if (r == 0 || r == 0xeade0001u) {
      startUpThisFrame = 0;
      shutDownThisFrame = 0;
      if (r == 0xeade0001u) status = 0;
    }
    fullThrottle();
    return;
  }
  if (status == 4 || status == 5 || status == 1) return;
  if (isCaptured() != 0) return;
  if (double(field170) > -1.0) return;
  if (updateJump() != 0) return;
  if (pivotTo() != 0) return;
  int8_t steer = 0;
  int8_t throttle = -1;
  float turn = 0.0f;
  int32_t gesture = -1;
  int32_t newMode = -1;
  updateMoveStateGoal();
  netUpdateMovePath(steer, throttle, turn, gesture, newMode, low, high);
  if (newMode != -1 && p != nullptr) p->moveOrders.moveMode = newMode;  // FIX (A): no pilot
  setControlSettings(steer, throttle, turn, gesture, low, high);
  updateTorso(turn);
}

// MCX.EXE 2.99.7.2601 @ 0x0067f0d0 ?updateCriticalHitChunks@BattleMech@@UAEJJ@Z (BattleMech::updateCriticalHitChunks)
int32_t BattleMech::updateCriticalHitChunks(int32_t which) {
  for (int32_t i = 0; i < numCriticalHitChunks[which]; i++) {
    // FIX (A): a count past the chunks' bytes reads no further.
    const int32_t at = which * 0x80 + i;
    if (at < 0 || at >= int32_t(sizeof criticalHitChunks)) break;
    const uint8_t chunk = (&criticalHitChunks[0][0])[at];
    handleCriticalHit(chunk >> 4, chunk & 0xf);
  }
  numCriticalHitChunks[which] = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0067f150 ?buildStatusChunk@BattleMech@@UAEJXZ (BattleMech::buildStatusChunk)
int32_t BattleMech::buildStatusChunk() {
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
  const uint32_t body = uint32_t(getBodyState());
  const MechActor* const actor = actorOf(this);
  // 0x67f3d0: body states 0..8 as the chunk sends them; a gesture of 1 counts as state 0.
  static constexpr int32_t kSent[9] = {2, 1, 0, 0, 0, 0, 0, 4, 3};
  const uint32_t state = actor != nullptr && actor->gesture == 1 ? 0 : body;  // FIX (A): no actor, the body state
  chunk->field04 = state <= 8 ? kSent[state] : 0;
  if (MechWarrior* const p = pilot) {
    if (jumping != 0) {
      chunk->field24 = 1;
      int32_t row = 0, col = 0;
      worldCoordToMapCell(jumpGoal, row, col);
      chunk->field1a = int16_t(row);
      chunk->field1c = int16_t(col);
    } else if (GameObject* target = p->getLastTarget()) {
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
        default: Fatal(uint32_t(objectClass), " BattleMech.buildStatusChunk: bad target type ", nullptr);
      }
    }
  }
  statusChunk.field20 = field790;
  statusChunk.pack(this);
  StatusChunk copy;
  copy.field28 = statusChunk.field28;
  copy.unpack(this);
  if (statusChunk.equalTo(&copy) == 0) Fatal(0, " BAD status chunk in mech: save stchunk.dbg file! ", nullptr);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0067f430 ?handleStatusChunk@BattleMech@@UAEJJK@Z (BattleMech::handleStatusChunk)
int32_t BattleMech::handleStatusChunk(int32_t, uint32_t word) {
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
      const Mover* roster = static_cast<Mover*>(networkRosterMover(chunk->field0c));  // 0x67f4ba: MPlayer's roster
      part = roster != nullptr ? roster->partId : 0;  // FIX (A): an index outside the table, or an empty slot, names no part
    } else if (int8_t(chunk->field08) > 1 && int8_t(chunk->field08) < 4) {
      part = chunk->field0c;
    }
  }
  MechWarrior* const p = pilot;
  if (p == nullptr) return 0;
  bool set = true;
  GameObject* target = nullptr;
  if (part != 0) {
    GameObject* last = p->getLastTarget();
    if (last != nullptr && last->partId == part) {
      set = false;
    } else {
      // FIX (A): no list of objects, none found.
      target = objectList != nullptr ? static_cast<GameObject*>(objectList->findObjectFromPart(part)) : nullptr;
    }
  }
  if (set) p->setLastTarget(target, 0, 0);
  if (field790 == 0 && chunk->field20 != 0) {
    field790 = 1;
    handleEjection();
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0067f540 ?buildMoveChunk@BattleMech@@UAEJXZ (BattleMech::buildMoveChunk)
int32_t BattleMech::buildMoveChunk() {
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
  if (moveChunk.equalTo(this, &copy) == 0) Fatal(0, " Bad mech movechunk: save mvchunk.dbg file! ", nullptr);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0067f6f0 ?handleMoveChunk@BattleMech@@UAEJK@Z (BattleMech::handleMoveChunk)
int32_t BattleMech::handleMoveChunk(uint32_t word) {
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

// ---- Jumps, crash avoidance, mines and static collisions. docs/mechs.md, "Jumps, mines and collisions".

namespace {

bool networkGame() { return inNetworkGame(); }

void sendMine(int32_t row, int32_t col, int32_t side, int32_t size, int32_t kind) {
  if (networkGame() && artilleryHooks.addMineChunk != nullptr) artilleryHooks.addMineChunk(row, col, side, size, kind);
}

}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x0067e5f0 ?isJumping@BattleMech@@UAEHPAVvector_3d@@@Z (BattleMech::isJumping)
int32_t BattleMech::isJumping(vector_3d* goal) {
  if (goal != nullptr) *goal = jumpGoal;
  return jumping;
}

// MCX.EXE 2.99.7.2601 @ 0x0067e5c0 ?startJump@BattleMech@@QAEJVvector_3d@@@Z (BattleMech::startJump)
int32_t BattleMech::startJump(vector_3d goal) {
  jumpGoal = goal;
  jumping = 1;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0067e620 ?getJumpRange@BattleMech@@UAEMPAJ0@Z (BattleMech::getJumpRange)
float BattleMech::getJumpRange(int32_t* numOffsets, int32_t* jumpCost) {
  if (numOffsets != nullptr) *numOffsets = MechJumpOffsets[numJumpJets > 6 ? 6 : numJumpJets];
  if (jumpCost != nullptr) *jumpCost = numJumpJets != 0 ? DefaultMechJumpCost : 0;
  return float(double(numJumpJets) * double(Terrain::metersPerVertex) * 0.6666666666666666);
}

// MCX.EXE 2.99.7.2601 @ 0x00672f60 ?setOwner@Jet@@QAEXPAVBaseObject@@@Z (Jet::setOwner)
void realSetJetOwner(GameObject* jet, BaseObject* owner) { static_cast<Jet*>(jet)->setOwner(owner); }

// MCX.EXE 2.99.7.2601 @ 0x0067b140 ?createJumpFX@BattleMech@@QAEXXZ (BattleMech::createJumpFX)
void BattleMech::createJumpFX() {
  if (jets[0] != nullptr || jets[1] != nullptr) return;
  for (GameObject*& jet : jets) {
    jet = battleMechHooks.createJet != nullptr ? battleMechHooks.createJet() : createObject(0x1c6);
    // FIX (A): docs/fixes.md (Jet): no jet made; the original calls Jet::setOwner on address 0.
    if (jet != nullptr && battleMechHooks.setJetOwner != nullptr) battleMechHooks.setJetOwner(jet, this);
  }
  if (craterManager != nullptr) craterManager->addCrater(7, position, 0);  // FIX (A): no crater manager
}

// MCX.EXE 2.99.7.2601 @ 0x0067b1b0 ?endJumpFX@BattleMech@@QAEXXZ (BattleMech::endJumpFX)
void BattleMech::endJumpFX() {
  if (jets[0] == nullptr && jets[1] == nullptr) return;
  delete jets[0];
  jets[0] = nullptr;
  delete jets[1];
  jets[1] = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0067b200 ?getJumpPosition@BattleMech@@QAE?AVvector_3d@@J@Z (BattleMech::getJumpPosition)
vector_3d BattleMech::getJumpPosition(int32_t jet) {
  if (jet < 0 || jet > 1) jet = 0;
  MechActor* const actor = actorOf(this);
  auto* type = static_cast<BattleMechType*>(objectType);
  // FIX (A): no actor or type, or no jump points: where it stands (0x67b219, 0x67b24f read through 0).
  if (actor == nullptr || type == nullptr || type->jumpData == nullptr) return position;
  const int32_t step = actor->frames[0];
  const int32_t index = crt_ftol(double(actor->getNumFramesInGesture(0x14))) * jet + step;
  // FIX (A): a point outside the type heap, (0, 0, 0) (the original reads past it).
  vector_3d point{};
  UserHeap* const heap = ObjectTypeManager::objectTypeCache;
  const int64_t at = heap != nullptr ? int64_t(type->jumpData - heap->getHeapPtr()) + int64_t(index) * 12 : -1;
  if (at >= 0 && at + 12 <= int64_t(heap->totalSize)) std::memcpy(&point, type->jumpData + int64_t(index) * 12, 12);
  const float facing =
      float((double(UnitX.z) * double(frame.i.z) + double(UnitX.y) * double(frame.i.y)) +
            double(UnitX.x) * double(frame.i.x));
  double angle = frame.myAcos(facing) * 57.2957795132;
  if (x87Below(frame.i.y, 0.0)) angle = -angle;  // 0x67b29a
  const float rotation = float(-(double(crt_ftol(angle * 0.08888888888888889)) * 11.25));
  double sine;
  float cosine;
  if (x87Equal(rotation, 45.0)) {  // 0x67b2c3
    sine = double(0.70710677f), cosine = 0.70710677f;
  } else if (x87Equal(rotation, -45.0)) {  // 0x67b2e2
    sine = double(-0.70710677f), cosine = 0.70710677f;
  } else {
    const double radians = double(rotation) * 0.0174532925199;
    sine = std::sin(radians);
    cosine = float(std::cos(double(float(radians))));
  }
  const float x = float(double(cosine) * double(point.x) + double(point.y) * sine);
  const float y20 = float((double(point.y) * double(cosine) - sine * double(point.x)) * 20.0);
  const float x20 = float(double(x) * 20.0);
  const double z20 = double(point.z) * 20.0;
  double baseX = double(position.x);
  float baseY = position.y, baseZ = position.z;
  if (actor->jumpHeights != nullptr) {
    const double height = double(actor->jumpHeights[step]) * 30.0;
    baseX += double(float(double(frame.k.x) * height));
    baseY = float(double(position.y) + double(float(double(frame.k.y) * height)));
    baseZ = float(double(position.z) + height * double(frame.k.z));
  }
  return {float(baseX + double(x20)), float(double(y20) + double(baseY)), float(z20 + double(baseZ))};
}

// MCX.EXE 2.99.7.2601 @ 0x00678c60 ?updateJump@BattleMech@@QAEHXZ (BattleMech::updateJump)
int32_t BattleMech::updateJump() {
  if (isJumping(nullptr) == 0) return 0;
  MechActor* const actor = actorOf(this);
  MechControlData* const orders = ordersOf(this);
  if (actor == nullptr) return 0;  // FIX (A): no actor
  if (actor->jumping == 0 && actor->jumpReady == 0) {
    jumping = 0;
    field8b0 = events.scenarioTime;
    MechWarrior* const p = pilot;
    MovePath* const path = p != nullptr ? p->getMovePath() : nullptr;  // FIX (A): no pilot
    if (p != nullptr) p->resumePath();
    lastValidPosition = position;
    if (path != nullptr) path->curStep++;  // FIX (A): no path
    pilotingCheck(1, 0.0f);
  }
  if (actor->airborne != 0) {
    auto* type = static_cast<BattleMechType*>(objectType);
    const float facing = relFacingTo(jumpGoal, -1);
    double turn = facing;
    if (!(x87Below(facing, -2.0) || facing > 2.0)) turn = facing < 0.0f ? -mechPivotAngle : mechPivotAngle;
    field8f8 = float(turn);
    double w = -(turn / double(shell.frameLength));
    // FIX (A): no type or dynamics, a yaw rate of 0.
    const float yaw = float(type != nullptr && type->dynamics != nullptr
                                ? static_cast<MechDynamicsType*>(type->dynamics)->maxMechYawRate
                                : 0);
    if (w > double(yaw)) {
      w = yaw;
    } else {
      const float lowest = -yaw;
      if (x87Below(w, lowest)) w = lowest;
    }
    if (orders != nullptr) orders->field0a = low8(crt_ftol(w / double(yaw) * 64.0));  // FIX (A): no orders
    return 1;
  }
  if (networkClient() && !(distanceFrom(jumpGoal) > 8.0)) return 1;
  actor->setJumpParameters(jumpGoal, 0);
  if (actor->inTransition == 0) {
    actor->setGestureGoal(6);
    if (orders != nullptr) orders->throttle = 100;  // FIX (A): no orders
  }
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006769e0 ?handleStaticCollision@BattleMech@@UAEXXZ (BattleMech::handleStaticCollision)
void BattleMech::handleStaticCollision() {
  MechActor* const actor = actorOf(this);
  // FIX (A): no actor, no jets' check (0x6769ea reads through 0).
  const bool jetsOn = actor != nullptr && actor->gesture != 0x14 && (jets[0] != nullptr || jets[1] != nullptr);
  bool moving = false;
  if (field24 != 0) {
    const double vx = velocity.x, vy = velocity.y, vz = velocity.z;
    moving = std::sqrt(vx * vx + vy * vy + vz * vz) > 0.0;
  }
  if (!moving && !jetsOn) return;
  int32_t block = 0, vertex = 0;
  getBlockAndVertexNumber(block, vertex);
  char name[12];
  std::snprintf(name, sizeof name, "TBlk%d", block);
  ObjectQueueNode* list = objectList != nullptr ? objectList->findList(name) : nullptr;
  if (list == nullptr) return;  // FIX (A): no list of that name, the original reads through address 0
  for (BaseObject* other = list->head; other != nullptr;) {
    auto* object = static_cast<GameObject*>(other);
    if (object->getObjectType() == nullptr) {
      // FIX (bug): docs/fixes.md (BattleMech::handleStaticCollision).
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

// MCX.EXE 2.99.7.2601 @ 0x0067b3e0 ?crashAvoidanceSystem@BattleMech@@UAEHXZ (BattleMech::crashAvoidanceSystem)
int32_t BattleMech::crashAvoidanceSystem() {
  if (networkClient()) return 0;
  MechWarrior* const p = pilot;
  if (p == nullptr) return 0;  // FIX (A): no pilot
  MovePath* const path = p->getMovePath();
  if (path == nullptr || path->numStepsWhenNotPaused == 0) return 0;  // FIX (A): no path
  if (double(p->moveOrders.waitUntil) > 999990.0) return 0;
  MechActor* const actor = actorOf(this);
  const float speed = actor != nullptr ? actor->getVelocityMagnitude() : 0.0f;  // FIX (A): no actor
  const float behind = -speed;
  frame_of_ref turned = frame;
  turn45(turned);
  const vector_3d ahead = turned.j;
  const double frameTime = double(shell.frameLength), toWorld = double(worldUnitsPerMeter);
  const double x = (double(ahead.x) * double(behind) * frameTime) * toWorld;
  const float y = float(double(float(double(float(double(ahead.y) * double(behind))) * frameTime)) * toWorld);
  const float z = float(0.0 * toWorld);
  const vector_3d point{float(x + double(position.x)), float(double(y) + double(position.y)),
                        float(double(z) + double(position.z))};
  int32_t tileRow, tileCol, cellRow, cellCol;
  if (GameMap != nullptr) GameMap->worldToMapPos(point, tileRow, tileCol, cellRow, cellCol);
  int32_t diagonalLocked = 0;
  const int32_t step = path->curStep;
  // FIX (A): docs/fixes.md (BattleMech::crashAvoidanceSystem).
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
  const bool clear = locked == 0 && blocked == 0 && diagonalLocked == 0 && !(gates > 0);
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

// MCX.EXE 2.99.7.2601 @ 0x00678870 ?mineCheck@BattleMech@@UAEXXZ (BattleMech::mineCheck)
void BattleMech::mineCheck() {
  if (networkClient()) return;
  if (isJumping(nullptr) != 0) return;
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
  if (field948 != 0) {
    uint32_t* word = tileWord(row, col);
    const uint32_t bits = ((word != nullptr ? *word : 0) >> (alignment == -1 ? 0xb : 0xd)) & 3;
    if (bits == 0) {
      field948 = 0;
      if (word != nullptr) *word = getAlignment() == -1 ? (*word & 0xffffefff) | 0x800 : (*word & 0xffffbfff) | 0x2000;
      sendMine(row * 3, col * 3, side, 1, 0);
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
  if (uint32_t* word = tileWord(row, col)) *word |= getAlignment() == -1 ? 0x1800u : 0x6000u;
  sendMine(row * 3 + cellRow, col * 3 + cellCol, side, 3, 2);
  if (pilot != nullptr) pilot->pausePath();  // FIX (A): no pilot
  vector_3d at = getPosition();
  CreateExplosion(MineExplosion, at, MineSplashDamage, float(double(worldUnitsPerMeter) * double(MineSplashRange)));
  _WeaponShotInfo shot;
  shot.init(nullptr, -2, MineDamage, calcHitLocation(nullptr, -1, 3, 0), 0.0f);
  handleWeaponHit(&shot, networkGame());
  if (getPilot() != nullptr) getPilot()->radioMessage(0x16, 1);
  field948 = 1;
}

// ---- Each turn. docs/mechs.md, "Each turn".

namespace {

constexpr double kPiTurn = 3.1415926535820002;  // 0x0077c2f0

// 0x67bdba, 0x67c08b, 0x67c391, 0x67c668
void throwArm(BattleMech* m, uint32_t pieceType, float angle) {
  GameObject* const piece = createObject(int32_t(pieceType));
  if (piece == nullptr) return;
  frame_of_ref turned = m->frame;
  const double radians = double(m->torsoRotation) * 0.0174532925199;
  const float sine = float(std::sin(radians));
  const float cosine = float(std::cos(radians));
  const vector_3d oldI = turned.i;
  turned.i = (turned.i * cosine) + (turned.j * sine);
  turned.j = (turned.j * cosine) - (oldI * sine);
  piece->setFrame(turned);
  float x = m->frame.j.x, y = m->frame.j.y, z = m->frame.j.z;
  const double length = std::sqrt((double(y) * double(y) + double(z) * double(z)) + double(x) * double(x));
  if (!x87Equal(length, 0.0)) {
    x = float(double(x) / length);
    y = float(double(y) / length);
    z = float(double(z) / length);
  }
  auto* debris = dynamic_cast<Debris*>(piece);  // FIX (A): a piece that is no Debris keeps its angle and paint
  if (debris != nullptr) debris->randomAngle(angle);
  double sine2;
  float cosine2;
  if (x87Equal(double(angle), 45.0)) {
    sine2 = double(0.70710677f), cosine2 = 0.70710677f;
  } else if (x87Equal(double(angle), -45.0)) {
    sine2 = double(-0.70710677f), cosine2 = 0.70710677f;
  } else {
    const double r = double(angle) * 0.0174532925199;
    sine2 = std::sin(r);
    cosine2 = float(std::cos(double(float(r))));
  }
  const float x0 = x;
  x = float(sine2 * double(y) + double(cosine2) * double(x0));
  y = float(double(cosine2) * double(y) - sine2 * double(x0));
  const float dot = float((double(turned.i.x) * double(UnitX.x) + double(turned.i.z) * double(UnitX.z)) +
                          double(turned.i.y) * double(UnitX.y));
  double degrees = turned.myAcos(dot) * 57.2957795132;
  if (x87Below(double(turned.i.y), 0.0)) degrees = -degrees;
  if (!x87Below(degrees, 0.0)) {
    const double s = std::sin(kPiTurn), c = std::cos(kPiTurn);
    const float x1 = x;
    x = float(s * double(y) + c * double(x1));
    y = float(c * double(y) - s * double(x1));
  }
  const vector_3d v{x, y, z};
  piece->setVelocity(v);
  piece->setPosition(m->position);
  MechActor* const actor = actorOf(m);
  if (debris != nullptr && actor != nullptr) debris->setPaintScheme(actor->paletteIndex);  // FIX (A): no actor
  if (objectList != nullptr && objectList->head != nullptr) objectList->head->addNode(piece);  // FIX (A): no list
}

// 0x67caaa, 0x67cc44, 0x67ce41, 0x67d03a
void footprint(BattleMech* m, float px, float py, bool second, bool unflipped) {
  const vector_3d& i = m->frame.i;
  const float dot = float((double(UnitX.z) * double(i.z) + double(UnitX.x) * double(i.x)) + double(UnitX.y) * double(i.y));
  const double degrees = m->frame.myAcos(dot) * 57.2957795132;
  int32_t index;
  float angle;
  if (!second) {
    const double facing = x87Below(double(i.y), 0.0) ? -degrees : degrees;
    const int32_t step = int16_t(crt_ftol(std::floor(facing * double(0.025f))));
    const double stepped = double(step) * double(40.0f);
    index = int16_t(crt_ftol(std::floor(stepped * double(0.044444446f))));
    angle = float(-stepped);
  } else {
    float facing = float(degrees);
    if (x87Below(double(i.y), 0.0)) facing = -facing;
    index = int16_t(crt_ftol(std::floor(double(facing) * double(0.044444446f))));
    const int32_t step = int16_t(crt_ftol(std::floor(double(facing) * double(0.025f))));
    angle = float(-(double(step) * double(40.0f)));
  }
  if (index < 0) index += 0x10;
  double sine;
  float cosine;
  if (x87Equal(double(angle), 45.0)) {
    sine = double(0.70710677f), cosine = 0.70710677f;
  } else if (x87Equal(double(angle), -45.0)) {
    sine = double(-0.70710677f), cosine = 0.70710677f;
  } else {
    const double r = double(angle) * 0.0174532925199;
    sine = std::sin(r);
    cosine = float(std::cos(double(float(r))));
  }
  float x = float(double(cosine) * double(px) + double(py) * sine);
  double y = double(py) * double(cosine) - sine * double(px);
  vector_3d spot;
  if (!unflipped) {
    spot.x = float(double(float(double(x) * 20.0)) + double(m->position.x));
    spot.y = float(y * 20.0 + double(m->position.y));
  } else {
    if (actorOf(m) != nullptr && actorOf(m)->flips[0] != 0) {  // 0x67cf65, 0x67d182
      const double s = std::sin(kPiTurn), c = std::cos(kPiTurn);
      const float x1 = x;
      x = float(c * double(x1) + s * y);
      y = y * c - s * double(x1);
    }
    spot.x = float(double(x) * 20.0 + double(m->position.x));
    spot.y = float(double(float(y * 20.0)) + double(m->position.y));
  }
  spot.z = m->position.z;
  auto* type = static_cast<BattleMechType*>(m->objectType);
  if (craterManager != nullptr) craterManager->addCrater(type->footprintType, spot, index);  // FIX (A): none
  if (soundSystem != nullptr) soundSystem->playDigitalSample(0xd, 1, m, 0, 0);  // FIX (A): none
}

}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x0067b780 ?update@BattleMech@@UAEJXZ (BattleMech::update)
int32_t BattleMech::update() {
  positionNormal = land != nullptr ? land->getTerrainNormal(position) : vector_3d{0.0f, 0.0f, 0.0f};  // FIX (A)
  updatePathLock(0);
  if (isDestroyed() != 0 || isDisabled() != 0) field24 = 0;
  MechWarrior* const crew = pilot;
  const bool ejected = crew != nullptr && crew->field34 == 2;  // FIX (A): no pilot
  if (checkMapEdge != 0 && ejected) {
    field24 = 0;
    return 1;
  }
  MechActor* const actor = actorOf(this);
  auto finish = [&]() {
    for (int32_t i = 0; i < 4; i++) {  // 0x67d251
      if (smoke[i] == nullptr) continue;
      const double left = double(smokeTime[i]) - double(shell.frameLength);
      smokeTime[i] = float(left);
      if (x87Below(left, 0.0)) {
        delete smoke[i];
        smoke[i] = nullptr;
        continue;
      }
      auto* puff = static_cast<Smoke*>(smoke[i]);
      puff->setOwner(this);
      puff->setOwnerPosition(getPositionFromHS(smokeHotSpot[i]));
      puff->ownerHotSpot = smokeHotSpot[i];
      puff->setOwnerVelocity(velocity);
      puff->depth = -50;
      puff->update();
    }
    const double blockSize = double(Terrain::verticesBlockSide) * double(Terrain::metersPerVertex);
    const float blockCol = float((double(position.x) - double(Terrain::mapTopLeft3d100.x)) / blockSize);
    const double blockRow = (double(Terrain::mapTopLeft3d100.y) + double(position.y)) / blockSize;
    const int32_t rowIndex = crt_ftol(std::floor(blockRow));
    const int32_t colIndex = crt_ftol(std::floor(double(blockCol)));
    addMoverToList(colIndex + rowIndex * Terrain::blocksMapSide);
    return 1;
  };
  const float sine45 = float(std::sin(0.7853981633955001));
  const float cosine45 = float(std::cos(0.7853981633955001));

  if (isDestroyed() != 0) {
    if (jets[0] != nullptr || jets[1] != nullptr) endJumpFX();
    if (dynamics != nullptr) {  // FIX (A): no dynamics
      const int32_t result = dynamics->update();
      if (result != 1) return result;
    }
    const float speed = -(actor != nullptr ? actor->getVelocityMagnitude() : 0.0f);  // FIX (A): no actor
    const vector_3d turnedJ = (frame.j * cosine45) - (frame.i * sine45);
    velocity.x = float(double(speed) * double(turnedJ.x));
    velocity.y = float(double(speed) * double(turnedJ.y));
    velocity.z = float(double(speed) * double(turnedJ.z));
    const double frameTime = shell.frameLength;
    const float stepY = float(double(float(double(velocity.y) * frameTime)) * double(worldUnitsPerMeter));
    const float stepZ = float(double(float(double(velocity.z) * frameTime)) * double(worldUnitsPerMeter));
    setPosition(vector_3d{float(double(velocity.x) * frameTime * double(worldUnitsPerMeter) + double(position.x)),
                          float(double(stepY) + double(position.y)), float(double(stepZ) + double(position.z))});
    const int32_t seen = onScreen();
    if (actor != nullptr) {
      actor->setGestureGoal(8);
      actor->field08 = seen;
      actor->setCombatMode(0);
      const int32_t result = actor->update();
      if (result != 1) return result;
    }
    if (field8ec == 0) field8ec = actor != nullptr ? actor->lastFrameHeld : 0;  // FIX (A): no actor
    if (field8ec != 0) {
      const double left = double(field794) - double(shell.frameLength);
      field794 = float(left);
      int32_t exploded;
      std::memcpy(&exploded, field798, sizeof exploded);
      if (x87Below(left, 0.4) && exploded == 0) {
        auto* type = static_cast<BattleMechType*>(objectType);
        type->createExplosion(position, type->explosionDamage, type->explosionRadius);
        const int32_t one = 1;
        std::memcpy(field798, &one, sizeof one);
        return 1;
      }
      if (x87Below(left, 0.0) && field8f0 == 0) {
        if (actor != nullptr) actor->destroyed = 1;  // FIX (A): no actor
        if (craterManager != nullptr) craterManager->addCrater(6, position, 0);  // FIX (A): none
        interfaceRemoveMech(partId);  // 0x6d05f0
        field8f0 = 1;
        return 1;
      }
    }
    return finish();
  }

  if (getAwake() != 0 && isDisabled() == 0 &&
      !(events.scenario != nullptr && events.scenario->godMode != 0) &&  // FIX (A): no scenario
      !x87Below(double(field7c8), double(Terrain::metersPerVertex))) {
    uint8_t who = 0;
    if (alignment == 1)
      who = 1;
    else if (alignment == -1)
      who = 2;
    if (who != 0 && land != nullptr) {  // FIX (A): no terrain
      const double sight = events.scenario != nullptr ? double(events.scenario->sightRange) : 0.0;
      land->markSeen(position, frame.j, 360.0f, float(double(getProbeEffect()) + sight), who);
    }
    field7c8 = 0.0f;
  }
  if (!x87Equal(double(timeToClearSelection), 0.0) && double(events.scenarioTime) > double(timeToClearSelection)) {
    timeToClearSelection = 0.0f;
    selected = 0;
  }
  if (control != nullptr) {  // FIX (A): no control
    const int32_t result = control->update();
    if (result != 1) return result;
  }
  if (getAwake() == 0 && actor != nullptr && actor->setGestureGoal(0) == 0) shutDownThisFrame = 0;  // FIX (A)
  if (dynamics != nullptr) {  // FIX (A): no dynamics
    const int32_t result = dynamics->update();
    if (result != 1) return result;
  }
  int32_t avoiding = 0;
  if (isDisabled() == 0) avoiding = crashAvoidanceSystem();
  float speed = 0.0f;
  if (avoiding == 0 && actor != nullptr) speed = actor->getVelocityMagnitude();  // FIX (A): no actor
  const int32_t gesture = actor != nullptr ? actor->gesture : 0;
  const vector_3d iOld = frame.i, jOld = frame.j;
  speed = -speed;
  if (gesture != 0x14) {
    const vector_3d turnedJ = (jOld * cosine45) - (iOld * sine45);
    velocity.x = float(double(turnedJ.x) * double(speed));
    velocity.y = float(double(turnedJ.y) * double(speed));
    velocity.z = float(double(turnedJ.z) * double(speed));
    if (jets[0] != nullptr || jets[1] != nullptr) endJumpFX();
  } else {
    const double airSpeed = actor->airborne != 0 ? double(actor->getVelocityMagnitude()) : 0.0;
    velocity.x = float(airSpeed * double(actor->jumpDirection.x));
    velocity.y = float(airSpeed * double(actor->jumpDirection.y));
    velocity.z = float(airSpeed * double(actor->jumpDirection.z));
  }
  const double frameTime = shell.frameLength;
  float stepX = float(double(velocity.x) * frameTime * double(worldUnitsPerMeter));
  float stepY = float(double(float(double(velocity.y) * frameTime)) * double(worldUnitsPerMeter));
  float stepZ = float(double(float(double(velocity.z) * frameTime)) * double(worldUnitsPerMeter));
  velocity.z = 0.0f;
  if (statusChunk.data != 0) {
    if (statusChunk.field24 == 0) {
      const int32_t row = moveChunk.stepCoords[0][0], col = moveChunk.stepCoords[0][1];
      vector_3d target;
      mapTileCellToWorldPos(row, col, moveChunk.stepCoords[0][2], moveChunk.stepCoords[0][3], target);
      const double dx = double(position.x) - double(target.x);
      const double dy = double(position.y) - double(target.y);
      const float negZ = -target.z;
      const double distance = std::sqrt((dy * dy + double(negZ) * double(negZ)) + dx * dx);
      if (distance > double(WarpFactor)) {
        stepX = float(double(target.x) - double(position.x));
        stepY = float(double(target.y) - double(position.y));
        stepZ = target.z;
      }
      if (GameMap == nullptr ||  // FIX (A): no map
          row <= -1 || row >= GameMap->height || col <= -1 || col >= GameMap->width)
        Fatal(0, " mech.update: newMoveChunk stepPos not on map! ", nullptr);
    }
    statusChunk.data = 0;
  }
  setPosition(vector_3d{float(double(stepX) + double(position.x)), float(double(stepY) + double(position.y)),
                        float(double(stepZ) + double(position.z))});
  field7c8 = float(std::sqrt((double(stepY) * stepY + double(stepZ) * stepZ) + double(stepX) * stepX) +
                   double(field7c8));
  if (isDisabled() == 0) updatePathLock(1);
  mineCheck();
  if (land != nullptr) position.z = land->getTerrainElevation(position);  // FIX (A): no terrain
  const float dot = float((double(UnitX.z) * double(frame.i.z) + double(UnitX.x) * double(frame.i.x)) +
                          double(UnitX.y) * double(frame.i.y));
  float facing = float(frame.myAcos(dot) * 57.2957795132);
  if (x87Below(double(frame.i.y), 0.0)) facing = -facing;
  auto* type = static_cast<BattleMechType*>(objectType);
  if (MechControlData* const orders = ordersOf(this)) {  // FIX (A): no orders
    if (orders->field18 != 0) {
      if (x87Below(double(facing) + double(torsoRotation), 0.0))
        throwArm(this, type->rightArmPiece, 0.0f);
      else
        throwArm(this, type->leftArmPiece, -180.0f);
      if (actor != nullptr) actor->leftArmGone = 1;  // FIX (A): no actor
    }
    if (orders->field14 != 0) {
      if (x87Below(double(facing) + double(torsoRotation), 0.0))
        throwArm(this, type->leftArmPiece, -180.0f);
      else
        throwArm(this, type->rightArmPiece, 0.0f);
      if (actor != nullptr) actor->rightArmGone = 1;  // FIX (A): no actor
    }
  }
  // UPGRADE (widescreen): docs/widescreen.md
  const int32_t seenThen =
      checkMapEdge != 0 && upgrades::widescreen::enabled() ? upgrades::widescreen::originalView([this] { return onScreen(); }) : 1;
  const int32_t seen = onScreen();
  if (checkMapEdge != 0 && (upgrades::widescreen::enabled() ? seenThen : seen) == 0 && !ejected)
    objectType->handleDestruction(this, nullptr);
  if (actor != nullptr) {
    actor->field08 = seen;
    actor->setMovePath(crew != nullptr ? crew->getMovePath() : nullptr);  // FIX (A): no pilot
    GameObject* const target = crew != nullptr ? crew->getLastTarget() : nullptr;
    const int32_t order = crew != nullptr ? crew->curTacOrder.code : 0;
    actor->setCombatMode(target == nullptr && order != 0x10 && order != 0x11 ? 0 : 1);
    actor->update();
    if (isJumping(nullptr) != 0)
      field24 = 0;
    else if (isDestroyed() == 0 && isDisabled() == 0)
      field24 = 1;
  }
  if (seen != 0 && footPrints != 0 && gesture != 0x14 && actor != nullptr && isRevealed() != 0) {  // FIX (A)
    const int32_t now = actor->gesture;
    const int32_t spot = int32_t(actor->getHotSpotIndex(uint32_t(now)));
    const int32_t frameNow = actor->frames[0];
    // 0x67ca55; FIX (A): a hot spot at the table's count or below 0 (the original reads past it)
    if (spot <= int32_t(type->numHotSpotPackets) && type->hotSpotTable != nullptr && spot >= 0 &&
        spot < int32_t(type->numHotSpotPackets)) {
      const uint8_t* entry = type->hotSpotTable + spot * 0x20;
      int32_t frameA, frameB;
      float a[2], b[2];
      std::memcpy(&frameA, entry, 4);
      std::memcpy(a, entry + 4, 8);
      std::memcpy(&frameB, entry + 0x10, 4);
      std::memcpy(b, entry + 0x14, 8);
      const bool unflipped = actor->flips[0] == 0;
      const float* first = unflipped ? b : a;
      const float* second = unflipped ? a : b;
      const bool resets = now == 4 || now == 7 || now == 0xb;
      if (frameNow > int32_t(uint32_t(frameB) + 2u) || frameNow < int32_t(uint32_t(frameB) - 2u)) {
        if (resets) field8d8 = 0;
      } else if (field8d8 == 0) {
        field8d8 = 1;
        footprint(this, first[0], first[1], false, unflipped);
      }
      if (frameNow > int32_t(uint32_t(frameA) + 2u) || frameNow < int32_t(uint32_t(frameA) - 2u)) {
        if (resets) field8dc = 0;
      } else if (field8dc == 0) {
        field8dc = 1;
        footprint(this, second[0], second[1], true, unflipped);
      }
    }
  }
  for (GameObject* jet : jets) {
    if (jet == nullptr) continue;
    if (battleMechHooks.updateJet != nullptr)
      battleMechHooks.updateJet(jet);
    else
      jet->update();
  }
  return finish();
}

// ---- Drawn. docs/mechs.md, "Drawn".

// MCX.EXE 2.99.7.2601 @ 0x0067afd0 ?onScreen@BattleMech@@UAEHXZ (BattleMech::onScreen)
int32_t BattleMech::onScreen() {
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

// MCX.EXE 2.99.7.2601 @ 0x0067d6b0 ?render@BattleMech@@UAEXXZ (BattleMech::render)
void BattleMech::render() {
  if (events.gamePaused != 0) onScreen();
  MechWarrior* const crew = pilot;
  if (checkMapEdge != 0 && crew != nullptr && crew->field34 == 2) return;  // FIX (A): no pilot
  int32_t tagged = 0;
  auto drawn = [&](int32_t depth) {  // 0x67d736, 0x67dcd4
    if (appearance != nullptr) appearance->render(depth);  // FIX (A): no appearance
    for (GameObject* puff : smoke)
      if (puff != nullptr) puff->render();
    for (GameObject* jet : jets)
      if (jet != nullptr) jet->render();
  };
  if (homeTeam != nullptr) {  // FIX (A): no home team
    if (alignment == homeTeam->alignment) {
      if (windowsVisible == events.turn) {
        if (getAwake() != 0)
          drawn(jumping != 0 ? -150 : 0);
        else if (isRevealed() != 0)
          drawn(0);
      }
    } else {
      const int32_t contact = getContactType(homeTeam->id, tagged);
      if (contact == 1) {
        if (windowsVisible == events.turn) drawn(jumping != 0 ? -150 : 0);
      } else if (contact == 2 && eye != nullptr && events.scenario != nullptr && ElementList != nullptr) {  // FIX (A)
        const int32_t big = getTonnage() > 50.0f ? 0 : (getTonnage() > 35.0f ? 2 : 4);
        const int32_t index = big + (eye->cameraScale == 1 ? 1 : 0);
        static const char* const blips[6] = {"mblip2", "mblip1", "mblip4", "mblip3", "mblip6", "mblip5"};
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
  if (events.drawTerrainGrid != 0) {
    MovePath* const path = crew != nullptr ? crew->getMovePath() : nullptr;  // FIX (A): no pilot
    Assert(path != nullptr, 0, " NULL move path--bad thing ", nullptr);
    // FIX (A): no path, no steps; no camera or list, nothing drawn
    const int32_t steps = path != nullptr && eye != nullptr && ElementList != nullptr ? path->numSteps : 0;
    const float scale = eye != nullptr && eye->cameraScale == 1 ? 0.5f : 1.0f;
    auto project = [&](const vector_3d& at) -> vector_2d {
      const float vx = float(double(at.x) - double(eye->position.x)) * scale;
      const float vy = float(double(at.y) - double(eye->position.y)) * scale;
      const float vz = float(double(at.z) - double(eye->position.z));
      return {float(double(vy) * eye->projCos + double(vx) * eye->projCos + eye->halfWidth),
              float(((double(vx) * eye->projSin + eye->halfHeight) - double(vy) * eye->projSin) -
                    double(scale) * double(vz))};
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
      ElementList->add(new LineElement(a, b, 0xfc, nullptr, -100000, -1));
    }
  }
  if (HomeCommander == nullptr || getCommanderId() != HomeCommander->getId()) return;  // FIX (A): no commander
  if (waypointMarkers != nullptr && selected != 0 && crew != nullptr && eye != nullptr &&
      ElementList != nullptr) {  // FIX (A): no camera or list
    const int32_t waiting = crew->getTacOrderQueue(nullptr);
    if (waiting > 0) {
      // 0x67dfc6: the queue's 16 entries and the order unpacked on the 17th (as GroundVehicle::render)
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
                float(((double(vx) * eye->projSin + eye->halfHeight) - double(vy) * eye->projSin) -
                      double(scale) * double(vz))};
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
        std::strcpy(mark->name, "mwp");
        ElementList->add(mark);
      }
      order.destroy();
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00682940 ?openStatusWindow@BattleMech@@UAEJJJJJ@Z (BattleMech::openStatusWindow)
int32_t BattleMech::openStatusWindow(int32_t x, int32_t y, int32_t w, int32_t h) {
  auto* window = new MechStatusWindow;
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

// MCX.EXE 2.99.7.2601 @ 0x00682a20 ?closeStatusWindow@BattleMech@@UAEJXZ (BattleMech::closeStatusWindow)
int32_t BattleMech::closeStatusWindow() {
  if (pilot != nullptr) pilot->closeStatusWindow();
  if (statusWindow != nullptr) statusWindow->destroy();  // FIX (A): none open, none destroyed
  statusWindow = nullptr;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00682a50 ?getVitalInfo@BattleMech@@UAEJPAX@Z (BattleMech::getVitalInfo)
int32_t BattleMech::getVitalInfo(void* info) {
  const int32_t size = Mover::getVitalInfo(nullptr);
  if (info != nullptr) Mover::getVitalInfo(info);
  return size + 6;
}

// MCX.EXE 2.99.7.2601 @ 0x00683070 ?init@MechStatusWindow@@QAEXJJJJPAVBattleMech@@@Z (MechStatusWindow::init)
void MechStatusWindow::init(int32_t x, int32_t y, int32_t w, int32_t h, BattleMech* forMech) {
  aTitleWindow::init(x, y, w, h, nullptr);
  if (titleBar != nullptr) titleBar->showCloseButton(1);
  mech = forMech;
}

// MCX.EXE 2.99.7.2601 @ 0x006830c0 ?handleEvent@MechStatusWindow@@UAEXPAVaEvent@@@Z (MechStatusWindow::handleEvent)
void MechStatusWindow::handleEvent(aEvent* event) {
  if (event->type == 0xd) mech->closeStatusWindow();
  aObject::handleEvent(event);
}

// MCX.EXE 2.99.7.2601 @ 0x006830f0 ?resize@MechStatusWindow@@UAEXJJ@Z (MechStatusWindow::resize)
void MechStatusWindow::resize(int32_t w, int32_t h) { aTitleWindow::resize(w, h); }

namespace {

// 0x0075f973's (sprintf's) stack words: docs/mechs.md, "Drawn".
struct StackWord {
  uint32_t word = 0;
  const char* text = nullptr;
};
void pushDouble(std::vector<StackWord>& words, double value) {
  uint64_t bits;
  std::memcpy(&bits, &value, 8);
  words.push_back({uint32_t(bits)});
  words.push_back({uint32_t(bits >> 32)});
}

// 0x0075f973 for %s, %d and %.2f. FIX (A): a %s on a number other than 0 prints nothing.
std::string stackFormat(const char* format, const std::vector<StackWord>& words) {
  std::string out;
  size_t next = 0;
  auto take = [&]() -> StackWord { return next < words.size() ? words[next++] : StackWord{}; };
  for (const char* c = format; *c != 0; ++c) {
    if (*c != '%') {
      out += *c;
      continue;
    }
    if (std::strncmp(c, "%.2f", 4) == 0) {
      const uint64_t lo = take().word, hi = take().word;
      const uint64_t bits = lo | (hi << 32);
      double value;
      std::memcpy(&value, &bits, 8);
      out += crtFixed(value, 2);
      c += 3;
    } else if (c[1] == 'd') {
      out += std::to_string(int32_t(take().word));
      ++c;
    } else if (c[1] == 's') {
      const StackWord w = take();
      out += w.text != nullptr ? w.text : (w.word == 0 ? "(null)" : "");
      ++c;
    }
  }
  return out;
}

// 0x00683235..0x0068327b, 0x00683720: docs/mechs.md, "Drawn".
std::string mechTitle(BattleMech* mech) {
  static const char* const sides[3] = {"Clan", "Neutral", "Inner Sphere"};
  MechWarrior* const pilot = mech->getPilot();
  const int32_t side = mech->getAlignment();
  // FIX (A): an alignment past -1..1 reads the stack past the original's table, a mech with no pilot reads address 4.
  const char* sideName = side >= -1 && side <= 1 ? sides[side + 1] : sides[1];
  const char* callsign = pilot != nullptr ? pilot->callsign : nullptr;
  char text[0x100];
  std::snprintf(text, sizeof text, "%s %s (%s)", sideName, mech->ifaceName != nullptr ? mech->ifaceName : "(null)",
                callsign != nullptr ? callsign : "(null)");
  return text;
}

// 0x00683151..0x00683212 (ebp-0x9c..-0x30).
const char* const kFrameStrings[28] = {
    "Normal", "Disabled", "Destroyed", "Starting Up", "Shutting Down", "Shut Down",
    "Head:", "Center Torso:", "Left Torso:", "Right Torso:", "Left Arm:", "Right Arm:", "Left Leg:", "Right Leg:",
    "Rear Center Torso:", "Rear Left Torso:", "Rear Right torso:",
    "HEAD", "CTORSO", "LTORSO", "RTORSO", "LARM", "RARM", "LLEG", "RLEG",
    "No Damage", "Partial Damage", "Destroyed"};
constexpr uint32_t kStatusNames = 0, kLabels = 6, kRearLabels = 14, kLocations = 17, kDamage = 25;
// FIX (A): an index past the frame's strings (0x683151: the original reads its other locals or its caller's stack) is
// a null word.
StackWord frameString(uint32_t base, uint32_t index) {
  return base + index < 28 ? StackWord{1, kFrameStrings[base + index]} : StackWord{};
}

}  // namespace

// 0x00683110 without the title: docs/mechs.md, "Drawn".
std::vector<MechStatusLine> mechStatusLines(BattleMech* m) {
  std::vector<MechStatusLine> lines;
  auto write = [&](int32_t x, int32_t y, const std::string& text) { lines.push_back({x, y, text}); };
  write(2, 10, "Status:");
  write(100, 10, stackFormat("%s", {frameString(kStatusNames, uint8_t(m->status))}));
  write(2, 0x14, "Combat Value:");
  const int32_t most = m->getMaxCV();
  const int32_t now = m->getCurCV();
  write(100, 0x14, stackFormat("%d/%d", {{uint32_t(now)}, {uint32_t(most)}}));
  auto* const armor = static_cast<MoverArmorLocation*>(m->armor);
  // FIX (A): a location past the mover's armor or body list reads as nothing left of nothing.
  auto armorAt = [&](int32_t i) -> MoverArmorLocation {
    return armor != nullptr && i < int32_t(m->numArmorLocations) ? armor[i] : MoverArmorLocation{};
  };
  for (int32_t i = 0; i < 8; ++i) {
    const int32_t y = 0x50 + i * 10;
    write(2, y, kFrameStrings[kLabels + uint32_t(i)]);
    const MoverBodyLocation body =
        m->body != nullptr && i < int32_t(m->numBodyLocations) ? m->body[i] : MoverBodyLocation{};
    int32_t cased;
    std::memcpy(&cased, body.field00, sizeof cased);
    std::vector<StackWord> words;
    pushDouble(words, double(armorAt(i).cur));
    words.push_back({armorAt(i).max});
    pushDouble(words, double(body.curStructure));
    words.push_back({body.maxStructure});
    words.push_back(frameString(kDamage, body.state));
    words.push_back({1, cased != 0 ? " [CASE]" : " "});
    write(100, y, stackFormat("A(%d/%d), IS(%d/%d), %s%s", words));
  }
  for (int32_t i = 0; i < 3; ++i) {
    const int32_t y = 0xa0 + i * 10;
    write(2, y, kFrameStrings[kRearLabels + uint32_t(i)]);
    std::vector<StackWord> words;
    pushDouble(words, double(armorAt(8 + i).cur));
    words.push_back({armorAt(8 + i).max});
    write(100, y, stackFormat("A(%d/%d)", words));
  }
  write(2, 200, "Inventory:");
  write(0xc, 0xd2, "Weapons:");
  const int32_t others = m->numOther, weapons = m->numWeapons;
  auto line = [&](const MoverInventoryItem& item, bool weapon) {
    // FIX (A): a part past the master list is none
    const MasterComponent* master =
        item.masterId < NumMasterComponents && MasterComponentList != nullptr ? &MasterComponentList[item.masterId]
                                                                               : nullptr;
    std::vector<StackWord> words;
    words.push_back({1, master != nullptr ? master->name : ""});
    words.push_back(frameString(kLocations, item.field14));
    words.push_back({item.masterId});
    words.push_back({item.health});
    words.push_back({uint32_t(int32_t(master != nullptr ? master->size : 0))});
    if (weapon) {
      // 0x6835a2: the ammo type's next entry; FIX (A): one past the totals is none
      const int32_t entry = int32_t(item.ammoType) + 1;
      for (int32_t k = 0; k < 3; ++k)
        words.push_back({m->ammoTypeTotals != nullptr && entry >= 0 && entry < m->numAmmoTypes
                             ? uint32_t(m->ammoTypeTotals[entry * 3 + k])
                             : 0u});
      const double ready = item.readyTime > events.scenarioTime  // 0x683554
                               ? double(item.readyTime) - double(events.scenarioTime)
                               : 0.0;
      pushDouble(words, ready);
    }
    words.push_back({1, item.broken != 0 ? " DISABLED" : " "});
    return stackFormat(weapon ? "%s: [%s] ID(%d), H(%d/%d), AMMO(%d), RDY(%.2f)%s" : "%s: [%s] ID(%d), H(%d/%d)%s",
                       words);
  };
  for (int32_t i = others; i < others + weapons; ++i)
    if (m->inventory != nullptr) write(0x16, 0xdc + (i - others) * 10, line(m->inventory[i], true));  // FIX (A)
  write(0xc, (weapons * 5 + 0x6e) * 2, "Misc:");
  for (int32_t i = 0; i < others; ++i)
    if (m->inventory != nullptr) write(0x16, (weapons * 5 + 0x73) * 2 + i * 10, line(m->inventory[i], false));  // FIX (A)
  return lines;
}

// MCX.EXE 2.99.7.2601 @ 0x00683110 ?display@MechStatusWindow@@UAEXXZ (MechStatusWindow::display)
void MechStatusWindow::display() {
  VFX_pane_wipe(portValue->frame(), backColorValue);
  if (mech != nullptr) {
    setTitle(mechTitle(mech).c_str());
    for (const MechStatusLine& line : mechStatusLines(mech))
      aFont::writeString(guiFonts.systemFont, portValue->frame(), line.x, line.y,
                         reinterpret_cast<uint8_t*>(const_cast<char*>(line.text.c_str())), -1);
  }
  aObject::display();
}

// MCX.EXE 2.99.7.2601 @ 0x00683720 ?draw@MechStatusWindow@@UAEXXZ (MechStatusWindow::draw)
void MechStatusWindow::draw() {
  if (mech != nullptr) setTitle(mechTitle(mech).c_str());
  aTitleWindow::draw();
}

// ---- Weapon fire. docs/mechs.md, "Weapon fire".

// MCX.EXE 2.99.7.2601 @ 0x0067e2b0 ?relFacingTo@BattleMech@@UAEMVvector_3d@@J@Z (BattleMech::relFacingTo)
float BattleMech::relFacingTo(vector_3d goal, int32_t hitLocation) {
  double facing = double(Mover::relFacingTo(goal, -1));
  switch (hitLocation) {  // 0x67e2dd: the table at 0x67e350
    case 0: case 1: case 2: case 3: case 8: case 9: case 10:
      facing += double(torsoRotation);
      break;
    case 4: facing += double(leftArmRotation) + double(torsoRotation); break;
    case 5: facing += double(rightArmRotation) + double(torsoRotation); break;
    default: break;
  }
  if (facing < -180.0 || std::isnan(facing)) return float(facing + 360.0);  // 0x67e30a
  if (facing > 180.0) facing -= 360.0;
  return float(facing);
}

// MCX.EXE 2.99.7.2601 @ 0x0067e380 ?isWeaponReady@BattleMech@@UAEHJ@Z (BattleMech::isWeaponReady)
// FIX (A): no inventory, or an index past it, is not ready (the original reads there).
int32_t BattleMech::isWeaponReady(int32_t itemIndex) {
  if (inventory == nullptr || itemIndex < 0 || itemIndex >= int32_t(numOther) + numWeapons + numAmmos) return 0;
  const MoverInventoryItem& item = inventory[itemIndex];
  if (item.broken != 0) return 0;
  return item.readyTime > events.scenarioTime ? 0 : 1;  // 0x67e3a9: unordered, ready
}

// MCX.EXE 2.99.7.2601 @ 0x0067e3d0 ?calcAttackChance@BattleMech@@UAEMPAVGameObject@@JMJMPAJPAVvector_3d@@@Z (BattleMech::calcAttackChance)
// FIX (A): a rank and class past RankVersusChassisCombatModifier add nothing (the original reads past it).
double BattleMech::attackChanceExact(GameObject* target, int32_t aimLocation, int32_t weapon, float modifiers,
                                     int32_t* rangeClass, vector_3d* targetPoint) {
  if (weapon < numOther || weapon >= int32_t(numOther) + numWeapons) return -1000.0;  // 0x67e43b
  if (pilot != nullptr) {
    const int32_t index = int32_t(pilot->rank) * 5 + int32_t(int8_t(mechClass));  // 0x67e409
    if (index >= 0 && index < 20)
      modifiers = float(double(modifiers) + double(RankVersusChassisCombatModifier[index / 5][index % 5]));
  }
  return Mover::attackChanceExact(target, aimLocation, weapon, modifiers, rangeClass, targetPoint);
}

float BattleMech::calcAttackChance(GameObject* target, int32_t aimLocation, float, int32_t weapon, float modifiers,
                                   int32_t* rangeClass, vector_3d* targetPoint) {
  return float(attackChanceExact(target, aimLocation, weapon, modifiers, rangeClass, targetPoint));
}

// MCX.EXE 2.99.7.2601 @ 0x0067e450 ?calcHitLocation@BattleMech@@UAEJPAVGameObject@@JJJ@Z (BattleMech::calcHitLocation)
// FIX (A): a source past MechHitSectionTable's 5 is section 0 (the original reads the table after it); no actor, no
// state checked.
int32_t BattleMech::calcHitLocation(GameObject* attacker, int32_t, int32_t attackSource, int32_t) {
  int32_t section = attackSource >= 0 && attackSource < 5 ? MechHitSectionTable[attackSource] : 0;
  double facing;
  if (attacker != nullptr)
    facing = double(relFacingTo(attacker->getPosition(), -1));  // 0x67e486
  else
    facing = double(RandomNumber(360) - 180);  // 0x67e493
  int32_t side;
  const bool unordered = std::isnan(facing);
  if (!(unordered || facing < -45.0) && !(facing > 45.0))
    side = 0;
  else if (!(unordered || facing <= -135.0) && facing < -45.0)
    side = 2;
  else if (!(unordered || facing <= 45.0) && facing < 135.0)
    side = 3;
  else
    side = 1;
  if (attackSource == 3) {  // 0x67e511
    auto* actor = static_cast<MechActor*>(getAppearance());
    if (actor != nullptr && actor->state == 7) {
      side = 0;
      section = 1;
    }
    actor = static_cast<MechActor*>(getAppearance());
    if (actor != nullptr && actor->state == 8) {
      side = 1;
      section = 1;
    }
  }
  int32_t roll = RandomNumber(100);  // 0x67e547
  const int8_t* const row = MechHitLocationTable[side + 4 * section];
  int32_t location = 0;
  for (; location < 11; location++) {
    if (roll < row[location]) break;
    roll -= row[location];
  }
  return location;
}

namespace {
const char* const mechBadChunk = " Mech.fireWeapon: Bad WeaponFireChunk (save wfchunk.dbg file now) ";  // 0x7913e8

// 0x6804d0 to 0x680509, 0x681073, 0x681bd6, 0x68233b.
void damageRoundAssert(float damage) {
  const double rounded = double(crt_ftol(double(damage) * 4.0)) * 0.25;
  Assert(std::isnan(damage) || double(damage) == rounded, 0, " WeaponHitChunk.build: damage round error ");
}

// 0x6801e8 to 0x680224, 0x680287 to 0x6802c3. FIX (A): no pilot.
void addSkillPoints(MechWarrior* pilot, bool insideSphere, int32_t counter, float points) {
  if (pilot == nullptr) return;
  if (insideSphere) {
    int32_t count;
    std::memcpy(&count, pilot->field6c + counter, 4);
    count++;
    std::memcpy(pilot->field6c + counter, &count, 4);
    pilot->skillPoints[3] = float(double(points) + double(pilot->skillPoints[3]));
  } else {
    pilot->skillPoints[3] = float(double(points) * double(0.1f) + double(pilot->skillPoints[3]));
  }
}

// 0x680729 to 0x6807eb, 0x680c93, 0x6812a7, 0x6816ba, 0x681aa2, 0x681e86, 0x682220, 0x6824a9. FIX (A): no map, or a
// point off it.
void setOffMine(vector_3d& at) {
  if (GameMap == nullptr || GameMap->map == nullptr) return;
  int32_t row = 0, col = 0, cellRow = 0, cellCol = 0;
  GameMap->worldToMapPos(at, row, col, cellRow, cellCol);
  MapTile* tile = GameMap->tileAt(row, col);
  if (tile == nullptr) return;
  if ((tile->word1 & 0x1800) != 0x1000 && (tile->word1 & 0x6000) != 0x4000) return;
  CreateExplosion(MineExplosion, at, MineSplashDamage, float(double(worldUnitsPerMeter) * double(MineSplashRange)));
  tile = GameMap->tileAt(row, col);
  if (tile == nullptr) return;
  tile->word1 |= 0x1800;
  tile->word1 |= 0x6000;
}

// 0x681a5b to 0x681a7e. FIX (A): no weaponList, none counted.
bool weaponListFull() {
  if (weaponList == nullptr) return false;
  int32_t count = 0;
  for (BaseObject* o = weaponList->head; o != nullptr; o = o->queueNext) count++;
  return count >= 200;
}

int32_t clampedMissiles(double half, int32_t numMissiles) {
  int32_t n = crt_ftol(half);
  if (n < 1) n = 1;
  if (n > numMissiles) n = numMissiles;
  return n;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x0067ff00 ?fireWeapon@BattleMech@@UAEJPAVGameObject@@MJJJPAVvector_3d@@@Z (BattleMech::fireWeapon)
// FIX (A): no pilot (0x6801fd, 0x68098a), no target pilot (0x680316) and the lists, scenario and land the end reads
// are guarded (the original reads and writes through 0); a weapon outside the inventory is not ready.
int32_t BattleMech::fireWeapon(GameObject* target, float, int32_t weapon, int32_t attackType, int32_t aimLocation,
                               vector_3d* targetPoint) {
  if (status == 5 || status == 4 || status == 1 || status == 2) return 1;  // 0x67ff11
  if (getBodyState() == 0) return 1;  // 0x67ff37
  if (getBodyState() == 7) return 1;
  if (getBodyState() == 8) return 1;
  if (isWeaponReady(weapon) == 0) return 3;  // 0x67ff73
  float distance;
  if (target != nullptr) {
    if (target->objectClass == 0x1c &&
        double(static_cast<CameraDrone*>(target)->startTime) + 2.0 > double(events.scenarioTime))
      return 4;  // 0x67ff9c
    if (target->isDestroyed() != 0) return 4;  // 0x67ffc9
    if (lineOfSight(target) == 0) return 4;  // 0x67ffe6
    distance = distanceFrom(target->getPosition());  // 0x680014
  } else {
    if (targetPoint == nullptr) return 4;
    if (lineOfSight(*targetPoint) == 0) return 4;  // 0x680049
    distance = distanceFrom(*targetPoint);  // 0x680069
  }
  const int32_t inRange = weaponInRange(weapon, distance);  // 0x68007b
  if (!networkClient() && inRange == 0) return 4;  // 0x680081
  const uint8_t masterId = inventory[weapon].masterId;
  const MasterComponent& master = MasterComponentList[masterId];
  if (master.weapon.missileType != 2 && master.weapon.missileType != 1 && master.weapon.missileType != 3) {  // 0x6800d0
    if (target != nullptr) {
      if (lineOfFire(target) == 0) return 4;  // 0x6800e9
    } else {
      if (targetPoint == nullptr) return 4;
      if (lineOfFire(*targetPoint) == 0) return 4;  // 0x680124
    }
  }
  const int32_t shots = getWeaponShots(weapon);  // 0x680141
  if (shots == 0) return 4;
  float facing = 0.0f;
  if (target != nullptr) facing = target->relFacingTo(position, -1);  // 0x680180
  const int32_t streak = master.weapon.flags & 1;  // 0x6801aa
  int32_t rangeClass;
  int32_t chance = crt_ftol(attackChanceExact(target, aimLocation, weapon, 0.0f, &rangeClass, targetPoint));  // 0x6801c9
  const int32_t roll = RandomNumber(100);  // 0x6801d9
  if (target != nullptr) addSkillPoints(pilot, target->getAlignment() == -1, 0x1c, SkillTry[3]);  // 0x6801ec, +0x88
  if (aimLocation != -1) {  // 0x68022a
    const vector_3d v = getVelocity();
    const double speed = std::sqrt((double(v.x) * double(v.x) + double(v.y) * double(v.y)) + double(v.z) * double(v.z));
    if (speed > 0.0) chance = 0;  // 0x68025e
  }
  int32_t hitLocation = -2;  // 0x680274
  if (target != nullptr && roll < chance) {
    addSkillPoints(pilot, target->getAlignment() == -1, 0x3c, SkillSuccess[3]);  // 0x68028b, +0xa8
    if (aimLocation != -1) hitLocation = aimLocation;  // 0x6802c9
  }
  MechWarrior* targetPilot = nullptr;
  if (target != nullptr) {
    const int32_t cls = target->objectClass;
    if (cls == 2 || cls == 3 || cls == 4 || cls == 8) {
      targetPilot = target->getPilot();  // 0x6802fd
      if (targetPilot != nullptr) targetPilot->updateAttackerStatus(uint32_t(partId), events.scenarioTime);
    }
  }
  startWeaponRecycle(weapon);  // 0x680320
  const bool server = inNetworkGame() && isNetworkServer();
  const int32_t index = weapon - numOther;
  if (roll < chance) {  // 0x68032c
    if (shots != 9999) deductWeaponShot(weapon, 1);  // 0x680344
    const MoverInventoryItem& item = inventory[weapon];
    _WeaponShotInfo shot;
    if (master.form == 9) {  // 0x68036b
      const int32_t numMissiles = master.weapon.numMissiles;
      const int32_t missiles =
          streak != 0 ? numMissiles : clampedMissiles((double(numMissiles) + 1.0) * 0.5, numMissiles);  // 0x680394
      int32_t shotDown = 0, count = missiles;
      if (target != nullptr) {
        count = target->fireAntiMissileSystem(missiles, shotDown);  // 0x6803de
        if (shotDown > 0) target->reduceAntiMissileAmmo(shotDown);  // 0x6803f0
      }
      const uint32_t ownerSpot = uint32_t(bodyPartOf(this, item.field14));  // 0x680413
      int32_t bodyPart = 0;
      if (count > 0) {  // 0x680433
        if (target != nullptr) {
          if (aimLocation == -1) hitLocation = target->calcHitLocation(this, weapon, 0, attackType);  // 0x68044f
          if (target->objectClass == 2) bodyPart = bodyPartOf(target, hitLocation);  // 0x680469
        } else {
          hitLocation = -1;
        }
        Assert(hitLocation != -2, 0, " Mech.FireWeapon: Bad Hit Location ");  // 0x68048e
        shot.init(this, masterId, float(double(master.weapon.damage) * double(count)), hitLocation, facing);  // 0x6804cb
        damageRoundAssert(shot.damage);
        if (server) {
          WeaponFireChunk chunk;
          chunk.init();
          buildFireTarget(chunk, target, targetPoint, index, facing, missiles, count, shotDown, hitLocation);
          recordFireChunk(this, chunk, target, mechBadChunk);  // 0x680642 to 0x6806f8
        }
        GameObject* fx = makeWeaponFx(master);  // 0x680714
        if (fx == nullptr) {
          if (targetPoint != nullptr) setOffMine(*targetPoint);
        } else {
          addBulletShot(fx, shot);
          if (target != nullptr) {
            connectWeaponFx(fx, this, target, bodyPart, shot, ownerSpot);  // 0x6807f0 to 0x680914
          } else {
            connectMissedFx(fx, this, *targetPoint, &shot, ownerSpot);  // 0x68097b, 0x6809b2, 0x6809dc
            if (pilot != nullptr) pilot->clearCurTacOrder(1, 0);
          }
          listWeaponFx(fx);  // 0x68143c
        }
      }
    } else {
      if (target != nullptr) {
        if (aimLocation == -1) hitLocation = target->calcHitLocation(this, weapon, 0, attackType);  // 0x680a0b
      } else {
        hitLocation = -1;
      }
      Assert(hitLocation != -2, 1, " Mech.FireWeapon: Bad Hit Location ");  // 0x680a2f
      shot.init(this, masterId, master.weapon.damage, hitLocation, facing);  // 0x680a69
      if (server) {
        WeaponFireChunk chunk;
        chunk.init();
        buildFireTarget(chunk, target, targetPoint, index, facing, 0, 0, 0, hitLocation);
        recordFireChunk(this, chunk, target, mechBadChunk);  // 0x680b93 to 0x680c3e
      }
      GameObject* fx = makeWeaponFx(master);  // 0x680c7e
      if (fx == nullptr) {
        if (targetPoint != nullptr) setOffMine(*targetPoint);
      } else {
        const uint32_t ownerSpot = uint32_t(bodyPartOf(this, item.field14));  // 0x680d64
        int32_t bodyPart = 0;
        if (target != nullptr && target->objectClass == 2) bodyPart = bodyPartOf(target, hitLocation);  // 0x680d8b
        addBulletShot(fx, shot);
        if (target != nullptr)
          connectWeaponFx(fx, this, target, bodyPart, shot, ownerSpot);  // 0x680da8 to 0x680ec1
        else
          connectMissedFx(fx, this, *targetPoint, &shot, ownerSpot);  // 0x680f2e, 0x680f53, 0x680f6b
        listWeaponFx(fx);  // 0x680f70
      }
      if (target == nullptr && pilot != nullptr) pilot->clearCurTacOrder(1, 0);  // 0x680f91
    }
  } else if (streak == 0) {  // 0x680fac
    if (shots != 9999) deductWeaponShot(weapon, 1);  // 0x680fc7
    const MoverInventoryItem& item = inventory[weapon];
    _WeaponShotInfo shot;
    vector_3d at;
    int32_t count = 0;
    if (master.form == 9) {  // 0x680ff5
      const int32_t numMissiles = master.weapon.numMissiles;
      count = clampedMissiles(double(numMissiles) * 0.5 + 0.5, numMissiles);  // 0x681004
      if (count <= 0) {
        finishFire(this, targetPilot);
        return 0;
      }
      shot.init(this, masterId, float(double(master.weapon.damage) * double(count)), -1, facing);  // 0x68106e
      damageRoundAssert(shot.damage);
      at = missPoint(target, targetPoint, true);  // 0x6810ba to 0x681164
    } else {
      shot.init(this, masterId, master.weapon.damage, -1, facing);  // 0x681485
      at = missPoint(target, targetPoint, false);  // 0x68148a to 0x681541
    }
    if (server) {
      WeaponFireChunk chunk;
      chunk.init();
      chunk.buildLocationTarget(at, index, 0, count);  // 0x6811d6, 0x6815dd
      recordFireChunk(this, chunk, target, mechBadChunk);
    }
    GameObject* fx = makeWeaponFx(master);  // 0x681292, 0x6816a5
    if (fx == nullptr) {
      setOffMine(at);
    } else {
      const uint32_t ownerSpot = uint32_t(bodyPartOf(this, item.field14));  // 0x681374, 0x681776
      addBulletShot(fx, shot);
      connectMissedFx(fx, this, at, &shot, ownerSpot);  // 0x6813f3, 0x681418, 0x681437, 0x681801 to 0x68183f
      listWeaponFx(fx);
    }
  }
  finishFire(this, targetPilot);  // 0x681865
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00681970 ?handleWeaponFire@BattleMech@@UAEJJPAVGameObject@@PAVvector_3d@@HMJJJJ@Z (BattleMech::handleWeaponFire)
// FIX (A): no target for the anti-missile ammo (0x681a1d), no point for a shot with no target (0x681d67, 0x6823bc),
// no pilot (0x681dc5) and no target pilot (0x682680) are guarded (the original reads and writes through 0).
int32_t BattleMech::handleWeaponFire(int32_t weapon, GameObject* target, vector_3d* targetPoint, int hit,
                                     float entryAngle, int32_t numMissiles, int32_t numMissilesHit,
                                     int32_t numAntiMissiles, int32_t hitLocation) {
  const int32_t shots = getWeaponShots(weapon);  // 0x681981
  startWeaponRecycle(weapon);  // 0x68198f
  const MoverInventoryItem& item = inventory[weapon];
  const uint8_t masterId = item.masterId;
  const MasterComponent& master = MasterComponentList[masterId];
  const int32_t streak = master.weapon.flags & 1;  // 0x6819bb
  _WeaponShotInfo shot;
  if (hit != 0) {  // 0x6819c8
    if (shots != 9999) deductWeaponShot(weapon, 1);  // 0x6819e0
    if (master.form == 9) {  // 0x681a05
      if (numAntiMissiles > 0 && target != nullptr) target->reduceAntiMissileAmmo(numAntiMissiles);  // 0x681a1d
      const uint32_t ownerSpot = uint32_t(bodyPartOf(this, item.field14));  // 0x681a2f
      if (numMissilesHit > 0) {  // 0x681a55
        GameObject* fx = weaponListFull() ? nullptr : makeWeaponFx(master);  // 0x681a90
        if (fx == nullptr) {
          if (targetPoint != nullptr) setOffMine(*targetPoint);
        } else {
          Assert(hitLocation != -2, uint32_t(TargetRolo), " Mech.handleWeaponFire: Bad Hit Location ");  // 0x681b7b
          int32_t bodyPart = 0;
          if (target != nullptr && target->objectClass == 2) bodyPart = bodyPartOf(target, hitLocation);  // 0x681b9e
          shot.init(this, masterId, float(double(master.weapon.damage) * double(numMissilesHit)), hitLocation,
                    entryAngle);  // 0x681bd1
          damageRoundAssert(shot.damage);
          addBulletShot(fx, shot);
          if (target != nullptr) {
            connectWeaponFx(fx, this, target, bodyPart, shot, ownerSpot);  // 0x681c22 to 0x681d25
          } else if (targetPoint != nullptr) {
            connectMissedFx(fx, this, *targetPoint, &shot, ownerSpot);  // 0x681d79, 0x681d9e, 0x681db6
            if (pilot != nullptr) pilot->clearCurTacOrder(1, 0);  // 0x681dc5
          }
          listWeaponFx(fx);  // 0x681dca
        }
      }
    } else {
      shot.init(this, masterId, master.weapon.damage, hitLocation, entryAngle);  // 0x681e15
      GameObject* fx = weaponListFull() ? nullptr : makeWeaponFx(master);  // 0x681e71
      if (fx == nullptr) {
        if (targetPoint != nullptr) setOffMine(*targetPoint);
      } else {
        const uint32_t ownerSpot = uint32_t(bodyPartOf(this, item.field14));  // 0x681f57
        int32_t bodyPart = 0;
        if (target != nullptr && target->objectClass == 2) bodyPart = bodyPartOf(target, hitLocation);  // 0x681f87
        addBulletShot(fx, shot);
        if (target != nullptr) {
          connectWeaponFx(fx, this, target, bodyPart, shot, ownerSpot);  // 0x681f9b to 0x6820b4
        } else if (targetPoint != nullptr) {
          connectMissedFx(fx, this, *targetPoint, &shot, ownerSpot);  // 0x68210c, 0x68211b
          if (pilot != nullptr) pilot->clearCurTacOrder(1, 0);  // 0x681dc5
        }
        listWeaponFx(fx);
      }
    }
  } else {  // 0x682120
    Assert(target == nullptr, 0, " Mech.handleWeaponFire: target should be NULL with network miss! ");  // 0x682134
    Assert(targetPoint != nullptr, 0, " Mech.handleWeaponFire: MUST have targetpoint with network miss! ");
    if (streak != 0) {  // 0x682158
      CurMoverWeaponFireChunk.unpack(this);
      DebugWeaponFireChunk(&CurMoverWeaponFireChunk, nullptr, this);  // 0x68216f
      Assert(0, 0, " Mech.handleWeaponFire: streaks shouldn't miss! ");  // 0x68217f
    }
    if (shots != 9999) deductWeaponShot(weapon, 1);  // 0x682197
    if (master.form == 9) {  // 0x6821be
      if (numMissiles != 0) {  // 0x6821ca
        GameObject* fx = weaponListFull() ? nullptr : makeWeaponFx(master);  // 0x68220e
        if (fx == nullptr) {
          if (targetPoint != nullptr) setOffMine(*targetPoint);
        } else if (targetPoint != nullptr) {
          const uint32_t ownerSpot = uint32_t(bodyPartOf(this, item.field14));  // 0x6822f8
          shot.init(this, masterId, float(double(master.weapon.damage) * double(numMissiles)), -1,
                    entryAngle);  // 0x682336
          damageRoundAssert(shot.damage);
          addBulletShot(fx, shot);
          connectMissedFx(fx, this, *targetPoint, &shot, ownerSpot);  // 0x6823ce, 0x6823f6, 0x682411
          listWeaponFx(fx);
        }
      }
    } else {
      shot.init(this, masterId, master.weapon.damage, -1, entryAngle);  // 0x682439
      GameObject* fx = weaponListFull() ? nullptr : makeWeaponFx(master);  // 0x682494
      if (fx == nullptr) {
        if (targetPoint != nullptr) setOffMine(*targetPoint);
      } else if (targetPoint != nullptr) {
        const uint32_t ownerSpot = uint32_t(bodyPartOf(this, item.field14));  // 0x682569
        addBulletShot(fx, shot);
        connectMissedFx(fx, this, *targetPoint, &shot, ownerSpot);  // 0x6825e7, 0x682609, 0x682625
        listWeaponFx(fx);
      }
    }
  }
  if (target != nullptr) {  // 0x68264b
    const int32_t cls = target->objectClass;
    if (cls == 2 || cls == 3 || cls == 4 || cls == 8) {
      MechWarrior* const theirs = target->getPilot();  // 0x68266b
      if (theirs != nullptr) {
        theirs->updateAttackerStatus(uint32_t(partId), events.scenarioTime);  // 0x682680
        theirs->triggerAlarm(0, uint32_t(partId));  // 0x68268a
      }
    }
  }
  finishFire(this, nullptr);  // 0x68268f
  return 0;
}


// ---- Damage. docs/mechs.md, "Damage, criticals and ejection".

namespace {

constexpr int32_t kArmorLocations = 11;

bool isMoverClass(const GameObject* object) {
  const int32_t cls = object->objectClass;
  return cls == 2 || cls == 3 || cls == 4 || cls == 8;
}

// 0x67fb94, 0x67fd1c, 0x67fdd9: the rest of a hit passed on, sent on by a network game's server, dropped by a client.
void passHitOn(BattleMech* mech, _WeaponShotInfo* rest) {
  if (networkGame()) {
    if (isNetworkServer()) mech->handleWeaponHit(rest, 1);
  } else {
    mech->handleWeaponHit(rest, 0);
  }
}

// 0x67fc83, 0x67fd71: the rear plate behind a body location (the center torso's for the head and center torso).
int32_t rearPlate(int32_t bodyLocation) {
  if (bodyLocation < 2 || bodyLocation > 7) return 8;
  return (bodyLocation & 1) == 0 ? 9 : 10;
}

}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00676910 ?relViewFacingTo@BattleMech@@UAEMVvector_3d@@@Z (BattleMech::relViewFacingTo)
float BattleMech::relViewFacingTo(vector_3d goal) { return relFacingTo(goal, 1); }

// MCX.EXE 2.99.7.2601 @ 0x0067f900 ?weaponLocked@BattleMech@@UAEMJVvector_3d@@@Z (BattleMech::weaponLocked)
float BattleMech::weaponLocked(int32_t weapon, vector_3d goal) { return relFacingTo(goal, inventory[weapon].field14); }

// MCX.EXE 2.99.7.2601 @ 0x00682e10 ?isWeaponWorking@BattleMech@@UAEHJ@Z (BattleMech::isWeaponWorking)
int32_t BattleMech::isWeaponWorking(int32_t itemIndex) {
  if (inventory[itemIndex].broken != 0) return 0;
  return getWeaponShots(itemIndex) != 0 ? 1 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00682e50 ?getTotalEffectiveness@BattleMech@@UAEMXZ (BattleMech::getTotalEffectiveness)
// FIX (A): no pilot reads as unwounded (0x682fb9 reads through null). docs/fixes.md.
float BattleMech::getTotalEffectiveness() {
  static const float kWounds[7] = {1.0f, 0.95f, 0.85f, 0.75f, 0.5f, 0.3f, 0.0f};
  const float weapons = float(double(weaponEffectiveness) / double(maxWeaponEffectiveness));
  float effectiveness = 0.0f;
  if (isDestroyed() == 0 && isDisabled() == 0) {
    const auto* a = static_cast<const MoverArmorLocation*>(armor);
    const float head = float(double(a[0].cur) / double(a[0].max) * 0.6 + 0.4);
    double centerCur = a[1].cur, centerMax = a[1].max;
    if (a[1].cur > a[8].cur) centerCur = a[8].cur, centerMax = a[8].max;  // 0x682ebc
    const float arms = float((double(a[5].cur) + double(a[4].cur)) / double(int32_t(a[5].max) + int32_t(a[4].max)));
    const double sides = (double(a[10].cur) + double(a[9].cur) + double(a[3].cur) + double(a[2].cur)) /
                         double(int32_t(a[9].max) + a[10].max + a[3].max + a[2].max);
    const double torso = sides * 0.25 + 0.75;
    const double center = (centerCur / centerMax + 1.0) * 0.5;
    effectiveness = float(torso * center * (double(arms) * 0.4 + 0.6) * (double(arms) * 0.25 + 0.75) * double(head));
  }
  int32_t wounded = 0;
  if (MechWarrior* crew = getPilot()) wounded = int16_t(crt_ftol(std::floor(double(crew->wounds))));
  if (uint32_t(wounded) > 6) wounded = 6;
  return float(double(kWounds[wounded]) * double(effectiveness) * double(weapons));
}

// MCX.EXE 2.99.7.2601 @ 0x00678660 ?pilotingCheck@BattleMech@@UAEXKM@Z (BattleMech::pilotingCheck)
// FIX (A): no pilot, no check (0x67876c reads through null). docs/fixes.md.
void BattleMech::pilotingCheck(uint32_t flags, float) {
  if (networkClient()) return;
  if (field1a8 != 0) return;
  double roll = double(RandomNumber(100));
  if ((flags & 2) != 0) roll += 20.0;
  const auto gone = [](float structure) { return structure == 0.0f || std::isnan(structure); };  // 0x6786be: C3
  if (gone(body[7].curStructure) || gone(body[6].curStructure)) roll += 100.0;
  const MoverInventoryItem& gyroItem = inventory[gyro];
  if (gyroItem.health == 0)
    roll += 100.0;
  else if (int32_t(gyroItem.health) < MasterComponentList[gyroItem.masterId].health)
    roll += 30.0;
  if (inventory[legActuator[0]].health == 0) roll += 10.0;
  if (inventory[legActuator[1]].health == 0) roll += 10.0;
  MechWarrior* crew = pilot;
  if (crew == nullptr) return;
  const int32_t skill = (flags & 1) != 0 ? 1 : 0;
  const int32_t target = skill == 1 ? int32_t(crew->skills[1]) + PilotJumpMod : int32_t(crew->skills[0]);
  const int32_t failed = roll < double(target) ? 0 : 1;
  field1a8 = failed;
  const double tried = double(SkillTry[skill]) + double(crew->skillPoints[skill]);
  crew->skillPoints[skill] = float(tried);
  if (failed == 0) crew->skillPoints[skill] = float(tried + double(SkillSuccess[skill]));
}

// MCX.EXE 2.99.7.2601 @ 0x0067e580 ?transferHitLocation@BattleMech@@QAEJJ@Z (BattleMech::transferHitLocation)
// FIX (A): a location outside the table answers -1, no hit (the original reads the bytes after it). docs/fixes.md.
int32_t BattleMech::transferHitLocation(int32_t location) {
  if (location < 0 || location >= 8) {
    crt_assert("(hitLocation >= 0) && (hitLocation < NUM_MECH_BODY_LOCATIONS)", "L:\\mcx\\Object\\Mech.cpp", 0x1879);
    return -1;
  }
  return MechTransferHitTable[location];
}

// MCX.EXE 2.99.7.2601 @ 0x0067e6a0 ?handleEjection@BattleMech@@UAEHXZ (BattleMech::handleEjection)
// FIX (A): no home team counts as an enemy (0x67e7c4 reads through null). docs/fixes.md.
int32_t BattleMech::handleEjection() {
  if (pilot == nullptr) return 1;
  if (pilot->field34 != 0 && pilot->field34 != 1) return 1;
  getPilot()->eject();
  field790 = 1;
  destroyBodyLocation(0);
  if (GameObject* chute = createObject(0x1e4)) {
    const uint32_t hotSpot = static_cast<BattleMechType*>(objectType)->numWeapons + 1;
    vector_3d at = getPositionFromHS(hotSpot);
    chute->setPosition(at);
    at.x = float(double(at.x) - 1000.0);
    at.y = float(double(at.y) + 1000.0);
    at.z = float(double(at.z) + 300.0);
    static_cast<ProjectileLaser*>(chute)->connect(this, at, nullptr, int32_t(hotSpot));
    addToFirstList(chute);
  }
  disable(3);
  interfaceRemoveMech(partId);  // 0x6d05f0
  if (homeTeam != nullptr && alignment == homeTeam->alignment)
    friendlyDestroyed = 1;
  else
    enemyDestroyed = 1;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0067e800 ?hitInventoryItem@BattleMech@@UAEHJH@Z (BattleMech::hitInventoryItem)
// FIX (A): an item outside the inventory is not hit; a CASE item placed nowhere marks no location; a missing pilot
// or a non-mover attacker prints "(null)" and "???" (the original reads through them). docs/fixes.md.
int32_t BattleMech::hitInventoryItem(int32_t itemIndex, int noEffects) {
  if (itemIndex < 0 || itemIndex >= numOther + numWeapons + numAmmos) return 0;
  MoverInventoryItem& item = inventory[itemIndex];
  --item.health;
  const uint8_t masterId = item.masterId;
  const uint32_t where = item.field14;
  if (GameSystemWindow != nullptr && noEffects == 0 && where <= 7) {
    static const char* const kNames[8] = {"HEAD", "CTORSO", "LTORSO", "RTORSO", "LARM", "RARM", "LLEG", "RLEG"};
    const auto* a = static_cast<const MoverArmorLocation*>(armor);
    bool intact;
    switch (where) {  // 0x67e89a
      case 1: intact = a[1].cur > 0.0f && a[8].cur > 0.0f; break;
      case 2: intact = a[2].cur > 0.0f && a[9].cur > 0.0f; break;
      case 3: intact = a[3].cur > 0.0f && a[10].cur > 0.0f; break;
      default: intact = a[where].cur > 0.0f; break;
    }
    if (intact) {
      char line[212];
      GameSystemWindow->print(const_cast<char*>(""));
      GameSystemWindow->print(const_cast<char*>("***********************************"));
      const char* crewName = pilot != nullptr ? pilot->name : nullptr;
      std::snprintf(line, sizeof line, "INTERNAL COMPONENT HIT: %s (%s)", ifaceName ? ifaceName : "(null)",
                    crewName ? crewName : "(null)");
      GameSystemWindow->print(line);
      const char* by = "???";
      if (BadGuy != nullptr) {
        const char* name = isMoverClass(BadGuy) ? static_cast<Mover*>(BadGuy)->ifaceName : "???";
        by = name != nullptr ? name : "(null)";
      }
      std::snprintf(line, sizeof line, "%s in %s by %s", MasterComponentList[masterId].name, kNames[where], by);
      GameSystemWindow->print(line);
    }
  }
  const int32_t form = MasterComponentList[masterId].form;
  if (form == COMPONENT_FORM_ACTUATOR || form == COMPONENT_FORM_GYROSCOPE) pilotingCheck(0, 0.0f);
  if (getInventoryDamage(itemIndex) == MasterComponentList[masterId].disableLevel) {
    item.broken = 1;
    uint32_t hotSpot = 1;
    switch (form) {  // 0x67ea71
      case COMPONENT_FORM_SIMPLE:
      case COMPONENT_FORM_COCKPIT: hotSpot = 2; break;
      case COMPONENT_FORM_SENSOR:
        if (sensor != nullptr) sensor->disable();
        break;
      case COMPONENT_FORM_ACTUATOR: hotSpot = 0; break;
      case COMPONENT_FORM_ENGINE:
        field170 = float(double(events.scenarioTime) + 5.0);
        disable(1);
        break;
      case COMPONENT_FORM_WEAPON:
      case COMPONENT_FORM_WEAPON_ENERGY:
      case COMPONENT_FORM_WEAPON_BALLISTIC:
      case COMPONENT_FORM_WEAPON_MISSILE:
        calcWeaponEffectiveness(0);
        if (uint32_t(itemIndex) == longRangeWeapon || uint32_t(itemIndex) == shortRangeWeapon) calcLongestRangeWeapon();
        calcOptimalRange(nullptr);
        hotSpot = 0;
        break;
      case COMPONENT_FORM_CASE:
        if (where < 8) caseOf(body[where]) = 0;
        break;
      case COMPONENT_FORM_ECM:
        team->removeECM(ecm);
        ecm = nullptr;
        break;
      case COMPONENT_FORM_JAMMER:
        team->removeJammer(jammer);
        jammer = nullptr;
        break;
      default: break;
    }
    if (noEffects == 0) {
      if (useSound != 0 && soundSystem != nullptr) soundSystem->playDigitalSample(0x13, 1, this, 0, 0);
      const uint32_t weaponSpots = static_cast<BattleMechType*>(objectType)->numWeapons;
      if (GameObject* sparks = createObject(0x3f)) {
        sparks->setPosition(getPositionFromHS(weaponSpots + hotSpot));
        addToFirstList(sparks);
      }
      for (int32_t i = 0; i < 4; ++i) {
        if (smoke[i] != nullptr) continue;
        smoke[i] = createObject(0x1c2);
        smokeHotSpot[i] = uint32_t(RandomNumber(int32_t(weaponSpots)));
        smokeTime[i] = 15.0f;
        break;
      }
    }
  }
  if (inventory[itemIndex].health == 0) {
    switch (form) {  // 0x67ec42
      case COMPONENT_FORM_COCKPIT:
        if (pilot != nullptr) pilot->injure(6.0f, 0);
        break;
      case COMPONENT_FORM_ACTUATOR:
        if (where == 6 || where == 7) pilotingCheck(0, 100.0f);
        break;
      case COMPONENT_FORM_AMMO: ammoExplosion(itemIndex); break;
      default: break;
    }
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0067ed10 ?destroyBodyLocation@BattleMech@@UAEXJ@Z (BattleMech::destroyBodyLocation)
// FIX (A): no pilot, no alarm (0x67ee0f calls through null). docs/fixes.md.
void BattleMech::destroyBodyLocation(int32_t location) {
  MoverBodyLocation& part = body[location];
  if (part.state == 2) return;
  part.curStructure = 0.0f;
  part.state = 2;
  if (location == 6 || location == 7) {
    calcLegStatus();
    pilotingCheck(0, 100.0f);
  } else if (location == 1) {
    calcTorsoStatus();
  }
  for (int32_t i = 0; i < NumLocationCriticalSpaces[location]; ++i) {
    MechCriticalSpace& space = static_cast<MechCriticalSpace*>(body[location].data)[i];
    if (space.field04 != 0 || space.item == 0xff) continue;
    space.field04 = 1;
    hitInventoryItem(space.item, 0);
  }
  switch (location) {
    case 1: {
      const float now = events.scenarioTime;
      bool disableIt;
      if (!(now > field8c4))  // 0x67edca
        disableIt = false;
      else if (!(field170 > -1.0f))  // 0x67eddd
        disableIt = true;
      else
        disableIt = now > field170;  // 0x67edf0
      if (disableIt) {
        disable(0);
      } else {
        if (pilot != nullptr) pilot->handleAlarm(6, 0);
        objectType->handleDestruction(this, nullptr);
      }
      break;
    }
    case 3: destroyBodyLocation(5); break;
    case 2: destroyBodyLocation(4); break;
    case 4: field8d0 = 1; break;
    case 5: field8d4 = 1; break;
    default: break;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0067ee80 ?calcCriticalHit@BattleMech@@UAEXJ@Z (BattleMech::calcCriticalHit)
// FIX (A): a roll that runs past the location's spaces hits nothing (0x67effd writes past them). docs/fixes.md.
void BattleMech::calcCriticalHit(int32_t location) {
  if (networkClient()) return;
  if (spacesUsed(body[location]) == 0) return;
  const int32_t where = MechArmorToBodyLocation[location];
  const int32_t spaces = NumLocationCriticalSpaces[where];
  const int32_t roll = RandomNumber(100);
  int32_t hits;
  if (roll < CriticalHitTable[0]) return;
  if (roll < CriticalHitTable[1]) {
    hits = 1;
  } else if (roll < CriticalHitTable[2]) {
    hits = 2;
  } else if (where >= 1 && where <= 3) {
    hits = 3;
  } else {
    destroyBodyLocation(where);
    if (networkGame()) addCriticalHitChunk(0, where, 0xf);
    return;
  }
  for (; hits != 0; --hits) {
    MoverBodyLocation& part = body[where];
    auto* slots = static_cast<MechCriticalSpace*>(part.data);
    int32_t pick = RandomNumber(spacesUsed(part));
    int32_t i = 0;
    for (; i < spaces; ++i) {
      const uint8_t held = slots[i].item;
      const int32_t size = held == 0xff ? 0 : MasterComponentList[inventory[held].masterId].size;
      if (pick < size) break;
      pick -= size;
    }
    Assert(where >= 0 && where <= 7, uint32_t(where), " Bad bodyLocation in CriticalHit ");
    Assert(i >= 0 && i < spaces, uint32_t(i), " Bad Critical Hit Space ");
    if (i >= spaces) continue;
    slots[i].field04 = 1;
    hitInventoryItem(slots[i].item, 0);
    if (networkGame()) addCriticalHitChunk(0, where, i);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0067f080 ?handleCriticalHit@BattleMech@@UAEXJJ@Z (BattleMech::handleCriticalHit)
// FIX (A): a location or space outside the mech's (a network chunk's) does nothing. docs/fixes.md.
void BattleMech::handleCriticalHit(int32_t location, int32_t critical) {
  if (location < 0 || location > 7) return;
  if (critical == 0xf) {
    destroyBodyLocation(location);
    return;
  }
  if (critical < 0 || critical >= NumLocationCriticalSpaces[location]) return;
  hitInventoryItem(static_cast<MechCriticalSpace*>(body[location].data)[critical].item, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x0067f810 ?injureBodyLocation@BattleMech@@UAEHJM@Z (BattleMech::injureBodyLocation)
int32_t BattleMech::injureBodyLocation(int32_t location, float damage) {
  MoverBodyLocation& part = body[location];
  if (location == 1 && (field8c4 < 0.0f || std::isnan(field8c4))) field8c4 = events.scenarioTime;  // 0x67f839: C0
  if (damage > part.curStructure)
    part.curStructure = 0.0f;
  else
    part.curStructure = float(double(part.curStructure) - double(damage));
  if (!(part.curStructure > 0.0f)) {
    destroyBodyLocation(location);
    return 1;
  }
  part.state = double(part.curStructure) / double(part.maxStructure) > 0.5 ? 0 : 1;
  if (location == 6 || location == 7)
    calcLegStatus();
  else if (location == 1)
    calcTorsoStatus();
  calcCriticalHit(location);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0067f940 ?handleWeaponHit@BattleMech@@UAEJPAU_WeaponShotInfo@@H@Z (BattleMech::handleWeaponHit)
// FIX (A): no pilot, none is asked or told; a hit location outside the armor, or a part outside the master list,
// does nothing past the damage tallies (the original reads past the tables). docs/fixes.md.
int32_t BattleMech::handleWeaponHit(_WeaponShotInfo* shot, int32_t addChunk) {
  if (!networkGame() && events.CantTouchThis != 0 && pilot != nullptr && pilot->onHomeTeam() != 0) return 0;
  if (shot == nullptr) return 0;
  if (addChunk != 0) sendWeaponHitChunk(this, shot, 0);
  BadGuy = shot->attacker;
  if (!(shot->damage > 0.0f)) return 0;
  const int32_t location = shot->hitLocation;
  if (location == -1) return 0;
  if (isDestroyed() != 0) return 0;
  const _WeaponShotInfo saved = *shot;
  const int32_t wasDisabled = isDisabled();
  int32_t internal = shot->masterId == -4 ? 1 : 0;
  if (shot->masterId > 0) {
    if (shot->masterId >= NumMasterComponents) return 0;
    internal = MasterComponentList[shot->masterId].form == COMPONENT_FORM_AMMO ? 1 : 0;
  }
  damageRateTally = float(double(shot->damage) + double(damageRateTally));
  field_f4 = float(double(shot->damage) + double(field_f4));
  const double angle = double(torsoRotation) + double(shot->entryAngle);
  if (angle >= -90.0 && angle <= 90.0)  // 0x67fa3a
    field8cc = 1;
  else if (!(angle > -91.0 && angle < 91.0))
    field8c8 = 1;
  if (location < 0 || location >= kArmorLocations) return 0;
  const int32_t bodyLocation = MechArmorToBodyLocation[location];
  if (bodyLocation == 0 && shot->damage >= 2.0f && pilot != nullptr) pilot->injure(1.0f, 1);
  auto* plates = static_cast<MoverArmorLocation*>(armor);
  MoverArmorLocation& plate = plates[location];
  int32_t shook = 0;
  _WeaponShotInfo rest;
  if (plate.cur > 0.0f && internal == 0) {
    if (!(shot->damage > plate.cur)) {
      plate.cur = float(double(plate.cur) - double(shot->damage));
    } else {
      shot->setDamage(float(double(shot->damage) - double(plate.cur)));
      plate.cur = 0.0f;
      MoverBodyLocation& part = body[bodyLocation];
      const float through = shot->damage;
      if (through >= part.curStructure) {  // 0x67fb31
        const float structure = part.curStructure;
        shot->setDamage(float(double(shot->damage) - double(structure)));
        injureBodyLocation(bodyLocation, structure);
        if (shot->damage > 0.0f && bodyLocation != 1 && bodyLocation != 0) {
          rest = *shot;
          rest.hitLocation = transferHitLocation(bodyLocation);
          passHitOn(this, &rest);
        }
      } else {
        injureBodyLocation(bodyLocation, through);
      }
      playMessage(0x20, 0);
    }
  } else {
    MoverBodyLocation& part = body[bodyLocation];
    if (part.curStructure > 0.0f) {
      const float through = shot->damage;
      if (through >= part.curStructure) {  // 0x67fc25
        const float structure = part.curStructure;
        shot->setDamage(float(double(shot->damage) - double(structure)));
        injureBodyLocation(bodyLocation, structure);
        if (shot->damage > 0.0f) {
          if (internal != 0 && caseOf(body[bodyLocation]) != 0) {
            MoverArmorLocation& rear = plates[rearPlate(bodyLocation)];
            if (shot->damage > rear.cur) {
              rear.cur = 0.0f;
              shook = 1;
            } else {
              rear.cur = float(double(rear.cur) - double(shot->damage));
            }
            shot->setDamage(0.0f);
            if (shook != 0) playMessage(0x20, 0);
          } else if (bodyLocation != 1 && bodyLocation != 0) {
            rest = *shot;
            rest.hitLocation = transferHitLocation(bodyLocation);
            passHitOn(this, &rest);
          }
        }
      } else {
        injureBodyLocation(bodyLocation, through);
      }
    } else if (internal != 0 && caseOf(part) != 0) {
      MoverArmorLocation& rear = plates[rearPlate(bodyLocation)];
      if (shot->damage > rear.cur) {
        rear.cur = 0.0f;
        shook = 1;
      } else {
        rear.cur = float(double(rear.cur) - double(shot->damage));
      }
      shot->setDamage(0.0f);
      if (shook != 0) playMessage(0x20, 0);
    } else if (bodyLocation != 1 && bodyLocation != 0) {
      rest = *shot;
      rest.hitLocation = transferHitLocation(bodyLocation);
      passHitOn(this, &rest);
    }
  }
  GameObject* attacker = shot->attacker;
  const int32_t masterId = shot->masterId;
  if (pilot != nullptr) {  // 0x67fdfc
    if (attacker != nullptr)
      pilot->triggerAlarm(masterId > -1 || masterId == -4 ? 1 : 10, uint32_t(attacker->partId));
    else
      pilot->triggerAlarm(1, masterId == -4 || masterId >= 0 ? 0u : uint32_t(masterId));
  }
  curCV = calcCV(0);
  if (wasDisabled == 0 && isDisabled() != 0 && attacker != nullptr && isMoverClass(attacker)) {
    if (MechWarrior* theirs = attacker->getPilot()) theirs->triggerAlarm(0xc, uint32_t(partId));
  }
  shot->init(saved.attacker, saved.masterId, saved.damage, saved.hitLocation, saved.entryAngle);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00674ac0 ?loadMechGameSystem@@YAJPAVFitIniFile@@@Z (loadMechGameSystem)
// 0x00674afc, 0x00674b15: docs/mechs.md (the rules file).
int32_t loadMechGameSystem(FitIniFile* gameSystemFile) {
  FitIniFile* const f = gameSystemFile;
  int32_t result = f->seekBlock("Mech:Class");
  if (result != 0) return result;
  if ((result = f->readIdFloat("MaxLightMech", MechClassWeights[1])) != 0) return result;
  if ((result = f->readIdFloat("MaxHeavyMech", MechClassWeights[2])) != 0) return result;
  if ((result = f->readIdFloat("MaxHeavyMech", MechClassWeights[3])) != 0) return result;
  if ((result = f->seekBlock("Mech:Movement")) != 0) return result;
  int32_t value = 0;
  if (f->readIdLong("JumpCost", value) == 0) DefaultMechJumpCost = value;
  value = 0;
  if (f->readIdLong("CrashAvoidSelf", value) == 0) DefaultMechCrashAvoidSelf = value;
  if (f->readIdLong("CrashAvoidPath", value) == 0) DefaultMechCrashAvoidPath = value;
  if (f->readIdLong("CrashBlockSelf", value) == 0) DefaultMechCrashBlockSelf = value;
  if (f->readIdLong("CrashBlockPath", value) == 0) DefaultMechCrashBlockPath = value;
  float yield = 0.0f;
  if (f->readIdFloat("CrashYieldTime", yield) == 0) DefaultMechCrashYieldTime = yield;
  if ((result = f->readIdLongArray("PilotCheckConditions", MechPilotCheckConditions, 2)) != 0) return result;
  if ((result = f->readIdLongArray("PilotCheckTerrainEffect", MechPilotCheckTerrainEffect, 0x40)) != 0) return result;
  if ((result = f->seekBlock("Mech:FireWeapon")) != 0) return result;
  if ((result = f->readIdLongArray("AttackerMoveModifier", AttackerMoveModifier, 9)) != 0) return result;
  if ((result = f->readIdCharArray("HitLocationTable", reinterpret_cast<char*>(MechHitLocationTable), 0x84)) != 0)
    return result;
  if ((result = f->readIdLongArray("TargetMoveModifierTable", &TargetMoveModifierTable[0][0], 10)) != 0) return result;
  if ((result = f->seekBlock("Mech:Damage")) != 0) return result;
  if ((result = f->readIdCharArray("CriticalHitTable", reinterpret_cast<char*>(CriticalHitTable), 4)) != 0) return result;
  if ((result = f->readIdCharArray("MechTransferHitTable", reinterpret_cast<char*>(MechTransferHitTable), 8)) != 0)
    return result;
  if ((result = f->readIdLong("MechSalvageChance", MechSalvageChance)) != 0) return result;
  if ((result = f->seekBlock("Mech:Collision")) != 0) return result;
  if ((result = f->readIdFloat("collisionThreshold", mechCollisionThreshold)) != 0) return result;
  if ((result = f->readIdFloat("objectThreshold", objectCollisionThreshold)) != 0) return result;
  if ((result = f->readIdFloat("tonnageThreshold", tonnageCollisionThreshold)) != 0) return result;
  if ((result = f->readIdFloat("treeDeflection", treeDeflection)) != 0) return result;
  if ((result = f->readIdFloat("pivotAngle", mechPivotAngle)) != 0) return result;
  return f->readIdFloat("pivotThrottle", mechPivotThrottle);
}
