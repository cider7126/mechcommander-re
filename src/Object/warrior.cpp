// object\warrior: a unit's pilot. Part 1 (MC1-96): made, set in its unit, and its movement. Part 2a (MC1-98): its
// order queue, alarms, last target, rank and radio, and the tactical order. docs/pilots.md.
#include "Object/warrior.h"
#include "crt/fixed.h"

#include <algorithm>
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <new>

#include "iface/iface.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/Packet.h"
#include "Lib/aError.h"
#include "Lib/cvmath.h"
#include "Object/cmponent.h"
#include "Object/bldng.h"
#include "Object/elemntl.h"
#include "Object/gameobj.h"
#include "Object/gvehicl.h"
#include "Object/mech.h"
#include "Object/tbldng.h"
#include "Object/wchunk.h"
#include "Object/group.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/Sortlist.h"
#include "Object/team.h"
#include "Sound/radio.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "network/multplyr.h"
#include "abl/abldbug.h"
#include "abl/ablgame.h"
#include "abl/ablgen.h"
#include "ai/move.h"
#include "crt/assert.h"
#include "crt/ftol.h"
#include "crt/x87cmp.h"
#include "Vfx/vfx.h"
#include "gui/afont.h"
#include "gui/aobject.h"
#include "gui/aport.h"
#include "gui/events.h"
#include "crt/x87trig.h"

WarriorHooks warriorHooks;

void vehicleAddRadioChunk(Mover* vehicle, int32_t message) { vehicle->addRadioChunk(0, uint8_t(message)); }  // 0x00687bb0

int32_t MechWarrior::numWarriors = 0;         // 0x007f04e4
SortList* MechWarrior::sortList = nullptr;   // 0x007f04ec

int32_t LastMoveCalcErr = 0;                 // 0x007f04f0
// The exe's defaults; loadMoverGameSystem (0x00683e00) sets both from gamesys.fit (docs/pilots.md, "calcMovePath").
float MoveMarginOfError[2] = {5.0f, 10.0f};  // 0x00790e34 a path step's, the goal's
float BrainUpdateFrequency = 2.0f;           // 0x007932b8
float MovementUpdateFrequency = 5.0f;        // 0x007932bc
int32_t GroupMoveTrailLen[2] = {0, 1};       // 0x007932fc the cells taken off, per this many in the group
float DefaultAttackRadius = 275.0f;          // 0x0079330c
int32_t InitWayPath = 1;                     // 0x00793310
float FireOddsTable[5] = {20.0f, 35.0f, 50.0f, 65.0f, 80.0f};  // 0x007931d4
const char* const SkillsTable[4] = {"Piloting", "Jumping", "Sensors", "Gunnery"};
QueuedTacOrder TacOrderQueue[TAC_ORDER_QUEUE_LEN];  // 0x007e4960
int32_t TacOrderQueuePos = 0;                // 0x007f04f4
int32_t numWarriorsInCombat = 0;             // 0x007f04e8
float SkillWeightings[4] = {1.0f, 1.0f, 1.0f, 1.0f};        // 0x007932dc
float WarriorRankScale[4] = {60.0f, 75.0f, 85.0f, 999.0f};  // 0x007932ec

namespace {

void* heapAlloc(size_t size) { return systemHeap ? systemHeap->malloc(uint32_t(size)) : std::malloc(size); }

void heapFree(void* p) {
  if (systemHeap)
    systemHeap->free(p);
  else
    std::free(p);
}

// A copy of s in systemHeap (the original's malloc(strlen + 1) and copy, inline). FIX (A): no copy when the heap
// is out of room (the original wrote through the null).
char* heapCopy(const char* s) {
  const size_t n = std::strlen(s) + 1;
  char* p = static_cast<char*>(heapAlloc(n));
  if (p) std::memcpy(p, s, n);
  return p;
}

bool isMoverClass(const GameObject* o) {
  return o->objectClass == 2 || o->objectClass == 3 || o->objectClass == 4 || o->objectClass == 8;
}

// The original's 0xc97423f0 and 0xc922c2a0: "no goal" and "no way point".
constexpr float NO_GOAL = -999999.0f;
constexpr float NO_WAYPOINT = -666666.0f;

// The long-range map's records, as calcMovePath and movingOverBlownBridge read them inline: an area's closed flag
// (+0x19) and type (+0x08), a door's open flag (+0x07). FIX (A): no map, or an area or door outside its lists,
// reads 0 (the original read through 0, or past the list).
const GlobalMapArea* areaRecord(int32_t area) {
  const GlobalMap* g = GlobalMoveMap;
  return g && g->areas && area >= 0 && area < g->numAreas ? &g->areas[area] : nullptr;
}
bool areaClosed(int32_t area) {
  const GlobalMapArea* a = areaRecord(area);
  return a && a->closed != 0;
}
int32_t areaType(int32_t area) {
  const GlobalMapArea* a = areaRecord(area);
  return a ? a->type : 0;
}
bool doorOpen(int32_t door) {
  const GlobalMap* g = GlobalMoveMap;
  return g && g->doors && door >= 0 && door < g->numDoors && g->doors[door].open != 0;
}

}  // namespace

// --- TacticalOrder (the part movement needs; docs/pilots.md) ------------------------------------------------------

