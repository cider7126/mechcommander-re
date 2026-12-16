// object\mover: the base of every unit that moves (the original's L:\mcx\Object\Mover.cpp, its core). docs/movers.md.
#include "Object/gvehicl.h"
#include "Object/mover.h"
#include "network/multplyr.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <new>
#include <type_traits>

#include "Appear/appear.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "Object/contact.h"
#include "Lib/cvmath.h"
#include "Object/cmponent.h"
#include "mission/scenario.h"
#include "Object/control.h"
#include "Object/dyn.h"
#include "Object/group.h"
#include "Object/objevnt.h"
#include "Object/objque.h"
#include "Object/objtype.h"
#include "Object/Sortlist.h"
#include "Engine/bitflag.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Object/wchunk.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "abl/ablgame.h"
#include "crt/acos.h"
#include "crt/ftol.h"
#include "crt/x87cmp.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "main.h"
#include "crt/x87trig.h"

float FireArc[3] = {};                                                // 0x007dfea4 (bss: the mech files set them)
int32_t NumLocationCriticalSpaces[8] = {6, 12, 12, 12, 12, 12, 6, 6};  // 0x00790bdc
int32_t MechSalvageChance = 100;                                      // 0x00790e3c
// MCX.EXE 2.99.7.2601 @ 0x00683d80 (CurMoverWeaponFireChunk's constructor: WeaponFireChunk::init, +0x20 0xff)
WeaponFireChunk startingWeaponFireChunk() { WeaponFireChunk c; c.init(); return c; }
WeaponFireChunk CurMoverWeaponFireChunk = startingWeaponFireChunk();  // 0x007dfe38
float DefaultAttackRange = 75.0f;                                     // 0x00791894
int32_t SimpleMovePathRange = 7;                                      // 0x0079482c
float ElementalTargetNoJumpDistance = 75.0f;                          // 0x0078f100
int32_t goalMap[39][39];                                              // 0x007de670 calcMoveGoal's scores
int32_t LongRangeMovementEnabled[3] = {};                             // 0x007dfe98 by team: the long-range map's routes
float KillSkill[6] = {};                                               // 0x007e36d0 (.bss: 0 until loaded)
MoveMap* PathFindMap = nullptr;                                       // 0x007e36f0 the short paths' map

int32_t Mover::numMovers = 0;         // 0x007e36f4
SortList* Mover::sortList = nullptr;  // 0x007e36f8

