// FIX (A): docs/fixes.md (installGameHooks): the game built-ins' hooks (ablgame.h) answered by the real classes, installed
// by the program's start (installHonorB) so a mission's scripts and pilots read the real movers, groups and scenario.
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "Object/comndr.h"
#include "Object/elemntl.h"
#include "Object/gvehicl.h"
#include "Object/group.h"
#include "Object/mech.h"
#include "Object/mover.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "abl/ablgame.h"
#include "gui/events.h"
#include "mission/scenario.h"
#include "sprite/mactor.h"

namespace {

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"
// The original's runs of plain data between its pointers are the port's, byte for byte (the port's pointers are
// wider, so each run starts at its own member): the same layout as tests/probe_warrior.cpp's.
#define RUN(from, last, a, b) static_assert(offsetof(MechWarrior, last) - offsetof(MechWarrior, from) == (b) - (a))
RUN(field18, notMineYet, 0x018, 0x05c);
RUN(alignment, field468, 0x068, 0x468);
RUN(moveOrders.time, moveOrders.goalKind, 0xd90, 0xda4);
RUN(moveOrders.goalTargetPos, moveOrders.pad_1daa, 0xdac, 0x1daa);
#undef RUN

struct Run {
  int32_t off;
  int32_t len;
  bool pointer;
  void* (*at)(MechWarrior*);
};
#define DATA(a, b, member) Run{a, (b) - (a), false, [](MechWarrior* p) -> void* { return &p->member; }}
#define PTR(a, member) Run{a, 4, true, [](MechWarrior* p) -> void* { return &p->member; }}
// The fields the built-ins reach by offset: id and wounds (+0x18, +0x2c), the vehicle (+0x64), the last orders' time
// (+0x124), the attack radius and memory cells (+0x2bc, +0x2c0 on), the move goal (+0xda4, +0xdc8) and the radio.
const Run kPilotRuns[] = {
    DATA(0x018, 0x060, field18), PTR(0x064, vehicle),         DATA(0x068, 0x46c, alignment),
    DATA(0xd90, 0xda8, moveOrders.time), DATA(0xdac, 0x1dac, moveOrders.goalTargetPos), PTR(0x1e4c, radio),
};
#undef DATA
#undef PTR
#pragma clang diagnostic pop

void* pilotFieldReal(MechWarrior* pilot, int32_t offset) {
  for (const Run& r : kPilotRuns) {
    if (offset < r.off || offset >= r.off + r.len) continue;
    if (r.pointer) return offset == r.off ? r.at(pilot) : nullptr;
    return static_cast<char*>(r.at(pilot)) + (offset - r.off);
  }
  if (offset == 0xda4) return &pilot->moveOrders.goalKind;
  return nullptr;
}

// TacticalOrder::status code 5 (0x006c6d8f): the unit's jump word at +0x8b4 set and its appearance's +0xec clear.
// FIX (A): docs/fixes.md (WarriorHooks::jumpLanded): +0xec of a ground vehicle's, a turret's or an elemental's appearance and
// +0x8b4 of any other class lie past the object (the heap's next block): read as 0; no appearance reads as 0 too.
int32_t jumpLandedReal(Mover* vehicle) {
  int32_t word = 0;
  switch (vehicle->objectClass) {
    case 2: word = static_cast<BattleMech*>(vehicle)->jumping; break;                  // +0x8b4
    case 3: word = static_cast<GroundVehicle*>(vehicle)->field8b4; break;               // +0x8b4
    case 4: std::memcpy(&word, &static_cast<Elemental*>(vehicle)->jumpGoal.z, 4); break;  // +0x8b4 (jumpGoal +0x8ac)
    default: break;
  }
  if (word == 0 || vehicle->appearance == nullptr) return 0;
  const int32_t appearanceWord = vehicle->objectClass == 2 ? static_cast<MechActor*>(vehicle->appearance)->jumping : 0;
  return appearanceWord == 0 ? 1 : 0;
}

MoverGroup* commanderGroup(int32_t commander, int32_t group) {
  if (commander < 0 || commander >= MAX_COMMANDERS || CommanderTable[commander] == nullptr) return nullptr;
  return CommanderTable[commander]->getGroup(group);
}

}  // namespace