// MCX.EXE 2.99.7.2601 @ 0x006c54e0 ?init@TacticalOrder@@QAEXXZ (TacticalOrder::init)
void TacticalOrder::init() {
  time = -1.0f;
  id = 0;
  origin = 2;
  unitOrder = 0;
  code = 0;
  target = nullptr;
  field120 = 0;
  field128 = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006c5510 ?init@TacticalOrder@@QAEXW4OrderOriginType@@W4TacticalOrderCode@@H@Z
// (TacticalOrder::init)
void TacticalOrder::init(int32_t newOrigin, int32_t newCode, int32_t newUnitOrder) {
  time = events.scenarioTime;
  field8 = -1.0f;
  clearedTime = -1.0f;
  id = 0;
  unitOrder = newUnitOrder;
  origin = newOrigin;
  code = newCode;
  field1c = 0;
  field20 = 0;
  wayPoints[0] = vector_3d{0.0f, 0.0f, 0.0f};
  fieldd8 = 0;
  fielde8 = 1;
  fieldec = 0;
  fieldf0 = 0;
  fieldf4 = 0;
  fieldf8 = 1;
  attackKind = 0;
  attackRange = -1;
  field104 = -1;
  field108 = 1;
  field10c = 0;
  field110 = vector_3d{0.0f, 0.0f, 0.0f};
  target = nullptr;
  field120 = 0;
  field124 = -1;
  field128 = 1;
  field129 = 0xf;
  field12c = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a8130 ??0_TacOrderAttackParams@@QAE@AAU0@@Z (_TacOrderAttackParams, the copy)
void TacticalOrder::copyAttackParams(const TacticalOrder& from) {
  fieldf8 = from.fieldf8;
  attackKind = from.attackKind;
  attackRange = from.attackRange;
  field104 = from.field104;
  field108 = from.field108;
  field10c = from.field10c;
  field110 = from.field110;
}

// MCX.EXE 2.99.7.2601 @ 0x006c5650 ?getWayPoint@TacticalOrder@@QAE?AVvector_3d@@J@Z (TacticalOrder::getWayPoint)
// FIX (A): an index outside the 15 way points answers the origin (the original read past the list).
vector_3d TacticalOrder::getWayPoint(int32_t index) const {
  if (index < 0 || index >= MAX_WAYPOINTS) return vector_3d{0.0f, 0.0f, 0.0f};
  return wayPoints[index];
}

// MCX.EXE 2.99.7.2601 @ 0x006c5690 ?setWayPoint@TacticalOrder@@QAEXJVvector_3d@@@Z (TacticalOrder::setWayPoint)
// FIX (A): an index outside the 15 way points writes nothing (the original wrote past the list).
void TacticalOrder::setWayPoint(int32_t index, vector_3d point) {
  if (index < 0 || index >= MAX_WAYPOINTS) return;
  wayPoints[index] = point;
}


// --- TacticalOrder (part 2a) ------------------------------------------------------------------------------------

namespace {

// A store the original makes at a byte offset in the order. Kept while it lands before the target (+0x11c), where
// the port's fields sit where the original's do; FIX (A): from the target on, nothing (the original wrote a way
// point's bits over the target and the order's later fields, and past the order). docs/pilots.md, "Way points past
// the fifteenth".
template <class T>
void orderStore(TacticalOrder* order, int64_t offset, T value) {
  constexpr int64_t END = 0x11c;
  if (offset < 0 || offset + int64_t(sizeof(T)) > END) return;
  std::memcpy(reinterpret_cast<uint8_t*>(order) + offset, &value, sizeof value);
}

constexpr int64_t WAYPOINTS_AT = 0x24;  // the order's way points
constexpr int64_t RUN_FLAGS_AT = 0xd8;  // a byte for each: run to it

// The order's target codes in pack and unpack (jump tables 0x006c5f28/0x006c5f3c): A a place (the first way point),
// B an object, C an object or (none) a place, D code 0x11's place.
enum class TargetCode { None, Place, Object, ObjectOrPlace, Point };
TargetCode targetCode(int32_t code) {
  switch (code) {
    case 2:
    case 4:
      return TargetCode::Place;
    case 3:
    case 5:
    case 0x10:
    case 0x15:
    case 0x16:
    case 0x17:
      return TargetCode::Object;
    case 0xa:
      return TargetCode::ObjectOrPlace;
    case 0x11:
      return TargetCode::Point;
    default:
      return TargetCode::None;
  }
}

}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006c54a0 ??2TacticalOrder@@SAPAXI@Z (TacticalOrder::operator new)
// systemHeap's block (heapObjectNew, docs/heaps.md). FIX (A): no heap, none.
void* TacticalOrder::operator new(size_t size) noexcept {
  return systemHeap != nullptr ? heapObjectNew(systemHeap, size, 0x138) : nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006c54c0 ??3TacticalOrder@@SAXPAX@Z (TacticalOrder::operator delete)
void TacticalOrder::operator delete(void* p) noexcept {
  if (p != nullptr) heapObjectDelete(systemHeap, p);
}

// MCX.EXE 2.99.7.2601 @ 0x006a6b50 ??4TacticalOrder@@QAEAAV0@V0@@Z (TacticalOrder::operator=)
// Every field but the two pad bytes at +0x12a, then the copy destroyed.
TacticalOrder& TacticalOrder::operator=(TacticalOrder order) {
  std::memcpy(static_cast<void*>(this), &order, offsetof(TacticalOrder, field12a));
  std::memcpy(&field12c, &order.field12c, sizeof(TacticalOrder) - offsetof(TacticalOrder, field12c));
  order.destroy();
  return *this;
}

// MCX.EXE 2.99.7.2601 @ 0x006c55e0 ?initWayPath@TacticalOrder@@QAEXPAULocationNode@@@Z (TacticalOrder::initWayPath)
// The list's points and run flags. Quirk (kept): past 15 the original reports it (Fatal), skips the sixteenth and
// goes on writing the rest past the 15 places, through the order's later fields (FIX (A): nothing past the order).
void TacticalOrder::initWayPath(LocationNode* path) {
  int32_t i = 0;
  for (LocationNode* node = path; node != nullptr; node = node->nextNode, ++i) {
    if (i == MAX_WAYPOINTS) {
      Fatal(0, " Way Path Too Long ", nullptr);
      continue;
    }
    orderStore(this, WAYPOINTS_AT + 12 * int64_t(i), node->pos.x);  // (a word each: x and y fit before +0x11c)
    orderStore(this, WAYPOINTS_AT + 4 + 12 * int64_t(i), node->pos.y);
    orderStore(this, WAYPOINTS_AT + 8 + 12 * int64_t(i), node->pos.z);
    orderStore(this, RUN_FLAGS_AT + i, uint8_t(node->runFlag != 0 ? 1 : 0));
  }
  field1c = i;
}

// MCX.EXE 2.99.7.2601 @ 0x006c56c0 ?addWayPoint@TacticalOrder@@QAEXVvector_3d@@E@Z (TacticalOrder::addWayPoint)
// Quirk (kept): a sixteenth on reports it (Fatal) and is written anyway, past the 15 places (FIX (A): nothing past
// the order). Each store re-reads the count, as the original does.
void TacticalOrder::addWayPoint(vector_3d point, int32_t run) {
  if (field1c == MAX_WAYPOINTS) Fatal(uint32_t(field1c), " tacticalOrder.addWayPoint: too many! ", nullptr);
  orderStore(this, WAYPOINTS_AT + 12 * int64_t(field1c), point.x);
  orderStore(this, WAYPOINTS_AT + 4 + 12 * int64_t(field1c), point.y);
  orderStore(this, WAYPOINTS_AT + 8 + 12 * int64_t(field1c), point.z);
  orderStore(this, RUN_FLAGS_AT + field1c, uint8_t(run));
  ++field1c;
}

// MCX.EXE 2.99.7.2601 @ 0x006c57e0 ?setId@TacticalOrder@@QAEXPAVMechWarrior@@@Z (TacticalOrder::setId)
// The pilot's next id, 1 to 255 and round again.
void TacticalOrder::setId(MechWarrior* pilot) {
  Assert(id == 0, id, " TacticalOrder.setId: id != 0 ", nullptr);
  id = uint32_t(pilot->fieldd88);
  pilot->fieldd88 = id == 0xff ? 1 : int32_t(id) + 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006c5830 ?getParamData@TacticalOrder@@QAEJPAMPAJ@Z (TacticalOrder::getParamData)
// The order as numbers, for the brain (docs/pilots.md, "Tactical orders"): 7 for every order, more for moves (2, 3,
// 10) and attacks (0x10). Answers its code.
int32_t TacticalOrder::getParamData(float* paramTime, int32_t* params) {
  if (paramTime != nullptr) *paramTime = time;
  params[0] = code;
  params[1] = origin;
  params[2] = unitOrder != 0;
  params[3] = target != nullptr ? target->partId : 0;
  params[4] = field120;
  params[5] = 0;
  params[6] = field124;
  switch (code) {
    case 2:
    case 10:
      params[7] = fieldd8 == 1;
      params[8] = fieldec;
      params[9] = crt_ftol(wayPoints[0].x);
      params[10] = crt_ftol(wayPoints[0].y);
      params[11] = crt_ftol(wayPoints[0].z);
      break;
    case 3:
      params[7] = fieldd8 == 1;
      params[8] = fieldec;
      params[9] = fielde8;
      break;
    case 0x10:
      params[7] = fieldd8 == 1;
      params[8] = fieldf8;
      params[9] = attackKind;
      params[10] = attackRange;
      params[11] = field104;
      params[12] = field108 != 0;
      params[13] = field10c != 0;
      break;
    default:
      break;
  }
  return code;
}

// MCX.EXE 2.99.7.2601 @ 0x006c59a0 ?pack@TacticalOrder@@QAEJPAVMoverGroup@@PAVMover@@@Z (TacticalOrder::pack)
// The order in two words for the network (docs/pilots.md, "Packing an order"). The group and point are unused.
int32_t TacticalOrder::pack(MoverGroup* /*group*/, Mover* /*point*/) {
  uint32_t w = (uint32_t(attackKind) << 2 | uint32_t(fieldf8)) << 4 | uint32_t(int32_t(int8_t(field129)));
  w = w << 12 | uint32_t(field12c);
  w = (w << 1 | uint32_t(unitOrder != 0)) << 2 | uint32_t(origin);
  w <<= 5;
  w |= uint32_t(field104 + 2) << 28;
  if (code == 0xa)
    w |= target != nullptr ? uint32_t(code) : 0x1fu;
  else
    w |= uint32_t(code);
  field130 = int32_t(w);

  uint32_t t = 0;
  auto place = [&](vector_3d point) {
    int32_t row = 0, col = 0;
    worldCoordToMapCell(point, row, col);
    t = uint32_t(row) << 10 | uint32_t(col);
  };
  auto object = [&] {
    // FIX (A): no target encodes as none (the original read the null's class).
    if (target == nullptr) return;
    const int32_t cls = target->objectClass;
    if (cls == 2 || cls == 3 || cls == 4 || cls == 8) {
      t = uint32_t(static_cast<Mover*>(target)->netRosterIndex) << 2;
    } else if (cls == 0x1d) {
      const int32_t x = target->partId - 0x7d000;
      const int32_t q = x / 100, r = x - 100 * q;
      t = uint32_t(q) << 10 | uint32_t(r) << 2 | 2;
    } else {
      const int32_t x = target->partId - 0x1000;
      const int32_t q = x / 3200, r = x - 3200 * q;
      t = ((uint32_t(q) << 9 | uint32_t(r / 8)) << 5) | uint32_t(r % 8) << 2 | 1;
    }
  };
  switch (targetCode(code)) {
    case TargetCode::Place:
      place(getWayPoint(0));
      t <<= 1;
      break;
    case TargetCode::Object:
      object();
      t <<= 1;
      break;
    case TargetCode::ObjectOrPlace:
      if (target != nullptr)
        object();
      else
        place(getWayPoint(0));
      t <<= 1;
      break;
    case TargetCode::Point:
      place(field110);
      t <<= 1;
      break;
    case TargetCode::None:
      break;
  }
  uint32_t e = t | uint32_t(fieldd8 == 1);
  e = e << 1 | uint32_t(fieldf0);
  e = e << 1 | uint32_t(fieldec != 0);
  e = e << 1 | uint32_t(fielde8 != 0);
  e = e << 1 | uint32_t(field10c != 0);
  e = e << 1 | uint32_t(field108 != 0);
  e = e << 3 | uint32_t(attackRange + 4);
  field134 = int32_t(e);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006c5c50 ?unpack@TacticalOrder@@QAEJXZ (TacticalOrder::unpack)
// pack's two words read back into the order (init'd first). The shifts are arithmetic, as the original's.
int32_t TacticalOrder::unpack() {
  int32_t w = field130;
  code = w & 0x1f;
  w >>= 5;
  const bool noTarget = code == 0x1f;
  if (noTarget) code = 0xa;
  origin = w & 3;
  w >>= 2;
  unitOrder = w & 1;
  w >>= 1;
  init(origin, code, unitOrder);
  field12c = w & 0xfff;
  w >>= 12;
  field129 = uint8_t(w & 0xf);
  w >>= 4;
  fieldf8 = w & 3;
  w >>= 2;
  attackKind = w & 3;
  w >>= 2;
  field104 = (w & 0xf) - 2;

  int32_t e = field134;
  attackRange = (e & 7) - 4;
  e >>= 3;
  field108 = e & 1;
  e >>= 1;
  field10c = e & 1;
  e >>= 1;
  fielde8 = e & 1;
  e >>= 1;
  fieldec = e & 1;
  e >>= 1;
  fieldf0 = e & 1;
  fieldd8 = uint8_t(e >> 1 & 1);
  int32_t t = e >> 2;

  auto place = [&] {
    vector_3d v{};
    mapCellToWorldPos((t >> 10) & 0x3ff, t & 0x3ff, v);
    setWayPoint(0, v);
    field1c = 1;
  };
  auto object = [&](uint32_t badTypeCode) {
    const int32_t type = t & 3;
    t >>= 2;
    if (type == 0) {
      if (inNetworkGame()) {
        const int32_t index = t & 0x1f;  // 24 to 31 read commander 0's movers (+0xc4)
        if (index < 24) target = static_cast<Mover*>(networkRosterMover(index));
        else target = static_cast<Mover*>(networkCommanderMover(0, index - 24));
      }
    } else if (type == 2) {
      const int32_t part = (t & 0xff) + 100 * (((t >> 8) & 0xff) + 0x1400);
      target = static_cast<GameObject*>(objectList->findObjectFromPart(part));
    } else if (type == 1) {
      const int32_t part = 0x1000 + 3200 * ((t >> 12) & 0xff) + 8 * ((t >> 3) & 0x1ff) + (t & 7);
      target = static_cast<GameObject*>(objectList->findObjectFromPart(part));
    } else {
      Fatal(badTypeCode, " Bad targetType ", nullptr);
    }
  };
  switch (targetCode(code)) {
    case TargetCode::Place:
      place();
      break;
    case TargetCode::Object:
      object(3);
      break;
    case TargetCode::ObjectOrPlace:
      if (noTarget)
        place();
      else
        object(0);
      break;
    case TargetCode::Point:
      mapCellToWorldPos((t >> 10) & 0x3ff, t & 0x3ff, field110);
      field110.z = land->getTerrainElevation(field110);
      break;
    case TargetCode::None:
      break;
  }
  if (target != nullptr) field120 = target->objectClass;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006c5f60 ?setGroupFlag@TacticalOrder@@QAEXJH@Z (TacticalOrder::setGroupFlag)
// The index's bit (the shift's count masked to 5 bits, as x86 does).
void TacticalOrder::setGroupFlag(int32_t index, int32_t set) {
  const int32_t bit = int32_t(1u << (uint32_t(index) & 31));
  if (set != 0)
    field12c |= bit;
  else
    field12c &= ~bit;
}

// MCX.EXE 2.99.7.2601 @ 0x006c5fa0 ?getGroup@TacticalOrder@@QAEJJPAPAVMover@@0J@Z (TacticalOrder::getGroup)
// In a network game, the commander's movers the group's bits name (12 places), and its point; else none. Answers
// how many.
int32_t TacticalOrder::getGroup(int32_t commander, Mover** movers, Mover** point, int32_t /*unused*/) {
  if (!inNetworkGame()) return 0;
  auto at = [&](int32_t i) {
    return static_cast<Mover*>(networkCommanderMover(commander, i));
  };
  int32_t bits = field12c, count = 0;
  for (int32_t i = 0; i < 12; ++i) {
    if (bits & 1) {
      *movers++ = at(i);
      ++count;
    }
    bits >>= 1;
  }
  *point = nullptr;
  if (int8_t(field129) != 0xf) *point = at(int8_t(field129));
  return count;
}

// --- _MoveOrders ------------------------------------------------------------------------------------------------

void _MoveOrders::init() {
  origin = 1;
  time = events.scenarioTime;
  moveSpeedType = 3;
  goalTargetPos = vector_3d{0.0f, 0.0f, 0.0f};
  goalPoint = vector_3d{NO_GOAL, NO_GOAL, NO_GOAL};
  routeGoals[0] = vector_3d{NO_GOAL, NO_GOAL, NO_GOAL};
  routeGoals[1] = vector_3d{NO_GOAL, NO_GOAL, NO_GOAL};
  moveSpeedVelocity = 0.0f;
  pathEnd = vector_3d{NO_WAYPOINT, NO_WAYPOINT, NO_WAYPOINT};
  spriteState = 2;
  spritePercent = 100;
  goalKind = -1;
  goalTarget = nullptr;
  fielddc4 = 0.0f;
  fielddc8 = 0;
  numWayPoints = 0;
  wayPointIndex = 0;
  patrol = 0;
  routeKind = 0;
  numRouteSteps = 0;
  routeStep = 0;
  movePath[0] = nullptr;
  movePath[1] = nullptr;
  rerouteTime = -1.0f;
  moveMode = 1;
  moveModeGoal = 1;
  field1dc0 = 0;
  yieldUntil = -1.0f;
  yielding = 0;
  waitUntil = -1.0f;
  running = 0;
}

// --- MechWarrior: made and unmade -----------------------------------------------------------------------------

// systemHeap's block of the original's 0x1e5c bytes, the pilot beside it (heapObjectNew, docs/heaps.md).
void* MechWarrior::operator new(size_t size) noexcept {
  return systemHeap != nullptr ? heapObjectNew(systemHeap, size, 0x1e5c) : nullptr;  // FIX (A): no heap, none
}

void MechWarrior::operator delete(void* p) noexcept {
  if (p != nullptr) heapObjectDelete(systemHeap, p);
}

// MCX.EXE 2.99.7.2601 @ 0x006a1810 ?lobotomy@MechWarrior@@QAEXXZ (MechWarrior::lobotomy)
void MechWarrior::lobotomy() {
  if (brain != 0) {
    ABLModule::at(brain)->destroy();
    ABLModule::operator_delete(brain);
  }
  brain = 0;
  std::memset(alarmFns, 0, sizeof(alarmFns));
}

// MCX.EXE 2.99.7.2601 @ 0x006a1850 ?init@MechWarrior@@QAEXXZ (MechWarrior::init)
void MechWarrior::init() {
  professionalism = 40;
  decorum = 40;
  aggressiveness = 40;
  courage = 40;
  name = nullptr;
  field40 = -1000.0f;
  field4c = -1000.0f;
  callsign = nullptr;
  picture = nullptr;
  team = nullptr;
  pilotVideo = nullptr;
  pilotAudio = nullptr;
  brainName = nullptr;
  vehicle = nullptr;
  wounds = 0.0f;
  field30 = 0;
  field34 = 0;
  ejects = 0;
  rank = 0;
  field54 = -1;
  field44 = 0;
  field48 = 0;
  std::memset(field6c, 0, 0xe4 - 0x6c);  // +0x6c..+0xe3 (the two loops; +0xe4..+0xe7 are left)
  for (int32_t i = 0; i < 4; ++i) {
    skillLevel[i] = 0.0f;
    skillPoints[i] = 0.0f;
  }
  brain = 0;
  std::memset(alarmFns, 0, sizeof(alarmFns));
  const int32_t n15 = numWarriors % 15;
  field3d0 = float(double(numWarriors % 30) * 0.2);
  field3d4 = float(double(n15) * 0.1);
  field3d8 = float(double(n15) * 0.2);
  std::memset(field3dc, 0, sizeof(field3dc));
  field45c = -2;
  field460 = 0;
  field464 = 0;
  field468 = 0;
  for (int32_t i = 0; i < 3; ++i) tacOrder[i].init();
  queuedOrders = nullptr;
  enableTacOrderQueue();
  fieldd74 = 0;
  fieldd78 = 0;
  fieldd7c = 0;
  fieldd80[0] = 0;
  fieldd88 = 1;
  fieldd8c = 0;
  fieldd70 = 0;
  curTacOrder.init();
  lastTacOrder.init();
  field1e3c[0] = 0;
  moveOrders.init();
  attackOrders.init();
  field1e24 = 1;
  field1e04 = 10.0f;
  field1e08 = 10.0f;
  field1dfc = 0;
  field1e00 = 0;
  field1e0c = 0;
  field1e14 = -1.0f;
  field1e18 = -1.0f;
  field1e20 = 0;
  for (int32_t i = 0; i < 2; ++i) {
    // MovePath's inline constructor: only these fields.
    MovePath* p = static_cast<MovePath*>(MovePath::operator new(sizeof(MovePath)));
    if (p) {
      p->goal = vector_3d{0.0f, 0.0f, 0.0f};
      p->numSteps = 0;
      p->numStepsWhenNotPaused = 0;
      p->curStep = 0;
      p->cost = 0;
      p->marked = 0;
      p->globalStep = -1;
    }
    moveOrders.movePath[i] = p;
    if (p == nullptr) Fatal(0, " No RAM for warrior path ");
  }
  queuedRequest = nullptr;
  targetObject = nullptr;
  targetSetTime = -1.0f;
  targetKeepDisabled = 0;
  targetOwnSide = 0;
  for (int32_t alarm = 0; alarm < NUM_ALARMS; ++alarm) clearAlarm(alarm);
  field124 = -1.0f;
  attackRadius = DefaultAttackRadius;
  if (sortList == nullptr) {
    sortList = new (std::nothrow) SortList;
    if (sortList == nullptr) Fatal(0, " Unable to create Warrior::sortList ");
    sortList->init(100);
  }
  debugFlag = 0;
  field1e54 = 0;
  field2b8 = 0;
  field1e58 = 0;
  ++numWarriors;
}

// MCX.EXE 2.99.7.2601 @ 0x006a1b60 ?init@MechWarrior@@QAEJPAVFitIniFile@@@Z (MechWarrior::init)
// Reads the pilot's profile. Quirk (kept): with no Status block, or no Wounds in it, it answers that error.
int32_t MechWarrior::init(FitIniFile* file) {
  char text[512];
  char video[512];
  int32_t result = file->seekBlock("General");
  if (result != 0) return result;
  result = file->readIdString("Name", text, 0x1ff);
  if (result != 0) return result;
  if (file->readIdLong("DescIndex", descIndex) != 0) descIndex = -1;
  if (file->readIdLong("NameIndex", nameIndex) != 0) nameIndex = -1;
  name = heapCopy(text);
  if (file->readIdBoolean("NotMineYet", notMineYet) != 0) notMineYet = 0;
  if (file->readIdString("Picture", text, 0x1ff) == 0)
    picture = heapCopy(text);
  else
    picture = heapCopy("pilotx.gif");
  result = file->readIdString("Callsign", text, 0x1ff);
  if (result != 0) return result;
  callsign = heapCopy(text);
  if (file->readIdUChar("OldPilot", oldPilot) != 0) oldPilot = 0;

  bool haveRadio = false;
  if (file->readIdString("pilotAudio", text, 0x1ff) == 0) {
    pilotAudio = heapCopy(text);
    if (file->readIdString("pilotVideo", video, 0x1ff) != 0) video[0] = '\0';
    pilotVideo = heapCopy(video);
    Radio* r = new (std::nothrow) Radio;
    radio = r;
    if (r->init(text, 0x19000, video) == 0) {
      haveRadio = true;
    } else if (r) {
      delete r->radioMessages;
      r->radioMessages = nullptr;
      delete r;
    }
  }
  if (!haveRadio) radio = nullptr;

  if (file->readIdLong("PaintScheme", paintScheme) != 0) paintScheme = -1;
  result = file->seekBlock("PersonalityTraits");
  if (result != 0) return result;
  char c = 0;
  if ((result = file->readIdChar("Professionalism", c)) != 0) return result;
  professionalism = int8_t(c);
  if ((result = file->readIdChar("Decorum", c)) != 0) return result;
  decorum = int8_t(c);
  if ((result = file->readIdChar("Aggressiveness", c)) != 0) return result;
  aggressiveness = int8_t(c);
  if ((result = file->readIdChar("Courage", c)) != 0) return result;
  courage = int8_t(c);
  startCourage = courage;

  result = file->seekBlock("Skills");
  if (result != 0) return result;
  for (int32_t i = 0; i < 4; ++i) {
    result = file->readIdChar(SkillsTable[i], c);
    if (result != 0) return result;
    skills[i] = int8_t(c);
    skillLevel[i] = float(int32_t(skills[i]));
  }
  if (file->seekBlock("OriginalSkills") == 0) {
    for (int32_t i = 0; i < 4; ++i) {
      if (file->readIdChar(SkillsTable[i], c) != 0)
        originalSkills[i] = skills[i];
      else
        originalSkills[i] = int8_t(c);
    }
  } else {
    for (int32_t i = 0; i < 4; ++i) originalSkills[i] = skills[i];
  }
  if (file->seekBlock("LatestSkills") == 0) {
    for (int32_t i = 0; i < 4; ++i) {
      if (file->readIdChar(SkillsTable[i], c) != 0)
        latestSkills[i] = skills[i];
      else
        latestSkills[i] = int8_t(c);
    }
  } else {
    for (int32_t i = 0; i < 4; ++i) latestSkills[i] = skills[i];
  }
  if (file->seekBlock("SkillPoints") == 0) {
    for (int32_t i = 0; i < 4; ++i)
      if (file->readIdFloat(SkillsTable[i], skillPoints[i]) != 0) skillPoints[i] = 0.0f;
  } else {
    for (int32_t i = 0; i < 4; ++i) skillPoints[i] = 0.0f;
  }
  calcRank();

  result = file->seekBlock("Status");
  if (result != 0) return result;
  char w = 0;
  result = file->readIdChar("Wounds", w);
  if (result != 0) return result;
  wounds = float(int32_t(int8_t(w)));
  std::memset(field6c, 0, 0xd4 - 0x6c);  // +0x6c..+0xd3
  const int32_t roll = RandomNumber(100);
  if (roll <= skills[0] + 30 && roll < 95) {
    ejects = 1;
    return 0;
  }
  ejects = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a2450 ?destroy@MechWarrior@@QAEXXZ (MechWarrior::destroy)
void MechWarrior::destroy() {
  if (name) {
    heapFree(name);
    name = nullptr;
  }
  if (picture) {
    heapFree(picture);
    picture = nullptr;
  }
  if (callsign) {
    heapFree(callsign);
    callsign = nullptr;
  }
  if (brain != 0) {
    ABLModule::at(brain)->destroy();
    ABLModule::operator_delete(brain);
    brain = 0;
  }
  for (int32_t i = 0; i < 2; ++i) {
    if (moveOrders.movePath[i]) {
      moveOrders.movePath[i]->destroy();
      MovePath::operator delete(moveOrders.movePath[i]);
      moveOrders.movePath[i] = nullptr;
    }
  }
  if (--numWarriors == 0) {
    if (sortList) {
      sortList->destroy();
      delete sortList;
    }
    sortList = nullptr;
  }
  heapFree(brainName);
  brainName = nullptr;
  heapFree(pilotAudio);
  pilotAudio = nullptr;
  heapFree(pilotVideo);
  pilotVideo = nullptr;
}

// --- MechWarrior: its unit --------------------------------------------------------------------------------------

// MCX.EXE 2.99.7.2601 @ 0x006a2b10 ?getGroup@MechWarrior@@QAEPAVMoverGroup@@XZ (MechWarrior::getGroup)
MoverGroup* MechWarrior::getGroup() { return vehicle ? vehicle->group : nullptr; }

// MCX.EXE 2.99.7.2601 @ 0x006a2b30 ?getPoint@MechWarrior@@QAEPAVMover@@XZ (MechWarrior::getPoint)
Mover* MechWarrior::getPoint() {
  MoverGroup* group = getGroup();
  return group ? static_cast<Mover*>(group->getPoint()) : nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006a2b50 ?onHomeTeam@MechWarrior@@QAEHXZ (MechWarrior::onHomeTeam)
int32_t MechWarrior::onHomeTeam() { return team == homeTeam; }

// MCX.EXE 2.99.7.2601 @ 0x006a2b70 ?underHomeCommand@MechWarrior@@QAEHXZ (MechWarrior::underHomeCommand)
int32_t MechWarrior::underHomeCommand() { return vehicle ? vehicle->localMoverId > -1 : 0; }

// MCX.EXE 2.99.7.2601 @ 0x006a2e00 ?setTeam@MechWarrior@@QAEXPAVTeam@@@Z (MechWarrior::setTeam)
// FIX (A): no team leaves the alignment (the original read address 8).
void MechWarrior::setTeam(Team* newTeam) {
  team = newTeam;
  if (newTeam) alignment = int8_t(newTeam->alignment);
}

// MCX.EXE 2.99.7.2601 @ 0x006a2e20 ?setVehicle@MechWarrior@@QAEXPAVGameObject@@@Z (MechWarrior::setVehicle)
void MechWarrior::setVehicle(GameObject* newVehicle) {
  // FIX (A): no vehicle is the Fatal's (the original read its class through 0 first).
  if (newVehicle == nullptr || !isMoverClass(newVehicle)) Fatal(0, " bad vehicle type ");
  vehicle = static_cast<Mover*>(newVehicle);
  if (radio) radio->owner = this;
}

// MCX.EXE 2.99.7.2601 @ 0x006a2e70 ?setBrainName@MechWarrior@@QAEXPAD@Z (MechWarrior::setBrainName)
void MechWarrior::setBrainName(const char* newName) { brainName = heapCopy(newName); }

namespace {
char alarmNames[NUM_ALARMS][36] = {
    "handletargetofweaponfire", "handlehitbyweaponfire", "handledamagetakenrate", "handledeathofmate",
    "handlecripplingoffriendlyvehicle", "handledestructionoffriendlyvehicle", "handleincapacitationofvehicle",
    "handledestructionofvehicle", "handlewithdraw", "handlemoralebreak", "handlecollision", "handleguardbreach",
    "handlekilledtarget", "handlematefiredweapon", "handleplayerorder", "handlenomovepath", "handlegateclosing"};
}  // namespace

char* pilotAlarmFunctionName[NUM_ALARMS] = {
    alarmNames[0],  alarmNames[1],  alarmNames[2],  alarmNames[3],  alarmNames[4],  alarmNames[5],
    alarmNames[6],  alarmNames[7],  alarmNames[8],  alarmNames[9],  alarmNames[10], alarmNames[11],
    alarmNames[12], alarmNames[13], alarmNames[14], alarmNames[15], alarmNames[16]};

// MCX.EXE 2.99.7.2601 @ 0x006a2ec0 ?setBrain@MechWarrior@@QAEJJ@Z (MechWarrior::setBrain)
int32_t MechWarrior::setBrain(int32_t brainHandle) {
  if (brain != 0) {
    ABLModule::at(brain)->destroy();
    ABLModule::operator_delete(brain);
    brain = 0;
    std::memset(alarmFns, 0, sizeof alarmFns);
  }
  if (brainHandle <= -1) return 0;
  brain = ABLModule::create();
  if (brain == 0) return 0;  // FIX (A): docs/fixes.md (MechWarrior::setBrain).
  const int32_t result = ABLModule::at(brain)->init(brainHandle);
  if (result != 0) return result;
  char moduleName[500];  // ebp-0x1f4
  std::snprintf(moduleName, sizeof moduleName, "Pilot %s", name != nullptr ? name : "(null)");  // FIX (A): docs/fixes.md (MechWarrior::setBrain).
  ABLModule::at(brain)->setName(moduleName);
  for (int32_t alarm = 0; alarm < NUM_ALARMS; ++alarm)
    alarmFns[alarm] = int32_t(ABLModule::at(brain)->findFunction(pilotAlarmFunctionName[alarm], 1));
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006a3050 ?getVehicleStatus@MechWarrior@@QAEJXZ (MechWarrior::getVehicleStatus)
int32_t MechWarrior::getVehicleStatus() { return vehicle ? int32_t(uint8_t(vehicle->status)) : -1; }

// MCX.EXE 2.99.7.2601 @ 0x006a30c0 ?getAttackerInfo@MechWarrior@@QAEPAU_AttackerRec@@K@Z (MechWarrior::getAttackerInfo)
// FIX (A): docs/fixes.md (MechWarrior::getAttackers): a count past the 50 records the list holds is read as 50.
MechWarrior::AttackerRec* MechWarrior::getAttackerInfo(uint32_t attackerId) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"
  static_assert(offsetof(MechWarrior, field128) % alignof(AttackerRec) == 0);
#pragma clang diagnostic pop
  auto* const records = reinterpret_cast<AttackerRec*>(field128);
  for (int32_t i = 0; i < field2b8 && i < 50; ++i)
    if (records[i].attackerId == attackerId) return &records[i];
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006a3100 ?getAttackers@MechWarrior@@QAEJPAKM@Z (MechWarrior::getAttackers)
// The seconds are taken from scenarioTime as a float (0x006a3117), kept when the record's time is not below it (fcomp,
// test ah 1: unordered too is below).
int32_t MechWarrior::getAttackers(uint32_t* list, float seconds) {
  const float since = float(double(events.scenarioTime) - double(seconds));
  auto* const records = reinterpret_cast<AttackerRec*>(field128);
  int32_t found = 0;
  for (int32_t i = 0; i < field2b8 && i < 50; ++i) {
    if (!(records[i].lastTime < since) && !std::isnan(records[i].lastTime) && !std::isnan(since)) {
      ++found;
      *list++ = records[i].attackerId;
    }
  }
  return found;
}

// MCX.EXE 2.99.7.2601 @ 0x006a36e0 ?isJumping@MechWarrior@@QAEHPAVvector_3d@@@Z (MechWarrior::isJumping)
int32_t MechWarrior::isJumping(vector_3d* jumpGoal) { return vehicle ? vehicle->isJumping(jumpGoal) : 0; }

// --- MechWarrior: its movement ----------------------------------------------------------------------------------

// MCX.EXE 2.99.7.2601 @ 0x006a3380 ?clearMoveOrders@MechWarrior@@QAEXXZ (MechWarrior::clearMoveOrders)
void MechWarrior::clearMoveOrders() {
  setMoveGoal(-1, nullptr, nullptr);
  setMoveWayPath(nullptr, 0);
  for (int32_t i = 0; i < 2; ++i)
    if (moveOrders.movePath[i]) moveOrders.movePath[i]->clear();
  moveOrders.moveMode = 1;
  moveOrders.moveModeGoal = 1;
  moveOrders.yielding = 0;
  moveOrders.field1dc0 = 0;
  moveOrders.yieldUntil = -1.0f;
  moveOrders.waitUntil = -1.0f;
  moveOrders.rerouteTime = -1.0f;
  setMoveGlobalPath(nullptr, 0);
  if (PathManager) PathManager->remove(this);  // FIX (A): no path manager, none to leave (the original called through 0)
}

// MCX.EXE 2.99.7.2601 @ 0x006a3410 ?setMoveGoal@MechWarrior@@QAEJKPAVvector_3d@@PAVGameObject@@@Z
// (MechWarrior::setMoveGoal)
// type -1 none, 0 a place, else the goal object's part id. A place under -10 high is put on the ground (and the
// caller's point with it). Quirk (kept): the compare reads one x87 flag (`test ah, 1`), so a NaN height is put on
// the ground too (docs/pilots.md, "calcWithdrawGoal and the x87 NaN").
int32_t MechWarrior::setMoveGoal(int32_t type, vector_3d* location, GameObject* object) {
  moveOrders.goalKind = type;
  if (type == 0) {
    if (!(location->z >= -10.0f)) location->z = land->getTerrainElevation(*location);
    moveOrders.goalPoint = *location;
    moveOrders.goalTarget = nullptr;
    return 0;
  }
  if (type != -1) {
    if (!(location->z >= -10.0f)) location->z = land->getTerrainElevation(*location);
    moveOrders.goalPoint = *location;
    if (object == nullptr) object = static_cast<GameObject*>(objectList->findObjectFromPart(type));
    moveOrders.goalTarget = object;
    return 0;
  }
  moveOrders.origin = 1;
  moveOrders.goalKind = -1;
  moveOrders.goalTarget = nullptr;
  moveOrders.goalPoint = vector_3d{NO_GOAL, NO_GOAL, NO_GOAL};
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a3520 ?pausePath@MechWarrior@@QAEXXZ (MechWarrior::pausePath)
void MechWarrior::pausePath() {
  if (moveOrders.movePath[0]) moveOrders.movePath[0]->numSteps = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a3540 ?resumePath@MechWarrior@@QAEXXZ (MechWarrior::resumePath)
void MechWarrior::resumePath() {
  if (moveOrders.movePath[0]) moveOrders.movePath[0]->numSteps = moveOrders.movePath[0]->numStepsWhenNotPaused;
}

// MCX.EXE 2.99.7.2601 @ 0x006a3560 ?rethinkPath@MechWarrior@@QAEXK@Z (MechWarrior::rethinkPath)
// The strategy is unused. A short path asks again while a queued order has a way point; a long route asks again
// for its step unless on the last. Otherwise the move ends (alarm 0xf, -9).
void MechWarrior::rethinkPath(uint32_t /*strategy*/) {
  vector_3d next;
  const int32_t haveNext = getNextWayPoint(next, 0);
  if (moveOrders.routeKind == 1) {
    if (haveNext) {
      moveOrders.movePath[0]->numSteps = 0;
      requestMovePath(curTacOrder.field124, 0x281, 1);
      return;
    }
  } else if (moveOrders.routeKind == 2) {
    if (moveOrders.movePath[0]->globalStep != moveOrders.numRouteSteps - 1) {
      moveOrders.movePath[0]->numSteps = 0;
      requestMovePath(curTacOrder.field124, 0x281, 2);
      return;
    }
    if (haveNext) return;
  } else {
    return;
  }
  clearMoveOrders();
  if (curTacOrder.isMoveOrder() || curTacOrder.isWayPathOrder())
    clearCurTacOrder(1, 0);
  triggerAlarm(0xf, -9);
}

// MCX.EXE 2.99.7.2601 @ 0x006a3660 ?getMoveDistanceLeft@MechWarrior@@QAEMXZ (MechWarrior::getMoveDistanceLeft)
// The path's distance left, plus, on a long route, what the doors after its step cost. Returned as st0 holds it.
double MechWarrior::getMoveDistanceLeft() {
  double distance = 0.0;
  MovePath* p = moveOrders.movePath[0];
  if (p && p->numStepsWhenNotPaused > 0) {
    distance = p->getDistanceLeft(getVehicle()->getPosition(), -1);
    if (moveOrders.routeKind == 2) {
      // FIX (A): a step outside the route adds nothing (the original read past it).
      const int32_t s = p->globalStep;
      distance = distance + double(s >= 0 && s < MAX_GLOBAL_PATH_STEPS ? moveOrders.route[s].costLeft : 0);
    }
  }
  return distance;
}

// MCX.EXE 2.99.7.2601 @ 0x006a3700 ?getMovePath@MechWarrior@@QAEPAVMovePath@@XZ (MechWarrior::getMovePath)
// The path being followed. When it is done, the next one (if found) takes its place: its target updated, the
// pilot yielding or waiting as before, and the move goal set from it.
MovePath* MechWarrior::getMovePath() {
  MovePath** paths = moveOrders.movePath;
  Assert(paths[0] && paths[1], 0, " NULL move paths ");
  // FIX (A): a path missing (the original asserts, then reads through null): path[0] while it has steps, else
  // none, nothing swapped.
  if (paths[0] == nullptr || paths[1] == nullptr)
    return paths[0] != nullptr && paths[0]->numStepsWhenNotPaused != 0 ? paths[0] : nullptr;
  if (paths[0]->numStepsWhenNotPaused != 0) return paths[0];
  paths[0]->clear();
  MovePath* t = paths[0];
  paths[0] = paths[1];
  paths[1] = t;
  MovePath* p = paths[0];
  if (p->numStepsWhenNotPaused <= 0) return p;
  GameObject* obj = nullptr;
  if (moveOrders.goalKind == -1) {
    p->numStepsWhenNotPaused = 0;
    return p;
  }
  if (moveOrders.goalKind != 0) {
    obj = moveOrders.goalTarget;
    if (obj == nullptr) obj = static_cast<GameObject*>(objectList->findObjectFromPart(moveOrders.goalKind));
    if (obj == nullptr) {
      p->numStepsWhenNotPaused = 0;
      return p;
    }
    p->target = obj->getPosition();
  }
  if (moveOrders.yieldUntil > -1.0f) {
    p->numSteps = 0;
    moveOrders.yieldUntil = float(double(events.scenarioTime) + 1.5);
  } else if (moveOrders.waitUntil > -1.0f) {
    p->numSteps = 0;
  } else {
    moveOrders.yieldUntil = -1.0f;
    moveOrders.yielding = 0;
  }
  setMoveGoal(obj ? obj->partId : 0, &p->goal, nullptr);
  if (paths[0]->globalStep == moveOrders.numRouteSteps - 1) {
    moveOrders.pathEnd = paths[0]->step(paths[0]->numStepsWhenNotPaused - 1).destination;
    curTacOrder.setWayPoint(0, moveOrders.pathEnd);
  }
  return paths[0];
}

// MCX.EXE 2.99.7.2601 @ 0x006a38c0 ?setMoveWayPath@MechWarrior@@QAEXPAU_WayPath@@H@Z (MechWarrior::setMoveWayPath)
// FIX (A): a way path of more than 15 points copies 15 (the original wrote on past the list, over the count).
void MechWarrior::setMoveWayPath(_WayPath* way, int32_t patrol) {
  if (way == nullptr) {
    moveOrders.numWayPoints = 0;
  } else {
    const int32_t n = way->numPoints;
    const int32_t copy = n < 0 ? 0 : n > TacticalOrder::MAX_WAYPOINTS ? TacticalOrder::MAX_WAYPOINTS : n;
    for (int32_t i = 0; i < copy; ++i) moveOrders.wayPoints[i] = way->points[i];
    moveOrders.numWayPoints = int8_t(n);
  }
  if (InitWayPath) {
    moveOrders.wayPointIndex = 0;
    moveOrders.patrol = patrol != 0;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006a3940 ?addMoveWayPoint@MechWarrior@@QAEXVvector_3d@@H@Z (MechWarrior::addMoveWayPoint)
// FIX (A): a 16th point is dropped, the count still going up. The original wrote past the list, over its own
// count (stored again after), index, patrol flag and route kind, then routeGoals (docs/fixes.md).
void MechWarrior::addMoveWayPoint(vector_3d wayPoint, int32_t patrol) {
  const int32_t n = moveOrders.numWayPoints;
  if (n >= 0 && n < TacticalOrder::MAX_WAYPOINTS) moveOrders.wayPoints[n] = wayPoint;
  moveOrders.numWayPoints = int8_t(n + 1);
  if (moveOrders.numWayPoints == 1) moveOrders.patrol = patrol != 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a39a0 ?setMoveGlobalPath@MechWarrior@@QAEXPAU_GlobalPathStep@@J@Z
// (MechWarrior::setMoveGlobalPath)
// FIX (A): a route over 0x50 steps copies none (the original stopped at Fatal, then copied past the list).
void MechWarrior::setMoveGlobalPath(GlobalPathStep* steps, int32_t numSteps) {
  if (numSteps > MAX_GLOBAL_PATH_STEPS) Fatal(0, " Global Path Too Long ");
  if (numSteps > 0 && numSteps <= MAX_GLOBAL_PATH_STEPS && steps)
    std::memcpy(moveOrders.route, steps, size_t(numSteps) * sizeof(GlobalPathStep));
  moveOrders.numRouteSteps = int8_t(numSteps);
  moveOrders.routeStep = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a3a00 ?requestMovePath@MechWarrior@@QAEXJKJ@Z (MechWarrior::requestMovePath)
void MechWarrior::requestMovePath(int32_t selectionIndex, uint32_t moveParams, int32_t initPos) {
  PathManager->request(this, selectionIndex, moveParams, 255.0f, initPos);
}

// MCX.EXE 2.99.7.2601 @ 0x006a3a30 ?calcMovePath@MechWarrior@@QAEJJKJ@Z (MechWarrior::calcMovePath)
// The path to the move goal: an escape path, a short path when the goal is near (or long-range routes are off, to a
// point that far toward it), else a long-range route through GlobalMap's areas, a step at a time. The path found
// goes in path[0] (none being followed) or path[1] (the next). 0, or an error also raised as alarm 0xf.
// docs/pilots.md, "calcMovePath".
int32_t MechWarrior::calcMovePath(int32_t selectionIndex, uint32_t moveParams, int32_t initPos) {
  Mover* veh = vehicle;
  MovePath** paths = moveOrders.movePath;
  int32_t err = 0;
  int32_t pathNum = -1;
  int32_t n = 0;
  int32_t cur = 0;
  int32_t sRow = 0, sCol = 0, sCellRow = 0, sCellCol = 0;
  int32_t gRow = 0, gCol = 0, gCellRow = 0, gCellCol = 0;
  int32_t startArea = -1;
  bool simple = false, longRange = false, startOpen = false, yield = false;
  GameObject* obj = nullptr;
  vector_3d goal;
  vector_3d pos;

  // The mover locked out of its own way, and the one it rams (MoveMap's MovingObject and RamObject).
  auto lockForPath = [&]() {
    MovingObject = veh;
    veh->updatePathLock(0);
    RamObject = nullptr;
    if (curTacOrder.code == 0x10 && curTacOrder.attackKind == 2) {
      RamObject = curTacOrder.target;
      if (RamObject && isMoverClass(RamObject)) static_cast<Mover*>(RamObject)->updatePathLock(0);
    }
  };
  auto unlockAfterPath = [&]() {
    if (RamObject && isMoverClass(RamObject)) static_cast<Mover*>(RamObject)->updatePathLock(1);
    veh->updatePathLock(1);
    MovingObject = nullptr;
    RamObject = nullptr;
  };
  auto targetAndGoal = [&](MovePath* p) {
    int32_t id = 0;
    if (obj) {
      p->target = obj->getPosition();
      id = obj->partId;
    }
    setMoveGoal(id, &goal, nullptr);
  };
  const uint32_t notElemental = veh->objectClass != 4 ? 0x80u : 0u;

  {
    vector_3d jumpGoal;
    if (isJumping(&jumpGoal)) {
      pos = jumpGoal;
    } else {
      pos = veh->getPosition();
      const _ObjectPosition* op = veh->getObjPosition();
      if (GameMap->cellAt(op->row, op->col).getCellPassable(op->cellRow, op->cellCol) == 0)
        pos = veh->lastValidPosition;
    }
  }
  GameMap->worldToMapPos(pos, sRow, sCol, sCellRow, sCellCol);
  startArea = areaAt(sRow, sCol);

  const bool escape = ((moveParams >> 13) & 1) != 0;
  obj = moveOrders.goalTarget;
  goal = moveOrders.goalPoint;
  if (moveOrders.goalKind == -1) {
    err = -1;
    goto FAIL_ERR;
  }
  if (moveOrders.goalKind != 0) {
    if (obj == nullptr) obj = static_cast<GameObject*>(objectList->findObjectFromPart(moveOrders.goalKind));
    if (obj == nullptr) {
      err = -2;
      goto FAIL_ERR;
    }
  }

  if (moveParams & 0x100) {
    moveOrders.routeGoals[0] = goal;
    moveOrders.routeKind = 0;
    moveOrders.numRouteSteps = 0;
    if (moveOrders.moveModeGoal == 3 || moveOrders.moveModeGoal == 4 || moveOrders.moveModeGoal == 5) {
      moveOrders.moveMode = 1;
      moveOrders.moveModeGoal = 1;
    }
    pathNum = 0;
  }
  yield = moveOrders.yieldUntil > -1.0f;
  if (moveParams & 0x200) {
    if (obj) {
      vector_3d at = obj->getPosition();
      setMoveGoal(obj->partId, &at, obj);
    } else {
      setMoveGoal(0, &moveOrders.routeGoals[0], nullptr);
    }
    goal = moveOrders.goalPoint;
    for (int32_t i = 0; i < 2; ++i)
      if (paths[i]) paths[i]->clear();
    moveOrders.routeKind = 0;
    moveOrders.numRouteSteps = 0;
    moveOrders.moveMode = 1;
    moveOrders.moveModeGoal = 1;
    pathNum = 0;
  }
  if (!(goal.x >= -666000.0f)) goto END;  // also NaN, as the original's compare
  if (pathNum == -1) pathNum = paths[0]->numStepsWhenNotPaused != 0;
  if (moveOrders.routeKind != 0) {
    if (moveOrders.routeKind == 2) ++moveOrders.routeStep;
    goto STEP2;
  }

  if (!escape) {
    if (veh->localMoverId > -1 && curTacOrder.code != 0 && curTacOrder.origin == 0) moveParams |= 0x800;
    if (veh->calcMoveGoal(obj, goal, 6, 6, 6, selectionIndex, goal, moveParams) != 0) {
      err = -3;
      goto FAIL_ERR;
    }
  }
  moveOrders.routeGoals[1] = goal;

  if (escape) {
    Assert(pathNum == 0, uint32_t(pathNum), " Warrior.calcMovePath: escapePath should be pathNum 0 ");
    moveOrders.routeKind = 1;
    lockForPath();
    vector_3d escapeGoal;
    n = veh->calcEscapePath(paths[pathNum], pos, goal, nullptr, moveParams | notElemental | 0x40, escapeGoal);
    unlockAfterPath();
    if (n <= 0) {
      err = -5;
      goto FAIL_ERR;
    }
    paths[pathNum]->numSteps = n;
    paths[pathNum]->numStepsWhenNotPaused = n;
    moveOrders.pathEnd = paths[pathNum]->step(n - 1).destination;
    curTacOrder.setWayPoint(0, moveOrders.pathEnd);
    targetAndGoal(paths[pathNum]);
    moveOrders.fielddc4 = MovementUpdateFrequency + events.scenarioTime;
    if (pathNum != 0) goto END;
    goto YIELD;
  }

  // Already there (unless told to path anyway): the goal is cleared, not the orders.
  {
    const float there = veh->distanceFrom(goal);
    if ((there < MoveMarginOfError[1] || std::isnan(there)) && !(moveParams & 1)) {  // NaN counts as there
      moveOrders.origin = 1;
      moveOrders.goalKind = -1;
      moveOrders.goalTarget = nullptr;
      moveOrders.goalPoint = vector_3d{NO_GOAL, NO_GOAL, NO_GOAL};
      err = -4;
      goto FAIL_ERR;
    }
  }
  GameMap->worldToMapPos(goal, gRow, gCol, gCellRow, gCellCol);
  simple = std::abs(gRow - sRow) <= SimpleMovePathRange && std::abs(gCol - sCol) <= SimpleMovePathRange;
  // FIX (A): no team, or one outside the table, has long-range routes off (the original read past the table).
  longRange = team && team->id >= 0 && team->id < 3 && LongRangeMovementEnabled[team->id] != 0;
  startOpen = startArea >= 0 && !areaClosed(startArea);
  if (!simple && !longRange) {
    // Too far for a short path and no long routes: a point that far toward the goal instead.
    const float facing = veh->relFacingTo(goal, -1);
    const float dist =
        float(double(float(SimpleMovePathRange)) * double(metersPerWorldUnit) * double(Terrain::metersPerVertex));
    goal = veh->relativePosition(-facing, dist, 2);
    moveOrders.routeGoals[1] = goal;
    GameMap->worldToMapPos(goal, gRow, gCol, gCellRow, gCellCol);
    simple = true;
  }
  if (!simple) {
    if (longRange) goto LONG;
  }

  // SHORT: a path within the window.
  moveOrders.routeKind = 1;
  lockForPath();
  moveParams |= notElemental;  // kept for the steps after (the original stored it back)
  n = veh->calcMovePath(paths[pathNum], 1, pos, goal, nullptr, moveParams | 0x40);
  unlockAfterPath();
  if (n <= 0) {
    if (startArea == -1) goto ALARM13_A;
    if (longRange) goto LONG;
    err = -5;
    goto FAIL_ERR;
  }
  if (selectionIndex > 0) {
    n -= (selectionIndex / GroupMoveTrailLen[1]) * GroupMoveTrailLen[0];
    if (n <= 0) {
      clearMoveOrders();
      err = -4;
      goto FAIL_ERR;
    }
  }
  paths[pathNum]->numSteps = n;
  paths[pathNum]->numStepsWhenNotPaused = n;
  moveOrders.pathEnd = paths[pathNum]->step(n - 1).destination;
  curTacOrder.setWayPoint(0, moveOrders.pathEnd);
  targetAndGoal(paths[pathNum]);
  moveOrders.fielddc4 = MovementUpdateFrequency + events.scenarioTime;
  if (simple) goto STEP2;

LONG: {
  moveOrders.pathEnd = goal;
  curTacOrder.setWayPoint(0, moveOrders.pathEnd);
  const int32_t goalArea = areaAt(gRow, gCol);
  int32_t r = -1;
  // GlobalMap::calcPath (0x006bfef0). FIX (A): no long-range map (only in tests): no route (the original read
  // through 0).
  if (startOpen) r = GlobalMoveMap ? GlobalMoveMap->calcPath(startArea, goalArea, moveOrders.route) : 0;
  if (!startOpen || r == -1) goto ALARM13_B;
  if (r == 0) {
    clearMoveOrders();
    LastMoveCalcErr = -7;
    triggerAlarm(0xf, -7);
    if (moveParams & 0x1000) radioMessage(0x1a, 1);
    return LastMoveCalcErr;
  }
  moveOrders.routeKind = 2;
  moveOrders.numRouteSteps = int8_t(r);
  moveOrders.routeStep = 0;
}

STEP2:
  if (moveOrders.routeKind != 2) {
    if (moveOrders.routeKind != 0 && moveOrders.routeKind != 1) Fatal(0, " Bad Move Path Type ");
    if (pathNum != 0) goto END;
    goto YIELD;
  }
  cur = moveOrders.routeStep;
  if (cur == moveOrders.numRouteSteps) goto END;
  {
    // FIX (A): a step outside the route reads as zeros (the original read past it, outside the pilot).
    static GlobalPathStep noStep{};
    auto stepAt = [&](int32_t i) -> GlobalPathStep* {
      if (i >= 0 && i < MAX_GLOBAL_PATH_STEPS) return &moveOrders.route[i];
      noStep = GlobalPathStep{};
      return &noStep;
    };
    if (cur != 0) {
      GlobalPathStep before = *stepAt(cur - 1);
      // GlobalMap::getDoorWorldPos (0x006bf830). FIX (A): no long-range map (only in tests): the origin.
      pos = GlobalMoveMap ? GlobalMoveMap->getDoorWorldPos(-1, -1, before.exitCell) : vector_3d{0.0f, 0.0f, 0.0f};
    }
    GlobalPathStep* step = stepAt(cur);
    const int32_t last = moveOrders.numRouteSteps - 1;
    if (cur < last && !doorOpen(step->exitDoor)) {
      // The door ahead is shut: the route is dropped and asked for again.
      LastMoveCalcErr = -11;
      setMoveWayPath(nullptr, 0);
      moveOrders.rerouteTime = events.scenarioTime;
      setMoveGlobalPath(nullptr, 0);
      PathManager->request(this, selectionIndex, 0x201, 255.0f, initPos);
      // The original reads LastMoveCalcErr back for both (nothing between changes it).
      triggerAlarm(0xf, uint32_t(LastMoveCalcErr));
      return LastMoveCalcErr;
    }
    if (paths[pathNum]) paths[pathNum]->clear();
    if (cur < last) {
      lockForPath();
      // The unit's +0x280: Mover::calcMovePath (0x0068b110), the mech's and vehicle's too.
      n = veh->calcMovePath(paths[pathNum], pos, step->area, step->exitDoor, moveOrders.pathEnd, &goal, step->exitCell,
                            moveParams | notElemental | 0x40);
      unlockAfterPath();
    } else {
      goal = moveOrders.routeGoals[1];
      lockForPath();
      n = veh->calcMovePath(paths[pathNum], 2, pos, goal, step->exitCell, moveParams | notElemental | 0x40);
      unlockAfterPath();
      if (n <= 0) goto STEP_FAIL;
      // Quirk (kept): with no selection index the way point isn't moved to the path's end.
      if (selectionIndex > 0) {
        n -= (selectionIndex / GroupMoveTrailLen[1]) * GroupMoveTrailLen[0];
        if (n <= 0) {
          clearMoveOrders();
          err = -4;
          goto FAIL_ERR;
        }
        if (pathNum == 0) {
          moveOrders.pathEnd = paths[0]->step(n - 1).destination;
          curTacOrder.setWayPoint(0, moveOrders.pathEnd);
        }
      }
    }
    if (n <= 0) goto STEP_FAIL;
    paths[pathNum]->numSteps = n;
    paths[pathNum]->numStepsWhenNotPaused = n;
    paths[pathNum]->globalStep = cur;
    if (pathNum != 0) goto END;
    targetAndGoal(paths[0]);
    goto YIELD;
  }

STEP_FAIL:
  --moveOrders.routeStep;
  err = n == -999 ? -12 : -8;
  goto FAIL_ERR;

ALARM13_A:
  Assert(pathNum == 0 || pathNum == 1, uint32_t(pathNum),
         " Warrior.calcMovePath: pathNum should be 0 or 1 in Line 2117 ");
  goto ALARM13;
ALARM13_B:
  Assert(pathNum == 0 || pathNum == 1, uint32_t(pathNum),
         " Warrior.calcMovePath: pathNum should be 0 or 1 in Line 2157 ");
ALARM13: {
  // No way there from here: an alarm order to move to the goal, for the brain to handle. FIX (A): the order's
  // fields init leaves (way points 1 to 14, their run flags, the pad and pack's words) start as zeros; the original's
  // held the stack's old bytes, copied into the pilot's alarm order (docs/pilots.md, "Alarms").
  TacticalOrder order;
  order.init();
  order.init(2, 2, 0);
  order.setWayPoint(0, goal);
  order.fieldd8 = moveOrders.running != 0;
  order.fieldf4 = 1;
  order.fieldec = 0;
  setAlarmTacOrder(order, 0xff);
  err = -13;
  LastMoveCalcErr = err;
  triggerAlarm(0xf, err);
  order.destroy();
  return LastMoveCalcErr;
}

YIELD:
  if (yield) {
    moveOrders.yieldUntil = float(double(events.scenarioTime) + 1.5);
    paths[0]->numSteps = 0;
  } else if (moveOrders.waitUntil > -1.0f) {
    paths[0]->numSteps = 0;
  } else {
    moveOrders.yieldUntil = -1.0f;
    moveOrders.yielding = 0;
  }
END:
  LastMoveCalcErr = 0;
  return 0;

FAIL_ERR:
  LastMoveCalcErr = err;
  triggerAlarm(0xf, err);
  return LastMoveCalcErr;
}

// MCX.EXE 2.99.7.2601 @ 0x006a4ce0 ?getNextWayPoint@MechWarrior@@QAEHAAVvector_3d@@H@Z (MechWarrior::getNextWayPoint)
// The next queued order's first way point, when it is a move (code 2).
int32_t MechWarrior::getNextWayPoint(vector_3d& wayPoint, int32_t /*unused*/) {
  TacticalOrder order;
  order.init();
  const int32_t none = peekQueuedTacOrder(&order);
  if (none == 0 && order.code == 2) {
    wayPoint = order.getWayPoint(0);
    order.destroy();
    return 1;
  }
  order.destroy();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a55a0 ?vectorOffset@@YA?AVvector_3d@@V1@0J@Z (vectorOffset)
// docs/pilots.md, "vectorOffset". Quirk (kept): the cell tested is the one before the step, so the point returned
// is a step past the first crossable cell. Quirk (kept): the three compares read one x87 flag each, so a NaN length
// is zero (not divided by), a NaN step answers `from`, and a NaN distance (a NaN height) walks on.
vector_3d vectorOffset(vector_3d from, vector_3d to, int32_t reverse) {
  double across;  // 0x6a55c8: x87 st(1) to 0x6a562e
  float dy;       // ebp-0x20
  if (reverse == 0) {
    across = double(to.x) - double(from.x);
    dy = to.y - from.y;
  } else {
    across = double(from.x) - double(to.x);
    dy = from.y - to.y;
  }
  const double len = std::sqrt(double(dy) * dy + across * across);
  if (len < 0.0 || len > 0.0) {  // 0x6a5602: test ah,0x40
    across = across / len;
    dy = float(double(dy) / len);
  }
  const float scale = float(double(Terrain::metersPerVertexDivMAPCELL_DIM) * 0.5);
  const float dx = float(across * double(scale));  // 0x6a5631
  dy = float(double(dy) * double(scale));
  const double step = std::sqrt(double(dx) * dx + double(dy) * dy);
  if (!(step < 0.0 || step > 0.0)) return from;  // (NaN as zero: `test ah, 0x40`)

  const vector_3d diff{from.x - to.x, from.y - to.y, from.z - to.z};
  const float total = float(magnitude(diff));
  const float originX = reverse == 0 ? from.x : to.x;
  const float originY = reverse == 0 ? from.y : to.y;
  float x = originX, y = originY;
  bool inMemory = true;
  auto crossable = [&](float px, float py) {
    int32_t row = 0, col = 0, cellRow = 0, cellCol = 0;
    GameMap->worldToMapPos(vector_3d{px, py, 0.0f}, row, col, cellRow, cellCol);
    // The tile at map[width * row + col], unchecked in the original. FIX (A): off the map's memory, an empty cell, and
    // the walk ends there (below).
    const int64_t i = int64_t(GameMap->width) * row + col;
    inMemory = i >= 0 && i < int64_t(GameMap->width) * GameMap->height;
    const uint32_t bit = uint8_t((cellCol + cellRow * 3) * 2);
    const uint32_t word0 = GameMap->cellAt(row, col).word0;
    return (word0 & (0x4000u << (bit & 31))) >> ((bit + 0xe) & 31);
  };
  uint32_t ok = crossable(x, y);
  float walked = 0.0f;
  while (ok == 0 && !(walked >= total)) {  // (a NaN distance walks on: `test ah, 1`)
    ok = crossable(x, y);
    // FIX (A): past the map's memory the original reads what lies beyond. A NaN, infinite or huge distance (from the
    // heights) walks on and on, to a crash: the port stops there.
    if (!inMemory) break;
    x = dx + x;
    y = dy + y;
    walked = float(std::sqrt(double(x - originX) * (x - originX) + double(y - originY) * (y - originY)));
  }
  vector_3d at{x, y, 0.0f};
  const float z = GameMap->getTerrainElevation(at);
  return vector_3d{x, y, z};
}

// MCX.EXE 2.99.7.2601 @ 0x006a5840 ?calcWithdrawGoal@MechWarrior@@QAE?AVvector_3d@@M@Z (MechWarrior::calcWithdrawGoal)
// A point withdrawRange away from the enemy (along the enemy team's escape vector), walked half a cell at a time,
// stopping at the map's edge or at a tile with no crossable cell.
vector_3d MechWarrior::calcWithdrawGoal(float withdrawRange) {
  Mover* veh = vehicle;
  Team* enemy = (team == innerSphereTeam || team == alliedTeam) ? clanTeam : innerSphereTeam;
  vector_3d e = enemy->calcEscapeVector(veh, withdrawRange);
  Assert(veh != nullptr, 0, " Warrior has NULL Vehicle ");
  // Quirk kept: both compares read one x87 flag, which a NaN also sets: a NaN length (a unit of the other side
  // standing on this one: 0/0 in calcEscapeVector) counts as none, and a NaN range walks on (docs/pilots.md).
  const double length = std::sqrt(double(e.x) * e.x + double(e.z) * e.z + double(e.y) * e.y);
  if (!(length < 0.0 || length > 0.0)) return veh->getPosition();
  const float scale = float(double(Terrain::metersPerVertexDivMAPCELL_DIM) * 0.5);
  e.x = e.x * scale;
  e.y = e.y * scale;
  e.z = e.z * scale;
  vector_3d cur = veh->getPosition();
  auto distanceGone = [&]() {
    const vector_3d start = veh->getPosition();
    const vector_3d d{cur.x - start.x, cur.y - start.y, cur.z - start.z};
    return std::sqrt(double(d.z) * d.z + double(d.y) * d.y + double(d.x) * d.x) * double(metersPerWorldUnit);
  };
  double gone = float(distanceGone());  // 0x6a59c4
  int32_t prevRow = 0, prevCol = 0;
  GameMap->worldToMapTilePos(cur, prevRow, prevCol);
  while (!(gone >= withdrawRange)) {
    int32_t row = 0, col = 0;
    GameMap->worldToMapTilePos(cur, row, col);
    if (row != prevRow || col != prevCol) {
      if (row < 0 || row >= GameMap->height || col < 0 || col >= GameMap->width) break;
      Assert(row < GameMap->height && col < GameMap->width, 0, " Map Tile out of bounds ");
      if ((GameMap->cellAt(row, col).word0 & 0x55554000u) == 0) break;
      prevRow = row;
      prevCol = col;
    }
    cur.x = cur.x + e.x;
    cur.y = e.y + cur.y;
    cur.z = e.z + cur.z;
    gone = distanceGone();  // 0x6a5b0a: unrounded
  }
  return cur;
}

// MCX.EXE 2.99.7.2601 @ 0x006a5b40 ?movingOverBlownBridge@MechWarrior@@QAEHXZ (MechWarrior::movingOverBlownBridge)
// 1 when the unit stands on, or its path or route crosses, a bridge whose area is closed (blown).
int32_t MechWarrior::movingOverBlownBridge() {
  if (getMovePath() == nullptr) return 0;
  auto closed = [](int32_t area) {
    // FIX (A): no area (-1) isn't closed (the original read the record before the table).
    if (area < 0) return false;
    return areaClosed(area);
  };
  const _ObjectPosition* op = vehicle->getObjPosition();
  if (isBridge(GameMap->cellAt(op->row, op->col).word1 & 0x7f) && closed(areaAt(op->row, op->col))) return 1;
  const int32_t bridgeArea = getMovePath()->crossesBridge(-1, 3);
  if (bridgeArea > -1 && closed(bridgeArea)) return 1;
  if (moveOrders.routeKind == 2) {
    for (int32_t i = moveOrders.routeStep; i < moveOrders.numRouteSteps; ++i) {
      // FIX (A): a step outside the route ends the look (the original read past it).
      if (i < 0 || i >= MAX_GLOBAL_PATH_STEPS) break;
      const int32_t area = moveOrders.route[i].area;
      const int32_t type = areaType(area);
      if (type != 1 && type != 2) return 0;
      if (closed(area)) return 1;
    }
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a84f0 ?setMoveSpeedType@MechWarrior@@QAEXJ@Z (MechWarrior::setMoveSpeedType)
void MechWarrior::setMoveSpeedType(int32_t type) { moveOrders.moveSpeedType = type; }

// MCX.EXE 2.99.7.2601 @ 0x006a8500 ?setMoveSpeedVelocity@MechWarrior@@QAEXM@Z (MechWarrior::setMoveSpeedVelocity)
// The unit's sprite speed for that velocity: its state and throttle (the low bytes of what it answers).
void MechWarrior::setMoveSpeedVelocity(float velocity) {
  moveOrders.moveSpeedVelocity = velocity;
  int32_t state = 0;
  int32_t percent = 0;
  std::memcpy(&state, &velocity, sizeof(state));  // the original's slots before the call: the velocity, this
  percent = int32_t(reinterpret_cast<uintptr_t>(this));
  vehicle->calcSpriteSpeed(velocity, 0, state, percent);
  moveOrders.spriteState = int8_t(state);
  moveOrders.spritePercent = int8_t(percent);
}

// --- MechWarrior: its orders -----------------------------------------------------------------------------------

// MCX.EXE 2.99.7.2601 @ 0x006a2250 ?init@_AttackOrders@@QAEXXZ (_AttackOrders::init)
void _AttackOrders::init() {
  issuedAt = events.scenarioTime;
  field04 = 1;
  type = 0;
  target = nullptr;
  targetPoint = vector_3d{0.0f, 0.0f, 0.0f};
  field1c = -1;
  pursue = 0;
  targetTime = 0.0f;
}

// MCX.EXE 2.99.7.2601 @ 0x006a25a0 ?enableTacOrderQueue@MechWarrior@@QAEJXZ (MechWarrior::enableTacOrderQueue)
// The pilot's 16 places in TacOrderQueue; 0 when fewer than 16 are left.
int32_t MechWarrior::enableTacOrderQueue() {
  if (TAC_ORDER_QUEUE_LEN - TacOrderQueuePos < PILOT_QUEUE_LEN) return 0;
  fieldd80[0] = 0;
  queuedOrders = &TacOrderQueue[TacOrderQueuePos];
  TacOrderQueuePos += PILOT_QUEUE_LEN;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006a27f0 ?peekQueuedTacOrder@MechWarrior@@QAEJPAVTacticalOrder@@@Z
// (MechWarrior::peekQueuedTacOrder)
// The first queued order, unpacked into order: 0, or 1 with no queue, 2 with none queued.
int32_t MechWarrior::peekQueuedTacOrder(TacticalOrder* order) {
  if (queuedOrders == nullptr) return 1;
  if (fieldd80[0] == 0) return 2;
  const QueuedTacOrder& q = queuedOrders[0];
  order->field134 = q.packed[1];
  order->field130 = q.packed[0];
  order->unpack();
  order->setWayPoint(0, q.firstWayPoint);
  order->id = q.orderId;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a2a10 ?compareTacOrderId@@YAJJJ@Z (compareTacOrderId)
int32_t compareTacOrderId(int32_t a, int32_t b) {
  if (a > 0xf0) return b < 0x10 ? a - b - 0xff : a - b;
  if (a < 0x10 && b > 0xf0) return a - b + 0xff;
  return a - b;
}

// MCX.EXE 2.99.7.2601 @ 0x006a2a50 ?updateClientOrderQueue@MechWarrior@@QAEXJ@Z (MechWarrior::updateClientOrderQueue)
void MechWarrior::updateClientOrderQueue(int32_t orderId) {
  TacticalOrder order;
  order.init();
  int32_t none = peekQueuedTacOrder(&order);
  if (orderId == 0) {
    if (none == 0 && int32_t(order.id) == fieldd8c) removeQueuedTacOrder(&order);
  } else {
    fieldd8c = orderId;
    while (none == 0 && compareTacOrderId(int32_t(order.id), orderId) < 0) {
      removeQueuedTacOrder(&order);
      none = peekQueuedTacOrder(&order);
    }
  }
  order.destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006a25e0 ?addQueuedTacOrder@MechWarrior@@QAEJVTacticalOrder@@@Z
// (MechWarrior::addQueuedTacOrder)
// The order (its id, first way point and pack's two words) joins the queue: 0, or 1 with no queue, 2 with 16 queued.
// The first one in carries on at once (executeTacOrderQueue) unless the player's order is under way. FIX (A):
// docs/fixes.md (MechWarrior::addQueuedTacOrder).
int32_t MechWarrior::addQueuedTacOrder(TacticalOrder order) {
  if (queuedOrders == nullptr) {  // 0x6a260b
    order.destroy();
    return 1;
  }
  const int8_t count = int8_t(fieldd80[0]);
  if (count == 0x10 || count < 0 || count > 0x10) {  // 0x6a2614. FIX (A): a count past the queue's places
    order.destroy();
    return 2;
  }
  QueuedTacOrder& place = queuedOrders[count];  // 0x6a2642
  const vector_3d first = order.getWayPoint(0);
  place.firstWayPoint = first;
  place.orderId = order.id;
  place.packed[0] = order.field130;  // 0x6a266f
  place.packed[1] = order.field134;  // 0x6a2689
  fieldd80[0] = uint8_t(count + 1);  // 0x6a269c
  const MultiPlayer* const network = static_cast<MultiPlayer*>(events.MPlayer);
  if ((network == nullptr || network->isServer != 0) && count + 1 == 1 && field464 == 0 &&
      (fieldd74 == 0 || curTacOrder.origin != 0))  // 0x6a26a6, 0x6a26b0, 0x6a26b5, 0x6a26bf, 0x6a26c9
    executeTacOrderQueue();  // 0x6a26d5
  order.destroy();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a26f0 ?removeQueuedTacOrder@MechWarrior@@QAEJPAVTacticalOrder@@@Z
// (MechWarrior::removeQueuedTacOrder)
int32_t MechWarrior::removeQueuedTacOrder(TacticalOrder* order) {
  QueuedTacOrder* const q = queuedOrders;
  if (q == nullptr) return 1;
  const int8_t count = int8_t(fieldd80[0]);
  if (count == 0) return 2;
  order->field130 = q[0].packed[0];
  order->field134 = q[0].packed[1];
  const vector_3d point = q[0].firstWayPoint;
  const uint32_t id = q[0].orderId;
  for (int32_t k = 0; k < count; ++k) {  // 0x6a276b
    const auto next = reinterpret_cast<uintptr_t>(&q[k + 1]);
    if (next >= reinterpret_cast<uintptr_t>(TacOrderQueue + TAC_ORDER_QUEUE_LEN)) break;  // FIX (A): past TacOrderQueue
    q[k] = q[k + 1];
  }
  fieldd80[0] = uint8_t(count - 1);
  order->unpack();
  order->id = id;
  order->setWayPoint(0, point);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a28a0 ?executeTacOrderQueue@MechWarrior@@QAEXXZ (MechWarrior::executeTacOrderQueue)
void MechWarrior::executeTacOrderQueue() {
  if (int8_t(fieldd80[0]) <= 0) {
    fieldd7c = 0;
    return;
  }
  fieldd7c = 1;
  TacticalOrder order;  // FIX (A): the fields init and unpack leave are zeros (the original's, its stack's)
  order.init();
  if (removeQueuedTacOrder(&order) == 0) setPlayerTacOrder(order, 1);
  order.destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006a2890 ?clearTacOrderQueue@MechWarrior@@QAEXXZ (MechWarrior::clearTacOrderQueue)
void MechWarrior::clearTacOrderQueue() {
  fieldd80[0] = 0;
  fieldd7c = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a66e0 ?clearCurTacOrder@MechWarrior@@QAEXHH@Z (MechWarrior::clearCurTacOrder)
// The current order dropped. With set, the pilot takes up the order below it (the alarm's falls to the player's,
// the player's to the general one) and carries it out (TacticalOrder::execute). The paths followed are kept, their
// steps dropped. docs/pilots.md, "Tactical orders".
void MechWarrior::clearCurTacOrder(int32_t set, int32_t /*mode*/) {
  if (curTacOrder.isCombatOrder()) --numWarriorsInCombat;
  if (numWarriorsInCombat < 0) crt_assert("numWarriorsInCombat >= 0", "G:\\mcx\\Object\\Warrior.cpp", 0xd09);
  curTacOrder.init();
  if (!set) {
    clearMoveOrders();
    triggerAlarm(0xf, uint32_t(-14));
  }
  clearAttackOrders();
  lastTacOrder.clearedTime = events.scenarioTime;
  if (!set) return;

  TacticalOrder order;
  order.init();
  switch (int8_t(field1e3c[0])) {
    case 2:
      if (!field468) tacOrder[2].init();
      fieldd70 = 0;
      if (tacOrder[1].code != 0) {
        order = tacOrder[1];
        field1e3c[0] = 1;
        break;
      }
      order = tacOrder[0];
      field1e3c[0] = 0;
      break;
    case 1:
      if (!field464) {
        tacOrder[1].init();
        fieldd74 = 0;
      }
      order = tacOrder[0];
      field1e3c[0] = 0;
      break;
    case 0:
      // Quirk (kept): the general order's own case carries out the blank order.
      if (!field460) tacOrder[0].init();
      break;
    default:
      break;
  }
  if (!fieldd74) {
    clearMoveOrders();
    triggerAlarm(0xf, uint32_t(-14));
  }
  Assert(moveOrders.movePath[0] != nullptr && moveOrders.movePath[1] != nullptr, 0, " bad warrior path ", nullptr);
  MovePath* paths[2] = {moveOrders.movePath[0], moveOrders.movePath[1]};
  for (MovePath* path : paths)
    if (path != nullptr) path->numSteps = 0;  // FIX (A): no path, nothing to empty (the original wrote through 0)
  const int32_t mode = moveOrders.moveMode, modeGoal = moveOrders.moveModeGoal;
  moveOrders.init();
  if (PathManager) PathManager->remove(this);  // FIX (A): no path manager, none to leave
  moveOrders.movePath[1] = paths[1];
  moveOrders.moveMode = mode;
  moveOrders.moveModeGoal = modeGoal;
  moveOrders.movePath[0] = paths[0];
  attackOrders.init();
  int32_t message = -1;
  order.execute(this, &message);
  if (field1e3c[0] == 1) radioMessage(message, 1);
  order.destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006a7690 ?mainDecisionTree@MechWarrior@@QAEJXZ (MechWarrior::mainDecisionTree)
int32_t MechWarrior::mainDecisionTree() {
  Assert(1, 0, " bad warrior path ", nullptr);  // 0x6a769f: this + 0x1dac
  const bool host = !inNetworkGame() || isNetworkServer();  // +0x2e8
  if (host && curTacOrder.code == 0 && fieldd7c != 0 && int8_t(fieldd80[0]) > 0 && field464 == 0) executeTacOrderQueue();
  if (curTacOrder.code != 0 && curTacOrder.status(this) == 1) {
    Assert(!inNetworkGame() || isNetworkServer() ? 1 : 0, 0, " MechWarrior.mainDecisionTree: client! ", nullptr);
    if (field1e3c[0] == 1 && fieldd7c != 0) executeTacOrderQueue();
    clearCurTacOrder(1, 0);
  }
  if (onHomeTeam() != 0 && curTacOrder.code == 0 && x87Below(field124, 0.0)) field124 = events.scenarioTime;

  int32_t* const status = reinterpret_cast<int32_t*>(field3dc);
  const float now = events.scenarioTime;
  if (!(field3d0 > now) || !(field3d4 > now) || !(field3d8 > now)) {
    GameObject* const target = getLastTarget();
    if (target != nullptr) {
      field45c = calcWeaponsStatus(target, status, nullptr);
    } else if (curTacOrder.code == 0x11) {
      vector_3d point = attackOrders.targetPoint;  // +0x1de4
      field45c = calcWeaponsStatus(nullptr, status, &point);
    }
  }
  if (!(field3d0 > events.scenarioTime)) {
    if (alignment != -1 || events.Duh == 0) runBrain();
    field3d0 = float(double(BrainUpdateFrequency) + double(field3d0));
  }
  if (GameObject* const target = getLastTarget(); target != nullptr && x87Equal(targetSetTime, events.scenarioTime))
    field45c = calcWeaponsStatus(target, status, nullptr);
  checkAlarms();

  TacticalOrder order;
  order.init();
  switch (int8_t(field1e3c[0])) {
    case 0:
      if (field468 != 0) {
        clearCurTacOrder(0, 0);
        order = tacOrder[2];
        field1e3c[0] = 2;
      } else if (field464 != 0) {
        tacOrder[0].init();
        order = tacOrder[1];
        field1e3c[0] = 1;
      } else if (field460 != 0) {
        order = tacOrder[0];
      }
      break;
    case 1:
      if (field468 != 0) {
        order = tacOrder[2];
        field1e3c[0] = 2;
      } else if (field464 != 0) {
        tacOrder[0].init();
        order = tacOrder[1];
      }
      break;
    case 2:
      if (field464 != 0) {  // 0x6a78d2
        fieldd70 = 0;
        tacOrder[2].init();
        order = tacOrder[1];
      } else if (field468 != 0) {
        order = tacOrder[2];
      }
      break;
    default:
      break;
  }
  if (order.code != 0) {
    MovePath* paths[2] = {moveOrders.movePath[0], moveOrders.movePath[1]};
    for (int32_t i = order.code == 2 || order.code == 3 ? 1 : 0; i < 2; ++i)  // 0x6a7f58
      if (paths[i] != nullptr) paths[i]->numSteps = 0;  // FIX (A): no path (0x6a7f7b, 0x6a7f95 write through 0)
    const int32_t running = moveOrders.running, mode = moveOrders.moveMode, modeGoal = moveOrders.moveModeGoal;
    moveOrders.init();
    moveOrders.running = running;
    if (PathManager != nullptr) PathManager->remove(this);  // FIX (A): no manager (0x6a7fd4, 0x6bd203)
    moveOrders.moveMode = mode;
    moveOrders.moveModeGoal = modeGoal;
    moveOrders.movePath[0] = paths[0];
    moveOrders.movePath[1] = paths[1];
    attackOrders.init();
    int32_t message = -1;
    order.execute(this, &message);
    if (field1e3c[0] == 1) radioMessage(message, 1);
    setCurTacOrder(order);
    field124 = -1.0f;
  }
  field460 = field464 = field468 = 0;
  updateActions();
  order.destroy();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a6c70 ?setCurTacOrder@MechWarrior@@QAEXVTacticalOrder@@@Z (MechWarrior::setCurTacOrder)
void MechWarrior::setCurTacOrder(TacticalOrder order) {
  curTacOrder = order;
  lastTacOrder = order;
  if (curTacOrder.isCombatOrder()) ++numWarriorsInCombat;
  order.destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006a7010 ?setPlayerTacOrder@MechWarrior@@QAEXVTacticalOrder@@H@Z
// (MechWarrior::setPlayerTacOrder)
void MechWarrior::setPlayerTacOrder(TacticalOrder order, int32_t queued) {
  tacOrder[1] = order;
  field464 = 1;
  fieldd74 = queued;
  if (queued == 0) clearTacOrderQueue();
  order.destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006a6ed0 ?setGeneralTacOrder@MechWarrior@@QAEXVTacticalOrder@@@Z
// (MechWarrior::setGeneralTacOrder)
void MechWarrior::setGeneralTacOrder(TacticalOrder order) {
  tacOrder[0] = order;
  field460 = 1;
  order.destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x006a7160 ?setAlarmTacOrder@MechWarrior@@QAEXVTacticalOrder@@J@Z
// (MechWarrior::setAlarmTacOrder)
// Taken only at the alarm order's priority or above.
void MechWarrior::setAlarmTacOrder(TacticalOrder order, int32_t priority) {
  if (priority < fieldd70) {
    order.destroy();
    return;
  }
  tacOrder[2] = order;
  field468 = 1;
  fieldd70 = priority;
  order.destroy();
}

// --- MechWarrior: its alarms ------------------------------------------------------------------------------------
// The alarms are the callers' numbers, 0 to 16 (docs/pilots.md, "Alarms").

// MCX.EXE 2.99.7.2601 @ 0x006a3060 ?updateAttackerStatus@MechWarrior@@QAEXKM@Z (MechWarrior::updateAttackerStatus)
void MechWarrior::updateAttackerStatus(uint32_t attackerPartId, float time) {
  const int32_t count = field2b8;
  int32_t at = 0;
  while (at < count) {
    uint32_t id;
    std::memcpy(&id, field128 + 8 * at, 4);
    if (id == attackerPartId) break;
    at++;
  }
  if (at == count) {
    if (count == 0x32) return;
    std::memcpy(field128 + 8 * count, &attackerPartId, 4);
    field2b8 = count + 1;
  }
  std::memcpy(field128 + 8 * at + 4, &time, 4);
}

// MCX.EXE 2.99.7.2601 @ 0x006a72c0 ?triggerAlarm@MechWarrior@@QAEJJK@Z (MechWarrior::triggerAlarm)
// The cause kept, up to 10 a round: -1 when the record is full.
int32_t MechWarrior::triggerAlarm(int32_t alarm, uint32_t cause) {
  AlarmRecord& record = alarms[alarm];
  if (record.triggerCount >= AlarmRecord::TRIGGER_SLOTS) return -1;  // FIX (A): 0x6a72db tests 10 only
  record.triggers[record.triggerCount] = cause;
  ++record.triggerCount;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a7310 ?handleAlarm@MechWarrior@@QAEJJK@Z (MechWarrior::handleAlarm)
// An awake pilot's own handling of its unit's fate (6 incapacitated, 7 destroyed, 8 withdrawn), then the brain's
// function for the alarm, run with the ABL's globals set (not in a network game's clients). Always 0.
int32_t MechWarrior::handleAlarm(int32_t alarm, uint32_t cause) {
  Assert(vehicle != nullptr, 0, " bad vehicle for pilot ", nullptr);
  if (vehicle == nullptr) return 0;  // FIX (A): no vehicle, nothing to handle (the original called through 0)
  if (!vehicle->getAwake()) return 0;
  switch (alarm) {
    case 6:
      handleOwnVehicleIncapacitation(cause);
      break;
    case 7:
      handleOwnVehicleDestruction(cause);
      break;
    case 8:
      handleOwnVehicleWithdrawn();
      break;
    default:
      break;
  }
  const bool client = inNetworkGame() && !isNetworkServer();
  if (client || alarmFns[alarm] == 0) return 0;
  IsUnitOrder = 0;
  CurGroup = getGroup();
  CurObject = vehicle;
  CurObjectClass = vehicle->objectClass;
  CurWarrior = this;
  CurContact = nullptr;
  CurAlarm = alarm;
  ABLModule::at(brain)->execute(0, AblAddr(alarmFns[alarm]), 0);
  // CurAlarm stays set, as in the original.
  IsUnitOrder = 0;
  CurGroup = nullptr;
  CurObject = nullptr;
  CurObjectClass = 0;
  CurWarrior = nullptr;
  CurContact = nullptr;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a7410 ?getAlarmTriggers@MechWarrior@@QAEJJPAK@Z (MechWarrior::getAlarmTriggers)
// The alarm's causes this round, copied to triggers; how many.
int32_t MechWarrior::getAlarmTriggers(int32_t alarm, uint32_t* triggers) {
  const AlarmRecord& record = alarms[alarm];
  std::memcpy(triggers, record.triggers, size_t(record.triggerCount) * sizeof(uint32_t));
  return int32_t(record.triggerCount);
}

// MCX.EXE 2.99.7.2601 @ 0x006a7440 ?clearAlarm@MechWarrior@@QAEXJ@Z (MechWarrior::clearAlarm)
void MechWarrior::clearAlarm(int32_t alarm) { alarms[alarm].triggerCount = 0; }

// MCX.EXE 2.99.7.2601 @ 0x006aada0 ?handleOwnVehicleIncapacitation@MechWarrior@@QAEJK@Z
// (MechWarrior::handleOwnVehicleIncapacitation)
// Cause 0, 1 or 0x42: the unit's pilot ejects. Its orders are dropped and its paths emptied (kept, as in
// clearCurTacOrder), and its target let go.
int32_t MechWarrior::handleOwnVehicleIncapacitation(uint32_t cause) {
  Assert(vehicle != nullptr, 0, " pilot has no vehicle ", nullptr);
  if ((cause <= 1 || cause == 0x42) && vehicle != nullptr) vehicle->handleEjection();  // FIX (A): no vehicle
  clearCurTacOrder(0, 0);
  field1e3c[0] = 0;
  MovePath* paths[2] = {moveOrders.movePath[0], moveOrders.movePath[1]};
  for (MovePath* path : paths)
    if (path != nullptr) path->numSteps = 0;  // FIX (A): no path, nothing to empty (the original wrote through 0)
  moveOrders.init();
  if (PathManager) PathManager->remove(this);  // FIX (A): no path manager, none to leave
  moveOrders.movePath[1] = paths[1];
  moveOrders.movePath[0] = paths[0];
  attackOrders.init();
  setLastTarget(nullptr, 0, 0);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006aae60 ?handleOwnVehicleDestruction@MechWarrior@@QAEJK@Z
// (MechWarrior::handleOwnVehicleDestruction)
int32_t MechWarrior::handleOwnVehicleDestruction(uint32_t /*cause*/) {
  Assert(vehicle != nullptr, 0, "handleOwnVehicleDestruction:pilot has no vehicle ", nullptr);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006aae90 ?handleOwnVehicleWithdrawn@MechWarrior@@QAEJXZ
// (MechWarrior::handleOwnVehicleWithdrawn)
int32_t MechWarrior::handleOwnVehicleWithdrawn() {
  Assert(vehicle != nullptr, 0, "handleOwnVehicleWithdrawn:pilot has no vehicle ", nullptr);
  field34 = 2;
  return 0;
}

// --- MechWarrior: the alarms each round (part 2d) ---------------------------------------------------------------

namespace {
TacticalOrder newOrder(int32_t origin, int32_t code, int32_t unitOrder);  // (part 2b's, below)
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006a2fd0 ?runBrain@MechWarrior@@QAEJXZ (MechWarrior::runBrain)
int32_t MechWarrior::runBrain() {
  if (brain == 0) return 0;
  IsUnitOrder = 0;
  CurGroup = getGroup();
  CurWarrior = this;
  CurObject = vehicle;
  CurObjectClass = vehicle != nullptr ? vehicle->objectClass : 0;  // FIX (A): no vehicle (0x6a3009 reads through 0)
  CurContact = nullptr;
  ABLModule* const module = ABLModule::at(brain);
  module->execute(0);
  const int32_t answer = module->returnVal;  // +0x28
  IsUnitOrder = 0;
  CurGroup = nullptr;
  CurObject = nullptr;
  CurObjectClass = 0;
  CurWarrior = nullptr;
  CurContact = nullptr;
  return answer;
}

// MCX.EXE 2.99.7.2601 @ 0x006a7640 ?updateActions@MechWarrior@@QAEXXZ (MechWarrior::updateActions)
void MechWarrior::updateActions() {
  if (vehicle != nullptr && vehicle->isCaptured() != 0) {  // +0x144; FIX (A): no vehicle (0x6a7646 reads through 0)
    clearCurTacOrder(1, 0);
    setLastTarget(nullptr, 0, 0);
    return;
  }
  if (!(field3d4 > events.scenarioTime)) combatDecisionTree();  // 0x6a767a: C0 or C3
  movementDecisionTree();
}

// +0x3dc + 4i (combatDecisionTree's and movementDecisionTree's reads). FIX (A): a cell past +0x46c reads 0.
int32_t MechWarrior::statusCell(int32_t i) const {
  if (i < 0 || i >= (0x46c - 0x3dc) / 4) return 0;
  int32_t value;
  std::memcpy(&value, reinterpret_cast<const uint8_t*>(&alignment) + (0x3dc - 0x068) + 4 * i, 4);
  return value;
}

// MCX.EXE 2.99.7.2601 @ 0x006a81d0 ?debugPrint@MechWarrior@@QAEXPADH@Z (MechWarrior::debugPrint)
void MechWarrior::debugPrint(char* s, int32_t debugMode) {
  if (debugger == nullptr) return;
  debugger->print(s);
  if (debugMode != 0) debugger->debugMode();
}

// MCX.EXE 2.99.7.2601 @ 0x006a8200 ?debugOrders@MechWarrior@@QAEXXZ (MechWarrior::debugOrders)
void MechWarrior::debugOrders() {
  char text[256];
  const char* const fixed[0x14] = {"CURRENT ORDERS: None", "CURRENT ORDERS: Wait", nullptr, nullptr, nullptr, nullptr,
                                   "CURRENT ORDERS: Traverse Path", "CURRENT ORDERS: Patrol Path", "CURRENT ORDERS: Escort",
                                   "CURRENT ORDERS: Follow", "CURRENT ORDERS: Guard", "CURRENT ORDERS: Stop",
                                   "CURRENT ORDERS: Power Up", "CURRENT ORDERS: Power Down", "CURRENT ORDERS: Formation",
                                   "CURRENT ORDERS: Eject", nullptr, nullptr, "CURRENT ORDERS: Hold Fire", "CURRENT ORDERS: Withdraw"};
  const int32_t code = curTacOrder.code;  // +0x964, the jump table at 0x006a8494
  const int32_t targetId = curTacOrder.target != nullptr ? curTacOrder.target->partId : 0;  // +0xa68
  if (code == 2 || code == 4) {
    const vector_3d z = curTacOrder.getWayPoint(0);
    const vector_3d y = curTacOrder.getWayPoint(0);
    const vector_3d x = curTacOrder.getWayPoint(0);
    std::snprintf(text, sizeof text, code == 2 ? "CURRENT ORDERS: Move to (%s, %s, %s)" : "CURRENT ORDERS: Jump to (%s, %s, %s)",
                  crtFixed(double(x.x), 2).c_str(), crtFixed(double(y.y), 2).c_str(), crtFixed(double(z.z), 2).c_str());
  } else if (code == 3) {
    std::snprintf(text, sizeof text, "CURRENT ORDERS: Move To Object %d", targetId);
  } else if (code == 5) {
    std::snprintf(text, sizeof text, "CURRENT ORDERS: Jump To Object %d", targetId);
  } else if (code == 0x10) {
    std::snprintf(text, sizeof text, "CURRENT ORDERS: Attack Object %d", targetId);
  } else if (code >= 0 && code < 0x14 && fixed[code] != nullptr) {
    std::snprintf(text, sizeof text, "%s", fixed[code]);
  } else {
    std::snprintf(text, sizeof text, "CURRENT ORDERS: Unknown Tac Order Type");
  }
  debugPrint(text, 0);
  GameObject* const last = getLastTarget();
  std::snprintf(text, sizeof text, "     CURRENT TARGET: Object %d", last != nullptr ? last->partId : 0);
  debugPrint(text, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x006a5000 ?combatDecisionTree@MechWarrior@@QAEJXZ (MechWarrior::combatDecisionTree)
int32_t MechWarrior::combatDecisionTree() {
  field3d4 = float(double(CombatUpdateFrequency) + double(events.scenarioTime));
  Mover* const unit = vehicle;
  Assert(unit != nullptr ? 1 : 0, 0, " Pilot has no vehicle! ", nullptr);
  if (unit == nullptr) return -1;  // FIX (A): no vehicle (0x6a5054 calls through 0)
  int32_t result = -1;
  int32_t outOfAmmo = 0;
  if (field1e58 == 0) {
    for (int32_t i = 0; i < unit->getNumAmmoTypes(); ++i) {  // +0x2e4
      if (unit->getAmmoTypeTotal(i) == 0) {  // +0x2ec
        outOfAmmo = 1;
        break;
      }
    }
  }
  GameObject* target = getLastTarget();
  vector_3d point;
  vector_3d* aimPoint = nullptr;
  int32_t attackType = 1;
  int32_t aim = -1;
  if (curTacOrder.isCombatOrder()) {
    attackType = curTacOrder.fieldf8;  // +0xa44
    aim = curTacOrder.field104;        // +0xa50
    if (curTacOrder.code == 0x11) {
      point = attackOrders.targetPoint;  // +0x1de4
      aimPoint = &point;
    }
  } else if (field1e38 != 0) {
    attackType = 3;
  }
  char line[0x200];
  const char* const who = callsign != nullptr ? callsign : "(null)";  // FIX (A): MSVC's sprintf of no string
  auto say = [&](const char* format) {
    std::snprintf(line, sizeof line, format, who, double(field1e14));
    debugPrint(line, 1);
  };
  if (target != nullptr && curTacOrder.isCombatOrder() == 0 &&
      unit->distanceFrom(target->getPosition()) > attackRadius) {  // +0xd8, +0x6c, +0x2bc
    setLastTarget(nullptr, 0, 0);
    target = nullptr;
  }
  if (target == nullptr) {
    if (curTacOrder.code != 0x11) {
      if (debugFlag & 1) say("%s (%.2f) has no attack target.\n");
      return -1;
    }
  } else {
    if (target->isDestroyed()) {  // +0xbc
      if (debugFlag & 1) say("%s (%.2f) has a destroyed target.\n");
      return -1;
    }
    if (target->isDisabled() && targetKeepDisabled == 0) {  // +0xb8
      if (debugFlag & 1) say("%s (%.2f) has a disabled target.\n");
      return -1;
    }
  }
  if (debugFlag & 1) {
    if (unit->canFireWeapons() == 0) {  // +0x1f4
      say("%s's (%.2f) vehicle cannot fire now.\n");
    } else if (field45c < 1) {
      switch (field45c) {  // 0x6a5590
        case -1:
          say("%s's (%.2f) vehicle cannot fire now.");
          break;
        case -2:
          say("%s (%.2f) has no target.\n");
          break;
        case -3:
          say("%s (%.2f) out of range.\n");
          break;
        case 0: {
          int32_t counts[6] = {};  // 0x6a5351
          for (int32_t i = 0; i < int32_t(unit->numWeapons); ++i) {
            const int32_t cell = statusCell(i);
            if (cell <= -1 && cell >= -6) ++counts[-cell - 1];
          }
          std::snprintf(line, sizeof line,
                        "%s (%.2f) has no shot: %d !ready, %d !ammo, %d !inrange, %d !locked, %d !chance, %d hot\n",
                        who, double(field1e14), counts[0], counts[1], counts[2], counts[3], counts[4], counts[5]);
          debugPrint(line, 1);
          break;
        }
        default:
          say("%s (%.2f)  cannot fire for unknown reason.\n");
          break;
      }
    }
  }
  if (attackType != 3 && outOfAmmo != 0 && field1e58 == 0) {
    radioMessage(0x24, 1);
    field1e58 = 1;
  }
  int32_t allFailed = attackType == 3 ? 1 : 0;
  if (unit->canFireWeapons() != 0 && field45c > 0) {  // +0x1f4
    if (target != nullptr) radioMessage(0x25, 1);
    const float setAt = targetSetTime;  // +0x1e2c
    for (int32_t i = 0; i < int32_t(unit->numWeapons); ++i) {
      const int32_t weapon = unit->numOther + i;
      if (statusCell(i) <= 0) continue;
      if (attackType == 3 && unit->getWeaponShots(weapon) != 9999) continue;  // +0x2a4
      if (unit->fireWeapon(target, setAt, weapon, attackType, aim, aimPoint) == 0) allFailed = 0;  // +0x328
    }
    result = 0;
  }
  if (allFailed != 0) {
    for (int32_t weapon = unit->numOther; weapon < unit->numOther + unit->numWeapons; ++weapon)
      if (unit->getWeaponShots(weapon) == 9999 && unit->isWeaponWorking(weapon) != 0) return result;  // +0x2a4, +0x2d0
    radioMessage(0x1b, 0);
    setLastTarget(nullptr, 0, 0);
    clearCurTacOrder(1, 0);
  }
  return result;
}

// Inline in movementDecisionTree at 0x6a6101 and 0x6a64ce.
bool MechWarrior::outsideFireBand(Mover* unit, const vector_3d& goal) {
  const float distance = unit->distanceFrom(goal);                                 // +0xd8
  const double off = double(distance) - double(unit->getFireRange(curTacOrder.attackRange));  // +0x2c0
  double slack = double(metersPerWorldUnit) * double(Terrain::metersPerVertex);
  slack = slack + slack;
  return off > slack || x87Below(off, -slack);
}

// Inline in movementDecisionTree at 0x6a6154 and 0x6a6531.
int32_t MechWarrior::weaponsMoveFlags(Mover* unit, int32_t vehicleFlags) {
  if (field45c == -3) return 8;
  if (field45c < 0) return -1;
  int32_t notReady = 0, notLocked = 0, hot = 0;
  for (int32_t i = 0; i < int32_t(unit->numWeapons); ++i) {
    const int32_t cell = statusCell(i);
    if (cell == -1) ++notReady;
    if (cell == -4) ++notLocked;
    if (cell == -6) ++hot;
  }
  bool hold = false;
  switch (unit->objectClass) {
    case 2:
      if (field45c != 0) return -1;
      if (notReady > 0 || notLocked > 0 || hot > 0) hold = true;
      else return 8;
      break;
    case 3:
      if (field45c != 0 || notReady != 0) return -1;
      if (notLocked > 0 || hot > 0) hold = true;
      else return vehicleFlags;
      break;
    case 4:
      if (field45c != 0 || notReady != 0) return -1;
      if (notLocked > 0 || hot > 0) hold = true;
      else return 8;
      break;
    default:
      return -1;
  }
  if (hold) {
    const MovePath* const path = getMovePath();
    // FIX (A): no path, no steps (0x6a61ed, 0x6a65e1 read through 0)
    if ((path == nullptr || path->numSteps == 0) && moveOrders.field1dc0 == 0) moveOrders.moveModeGoal = 5;
  }
  return -1;
}

// Inline in movementDecisionTree at 0x6a60b4 and 0x6a646f.
int32_t MechWarrior::rangeRethought(Mover* unit, GameObject* target) {
  const int32_t c = target->objectClass;
  if (c != 2 && c != 3 && c != 4 && c != 8) return 0;
  float rangeTime;
  std::memcpy(&rangeTime, &unit->field1b8, 4);
  if (!x87Below(rangeTime, static_cast<Mover*>(target)->effectivenessTime)) return 0;  // +0x1b8, +0x1b4
  return unit->calcOptimalRange(nullptr) != 0 ? 1 : 0;  // +0x2b8
}

// MCX.EXE 2.99.7.2601 @ 0x006a5c70 ?movementDecisionTree@MechWarrior@@QAEHXZ (MechWarrior::movementDecisionTree)
int32_t MechWarrior::movementDecisionTree() {
  _MoveOrders& m = moveOrders;
  const double now = events.scenarioTime;
  if (m.rerouteTime > -1.0 && now - double(MoveTimeOut) > double(m.rerouteTime)) {
    clearMoveOrders();
    if ((curTacOrder.isMoveOrder() || curTacOrder.isWayPathOrder()) &&
        double(events.scenarioTime) - double(MoveTimeOut) > double(curTacOrder.time)) {  // +0x950
      radioMessage(0x1a, 1);
      clearCurTacOrder(1, 0);
    }
    triggerAlarm(0xf, uint32_t(-10));
  }
  Mover* const unit = vehicle;
  if (unit == nullptr) return 1;  // FIX (A): no vehicle (0x6a5d08 reads through 0)
  if (unit->objectClass == 4 && static_cast<Elemental*>(unit)->typeCanJump == 0 && getMovePath() != nullptr &&
      getMovePath()->numSteps > 0 && getMovePath()->crossesClosedGate(-1, 2) > 0) {  // +0x8cc
    setMoveWayPath(nullptr, 0);
    for (MovePath* path : m.movePath)
      if (path != nullptr) path->clear();
    m.moveMode = 1;
    m.moveModeGoal = 1;
    m.yieldUntil = -1.0f;
    m.waitUntil = -1.0f;
    m.rerouteTime = -1.0f;
    m.yielding = 0;
    m.field1dc0 = 0;
    setMoveGlobalPath(nullptr, 0);
    if (PathManager != nullptr) PathManager->remove(this);  // FIX (A): no manager (0x6a5dc4)
  }
  if (m.yieldUntil > -1.0 && x87Below(m.yieldUntil, events.scenarioTime)) {
    m.yieldUntil = float(double(MoveYieldTime) + double(events.scenarioTime));
    const _ObjectPosition* const at = vehicle->getObjPosition();  // +0x16c
    // 0x6a5e31 (calcArea inline at 0x6a5e3b)
    bool reroute = isBridge(GameMap->cellAt(at->row, at->col).word1 & 0x7f) &&
                   areaClosed(areaAt(at->row, at->col));
    if (!reroute) reroute = RandomNumber(100) < 75;
    MovePath* const path = getMovePath();
    if (path != nullptr && getMovePath()->crossesBridge(-1, 3) > -1) {
      if (reroute || movingOverBlownBridge()) requestMovePath(curTacOrder.field124, 0x201, 3);
    } else if (reroute) {
      requestMovePath(curTacOrder.field124, 0x201, 3);
    }
  }
  // FIX (A): no next path (0x6a5f0b reads through 0)
  if (m.routeKind == 2 && m.routeStep < m.numRouteSteps - 1 && m.movePath[1] != nullptr &&
      m.movePath[1]->numStepsWhenNotPaused == 0 && queuedRequest == nullptr)
    requestMovePath(curTacOrder.field124, 1, 4);

  if (field3d8 > events.scenarioTime) return 1;
  field3d8 = float(double(MovementUpdateFrequency) + double(events.scenarioTime));
  const int32_t code = curTacOrder.code;
  if (code == 0 || code == 0xb) {
    if (getLastTarget() != nullptr) m.moveModeGoal = 5;
    return 1;
  }
  GameObject* const follow = m.goalTarget;  // +0xda8
  if (m.goalKind == -1) {
    if (code == 0x13) {
      vector_3d goal = calcWithdrawGoal(1000.0f);
      setMoveGoal(0, &goal, nullptr);
      requestMovePath(curTacOrder.field124, 0x101, 5);
      return 1;
    }
    if (curTacOrder.isCombatOrder() == 0) {
      if (getLastTarget() != nullptr) m.moveModeGoal = 5;
      return 1;
    }
    GameObject* const target = getLastTarget();
    vector_3d goal;
    if (target != nullptr) {
      goal = target->getPosition();
    } else {
      if (curTacOrder.code != 0x11) return 1;  // 0x6a6025
      goal = attackOrders.targetPoint;        // +0x1de4
    }
    if (curTacOrder.attackKind == 2 && target != nullptr) {  // FIX (A): a ram at a point (0x6a6060 reads through 0)
      vector_3d at = target->getPosition();
      setMoveGoal(target->partId, &at, target);
      requestMovePath(curTacOrder.field124, 0x101, 6);
      return 1;
    }
    if (attackOrders.pursue == 0) {  // +0x1df4
      m.moveModeGoal = 5;
      return 1;
    }
    int32_t rethought = 0, flags = 0;
    if (target != nullptr && rangeRethought(unit, target) != 0) rethought = 1, flags = 8;
    if (outsideFireBand(unit, goal)) {
      flags = 8;
    } else {
      const int32_t move = weaponsMoveFlags(unit, 8);
      if (move >= 0) flags = move;
      else if (rethought == 0) return 1;
    }
    m.moveModeGoal = 1;
    if (target != nullptr) {
      setMoveGoal(target->partId, &goal, target);
      requestMovePath(curTacOrder.field124, uint32_t(flags) | 0x101, 7);
    } else {
      setMoveGoal(0, &goal, nullptr);
      requestMovePath(curTacOrder.field124, 0x101, 8);
    }
    return 1;
  }
  if (m.goalKind == 0) {
    if (m.yieldUntil > -1.0) return 1;
    if (isJumping(nullptr) != 0) return 1;
    if (m.field1dc0 != 0) return 1;
    if (m.waitUntil > -1.0) return 1;
    const MovePath* const path = getMovePath();
    if (path != nullptr && path->numSteps != 0) return 1;  // FIX (A): no path, no steps (0x6a6341 reads through 0)
    if (queuedRequest != nullptr) return 1;
    requestMovePath(curTacOrder.field124, 0x101, 9);
    return 1;
  }
  if (follow == nullptr) return 1;
  const vector_3d pos = follow->getPosition();
  const double dx = double(pos.x) - double(m.goalTargetPos.x);
  const double dy = double(pos.y) - double(m.goalTargetPos.y);
  const float dz = float(double(pos.z) - double(m.goalTargetPos.z));
  const double moved = std::sqrt(dx * dx + dy * dy + double(dz) * double(dz));
  if (moved > 50.0) {
    vector_3d at = follow->getPosition();
    setMoveGoal(follow->partId, &at, follow);
    requestMovePath(curTacOrder.field124, 0x101, 10);
    return 1;
  }
  GameObject* const target = getLastTarget();
  unit->relViewFacingTo(pos);  // +0xec
  if (target == nullptr || target != follow) return 1;
  if (attackOrders.pursue == 0) return 1;
  int32_t rethought = 0, flags = 0;
  if (isMoverClass(target)) {
    if (rangeRethought(unit, target) != 0) rethought = 1, flags = 8;
  } else {
    const MovePath* const path = getMovePath();
    if (path != nullptr && path->numSteps > 0) return 1;  // FIX (A): no path, no steps (0x6a64c3 reads through 0)
  }
  if (outsideFireBand(unit, target->getPosition())) {
    flags = 8;
  } else {
    const int32_t move = weaponsMoveFlags(unit, 0x400);
    if (move >= 0) flags = move;
    else if (rethought == 0) return 1;
  }
  m.moveModeGoal = 1;
  vector_3d at = target->getPosition();
  setMoveGoal(target->partId, &at, target);
  requestMovePath(curTacOrder.field124, uint32_t(flags) | 0x101, 0xb);
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006a2560 ?getAggressiveness@MechWarrior@@QAEJH@Z (MechWarrior::getAggressiveness)
int32_t MechWarrior::getAggressiveness(int32_t inCombat) {
  if (inCombat != 0 && curTacOrder.isCombatOrder()) return aggressiveness + (100 - aggressiveness) / 2;
  return aggressiveness;
}

// MCX.EXE 2.99.7.2601 @ 0x006a4d60 ?calcWeaponsStatus@MechWarrior@@QAEJPAVGameObject@@PAJPAVvector_3d@@@Z
// (MechWarrior::calcWeaponsStatus)
int32_t MechWarrior::calcWeaponsStatus(GameObject* target, int32_t* status, vector_3d* point) {
  Mover* const unit = vehicle;
  if (unit == nullptr) return -1;  // FIX (A): no unit (0x6a4d73 reads through 0)
  if (unit->canFireWeapons() == 0) return -1;  // +0x1f4
  vector_3d at;
  if (target != nullptr) {
    at = target->getPosition();  // +0x6c
  } else {
    if (point == nullptr) return -2;
    at = *point;
  }
  const float distance = unit->distanceFrom(at);  // +0xd8
  if (x87Below(unit->getMaxFireRange(), distance)) return -3;  // +0x2c4
  const int32_t lean = (getAggressiveness(1) - 50) / 5;
  // 0x6a4e23: one cell a weapon; the pilot's own cells reach +0x46c (field3dc, then field45c to field468)
  uint8_t* cell = reinterpret_cast<uint8_t*>(status);
  uint8_t* const plainEnd = reinterpret_cast<uint8_t*>(&alignment) + (0x46c - 0x068);
  const bool own = cell >= reinterpret_cast<uint8_t*>(field3dc) && cell < plainEnd;
  auto put = [&](int32_t value) {
    if (!own || cell + 4 <= plainEnd) std::memcpy(cell, &value, 4);  // FIX (A): past +0x46c (the pilot's orders)
  };
  int32_t ready = 0;
  for (int32_t i = 0; i < int32_t(unit->numWeapons); ++i, cell += 4) {
    const int32_t weapon = unit->numOther + i;
    if (unit->isWeaponReady(weapon) == 0) {  // +0x2cc
      put(-1);
      continue;
    }
    if (unit->getWeaponShots(weapon) < 1) {  // +0x2a4
      put(-2);
      continue;
    }
    if (unit->weaponInRange(weapon, distance) == 0) {  // +0x294
      put(-3);
      continue;
    }
    const float facing = unit->weaponLocked(weapon, at);  // +0x290
    const float arc = unit->getFireArc();                 // +0x348
    if (facing < -arc || facing > arc) {
      put(-4);
      continue;
    }
    const int32_t aim = curTacOrder.isCombatOrder() ? curTacOrder.field104 : -1;  // +0xa50
    // 0x6a4efe: the clock as the range
    const float chance = unit->calcAttackChance(target, aim, events.scenarioTime, weapon, 0.0f, nullptr, point);
    const double ammo = unit->getWeaponAmmoLevel(weapon);  // +0x2a8
    const int32_t hit = crt_ftol(chance);
    int32_t odds = hit + lean;
    if (double(AmmoConservationModifiers[1][0]) * 0.01 > ammo)
      odds += AmmoConservationModifiers[1][1];
    else if (double(AmmoConservationModifiers[0][0]) * 0.01 > ammo)
      odds += AmmoConservationModifiers[0][1];
    if (odds > 0) {
      ++ready;
      put(hit);  // 0x6a4fae
    } else {
      put(-5);
    }
  }
  return ready;
}

// MCX.EXE 2.99.7.2601 @ 0x006a7460 ?checkAlarms@MechWarrior@@QAEJXZ (MechWarrior::checkAlarms)
// Each alarm raised since the last round (its trigger count above 0), in order: the pilot's own handler (alarm 11,
// the collision alert, has none), then the brain's function for it (not on a network game's client), then its
// count cleared. The ABL's globals are the pilot's while it runs, when it has a brain. Always 0.
int32_t MechWarrior::checkAlarms() {
  if (brain != 0) {
    IsUnitOrder = 0;
    CurGroup = getGroup();
    CurObject = vehicle;
    CurWarrior = this;
    CurContact = nullptr;
    CurObjectClass = vehicle != nullptr ? vehicle->objectClass : 0;  // FIX (A): the original read through 0
  }
  for (int32_t alarm = 0; alarm < NUM_ALARMS; ++alarm) {
    AlarmRecord& record = alarms[alarm];
    if (record.triggerCount == 0) continue;
    switch (alarm) {
      case 0: handleTargetOfWeaponFire(); break;
      case 1: handleHitByWeaponFire(); break;
      case 2: handleDamageTakenRate(); break;
      case 3: handleUnitMateDeath(); break;
      case 4: handleFriendlyVehicleCrippled(); break;
      case 5: handleFriendlyVehicleDestruction(); break;
      case 6: handleOwnVehicleIncapacitation(0); break;  // (cause 0: always the ejection's)
      case 7: handleOwnVehicleDestruction(0); break;
      case 8: handleOwnVehicleWithdrawn(); break;
      case 9: handleMoraleBreak(); break;
      case 10: handleCollision(); break;
      case 12: handleKilledTarget(); break;
      case 13: handleUnitMateFiredWeapon(); break;
      case 14: handlePlayerOrder(); break;
      case 15: handleNoMovePath(); break;
      case 16: handleGateClosing(); break;
      default: break;
    }
    const bool client = inNetworkGame() && !isNetworkServer();
    if (!client && brain != 0 && alarmFns[alarm] != 0) {
      CurAlarm = alarm;
      ABLModule::at(brain)->execute(0, AblAddr(alarmFns[alarm]), 0);
    }
    record.triggerCount = 0;
  }
  if (brain != 0) {
    IsUnitOrder = 0;
    CurGroup = nullptr;
    CurObject = nullptr;
    CurObjectClass = 0;
    CurWarrior = nullptr;
    CurContact = nullptr;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006aace0 ?handleTargetOfWeaponFire@MechWarrior@@QAEJXZ
// (MechWarrior::handleTargetOfWeaponFire)
int32_t MechWarrior::handleTargetOfWeaponFire() {
  if (vehicle != nullptr) interfaceObjectAttacked(vehicle->partId);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006aad00 ?handleHitByWeaponFire@MechWarrior@@QAEJXZ (MechWarrior::handleHitByWeaponFire)
// Radio message 0x17 (sent on), when the hit's first cause is set.
int32_t MechWarrior::handleHitByWeaponFire() {
  if (alarms[1].triggers[0] != 0) radioMessage(0x17, 1);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006aad20 ?handleCollision@MechWarrior@@QAEJXZ (MechWarrior::handleCollision)
// What it hit looked up, and nothing done with it.
int32_t MechWarrior::handleCollision() {
  if (objectList != nullptr) objectList->findObjectFromPart(int32_t(alarms[10].triggers[0]));  // FIX (A): no list
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006aad40 ?handleDamageTakenRate@MechWarrior@@QAEJXZ (MechWarrior::handleDamageTakenRate)
int32_t MechWarrior::handleDamageTakenRate() { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x006aad50 ?handleUnitMateDeath@MechWarrior@@QAEJXZ (MechWarrior::handleUnitMateDeath)
// 0 when the mate is its own unit or a mover of that part id is found, else -1 (nothing done either way).
int32_t MechWarrior::handleUnitMateDeath() {
  const uint32_t mate = alarms[3].triggers[0];
  // FIX (A): no unit, none to match; the original read its part id through 0.
  if (vehicle != nullptr && uint32_t(vehicle->partId) == mate) return 0;
  return getMoverFromPartId(int32_t(mate)) != nullptr ? 0 : -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006aad80 ?handleFriendlyVehicleCrippled@MechWarrior@@QAEJXZ
// (MechWarrior::handleFriendlyVehicleCrippled)
int32_t MechWarrior::handleFriendlyVehicleCrippled() { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x006aad90 ?handleFriendlyVehicleDestruction@MechWarrior@@QAEJXZ
// (MechWarrior::handleFriendlyVehicleDestruction)
int32_t MechWarrior::handleFriendlyVehicleDestruction() { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x006aaec0 ?handleMoraleBreak@MechWarrior@@QAEJXZ (MechWarrior::handleMoraleBreak)
// The alarm order 0x13 (origin 2), priority 10.
int32_t MechWarrior::handleMoraleBreak() {
  TacticalOrder order = newOrder(2, 0x13, 0);
  setAlarmTacOrder(order, 10);
  order.destroy();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006aaf20 ?handleCollisionAlert@MechWarrior@@QAEJXZ (MechWarrior::handleCollisionAlert)
// Never called (checkAlarms has no case for alarm 11); preserved.
int32_t MechWarrior::handleCollisionAlert() { return 0; }

int32_t MechWarrior::killCount(int32_t killClass) const {
  int32_t n;
  std::memcpy(&n, field6c + 0x44 + 8 * killClass, 4);
  return n;
}
void MechWarrior::setKillCount(int32_t killClass, int32_t count) {
  std::memcpy(field6c + 0x44 + 8 * killClass, &count, 4);
}

// MCX.EXE 2.99.7.2601 @ 0x006aaf30 ?handleKilledTarget@MechWarrior@@QAEJXZ (MechWarrior::handleKilledTarget)
// The target it killed (the alarm's first cause), when still in the world: counted by its kind (a mech by its mech
// class 0 to 4, a vehicle 5 (class 3, and 0x1e), an elemental 6), radioed (0x13 a mech, 0x12 a vehicle, else 0x11)
// and its KillSkill (10 for anything else) added to the gunnery skill points, a tenth of it when the target's side
// is within 1 of the pilot's (its own). A network game's server counts the kill of a kind. docs/pilots.md.
int32_t MechWarrior::handleKilledTarget() {
  // FIX (A): no list, no target; the original read through 0.
  auto* target = objectList ? static_cast<GameObject*>(objectList->findObjectFromPart(int32_t(alarms[12].triggers[0])))
                            : nullptr;
  if (target == nullptr) return 0;
  int32_t killClass = -1, message = 0x11;
  float skill = 10.0f;
  switch (target->objectClass) {
    case 2:
      killClass = int32_t(target->getMechClass());
      setKillCount(killClass, killCount(killClass) + 1);
      skill = KillSkill[killClass];
      message = 0x13;
      break;
    case 3:
    case 0x1e:  // (the jump table's last entry: a class 0x1e counts as a vehicle)
      skill = KillSkill[4];
      killClass = 5;
      setKillCount(5, killCount(5) + 1);
      message = 0x12;
      break;
    case 4:
      setKillCount(6, killCount(6) + 1);
      skill = KillSkill[5];
      killClass = 6;
      break;
    default:
      break;
  }
  radioMessage(message, 0);
  double points = skill;
  // |target's side - its own| as the original's cdq/xor/sub (wrapping, so 0x80000000 stays below 2).
  const uint32_t d = uint32_t(target->getAlignment()) - uint32_t(int32_t(alignment)), sign = uint32_t(int32_t(d) >> 31);
  if (int32_t((d ^ sign) - sign) < 2) points *= double(0.1f);
  skillPoints[3] = float(points + double(skillPoints[3]));
  const bool server = inNetworkGame() && isNetworkServer();
  if (server && killClass != -1 && warriorHooks.addPilotKillStat != nullptr)
    warriorHooks.addPilotKillStat(vehicle, killClass);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ab080 ?handleUnitMateFiredWeapon@MechWarrior@@QAEJXZ
// (MechWarrior::handleUnitMateFiredWeapon)
int32_t MechWarrior::handleUnitMateFiredWeapon() { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x006ab090 ?handlePlayerOrder@MechWarrior@@QAEJXZ (MechWarrior::handlePlayerOrder)
// A shut-down unit (status 5) powers up for the player's order, unless its order is already that (0xd).
int32_t MechWarrior::handlePlayerOrder() {
  if (getVehicleStatus() == 5 && curTacOrder.code != 0xd) orderPowerUp(0, 2);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ab0c0 ?handleNoMovePath@MechWarrior@@QAEJXZ (MechWarrior::handleNoMovePath)
// With no path for its order 0x17, the order dropped and radio message 0x1a.
int32_t MechWarrior::handleNoMovePath() {
  if (curTacOrder.code == 0x17) {
    clearCurTacOrder(1, 0);
    radioMessage(0x1a, 0);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ab0f0 ?handleGateClosing@MechWarrior@@QAEJXZ (MechWarrior::handleGateClosing)
int32_t MechWarrior::handleGateClosing() { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x006ab100 ?missionLog@MechWarrior@@QAEJPAVFile@@J@Z (MechWarrior::missionLog)
// Never called; preserved. The pilot's name line, indented, then forever: the next line's indent written and the
// line made but never written ("%s: %04d/04%d", a typo, with the first skill's name). It never returns
// (docs/discoveries.md).
int32_t MechWarrior::missionLog(File* file, int32_t indent) {
  char line[80];
  for (int32_t i = indent * 2; i > 0; --i) file->writeString(" ");
  // FIX (A): snprintf, cut to the buffer (a name past it overran the original's stack); no name, "(null)" as the
  // original's runtime printed it.
  std::snprintf(line, sizeof line, "MechWarrior: %s\n", name ? name : "(null)");
  file->writeString(line);
  const int32_t pad = indent * 2 + 2;
  int32_t a, b;
  std::memcpy(&a, field6c + 0x24, 4);  // +0x90
  std::memcpy(&b, field6c + 0x04, 4);  // +0x70
  for (;;) {
    for (int32_t i = pad; i > 0; --i) file->writeString(" ");
    std::snprintf(line, sizeof line, "%s: %04d/04%d\n", SkillsTable[0], a, b);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006ab200 ?loadBrainParameters@MechWarrior@@QAEJPAVFitIniFile@@J@Z
// (MechWarrior::loadBrainParameters)
// Block "Warrior<index>": NumCells memory cells (each its own block "Warrior<index>Cell<i>": the Cell, its MemType 0
// a long, 1 a float, else 0x29a, and its Value into the brain's cells at +0x2c0), then NumStaticVars statics
// ("...Static<i>": its type 0 an integer, 1 a real, 2 an integer array, 3 a real array (NumValues, Values), else
// 0x29b; Name and Value set in the brain). A FIT error is the answer, with what came before it kept. docs/pilots.md.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"
static_assert(offsetof(MechWarrior, field468) - offsetof(MechWarrior, alignment) == 0x468 - 0x068,
              "the pilot's plain data from +0x068 to +0x46c is the original's, byte for byte");
#pragma clang diagnostic pop
int32_t MechWarrior::loadBrainParameters(FitIniFile* file, int32_t index) {
  constexpr int32_t ARRAY_MAX = 1024;  // the original's stack arrays
  if (brain == 0) Fatal(0, " Warrior.loadBrainParameters: NULL brain ", nullptr);
  char block[32], sub[64], varName[256];
  std::snprintf(block, sizeof block, "Warrior%d", index);
  int32_t result = file->seekBlock(block);
  if (result != 0) return result;
  int32_t numCells = 0;
  if ((result = file->readIdLong("NumCells", numCells)) != 0) return result;
  int32_t numStatics = 0;
  if ((result = file->readIdLong("NumStaticVars", numStatics)) != 0) return result;
  for (int32_t i = 0; i < numCells; ++i) {
    std::snprintf(sub, sizeof sub, "%sCell%d", block, i);
    if ((result = file->seekBlock(sub)) != 0) return result;
    int32_t cell = 0, memType = 0;
    if ((result = file->readIdLong("Cell", cell)) != 0) return result;
    if ((result = file->readIdLong("MemType", memType)) != 0) return result;
    uint32_t bits;
    if (memType == 0) {
      int32_t value = 0;
      if ((result = file->readIdLong("Value", value)) != 0) return result;
      bits = uint32_t(value);
    } else if (memType == 1) {
      float value = 0.0f;
      if ((result = file->readIdFloat("Value", value)) != 0) return result;
      std::memcpy(&bits, &value, 4);
    } else {
      return 0x29a;
    }
    // The cell's word at +0x2c0 + Cell * 4, any Cell: past the 50 cells it lands on the pilot's other fields (its
    // brain, the alarms' functions...), kept while it stays in the pilot's run of plain data, +0x068 to +0x46c (the
    // port's bytes from alignment, the original's layout). The address wraps in 32 bits as the original's
    // [reg + 4*Cell + 0x2c0] does: Cell 0x40000000 is cell 0. FIX (A): a Cell outside that run is not stored; the
    // original wrote there all the same (the pilot's pointers, the next block). docs/fixes.md.
    const uint32_t at = 0x2c0u + uint32_t(cell) * 4u;
    if (at - 0x68u <= 0x400u)
      std::memcpy(reinterpret_cast<uint8_t*>(&alignment) + (at - 0x68u), &bits, 4);
  }
  for (int32_t i = 0; i < numStatics; ++i) {
    // (the brain read again for each static, as the original reads +0x388: a cell may have changed it)
    ABLModule* module = brain != 0 ? ABLModule::at(brain) : nullptr;
    std::snprintf(sub, sizeof sub, "%sStatic%d", block, i);
    if ((result = file->seekBlock(sub)) != 0) return result;
    int32_t type = 0;
    if ((result = file->readIdLong("type", type)) != 0) return result;
    if ((result = file->readIdString("Name", varName, 0xff)) != 0) return result;
    // FIX (A): with no brain (the Fatal returned) the statics are read but set nowhere; the original called through
    // 0. An array's NumValues is the reader's count unsigned, as the original's (a negative one reads any line),
    // cut to the original's 1024-value stack array; the setter gets it cut to 1024 and is not called below 0 (the
    // original's copy ran on with it as a huge count, after the name's checks). Values past the line's own count
    // are 0 here; the original's are its stack's old bytes. docs/fixes.md.
    switch (type) {
      case 0: {
        int32_t value = 0;
        if ((result = file->readIdLong("Value", value)) != 0) return result;
        if (module) module->setStaticInteger(varName, value);
        break;
      }
      case 1: {
        float value = 0.0f;
        if ((result = file->readIdFloat("Value", value)) != 0) return result;
        if (module) module->setStaticReal(varName, value);
        break;
      }
      case 2: {
        int32_t n = 0;
        if ((result = file->readIdLong("NumValues", n)) != 0) return result;
        int32_t values[ARRAY_MAX] = {};
        const uint32_t count = std::min(uint32_t(n), uint32_t(ARRAY_MAX));
        if ((result = file->readIdLongArray("Values", values, count)) != 0) return result;
        if (module && n >= 0) module->setStaticIntegerArray(varName, std::min(n, ARRAY_MAX), values);
        break;
      }
      case 3: {
        int32_t n = 0;
        if ((result = file->readIdLong("NumValues", n)) != 0) return result;
        float values[ARRAY_MAX] = {};
        const uint32_t count = std::min(uint32_t(n), uint32_t(ARRAY_MAX));
        if ((result = file->readIdFloatArray("Values", values, count)) != 0) return result;
        if (module && n >= 0) module->setStaticRealArray(varName, std::min(n, ARRAY_MAX), values);
        break;
      }
      default:
        return 0x29b;
    }
  }
  return 0;
}

// --- MechWarrior: its target ------------------------------------------------------------------------------------

// MCX.EXE 2.99.7.2601 @ 0x006a3180 ?getLastTarget@MechWarrior@@QAEPAVGameObject@@XZ (MechWarrior::getLastTarget)
// The target, let go once it is destroyed, disabled (unless kept so) or on the pilot's side (unless it was then);
// letting go of it ends a combat order.
GameObject* MechWarrior::getLastTarget() {
  GameObject* t = targetObject;
  if (t == nullptr) return nullptr;
  if (t->isDestroyed() || (t->isDisabled() && !targetKeepDisabled) ||
      (t->getAlignment() == int32_t(alignment) && !targetOwnSide)) {
    setLastTarget(nullptr, 0, 0);
    targetSetTime = -1.0f;
    targetKeepDisabled = 0;
    targetOwnSide = 0;
    if (curTacOrder.isCombatOrder()) clearCurTacOrder(1, 0);
    return nullptr;
  }
  if (field1e38) curTacOrder.fieldf8 = 3;
  return t;
}

// MCX.EXE 2.99.7.2601 @ 0x006a3240 ?setLastTarget@MechWarrior@@QAEXPAVGameObject@@HH@Z (MechWarrior::setLastTarget)
// A unit under the player's command counts as one of its target's attackers.
void MechWarrior::setLastTarget(GameObject* target, int32_t keepDisabled, int32_t flag1e38) {
  if (vehicle != nullptr && vehicle->localMoverId >= 0) {
    if (targetObject != nullptr && targetObject->getObjectType() != nullptr) targetObject->decrementAttackers();
    if (target != nullptr) target->incrementAttackers();
  }
  targetObject = target;
  targetOwnSide = target != nullptr ? target->getAlignment() == int32_t(alignment) : 0;
  targetSetTime = events.scenarioTime;
  targetKeepDisabled = keepDisabled;
  field1e38 = flag1e38;
}

// MCX.EXE 2.99.7.2601 @ 0x006a32e0 ?setCurrentTarget@MechWarrior@@QAEXPAVGameObject@@@Z (MechWarrior::setCurrentTarget)
void MechWarrior::setCurrentTarget(GameObject* target) { setLastTarget(target, 0, 0); }

// MCX.EXE 2.99.7.2601 @ 0x006a3300 ?getAttackTargetPosition@MechWarrior@@QAEPAVGameObject@@AAVvector_3d@@@Z (MechWarrior::getAttackTargetPosition)
GameObject* MechWarrior::getAttackTargetPosition(vector_3d& position) {
  GameObject* const target = attackOrders.target;
  if (target == nullptr) {
    clearAttackOrders();
    return nullptr;
  }
  position = target->getPosition();
  return target;
}

// MCX.EXE 2.99.7.2601 @ 0x006a2b90 ?checkSkill@MechWarrior@@QAEJJM@Z (MechWarrior::checkSkill)
// FIX (A): docs/fixes.md (MechWarrior::checkSkill): a skill outside 0 to 3 reads past the pilot's tables: nothing is counted, 0.
int32_t MechWarrior::checkSkill(int32_t skill, float modifier) {
  if (skill < 0 || skill > 3) return 0;
  int32_t count;
  std::memcpy(&count, field6c + 4 + 8 * skill, 4);  // +0x70
  ++count;
  std::memcpy(field6c + 4 + 8 * skill, &count, 4);
  skillPoints[skill] = float(double(SkillTry[skill]) + double(skillPoints[skill]));
  const int32_t roll = RandomNumber(100);
  const int32_t result = crt_ftol(double(int32_t(skills[skill])) * double(modifier)) - roll - 1;
  if (result >= 0 && skill != 2) {
    std::memcpy(&count, field6c + 0x24 + 8 * skill, 4);  // +0x90
    ++count;
    std::memcpy(field6c + 0x24 + 8 * skill, &count, 4);
    skillPoints[skill] = float(double(SkillSuccess[skill]) + double(skillPoints[skill]));
  }
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006a3350 ?clearAttackOrders@MechWarrior@@QAEXXZ (MechWarrior::clearAttackOrders)
void MechWarrior::clearAttackOrders() {
  attackOrders.field04 = 1;
  attackOrders.type = 0;
  attackOrders.target = nullptr;
  attackOrders.field1c = -1;
  attackOrders.pursue = 0;
  attackOrders.targetTime = -1.0f;
}

// --- MechWarrior: its rank and radio ----------------------------------------------------------------------------

// MCX.EXE 2.99.7.2601 @ 0x006ab190 ?calcRank@MechWarrior@@QAEXXZ (MechWarrior::calcRank)
// The skills' weighted mean against WarriorRankScale: the first step it is under. Quirk (kept): a mean at or over
// the last step leaves the rank as it was, and a NaN one is rank 0 (x87 `test ah, 1`).
void MechWarrior::calcRank() {
  double sum = 0.0, weights = 0.0;
  for (int32_t i = 0; i < 4; ++i) {
    sum += double(skillLevel[i]) * double(SkillWeightings[i]);
    weights += SkillWeightings[i];
  }
  const float mean = float(sum / weights);
  for (int32_t i = 0; i < 4; ++i) {
    if (!(mean >= WarriorRankScale[i])) {
      rank = int8_t(i);
      return;
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006a2c10 ?injure@MechWarrior@@QAEHMH@Z (MechWarrior::injure)
// FIX (A): no vehicle, no ejection tried and nothing disabled (the original calls through null).
int32_t MechWarrior::injure(float damage, int32_t tryEject) {
  if (field34 != 0) return 0;
  if (damage > 0.0f) radioMessage(0x21, 0);
  const double sum = double(damage) + double(wounds);
  wounds = float(sum);
  if (sum < 6.0 || std::isnan(sum)) return 0;  // 0x6a2c4b: C0
  Mover* unit = vehicle;
  Assert(unit != nullptr, 0, " Pilot has no vehicle ");
  if (tryEject != 0) {
    const double tried = double(SkillTry[0]) + double(skillPoints[0]);
    int32_t count;
    std::memcpy(&count, field6c + 4, 4);  // +0x70
    ++count;
    std::memcpy(field6c + 4, &count, 4);
    skillPoints[0] = float(tried);
    if (ejects != 0) {
      std::memcpy(&count, field6c + 0x24, 4);  // +0x90
      ++count;
      std::memcpy(field6c + 0x24, &count, 4);
      wounds = 5.0f;
      skillPoints[0] = float(tried + double(SkillSuccess[0]));
      if (unit != nullptr && unit->handleEjection() == 0) wounds = 6.0f;
    }
  }
  if (!(wounds < 6.0f) && !std::isnan(wounds)) {  // 0x6a2cdc: C0
    radioMessage(0x1d, 0);
    field34 = 4;
  }
  if (unit != nullptr) unit->disable(2);
  if (MoverGroup* group = getGroup()) group->handleMateDestroyed(uint32_t(unit->partId));
  if (radio != nullptr) radio->enabled = 0;
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006a2d50 ?eject@MechWarrior@@QAEXXZ (MechWarrior::eject)
void MechWarrior::eject() {
  if (field34 != 0 && field34 != 1) return;
  if (wounds < 6.0f || std::isnan(wounds)) wounds = float(double(wounds) + 1.0);  // 0x6a2d6e: C0
  if (!(wounds < 6.0f) && !std::isnan(wounds)) {
    radioMessage(0x1d, 0);
    field34 = 4;
  } else {
    radioMessage(0x1c, 0);
    field34 = 3;
  }
  Mover* unit = vehicle;
  if (unit != nullptr) unit->disable(3);
  if (MoverGroup* group = getGroup()) group->handleMateEjected(uint32_t(unit->partId));
  if (radio != nullptr) radio->enabled = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a2280 ?radioMessage@MechWarrior@@QAEXJH@Z (MechWarrior::radioMessage)
// The pilot speaks (Radio::playMessage) when the player commands its unit; in a network game the server sends it
// to the others instead (send set). Some messages wait a while before repeating. docs/pilots.md, "The radio".
void MechWarrior::radioMessage(int32_t message, int32_t send) {
  if (message >= 0x28 || radio == nullptr || field34 != 0 || message == -1 || events.turn <= 0) return;
  if (!underHomeCommand()) {
    if (inNetworkGame() && isNetworkServer() && send && warriorHooks.addRadioChunk)
      warriorHooks.addRadioChunk(vehicle, message);
    return;
  }
  const double now = events.scenarioTime;
  switch (message) {
    case 0x14:  // once every 15 seconds
      if (!(now - 15.0 >= field4c)) return;
      field4c = events.scenarioTime;
      break;
    case 0x17:  // once every 20 seconds
      if (!(now - 20.0 >= field40)) return;
      field40 = events.scenarioTime;
      break;
    case 0x22:  // once
      if (field44) return;
      field44 = 1;
      break;
    case 0x23:  // once
      if (field48) return;
      field48 = 1;
      break;
    default:
      break;
  }
  // The messages not said twice within 10 seconds (table 0x006a2424; the negative ones too, past its unsigned test).
  const bool waits = uint32_t(message) > 0x27 || (message >= 11 && message <= 13) || message == 15 ||
                     (message >= 17 && message <= 25) || (message >= 28 && message <= 37);
  if (waits && field50 == message && !(now - 10.0 >= field58)) return;
  // The original also prints "Radio Message %d\n" into a buffer nothing reads.
  field58 = events.scenarioTime;
  field54 = radio->playMessage(message);
  field50 = message;
}

// --- MechWarrior: the orders (part 2b, docs/pilots.md "The orders") ------------------------------------------------
// Each makes its order as the original does on its stack (init(), then init(origin, code, unitOrder): FIX (A), the
// fields that leaves alone are the port's zeros, the original's the stack's old bytes, as for 2a's alarm order), asks
// TacticalOrder::status about it, and acts on it. A player's order (origin 1) is kept as the general order.

// ---- Carrying an order out (part 2c). docs/pilots.md, "Carrying an order out".

namespace {

// A delayed order's time (+0x08) ended, as the move and jump orders test it: -1 (or a NaN) is no delay; a time still to
// come is not yet (false), and one come is cleared to -1. The power orders and status test for a time above -1 instead
// (timeCome).
bool delayDone(TacticalOrder& order) {
  const float at = order.field8;
  if (!(at < -1.0f) && !(at > -1.0f)) return true;  // -1, or unordered
  if (at > events.scenarioTime) return false;
  order.field8 = -1.0f;
  return true;
}

bool timeCome(TacticalOrder& order) {
  if (order.field8 > -1.0f) {
    if (!(events.scenarioTime >= order.field8)) return false;
    order.field8 = -1.0f;
  }
  return true;
}

// The attack orders' fire range, worked out by the unit for the target (none for a point).
// FIX (A): no unit, nothing worked out (the original calls the unit's calcOptimalRange through address 0).
void optimalRange(Mover* vehicle, GameObject* target) {
  if (vehicle != nullptr) vehicle->calcOptimalRange(target);  // +0x2b8
}

// The attack orders' last word: 0x20 the target disabled (+0x10c), 0x10 pursue it (+0x108).
uint32_t attackFlags(const TacticalOrder& order, int32_t disabled) {
  return (disabled != 0 ? 0x20u : 0u) | (order.field108 != 0 ? 0x10u : 0u);
}

}  // namespace

namespace {

// A captured object is not taken on a bridge: the overlay under it (the tile it stands on). FIX (A): off the map's
// list or the map, it counts as on a bridge (the original reads through the missing position).
bool standsOnBridge(GameObject* object) {
  const _ObjectPosition* at = object->getObjPosition();
  if (at == nullptr || GameMap == nullptr || GameMap->map == nullptr || at->row < 0 || at->row >= GameMap->height ||
      at->col < 0 || at->col >= GameMap->width)
    return true;
  return isBridge(GameMap->map[GameMap->width * at->row + at->col].word1 & 0x7f) != 0;
}

// TacticalMap::AddSalvage on the tactical map. FIX (A): no tactical map, no list (the original calls through 0).
void addSalvage(GameObject* object) {
  if (Terrain::terrainTacticalMap != nullptr) Terrain::terrainTacticalMap->AddSalvage(object);
}

// The pair of hit chunks a refit sends the other machines (the vehicle's cause, then the refitted unit's): the
// vehicle's with `location`, the unit's with 0. Only in a network game.
void sendRefitChunks(GameObject* giver, GameObject* receiver, int32_t cause, float used, int32_t location) {
  if (events.MPlayer == nullptr) return;
  auto* network = static_cast<MultiPlayer*>(events.MPlayer);
  _WeaponShotInfo shot;
  shot.init(nullptr, cause, used, location, 0.0f);
  network->addWeaponHitChunk(giver, &shot, 0);
  shot.init(nullptr, cause, used, 0, 0.0f);
  network->addWeaponHitChunk(receiver, &shot, 1);
}

}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006c7a40 ?DoRefit@@YAJPAVMover@@MAAMH@Z (DoRefit)
// One round of a refit on the mover with `points` to give: mends armor and then structure (ammoOnly: neither), a
// third of RefitAmount shared out among the locations that need it, then loads ammo. `used` is what it took, rounded
// to the nearest quarter (0x6c7f60: (x + 0.125) * 4 truncated, times 0.25; a little taken counts as a quarter). 1
// when the mover needs no more (it says so, and Betty); 0 while it does. The leg and torso states are worked out
// from the states as they were before the location's own changes. FIX (A): the destroyed-arm check of locations 4
// and 5 (0x6c7a97 and the loops like it) reads the body list with no length test, past it on a mover with
// fewer locations: such a location counts as not destroyed.
int32_t DoRefit(Mover* mover, float points, float& used, int32_t ammoOnly) {
  int32_t result = 0;
  float remaining = points;
  const bool localMover = mover->localMoverId != -1;
  if (!(points > 0.0f)) {
    if (localMover && soundSystem != nullptr) soundSystem->playBettySample(0x15);
    result = 1;
  } else {
    const float amountThird = float(double(RefitAmount) * (1.0 / 3.0));
    const int32_t locations = int8_t(mover->numArmorLocations);
    auto* armor = static_cast<MoverArmorLocation*>(mover->armor);
    MoverBodyLocation* body = mover->body;
    const int32_t bodies = mover->numBodyLocations;
    int32_t* ammo = mover->ammoTypeTotals;
    const int32_t ammoTypes = mover->numAmmoTypes;
    auto destroyed = [&](int32_t i) { return (i == 4 || i == 5) && i < bodies && body[i].state == 2; };
    int8_t damaged = 0, ammoShort = 0;
    if (ammoOnly == 0) {
      for (int32_t i = 0; i < locations; ++i) {
        if (destroyed(i)) continue;
        if (i < bodies && float(body[i].maxStructure) > body[i].curStructure) ++damaged;
        if (float(armor[i].max) > armor[i].cur) ++damaged;
      }
    }
    for (int32_t a = 0; a < ammoTypes; ++a)
      if (ammo[a * 3 + 1] < ammo[a * 3 + 2]) ++ammoShort;
    for (int32_t i = 0; i < locations; ++i) {
      if (!(damaged != 0 && remaining > 0.0f)) continue;
      if (destroyed(i)) continue;
      const float maxArmor = float(armor[i].max);
      if (x87Below(armor[i].cur, maxArmor)) {  // (0x6c7ba5: C0, a NaN counts as below)
        double share = double(amountThird) / double(damaged);
        if (share > double(remaining)) share = double(remaining);
        float cost = float(double(RefitCostArray[0][0]) * share);
        if (double(RefitCostArray[0][0]) * share + double(armor[i].cur) > double(maxArmor)) {
          cost = float(double(maxArmor) - double(armor[i].cur));
          share = (double(maxArmor) - double(armor[i].cur)) / double(RefitCostArray[0][0]);
        }
        armor[i].cur = float(double(cost) + double(armor[i].cur));
        remaining = float(double(remaining) - share);
      }
      if (i >= bodies) continue;
      const float maxStructure = float(body[i].maxStructure);
      if (!x87Below(body[i].curStructure, maxStructure)) continue;  // (0x6c7c2e)
      const double wanted = double(amountThird) / double(damaged);
      float alloc = wanted > double(remaining) ? remaining : float(wanted);
      double cost = double(RefitCostArray[1][0]) * double(alloc);
      if (cost + double(body[i].curStructure) > double(maxStructure)) {
        cost = double(maxStructure) - double(body[i].curStructure);
        alloc = float(cost / double(RefitCostArray[1][0]));
      }
      const double mended = cost + double(body[i].curStructure);
      body[i].curStructure = float(mended);
      uint8_t state;
      if (x87Equal(mended, 0.0)) {  // (0x6c7c90: C3, a NaN counts as equal)
        state = 2;
      } else {
        state = 1;
        if (mended / double(body[i].maxStructure) > 0.5) state = 0;
      }
      if (mover->objectClass == 2 && state != body[i].state) {
        auto* mech = static_cast<BattleMech*>(mover);
        if (i == 6 || i == 7) mech->calcLegStatus();
        if (i == 1) mech->calcTorsoStatus();
      }
      remaining = float(double(remaining) - double(alloc));
      body[i].state = state;
    }
    for (int32_t a = 0; a < ammoTypes; ++a) {
      if (!(ammoShort > 0 && remaining > 0.0f)) continue;
      const int32_t cur = ammo[a * 3 + 1], most = ammo[a * 3 + 2];
      if (!(cur < most)) continue;
      double share = double(amountThird) / double(ammoShort);
      if (share > double(remaining)) share = double(remaining);
      const double perRoundExact = double(MasterComponentList[ammo[a * 3]].count.amount) * double(RefitCostArray[2][0]);
      const float perRound = float(perRoundExact);
      float cost = float(perRoundExact * share);
      const float curF = float(cur);
      if (double(most) < double(cur) + double(cost)) {
        cost = float(double(most - cur));
        share = double(most - cur) / double(perRound);
      }
      ammo[a * 3 + 1] = crt_ftol(double(curF) + double(cost));
      remaining = float(double(remaining) - share);
      if (cur == 0) {
        mover->calcLongestRangeWeapon();
        mover->calcWeaponEffectiveness(0);
        mover->calcOptimalRange(nullptr);
      }
    }
    bool done = true;
    if (ammoOnly == 0) {
      for (int32_t i = 0; i < locations && done; ++i) {
        if (destroyed(i)) continue;
        if (i < bodies && float(body[i].maxStructure) > body[i].curStructure) done = false;
        else if (float(armor[i].max) > armor[i].cur) done = false;
      }
    }
    for (int32_t a = 0; a < ammoTypes && done; ++a)
      if (ammo[a * 3 + 1] < ammo[a * 3 + 2]) done = false;
    if (done) {
      if (localMover) {
        if (MechWarrior* pilot = mover->getPilot()) pilot->radioMessage(0xf, 1);  // FIX (A): no pilot, no message
        if (soundSystem != nullptr) soundSystem->playBettySample(0x14);
      }
      result = 1;
    }
  }
  const double took = double(points) - double(remaining);
  used = float(took);
  if (took > 0.0 && took < 0.25) used = 0.25f;
  used = float(double(crt_ftol((double(used) + 0.125) * 4.0)) * 0.25);
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006c6030 ?execute@TacticalOrder@@QAEJPAVMechWarrior@@AAJ@Z (TacticalOrder::execute)
// The order given to the pilot as the order it is: the matching order function, with the radio message it calls for
// in *message (-1 none). 0 when it was carried out. FIX (A): a pilot with no unit has no refit to end and no off-map
// flag to clear (the original reads them through 0).
int32_t TacticalOrder::execute(MechWarrior* pilot, int32_t* message) {
  int32_t result = 0;
  Mover* vehicle = pilot->vehicle;
  *message = -1;
  if (vehicle != nullptr && vehicle->refitPartner != nullptr) {
    // Any refit under way ends: both sides let go of each other.
    GameObject* partner = vehicle->refitPartner;
    if (vehicle->objectClass == 3) static_cast<GroundVehicle*>(vehicle)->refitting = 0;
    if (partner->objectClass == 3) static_cast<GroundVehicle*>(partner)->refitting = 0;
    const int32_t c = partner->objectClass;
    if (c == 2 || c == 3 || c == 4 || c == 8)
      static_cast<Mover*>(partner)->refitPartner = nullptr;
    else if (c == 0x1b)
      static_cast<TreeBuilding*>(partner)->refitting = nullptr;
    vehicle->refitPartner = nullptr;
  }
  switch (code) {
    case 2: {
      if (!delayDone(*this)) return 0;
      const uint32_t flags = (fieldd8 == 1 ? 1u : 0u) | (fieldec != 0 ? 2u : 0u) | (fieldf0 == 1 ? 8u : 0u) |
                             (fieldf4 != 0 ? 0x40u : 0u);
      result = pilot->orderMoveToPoint(unitOrder, 1, origin, wayPoints[0], field124, flags);
      *message = -1;
      break;
    }
    case 3: {
      const uint32_t flags = (fieldd8 == 1 ? 1u : 0u) | (fielde8 != 0 ? 4u : 0u) | (fieldf0 == 1 ? 8u : 0u);
      pilot->orderMoveToObject(unitOrder, 1, origin, target, field124, flags);
      *message = -1;
      break;
    }
    case 4:
      if (!delayDone(*this)) return 0;
      result = pilot->orderJumpToPoint(unitOrder, 1, origin, wayPoints[0], -1);
      if (result == 0) *message = 2;
      break;
    case 5:
      if (!delayDone(*this)) return 0;
      if (target == nullptr) return 1;
      result = pilot->orderJumpToObject(unitOrder, 1, origin, target, -1);
      if (result == 0) *message = 2;
      break;
    case 6:
      // The way path is the order's own from +0x1c (_WayPath's layout over field1c on).
      pilot->orderTraversePath(unitOrder, 1, origin, reinterpret_cast<_WayPath*>(&field1c), fieldf0 == 1 ? 8u : 0u);
      *message = 0;
      break;
    case 7:
      pilot->orderPatrolPath(unitOrder, 1, origin, reinterpret_cast<_WayPath*>(&field1c));
      *message = 0;
      break;
    case 10:
      *message = 0;
      fieldf8 = 1;
      attackKind = 0;
      field108 = 1;
      attackRange = -1;
      break;
    case 11:
      *message = 3;
      pilot->orderStop(unitOrder, 1);
      break;
    case 12:
      *message = 0x10;
      if (!timeCome(*this)) return 0;
      pilot->orderPowerUp(unitOrder, origin);
      break;
    case 13:
      *message = 0x10;
      if (!timeCome(*this)) return 0;
      pilot->orderPowerDown(unitOrder, origin);
      break;
    case 15:
      pilot->orderEject(unitOrder, 1, origin);
      break;
    case 0x10: {
      *message = 0x1b;
      result = -1;
      GameObject* aim = target;
      if (aim != nullptr) {
        if (aim->inTransport() != 0) {
          // An elemental riding a carrier: the carrier is aimed at (+0x8d4, never none once inTransport says so).
          GameObject* carrier = static_cast<Elemental*>(aim)->carrier;
          if (carrier == nullptr) break;
          aim = carrier;
          target = aim;
        }
        optimalRange(vehicle, aim);
        field120 = aim->objectClass;
        const int32_t disabled = aim->isDisabled();
        field10c = disabled;
        if (aim->isDestroyed() != 0) break;
        result = pilot->orderAttackObject(unitOrder, origin, aim, fieldf8, attackKind, attackRange, field104,
                                          attackFlags(*this, disabled));
        if (result != 0) break;
        *message = 4;
        if (attackKind == 2) {
          *message = 7;
        } else if (attackKind == 1) {
          *message = 8;
        } else if (attackRange != -1 && attackRange != -4) {
          *message = 5;
        } else if (field104 != -1) {
          *message = 9;
        } else if (field108 == 0) {
          *message = 6;
        }
        break;
      }
      pilot->setLastTarget(nullptr, 0, 0);
      optimalRange(vehicle, nullptr);
      result = pilot->orderAttackPoint(unitOrder, origin, field110, fieldf8, attackKind, attackRange,
                                       attackFlags(*this, field10c));
      if (result != 0) break;
      if (attackRange != -1 && attackRange != -4)
        *message = 5;
      else if (field108 == 0)
        *message = 6;
      break;
    }
    case 0x11:
      *message = 0x1b;
      pilot->setLastTarget(nullptr, 0, 0);
      optimalRange(vehicle, nullptr);
      result = pilot->orderAttackPoint(unitOrder, origin, field110, fieldf8, attackKind, attackRange,
                                       attackFlags(*this, field10c));
      if (result != 0) break;
      if (attackRange != -1 && attackRange != -4)
        *message = 5;
      else
        *message = field108 != 0 ? -1 : 6;
      break;
    case 0x12:
      *message = 3;
      pilot->orderWait(unitOrder, origin, 0, 1);
      break;
    case 0x13:
      pilot->orderWithdraw(unitOrder, origin, wayPoints[0]);
      break;
    case 0x15: {
      // Capture. The order's refusals (message 0xb) end it (state 0xff); a prison needs a vehicle with seats.
      // FIX (A): no unit, a prison cannot be taken (the original reads the unit through 0).
      result = 1;
      const uint32_t flags = (fieldd8 == 1 ? 1u : 0u) | (fielde8 != 0 ? 4u : 0u);
      const int32_t side = pilot->alignment;
      bool refused = target == nullptr || target->isCaptureable() == 0 || target->getAlignment() == side ||
                     target->getCaptureBlocker(side) != nullptr;
      if (!refused && target->isBuilding() != 0) {
        const bool prison = target->isPrison() != 0;
        if (prison && (target->objectClass == 0x10 || target->objectClass == 0x1b) &&
            (vehicle == nullptr || vehicle->objectClass != 3 || static_cast<GroundVehicle*>(vehicle)->seats == 0))
          refused = true;
      }
      if (refused) {
        *message = 0xb;
        field128 = 0xff;
        break;
      }
      result = pilot->orderMoveToObject(0, 0, origin, target, 0, flags);
      if (result == 0) *message = 10;
      if (result == 1) field128 = 0xff;
      break;
    }
    case 0x16: {
      // A refit by a refit vehicle (class 3 with points left) of a mech that needs one: the two named as each
      // other's partner once the walk to it is under way. FIX (A): no unit, none to refit it (the original reads it
      // through 0), and the target's pilot, asked and not used, only when there is a target.
      result = 1;
      if (target != nullptr) target->getPilot();
      if (target == nullptr || target->objectClass != 2 || static_cast<Mover*>(target)->needsRefit(0) == 0) break;
      if (vehicle == nullptr || vehicle->objectClass != 3 || !(vehicle->getRefitPoints() > 0.0f) ||
          vehicle->refitPartner != nullptr) {
        field128 = 0xff;
        break;
      }
      result = pilot->orderMoveToObject(unitOrder, 0, origin, target, field124, fieldd8 == 1 ? 5u : 4u);
      time = 0;
      if (result != 0) {
        field128 = 0xff;
        break;
      }
      static_cast<Mover*>(target)->refitPartner = vehicle;
      vehicle->refitPartner = target;
      *message = 0xe;
      break;
    }
    case 0x17: {
      // A refit in a repair bay (a mech goes to a mech bay, a vehicle to the other): the walk to the bay's tile
      // (the cell below its middle), the unit and the bay named as partners.
      result = 1;
      if (target == nullptr || target->objectClass != 0x1b) break;
      auto* bay = static_cast<TreeBuilding*>(target);
      if (!(bay->getRefitPoints() > 0.0f) || bay->refitting != nullptr || vehicle == nullptr ||
          !((vehicle->objectClass == 2 && bay->mechBay == 1) || (vehicle->objectClass == 3 && bay->mechBay == 0))) {
        field128 = 0xff;
        break;
      }
      int32_t row = 0, col = 0;
      worldCoordToMapTile(bay->getPosition(), row, col);
      vector_3d point{};
      mapTileCellToWorldPos(row, col, 2, 1, point);
      result = pilot->orderMoveToPoint(unitOrder, 0, origin, point, field124, fieldd8 == 1 ? 5u : 4u);
      time = 0;
      if (result != 0) {
        field128 = 0xff;
        break;
      }
      *message = 0xe;
      bay->refitting = vehicle;
      vehicle->refitPartner = bay;
      break;
    }
    case 0x18: {
      // Loading into a carrier: an elemental's order, to a vehicle that can carry; the carrier's pilot is told to
      // come to it (flags 4). FIX (A): a carrier with no pilot is not told.
      result = 1;
      if (vehicle != nullptr && vehicle->objectClass == 4 && target != nullptr && target->objectClass == 3 &&
          static_cast<GroundVehicle*>(target)->canCarry != 0) {
        if (MechWarrior* carrierPilot = target->getPilot()) {
          result = carrierPilot->orderMoveToObject(0, 0, origin, vehicle, -1, 4);
          if (result == 0) {
            *message = 0x27;
            break;
          }
        }
      }
      field128 = 0xff;
      break;
    }
    case 0x19: {
      // Unloading a carrier: its first elemental says so (message 0x26, not sent on), and the unloading waits five
      // seconds. FIX (A): no unit, nothing to unload.
      result = 1;
      if (vehicle != nullptr && vehicle->objectClass == 3 && static_cast<GroundVehicle*>(vehicle)->carried[0] != nullptr) {
        result = 0;
        static_cast<Mover*>(static_cast<GroundVehicle*>(vehicle)->carried[0])->playMessage(0x26, 0);
        time = float(double(events.scenarioTime) + 5.0);
        break;
      }
      field128 = 0xff;
      break;
    }
    default:  // 8, 9, 0xe, 0x14 and any other: nothing to do
      break;
  }
  if (origin == 0)
    pilot->triggerAlarm(0xe, uint32_t(code));
  else
    *message = -1;
  // A withdrawal keeps the unit's off-map flag; any other order clears it, unless the unit is destroyed.
  if (code != 0x13 && vehicle != nullptr && uint8_t(vehicle->status) != 2) vehicle->checkMapEdge = 0;
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006c6b80 ?status@TacticalOrder@@QAEJPAVMechWarrior@@@Z (TacticalOrder::status)
// Whether the pilot's order is done (1) or still under way (0). A delayed move or power order whose time has come is
// carried out first (execute). FIX (A): a pilot with no unit has nothing to measure from: the moves and the attack's
// aim answer done (the original reads its unit through 0).
int32_t TacticalOrder::status(MechWarrior* pilot) {
  TacticalOrder queued;
  queued.init();
  // A move order waits next in the queue: the move ends nearer its goal (8 meters).
  const bool moveQueued = pilot->peekQueuedTacOrder(&queued) == 0 && queued.code == 2;
  Mover* vehicle = pilot->vehicle;
  int32_t done = 1;
  int32_t unused = 0;
  switch (code) {
    case 1:
      done = events.scenarioTime > field8 ? 1 : 0;
      break;
    case 2: {
      if (field8 > -1.0f) {
        if (!(events.scenarioTime >= field8)) {
          queued.destroy();
          return 0;
        }
        field8 = -1.0f;
        execute(pilot, &unused);
      }
      if (vehicle == nullptr) break;
      const float distance = vehicle->distanceFrom(wayPoints[0]);
      const float margin = moveQueued ? 8.0f : MoveMarginOfError[1];
      if (distance >= margin) {  // (a NaN counts as there, as the x87 compare falls)
        done = 0;
      } else if (fieldec != 0) {
        code = 1;  // there: now it waits out its time
        done = 0;
      }
      break;
    }
    case 3: {
      if (target == nullptr || vehicle == nullptr) break;
      const float distance = vehicle->distanceFrom(target->getPosition());
      if (distance > MoveMarginOfError[1]) {  // (a NaN counts as near)
        done = 0;
        break;
      }
      if (fielde8 == 0) break;
      // Facing it too: within the unit's fire arc either way.
      const float facing = pilot->getVehicle()->relViewFacingTo(target->getPosition());
      const float arc = vehicle->getFireArc();
      if (-arc > facing || facing > arc) done = 0;
      break;
    }
    case 4:
      if (field128 != 3) done = 0;
      break;
    case 5:
      if (vehicle == nullptr || warriorHooks.jumpLanded == nullptr || warriorHooks.jumpLanded(vehicle) == 0) done = 0;
      break;
    case 6:
      done = field128 == 2 ? 1 : 0;
      break;
    case 12:
    case 13:
      if (field8 > -1.0f) {
        if (!(events.scenarioTime >= field8)) {
          queued.destroy();
          return 0;
        }
        field8 = -1.0f;
        execute(pilot, &unused);
      }
      done = code == 12 && pilot->getVehicleStatus() == 0 ? 1 : 0;
      break;
    case 0x10: {
      GameObject* aim = target;
      if (aim == nullptr) break;
      if (aim->objectClass == 4) {
        if (GameObject* carrier = static_cast<Elemental*>(aim)->carrier) {
          target = carrier;
          aim = carrier;
        }
      }
      if (aim->isDestroyed() != 0) break;
      if (aim->isDisabled() == 0) {
        done = 0;
        break;
      }
      done = field10c == 0 ? 1 : 0;
      break;
    }
    case 0x14:
      done = 0;
      if (vehicle != nullptr) vehicle->distanceFrom(wayPoints[0]);  // asked, and not used
      break;
    case 7:
    case 10:
    case 14:
    case 0x11:
    case 0x12:
    case 0x13:
      done = 0;
      break;
    case 0x15: {
      // Capture: near enough (30 meters) it is taken, by class. FIX (A): no unit or no target, done.
      if (field128 == 0xff || vehicle == nullptr || target == nullptr) break;
      const float dist = vehicle->distanceFrom(target->getPosition());
      done = 0;
      const int32_t side = pilot->alignment;
      if (target->getCaptureBlocker(side) != nullptr) {
        done = 1;
        pilot->radioMessage(0xb, 1);
      } else if (x87Below(dist, 30.0) && target->isCaptureable() != 0) {  // (0x6c76e8)
        auto* ground = static_cast<GroundVehicle*>(vehicle);
        switch (target->objectClass) {
          case 2:
            if (!standsOnBridge(target) && vehicle->objectClass == 3) {
              // FIX (A): the seats are capped at the 4 the array holds (the original loops to the seats byte)
              for (int32_t i = 0; i < int32_t(ground->seats) && i < 4; ++i) {
                if (ground->seatPilots[i] == nullptr) continue;
                static_cast<Mover*>(target)->pilot = ground->seatPilots[i];
                ground->seatPilots[i] = nullptr;
                target->setAwake(1);
                interfaceActivateMech(target->partId);  // 0x6d05a0
                done = 1;
                break;
              }
            }
            break;
          case 3:
            if (!standsOnBridge(target)) {
              target->setCaptured();
              if (target->getSalvage() != nullptr) addSalvage(target);
              done = 1;
              pilot->radioMessage(0xd, 1);
            }
            break;
          case 0x10:
          case 0x1b: {
            target->setCaptured();
            target->setAlignment(side);
            target->setCommanderId(vehicle->getCommanderId());
            if (target->getSalvage() != nullptr) addSalvage(target);
            if (target->isPrison() != 0 && vehicle->objectClass == 3) {
              // Each seat takes the last prisoner left in the cells: a seat already holding one is overwritten.
              MechWarrior** cells = target->objectClass == 0x10 ? static_cast<Building*>(target)->prisoners
                                                                : static_cast<TreeBuilding*>(target)->prisoners;
              // FIX (A): the seats are capped at 4, as above
              for (int32_t i = 0; i < int32_t(ground->seats) && i < 4; ++i) {
                for (int32_t j = 0; j < 4; ++j) {
                  if (cells[j] == nullptr) continue;
                  ground->seatPilots[i] = cells[j];
                  cells[j] = nullptr;
                }
              }
            }
            done = 1;
            pilot->radioMessage(0xc, 1);
            break;
          }
          default:
            break;
        }
      }
      break;
    }
    case 0x16: {
      // A refit by a vehicle: it walks to the mech, the mech powers down, the vehicle mends it by rounds, the mech
      // powers up. FIX (A): a mech with no pilot is not told to power down or up (the original calls the pilot's
      // function through 0); a vehicle that is not a ground vehicle has no refit flag to set. The tests of the
      // times are the x87's: sums unrounded, a NaN counts as C0 and C3.
      Mover* mech = static_cast<Mover*>(target);
      if (vehicle == nullptr || vehicle->refitPartner == nullptr || mech == nullptr || mech->refitPartner == nullptr) {
        done = 1;
        break;
      }
      Assert(vehicle->refitPartner == mech && mech->refitPartner == vehicle, 0,
             "Refitee and refitter aren't pointing at each other.");
      done = 0;
      const uint8_t state = uint8_t(field128);
      switch (state) {
        case 1:
          if (x87Below(vehicle->distanceFrom(mech->getPosition()), RefitRange)) field128 = state + 1;
          break;
        case 2:
          if (x87Equal(time, 0.0)) {  // (0x6c6fd6)
            if (MechWarrior* p = mech->getPilot()) p->orderPowerDown(unitOrder, 2);
            time = events.scenarioTime;
          } else if (x87Below(double(time) + 3.0, double(events.scenarioTime))) {  // (0x6c700d)
            field128 = state + 1;
            time = events.scenarioTime;
          }
          break;
        case 3: {
          const double due = double(RefitTime) + double(time);  // (0x6c702c: not rounded to a float)
          if (vehicle->objectClass == 3) static_cast<GroundVehicle*>(vehicle)->refitting = 1;
          if (x87Below(due, events.scenarioTime)) {  // (0x6c7047)
            float used = 0.0f;
            int32_t ammoOnly;
            std::memcpy(&ammoOnly, vehicle->field7c4, 4);
            const int32_t r = DoRefit(mech, vehicle->getRefitPoints(), used, ammoOnly);
            vehicle->burnRefitPoints(used);
            sendRefitChunks(vehicle, mech, ammoOnly != 0 ? -6 : -5, used, 4);
            field128 = uint8_t(state + r);
            if (r == 0) time = events.scenarioTime;
          }
          break;
        }
        case 4:
          if (vehicle->objectClass == 3) static_cast<GroundVehicle*>(vehicle)->refitting = 0;
          if (MechWarrior* p = mech->getPilot()) p->orderPowerUp(unitOrder, 2);
          done = 1;
          mech->refitPartner = nullptr;
          vehicle->refitPartner = nullptr;
          break;
        case 0xff:
          done = 1;
          break;
        default:
          break;
      }
      break;
    }
    case 0x17: {
      // A refit in a bay: the unit walks in, powers down, the bay mends it by rounds, the unit powers up and steps
      // out below the bay. FIX (A): no unit, done.
      auto* bay = static_cast<TreeBuilding*>(target);
      if (vehicle == nullptr || bay == nullptr || vehicle->refitPartner == nullptr || bay->refitting == nullptr) {
        done = 1;
        break;
      }
      Assert(vehicle->refitPartner == bay && bay->refitting == vehicle, 0,
             "Refitee and refitter aren't pointing at each other.");
      done = 0;
      const uint8_t state = uint8_t(field128);
      switch (state) {
        case 1:
        case 4: {
          MovePath* path = pilot->getMovePath();
          if (path->numStepsWhenNotPaused == 0 && pilot->queuedRequest == nullptr)
            field128 = state + 1;
          break;
        }
        case 2:
          if (x87Equal(time, 0.0)) {  // (0x6c71fa)
            pilot->orderPowerDown(unitOrder, 2);
            time = events.scenarioTime;
          } else if (x87Below(double(time) + 3.0, double(events.scenarioTime))) {  // (0x6c700d)
            field128 = state + 1;
            time = events.scenarioTime;
          }
          break;
        case 3:
          if (x87Below(double(RefitTime) + double(time), events.scenarioTime)) {  // (0x6c724a)
            float used = 0.0f;
            const int32_t r = DoRefit(vehicle, bay->getRefitPoints(), used, 0);
            bay->burnRefitPoints(used);
            sendRefitChunks(bay, vehicle, -5, used, -1);
            field128 = uint8_t(state + r);
            if (r == 0) {
              time = events.scenarioTime;
            } else {
              pilot->orderPowerUp(unitOrder, 2);
              int32_t row = 0, col = 0;
              worldCoordToMapTile(bay->getPosition(), row, col);
              vector_3d out{};
              mapTileCellToWorldPos(row + 1, col, 1, 1, out);
              pilot->orderMoveToPoint(unitOrder, 0, 2, out, field124, 0);
            }
          }
          break;
        case 5:
          done = 1;
          bay->refitting = nullptr;
          vehicle->refitPartner = nullptr;
          break;
        case 0xff:
          done = 1;
          break;
        default:
          break;
      }
      break;
    }
    case 0x18: {
      // Loading: the carrier and the elementals' group come together (state 1 to 3), then each rides in it.
      // FIX (A): a group past its table is cut to it, and a rider that is not an elemental has no carrier field.
      done = 0;
      MoverGroup* group = pilot->getGroup();
      if (group == nullptr || target == nullptr) break;
      const int32_t members = group->numMovers < MAX_MOVERGROUP_COUNT ? group->numMovers : MAX_MOVERGROUP_COUNT;
      const uint8_t state = uint8_t(field128);
      switch (state) {
        case 1: {
          const vector_3d a = target->getPosition();
          const vector_3d b = vehicle->getPosition();
          const float dz = b.z - a.z;
          if (x87Below(std::sqrt((b.x - a.x) * (b.x - a.x) + dz * dz + (b.y - a.y) * (b.y - a.y)), 200.0)) {  // (0x6c743a)
            pilot->clearMoveOrders();
            for (int32_t i = 0; i < members; ++i)
              if (MechWarrior* p = group->movers[i]->getPilot()) p->clearMoveOrders();
            if (MechWarrior* p = target->getPilot()) p->clearMoveOrders();
            time = events.scenarioTime;
            field128 = state + 1;
          }
          break;
        }
        case 2:
          if (x87Below(double(time) + 3.0, double(events.scenarioTime))) {  // (0x6c74b0)
            for (int32_t i = 0; i < members; ++i)
              if (MechWarrior* p = group->movers[i]->getPilot()) p->orderMoveToObject(0, 0, 2, target, -1, 4);
            field128 = state + 1;
          }
          break;
        case 3:
          if (!x87Below(double(time) + 5.0, events.scenarioTime)) break;  // (0x6c74fe: not rounded)
          for (int32_t i = 0; i < members; ++i) {
            GameObject* rider = group->movers[i];
            if (rider->objectClass == 4) static_cast<Elemental*>(rider)->carrier = target;
            if (target->objectClass != 3) continue;
            auto* slots = static_cast<GroundVehicle*>(target)->carried;
            for (int32_t k = 0; k < 10; ++k) {
              if (slots[k] != nullptr) continue;
              slots[k] = rider;
              break;
            }
          }
          done = 1;
          break;
        case 0xff:
          done = 1;
          break;
        default:
          break;
      }
      break;
    }
    case 0x19: {
      // Unloading, five seconds after the order: the carried set down around the carrier, one every step of 72
      // degrees. The original's offsets are cos + sin and cos - sin, kept.
      if (field128 == 0xff || vehicle == nullptr || vehicle->objectClass != 3) break;
      done = 0;
      if (!x87Below(double(time) + 5.0, events.scenarioTime)) break;  // (0x6c7567)
      auto* carrier = static_cast<GroundVehicle*>(vehicle);
      int16_t left = 5;
      int32_t i = 0;
      for (; i < 10; ++i) {
        GameObject* rider = carrier->carried[i];
        if (rider == nullptr) continue;
        --left;
        const double angle = double(int16_t(left * 72)) * 0.0174532925199;
        const float sinPart = float(crtSin(angle) * 50.0);
        const double cosPart = crtCos(angle) * 50.0;
        const float dx = float(cosPart + double(sinPart));
        const float dy = float(cosPart - double(sinPart));
        const vector_3d at = vehicle->getPosition();
        rider->setPosition({at.x + dx, at.y + dy, at.z});
        if (rider->objectClass == 4) static_cast<Elemental*>(rider)->carrier = nullptr;
        carrier->carried[i] = nullptr;
        if (left == 0) {
          time = events.scenarioTime;
          break;
        }
      }
      if (i == 10) done = 1;
      break;
    }
    default:  // 8, 9, 11, 15 and any other: done
      break;
  }
  queued.destroy();
  return done;
}

namespace {

TacticalOrder newOrder(int32_t origin, int32_t code, int32_t unitOrder) {
  TacticalOrder order;
  order.init();
  order.init(origin, code, unitOrder);
  return order;
}

int32_t orderStatus(TacticalOrder& order, MechWarrior* pilot) { return order.status(pilot); }

// Whether a group order is carried out at once by the unit's path manager's request (0x1000): a player's own order to
// a unit (origin 0), when it is the group's point or no group order.
bool pointsTheWay(MechWarrior* pilot, int32_t now, int32_t origin, int32_t unitOrder) {
  return now != 0 && origin == 0 && (unitOrder == 0 || pilot->getPoint() == pilot->vehicle);
}

// The debug lines the attack orders print to the "Game System" window: the pilot, its longest-range weapon and its
// optimal range. FIX (A): an inventory index (0xff: none) or a master id outside the lists names nothing, range 0
// (the original read past them).
void printRanges(MechWarrior* pilot) {
  if (GameSystemWindow == nullptr) return;
  char line[200];
  GameSystemWindow->print(const_cast<char*>(""));
  GameSystemWindow->print(const_cast<char*>("-----------------------------------"));
  // A null name prints as MSVC's sprintf prints one.
  std::snprintf(line, sizeof line, "%s:", pilot->name ? pilot->name : "(null)");
  GameSystemWindow->print(line);
  Mover* unit = pilot->vehicle;
  const char* weapon = "";
  float range = 0.0f;
  if (unit != nullptr && unit->inventory != nullptr &&
      unit->longRangeWeapon < unit->numOther + unit->numWeapons + unit->numAmmos) {
    const uint8_t id = unit->inventory[unit->longRangeWeapon].masterId;
    if (MasterComponentList != nullptr && id < NumMasterComponents) {
      weapon = MasterComponentList[id].name;
      range = MasterComponentList[id].weapon.range[3];
    }
  }
  // Quirk (kept): a 30-letter name has no end of its own and runs on into the part's abbreviation (cmponent.h).
  std::snprintf(line, sizeof line, "Longest Range Weapon = %s (%s)", weapon, crtFixed(double(range), 4).c_str());
  GameSystemWindow->print(line);
  std::snprintf(line, sizeof line, "Optimal Range = %s", crtFixed(double(unit ? unit->optimalRange : 0.0f), 4).c_str());
  GameSystemWindow->print(line);
  GameSystemWindow->print(const_cast<char*>("-----------------------------------"));
}

}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006a3160 ?setAttackTarget@MechWarrior@@QAEJPAVGameObject@@@Z (MechWarrior::setAttackTarget)
int32_t MechWarrior::setAttackTarget(GameObject* target) {
  attackOrders.target = target;
  attackOrders.targetTime = events.scenarioTime;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a8550 ?openStatusWindow@MechWarrior@@QAEJJJJJ@Z (MechWarrior::openStatusWindow)
int32_t MechWarrior::openStatusWindow(int32_t x, int32_t y, int32_t w, int32_t h) {
  auto* window = new WarriorStatusWindow;
  statusWindow = window;
  if (window != nullptr) {  // FIX (A): the interface heap full, where the original called init on 0
    window->init(x, y, w, h, this);
    window->setBackColor(0);
    window->draw();
    if (events.screenWindow != nullptr) events.screenWindow->addChild(window);  // FIX (A): no screen window
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ab690 ?init@WarriorStatusWindow@@QAEXJJJJPAVMechWarrior@@@Z (WarriorStatusWindow::init)
void WarriorStatusWindow::init(int32_t x, int32_t y, int32_t w, int32_t h, MechWarrior* forWarrior) {
  aTitleWindow::init(x, y, w, h, nullptr);
  warrior = forWarrior;
}

// MCX.EXE 2.99.7.2601 @ 0x006ab6c0 ?handleEvent@WarriorStatusWindow@@UAEXPAVaEvent@@@Z (WarriorStatusWindow::handleEvent)
void WarriorStatusWindow::handleEvent(aEvent* event) { aObject::handleEvent(event); }

// MCX.EXE 2.99.7.2601 @ 0x006ab6d0 ?resize@WarriorStatusWindow@@UAEXJJ@Z (WarriorStatusWindow::resize)
void WarriorStatusWindow::resize(int32_t w, int32_t h) { aTitleWindow::resize(w, h); }

// MCX.EXE 2.99.7.2601 @ 0x006ab6f0 ?display@WarriorStatusWindow@@UAEXXZ (WarriorStatusWindow::display)
void WarriorStatusWindow::display() {
  VFX_pane_wipe(portValue->frame(), backColorValue);
  if (warrior != nullptr) {
    char text[0x100];
    std::snprintf(text, sizeof text, "%s - %s", warrior->callsign != nullptr ? warrior->callsign : "(null)",
                  warrior->name != nullptr ? warrior->name : "(null)");
    setTitle(text);
    aPort* port = portValue;
    aFont::writeString(guiFonts.systemFont, port->frame(), 0x7d, 0x14, reinterpret_cast<uint8_t*>(const_cast<char*>("Wounds:")),
                       -1);
    std::snprintf(text, sizeof text, "%s", crtFixed(double(warrior->wounds), 1).c_str());
    aFont::writeString(guiFonts.systemFont, port->frame(), 0xbc, 0x14, reinterpret_cast<uint8_t*>(text), -1);
  }
  aObject::display();
}

// MCX.EXE 2.99.7.2601 @ 0x006ab7d0 ?draw@WarriorStatusWindow@@UAEXXZ (WarriorStatusWindow::draw)
void WarriorStatusWindow::draw() {
  if (warrior != nullptr) {
    char text[0x100];
    std::snprintf(text, sizeof text, "%s - %s", warrior->callsign != nullptr ? warrior->callsign : "(null)",
                  warrior->name != nullptr ? warrior->name : "(null)");
    setTitle(text);
  }
  aTitleWindow::draw();
}

// MCX.EXE 2.99.7.2601 @ 0x006a8610 ?closeStatusWindow@MechWarrior@@QAEJXZ (MechWarrior::closeStatusWindow)
// The debug window's destroy (its vtable +8), and it is forgotten. FIX (A): none open, none destroyed (the original
// called through 0).
int32_t MechWarrior::closeStatusWindow() {
  if (statusWindow != nullptr) statusWindow->destroy();
  statusWindow = nullptr;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a2940 ?getTacOrderQueue@MechWarrior@@QAEJPAU_QueuedTacOrder@@@Z (MechWarrior::getTacOrderQueue)
int32_t MechWarrior::getTacOrderQueue(QueuedTacOrder* out) {
  int32_t count = 0;
  if (fieldd74 != 0) {
    if (out != nullptr) {
      out[0].orderId = tacOrder[1].id;
      out[0].firstWayPoint = tacOrder[1].getWayPoint(0);
      out[0].packed[0] = tacOrder[1].field130;
      out[0].packed[1] = tacOrder[1].field134;
    }
    count = 1;
  }
  const int8_t queued = int8_t(fieldd80[0]);
  if (queued > 0) {
    if (out != nullptr && queuedOrders != nullptr)  // FIX (A): no queue block: the original read through 0
      for (int32_t i = 0; i < queued; ++i) out[count + i] = queuedOrders[i];
    count += queued;
  }
  return count;
}

// MCX.EXE 2.99.7.2601 @ 0x006a8630 ?orderWait@MechWarrior@@QAEJHJJH@Z (MechWarrior::orderWait)
// Code 1, until seconds from now (+0x08). Quirk (kept): its moves and attack are cleared and a player's order kept
// before status is asked, whatever it answers.
int32_t MechWarrior::orderWait(int32_t unitOrder, int32_t origin, int32_t seconds, int32_t clearTarget) {
  TacticalOrder order = newOrder(origin, 1, unitOrder);
  order.field8 = float(double(seconds) + double(events.scenarioTime));  // (fild, fadd)
  clearMoveOrders();
  clearAttackOrders();
  if (clearTarget) setLastTarget(nullptr, 0, 0);
  if (origin == 1) setGeneralTacOrder(order);
  const int32_t result = orderStatus(order, this);
  order.destroy();
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006a87c0 ?orderStop@MechWarrior@@QAEJHH@Z (MechWarrior::orderStop)
// Code 0xb, origin 0: the queue, moves, attack and target all cleared.
int32_t MechWarrior::orderStop(int32_t unitOrder, int32_t /*unused*/) {
  TacticalOrder order = newOrder(0, 0xb, unitOrder);
  clearTacOrderQueue();
  clearMoveOrders();
  clearAttackOrders();
  setLastTarget(nullptr, 0, 0);
  const int32_t result = orderStatus(order, this);
  order.destroy();
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006a8830 ?orderMoveToPoint@MechWarrior@@QAEJHHJVvector_3d@@JK@Z (MechWarrior::orderMoveToPoint)
// Code 2. The flags: 1 run (+0xd8, and the move orders' running), 2 (+0xec), 8 (+0xf0), 0x40 (+0xf4, and the path
// request's 0x2000).
int32_t MechWarrior::orderMoveToPoint(int32_t unitOrder, int32_t now, int32_t origin, vector_3d goal,
                                      int32_t selectionIndex, uint32_t flags) {
  const uint32_t run = flags & 1, bit6 = (flags >> 6) & 1;
  TacticalOrder order = newOrder(origin, 2, unitOrder);
  order.wayPoints[0] = goal;
  order.field124 = selectionIndex;
  order.fieldd8 = run != 0;
  order.fieldec = int32_t((flags >> 1) & 1);
  order.fieldf0 = int32_t((flags >> 3) & 1);
  order.fieldf4 = int32_t(bit6);
  const int32_t result = orderStatus(order, this);
  if (result == 1) {
    order.destroy();
    return 1;
  }
  setMoveGoal(-1, nullptr, nullptr);
  setMoveWayPath(nullptr, 0);
  setMoveGoal(0, &goal, nullptr);
  moveOrders.rerouteTime = events.scenarioTime;
  moveOrders.running = int32_t(run);
  if (now) clearAttackOrders();
  uint32_t params = bit6 ? 0x2101 : 0x101;
  if (pointsTheWay(this, now, origin, unitOrder)) params |= 0x1000;
  // MovePathManager::request (0x006bd230). FIX (A): no path manager (only in tests), no request.
  if (PathManager) PathManager->request(this, selectionIndex, params, 255.0f, 0xf);
  if (now && result == 0 && origin == 1) setGeneralTacOrder(order);
  order.destroy();
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006a8ab0 ?orderMoveToObject@MechWarrior@@QAEJHHJPAVGameObject@@JK@Z
// (MechWarrior::orderMoveToObject)
// Code 3, to the object's place (its own move goal, and +0xdac). The flags: 1 run, 4 (+0xe8, the request's 1), 8
// (+0xf0). No object: 1.
int32_t MechWarrior::orderMoveToObject(int32_t unitOrder, int32_t now, int32_t origin, GameObject* object,
                                       int32_t selectionIndex, uint32_t flags) {
  const uint32_t run = flags & 1, bit2 = (flags >> 2) & 1;
  if (object == nullptr) return 1;
  TacticalOrder order = newOrder(origin, 3, unitOrder);
  order.field124 = selectionIndex;
  order.fielde8 = int32_t(bit2);
  order.target = object;
  order.fieldd8 = run != 0;
  order.fieldec = 0;
  order.fieldf0 = int32_t((flags >> 3) & 1);
  const int32_t result = orderStatus(order, this);
  if (result == 1) {
    order.destroy();
    return 1;
  }
  vector_3d at = object->getPosition();
  setMoveGoal(int32_t(object->partId), &at, object);
  moveOrders.running = int32_t(run);
  if (now) clearAttackOrders();
  uint32_t params = bit2 ? 0x101 : 0x100;
  if (pointsTheWay(this, now, origin, unitOrder)) params |= 0x1000;
  requestMovePath(selectionIndex, params, 0xc);
  moveOrders.goalTargetPos = object->getPosition();
  if (now && result == 0 && origin == 1) setGeneralTacOrder(order);
  order.destroy();
  return result;
}

namespace {

// Whether the unit may jump to goal: within its jump range (a NaN distance may: `test ah, 0x41`), and for a mech
// (class 2) onto a cell it can stand in (ScenarioMap::cellPassable's test, inline in the original).
bool canJumpTo(Mover* unit, vector_3d goal) {
  const float range = unit->getJumpRange(nullptr, nullptr);
  if (unit->distanceFrom(goal) > range) return false;
  return unit->objectClass != 2 || GameMap->cellPassable(goal) != 0;
}

}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006a8d40 ?orderJumpToPoint@MechWarrior@@QAEJHHJVvector_3d@@J@Z (MechWarrior::orderJumpToPoint)
// Code 4. Out of reach: nothing, 1. FIX (A): no unit, nothing (the original read through 0).
int32_t MechWarrior::orderJumpToPoint(int32_t unitOrder, int32_t now, int32_t origin, vector_3d goal,
                                      int32_t selectionIndex) {
  if (vehicle == nullptr || !canJumpTo(vehicle, goal)) return 1;
  TacticalOrder order = newOrder(origin, 4, unitOrder);
  order.field124 = selectionIndex;
  order.wayPoints[0] = goal;
  const int32_t result = orderStatus(order, this);
  if (result != 1 && now) {
    clearMoveOrders();
    clearAttackOrders();
    if (result == 0 && origin == 1) setGeneralTacOrder(order);
  }
  order.destroy();
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006a8f80 ?orderJumpToObject@MechWarrior@@QAEJHHJPAVGameObject@@J@Z
// (MechWarrior::orderJumpToObject)
// Code 4, to the object's place. Not onto a unit or building of its own team (classes 2, 3, 4 and 8). FIX (A): no
// unit, nothing (the original read through 0).
int32_t MechWarrior::orderJumpToObject(int32_t unitOrder, int32_t now, int32_t origin, GameObject* object,
                                       int32_t selectionIndex) {
  const vector_3d goal = object->getPosition();
  if (vehicle == nullptr) return 1;
  const int32_t kind = object->objectClass;
  if ((kind == 2 || kind == 3 || kind == 4 || kind == 8) && object->getTeam() == vehicle->getTeam()) return 1;
  if (!canJumpTo(vehicle, goal)) return 1;
  TacticalOrder order = newOrder(origin, 4, unitOrder);
  order.field124 = selectionIndex;
  order.wayPoints[0] = goal;
  order.target = object;
  const int32_t result = orderStatus(order, this);
  if (result != 1 && now) {
    clearMoveOrders();
    clearAttackOrders();
    if (result == 0 && origin == 1) setGeneralTacOrder(order);
  }
  order.destroy();
  return 1;
}

namespace {

// The way path over the order's +0x1c to +0xe8 (its count, its +0x04, its points and their flags), whole.
void copyWayPath(TacticalOrder& order, const _WayPath* way) {
  static_assert(offsetof(TacticalOrder, fielde8) - offsetof(TacticalOrder, field1c) == sizeof(_WayPath), "way");
  std::memcpy(&order.field1c, way, sizeof(_WayPath));
}

}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006a9220 ?orderTraversePath@MechWarrior@@QAEJHHJPAU_WayPath@@K@Z
// (MechWarrior::orderTraversePath)
// Code 6, along the way path from its first point. The flag 8: +0xf0.
int32_t MechWarrior::orderTraversePath(int32_t unitOrder, int32_t now, int32_t origin, _WayPath* way,
                                       uint32_t flags) {
  TacticalOrder order = newOrder(origin, 6, unitOrder);
  copyWayPath(order, way);
  order.fieldf0 = int32_t((flags >> 3) & 1);
  const int32_t result = orderStatus(order, this);
  if (result == 1) {
    order.destroy();
    return 1;
  }
  vector_3d first = order.wayPoints[0];
  setMoveGoal(0, &first, nullptr);
  setMoveWayPath(way, 0);
  if (now) clearAttackOrders();
  requestMovePath(-1, 0x101, 0xd);
  if (now && result == 0 && origin == 1) setGeneralTacOrder(order);
  order.destroy();
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006a9420 ?orderPatrolPath@MechWarrior@@QAEJHHJPAU_WayPath@@@Z (MechWarrior::orderPatrolPath)
// Code 7: orderTraversePath's, round and round (setMoveWayPath's patrol).
int32_t MechWarrior::orderPatrolPath(int32_t unitOrder, int32_t now, int32_t origin, _WayPath* way) {
  TacticalOrder order = newOrder(origin, 7, unitOrder);
  copyWayPath(order, way);
  const int32_t result = orderStatus(order, this);
  if (result == 1) {
    order.destroy();
    return 1;
  }
  vector_3d first = order.wayPoints[0];
  setMoveGoal(0, &first, nullptr);
  setMoveWayPath(way, 1);
  if (now) clearAttackOrders();
  requestMovePath(-1, 0x101, 0xe);
  if (now && result == 0 && origin == 1) setGeneralTacOrder(order);
  order.destroy();
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006a9610 ?orderPowerUp@MechWarrior@@QAEJHJ@Z (MechWarrior::orderPowerUp)
// Code 0xc, only for a unit shut down (status 5): it starts up when it can. A player's order is kept as the general
// order, an alarm's (origin 2: Mover::setAwake's) as the alarm order at priority 255. FIX (A): no unit, nothing (the
// original read its status through 0 before its own check).
int32_t MechWarrior::orderPowerUp(int32_t unitOrder, int32_t origin) {
  Mover* unit = vehicle;
  if (unit == nullptr || int8_t(unit->status) != 5) return 1;
  TacticalOrder order = newOrder(origin, 0xc, unitOrder);
  const int32_t result = orderStatus(order, this);
  if (result == 1) {
    order.destroy();
    return 1;
  }
  clearMoveOrders();
  clearAttackOrders();
  if (unit->canPowerUp()) unit->startUp();
  if (origin == 1) {
    setGeneralTacOrder(order);
  } else if (origin == 2) {
    setAlarmTacOrder(order, 0xff);
  }
  order.destroy();
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006a97f0 ?orderPowerDown@MechWarrior@@QAEJHJ@Z (MechWarrior::orderPowerDown)
// Code 0xd, for a unit not already shut down or shutting down (status 5 or 4). FIX (A): no unit, nothing (the
// original read its status through 0).
int32_t MechWarrior::orderPowerDown(int32_t unitOrder, int32_t origin) {
  Mover* unit = vehicle;
  if (unit == nullptr || int8_t(unit->status) == 5 || int8_t(unit->status) == 4) return 1;
  TacticalOrder order = newOrder(origin, 0xd, unitOrder);
  const int32_t result = orderStatus(order, this);
  if (result == 1) {
    order.destroy();
    return 1;
  }
  clearMoveOrders();
  clearAttackOrders();
  unit->shutDown();
  if (origin == 1) setGeneralTacOrder(order);
  order.destroy();
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006a9990 ?orderUseSpeed@MechWarrior@@QAEJM@Z (MechWarrior::orderUseSpeed)
// The move speed, and the unit's sprite state and percent for it (Mover::calcSpriteSpeed). FIX (A): no unit, the
// speed only (the original called through 0).
int32_t MechWarrior::orderUseSpeed(float speed) {
  moveOrders.moveSpeedVelocity = speed;
  if (vehicle == nullptr) return 1;
  int32_t state = 0, percent = 0;
  std::memcpy(&state, &speed, 4);  // (the original's slot for it is the speed's own)
  vehicle->calcSpriteSpeed(speed, 0, state, percent);
  moveOrders.spriteState = int8_t(state);
  moveOrders.spritePercent = int8_t(percent);
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006a9a10 ?orderAttackObject@MechWarrior@@QAEJHJPAVGameObject@@JJJJK@Z
// (MechWarrior::orderAttackObject)
// Code 0x10. The flags: 0x10 pursue it (orderMoveToObject, its flag 4 added), 0x20 keep it while disabled. Method 2
// (ramming) needs no weapons and fires at range -3. No target, or no weapons: the attack cleared, 1. Otherwise 0, and
// the debug window's lines.
int32_t MechWarrior::orderAttackObject(int32_t unitOrder, int32_t origin, GameObject* target, int32_t type,
                                       int32_t method, int32_t range, int32_t word, uint32_t flags) {
  const uint32_t pursue = (flags >> 4) & 1, keep = (flags >> 5) & 1;
  const int32_t typeThree = type == 3;
  // FIX (A): no unit counts as no weapons (the original read its weapons through 0).
  if (target == nullptr || ((vehicle == nullptr || vehicle->numWeapons == 0) && method != 2)) {
    clearAttackOrders();
    return 1;
  }
  TacticalOrder order = newOrder(origin, 0x10, unitOrder);
  order.target = target;
  order.fieldf8 = type;
  order.attackKind = method;
  order.field104 = word;
  if (method == 2) range = -3;
  order.attackRange = range;
  order.field108 = int32_t(pursue);
  order.field10c = int32_t(keep);
  const int32_t result = orderStatus(order, this);
  if (result == 1) {
    order.destroy();
    return 1;
  }
  orderUseFireRange(range);
  if (pursue) {
    orderMoveToObject(unitOrder, 0, origin, target, -1, flags | 4);
  } else {
    clearMoveOrders();
  }
  attackOrders.type = type;
  setAttackTarget(target);
  attackOrders.pursue = int32_t(pursue);
  attackOrders.field1c = word;
  field1e0c = 1;
  setLastTarget(target, int32_t(keep), typeThree);
  if (origin == 1) setGeneralTacOrder(order);
  printRanges(this);
  order.destroy();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006a9d90 ?orderAttackPoint@MechWarrior@@QAEJHJVvector_3d@@JJJK@Z
// (MechWarrior::orderAttackPoint)
// Code 0x11, at a point (+0x110): no target. The flag 0x10: move there (orderMoveToPoint). 0, and the debug lines.
int32_t MechWarrior::orderAttackPoint(int32_t unitOrder, int32_t origin, vector_3d point, int32_t type,
                                      int32_t method, int32_t range, uint32_t flags) {
  const uint32_t pursue = (flags >> 4) & 1;
  TacticalOrder order = newOrder(origin, 0x11, unitOrder);
  order.fieldf8 = type;
  order.attackKind = method;
  order.attackRange = range;
  order.field110 = point;
  order.field108 = int32_t(pursue);
  const int32_t result = orderStatus(order, this);
  if (result == 1) {
    order.destroy();
    return 1;
  }
  orderUseFireRange(range);
  if (pursue) {
    orderMoveToPoint(unitOrder, 0, origin, point, -1, flags);
  } else {
    clearMoveOrders();
  }
  attackOrders.type = type;
  setAttackTarget(nullptr);
  setAttackTargetPoint(point);
  attackOrders.field1c = -1;
  attackOrders.pursue = int32_t(pursue);
  field1e0c = 1;
  setLastTarget(nullptr, 0, 0);
  if (origin == 1) setGeneralTacOrder(order);
  printRanges(this);
  order.destroy();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006aa100 ?orderWithdraw@MechWarrior@@QAEJHJVvector_3d@@@Z (MechWarrior::orderWithdraw)
// Code 0x13 (status isn't asked): a run to calcWithdrawGoal(1000) off the map, which the unit may leave
// (checkMapEdge); goal is only kept in the order. orderMoveToPoint's answer. FIX (A): no unit, its assert and 1,
// nothing else (the original's calcWithdrawGoal read the unit through 0 before it got there).
int32_t MechWarrior::orderWithdraw(int32_t unitOrder, int32_t origin, vector_3d goal) {
  if (vehicle == nullptr) {
    Assert(false, 0, " orderWithdraw:Warrior has no Vehicle ", nullptr);
    return 1;
  }
  TacticalOrder order = newOrder(origin, 0x13, unitOrder);
  order.wayPoints[0] = goal;
  const vector_3d away = calcWithdrawGoal(1000.0f);
  const int32_t result = orderMoveToPoint(unitOrder, 1, origin, away, -1, 1);
  Assert(vehicle != nullptr, 0, " orderWithdraw:Warrior has no Vehicle ", nullptr);
  vehicle->checkMapEdge = 1;
  if (origin == 1) setGeneralTacOrder(order);
  curTacOrder.code = 0x13;
  order.destroy();
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006aa2e0 ?orderEject@MechWarrior@@QAEJHHJ@Z (MechWarrior::orderEject)
// Code 0xf (status isn't asked): the unit's handleEjection. Quirk (kept): orderWithdraw's assert text. FIX (A): no
// unit, after the assert, nothing (the original called through 0).
int32_t MechWarrior::orderEject(int32_t unitOrder, int32_t /*unused*/, int32_t origin) {
  TacticalOrder order = newOrder(origin, 0xf, unitOrder);
  Assert(vehicle != nullptr, 0, " orderWithdraw:Warrior has no Vehicle ", nullptr);
  if (vehicle != nullptr) vehicle->handleEjection();
  if (origin == 1) setGeneralTacOrder(order);
  order.destroy();
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006aa4a0 ?orderRefit@MechWarrior@@QAEJJPAVGameObject@@K@Z (MechWarrior::orderRefit)
int32_t MechWarrior::orderRefit(int32_t origin, GameObject* bay, uint32_t flags) {
  if (bay == nullptr || bay->objectClass != 2) return 1;
  TacticalOrder order = newOrder(origin, 0x16, 0);
  order.target = bay;
  order.field124 = -1;
  order.fieldd8 = int32_t(flags & 1);
  order.fielde8 = 1;
  order.fieldec = 0;
  if (origin == 1) setGeneralTacOrder(order);
  order.destroy();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006aa630 ?orderGetFixed@MechWarrior@@QAEJJPAVGameObject@@K@Z (MechWarrior::orderGetFixed)
// FIX (A): no unit, refused (the original reads its class through 0).
int32_t MechWarrior::orderGetFixed(int32_t origin, GameObject* bay, uint32_t flags) {
  if (bay == nullptr || vehicle == nullptr) return 1;
  if (bay->objectClass != 0x1b && !(bay->getRefitPoints() > 0.0f)) return 1;
  const int32_t bayWord = bay->objectClass == 0x1b ? static_cast<TreeBuilding*>(bay)->mechBay  // +0x130
                                                    : (static_cast<Mover*>(bay)->ecm != nullptr ? 2 : 0);
  if (vehicle->objectClass == 2 && bayWord == 0) return 1;
  if (vehicle->objectClass == 3 && bayWord == 1) return 1;
  TacticalOrder order = newOrder(origin, 0x17, 0);
  order.target = bay;
  order.field124 = -1;
  order.fieldd8 = int32_t(flags & 1);
  order.fielde8 = 1;
  order.fieldec = 0;
  if (origin == 1) setGeneralTacOrder(order);
  order.destroy();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006aa800 ?orderLoadIntoCarrier@MechWarrior@@QAEJJPAVGameObject@@K@Z
// (MechWarrior::orderLoadIntoCarrier)
// FIX (A): no unit, refused (the original reads its class through 0).
int32_t MechWarrior::orderLoadIntoCarrier(int32_t origin, GameObject* carrier, uint32_t flags) {
  if (vehicle == nullptr || vehicle->objectClass != 4 || carrier == nullptr || carrier->objectClass != 3 ||
      static_cast<GroundVehicle*>(carrier)->canCarry == 0)
    return 1;
  TacticalOrder order = newOrder(origin, 0x18, 0);
  order.target = carrier;
  order.field124 = -1;
  order.fieldd8 = int32_t(flags & 1);
  order.fielde8 = 1;
  order.fieldec = 0;
  if (origin == 1) setGeneralTacOrder(order);
  order.destroy();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006aa9a0 ?orderDeployElementals@MechWarrior@@QAEJJK@Z (MechWarrior::orderDeployElementals)
// FIX (A): no unit, refused (the original reads its class through 0).
int32_t MechWarrior::orderDeployElementals(int32_t origin, uint32_t flags) {
  if (vehicle == nullptr || vehicle->objectClass != 3 || static_cast<GroundVehicle*>(vehicle)->canCarry == 0) return 1;
  TacticalOrder order = newOrder(origin, 0x19, 0);
  order.fieldd8 = int32_t(flags & 1);
  order.fieldec = 0;
  if (origin == 1) setGeneralTacOrder(order);
  order.destroy();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006aab20 ?orderCapture@MechWarrior@@QAEJJPAVGameObject@@K@Z (MechWarrior::orderCapture)
// Quirk (kept): refused when the target answers isCaptureable (docs/pilots.md).
int32_t MechWarrior::orderCapture(int32_t origin, GameObject* target, uint32_t flags) {
  if (target == nullptr || target->isCaptureable() != 0 || alignment == target->getAlignment() ||
      target->getCaptureBlocker(alignment) != nullptr)
    return 1;
  TacticalOrder order = newOrder(origin, 0x15, 0);
  order.target = target;
  order.field124 = -1;
  order.fieldd8 = int32_t(flags & 1);
  order.fielde8 = 1;
  order.fieldec = 0;
  if (origin == 1) setGeneralTacOrder(order);
  order.destroy();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006aa450 ?orderUseFireRange@MechWarrior@@QAEJJ@Z (MechWarrior::orderUseFireRange)
// The range it keeps (+0x1e14): the unit's getFireRange for the range code. FIX (A): no unit, unchanged (the
// original called through 0).
int32_t MechWarrior::orderUseFireRange(int32_t range) {
  if (vehicle != nullptr) field1e14 = vehicle->getFireRange(range);
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006aa480 ?orderUseFireOdds@MechWarrior@@QAEJJ@Z (MechWarrior::orderUseFireOdds)
// The odds it fires at (+0x1e18), from FireOddsTable. FIX (A): an index outside its 5, unchanged (the original read
// past the table).
int32_t MechWarrior::orderUseFireOdds(int32_t odds) {
  if (odds >= 0 && odds < 5) field1e18 = FireOddsTable[odds];
  return 1;
}

// --- MechWarriorManager -----------------------------------------------------------------------------------------

// MCX.EXE 2.99.7.2601 @ 0x006ab610 ?init@MechWarriorManager@@QAEXJ@Z (MechWarriorManager::init)
// The list in systemHeap is the original's (4-byte entries, each pilot's block); the port keeps the pilots beside it.
void MechWarriorManager::init(int32_t count) {
  warriorBlocks = static_cast<uint32_t*>(heapAlloc(size_t(uint32_t(count) * 4u)));
  if (warriorBlocks == nullptr) Fatal(0, " No RAM for MechWarrior Manager ");
  numWarriors = count;
  delete[] warriorList;
  warriorList = nullptr;
  // FIX (A): no list (no room), an empty one (the original went on to clear count entries at address 0).
  if (warriorBlocks == nullptr) {
    numWarriors = 0;
    return;
  }
  warriorList = new MechWarrior*[size_t(count > 0 ? count : 0)]();
  for (int32_t i = 0; i < count; ++i) warriorBlocks[i] = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ab660 ?set@MechWarriorManager@@QAEXJPAVMechWarrior@@@Z (MechWarriorManager::set)
// FIX (A): an index outside the list does nothing (the original wrote past it).
void MechWarriorManager::set(int32_t index, MechWarrior* warrior) {
  if (index < 0 || index >= numWarriors) return;
  warriorList[index] = warrior;
  warriorBlocks[index] = heapObjectAddress(systemHeap, warrior);
}

// MCX.EXE 2.99.7.2601 @ 0x006ab560 ?destroy@MechWarriorManager@@QAEXXZ (MechWarriorManager::destroy)
void MechWarriorManager::destroy() {
  for (int32_t i = 0; i < numWarriors; ++i) {
    MechWarrior* w = warriorList[i];
    if (w == nullptr) continue;
    w->destroy();
    w->curTacOrder.destroy();
    w->lastTacOrder.destroy();
    for (int32_t k = 2; k >= 0; --k) w->tacOrder[k].destroy();
    MechWarrior::operator delete(w);
    warriorList[i] = nullptr;
    warriorBlocks[i] = 0;
  }
  heapFree(warriorBlocks);
  warriorBlocks = nullptr;
  delete[] warriorList;
  warriorList = nullptr;
  numWarriors = 0;
}