namespace {
// The frame's i and j turned 45 degrees about k, as the movers' facing math does (pi/4 in the original's double).
void turnEighth(vector_3d& i, vector_3d& j, double angle) {
  const float s = float(crtSin(angle));
  const float c = float(crtCos(angle));
  const vector_3d oldI = i;
  i = i * c + j * s;
  j = j * c - oldI * s;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x0065b5d0 ?init@StatusChunk@@QAEXXZ (StatusChunk::init)
void StatusChunk::init() {
  field04 = 0;
  field08 = 0;
  field0c = 0;
  field10 = 0;
  field14 = 0;
  field18 = 0;
  field1a = -1;
  field1c = -1;
  field20 = 0;
  field24 = 0;
  field28 = 0;
}

int32_t StatusChunkUnpackErr = 0;  // 0x007e36fc
StatusChunkHooks statusChunkHooks;

// MCX.EXE 2.99.7.2601 @ 0x006854c0 ?build@StatusChunk@@UAEXPAVMover@@@Z (StatusChunk::build)
void StatusChunk::build(Mover*) {
  field04 = 0;
  field28 = 0;
}

namespace {
// The roster's mover at an index (MPlayer's +0x64 table) and its size (+0x2c). FIX (A): docs/fixes.md
// (StatusChunk::pack): no MPlayer, no roster; an index outside the table's 24 names none.
bool onNetwork() { return inNetworkGame(); }
Mover* rosterMoverAt(int32_t index) {
  if (!onNetwork() || index < 0 || index >= 24) return nullptr;
  return static_cast<Mover*>(networkRosterMover(index));
}
int32_t rosterCount() { return onNetwork() ? networkRosterCount() : 0; }

// What pack and unpack check of the target once it is read: a roster mover or part that exists.
void checkChunkTarget(StatusChunk* c) {
  switch (int32_t(int8_t(c->field08))) {
    case 0:
    case 4: break;
    case 1: {
      const int32_t index = c->field0c;
      if (index < 0 || rosterCount() <= index) StatusChunkUnpackErr = 1;
      if (rosterMoverAt(index) == nullptr) StatusChunkUnpackErr = 2;
      break;
    }
    case 2:
      if (objectList == nullptr || objectList->findObjectFromPart(c->field0c) == nullptr) StatusChunkUnpackErr = 3;
      break;
    case 3:
      if (objectList == nullptr || objectList->findObjectFromPart(c->field0c) == nullptr) StatusChunkUnpackErr = 4;
      break;
    default: StatusChunkUnpackErr = 5;
  }
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006854d0 ?pack@StatusChunk@@UAEXPAVMover@@@Z (StatusChunk::pack)
void StatusChunk::pack(Mover*) {
  field28 = 0;
  if (field24 == 0) {
    switch (int32_t(int8_t(field08))) {
      case 1: field28 = int32_t(uint32_t(field0c) << 3); break;
      case 2:
        field28 = int32_t(((uint32_t(field10) << 9 | uint32_t(field14)) << 3 | uint32_t(int32_t(int8_t(field18)))) << 3);
        break;
      case 3: field28 = int32_t((uint32_t(field10) << 8 | uint32_t(field14)) << 3); break;
      case 4: field28 = int32_t((uint32_t(int32_t(field1a)) << 10 | uint32_t(int32_t(field1c))) << 3); break;
      default: break;
    }
  } else {
    field28 = int32_t((uint32_t(int32_t(field1a)) << 10 | uint32_t(int32_t(field1c))) << 3);
  }
  uint32_t word = (uint32_t(int32_t(int8_t(field08))) | uint32_t(field28)) * 2;
  field28 = int32_t(word);
  if (field20 != 0) field28 = int32_t(word | 1);
  const int32_t shifted = field28;
  field28 = int32_t(uint32_t(shifted) << 1);
  if (field24 != 0) field28 = int32_t(uint32_t(shifted) << 1 | 1);
  field28 = int32_t(uint32_t(field04) | uint32_t(field28) << 3);
  checkChunkTarget(this);
}

// MCX.EXE 2.99.7.2601 @ 0x00685630 ?unpack@StatusChunk@@UAEXPAVMover@@@Z (StatusChunk::unpack)
void StatusChunk::unpack(Mover*) {
  const uint32_t word = uint32_t(field28);
  StatusChunkUnpackErr = 0;
  field04 = int32_t(word & 7);
  field24 = int32_t(word >> 3 & 1);
  field20 = int32_t(word >> 4 & 1);
  field08 = uint8_t(word >> 5 & 7);
  bool point = field24 != 0;
  if (!point) {
    switch (int32_t(int8_t(field08))) {
      case 1: field0c = int32_t(word >> 8 & 0x1f); break;
      case 2: {
        field18 = uint8_t(word >> 8 & 7);
        const uint32_t high = word >> 0x14 & 0xff;
        const uint32_t low = word >> 0xb & 0x1ff;
        field10 = int32_t(high);
        field14 = int32_t(low);
        field0c = int32_t(uint32_t(int32_t(int8_t(field18))) + 0x1000 + (high * 400 + low) * 8);
        break;
      }
      case 3: {
        const uint32_t high = word >> 0x10 & 0xff;
        const uint32_t low = word >> 8 & 0xff;
        field14 = int32_t(low);
        field10 = int32_t(high);
        field0c = high == 0x80 ? int32_t(low + 0x802c8) : int32_t(low + (high * 5 + 0x6400) * 0x14);
        break;
      }
      case 4: point = true; break;
      default: break;
    }
  }
  if (point) {
    field1c = int16_t(word >> 8 & 0x3ff);
    field1a = int16_t(word >> 0x12 & 0x3ff);
  }
  checkChunkTarget(this);
}

// MCX.EXE 2.99.7.2601 @ 0x006857e0 ?equalTo@StatusChunk@@QAEHPAV1@@Z (StatusChunk::equalTo)
int32_t StatusChunk::equalTo(StatusChunk* other) {
  const bool same = field04 == other->field04 && field20 == other->field20 && field24 == other->field24 &&
                    field08 == other->field08 && field0c == other->field0c && field1a == other->field1a &&
                    field1c == other->field1c;
  if (same) return 1;
  if (statusChunkHooks.debugStatusChunk != nullptr) statusChunkHooks.debugStatusChunk(this, other);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006858c0 ?init@Mover@@UAEXXZ (Mover::init)
// The base objects' fields written out (not their inits called), a network game's player name, then every field;
// the first mover makes the sort list. The order is the original's.
void Mover::init() {
  field08 = 0;
  position = {0.0f, 0.0f, 0.0f};
  queueNext = nullptr;
  partId = -1;
  objectType = nullptr;
  selected = 0;
  field2c = 0;
  field24 = 0;
  alignment = 0;
  status = 0;
  objectClass = 8;
  if (events.MPlayer != nullptr) {
    netPlayerName = reinterpret_cast<char*>(typeHeapMalloc(0x100));
    cLoadString(nullptr, 0xb9, netPlayerName, 0xfe);
  } else {
    netPlayerName = nullptr;
  }
  std::memset(field134, 0xff, sizeof field134);
  ecmItem = 0xff;
  field139 = 0xff;
  jammerItem = 0xff;
  selected = 0;
  statusChunk.init();
  ifaceName = nullptr;
  pilot = nullptr;
  inventory = nullptr;
  sensor = nullptr;
  ecm = nullptr;
  jammer = nullptr;
  curCV = 0;
  maxCV = 0;
  field100 = 0;
  body = nullptr;
  numBodyLocations = 0;
  armor = nullptr;
  numArmorLocations = 0;
  damageRateTally = 0.0f;
  damageRateCheckTime = 1.0f;
  field_f4 = 0.0f;
  status = 0;
  field170 = -1.0f;
  field174 = 0;
  maxMoveSpeed = 0.0f;
  shutDownThisFrame = 0;
  startUpThisFrame = 0;
  disableThisFrame = 0;
  team = nullptr;
  group = nullptr;
  field18c = -1;
  field190 = -1;
  pilotCheckModifier = -1;
  field1a4 = 0;
  field19c = 0;
  field1a0 = 0;
  field1a8 = 0;
  field1ac = 0;
  field1b0 = -1.0f;
  effectivenessTime = 0.0f;
  field1b8 = 0;
  optimalRange = -1.0f;
  appearance = nullptr;
  control = nullptr;
  dynamics = nullptr;
  field1d0 = 0;
  localMoverId = -1;
  netRosterIndex = -1;
  statusChunk.data = 0;
  moveChunk.init();
  numWeaponFireChunks[1] = 0;
  numWeaponFireChunks[0] = 0;
  numCriticalHitChunks[1] = 0;
  numCriticalHitChunks[0] = 0;
  numRadioChunks[1] = 0;
  numRadioChunks[0] = 0;
  field790 = 0;
  field794 = 1.0f;
  checkMapEdge = 0;
  field1c0 = 0xff;
  field7a0 = 0;
  field7a4 = 0;
  field7a8 = 0;
  lastHustleTime = -999.0f;
  field24 = 1;
  challenger = nullptr;
  numMovers++;
  if (sortList == nullptr) {
    sortList = new (std::nothrow) SortList;  // the original's global new: the C library's malloc
    if (sortList == nullptr) Fatal(0, " Unable to create Mover::sortList", nullptr);
    sortList->init(0x64);
  }
  crashAvoidSelf = 1;
  crashAvoidPath = 1;
  crashBlockSelf = 1;
  crashBlockPath = 1;
  ammoTypeTotals = nullptr;
  refitPartner = nullptr;
  crashYieldTime = 1.5f;
  pathLockLength = 0;
  overlayWeightClass = 0;
  timeToClearSelection = 0.0f;
  salvageRoll = -999;
  field89c = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006861e0 ?destroy@Mover@@UAEXXZ (Mover::destroy)
// Lets go of what init and the subclasses' inits took. The player name's block is freed but not cleared; of the
// inventory, only the non-weapon items' and the weapons' blocks. The last mover lets the sort list go.
void Mover::destroy() {
  if (netPlayerName != nullptr) typeHeapFree(netPlayerName);
  if (sensor != nullptr) {
    // FIX (A): no sensor manager (only in tests; the original calls through null).
    if (sensorSystemManager != nullptr) sensorSystemManager->freeSensor(sensor);
    sensor = nullptr;
  }
  // FIX (A): the ECMs and jammers an earlier setTeam left on a team's list name this mover after it is gone (the
  // original reads its freed block until the block is reused; the port's object is deleted). Taken off every list,
  // before the mover's own two (docs/movers.md).
  for (Team* t : TeamTable) {
    if (t == nullptr) continue;
    for (_SystemTracker* k = t->ecmList; k != nullptr;) {
      _SystemTracker* next = k->next;
      if (k->object == this && k != ecm) t->removeECM(k);
      k = next;
    }
    for (_SystemTracker* k = t->jammerList; k != nullptr;) {
      _SystemTracker* next = k->next;
      if (k->object == this && k != jammer) t->removeJammer(k);
      k = next;
    }
  }
  if (ecm != nullptr) {
    if (team != nullptr) team->removeECM(ecm);  // FIX (A): no team (the original reads its list through null)
    ecm = nullptr;
  }
  if (jammer != nullptr) {
    if (team != nullptr) team->removeJammer(jammer);  // FIX (A)
    jammer = nullptr;
  }
  if (ifaceName != nullptr) {
    systemHeapFree(ifaceName);
    ifaceName = nullptr;
  }
  if (body != nullptr) {
    for (int32_t i = 0; i < numBodyLocations; i++) {
      if (body[i].data != nullptr) {
        objectCache->free(body[i].data);
        body[i].data = nullptr;
      }
    }
    heapObjectDelete(objectCache, body);
    body = nullptr;
    numBodyLocations = 0;
  }
  if (armor != nullptr) {
    objectCache->free(armor);
    armor = nullptr;
    numArmorLocations = 0;
  }
  if (inventory != nullptr) {
    for (int32_t i = numOther; i < numOther + numWeapons; i++) {
      if (inventory[i].data != nullptr) {
        objectCache->free(inventory[i].data);
        inventory[i].data = nullptr;
      }
    }
    heapObjectDelete(objectCache, inventory);
    inventory = nullptr;
  }
  numAmmoTypes = 0;
  if (ammoTypeTotals != nullptr) {
    objectCache->free(ammoTypeTotals);
    ammoTypeTotals = nullptr;
  }
  if (potentialContact != nullptr) {
    // FIX (A) as BigGameObject::destroy: no contact manager.
    if (potentialContactManager != nullptr) potentialContactManager->remove(potentialContact);
    potentialContact = nullptr;
  }
  if (appearance != nullptr) {
    delete appearance;
    appearance = nullptr;
  }
  if (control != nullptr) {
    control->Control::destroy();
    delete control;
    control = nullptr;
  }
  if (dynamics != nullptr) {
    dynamics->Dynamics::destroy();
    delete dynamics;
    dynamics = nullptr;
  }
  numMovers--;
  if (numMovers == 0) {
    if (sortList != nullptr) {
      sortList->destroy();
      delete sortList;
    }
    sortList = nullptr;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00685be0 ?setPartId@Mover@@UAEXJ@Z (Mover::setPartId)
// Also its place in the movers' roster (ids 0x200 to 0xfff).
void Mover::setPartId(int32_t id) {
  partId = id;
  // FIX (A): the original writes 0x007df6c0 + 4*id for any id; outside the roster that's another table's memory.
  if (id >= 0x200 && id < 0x1000) MoverRoster[id - 0x200] = this;
}

// MCX.EXE 2.99.7.2601 @ 0x00685c00 ?setPartId@Mover@@UAEXJJJ@Z (Mover::setPartId)
// A squad's group's mover: 0x200 + (squad * 32 + group) * 12 + mover, through the vtable.
void Mover::setPartId(int32_t squad, int32_t group, int32_t mover) {
  setPartId(mover + 0x200 + (squad * 0x20 + group) * 0xc);
}

// MCX.EXE 2.99.7.2601 @ 0x00685c30 ?setPosition@Mover@@UAEXAAVvector_3d@@@Z (Mover::setPosition)
// Kept inside the map's square (the caller's own vector is clamped); a mover that checks the map's edge and was
// clamped, or stands outside the diamond 1300 units in from the map's corners, has its type's handleDestruction
// called. docs/movers.md, "Where it stands".
void Mover::setPosition(const vector_3d& newPosition) {
  vector_3d& p = const_cast<vector_3d&>(newPosition);
  const double half = double(Terrain::metersMapSide) * 0.5;
  bool outside = false;
  if (p.x < -half) p.x = float(-half), outside = true;
  if (p.x > half) p.x = float(half), outside = true;
  if (p.y < -half) p.y = float(-half), outside = true;
  if (!(p.y <= half)) p.y = float(half), outside = true;  // 0x685c8c (x87 C0: a NaN too)
  if (!outside) {
    const double lim = double(Terrain::verticesBlockSide * Terrain::blocksMapSide) *
                           double(Terrain::metersPerVertex) * double(0.5f) -
                       1300.0;
    const double diff = double(p.y) - double(p.x);
    const float sum = float(double(p.x) + double(p.y));
    const float negLim = float(-lim);
    outside = diff > lim || !(diff >= negLim) || sum > lim || !(sum >= negLim);  // 0x685ced, 0x685d1a: C0
  }
  if (outside && checkMapEdge != 0) {
    // FIX (A): no type to tell (the original reads its vtable through null).
    if (objectType != nullptr) objectType->handleDestruction(this, nullptr);
  }
  position = p;
  if (objPosition != nullptr) GameObjectMap->updateObject(this, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x00685d80 ?setAwake@Mover@@UAEXH@Z (Mover::setAwake)
// Woken with a pilot while shut down (status 5): the pilot is ordered to power up.
void Mover::setAwake(int32_t awake) {
  flags &= ~1;
  if (awake == 0) return;
  flags |= 1;
  if (pilot != nullptr && int8_t(status) == 5) pilot->orderPowerUp(0, 2);  // 0x006a9610
}

// MCX.EXE 2.99.7.2601 @ 0x00685dc0 ?relFacingDelta@Mover@@UAEMVvector_3d@@0@Z (Mover::relFacingDelta)
// How far apart two goals' relFacingTo angles are, in degrees; capped at 180 only when they're on opposite sides.
float Mover::relFacingDelta(vector_3d goalA, vector_3d goalB) {
  const float a = relFacingTo(goalA, -1);
  const float b = relFacingTo(goalB, -1);
  double d;
  if ((a < 0.0f) != (b < 0.0f)) {
    d = a < 0.0f ? double(b) - a : double(a) - b;
    if (d > 180.0) return 180.0f;
  } else {
    d = a > b ? double(a) - b : double(b) - a;
  }
  return float(d);
}

// MCX.EXE 2.99.7.2601 @ 0x00685e80 ?relFacingTo@Mover@@UAEMVvector_3d@@J@Z (Mover::relFacingTo)
// GameObject::relFacingTo from the mover's own frame: the angle from its facing (its frame's -j, turned 45 degrees)
// to the goal, in degrees, negative clockwise.
float Mover::relFacingTo(vector_3d goal, int32_t) {
  const float x0 = position.x, y0 = position.y;
  vector_3d i = frame.i, j = frame.j;
  turnEighth(i, j, 0.7853981633955001);
  const vector_3d fwd{-j.x, -j.y, -j.z};
  vector_3d d{goal.x - x0, goal.y - y0, 0.0f};
  const double length = std::sqrt(double(d.z) * d.z + double(d.y) * d.y + double(d.x) * d.x);
  if (length != 0.0 && !std::isnan(length)) {  // 0x685fba: unordered skips it
    d.x = float(d.x / length);
    d.y = float(d.y / length);
    d.z = float(d.z / length);
  }
  const double dot = double(d.z) * fwd.z + double(d.y) * fwd.y + double(d.x) * fwd.x;
  const float angle = float(crt_acos(dot) * 57.29578018188477);
  const float crossZ = float(double(d.y) * fwd.x - double(d.x) * fwd.y);
  return crossZ < 0.0f || std::isnan(crossZ) ? angle : -angle;  // 0x686019: unordered is below
}

// MCX.EXE 2.99.7.2601 @ 0x0065ba10 ?relViewFacingTo@Mover@@UAEMVvector_3d@@@Z (Mover::relViewFacingTo)
// GameObject's (from the screen's up, not the mover's facing), called directly.
float Mover::relViewFacingTo(vector_3d goal) { return GameObject::relFacingTo(goal, -1); }

// MCX.EXE 2.99.7.2601 @ 0x00686040 ?getTerrainAngle@Mover@@UAEMXZ (Mover::getTerrainAngle)
// The ground's slope where it stands, in degrees.
float Mover::getTerrainAngle() { return float(crt_acos(double(positionNormal.z)) * 57.2957795132); }

// MCX.EXE 2.99.7.2601 @ 0x00686060 ?getVelocityTilt@Mover@@UAEMXZ (Mover::getVelocityTilt)
// The angle, in degrees, between its facing's axis (its frame's j turned 45 degrees) and the ground's normal.
float Mover::getVelocityTilt() {
  vector_3d i = frame.i, j = frame.j;
  turnEighth(i, j, 0.7853981633955001);
  const vector_3d& n = positionNormal;
  return float(crt_acos(double(j.z) * n.z + double(j.y) * n.y + double(j.x) * n.x) * 57.2957795132);
}

// MCX.EXE 2.99.7.2601 @ 0x00687d20 ?playMessage@Mover@@QAEXW4RadioMessageType@@H@Z (Mover::playMessage)
void Mover::playMessage(int32_t message, int32_t send) {
  if (pilot != nullptr) pilot->radioMessage(message, send);
}

// MCX.EXE 2.99.7.2601 @ 0x006873d0 ?updateDamageTakenRate@Mover@@UAEXXZ (Mover::updateDamageTakenRate)
// docs/movers.md, "Each frame".
void Mover::updateDamageTakenRate() {
  if (!(damageRateCheckTime >= events.scenarioTime)) {
    const int32_t rate = crt_ftol(double(damageRateTally) / double(DamageRateFrequency));
    if (rate > 10 && pilot != nullptr) pilot->triggerAlarm(2, uint32_t(rate));  // FIX (A): no pilot, no alarm
    damageRateCheckTime = float(double(DamageRateFrequency) + double(damageRateCheckTime));
    damageRateTally = 0.0f;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006875c0 ?addWeaponFireChunk@Mover@@QAEXJPAVWeaponFireChunk@@@Z (Mover::addWeaponFireChunk)
void Mover::addWeaponFireChunk(int32_t which, WeaponFireChunk* chunk) {
  if (which < 0 || which > 1) return;  // FIX (A): the original indexes past its two queues
  if (numWeaponFireChunks[which] == 0x80) {  // 0x6875cb
    Fatal(0, " Mover::addWeaponFireChunk--Too many weaponfire chunks ", nullptr);
    return;  // FIX (A): the original writes past the queue
  }
  chunk->pack(this);  // 0x6875ef
  weaponFireChunks[which][numWeaponFireChunks[which]] = chunk->data;  // 0x687605
  numWeaponFireChunks[which]++;
}

// MCX.EXE 2.99.7.2601 @ 0x00687760 ?updateWeaponFireChunks@Mover@@UAEJJ@Z (Mover::updateWeaponFireChunks)
// docs/movers.md, "Each frame". FIX (A): no objectList, no network game, an index outside MPlayer's table or no GameMap.
int32_t Mover::updateWeaponFireChunks(int32_t which) {
  static const float entryAngles[4] = {0.0f, 180.0f, -90.0f, 90.0f};  // 0x00791958
  if (numWeaponFireChunks[which] < 1) {
    numWeaponFireChunks[which] = 0;
    return 0;
  }
  const uint32_t* packed = weaponFireChunks[which];
  for (int32_t i = 0; i < numWeaponFireChunks[which]; ++i, ++packed) {
    WeaponFireChunk chunk;
    chunk.hitLocation = -1;
    chunk.data = *packed;
    chunk.unpack(this);
    CurMoverWeaponFireChunk = chunk;
    const int32_t weapon = int32_t(numOther) + int32_t(chunk.weaponIndex);
    if (isWeaponIndex(weapon) == 0) continue;
    TargetRolo = int32_t(chunk.targetType);
    GameObject* target = nullptr;
    switch (chunk.targetType) {
      case 0:
        target = rosterMoverAt(chunk.targetId);
        if (target == nullptr) {
          DebugWeaponFireChunk(&chunk, nullptr, this);
          Assert(0, 0, " Mover.updateWeaponFireChunks: NULL Mover Target (save wfchunk.dbg file) ", nullptr);
        }
        break;
      case 1:
        target = objectList != nullptr ? static_cast<GameObject*>(objectList->findObjectFromPart(chunk.targetId)) : nullptr;
        if (target == nullptr) {
          DebugWeaponFireChunk(&chunk, nullptr, this);
          Assert(0, 0, " Mover.updateWeaponFireChunks: NULL Terrain Target (save wfchunk.dbg file) ", nullptr);
        }
        break;
      case 2:
        target = objectList != nullptr ? static_cast<GameObject*>(objectList->findObjectFromPart(chunk.targetId)) : nullptr;
        if (target == nullptr) {
          DebugWeaponFireChunk(&chunk, nullptr, this);
          Assert(0, 0, " Mover.updateWeaponFireChunks: NULL Special Target (save wfchunk.dbg file) ", nullptr);
        }
        break;
      case 3: {
        const double half = double(Terrain::metersMapSide) * 0.5;
        vector_3d at{};
        at.x = float((double(chunk.targetCellRC[1]) + 0.5) * double(MetersPerCell) - half);
        at.y = float((half - double(chunk.targetCellRC[0]) * double(MetersPerCell)) - double(MetersPerCell) * 0.5);
        if (GameMap != nullptr) at.z = GameMap->getTerrainElevation(at);  // FIX (A): no map, the ground at 0
        handleWeaponFire(weapon, nullptr, &at, chunk.hit, 0.0f, chunk.numMissiles, chunk.numMissilesHit, 0, 0);
        continue;
      }
      default:
        Fatal(0, " Mover.updateWeaponFireChunks: bad targetType ", nullptr);
        continue;
    }
    handleWeaponFire(weapon, target, nullptr, chunk.hit, entryAngles[chunk.entryAngle], chunk.numMissiles,
                     chunk.numMissilesHit, chunk.numAntiMissiles, chunk.hitLocation);
  }
  numWeaponFireChunks[which] = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00687b70 ?updateCriticalHitChunks@Mover@@UAEJJ@Z (Mover::updateCriticalHitChunks)
// A mech's own is 0x0067f0d0.
int32_t Mover::updateCriticalHitChunks(int32_t which) {
  numCriticalHitChunks[which] = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00687c90 ?updateRadioChunks@Mover@@UAEJJ@Z (Mover::updateRadioChunks)
// +0x780 is indexed 7 * which.
int32_t Mover::updateRadioChunks(int32_t which) {
  if (localMoverId >= 0) {
    const uint8_t* messages = &radioChunks[0][0] + which * 7;
    for (int32_t i = 0; i < numRadioChunks[which]; ++i) playMessage(messages[i], 0);
  }
  numRadioChunks[which] = 0;
  return 0;
}

// The chunk lists' functions (0x006875a0 to 0x00687c50). A which outside 0 and 1 indexes past the two lists in the
// original.
// MCX.EXE 2.99.7.2601 @ 0x006875a0 ?clearWeaponFireChunks@Mover@@QAEJJ@Z (Mover::clearWeaponFireChunks)
// FIX (A): a list other than the two: none.
int32_t Mover::clearWeaponFireChunks(int32_t which) {
  if (which < 0 || which > 1) return 0;
  const int32_t was = numWeaponFireChunks[which];  // 0x6875a6
  numWeaponFireChunks[which] = 0;
  return was;
}

// MCX.EXE 2.99.7.2601 @ 0x00687630 ?addWeaponFireChunks@Mover@@QAEJJPAKJ@Z (Mover::addWeaponFireChunks)
// FIX (A): a list other than the two: none; a word past the list's 0x80 (after the Fatal) is not stored.
int32_t Mover::addWeaponFireChunks(int32_t which, uint32_t* words, int32_t count) {
  if (which < 0 || which > 1) return 0;
  if (numWeaponFireChunks[which] + count >= 0x80) Fatal(0, " Mover::addWeaponFireChunks--Too many weaponfire chunks ", nullptr);  // 0x68765b
  for (int32_t i = 0; i < count; ++i) {  // 0x687681
    const uint32_t word = words[i];
    if (numWeaponFireChunks[which] < 0x80) weaponFireChunks[which][numWeaponFireChunks[which]] = word;  // 0x687696
    numWeaponFireChunks[which]++;
    WeaponFireChunk chunk;
    chunk.hitLocation = -1;
    chunk.data = word;
    chunk.unpack(this);  // 0x6876dc
  }
  return numWeaponFireChunks[which];
}

// MCX.EXE 2.99.7.2601 @ 0x00687710 ?grabWeaponFireChunks@Mover@@QAEJJPAKJ@Z (Mover::grabWeaponFireChunks)
// FIX (A): a list other than the two: none. A negative most adds to the count, as the original's.
int32_t Mover::grabWeaponFireChunks(int32_t which, uint32_t* words, int32_t most) {
  if (which < 0 || which > 1) return 0;
  const int32_t count = numWeaponFireChunks[which];
  const int32_t taken = count > most ? most : count;  // 0x687726
  if (taken > 0) {
    for (int32_t i = 0; i < taken && i < 0x80; ++i) words[i] = weaponFireChunks[which][i];  // 0x687740
  }
  numWeaponFireChunks[which] = count - taken;  // 0x687746
  return taken;
}

// MCX.EXE 2.99.7.2601 @ 0x00687a30 ?clearCriticalHitChunks@Mover@@QAEJJ@Z (Mover::clearCriticalHitChunks)
// FIX (A): a list other than the two: none.
int32_t Mover::clearCriticalHitChunks(int32_t which) {
  if (which < 0 || which > 1) return 0;
  const int32_t was = numCriticalHitChunks[which];  // 0x687a36
  numCriticalHitChunks[which] = 0;
  return was;
}

// MCX.EXE 2.99.7.2601 @ 0x00687ab0 ?addCriticalHitChunks@Mover@@QAEJJPAEJ@Z (Mover::addCriticalHitChunks)
// FIX (A): a list other than the two: none; a byte past the list's 0x80 (after the Fatal) is not stored.
int32_t Mover::addCriticalHitChunks(int32_t which, uint8_t* bytes, int32_t count) {
  if (which < 0 || which > 1) return 0;
  const int32_t was = numCriticalHitChunks[which];
  if (was + count >= 0x80) Fatal(0, " Mover::addCriticalHitChunks--Too many criticalhit chunks ", nullptr);  // 0x687ad9
  for (int32_t i = 0; i < count; ++i)  // 0x687afa
    if (was + i >= 0 && was + i < 0x80) criticalHitChunks[which][was + i] = bytes[i];
  numCriticalHitChunks[which] = was + count;  // 0x687b13
  return numCriticalHitChunks[which];
}

// MCX.EXE 2.99.7.2601 @ 0x00687b30 ?grabCriticalHitChunks@Mover@@QAEJJPAE@Z (Mover::grabCriticalHitChunks)
// FIX (A): a list other than the two: none; no more than the list's 0x80 bytes.
int32_t Mover::grabCriticalHitChunks(int32_t which, uint8_t* bytes) {
  if (which < 0 || which > 1) return 0;
  const int32_t count = numCriticalHitChunks[which];  // 0x687b39
  for (int32_t i = 0; i < count && i < 0x80; ++i) bytes[i] = criticalHitChunks[which][i];  // 0x687b59
  return count;
}

// MCX.EXE 2.99.7.2601 @ 0x00687b90 ?clearRadioChunks@Mover@@QAEJJ@Z (Mover::clearRadioChunks)
// FIX (A): a list other than the two: none.
int32_t Mover::clearRadioChunks(int32_t which) {
  if (which < 0 || which > 1) return 0;
  const int32_t was = numRadioChunks[which];  // 0x687b96
  numRadioChunks[which] = 0;
  return was;
}

// MCX.EXE 2.99.7.2601 @ 0x00687bb0 ?addRadioChunk@Mover@@QAEJJE@Z (Mover::addRadioChunk)
// The lists hold 7 bytes each (+0x780 is indexed 7 * which). FIX (A): a list other than the two: none.
int32_t Mover::addRadioChunk(int32_t which, uint8_t message) {
  if (which < 0 || which > 1) return 0;
  const int32_t count = numRadioChunks[which];  // 0x687bb6
  if (count < 0 || count >= 7) return count;    // 0x687bc0 (FIX (A): a count past 7 writes nothing)
  (&radioChunks[0][0])[7 * which + count] = message;  // 0x687bd7
  return ++numRadioChunks[which];
}

// MCX.EXE 2.99.7.2601 @ 0x00687c00 ?addRadioChunks@Mover@@QAEJJPAEJ@Z (Mover::addRadioChunks)
// FIX (A): a list other than the two: none.
int32_t Mover::addRadioChunks(int32_t which, uint8_t* bytes, int32_t count) {
  if (which < 0 || which > 1) return 0;
  for (int32_t i = 0; i < count; ++i) addRadioChunk(which, bytes[i]);  // 0x687c1e
  return numRadioChunks[which];
}

// MCX.EXE 2.99.7.2601 @ 0x00687c50 ?grabRadioChunks@Mover@@QAEJJPAE@Z (Mover::grabRadioChunks)
// FIX (A): a list other than the two: none.
int32_t Mover::grabRadioChunks(int32_t which, uint8_t* bytes) {
  if (which < 0 || which > 1) return 0;
  const int32_t count = numRadioChunks[which];  // 0x687c59
  for (int32_t i = 0; i < count && i < 7; ++i) bytes[i] = (&radioChunks[0][0])[7 * which + i];  // 0x687c7f
  return count;
}

// MCX.EXE 2.99.7.2601 @ 0x00685460 ??2StatusChunk@@SAPAXI@Z (StatusChunk::operator new)
// FIX (A): systemHeap's block of the original's size (the C library's without one).
void* StatusChunk::operator new(size_t size) noexcept { return chunkBlockNew(size, 0x30); }

// MCX.EXE 2.99.7.2601 @ 0x00685490 ??3StatusChunk@@SAXPAX@Z (StatusChunk::operator delete)
void StatusChunk::operator delete(void* p) noexcept { chunkBlockDelete(p); }

// MCX.EXE 2.99.7.2601 @ 0x00686b10 ?handleEvent@Mover@@UAEJPAVObjectEvent@@@Z (Mover::handleEvent)
// By the event's type: 0 an interface code (0x1c selects with the event's +0x54 and sets +0x18c, 0x1d deselects and
// clears it, 0x1e and 0x1f set and clear +0x2c; the others none), 1 a message code (6 and 7), 2 a combat code (0 to 8,
// none acts).
int32_t Mover::handleEvent(ObjectEvent* event) {
  switch (event->type) {
    case 0:  // 0x686bb6
      if (uint32_t(event->value) > 0x1f) {  // 0x686bbc: ja
        Fatal(2, " Bad ObjectEvent GUI Code ", nullptr);  // 0x686c25
        return 0;
      }
      switch (event->value) {
        case 0x1c:
          selected = 1;  // +0x28
          field18c = event->field54;
          return 0;
        case 0x1d:
          setSelected(0);  // +0xfc
          field18c = -1;
          return 0;
        case 0x1e:
          field2c = 1;
          return 0;
        case 0x1f:
          field2c = 0;
          return 0;
        default:
          return 0;
      }
    case 1:  // 0x686b89
      if (event->value != 6 && event->value != 7) Fatal(0, " Bad ObjectEvent Message Code ", nullptr);
      return 0;
    case 2:  // 0x686b60
      if (uint32_t(event->value) > 8) Fatal(3, " Bad ObjectEvent Combat Code ", nullptr);
      return 0;
    default: {
      char message[0x100];
      std::snprintf(message, sizeof message, "Mover::handleEvent->Bad ObjectEvent Type (%d)", event->type);
      Fatal(1, message, nullptr);  // 0x686b3f
      return 0;
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00687df0 ?enemyRevealed@Mover@@QAEHXZ (Mover::enemyRevealed)
// isRevealed's four cells, in the other side's flags. FIX (A): no map place, home team or flags: 0.
int32_t Mover::enemyRevealed() {
  if (objPosition == nullptr || homeTeam == nullptr) return 0;
  ByteFlag* const bits = homeTeam->alignment == -1 ? Terrain::terrainVisibleBits : Terrain::ClanVisibleBits;  // 0x687e10
  if (bits == nullptr) return 0;
  const uint32_t row = uint32_t(objPosition->row), col = uint32_t(objPosition->col);
  if (bits->getFlag(row, col) != 0 || bits->getFlag(row + 1, col) != 0 || bits->getFlag(row + 1, col + 1) != 0)
    return 1;
  return bits->getFlag(row, col + 1) != 0 ? 1 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00687ea0 ?getDamageClass@Mover@@UAEXAAJAAH@Z (Mover::getDamageClass)
// The first compare is of the quotient as the FPU holds it, the rest of the float stored from it (0x687eaa).
void Mover::getDamageClass(int32_t& damageClass, int32_t& destroyed) {
  const double quotient = double(curCV) / double(maxCV);
  const float share = float(quotient);
  if (quotient > 0.9)
    damageClass = 0;
  else if (double(share) > 0.75)
    damageClass = 1;
  else if (double(share) > 0.5)
    damageClass = 2;
  else if (double(share) > 0.1)
    damageClass = 3;
  else
    damageClass = 4;
  destroyed = status == 5 ? 1 : 0;  // 0x687f1f
}

// MCX.EXE 2.99.7.2601 @ 0x00687fa0 ?getEcmEffect@Mover@@QAEMXZ (Mover::getEcmEffect)
// FIX (A): getProbeEffect's.
float Mover::getEcmEffect() {
  if (ecmItem == 0xff) return 0.0f;
  if (inventory == nullptr) return 0.0f;
  const MoverInventoryItem& item = inventory[ecmItem];
  if (item.broken != 0) return 0.0f;
  if (MasterComponentList == nullptr || item.masterId >= NumMasterComponents) return 0.0f;
  return MasterComponentList[item.masterId].sensor.effect;
}

// MCX.EXE 2.99.7.2601 @ 0x00688040 ?getVisualRange@Mover@@QAEMXZ (Mover::getVisualRange)
float Mover::getVisualRange() { return float(double(getProbeEffect()) + double(MaxVisualRadius)); }

// MCX.EXE 2.99.7.2601 @ 0x00688050 ?setChallenger@Mover@@QAEXPAVGameObject@@@Z (Mover::setChallenger)
void Mover::setChallenger(GameObject* newChallenger) { challenger = newChallenger; }

// MCX.EXE 2.99.7.2601 @ 0x00688060 ?getChallenger@Mover@@QAEPAVGameObject@@XZ (Mover::getChallenger)
GameObject* Mover::getChallenger() {
  GameObject* const current = challenger;
  if (current != nullptr && current->isDisabled() != 0) {  // 0x688072
    challenger = nullptr;
    return nullptr;
  }
  return current;
}

// MCX.EXE 2.99.7.2601 @ 0x0068b340 ?getContacts@Mover@@UAEJPAJJJ@Z (Mover::getContacts)
// FIX (A): no team: none.
int32_t Mover::getContacts(int32_t* list, int32_t flags, int32_t sortType) {
  if (team == nullptr) return 0;
  return team->getContacts(this, list, flags, sortType);  // 0x68b358
}

// MCX.EXE 2.99.7.2601 @ 0x0068c150 ?getMaxFireRange@Mover@@UAEMXZ (Mover::getMaxFireRange)
float Mover::getMaxFireRange() { return getFireRange(-2); }

// The weapon summaries (0x0068b420 to 0x0068b660) and tallyAmmo, sortWeapons: a weapon's index is its inventory
// index, the numOther items before the numWeapons weapons. FIX (A): a list with count above 0 but no list: 0.
// MCX.EXE 2.99.7.2601 @ 0x0068b420 ?getWeaponsReady@Mover@@UAEJPAJJ@Z (Mover::getWeaponsReady)
int32_t Mover::getWeaponsReady(int32_t* list, int32_t count) {
  int32_t found = 0;
  if (count == -1) {  // 0x68b434
    const int32_t first = numOther, end = int32_t(numWeapons) + int32_t(numOther);
    for (int32_t i = first; i < end; ++i) {
      if (isWeaponReady(i) != 0) {  // +0x2cc
        if (list != nullptr) list[found] = i;
        ++found;
      }
    }
    return found;
  }
  if (count <= 0 || list == nullptr) return 0;  // FIX (A): no list (the original reads through null)
  for (int32_t i = 0; i < count; ++i) {  // 0x68b499
    const int32_t weapon = list[i];
    if (isWeaponReady(weapon) != 0) list[found++] = weapon;
  }
  return found;
}

// MCX.EXE 2.99.7.2601 @ 0x0068b4f0 ?getWeaponsLocked@Mover@@UAEJPAJJ@Z (Mover::getWeaponsLocked)
// A weapon is locked when its lock angle lies within the fire arc, either side.
int32_t Mover::getWeaponsLocked(int32_t* list, int32_t count) {
  // FIX (A): no pilot, or no list: docs/fixes.md (getWeaponsReady).
  GameObject* const target = pilot != nullptr ? pilot->getLastTarget() : nullptr;  // 0x68b501
  if (target == nullptr) return -2;
  const vector_3d goal = target->getPosition();  // 0x68b520
  const float arc = getFireArc();                // +0x348
  const float low = -arc;                        // 0x68b576
  auto locked = [&](int32_t weapon) {
    const float angle = weaponLocked(weapon, goal);  // +0x290
    return !x87Below(double(angle), double(low)) && x87BelowOrEqual(double(angle), double(arc));
  };
  int32_t found = 0;
  if (count == -1) {  // 0x68b554
    const int32_t first = numOther, end = int32_t(numWeapons) + int32_t(numOther);
    for (int32_t i = first; i < end; ++i) {
      if (locked(i)) {
        if (list != nullptr) list[found] = i;
        ++found;
      }
    }
    return found;
  }
  if (count <= 0 || list == nullptr) return 0;
  for (int32_t i = 0; i < count; ++i) {  // 0x68b5e3
    const int32_t weapon = list[i];
    if (locked(weapon)) list[found++] = weapon;
  }
  return found;
}

// MCX.EXE 2.99.7.2601 @ 0x0068b660 ?getWeaponsInRange@Mover@@UAEJPAJJM@Z (Mover::getWeaponsInRange)
// The distance argument isn't read: the last target's own (distanceFrom, +0xd8).
int32_t Mover::getWeaponsInRange(int32_t* list, int32_t count, float) {
  // FIX (A): no pilot, or no list (the original reads and writes through null): docs/fixes.md (getWeaponsReady).
  GameObject* const target = pilot != nullptr ? pilot->getLastTarget() : nullptr;  // 0x68b66f
  if (target == nullptr) return -2;
  const vector_3d where = target->getPosition();  // 0x68b690
  const float range = distanceFrom(where);        // 0x68b696
  int32_t found = 0;
  if (count == -1) {  // 0x68b6a9
    const int32_t first = numOther, end = int32_t(numWeapons) + int32_t(numOther);
    for (int32_t i = first; i < end; ++i) {
      if (weaponInRange(i, range) != 0) {  // +0x294
        if (list != nullptr) list[found] = i;
        ++found;
      }
    }
    return found;
  }
  if (count <= 0 || list == nullptr) return 0;
  for (int32_t i = 0; i < count; ++i) {  // 0x68b70f
    const int32_t weapon = list[i];
    if (weaponInRange(weapon, range) != 0) list[found++] = weapon;
  }
  return found;
}

// MCX.EXE 2.99.7.2601 @ 0x0068c2b0 ?tallyAmmo@Mover@@UAEJJ@Z (Mover::tallyAmmo)
// FIX (A): no inventory: 0.
int32_t Mover::tallyAmmo(int32_t masterId) {
  int32_t total = 0;
  if (inventory == nullptr) return 0;
  const int32_t first = int32_t(numOther) + int32_t(numWeapons);
  for (int32_t i = first; i < first + int32_t(numAmmos); ++i)  // 0x68c2d4
    if (inventory[i].masterId == masterId) total += inventory[i].amount;
  return total;
}

// MCX.EXE 2.99.7.2601 @ 0x0068c540 ?sortWeapons@Mover@@UAEJPAJ0JJH@Z (Mover::sortWeapons)
// The fifth argument isn't read. FIX (A): no list or chances to fill: -2 as with no target.
int32_t Mover::sortWeapons(int32_t* list, int32_t* chances, int32_t count, int32_t notAll, int32_t) {
  GameObject* const target = pilot != nullptr ? pilot->getLastTarget() : nullptr;  // 0x68c553
  if (target == nullptr) return -2;
  if (list == nullptr || chances == nullptr) return -2;
  const int32_t aim = pilot->curTacOrder.isCombatOrder() ? pilot->curTacOrder.field104 : -1;  // 0x68c56f
  sortList->clear(1);                                                                          // 0x68c59a
  auto setId = [&](int32_t at, int32_t id) {
    if (at >= 0 && at < sortList->maxSize) sortList->list[at].id = id;
  };
  auto setValue = [&](int32_t at, float value) {
    if (at >= 0 && at < sortList->maxSize) sortList->list[at].value = value;
  };
  auto chance = [&](int32_t weapon) { return calcAttackChance(target, aim, events.scenarioTime, weapon, 0.0f, nullptr, nullptr); };
  int32_t used = count;
  if (count == -1) {  // 0x68c5a5
    const int32_t first = numOther, end = int32_t(numOther) + int32_t(numWeapons);
    for (int32_t i = first; i < end; ++i) {
      setId(i - first, i);
      if (notAll != 0) return -3;  // 0x68c707
      setValue(i - first, chance(i));
    }
    sortList->sort(1);  // 0x68c638
    used = numWeapons;
  } else if (count > 0) {  // 0x68c689
    for (int32_t i = 0; i < count; ++i) {
      setId(i, list[i]);
      if (list[i] == -1) {
        setValue(i, -999.0f);  // 0x68c6b4
      } else {
        if (notAll != 0) return -3;
        setValue(i, chance(list[i]));
      }
    }
    sortList->sort(1);  // 0x68c71d
  } else {
    sortList->sort(1);  // 0x68c71b
    return 0;
  }
  for (int32_t i = 0; i < used && i < sortList->maxSize; ++i) {  // 0x68c660
    list[i] = sortList->list[i].id;
    chances[i] = crt_ftol(sortList->list[i].value);  // 0x760258 __ftol
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006861b0 ?getFireArc@Mover@@UAEMXZ (Mover::getFireArc)
// By its class: a mech's, a vehicle's, an elemental's (FireArc), else 45 degrees.
float Mover::getFireArc() {
  switch (objectClass) {
    case 2:
      return FireArc[0];
    case 3:
      return FireArc[1];
    case 4:
      return FireArc[2];
    default:
      return 45.0f;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00686430 ?relativePosition@Mover@@UAE?AVvector_3d@@MMK@Z (Mover::relativePosition)
// GameObject's walk (docs/objects.md), from a far end placed by the angle in the world (flags bit 0) or, else,
// from the mover's facing turned by the angle in degrees plus 45. Its own precision: the reach is rounded to a
// float, the step isn't rounded before its halving. docs/movers.md, "relativePosition".
vector_3d Mover::relativePosition(float angle, float distance, uint32_t flags) {
  const float x0 = position.x, y0 = position.y;
  const float reach = float(-(double(worldUnitsPerMeter) * double(distance)));
  float endX, endY;
  if (flags & 1) {
    const float c = float(crtCos(double(angle)));
    endX = float(crtSin(double(angle)) * double(reach) + double(x0));
    endY = float(double(float(double(c) * reach)) + double(y0));
  } else {
    vector_3d i = frame.i, j = frame.j;
    turnEighth(i, j, (double(angle) + 45.0) * 0.0174532925199);
    endX = float(double(float(double(j.x) * reach)) + double(x0));
    endY = float(double(float(double(j.y) * reach)) + double(y0));
  }
  const uint32_t toward = flags & 2;
  vector_2d start, goal;  // walked from goal toward start
  if (toward) {
    start = {endX, endY}, goal = {x0, y0};
  } else {
    start = {x0, y0}, goal = {endX, endY};
  }
  const float dirX = float(double(start.x) - double(goal.x));
  float dirY = float(double(start.y) - double(goal.y));
  const float length = float(std::sqrt(double(dirY) * dirY + double(dirX) * dirX));
  double unitX = dirX;  // x's quotient stays on the x87 stack, unrounded
  if (length < 0.0f || length > 0.0f) {  // 0x6865ed: C3 skips it, a NaN too
    unitX = double(dirX) / length;
    dirY = float(double(dirY) / length);
  }
  const float step = float(double(Terrain::metersPerVertex) * double(0.33333334f) * 0.5);
  const float stepX = float(unitX * step);
  const float stepY = float(double(dirY) * step);
  const double stepLength = std::sqrt(double(stepY) * stepY + double(stepX) * stepX);
  if (!(stepLength < 0.0 || stepLength > 0.0)) return {x0, y0, 0.0f};  // 0x68663c: C3, a NaN too
  const float totalX = start.x - goal.x, totalY = start.y - goal.y;
  const float total = float(std::sqrt(double(totalY) * totalY + double(totalX) * totalX));
  vector_2d cur = goal, prev = goal;
  float walked = 0.0f;
  auto lineBit = [](vector_2d at) {
    int32_t tileRow, tileCol, cellRow, cellCol;
    GameMap->worldToMapPos({at.x, at.y, 0.0f}, tileRow, tileCol, cellRow, cellCol);
    return GameMap->cellAt(tileRow, tileCol).getCellPassable(cellRow, cellCol);
  };
  uint32_t set = lineBit(cur);
  while ((toward ? set != 0 : set == 0) && !(walked >= total)) {  // 0x686721, 0x6867fa: C0
    prev = cur;
    cur = {float(double(stepX) + cur.x), float(double(stepY) + cur.y)};
    const double dx = double(cur.x) - goal.x, dy = double(cur.y) - goal.y;
    walked = float(std::sqrt(dy * dy + dx * dx));
    set = lineBit(cur);
  }
  const vector_3d at{prev.x, prev.y, 0.0f};
  return {prev.x, prev.y, GameMap->getTerrainElevation(at)};
}

// MCX.EXE 2.99.7.2601 @ 0x00686940 ?lineOfFire@Mover@@UAEHPAVGameObject@@@Z (Mover::lineOfFire)
// From the mover's position to the target's, with the target's own cells cleared meanwhile. The target's map cell
// is found and never used.
int32_t Mover::lineOfFire(GameObject* target) {
  int32_t tileRow, tileCol, cellRow, cellCol;
  GameMap->worldToMapPos(target->getPosition(), tileRow, tileCol, cellRow, cellCol);
  target->clearLineOfFire();
  const int32_t clear = GameMap->lineOfFire(position, target->getPosition());
  target->restoreLineOfFire();
  return clear;
}

// MCX.EXE 2.99.7.2601 @ 0x006869e0 ?lineOfFire@Mover@@UAEHVvector_3d@@@Z (Mover::lineOfFire)
// To a point (its map cell found and never used, as above).
int32_t Mover::lineOfFire(vector_3d target) {
  int32_t tileRow, tileCol, cellRow, cellCol;
  GameMap->worldToMapPos(target, tileRow, tileCol, cellRow, cellCol);
  return GameMap->lineOfFire(position, target);
}

// MCX.EXE 2.99.7.2601 @ 0x00686a50 ?lineOfSensor@Mover@@UAEXPAVGameObject@@AAJ1@Z (Mover::lineOfSensor)
// From 10 meters above the mover to 10 meters above the target, both out of the way meanwhile (and in the way after,
// whatever they were before).
void Mover::lineOfSensor(GameObject* target, int32_t& terrainBlocks, int32_t& objectBlocks) {
  const vector_3d from{position.x, position.y, float(double(worldUnitsPerMeter) * 10.0 + position.z)};
  const vector_3d there = target->getPosition();
  const vector_3d to{there.x, there.y, float(double(worldUnitsPerMeter) * 10.0 + there.z)};
  setUseMe(0);
  target->setUseMe(0);
  GameMap->lineOfSensor(from, to, terrainBlocks, objectBlocks);
  setUseMe(1);
  target->setUseMe(1);
}

// MCX.EXE 2.99.7.2601 @ 0x0065b730 ?lineOfSight@Mover@@UAEHPAVGameObject@@@Z (Mover::lineOfSight)
// Whether its team sees the target's position.
int32_t Mover::lineOfSight(GameObject* target) {
  if (team == nullptr) return 0;  // FIX (A): no team (the original reads its alignment through null)
  return team->lineOfSight(target->getPosition());
}

// MCX.EXE 2.99.7.2601 @ 0x0065b770 ?lineOfSight@Mover@@UAEHVvector_3d@@@Z (Mover::lineOfSight)
int32_t Mover::lineOfSight(vector_3d target) {
  if (team == nullptr) return 0;  // FIX (A)
  return team->lineOfSight(target);
}

// MCX.EXE 2.99.7.2601 @ 0x0065b850 ?setAlignment@Mover@@UAEXJ@Z (Mover::setAlignment)
void Mover::setAlignment(int32_t newAlignment) {
  BigGameObject::setAlignment(newAlignment);
  // The pilot's side byte is the argument's (the same as the alignment just set).
  if (pilot != nullptr) pilot->alignment = int8_t(newAlignment);
}

// MCX.EXE 2.99.7.2601 @ 0x00687430 ?setTeam@Mover@@UAEJPAVTeam@@@Z (Mover::setTeam)
// Takes the team's side, its sensor joins the team, and the ECM and jammer it carries are the team's again.
int32_t Mover::setTeam(Team* newTeam) {
  team = newTeam;
  // FIX (A): no team (the original reads its alignment through null).
  if (newTeam != nullptr) setAlignment(newTeam->alignment);
  if (sensor != nullptr) {
    sensor->setTeam(team);
    sensor->scanFrequency = ContactUpdateFrequency;
  }
  if (team != nullptr) {
    if (ecmItem != 0xff) ecm = team->addECM(this, inventory[ecmItem].masterId);
    if (jammerItem != 0xff) jammer = team->addJammer(this, inventory[jammerItem].masterId);
  }
  if (pilot != nullptr) pilot->setTeam(newTeam);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006874f0 ?setGroup@Mover@@UAEJPAVMoverGroup@@@Z (Mover::setGroup)
// Joining a group clears its pilot's current tactical order.
int32_t Mover::setGroup(MoverGroup* newGroup) {
  group = newGroup;
  if (newGroup != nullptr && pilot != nullptr) {
    pilot->clearCurTacOrder(0, 0);
    pilot->field1e3c[0] = 0;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00687530 ?setPilot@Mover@@UAEXPAVMechWarrior@@@Z (Mover::setPilot)
// The sensor's range is set again (to its own), and the pilot takes the mover's side and the mover.
void Mover::setPilot(MechWarrior* newPilot) {
  pilot = newPilot;
  if (sensor != nullptr) sensor->setRange(sensor->range);
  // FIX (A): no pilot (the original writes its +0x68 through null).
  if (newPilot == nullptr) return;
  newPilot->alignment = int8_t(alignment);
  newPilot->setVehicle(this);
}

// MCX.EXE 2.99.7.2601 @ 0x00687570 ?setCommanderId@Mover@@UAEXJ@Z (Mover::setCommanderId)
void Mover::setCommanderId(int32_t id) { commanderId = int8_t(id); }

// MCX.EXE 2.99.7.2601 @ 0x00687580 ?getPoint@Mover@@QAEPAV1@XZ (Mover::getPoint)
// Its group's point (the mover leading it), none without a group.
GameObject* Mover::getPoint() {
  if (group == nullptr) return nullptr;
  return group->getPoint();
}

// MCX.EXE 2.99.7.2601 @ 0x0068cc30 ?disable@Mover@@UAEXK@Z (Mover::disable)
// Out of the fight (status 1): the pilot hears of it, the side's "destroyed" cue is set, and a single-player
// enemy mech rolls once (MechSalvageChance) whether it's left whole for salvage; one that isn't has every body
// location destroyed (status 2). docs/movers.md, "Disabled".
void Mover::disable(int32_t cause) {
  if (isDisabled()) return;
  if (pilot != nullptr) pilot->handleAlarm(6, uint32_t(cause));
  status = 1;
  disableThisFrame = 1;
  // FIX (A): no home team (the original reads its id through null): every mover counts as an enemy.
  if (homeTeam != nullptr && alignment == homeTeam->alignment) {
    friendlyDestroyed = 1;
  } else {
    if (events.MPlayer == nullptr && objectClass == 2) {
      if (salvageRoll == -999) salvageRoll = RollDice(MechSalvageChance);
      if (cause == 3 || cause == 2) {
        if (salvageRoll == 0 && events.CantBlowSalvage == 0) {
          for (int32_t i = 0; i < numBodyLocations; i++) destroyBodyLocation(i);
          status = 2;
        } else if (ablGameHooks.addSalvage) {
          ablGameHooks.addSalvage(this);
        }
      } else if (events.CantBlowSalvage == 0 && salvageRoll == 0) {
        for (int32_t i = 0; i < numBodyLocations; i++) destroyBodyLocation(i);
        status = 2;
        if (ablGameHooks.removeSalvage) ablGameHooks.removeSalvage(this, 1);
      }
    }
    enemyDestroyed = 1;
  }
  if (sensor != nullptr) sensor->disable();
}

// MCX.EXE 2.99.7.2601 @ 0x0068cd80 ?shutDown@Mover@@UAEXXZ (Mover::shutDown)
void Mover::shutDown() {
  if (isDisabled() || status == 5 || status == 4) return;
  status = 4;
  shutDownThisFrame = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0068cdb0 ?startUp@Mover@@UAEXXZ (Mover::startUp)
void Mover::startUp() {
  if (isDisabled() || status == 3 || status == 0) return;
  status = 3;
  startUpThisFrame = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00687d40 ?isRevealed@Mover@@UAEHXZ (Mover::isRevealed)
int32_t Mover::isRevealed() {
  // FIX (A): no map place, home team or visibility flags: not revealed (the original reads through address 0).
  if (objPosition == nullptr || homeTeam == nullptr) return 0;
  ByteFlag* const bits = homeTeam->alignment != -1 ? Terrain::terrainVisibleBits : Terrain::ClanVisibleBits;
  if (bits == nullptr) return 0;
  const uint32_t row = uint32_t(objPosition->row), col = uint32_t(objPosition->col);
  if (bits->getFlag(row, col) != 0 || bits->getFlag(row + 1, col) != 0 || bits->getFlag(row + 1, col + 1) != 0)
    return 1;
  return bits->getFlag(row, col + 1) != 0 ? 1 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0068b390 ?weaponInRange@Mover@@UAEJJM@Z (Mover::weaponInRange)
int32_t Mover::weaponInRange(int32_t itemIndex, float distance) {
  const float* const range = MasterComponentList[inventory[itemIndex].masterId].weapon.range;
  if (!x87Below(double(range[0]), double(distance))) return 0;
  if (!x87Below(double(range[1]), double(distance))) return 2;
  if (!x87Below(double(range[2]), double(distance))) return 3;
  return x87Below(double(range[3]), double(distance)) ? 0 : 4;
}

// MCX.EXE 2.99.7.2601 @ 0x0068c230 ?isWeaponWorking@Mover@@UAEHJ@Z (Mover::isWeaponWorking)
int32_t Mover::isWeaponWorking(int32_t itemIndex) {
  if (inventory[itemIndex].broken != 0) return 0;
  return getWeaponShots(itemIndex) != 0 ? 1 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00687f40 ?getInventoryDamage@Mover@@QAEJJ@Z (Mover::getInventoryDamage)
int32_t Mover::getInventoryDamage(int32_t itemIndex) {
  if (itemIndex >= numOther + numWeapons + numAmmos) return 0;
  const MoverInventoryItem& item = inventory[itemIndex];
  return int32_t(MasterComponentList[item.masterId].health) - int32_t(item.health);
}

// MCX.EXE 2.99.7.2601 @ 0x0068cab0 ?ammoExplosion@Mover@@UAEXJ@Z (Mover::ammoExplosion)
// FIX (A): no pilot, no injury; an item outside the inventory explodes nothing; an ammo type outside the totals
// takes nothing from them (the original reads and writes past them). docs/fixes.md.
void Mover::ammoExplosion(int32_t itemIndex) {
  if (pilot != nullptr) pilot->injure(2.0f, 1);
  const int32_t firstAmmo = int32_t(numOther) + int32_t(numWeapons);
  Assert(itemIndex < firstAmmo + numAmmos, uint32_t(itemIndex), " Ammo Index out of range ");
  Assert(itemIndex >= firstAmmo, uint32_t(itemIndex), " Ammo Index too low ");
  if (itemIndex < 0 || itemIndex >= firstAmmo + numAmmos) return;
  MoverInventoryItem& item = inventory[itemIndex];
  const int32_t location = item.field14;
  const int32_t amount = item.amount;
  const double blast = double(crt_ftol(double(MasterComponentList[item.masterId].count.value))) * double(amount);
  const float damage = blast > 254.0 ? 254.0f : float(blast);  // 0x68cb6b
  item.amount = 0;
  const int16_t type = item.ammoType;
  if (type == -1) Fatal(uint32_t(-1), " Bad Ammo Index in Ammo Explosion ", nullptr);
  Assert(type < numAmmoTypes, uint32_t(int32_t(type)), " Too Many Ammo Types ");
  Assert(type >= 0, uint32_t(int32_t(type)), " not enough Ammo Types ");
  if (ammoTypeTotals != nullptr && type >= 0 && type < numAmmoTypes) ammoTypeTotals[type * 3 + 1] -= amount;
  _WeaponShotInfo shot;
  shot.init(nullptr, item.masterId, damage, location, 0.0f);
  handleWeaponHit(&shot, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x0068c1e0 ?isWeaponReady@Mover@@UAEHJ@Z (Mover::isWeaponReady)
int32_t Mover::isWeaponReady(int32_t itemIndex) {
  const MoverInventoryItem& item = inventory[itemIndex];
  if (item.broken != 0) return 0;
  return x87BelowOrEqual(double(item.readyTime), double(events.scenarioTime)) ? 1 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0068c3f0 ?reduceAmmo@Mover@@UAEJJJ@Z (Mover::reduceAmmo)
int32_t Mover::reduceAmmo(int32_t ammoMasterId, int32_t amount) {
  const int32_t first = numWeapons + numOther, end = int32_t(numAmmos) + first;
  int32_t left = amount;
  for (int32_t i = first; i < end; i++) {
    MoverInventoryItem& item = inventory[i];
    if (uint32_t(item.masterId) != uint32_t(ammoMasterId)) continue;
    if (left < item.amount) {
      item.amount = int16_t(item.amount - int16_t(left));
      break;
    }
    left -= item.amount;
    item.amount = 0;
  }
  for (int32_t i = 0; i < numAmmoTypes; i++) {
    if (ammoTypeTotals[i * 3] != ammoMasterId) continue;
    int32_t& total = ammoTypeTotals[i * 3 + 1];
    const int32_t old = total;
    total = old - amount;
    if (old - amount < 1) {
      total = 0;
      calcLongestRangeWeapon();
      calcWeaponEffectiveness(0);
      calcOptimalRange(nullptr);
    }
    return amount;
  }
  return amount;
}

// MCX.EXE 2.99.7.2601 @ 0x0068c4f0 ?deductWeaponShot@Mover@@UAEXJJ@Z (Mover::deductWeaponShot)
void Mover::deductWeaponShot(int32_t itemIndex, int32_t shots) {
  if (shots > 0) reduceAmmo(MasterComponentList[inventory[itemIndex].masterId].weapon.ammoMasterId, shots);
}

// MCX.EXE 2.99.7.2601 @ 0x00687290 ?reduceAntiMissileAmmo@Mover@@UAEXJ@Z (Mover::reduceAntiMissileAmmo)
void Mover::reduceAntiMissileAmmo(int32_t shots) {
  if (shots > 0) reduceAmmo(MasterComponentList[inventory[field150[1]].masterId].weapon.ammoMasterId, shots);
}

// MCX.EXE 2.99.7.2601 @ 0x006872e0 ?fireAntiMissileSystem@Mover@@UAEJJAAJ@Z (Mover::fireAntiMissileSystem)
int32_t Mover::fireAntiMissileSystem(int32_t missiles, int32_t& shot) {
  for (int32_t i = 0; i < int8_t(field150[0]); i++) {
    if (missiles <= 0) continue;
    const MoverInventoryItem& item = inventory[field150[1 + i]];
    if (ammoTypeTotals[item.ammoType * 3 + 1] <= 0) continue;
    const int32_t system = int32_t(item.masterId) == MasterClanAntiMissileSystemID ? 1 : 0;
    for (int32_t k = 0; k < AntiMissileSystemStats[system][0]; k++) missiles += -1 - RandomNumber(6);
    shot = (RandomNumber(6) + 1) * AntiMissileSystemStats[system][1];
  }
  return missiles < 0 ? 0 : missiles;
}

// MCX.EXE 2.99.7.2601 @ 0x0068c770 ?calcAttackChance@Mover@@UAEMPAVGameObject@@JMJMPAJPAVvector_3d@@@Z (its ST0, before a float)
double Mover::attackChanceExact(GameObject* target, int32_t aimLocation, int32_t weapon, float modifiers,
                                int32_t* rangeClass, vector_3d* targetPoint) {
  if (weapon < numOther || weapon >= numOther + numWeapons) return -9999.0;
  vector_3d at;
  if (target != nullptr) {
    at = target->getPosition();
  } else {
    if (targetPoint == nullptr) return -9999.0;
    at = *targetPoint;
  }
  float skill = pilot != nullptr ? float(int32_t(pilot->skills[3])) : 0.0f;  // FIX (A): no pilot, skill 0
  if (events.MPlayer == nullptr && homeTeam != nullptr)  // FIX (A): no home team, the skill as it is
    skill = applyDifficultySkill(skill, getAlignment() == homeTeam->alignment ? 1 : 0);
  const float distance = distanceFrom(at);
  if (rangeClass != nullptr) {
    if (!x87BelowOrEqual(double(distance), double(WeaponRange[0]))) {
      *rangeClass = x87BelowOrEqual(double(distance), double(WeaponRange[1])) ? 1 : 2;
    } else {
      *rangeClass = 0;
    }
  }
  const float* const range = MasterComponentList[inventory[weapon].masterId].weapon.range;
  float rangeModifier;
  if (!x87Below(double(range[0]), double(distance))) return -1.0;
  if (!x87Below(double(range[1]), double(distance))) {
    rangeModifier = WeaponFireModifiers[0];
  } else if (!x87Below(double(range[2]), double(distance))) {
    rangeModifier = WeaponFireModifiers[1];
  } else if (!x87Below(double(range[3]), double(distance))) {
    rangeModifier = WeaponFireModifiers[2];
  } else {
    return -1.0;
  }
  modifiers = float(double(rangeModifier) + double(modifiers));
  const int32_t kind = target != nullptr ? target->objectClass : 0;  // FIX (A): no target to read a class from
  if (aimLocation != -1 && kind == 2) {
    if (aimLocation > -1 && aimLocation <= 7) {
      const float aimModifier = aimLocation == 0 ? WeaponFireModifiers[3]
                                : aimLocation <= 3 ? WeaponFireModifiers[4] : WeaponFireModifiers[5];
      modifiers = float(double(aimModifier) + double(modifiers));
    }
  } else if (target != nullptr) {
    if (kind == 2 || kind == 3 || kind == 4 || kind == 8) {
      const vector_3d v = target->getVelocity();
      if (target == stationaryTarget) {
        const double speed = std::sqrt(double(v.x) * double(v.x) + double(v.y) * double(v.y) + double(v.z) * double(v.z));
        if (x87Equal(speed, 0.0)) {
          stationaryTime = float(double(shell.frameLength) + double(stationaryTime));
        } else {
          stationaryTime = 0.0f;
        }
        if (!x87Equal(double(stationaryTime), 0.0)) {
          double fraction = 1.0;
          if (x87Below(double(stationaryTime), double(MaxStationaryTime)))
            fraction = double(stationaryTime) / double(MaxStationaryTime);
          modifiers = float(double(WeaponFireModifiers[23]) * fraction + double(modifiers));
        }
      } else {
        stationaryTarget = target;
        stationaryTime = 0.0f;
      }
    } else {
      modifiers = float(double(WeaponFireModifiers[6]) + double(modifiers));
    }
  }
  return (double(modifiers) + 100.0) * 0.01 * double(skill);
}

// MCX.EXE 2.99.7.2601 @ 0x0068c770 ?calcAttackChance@Mover@@UAEMPAVGameObject@@JMJMPAJPAVvector_3d@@@Z
float Mover::calcAttackChance(GameObject* target, int32_t aimLocation, float, int32_t weapon, float modifiers,
                              int32_t* rangeClass, vector_3d* targetPoint) {
  return float(attackChanceExact(target, aimLocation, weapon, modifiers, rangeClass, targetPoint));
}

// MCX.EXE 2.99.7.2601 @ 0x0068cde0 ?isWithdrawing@Mover@@UAEHXZ (Mover::isWithdrawing)
// Its pilot's current order is 0x13 (withdraw).
int32_t Mover::isWithdrawing() {
  // FIX (A): no pilot (the original reads its +0x964 through null).
  if (pilot == nullptr) return 0;
  return pilot->curTacOrder.code == 0x13;
}

// MCX.EXE 2.99.7.2601 @ 0x0068ce00 ?getGroupId@Mover@@UAEJXZ (Mover::getGroupId)
int32_t Mover::getGroupId() {
  if (group == nullptr) return -1;
  return group->getId();
}

// MCX.EXE 2.99.7.2601 @ 0x00687ff0 ?getProbeEffect@Mover@@QAEMXZ (Mover::getProbeEffect)
// FIX (A): no inventory or master list, or a part past the list: 0 (the original read through 0 or past the list).
float Mover::getProbeEffect() {
  if (field139 == 0xff) return 0.0f;
  if (inventory == nullptr) return 0.0f;
  const MoverInventoryItem& item = inventory[field139];
  if (item.broken != 0) return 0.0f;
  if (MasterComponentList == nullptr || item.masterId >= NumMasterComponents) return 0.0f;
  return MasterComponentList[item.masterId].sensor.range;
}

// MCX.EXE 2.99.7.2601 @ 0x0068ce20 ?getVitalInfo@Mover@@UAEJPAX@Z (Mover::getVitalInfo)
// The size of its vital-information record: BigGameObject's, its names, 28 bytes for each inventory item and
// nine more, and 8 for each critical space of a mech's eight locations. Nothing is written (BigGameObject's).
int32_t Mover::getVitalInfo(void* info) {
  int32_t size = BigGameObject::getVitalInfo(nullptr);
  // FIX (A): no interface name (the original's strlen reads through null).
  size += int32_t(std::strlen(name)) + (ifaceName != nullptr ? int32_t(std::strlen(ifaceName)) : 0);
  size += 4 * 7 * (numAmmos + numWeapons + numOther + 9);
  for (int32_t spaces : NumLocationCriticalSpaces) size += 8 * spaces;
  if (info != nullptr) BigGameObject::getVitalInfo(info);
  return size;
}

// MCX.EXE 2.99.7.2601 @ 0x0068ceb0 ?setSelected@Mover@@UAEXJ@Z (Mover::setSelected)
// Unselecting a mover another machine runs (localMoverId negative) only starts a one-second timer; it stays
// selected. docs/movers.md, "Quirks".
void Mover::setSelected(int32_t set) {
  if (set == 0 && localMoverId < 0) {
    timeToClearSelection = float(double(events.scenarioTime) + 1.0);
    return;
  }
  selected = set;
  timeToClearSelection = 0.0f;
}

// Word k of the ammo totals, read as the original reads it: an index outside the table reads on through
// objectCache's memory (-1's words are the block's own header, docs/movers.md). FIX (A): 0 with no table (the
// original reads near address 0) or for a word outside objectCache's memory. docs/fixes.md.
int32_t Mover::ammoWord(int64_t k) const {
  if (ammoTypeTotals == nullptr) return 0;
  const uint8_t* p = reinterpret_cast<const uint8_t*>(ammoTypeTotals) + k * 4;
  const uint8_t* start = objectCache->heap;
  if (p < start || p + 4 > start + objectCache->committedSize) return 0;
  int32_t word;
  std::memcpy(&word, p, 4);
  return word;
}

// MCX.EXE 2.99.7.2601 @ 0x0065b940 ?getAmmoType@Mover@@UAEJJ@Z (Mover::getAmmoType)
int32_t Mover::getAmmoType(int32_t ammoIndex) {
  return ammoWord(int64_t(ammoIndex) * 3);
}

// MCX.EXE 2.99.7.2601 @ 0x0065b960 ?getAmmoTypeTotal@Mover@@UAEJJ@Z (Mover::getAmmoTypeTotal)
int32_t Mover::getAmmoTypeTotal(int32_t ammoIndex) {
  return ammoWord(int64_t(ammoIndex) * 3 + 1);
}

// MCX.EXE 2.99.7.2601 @ 0x0065b980 ?getAmmoTypeStart@Mover@@UAEJJ@Z (Mover::getAmmoTypeStart)
int32_t Mover::getAmmoTypeStart(int32_t ammoIndex) {
  return ammoWord(int64_t(ammoIndex) * 3 + 2);
}

int32_t NumRangeRatings = 31;
float RangeRatingIncrement = 30.0f;  // 0x0079189c
float RefitRange = 0;                // 0x007dfe60
float RefitCostArray[3][2] = {};     // 0x007dfe74
float RefitTime = 0;                 // 0x007dfe8c
float RefitAmount = 0;               // 0x007dfe94
float DelayedOrderTime = 1.0f;  // 0x00791790
float MoveTimeOut = 30.0f;  // 0x00793304
float MoveYieldTime = 1.5f;  // 0x00793308
float GroupOrderGoalOffset = 127.0f;  // 0x00791794
float MinRangeIncrement = 30.0f;  // 0x007918a0
float MinRangeModIncrement = 10.0f;  // 0x007918a4
float MaxWeaponRangeMod = 45.0f;  // 0x007918a8
float WeaponFireModifiers[30] = {0.0f, -10.0f, -20.0f, -98.0f, -85.0f, -88.0f, 50.0f, 0.0f, -5.0f, -15.0f, -25.0f, 5.0f, 0.0f, -5.0f, -15.0f, 10.0f, 5.0f, 0.0f, -5.0f, 15.0f, 10.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};  // 0x00790cb8
float RankVersusChassisCombatModifier[4][5] = {{0.0f, 0.0f, -5.0f, -15.0f, -25.0f}, {0.0f, 5.0f, 0.0f, -5.0f, -15.0f}, {0.0f, 10.0f, 5.0f, 0.0f, -5.0f}, {0.0f, 15.0f, 10.0f, 5.0f, 0.0f}};  // 0x00790c64
float SkillSuccess[4] = {};  // 0x007dfeb0
int32_t AimedFireAbort = 0;  // 0x007e36cc
int32_t AimedFireHitTable[3] = {};  // 0x007e36c0
float DisableAttackModifier = 10.0f;  // 0x007918ac
float DisableGunneryModifier = 5.0f;  // 0x007918b0
float SalvageAttackModifier = 30.0f;  // 0x007918b4
float MaxStationaryTime = 0.0f;  // 0x007e3704
int32_t hitLevel[2] = {10, 20};  // 0x007918bc
float PilotingCheckFactor = 1.0f;  // 0x007918b8
int32_t ClusterSizeSRM = 2;  // 0x007918c4
int32_t ClusterSizeLRM = 5;  // 0x007918c8
int32_t AntiMissileSystemStats[2][2] = {{1, 2}, {2, 2}};  // 0x007918cc
char ProfessionalismOffsetTable[5][2] = {{10, 10}, {20, 5}, {30, 0}, {40, 5}, {100, -10}};  // 0x0079322c
char DecorumOffsetTable[5][2] = {{10, 10}, {20, 5}, {30, 0}, {40, 5}, {100, -10}};  // 0x00793238
char AmmoConservationModifiers[2][2] = {{50, -5}, {20, -10}};  // 0x00793244
float PilotCheckHalfRate = 5.0f;  // 0x007918dc
int32_t PilotCheckModifierTable[2] = {25, 25};  // 0x007932d4
float DamageRateFrequency = 10.0f;  // 0x007918e0
int32_t TargetRolo = 0;  // 0x00791798
uint8_t AttitudeEffect[6][6] = {{50, 75, 5, 254, 0, 3}, {40, 60, 10, 255, 1, 5}, {30, 50, 15, 0, 2, 10}, {20, 40, 20, 1, 3, 15}, {10, 25, 25, 1, 4, 20}, {0, 0, 32, 2, 5, 128}};  // 0x007918e4
float CombatUpdateFrequency = 0.25f;  // 0x007932c0
float CommandUpdateFrequency = 6.0f;  // 0x007932c4
float PilotCheckUpdateFrequency = 1.0f;  // 0x007932cc
int32_t IncreaseCap = 0;  // 0x00808778
float MaxPilotSkill = 0.0f;  // 0x0080877c
float MinPilotSkill = 0.0f;  // 0x00808750
int32_t PilotJumpMod = 0;  // 0x007e3700
float SensorModifier[8] = {40.0f, 0.5f, 1.0f, 100.0f, -50.0f, 0.0f, -30.0f, -40.0f};  // 0x0078eefc
float SensorBaseChance = 50.0f;  // 0x00791908
float SensorSkillFactor = 10.0f;  // 0x0079190c
float SensorBlockingObjectModifier = -5.0f;  // 0x00791910
float SensorShutDownMechModifier = -50.0f;  // 0x00791914
float SensorRangeModifier[4][2] = {{0.25f, 50.0f}, {0.15f, 20.0f}, {0.35f, 0.0f}, {0.25f, -25.0f}};  // 0x00791918
float SensorSizeModifier[3][2] = {{25.0f, -10.0f}, {60.0f, 0.0f}, {999.0f, 15.0f}};  // 0x00791938
float SensorBlockingTerrain[2] = {-25.0f, -5.0f};  // 0x00791950
float SkillTry[4] = {};  // 0x007dfe64
float SensorSkill = 0.0f;  // 0x007dfe34
float WeaponHit = 0.0f;  // 0x007e36e8

// MCX.EXE 2.99.7.2601 @ 0x00683e00 ?loadMoverGameSystem@@YAJPAVFitIniFile@@M@Z (loadMoverGameSystem)
int32_t loadMoverGameSystem(FitIniFile* gameSystemFile, float) {
  FitIniFile* file = gameSystemFile;
  int32_t result = file->seekBlock("Pathfinding");
  if (result != 0) return result;
  int32_t longRange[3];
  if ((result = file->readIdLongArray("LongRangeMovementEnabled", longRange, 3)) != 0) return result;
  for (int32_t i = 0; i < 3; i++) LongRangeMovementEnabled[i] = (longRange[i] == 1);  // 0x683e51
  if ((result = file->readIdLong("SimplePathTileRange", SimpleMovePathRange)) != 0) return result;
  if ((result = file->readIdFloat("DelayedOrderTime", DelayedOrderTime)) != 0) return result;
  if (file->readIdFloat("MoveTimeOut", MoveTimeOut) != 0) MoveTimeOut = 30.0f;  // 0x683ea6
  if (file->readIdFloat("MoveYieldTime", MoveYieldTime) != 0) MoveYieldTime = 1.5f;  // 0x683ec5
  if (file->readIdLongArray("GroupMoveTrailLength", GroupMoveTrailLen, 2) != 0) {  // 0x683ed6
    GroupMoveTrailLen[0] = 0;
    GroupMoveTrailLen[1] = 1;
  }
  if (file->readIdLongArray("GroupMoveTrailLength", GroupMoveTrailLen, 2) != 0) {  // 0x683ef9: the same key again
    GroupMoveTrailLen[0] = 0;
    GroupMoveTrailLen[1] = 1;
  }
  if ((result = file->readIdFloat("GroupOrderGoalOffset", GroupOrderGoalOffset)) != 0) return result;
  if ((result = file->readIdFloatArray("MoveMarginOfError", MoveMarginOfError, 2)) != 0) return result;
  for (int32_t i = 0; i < 75; i++) OverlayWeightIndex[i] = i * 9;  // 0x683f50
  if ((result = file->readIdLongArray("OverlayCellCosts", OverlayWeightTable, 0xd2f)) != 0) return result;

  if ((result = file->seekBlock("OptimumRange")) != 0) return result;
  if ((result = file->readIdLong("NumRangeRatings", NumRangeRatings)) != 0) return result;
  if ((result = file->readIdFloat("RangeRatingIncrement", RangeRatingIncrement)) != 0) return result;
  if ((result = file->readIdFloat("MinRangeIncrement", MinRangeIncrement)) != 0) return result;
  if ((result = file->readIdFloat("MinRangeModIncrement", MinRangeModIncrement)) != 0) return result;
  if ((result = file->readIdFloat("MaxWeaponRangeMod", MaxWeaponRangeMod)) != 0) return result;

  result = file->seekBlock("Mover:General");
  Assert(result == 0, 0, "Couldn't find Mover:General block in gamesys.fit");  // 0x684029
  result = file->readIdFloat("BlockCaptureRange", BlockCaptureRange);
  Assert(result == 0, 0, "Couldn't find BlockCaptureRange in Mover:General block in gamesys.fit");
  result = file->readIdFloat("RefitTime", RefitTime);
  Assert(result == 0, 0, "Couldn't find RefitTime in Mover:General block in gamesys.fit");
  result = file->readIdFloat("RefitRange", RefitRange);
  Assert(result == 0, 0, "Couldn't find RefitRange in Mover:General block in gamesys.fit");
  result = file->readIdFloat("RefitAmount", RefitAmount);
  Assert(result == 0, 0, "Couldn't find RefitAmount in Mover:General block in gamesys.fit");
  result = file->readIdFloat("RefitVehicleArmorCost", RefitCostArray[0][0]);
  Assert(result == 0, 0, "Couldn't find RefitVehicleArmorCost in Mover:General block in gamesys.fit");
  result = file->readIdFloat("RefitVehicleInternalCost", RefitCostArray[1][0]);  // 0x7dfe7c
  Assert(result == 0, 0, "Couldn't find RefitVehicleInternalCost in Mover:General block in gamesys.fit");
  result = file->readIdFloat("RefitVehiclePointsToAmmo", RefitCostArray[2][0]);  // 0x7dfe84
  Assert(result == 0, 0, "Couldn't find RefitVehiclePointsToAmmo in Mover:General block in gamesys.fit");
  result = file->readIdFloat("RefitBayArmorCost", RefitCostArray[0][1]);  // 0x7dfe78
  Assert(result == 0, 0, "Couldn't find RefitBayArmorCost in Mover:General block in gamesys.fit");
  result = file->readIdFloat("RefitBayInternalCost", RefitCostArray[1][1]);  // 0x7dfe80
  Assert(result == 0, 0, "Couldn't find RefitBayInternalCost in Mover:General block in gamesys.fit");
  result = file->readIdFloat("RefitBayAmmoCost", RefitCostArray[2][1]);  // 0x7dfe88
  Assert(result == 0, 0, "Couldn't find RefitBayAmmoCost in Mover:General block in gamesys.fit");

  if ((result = file->seekBlock("Mover:FireWeapon")) != 0) return result;
  if (file->readIdFloatArray("WeaponFireModifiers", WeaponFireModifiers, 0x1e) == 0) {  // 0x6841ea
    for (int32_t row = 0; row < 4; row++)
      for (int32_t k = 0; k < 4; k++) RankVersusChassisCombatModifier[row][1 + k] = WeaponFireModifiers[7 + row * 4 + k];  // 0x6841f1
  }
  if ((result = file->readIdFloatArray("FireArc", FireArc, 3)) != 0) return result;
  for (int32_t i = 0; i < 3; i++) FireArc[i] = float(double(FireArc[i]) * 0.5);  // 0x68423f
  if ((result = file->readIdLong("AimedFireAbort", AimedFireAbort)) != 0) return result;
  if ((result = file->readIdLongArray("AimedFireHitTable", AimedFireHitTable, 3)) != 0) return result;
  if ((result = file->readIdFloat("DisableAttackModifier", DisableAttackModifier)) != 0) return result;
  if ((result = file->readIdFloat("DisableGunneryModifier", DisableGunneryModifier)) != 0) return result;
  if ((result = file->readIdFloat("SalvageAttackModifier", SalvageAttackModifier)) != 0) return result;
  if ((result = file->readIdFloat("MaxStationaryTime", MaxStationaryTime)) != 0) return result;

  if ((result = file->seekBlock("Mover:Damage")) != 0) return result;
  if ((result = file->readIdLongArray("HitLevel", hitLevel, 2)) != 0) return result;
  if ((result = file->readIdFloat("PilotingCheckFactor", PilotingCheckFactor)) != 0) return result;

  if ((result = file->seekBlock("Components")) != 0) return result;
  if ((result = file->readIdLong("ClusterSizeSRM", ClusterSizeSRM)) != 0) return result;
  ClusterSizeSRM = 2;  // 0x68436b
  if ((result = file->readIdLong("ClusterSizeLRM", ClusterSizeLRM)) != 0) return result;
  ClusterSizeLRM = 5;  // 0x684390
  if ((result = file->readIdLongArray("InnerSphereAntiMissile", &AntiMissileSystemStats[0][0], 2)) != 0) return result;
  if ((result = file->readIdLongArray("ClanAntiMissile", &AntiMissileSystemStats[1][0], 2)) != 0) return result;

  if ((result = file->seekBlock("Warrior")) != 0) return result;
  if (file->readIdFloat("DefaultAttackRadius", DefaultAttackRadius) != 0) DefaultAttackRadius = 275.0f;  // 0x6843eb
  if ((result = file->readIdFloatArray("WarriorRankScale", WarriorRankScale, 4)) != 0) return result;
  char table[12] = {};
  if ((result = file->readIdCharArray("ProfessionalismTable", table, 10)) != 0) return result;
  std::memcpy(ProfessionalismOffsetTable, table, 10);  // 0x684434
  if ((result = file->readIdCharArray("DecorumTable", table, 10)) != 0) return result;
  std::memcpy(DecorumOffsetTable, table, 10);  // 0x68446a
  if ((result = file->readIdCharArray("AmmoTable", table, 4)) != 0) return result;
  std::memcpy(AmmoConservationModifiers, table, 4);  // 0x6844a5
  if ((result = file->readIdFloat("PilotCheckHalfRate", PilotCheckHalfRate)) != 0) return result;
  if ((result = file->readIdLongArray("PilotCheckModifiers", PilotCheckModifierTable, 2)) != 0) return result;
  if ((result = file->readIdFloat("DamageRateFrequency", DamageRateFrequency)) != 0) return result;
  char attitude[36];
  if ((result = file->readIdCharArray("AttitudeEffect", attitude, 0x24)) != 0) return result;
  std::memcpy(AttitudeEffect, attitude, 36);  // 0x684517
  if ((result = file->readIdFloat("MovementUpdateFrequency", MovementUpdateFrequency)) != 0) return result;
  if ((result = file->readIdFloat("CombatUpdateFrequency", CombatUpdateFrequency)) != 0) return result;
  if ((result = file->readIdFloat("CommandUpdateFrequency", CommandUpdateFrequency)) != 0) return result;
  if ((result = file->readIdFloat("ContactUpdateFrequency", ContactUpdateFrequency)) != 0) return result;
  if ((result = file->readIdFloat("PilotCheckUpdateFrequency", PilotCheckUpdateFrequency)) != 0) return result;
  if ((result = file->readIdFloatArray("FireOddsTable", FireOddsTable, 5)) != 0) return result;
  result = file->readIdLong("SkillIncreaseCap", IncreaseCap);
  Assert(result == 0, uint32_t(result), " Couldn't find SkillCap variable in Warrior block of gamesys.fit ");  // 0x6845cd
  result = file->readIdFloat("SkillMax", MaxPilotSkill);
  Assert(result == 0, uint32_t(result), " Couldn't find SkillMax variable in Warrior block of gamesys.fit ");
  result = file->readIdFloat("SkillMin", MinPilotSkill);
  Assert(result == 0, uint32_t(result), " Couldn't find SkillMin variable in Warrior block of gamesys.fit ");
  result = file->readIdLong("JumpSkillMod", PilotJumpMod);
  Assert(result == 0, uint32_t(result), " Couldn't find JumpSkillMod variable in Warrior block of gamesys.fit ");

  if ((result = file->seekBlock("Sensors")) != 0) return result;
  char automaticSuccess = 0;
  if ((result = file->readIdChar("AutomaticSuccess", automaticSuccess)) != 0) return result;
  SensorAutomaticSuccess = (automaticSuccess == 1);  // 0x684693
  if ((result = file->readIdCharArray("SensorSkillMoveRange", reinterpret_cast<char*>(SensorSkillMoveRange), 4)) != 0)
    return result;
  if ((result = file->readIdFloatArray("SensorSkillMoveFactor", &SensorSkillMoveFactor[0][0], 8)) != 0) return result;
  if ((result = file->readIdFloatArray("SensorModifiers", SensorModifier, 8)) != 0) return result;
  if ((result = file->readIdFloat("BaseSensorRollTarget", SensorBaseChance)) != 0) return result;
  if ((result = file->readIdFloat("SensorSkillFactor", SensorSkillFactor)) != 0) return result;
  if ((result = file->readIdFloat("BlockingObjectModifier", SensorBlockingObjectModifier)) != 0) return result;
  if ((result = file->readIdFloat("ShutdownMech", SensorShutDownMechModifier)) != 0) return result;
  float rangeModifier[8];
  if ((result = file->readIdFloatArray("SensorRangeModifier", rangeModifier, 8)) != 0) return result;
  std::memcpy(SensorRangeModifier, rangeModifier, sizeof rangeModifier);  // 0x684761
  float sizeModifier[6];
  if ((result = file->readIdFloatArray("SizeModifier", sizeModifier, 6)) != 0) return result;
  std::memcpy(SensorSizeModifier, sizeModifier, sizeof sizeModifier);  // 0x684797
  int32_t masterIds[9];
  if ((result = file->readIdLongArray("SensorMasterIDs", masterIds, 9)) != 0) return result;
  if ((result = file->readIdFloatArray("BlockingTerrainModifiers", SensorBlockingTerrain, 2)) != 0) return result;

  result = file->seekBlock("Skills");
  if (result != 0) Fatal(uint32_t(result), "Couldn't find skill block in gamesys.fit");  // 0x6847fb
  if ((result = file->readIdFloatArray("Skill Attempt", SkillTry, 4)) != 0) return result;
  if ((result = file->readIdFloatArray("Skill Success", SkillSuccess, 4)) != 0) return result;
  if ((result = file->readIdFloat("WeaponHit", WeaponHit)) != 0) return result;
  if ((result = file->readIdFloatArray("KillSkillValues", KillSkill, 6)) != 0) return result;
  return file->readIdFloat("Sensor Contact Skill", SensorSkill);
}

// ---- The weapons (MC1-109: what Elemental::init(FitIniFile) reaches). docs/movers.md, "The weapons".

// MCX.EXE 2.99.7.2601 @ 0x0068b760 ?getWeaponShots@Mover@@UAEJJ@Z (Mover::getWeaponShots)
// The shots a weapon has left: its ammo type's total, 9999 for one that takes none; -1 for an item that isn't a weapon.
int32_t Mover::getWeaponShots(int32_t weaponIndex) {
  if (isWeaponIndex(weaponIndex) == 0) return -1;
  const MoverInventoryItem& item = inventory[weaponIndex];
  if (MasterComponentList[item.masterId].weapon.missileType == 0) return 9999;
  return ammoWord(int64_t(item.ammoType) * 3 + 1);  // an unmatched type (-1) reads the block's header
}

// MCX.EXE 2.99.7.2601 @ 0x0068b7d0 ?getWeaponAmmoLevel@Mover@@UAEMJ@Z (Mover::getWeaponAmmoLevel)
double Mover::getWeaponAmmoLevel(int32_t weaponIndex) {
  if (isWeaponIndex(weaponIndex) == 0) return -1.0;
  const int64_t type = inventory[weaponIndex].ammoType;  // +0x0e
  return double(ammoWord(type * 3 + 1)) / double(ammoWord(type * 3 + 2));  // 0x68b812: fild, fidiv
}

// MCX.EXE 2.99.7.2601 @ 0x0068b820 ?calcWeaponEffectiveness@Mover@@UAEXH@Z (Mover::calcWeaponEffectiveness)
// The weapons' effectiveness, each scaled by the pilot's gunnery: with setMax, every weapon's, kept as the most it
// can be; else the working ones' with shots, and the pilot says so when it's none (0x23) or under half (0x22).
void Mover::calcWeaponEffectiveness(int32_t setMax) {
  effectivenessTime = events.scenarioTime;
  const float skill = pilot != nullptr ? float(double(pilot->skills[3]) * 0.02) : 1.0f;
  int32_t sum = 0;
  for (int32_t i = numOther; i < numOther + numWeapons; ++i) {
    if (setMax == 0 && (inventory[i].broken != 0 || getWeaponShots(i) <= 0)) continue;
    sum = crt_ftol(double(inventory[i].effectiveness) * double(skill) + double(sum));
  }
  if (setMax != 0) {
    maxWeaponEffectiveness = float(sum);
    return;
  }
  weaponEffectiveness = float(sum);
  if (sum == 0)
    playMessage(0x23, 0);
  else if (!(double(sum) >= double(maxWeaponEffectiveness) * 0.5))  // (a NaN maximum: under half)
    playMessage(0x22, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x0068b950 ?calcWeaponRangeRatings@Mover@@UAEXXZ (Mover::calcWeaponRangeRatings)
void Mover::calcWeaponRangeRatings() {
  const int32_t first = numOther, end = first + numWeapons;
  for (int32_t i = first; i < end; ++i) {
    const MoverInventoryItem& item = inventory[i];
    const MasterComponent& part = MasterComponentList[item.masterId];
    float* rating = static_cast<float*>(item.data);
    // FIX (A): docs/fixes.md (calcWeaponRangeRatings): no ratings block, none written; no pilot, a gunnery of 0.
    if (rating == nullptr) continue;
    for (int32_t k = 0; k < NumRangeRatings; ++k, rating += 2) {
      const double skill = double(pilot != nullptr ? int32_t(pilot->skills[3]) : 0);  // 0x68b99c
      const float range = float(double(float(k)) * double(RangeRatingIncrement));  // 0x68b9c5
      double value = skill;
      if (!x87Below(part.weapon.range[0], range) ||
          (x87Below(part.weapon.range[1], range) && x87Below(part.weapon.range[2], range) &&
           x87Below(part.weapon.range[3], range)))
        value = skill - 1000.0;  // 0x68ba07
      rating[0] = float(value);
      rating[1] = float(double(part.weapon.damage) * value * 10.0 / double(part.weapon.recycleTime));
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0068c1a0 ?isWeaponMissile@Mover@@UAEHJ@Z (Mover::isWeaponMissile)
// FIX (A): no inventory or master list, an item past the inventory, or a part past the list: 0 (the original read
// through 0 or past them).
int32_t Mover::isWeaponMissile(int32_t itemIndex) {
  if (inventory == nullptr || MasterComponentList == nullptr) return 0;
  if (itemIndex < 0 || itemIndex >= int32_t(numOther) + int32_t(numWeapons) + int32_t(numAmmos)) return 0;
  const int32_t id = inventory[itemIndex].masterId;
  if (id >= NumMasterComponents) return 0;
  return MasterComponentList[id].form == 9 ? 1 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0068c270 ?startWeaponRecycle@Mover@@UAEXJ@Z (Mover::startWeaponRecycle)
// FIX (A): no inventory or master list, or a part past the list: nothing (the original read through 0 or past the list).
void Mover::startWeaponRecycle(int32_t itemIndex) {
  if (inventory == nullptr || MasterComponentList == nullptr) return;
  MoverInventoryItem& item = inventory[itemIndex];
  if (item.masterId >= NumMasterComponents) return;
  item.readyTime = float(double(MasterComponentList[item.masterId].weapon.recycleTime) + double(events.scenarioTime));
}

// MCX.EXE 2.99.7.2601 @ 0x00687a50 ?addCriticalHitChunk@Mover@@QAEJJJJ@Z (Mover::addCriticalHitChunk)
// FIX (A): a full list answers after the Fatal (the original writes into the next list).
int32_t Mover::addCriticalHitChunk(int32_t which, int32_t part, int32_t critical) {
  const int32_t count = numCriticalHitChunks[which];
  if (count == 0x80) {
    Fatal(0, " Mover::addCriticalHitChunk--Too many criticalhit chunks ", nullptr);
    return count;
  }
  criticalHitChunks[which][count] = uint8_t(uint8_t(part << 4) + uint8_t(critical));
  return ++numCriticalHitChunks[which];
}

// MCX.EXE 2.99.7.2601 @ 0x0068ba50 ?calcAmmoTotals@Mover@@UAEXXZ (Mover::calcAmmoTotals)
// The ammo types its weapons use, in the order they first appear (each its master id, then its total and starting
// amount: the ammo items' amounts, or 9999 for a weapon that takes none), into a new block from objectCache. Only
// with weapons (else the count is 0 and the old table left).
void Mover::calcAmmoTotals() {
  numAmmoTypes = 0;
  if (numWeapons == 0) return;
  constexpr int32_t MAX_TYPES = 100;  // the original's table on the stack
  int32_t types[MAX_TYPES * 3];
  const int32_t first = numOther, end = numOther + numWeapons;
  for (int32_t i = first; i < end; ++i) {
    const MasterComponent& part = MasterComponentList[inventory[i].masterId];
    const int32_t n = numAmmoTypes;
    int32_t k = 0;
    while (k < n && types[k * 3] != part.weapon.ammoMasterId) ++k;
    if (k < n) continue;
    // FIX (A): a 101st ammo type isn't kept (the original writes past its table on the stack).
    if (n >= MAX_TYPES) continue;
    types[n * 3] = part.weapon.ammoMasterId;
    types[n * 3 + 1] = types[n * 3 + 2] = part.weapon.missileType == 0 ? 9999 : 0;
    numAmmoTypes = int8_t(n + 1);
  }
  const int32_t n = numAmmoTypes;
  for (int32_t i = end; i < end + numAmmos; ++i) {
    for (int32_t k = 0; k < n; ++k) {
      if (types[k * 3] == inventory[i].masterId) {
        types[k * 3 + 1] += inventory[i].amount;
        types[k * 3 + 2] += inventory[i].amount;
        break;
      }
    }
  }
  ammoTypeTotals = static_cast<int32_t*>(objectCache->malloc(uint32_t(n * 0xc)));
  if (ammoTypeTotals == nullptr) {
    Fatal(0, " No RAM for ammo type list ");
    return;  // FIX (A): no copy (the original copies the types through 0); numAmmoTypes is kept, as there
  }
  std::memcpy(ammoTypeTotals, types, size_t(n) * 0xc);
}

// MCX.EXE 2.99.7.2601 @ 0x0068bf70 ?calcLongestRangeWeapon@Mover@@UAEJXZ (Mover::calcLongestRangeWeapon)
// Of the working weapons with shots: the one with the longest long range (+0x140), the one with the shortest short
// range (+0x141), and the largest minimum range (+0x13c). Answers the first.
int32_t Mover::calcLongestRangeWeapon() {
  longRangeWeapon = shortRangeWeapon = 0xff;
  minRange = 0.0f;
  float longest = 0.0f, shortest = 1000000.0f;
  for (int32_t i = numOther; i < numOther + numWeapons; ++i) {
    if (inventory[i].broken != 0 || getWeaponShots(i) <= 0) continue;
    const float* range = MasterComponentList[inventory[i].masterId].weapon.range;
    if (range[3] > longest) {
      longest = range[3];
      longRangeWeapon = uint8_t(i);
    }
    if (!(range[1] >= shortest)) {  // (a NaN range counts as shorter)
      shortRangeWeapon = uint8_t(i);
      shortest = range[1];
    }
    if (range[0] > minRange) minRange = range[0];
  }
  return longRangeWeapon;
}

// MCX.EXE 2.99.7.2601 @ 0x0065ba70 ?getJumpRange@Mover@@UAEMPAJ0@Z (Mover::getJumpRange)
// A mover that can't jump: 8 offsets, no cost, no range.
float Mover::getJumpRange(int32_t* numOffsets, int32_t* jumpCost) {
  if (numOffsets != nullptr) *numOffsets = 8;
  if (jumpCost != nullptr) *jumpCost = 0;
  return 0.0f;
}

// MCX.EXE 2.99.7.2601 @ 0x00686ca0 ?handleTacticalOrder@Mover@@UAEJVTacticalOrder@@JH@Z (Mover::handleTacticalOrder)
// The order, by its origin (+0x14): 0 the player's, 1 the general one, 2 an alarm's (priority is its second argument,
// 0x686f5d). A move (2), a way path (3, 6, 7), a jump (4, 5) or an attack (0x10, which jumps when its kind is 1) is
// told whether this mover can carry it out (a message to the pilot, 0x1b or 0x1f when not); the codes between are
// passed on as they are. docs/movers.md.
int32_t Mover::handleTacticalOrder(TacticalOrder order, int32_t priority, int32_t pack) {
  if (pack != 0) order.pack(nullptr, nullptr);  // 0x686cbf
  if (events.MPlayer != nullptr && static_cast<MultiPlayer*>(events.MPlayer)->isServer == 0) {  // 0x686cc4
    order.pack(nullptr, nullptr);  // 0x686cde
    TacticalOrder unpacked;  // FIX (A): the fields init and unpack leave are zeros (the original's, its stack's)
    unpacked.init();  // 0x686ce9
    unpacked.field134 = order.field134;  // 0x686cfa (ebp-0x44)
    unpacked.field130 = order.field130;  // 0x686d03 (ebp-0x48)
    unpacked.unpack();  // 0x686d06
    unpacked.destroy();
  }
  int32_t message = -1;
  int32_t carryOut = 1;
  const auto cannotMove = [&] {
    if (isDisabled() != 0 && canMove() == 0) {  // 0x686d66, 0x686d78
      message = 0x1f;
      carryOut = 0;
    }
  };
  switch (order.code) {
    case 1:
    case 8: case 9: case 10: case 11: case 12: case 13: case 14: case 15:
    case 0x11: case 0x12: case 0x13:
    case 0x15: case 0x16: case 0x17: case 0x18: case 0x19:
      break;
    case 2:
      if (field18c != -1)  // 0x686d4b
        order.field8 = float(double(field18c) * double(DelayedOrderTime) + double(events.scenarioTime));  // 0x686d50
      cannotMove();
      break;
    case 3:
    case 6:
    case 7:
      cannotMove();
      break;
    case 4:
    case 5: {
      int32_t canJump = objectClass == 2;  // 0x686d93
      GameObject* const target = order.target;  // +0x11c
      if (target != nullptr && (target->objectClass == 2 || target->objectClass == 3 || target->objectClass == 4 ||
                                target->objectClass == 8)) {  // 0x686dab
        if (target->getTeam() == getTeam()) canJump = 0;  // vt +0x68, 0x686dd0
      }
      const float range = getJumpRange(nullptr, nullptr);  // vt +0x340, 0x686de3
      if (double(distanceFrom(order.getWayPoint(0))) > double(range)) canJump = 0;  // vt +0xd8, 0x686e0a: 0x41, a NaN keeps it
      bool blocked = false;
      if (objectClass == 2 && GameMap != nullptr) {  // 0x686e16. FIX (A): no map
        int32_t tileRow, tileCol, cellRow, cellCol;
        GameMap->worldToMapPos(order.getWayPoint(0), tileRow, tileCol, cellRow, cellCol);  // 0x686e4b
        blocked = GameMap->cellAt(tileRow, tileCol).getCellPassable(cellRow, cellCol) == 0;  // 0x686e84
      }
      if (blocked || canJump == 0) {  // 0x686e90, 0x686e92
        message = 0x1b;
        carryOut = 0;
      }
      cannotMove();
      break;
    }
    case 0x10:
      if (order.attackKind == 1) {  // 0x686ec4
        order.code = 5;
        order.fieldec = 0;
        order.fieldd8 = 0;
        if (order.target != nullptr) order.setWayPoint(0, order.target->getPosition());  // vt +0x6c, 0x686ef4
      }
      break;
    default: {
      char text[0x140];
      std::snprintf(text, sizeof text, "Mover::handleTacticalOrder->Bad TacOrder Code (%d)", order.code);  // 0x792508
      Assert(0, 1, text, nullptr);  // 0x68723a
      order.destroy();
      return 1;
    }
  }
  MechWarrior* const warrior = pilot;  // +0x124
  if (warrior != nullptr) warrior->radioMessage(message, 1);  // 0x686f25
  if (warrior != nullptr && events.MPlayer != nullptr) order.setId(warrior);  // 0x686f37. FIX (A): docs/fixes.md (Mover::handleTacticalOrder)
  if (carryOut != 0 && warrior != nullptr) {  // 0x686f3c
    switch (order.origin) {  // 0x686f47
      case 0:
        if (pack != 0) {  // 0x6870b3
          warrior->addQueuedTacOrder(order);  // 0x6871cd
          warrior->fieldd7c = 1;  // 0x6871d5
          order.destroy();
          return 0;
        }
        warrior->setPlayerTacOrder(order, 0);  // 0x687204
        break;
      case 1:
        warrior->setGeneralTacOrder(order);  // 0x68709b
        order.destroy();
        return 0;
      case 2:
        warrior->setAlarmTacOrder(order, priority);  // 0x686f77
        order.destroy();
        return 0;
      default:
        break;
    }
  }
  order.destroy();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0066dee0 ?setLastValidPosition@Mover@@QAEXVvector_3d@@@Z (Mover::setLastValidPosition)
void Mover::setLastValidPosition(vector_3d newPosition) { lastValidPosition = newPosition; }

uint8_t* Mover::originalByte(int32_t offset) {
  struct Field {
    int32_t off, size;
    void* (*at)(Mover*);
  };
#define MF(off, member) Field{off, int32_t(sizeof(Mover::member) < 4 ? sizeof(Mover::member) : \
                                            std::is_pointer_v<decltype(Mover::member)> ? 4 : sizeof(Mover::member)), \
                              [](Mover* m) -> void* { return &m->member; }}
  static const Field fields[] = {
      MF(0xc8, name), MF(0xec, damageRateTally), MF(0xf0, damageRateCheckTime), MF(0xf4, field_f4), MF(0xf8, body),
      MF(0xfc, numBodyLocations), MF(0x100, field100), MF(0x104, field104), MF(0x10c, armor),
      MF(0x110, numArmorLocations), MF(0x114, inventory), MF(0x118, numOther), MF(0x119, numWeapons),
      MF(0x11a, numAmmos), MF(0x11c, ammoTypeTotals), MF(0x120, numAmmoTypes), MF(0x124, pilot), MF(0x128, sensor),
      MF(0x12c, jammer), MF(0x130, ecm), MF(0x134, field134), MF(0x138, ecmItem), MF(0x139, field139),
      MF(0x13a, jammerItem), MF(0x13b, field13b), MF(0x13c, minRange), MF(0x140, longRangeWeapon),
      MF(0x141, shortRangeWeapon), MF(0x142, field142), MF(0x144, maxWeaponEffectiveness),
      MF(0x148, weaponEffectiveness), MF(0x14c, optimalRange), MF(0x150, field150), MF(0x170, field170),
      MF(0x174, field174), MF(0x178, maxMoveSpeed), MF(0x17c, shutDownThisFrame), MF(0x180, startUpThisFrame),
      MF(0x184, disableThisFrame), MF(0x188, group), MF(0x18c, field18c), MF(0x190, field190), MF(0x194, commanderId),
      MF(0x198, pilotCheckModifier), MF(0x19c, field19c), MF(0x1a0, field1a0), MF(0x1a4, field1a4),
      MF(0x1a8, field1a8), MF(0x1ac, field1ac), MF(0x1b0, field1b0), MF(0x1b4, effectivenessTime),
      MF(0x1b8, field1b8), MF(0x1bc, challenger), MF(0x1c0, field1c0), MF(0x1c4, appearance), MF(0x1c8, control),
      MF(0x1cc, dynamics), MF(0x1d0, field1d0),
  };
#undef MF
  for (const Field& f : fields)
    if (offset >= f.off && offset < f.off + f.size) return static_cast<uint8_t*>(f.at(this)) + (offset - f.off);
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00684880 ?getMoverFromPartId@@YAPAVMover@@J@Z (getMoverFromPartId)
// The roster's mover for ids 1 to 0xfff.
Mover* getMoverFromPartId(int32_t partId) {
  if (partId <= 0 || partId > 0xfff) return nullptr;
  // FIX (A): ids 1 to 0x1ff read the 0x7fc bytes before the roster in the original (another table's).
  if (partId < 0x200) return nullptr;
  return static_cast<Mover*>(MoverRoster[partId - 0x200]);
}

// ---- The path locks (docs/movers.md "Path locks"). A movement cell's lock bit is word1 bit 15 + k of its tile.

namespace {


// The movement cell's (counted from the map's top left) lock bit, through cellAt (FIX (A) off the map's memory).
int32_t mapCellLocked(int32_t cellRow, int32_t cellCol) {
  const int32_t row = cellRow >= 0 ? cellRow / 3 : -((2 - cellRow) / 3);
  const int32_t col = cellCol >= 0 ? cellCol / 3 : -((2 - cellCol) / 3);
  return GameMap->getCellPathLocked(row, col, cellRow - row * 3, cellCol - col * 3) != 0;
}

// The 3x3 a movement cell's lock covers: the original writes out each of the nine cell positions (a cell row or
// column other than 0 or 1 is taken as 2); the cells and what they answer are the same.
int32_t clampCell(int32_t c) { return c == 0 || c == 1 ? c : 2; }

}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006895e0 ?getAdjacentCellPathLocked@Mover@@UAEHJJJJJ@Z (Mover::getAdjacentCellPathLocked)
// Whether the neighbor in direction dir (adjCellTable) of the movement cell is locked.
int32_t Mover::getAdjacentCellPathLocked(int32_t row, int32_t col, int32_t cellRow, int32_t cellCol, int32_t dir) {
  const int32_t cell = cellRow * 3 + cellCol;
  if (cell < 0 || cell > 8 || dir < 0 || dir > 7) return 0;  // FIX (A): the original read past adjCellTable
  const int32_t* e = adjCellTable[cell][dir];
  return GameMap->getCellPathLocked(row + e[0], col + e[1], e[2], e[3]) != 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00689650 ?getPathLocked@Mover@@UAEHJJJJJ@Z (Mover::getPathLocked)
// Whether the movement cell is locked (radius 1), or any of the nine around it (radius 3); radius 5 never.
int32_t Mover::getPathLocked(int32_t row, int32_t col, int32_t cellRow, int32_t cellCol, int32_t radius) {
  if (radius == 1) return GameMap->getCellPathLocked(row, col, cellRow, cellCol) != 0;
  if (radius != 3) {
    if (radius != 5) Fatal(0, " Bad PathLock Radius ", nullptr);
    return 0;
  }
  const int32_t r = row * 3 + clampCell(cellRow), c = col * 3 + clampCell(cellCol);
  for (int32_t dr = -1; dr <= 1; dr++) {
    for (int32_t dc = -1; dc <= 1; dc++) {
      if (mapCellLocked(r + dr, c + dc)) return 1;
    }
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0068a170 ?setPathLock@Mover@@UAEXJJJJHJ@Z (Mover::setPathLock)
// Locks (set not 0) or frees the movement cell (radius 1) or the nine around it (radius 3); radius 5 nothing.
void Mover::setPathLock(int32_t row, int32_t col, int32_t cellRow, int32_t cellCol, int32_t set, int32_t radius) {
  const uint32_t value = set != 0;
  if (radius == 1) {
    GameMap->setCellPathLocked(row, col, cellRow, cellCol, value);
    return;
  }
  if (radius != 3) {
    if (radius != 5) Fatal(0, " Bad PathLock Diameter ", nullptr);
    return;
  }
  const int32_t r = row * 3 + clampCell(cellRow), c = col * 3 + clampCell(cellCol);
  for (int32_t mr = r - 1; mr <= r + 1; mr++) {
    for (int32_t mc = c - 1; mc <= c + 1; mc++) {
      const int32_t tr = mr >= 0 ? mr / 3 : -((2 - mr) / 3);
      const int32_t tc = mc >= 0 ? mc / 3 : -((2 - mc) / 3);
      GameMap->setCellPathLocked(tr, tc, mr - tr * 3, mc - tc * 3, value);  // (guarded off the map's memory)
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0068ae10 ?updatePathLock@Mover@@UAEXH@Z (Mover::updatePathLock)
// Locks (or frees) where it stands (crashBlockSelf's radius) and, freeing or with its pilot's +0x1dc4 at -1 or
// below, the steps ahead (crashBlockPath). A mech in a jump does nothing.
void Mover::updatePathLock(int32_t set) {
  if (objectClass == 2 && isJumping(nullptr) != 0) return;  // 0x68ae18: [+4] == 2, then +0x8b4
  if (objPosition != nullptr) {
    setPathLock(objPosition->row, objPosition->col, objPosition->cellRow, objPosition->cellCol, set, crashBlockSelf);
  }
  // Its pilot's path asked for and not used: the asking still moves on to the next path when this one is done. No
  // pilot: FIX (A), no path and its field read as 0.
  movePathOf(pilot);
  if (set == 0 || !((pilot != nullptr ? pilot->moveOrders.yieldUntil : 0.0f) > -1.0f))
    setPathRangeLock(set, crashBlockPath);
}

// MCX.EXE 2.99.7.2601 @ 0x0068abc0 ?getPathRangeLock@Mover@@UAEHJPAH@Z (Mover::getPathRangeLock)
int32_t Mover::getPathRangeLock(int32_t range, int32_t* lockingMover) {
  MovePath* path = movePathOf(pilot);
  return path != nullptr ? path->isLocked(-1, range, lockingMover) : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0068abf0 ?setPathRangeLock@Mover@@UAEJHJ@Z (Mover::setPathRangeLock)
// set 0: frees the steps it has locked. Otherwise frees them first, then locks its path's next range steps (from the
// current one, to the last when not paused), recording each; a step already locked: -1, the ones before it kept.
int32_t Mover::setPathRangeLock(int32_t set, int32_t range) {
  MovePath* path = movePathOf(pilot);
  if (set == 0) {
    // FIX (A): at most the ten records there are (the original read on into the fields after).
    const int32_t n = pathLockLength < 10 ? pathLockLength : 10;
    for (int32_t i = 0; i < n; i++) {
      const int32_t* s = pathLockList[i];
      GameMap->setCellPathLocked(s[0], s[1], s[2], s[3], 0);
    }
    pathLockLength = 0;
    return 0;
  }
  if (pathLockLength > 0) setPathRangeLock(0, 0);
  if (path == nullptr || path->numSteps <= 0) return 0;
  int32_t i = path->curStep;
  int32_t end = i + range;
  if (path->numStepsWhenNotPaused <= end) end = path->numStepsWhenNotPaused;
  pathLockLength = 0;
  for (; i < end; i++) {
    if (pathLockLength >= 10) break;  // FIX (A): ten records; the original wrote on into the fields after
    const PathStep s = path->step(i);
    if (GameMap->getCellPathLocked(s.tileRow, s.tileCol, s.cellRow, s.cellCol) != 0) return -1;
    GameMap->setCellPathLocked(s.tileRow, s.tileCol, s.cellRow, s.cellCol, 1);
    int32_t* rec = pathLockList[pathLockLength++];
    rec[0] = s.tileRow, rec[1] = s.tileCol, rec[2] = s.cellRow, rec[3] = s.cellCol;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0068aea0 ?getPathRangeBlocked@Mover@@UAEHJPAH@Z (Mover::getPathRangeBlocked)
int32_t Mover::getPathRangeBlocked(int32_t range, int32_t* blockingMover) {
  MovePath* path = movePathOf(pilot);
  return path != nullptr ? path->isBlocked(-1, range, blockingMover) : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0068aed0 ?updateHustleTime@Mover@@UAEXXZ (Mover::updateHustleTime)
// Standing on a bridge's overlay (0x25 to 0x28, 0x37 to 0x3a): the time is noted.
void Mover::updateHustleTime() {
  if (objPosition == nullptr) return;  // FIX (A): the original read through 0
  switch (GameMap->cellAt(objPosition->row, objPosition->col).word1 & 0x7f) {
    case 0x25: case 0x26: case 0x27: case 0x28: case 0x37: case 0x38: case 0x39: case 0x3a:
      lastHustleTime = events.scenarioTime;
      break;
    default:
      break;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0068af40 ?bounceToAdjCell@Mover@@UAEJXZ (Mover::bounceToAdjCell)
// Moves it to the first of the eight cells around it that is free and can be crossed (an overlay weighing over 9999
// can't), at the ground's 0, and pauses its pilot's path: the direction, or -1 if none.
int32_t Mover::bounceToAdjCell() {
  if (objPosition == nullptr) return -1;  // FIX (A): the original read through 0
  const int32_t cell = objPosition->cellRow * 3 + objPosition->cellCol;
  if (cell < 0 || cell > 8) return -1;  // FIX (A): the original read past adjCellTable
  int32_t dir = 0, row = 0, col = 0, cellRow = 0, cellCol = 0;
  for (;; dir++) {
    if (dir > 7) return -1;
    const int32_t* e = adjCellTable[cell][dir];
    row = e[0] + objPosition->row, col = e[1] + objPosition->col, cellRow = e[2], cellCol = e[3];
    const MapTile t = GameMap->cellAt(row, col);
    uint32_t passable = t.getCellPassable(cellRow, cellCol);
    if (GameMap->getOverlayWeight(row, col, cellRow, cellCol, this) > 9999) passable = 0;
    if (t.getCellPathLocked(cellRow, cellCol) == 0 && passable != 0) break;
  }
  const uint32_t locked = GameMap->getCellPathLocked(objPosition->row, objPosition->col, objPosition->cellRow,
                                                     objPosition->cellCol);
  if (locked != 0) updatePathLock(0);
  const double half = double(Terrain::metersMapSide) * 0.5;
  vector_3d p;
  p.x = float((double(col * 3 + cellCol) + 0.5) * double(MetersPerCell) - half);
  p.y = float((half - double(row * 3 + cellRow) * double(MetersPerCell)) - double(MetersPerCell) * 0.5);
  p.z = 0.0f;
  setPosition(p);
  GameObjectMap->updateObject(this, 0);
  // FIX (A): no pilot, no pause (the original's pausePath read through 0)
  if (pilot != nullptr) pilot->pausePath();
  if (locked != 0) updatePathLock(1);
  return dir;
}

// MCX.EXE 2.99.7.2601 @ 0x0068c090 ?getFireRange@Mover@@UAEMJ@Z (Mover::getFireRange)
// 0, 1, 2: the short, medium and long ranges; -1 its optimal range; -2 its longest-range weapon's long range;
// -3 0; -4 DefaultAttackRange; anything else -1.
float Mover::getFireRange(int32_t which) {
  switch (which) {
    case 0: return WeaponRange[0];
    case 1: return WeaponRange[1];
    case 2: return WeaponRange[2];
    case -4: return DefaultAttackRange;
    case -3: return 0.0f;
    case -2:
      if (longRangeWeapon != 0xff) {
        // FIX (A): no inventory, an index past it or a master id past the list read outside our memory: -1.
        if (inventory == nullptr || longRangeWeapon >= numOther + numWeapons + numAmmos) return -1.0f;
        const uint8_t id = inventory[longRangeWeapon].masterId;
        if (MasterComponentList == nullptr || id >= NumMasterComponents) return -1.0f;
        return MasterComponentList[id].weapon.range[3];
      }
      return -1.0f;
    case -1: return optimalRange;
    default: return -1.0f;
  }
}

// ---- Move goals (docs/movers.md "Move goals").

// MCX.EXE 2.99.7.2601 @ 0x00688090 ?calcOffsetMoveGoal@Mover@@UAEJVvector_3d@@0AAV2@@Z (Mover::calcOffsetMoveGoal)
// From goal back toward start in steps of half a movement cell until a cell that can be crossed (or start's
// distance): result on the ground there. Quirk (kept): each cell is tested before the step that follows it, so the
// answer is one step past the first that can be crossed. start and goal the same: start, as given.
int32_t Mover::calcOffsetMoveGoal(vector_3d start, vector_3d goal, vector_3d& result) {
  const float dx = float(double(start.x) - double(goal.x));
  const float dy = float(double(start.y) - double(goal.y));
  const double len = std::sqrt(double(dy) * double(dy) + double(dx) * double(dx));
  float ux = dx;
  double uy = dy;
  if (len < 0.0 || len > 0.0) {  // 0x6880e1: C3 skips it, a NaN too
    ux = float(double(dx) / len);
    uy = double(dy) / len;  // (left on the x87 stack, unrounded)
  }
  const double half = double(Terrain::metersPerVertexDivMAPCELL_DIM) * 0.5;
  const float stepX = float(double(ux) * half);
  const float stepY = float(uy * half);
  const double stepLength = std::sqrt(double(stepY) * double(stepY) + double(stepX) * double(stepX));
  if (!(stepLength < 0.0 || stepLength > 0.0)) {  // 0x68812d: C3, a NaN too
    result = start;
    return 0;
  }
  const vector_3d way{float(double(goal.x) - double(start.x)), float(double(goal.y) - double(start.y)),
                      float(double(goal.z) - double(start.z))};
  const float maxDist = float(magnitude(way));
  float curX = goal.x, curY = goal.y;
  bool offMap = false;
  auto passableAt = [&offMap](float x, float y) {
    int32_t row = 0, col = 0, cellRow = 0, cellCol = 0;
    GameMap->worldToMapPos(vector_3d{x, y, 0.0f}, row, col, cellRow, cellCol);
    const int64_t at = int64_t(GameMap->width) * row + col;
    offMap = at < 0 || at >= int64_t(GameMap->width) * GameMap->height;
    return GameMap->cellAt(row, col).getCellPassable(cellRow, cellCol);  // FIX (A) off the map's memory
  };
  double dist = 0.0;
  if (passableAt(curX, curY) == 0) {
    while (!(dist >= double(maxDist))) {  // 0x68820a: C0, a NaN too
      const uint32_t passable = passableAt(curX, curY);
      // FIX (A): with no end to the walk (a NaN or infinite distance), off the map: stop (the original reads on
      // past the map's memory until a word there says passable).
      if (offMap && !std::isfinite(maxDist)) break;
      curX = float(double(stepX) + double(curX));
      curY = float(double(stepY) + double(curY));
      const double ex = double(curX) - double(start.x), ey = double(curY) - double(start.y);
      dist = std::sqrt(ey * ey + ex * ex);
      if (passable != 0) break;
    }
  }
  const float z = GameMap->getTerrainElevation(vector_3d{curX, curY, 0.0f});
  result.x = curX, result.y = curY, result.z = z;
  return 0;
}


namespace {
// The diamond's four directions, (row, column) steps (0x00791968).
const int32_t GoalDiamondSteps[4][2] = {{1, 1}, {1, -1}, {-1, -1}, {-1, 1}};

void addGoalBox(int32_t centerRow, int32_t centerCol, int32_t radius, int32_t amount) {
  for (int32_t r = centerRow - radius; r < centerRow + radius + 1; r++)
    for (int32_t c = centerCol - radius; c < centerCol + radius + 1; c++)
      if (r >= 0 && r < 39 && c >= 0 && c < 39) goalMap[r][c] += amount;
}

struct GoalCandidate {
  int32_t row, col, score;
};

// The best 20 kept in score order. Quirk (kept): one that ranks below the 19th goes in the 20th place whatever the
// 20th held when always is set (the goal map's first 20 cells).
void addGoalCandidate(GoalCandidate (&list)[20], int32_t row, int32_t col, int32_t score, bool always) {
  if (!always && score <= list[19].score) return;
  int32_t i = 18;
  while (i > -1 && score >= list[i].score) i--;
  for (int32_t k = 18; k > i; k--) list[k + 1] = list[k];
  list[i + 1] = GoalCandidate{row, col, score};
}

}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00688310 ?calcMoveGoal@Mover@@UAEJPAVGameObject@@Vvector_3d@@JJJJAAV3@K@Z
// (Mover::calcMoveGoal)
// Where to stand to reach goal (or attack target there): each movement cell of the 13 by 13 tiles around the goal
// scored (goalMap), the best 20 tried for a line of fire to the goal. docs/movers.md "Move goals".
int32_t Mover::calcMoveGoal(GameObject* target, vector_3d goal, int32_t, int32_t, int32_t, int32_t, vector_3d& result,
                            uint32_t params) {
  const int32_t playerMove = (params >> 11) & 1;
  if (params & 0x20) {
    result = goal;
    return 0;
  }
  std::memset(goalMap, 0, sizeof(goalMap));
  if (params & 0x400) {
    // A vertex and a half from where it stands toward the goal. Quirk (kept): the height is the ground's at the
    // offset itself (near the map's middle) plus its own.
    const float dx = float(double(goal.x) - double(position.x));
    const float dy = float(double(goal.y) - double(position.y));
    const double len = std::sqrt(double(dy) * double(dy) + double(dx) * double(dx));
    if (!(len > 0.0)) return 0;
    const float flen = float(len);
    const float ux = float(double(dx) / double(flen)), uy = float(double(dy) / double(flen));
    const double reach = double(Terrain::metersPerVertex) * 1.5;
    const float stepX = float(double(ux) * reach), stepY = float(reach * double(uy));
    const float elev = GameMap->getTerrainElevation(vector_3d{stepX, stepY, float(0.0 / double(flen))});
    const vector_3d offsetGoal{float(double(stepX) + double(position.x)), float(double(stepY) + double(position.y)),
                               float(double(elev) + double(position.z))};
    calcOffsetMoveGoal(position, offsetGoal, result);
    return 0;
  }
  int32_t goalRow = 0, goalCol = 0, goalCellRow = 0, goalCellCol = 0;
  GameMap->worldToMapPos(goal, goalRow, goalCol, goalCellRow, goalCellCol);
  const int32_t gr = goalRow * 3 + goalCellRow, gc = goalCol * 3 + goalCellCol;  // the goal's movement cell
  const int32_t ulRow = goalRow - 6, ulCol = goalCol - 6;                        // the 13 by 13's top left tile
  const int32_t ulCR = ulRow * 3, ulCC = ulCol * 3;
  const int32_t lr = gr - ulCR, lc = gc - ulCC;  // the goal's place in goalMap
  if (target == nullptr) {
    calcOffsetMoveGoal(position, goal, result);
    return 0;
  }
  const int32_t tc = target->objectClass;
  if (tc == 2 || tc == 3 || tc == 4 || tc == 8) {
    // Unused: the target's facing to 50 meters past itself.
    vector_3d p = target->getPosition();
    p.y = float(double(p.y) + 50.0);
    target->relFacingTo(p, -1);
  }
  const int32_t* weights = OverlayWeightTable + overlayWeightClass * 0x2a3;
  const int32_t order = pilot != nullptr ? pilot->curTacOrder.code : 0;  // FIX (A): no pilot, no order
  const bool attacking = order == 0x10 || order == 10;
  const int32_t range = attacking ? pilot->curTacOrder.attackRange : -5;
  int32_t radius = 2;
  if (attacking) {
    const float cellWU = float(double(metersPerWorldUnit) * double(Terrain::metersPerVertexDivMAPCELL_DIM));
    if (!playerMove && range != 0 && range != 1 && range != 2) {
      int32_t r = crt_ftol(double(getFireRange(-2)) / double(cellWU)) - 3;
      r = r < 1 ? 1 : (r > 19 ? 19 : r);
      addGoalBox(lr, lc, r, 0x19);
    }
    radius = 0;
    const float f = pilot->field1e14;
    if (!(f > 0.0f)) {
      if (!(f < -1.0f || f > -1.0f)) radius = 2;  // (-1, or not a number)
    } else {
      radius = crt_ftol(double(f) / double(cellWU));
      if (!playerMove) radius -= 3;
      radius = radius < 1 ? 1 : (radius > 19 ? 19 : radius);
      int32_t minBox = crt_ftol(double(minRange) / double(cellWU) + 1.0);
      if (minBox > 19) minBox = 19;
      addGoalBox(lr, lc, minBox, -0x20d);
    }
  }
  // The diamond radius cells from the goal: its corners' row and column carry on from one side to the next.
  int32_t dRow = lr - radius, dCol = lc;
  for (const auto& s : GoalDiamondSteps) {
    for (int32_t i = 0; i < radius; i++) {
      dRow += s[0], dCol += s[1];
      if (dRow >= 0 && dRow < 39 && dCol >= 0 && dCol < 39) goalMap[dRow][dCol] += 500;
    }
  }
  int32_t row = 0, col = 0, cellRow = 0, cellCol = 0;
  GameMap->worldToMapPos(position, row, col, cellRow, cellCol);
  int32_t sr = (row - ulRow) * 3 + cellRow, sc = (col - ulCol) * 3 + cellCol;  // where it stands, held to goalMap
  sr = sr < 0 ? 0 : (sr > 38 ? 38 : sr);
  sc = sc < 0 ? 0 : (sc > 38 ? 38 : sc);
  if (!playerMove)
    for (int32_t r = -1; r <= 1; r++)
      for (int32_t c = -1; c <= 1; c++) goalMap[lr + r][lc + c] += 100;  // (lr, lc are 18 to 20)
  if (params & 8) goalMap[sr][sc] -= 10000;
  for (int32_t r = 0; r < 39; r++)
    for (int32_t c = 0; c < 39; c++) goalMap[r][c] -= (r > sr ? r - sr : sr - r) + (c > sc ? c - sc : sc - c);
  GameObject* mates[MAX_MOVERGROUP_COUNT];
  if (group != nullptr) {
    const int32_t n = group->getMovers(mates);
    for (int32_t i = 0; i < n && i < MAX_MOVERGROUP_COUNT; i++) {  // FIX (A): the list holds 12
      if (mates[i] == this) continue;
      MechWarrior* p = mates[i]->getPilot();
      if (p == nullptr || p->moveOrders.routeKind == 0) continue;
      const vector_3d g = p->moveOrders.routeGoals[1];
      int32_t mr = 0, mc = 0;
      worldCoordToMapCell(g, mr, mc);
      mr -= ulCR, mc -= ulCC;
      if (mr >= 0 && mr < 39 && mc >= 0 && mc < 39) goalMap[mr][mc] -= 100;
    }
  }
  for (int32_t tr = 0; tr < 13; tr++) {
    for (int32_t tcol = 0; tcol < 13; tcol++) {
      const int32_t r = ulRow + tr, c = ulCol + tcol;
      if (r <= -1 || r >= GameMap->height || c <= -1 || c >= GameMap->width) {
        for (int32_t i = 0; i < 3; i++)
          for (int32_t j = 0; j < 3; j++) goalMap[tr * 3 + i][tcol * 3 + j] -= 10000;
        continue;
      }
      const MapTile tile = GameMap->map[GameMap->width * r + c];
      for (int32_t i = 0; i < 3; i++)
        for (int32_t j = 0; j < 3; j++)
          if (tile.getCellPassable(i, j) == 0) goalMap[tr * 3 + i][tcol * 3 + j] -= 10000;
      const uint32_t overlay = tile.word1 & 0x7f;
      if (overlay != 0) {
        const int32_t* w = weights + OverlayWeightIndex[overlay];
        for (int32_t i = 0; i < 3; i++)
          for (int32_t j = 0; j < 3; j++) goalMap[tr * 3 + i][tcol * 3 + j] -= w[i * 3 + j];
      }
    }
  }
  GoalCandidate best[20];
  for (auto& b : best) b = GoalCandidate{-1, -1, -999999};
  for (int32_t r = 0; r < 39; r++)
    for (int32_t c = 0; c < 39; c++) addGoalCandidate(best, r, c, goalMap[r][c], r == 0 && c < 20);
  if (objectClass == 4 && group != nullptr) {
    // Unused: each groupmate's pilot's last target, up to this one.
    const int32_t n = group->getMovers(mates);
    for (int32_t i = 0; i < n && i < MAX_MOVERGROUP_COUNT; i++) {  // FIX (A): the list holds 12
      if (mates[i] == this) break;
      MechWarrior* p = mates[i]->getPilot();
      if (p != nullptr) p->getLastTarget();
    }
  }
  // The first of the 20 with a line of fire to the goal (the target out of the way), else the 20th.
  target->clearLineOfFire();
  int32_t pickRow = 0, pickCol = 0;
  for (int32_t i = 0; i < 20; i++) {
    pickRow = best[i].row + ulCR, pickCol = best[i].col + ulCC;
    const double half = double(Terrain::metersMapSide) * 0.5;
    const float px = float((double(pickCol) + 0.5) * double(MetersPerCell) - half);
    const float py = float((half - double(pickRow) * double(MetersPerCell)) - double(MetersPerCell) * 0.5);
    if (GameMap->lineOfFire(vector_3d{px, py, 0.0f}, goal) != 0) break;
  }
  target->restoreLineOfFire();
  const double half = double(Terrain::metersMapSide) * 0.5;
  result.x = float((double(pickCol) + 0.5) * double(MetersPerCell) - half);
  result.y = float(half - (double(pickRow) + 0.5) * double(MetersPerCell));
  result.z = land->getTerrainElevation(result);
  calcOffsetMoveGoal(position, result, result);
  return 0;
}

// ---- Move paths (docs/movers.md "Move paths").

namespace {
// The cost of crossing a clear movement cell: 50 times the seconds it takes at top speed, rounded down. 0 when it
// can't move.
int32_t clearCellCost(float maxMoveSpeed) {
  return crt_ftol(double(metersPerWorldUnit) * double(Terrain::metersPerVertexDivMAPCELL_DIM) /
                  double(maxMoveSpeed) * 50.0);
}

// The jump the path may take: the mover's own (getJumpRange) for a unit the computer runs in a game on one machine.
// An elemental may jump past what blocks it (JumpOnBlocked) unless its pilot's last target is nearer than 75.
void pathJump(Mover* m, int32_t& jumpCost, int32_t& offsets) {
  jumpCost = 0, offsets = 8;
  const int32_t home = m->pilot != nullptr ? m->pilot->onHomeTeam() : 0;  // FIX (A): no pilot
  if (home == 0 && events.MPlayer == nullptr) m->getJumpRange(&offsets, &jumpCost);
  if (m->objectClass != 4) return;
  GameObject* target =
      m->pilot != nullptr ? m->pilot->getLastTarget() : nullptr;
  // 0x6890c1, 0x68925c, 0x6894c9, 0x68b241: C0, a NaN distance counts as near
  if (target != nullptr && x87Below(double(m->distanceFrom(target->getPosition())), double(ElementalTargetNoJumpDistance))) {
    jumpCost = 0, offsets = 8;
    return;
  }
  JumpOnBlocked = 1;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00688f60 ?calcMovePath@Mover@@UAEJPAVMovePath@@JVvector_3d@@1PAJK@Z (Mover::calcMovePath)
// A path from start to goal on PathFindMap: type 1 inside the tiles SimpleMovePathRange each way from start's
// (from the map's edge at most); any other type inside start's sector of the global map. 0 when it can't
// move. Quirk (kept): a type 1 path's goal cell goes to a local, not cellReached.
int32_t Mover::calcMovePath(MovePath* path, int32_t pathType, vector_3d start, vector_3d goal, int32_t* cellReached,
                            uint32_t params) {
  if (PathFindMap == nullptr) Fatal(0, " No PathFindMap in Mover::calcMovePath ", nullptr);
  int32_t sRow = 0, sCol = 0, sCellRow = 0, sCellCol = 0, gRow = 0, gCol = 0, gCellRow = 0, gCellCol = 0;
  GameMap->worldToMapPos(start, sRow, sCol, sCellRow, sCellCol);
  GameMap->worldToMapPos(goal, gRow, gCol, gCellRow, gCellCol);
  path->clear();
  int32_t ulRow = 0, ulCol = 0, side = 0, clearCost = 0, jumpCost = 0, offsets = 8;
  int32_t localGoalCell[2] = {};
  if (pathType == 1) {
    ulRow = sRow - SimpleMovePathRange;
    if (ulRow < 0) ulRow = 0;
    ulCol = sCol - SimpleMovePathRange;
    if (ulCol < 0) ulCol = 0;
    if (!(maxMoveSpeed < 0.0f || maxMoveSpeed > 0.0f)) return 0;
    clearCost = int16_t(crt_ftol(std::floor(double(metersPerWorldUnit) *
                                            double(Terrain::metersPerVertexDivMAPCELL_DIM) / double(maxMoveSpeed) *
                                            50.0)));
    if (clearCost <= 0) return 0;
    side = SimpleMovePathRange * 2 + 1;
  } else {
    if (!(maxMoveSpeed < 0.0f || maxMoveSpeed > 0.0f)) return 0;
    clearCost = clearCellCost(maxMoveSpeed);
    if (clearCost <= 0) return 0;
  }
  pathJump(this, jumpCost, offsets);
  if (pathType != 1) {
    side = GlobalMoveMap->sectorDim;
    ulRow = (sRow / side) * side;
    ulCol = (sCol / side) * side;
  }
  PathFindMap->setUp(GameMap, ulRow, ulCol, side, side, &start, (sRow - ulRow) * 3 + sCellRow,
                     (sCol - ulCol) * 3 + sCellCol, goal, (gRow - ulRow) * 3 + gCellRow, (gCol - ulCol) * 3 + gCellCol,
                     OverlayWeightTable + overlayWeightClass * 0x2a3, clearCost, jumpCost, offsets, params);
  DebugMovePathType = pathType;
  const int32_t result = PathFindMap->calcPath(path, nullptr, pathType == 1 ? localGoalCell : cellReached);
  JumpOnBlocked = 0;
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x0068b110 ?calcMovePath@Mover@@UAEJPAVMovePath@@Vvector_3d@@JJ1PAV3@PAJK@Z (Mover::calcMovePath)
// A long route's step: a path from start across area's sector of the long-range map to its door (the door's cells
// toward wayPoint the goal), on PathFindMap. 0 when it can't move, -999 when setUp finds no goal cell.
int32_t Mover::calcMovePath(MovePath* path, vector_3d start, int32_t area, int32_t door, vector_3d wayPoint,
                            vector_3d* goal, int32_t* cellReached, uint32_t params) {
  if (PathFindMap == nullptr) Fatal(0, " No PathFindMap in Mover::calcMovePath ", nullptr);
  // FIX (A): no long-range map (only in tests): no path. An area outside its list is in sector 0, 0 (the original
  // read through 0, or past the list).
  if (GlobalMoveMap == nullptr) {
    path->clear();
    return 0;
  }
  const GlobalMap* g = GlobalMoveMap;
  const bool listed = g->areas != nullptr && area >= 0 && area < g->numAreas;
  const int32_t ulRow = listed ? g->areas[area].sectorRow * g->sectorDim : 0;
  const int32_t ulCol = listed ? g->areas[area].sectorCol * g->sectorDim : 0;
  path->clear();
  if (!(maxMoveSpeed < 0.0f || maxMoveSpeed > 0.0f)) return 0;
  const int32_t clearCost = clearCellCost(maxMoveSpeed);
  if (clearCost <= 0) return 0;
  int32_t jumpCost = 0, offsets = 8;
  pathJump(this, jumpCost, offsets);
  int32_t row = 0, col = 0, cellRow = 0, cellCol = 0;
  GameMap->worldToMapPos(start, row, col, cellRow, cellCol);
  const int32_t side = g->sectorDim;
  if (PathFindMap->setUp(GameMap, ulRow, ulCol, side, side, &start, (row - ulRow) * 3 + cellRow,
                         (col - ulCol) * 3 + cellCol, area, door, wayPoint,
                         OverlayWeightTable + overlayWeightClass * 0x2a3, clearCost, jumpCost, offsets,
                         params) == -1) {
    JumpOnBlocked = 0;
    return -999;
  }
  const int32_t result = PathFindMap->calcPath(path, goal, cellReached);
  JumpOnBlocked = 0;
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x00689360 ?calcEscapePath@Mover@@UAEJPAVMovePath@@Vvector_3d@@1PAJKAAV2@@Z
// (Mover::calcEscapePath)
// A way out of where it's stuck, inside the tiles SimpleMovePathRange each way from start's: escapeGoal is where it leads (-999999 each
// until found). Quirk (kept): cellReached isn't used.
int32_t Mover::calcEscapePath(MovePath* path, vector_3d start, vector_3d goal, int32_t*, uint32_t params,
                              vector_3d& escapeGoal) {
  escapeGoal = vector_3d{-999999.0f, -999999.0f, -999999.0f};
  if (PathFindMap == nullptr) Fatal(0, " No PathFindMap in Mover::calcMovePath ", nullptr);
  int32_t sRow = 0, sCol = 0, sCellRow = 0, sCellCol = 0, gRow = 0, gCol = 0, gCellRow = 0, gCellCol = 0;
  GameMap->worldToMapPos(start, sRow, sCol, sCellRow, sCellCol);
  GameMap->worldToMapPos(goal, gRow, gCol, gCellRow, gCellCol);
  path->clear();
  int32_t ulRow = sRow - SimpleMovePathRange;
  if (ulRow < 0) ulRow = 0;
  int32_t ulCol = sCol - SimpleMovePathRange;
  if (ulCol < 0) ulCol = 0;
  if (!(maxMoveSpeed < 0.0f || maxMoveSpeed > 0.0f)) return 0;
  const int32_t clearCost = int16_t(crt_ftol(std::floor(double(metersPerWorldUnit) *
                                                        double(Terrain::metersPerVertexDivMAPCELL_DIM) /
                                                        double(maxMoveSpeed) * 50.0)));
  if (clearCost <= 0) return 0;
  int32_t jumpCost = 0, offsets = 8;
  pathJump(this, jumpCost, offsets);
  const int32_t side = SimpleMovePathRange * 2 + 1;
  FindingEscapePath = 1;
  PathFindMap->setUp(GameMap, ulRow, ulCol, side, side, &start, (sRow - ulRow) * 3 + sCellRow,
                     (sCol - ulCol) * 3 + sCellCol, goal, (gRow - ulRow) * 3 + gCellRow, (gCol - ulCol) * 3 + gCellCol,
                     OverlayWeightTable + overlayWeightClass * 0x2a3, clearCost, jumpCost, offsets, params);
  DebugMovePathType = 0;
  int32_t localGoalCell[2] = {};
  const int32_t result = PathFindMap->calcEscapePath(path, &escapeGoal, localGoalCell);
  JumpOnBlocked = 0;
  FindingEscapePath = 0;
  return result;
}

// ---- Refit and the range it likes to fight at (MC1-108). docs/movers.md, "Refit"; docs/pilots.md.

// MCX.EXE 2.99.7.2601 @ 0x0068c310 ?needsRefit@Mover@@UAEHH@Z (Mover::needsRefit)
// A mech (class 2) with no refit under way: armor or structure short unless ammoOnly, or an ammo type short. A
// destroyed arm (locations 4 and 5) is skipped whole: no use mending it, nor its armor. A location past the body
// list (0x68c34d) has its armor checked only.
int32_t Mover::needsRefit(int32_t ammoOnly) {
  if (refitPartner != nullptr || objectClass != 2) return 0;
  if (ammoOnly == 0) {
    const int32_t locations = int8_t(numArmorLocations), bodies = numBodyLocations;
    const MoverArmorLocation* armors = static_cast<const MoverArmorLocation*>(armor);
    for (int32_t i = 0; i < locations; ++i) {
      if (i < bodies) {
        if ((i == 4 || i == 5) && body[i].state == 2) continue;
        if (float(body[i].maxStructure) > body[i].curStructure) return 1;
      }
      if (float(armors[i].max) > armors[i].cur) return 1;
    }
  }
  for (int32_t i = 0; i < numAmmoTypes; ++i)
    if (ammoTypeTotals[i * 3 + 1] < ammoTypeTotals[i * 3 + 2]) return 1;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0068bc40 ?calcOptimalRange@Mover@@UAEHPAVGameObject@@@Z (Mover::calcOptimalRange)
// The range it fights at: 10 inside a target (a mover that can fire) whose own range is shorter than this one's;
// else the range rating (every working weapon's ratings added up, the best, ties broken by the second figure, then
// by the highest) times RangeRatingIncrement; none when no weapon works. 1 when the range changed (the x87 compares the
// product before it is rounded to a float, so does this). FIX (A): the tie loop stops at the list's end.
int32_t Mover::calcOptimalRange(GameObject* target) {
  const float old = optimalRange;
  const float now = events.scenarioTime;
  std::memcpy(&field1b8, &now, 4);
  // FIX (A): no pilot, no last target (the original asks the pilot through address 0).
  if (target == nullptr && getPilot() != nullptr) target = getPilot()->getLastTarget();
  const float mine = getFireRange(-2);
  const int32_t c = target != nullptr ? target->objectClass : 0;
  if (target != nullptr && (c == 2 || c == 3 || c == 4 || c == 8) &&
      static_cast<Mover*>(target)->longRangeWeapon != 0xff &&
      x87Below(static_cast<Mover*>(target)->getFireRange(-2), mine)) {  // (0x68bcbf: C0, a NaN counts as below)
    const double range = double(mine) - 10.0;  // (the unit's own range less 10, not the target's)
    optimalRange = float(range);
    return x87Equal(range, double(old)) ? 0 : 1;  // (0x68bcd8: C3, a NaN counts as equal)
  }
  auto setId = [](SortList* l, int32_t at) {
    if (at > -1 && at < l->maxSize) l->list[at].id = at;
  };
  auto setValue = [](SortList* l, int32_t at, float v) {
    if (at > -1 && at < l->maxSize) l->list[at].value = v;
  };
  // Each rating's total over the working weapons, for the word `which` (0 the first figure, 1 the second).
  auto totals = [&](int32_t which) {
    int32_t working = 0;
    sortList->clear(1);
    for (int32_t r = 0; r < NumRangeRatings; ++r) {
      setId(sortList, r);
      float sum = 0.0f;
      for (int32_t w = numOther; w < numOther + numWeapons; ++w) {
        if (inventory[w].broken == 0 && getWeaponShots(w) > 0) {
          if (r == 0) ++working;
          // FIX (A): a weapon with no range ratings adds nothing (the original reads them through address 0).
          if (inventory[w].data != nullptr) sum = sum + static_cast<const float*>(inventory[w].data)[r * 2 + which];
        }
      }
      setValue(sortList, r, sum);
    }
    return working;
  };
  if (totals(0) != 0 && NumRangeRatings > 0) {
    sortList->sort(1);
    int32_t best = sortList->list[0].id;
    if (x87Equal(sortList->list[1].value, sortList->list[0].value)) {  // (0x68be1c, 0x68bf17: C3)
      totals(1);
      sortList->sort(1);
      best = sortList->list[0].id;
      if (x87Equal(sortList->list[1].value, sortList->list[0].value)) {
        const SortListNode* n = sortList->list;
        const float top = n[0].value;
        int32_t p = 0;
        do {
          if (best < n[p].id) best = n[p].id;
          ++p;
        } while (p < sortList->maxSize && x87Equal(n[p].value, top));  // (0x68bf34)
      }
    }
    const double range = double(best) * double(RangeRatingIncrement);
    optimalRange = float(range);
    return x87Equal(range, double(old)) ? 0 : 1;  // (0x68bf52)
  }
  optimalRange = 0.0f;
  return x87Equal(0.0, double(old)) ? 0 : 1;  // (0x68bde5)
}

// FIX (A): docs/fixes.md (moverField): the ABL built-ins reach a mover's fields by the original's offsets (classField);
// the port's own members stand at them, here as buildingField's do for the buildings.
void* moverField(BaseObject* object, int32_t offset) {
  auto* m = dynamic_cast<Mover*>(object);
  if (m == nullptr) return nullptr;
  switch (offset) {
    case 0xf8: return &m->body;
    case 0xfc: return &m->numBodyLocations;
    case 0x10c: return &m->armor;
    case 0x110: return &m->numArmorLocations;
    case 0x114: return &m->inventory;
    case 0x128: return &m->sensor;
    case 0x141: return &m->shortRangeWeapon;
    case 0x144: return &m->maxWeaponEffectiveness;
    case 0x148: return &m->weaponEffectiveness;
    default: break;
  }
  if (auto* v = dynamic_cast<GroundVehicle*>(object)) {
    if (offset == 0x8c4) return &v->field8c4;
    if (offset == 0x8e8) return &v->canCarry;
  }
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006bb1f8 (ScenarioMap::getOverlayWeight's call through the mover's vtable +0x204)
int32_t moverOverlayWeightClass(GameObject* mover) { return static_cast<Mover*>(mover)->getOverlayWeightClass(); }