void installGameHooks() {
  ablGameState.actualTime = [] {
    return events.actualTime;
  };
  AblGameHooks& h = ablGameHooks;
  h.networkGame = [] { return events.MPlayer != nullptr ? 1 : 0; };
  h.groupMovers = [](int32_t commander, int32_t group, GameObject** list) -> int32_t {
    MoverGroup* g = commanderGroup(commander, group);
    return g != nullptr ? g->getMovers(list) : 0;
  };
  h.groupStatusCount = [](int32_t commander, int32_t group, AblAddr counts) {
    MoverGroup* g = commanderGroup(commander, group);
    if (g == nullptr) return;
    int32_t values[9] = {};
    bool inMemory[9];
    for (int32_t i = 0; i < 9; i++) {  // FIX (A): only counts in ABL's memory; docs/fixes.md
      inMemory[i] = ablIsMemory(counts + 4u * static_cast<uint32_t>(i), 4);
      if (inMemory[i]) values[i] = ablGet32(counts + 4u * static_cast<uint32_t>(i));
    }
    g->statusCount(values);
    for (int32_t i = 0; i < 9; i++)
      if (inMemory[i]) ablPut32(counts + 4u * static_cast<uint32_t>(i), values[i]);
  };
  h.moverGroupMovers = [](GameObject* mover, GameObject** list) -> int32_t {
    MoverGroup* g = static_cast<Mover*>(mover)->group;  // +0x188
    return g != nullptr ? g->getMovers(list) : -1;
  };
  h.pilotStatus = [](MechWarrior* pilot) { return pilot->field34; };
  h.pilotField = pilotFieldReal;
  h.attackerInfo = [](MechWarrior* pilot, uint32_t id) {
    return reinterpret_cast<AttackerRecStandIn*>(pilot->getAttackerInfo(id));  // same layout: id, then the time
  };
  h.attackers = [](MechWarrior* pilot, AblAddr list, float seconds) -> int32_t {
    uint32_t ids[50];
    const int32_t found = pilot->getAttackers(ids, seconds);
    for (int32_t i = 0; i < found; i++)  // FIX (A): only into ABL's memory; docs/fixes.md (MechWarrior::getAttackers)
      if (ablIsMemory(list + 4u * static_cast<uint32_t>(i), 4)) ablPut32(list + 4u * static_cast<uint32_t>(i), ids[i]);
    return found;
  };
  h.needsRefit = [](GameObject* mover, int32_t arg) { return static_cast<Mover*>(mover)->needsRefit(arg); };
  h.fireRangeWord = []() -> int32_t {
    int32_t bits = 0;
    if (events.scenario != nullptr) std::memcpy(&bits, &events.scenario->maxWeaponRange, sizeof bits);  // +0x280
    return bits;
  };
  h.createScenarioObject = [](int32_t part) {
    if (events.scenario != nullptr) events.scenario->createScenarioObject(part);
  };
  h.setObjectiveTimer = [](int32_t o, float ms) { return events.scenario->setObjectiveTimer(o, ms); };
  h.checkObjectiveTimer = [](int32_t o) { return events.scenario->checkObjectiveTimer(o); };
  h.setObjectiveStatus = [](int32_t o, uint32_t s) { return events.scenario->setObjectiveStatus(o, s); };
  h.checkObjectiveStatus = [](int32_t o) { return events.scenario->checkObjectiveStatus(o); };
  h.setObjectiveType = [](int32_t o, uint32_t t) { return events.scenario->setObjectiveType(o, t); };
  h.checkObjectiveType = [](int32_t o) { return events.scenario->checkObjectiveType(o); };
  h.setObjectivePos = [](int32_t o, float x, float y, float z) { events.scenario->setObjectivePos(o, x, y, z); };
  warriorHooks.jumpLanded = jumpLandedReal;
  teamHooks.pilotState = [](MechWarrior* pilot) { return pilot->field34; };
  teamHooks.disable = [](GameObject* mover, int32_t reason) { static_cast<Mover*>(mover)->disable(reason); };
  contactHooks.sensorRangeIndex = [](GameObject* mover) { return static_cast<Mover*>(mover)->getSpeedState(); };
}
