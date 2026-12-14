// The probe's pilots (MC1-96): MechWarrior made in systemHeap, its fields set and read in the original's layout
// (0x1e5c bytes), its functions called by number, and the hooks to its parts 2 and 3 logged. For
// tests/differential/warrior.py (test_mover, test_mover_paths, test_move, test_warrior).
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "netplayer.h"
#include "gui/events.h"
#include "network/multplyr.h"
#include "Lib/Heap.h"
#include "Sound/radio.h"
#include "Sound/soundsys.h"
#include "abl/ablgame.h"
#include "abl/ablgen.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "gui/aobject.h"
#include "Object/warrior.h"
#include "iface/iface.h"
#include "ai/move.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

extern "C" void probe_go_log_entry(const uint64_t* words, int32_t n);

// probe_mover.cpp's
extern bool probeIfaceWarriorLog;
void probeIfaceCalled(uint32_t address, int32_t partId, int32_t groupId, int32_t awake, int32_t arg);

namespace {

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"
// The original's runs of plain data between its pointers are the port's, byte for byte (the port's pointers are
// wider, so each run starts at its own member).
#define RUN(from, last, a, b) static_assert(offsetof(MechWarrior, last) - offsetof(MechWarrior, from) == (b) - (a))
RUN(field18, notMineYet, 0x018, 0x05c);
RUN(alignment, field468, 0x068, 0x468);
RUN(curTacOrder.id, curTacOrder.field110, 0x94c, 0xa5c);
RUN(curTacOrder.field120, curTacOrder.field134, 0xa6c, 0xa80);
RUN(alarms, fieldd80, 0xa84, 0xd80);
RUN(fieldd88, fieldd8c, 0xd88, 0xd8c);
RUN(moveOrders.time, moveOrders.goalKind, 0xd90, 0xda4);
RUN(moveOrders.goalTargetPos, moveOrders.pad_1daa, 0xdac, 0x1daa);
RUN(moveOrders.rerouteTime, moveOrders.running, 0x1db4, 0x1dd0);
RUN(attackOrders.issuedAt, attackOrders.type, 0x1dd4, 0x1ddc);
RUN(attackOrders.targetPoint, field1e24, 0x1de4, 0x1e24);
RUN(targetSetTime, field1e3c, 0x1e2c, 0x1e3c);
RUN(oldPilot, field1e58, 0x1e50, 0x1e58);
#undef RUN
#pragma clang diagnostic pop

constexpr int32_t SIZE = 0x1e5c;
static_assert(sizeof(GlobalPathStep) == 0x30, "a long-range step is copied whole");

// A run of the original's layout: its offset and length (4 for a pointer), and where it starts in the port's.
struct Run {
  int32_t off;
  int32_t len;
  bool pointer;
  void* (*at)(MechWarrior*);
};
#define DATA(a, b, member) Run{a, (b) - (a), false, [](MechWarrior* p) -> void* { return &p->member; }}
#define PTR(a, member) Run{a, 4, true, [](MechWarrior* p) -> void* { return &p->member; }}
#define ORDER(base, t)                                                                               \
  DATA(base, (base) + 0x11c, t.id), PTR((base) + 0x11c, t.target), DATA((base) + 0x120, (base) + 0x138, t.field120)
const Run RUNS[] = {
    PTR(0x000, name), PTR(0x004, callsign), PTR(0x008, picture), PTR(0x00c, pilotVideo), PTR(0x010, pilotAudio),
    PTR(0x014, brainName), DATA(0x018, 0x060, field18), PTR(0x060, team), PTR(0x064, vehicle),
    DATA(0x068, 0x46c, alignment), ORDER(0x46c, tacOrder[0]), ORDER(0x5a4, tacOrder[1]), ORDER(0x6dc, tacOrder[2]),
    ORDER(0x814, lastTacOrder), ORDER(0x94c, curTacOrder), DATA(0xa84, 0xd84, alarms), PTR(0xd84, queuedOrders),
    DATA(0xd88, 0xd90, fieldd88),
    DATA(0xd90, 0xda8, moveOrders.time), PTR(0xda8, moveOrders.goalTarget),
    DATA(0xdac, 0x1dac, moveOrders.goalTargetPos), PTR(0x1dac, moveOrders.movePath[0]),
    PTR(0x1db0, moveOrders.movePath[1]), DATA(0x1db4, 0x1dd4, moveOrders.rerouteTime),
    DATA(0x1dd4, 0x1de0, attackOrders.issuedAt), PTR(0x1de0, attackOrders.target),
    DATA(0x1de4, 0x1e28, attackOrders.targetPoint), PTR(0x1e28, targetObject), DATA(0x1e2c, 0x1e40, targetSetTime),
    PTR(0x1e40, queuedRequest), DATA(0x1e44, 0x1e48, debugFlag), PTR(0x1e48, statusWindow),
    PTR(0x1e4c, radio), DATA(0x1e50, 0x1e5c, oldPilot),
};
#undef DATA
#undef PTR
#undef ORDER

uint64_t w(const void* p) { return reinterpret_cast<uint64_t>(p); }
uint64_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
float fl(uint64_t v) {
  float f;
  const uint32_t u = uint32_t(v);
  std::memcpy(&f, &u, 4);
  return f;
}
void log(std::initializer_list<uint64_t> words) {
  std::vector<uint64_t> v(words);
  probe_go_log_entry(v.data(), int32_t(v.size()));
}

// The test's answers for the hooks that answer: the network game's flags and movers, a unit's jump landed.
int32_t multiplayer = 0, server = 0;
int32_t jumpAnswer = 0;
GameObject* carrierAnswer = nullptr;
// MPlayer's mover tables as the original lays them out, a pointer each from its +0x64: the roster's (+0x64, by
// index) and the commanders' (+0xc4, 12 each) overlap, as in the original's memory (the test's fake MPlayer).
std::vector<Mover*> mplayerSlots;
TacticalOrder* order(MechWarrior* p, uint64_t k) {
  TacticalOrder* orders[5] = {&p->tacOrder[0], &p->tacOrder[1], &p->tacOrder[2], &p->lastTacOrder, &p->curTacOrder};
  return orders[k];
}

Mover* slotAt(int64_t k) { return k >= 0 && uint64_t(k) < mplayerSlots.size() ? mplayerSlots[size_t(k)] : nullptr; }

}  // namespace

// ---- Made and let go

// A pilot as `new MechWarrior` makes it (its block in systemHeap), not yet init'd.
PROBE MechWarrior* probe_mw_new() { return new MechWarrior; }
PROBE void probe_mw_delete(MechWarrior* p) { delete p; }
// Its block's 32-bit address in systemHeap.
PROBE uint32_t probe_mw_block(const MechWarrior* p) { return heapObjectAddress(systemHeap, p); }
PROBE int32_t probe_mw_size() { return SIZE; }
// The runs: offsets, lengths and pointer flags (the test's copy of the layout). The count.
PROBE int32_t probe_mw_layout(int32_t* offs, int32_t* lens, int32_t* pointers) {
  int32_t n = 0;
  for (const Run& r : RUNS) offs[n] = r.off, lens[n] = r.len, pointers[n] = r.pointer ? 1 : 0, ++n;
  return n;
}

// The pilot's image in the original's layout (SIZE bytes); its pointers apart, in the runs' order (21).
PROBE void probe_mw_set(MechWarrior* p, const uint8_t* img, const uint64_t* ptrs) {
  int32_t k = 0;
  for (const Run& r : RUNS) {
    if (r.pointer)
      std::memcpy(r.at(p), &ptrs[k++], sizeof(void*));
    else
      std::memcpy(r.at(p), img + r.off, size_t(r.len));
  }
}
PROBE void probe_mw_get(MechWarrior* p, uint8_t* img, uint64_t* ptrs) {
  std::memset(img, 0, SIZE);
  int32_t k = 0;
  for (const Run& r : RUNS) {
    if (r.pointer) {
      ptrs[k] = 0;
      std::memcpy(&ptrs[k++], r.at(p), sizeof(void*));
    } else {
      std::memcpy(img + r.off, r.at(p), size_t(r.len));
    }
  }
}

// Where the original's byte at an offset of the pilot's block lives in the port's pilot: a run's member (plus the
// offset into a plain run), or a pointer member at the start of its run; nullptr for anything else (MC1-106: the
// ABL built-ins reach a pilot's memory cells by the original's offsets).
PROBE void* probe_mw_field(MechWarrior* p, int32_t off) {
  for (const Run& r : RUNS) {
    if (off < r.off || off >= r.off + r.len) continue;
    if (r.pointer) return off == r.off ? r.at(p) : nullptr;
    return static_cast<char*>(r.at(p)) + (off - r.off);
  }
  return nullptr;
}

// ---- The functions, by number. a: the arguments (floats as their bits, pointers as the port's); out[0] the
// answer (a float's bits), out[1..3] a vector answered or written.
PROBE void probe_mw_call(MechWarrior* p, int32_t fn, const uint64_t* a, uint64_t* out) {
  out[0] = out[1] = out[2] = out[3] = 0;
  const auto vec = [&](int32_t i) { return vector_3d{fl(a[i]), fl(a[i + 1]), fl(a[i + 2])}; };
  const auto put = [&](const vector_3d& v) { out[1] = bits(v.x), out[2] = bits(v.y), out[3] = bits(v.z); };
  switch (fn) {
    case 0: p->lobotomy(); break;
    case 1: p->init(); break;
    case 2: out[0] = uint32_t(p->init(reinterpret_cast<FitIniFile*>(a[0]))); break;
    case 3: p->destroy(); break;
    case 4: out[0] = w(p->getGroup()); break;
    case 5: out[0] = w(p->getPoint()); break;
    case 6: out[0] = uint32_t(p->onHomeTeam()); break;
    case 7: out[0] = uint32_t(p->underHomeCommand()); break;
    case 8: p->setTeam(reinterpret_cast<Team*>(a[0])); break;
    case 9: p->setVehicle(reinterpret_cast<GameObject*>(a[0])); break;
    case 10: out[0] = uint32_t(p->getVehicleStatus()); break;
    case 11: {
      vector_3d v = vec(0);
      out[0] = uint32_t(p->isJumping(a[3] != 0 ? &v : nullptr));
      put(v);
      break;
    }
    case 12: p->clearMoveOrders(); break;
    case 13: {
      vector_3d v = vec(1);
      out[0] = uint32_t(p->setMoveGoal(int32_t(a[0]), a[5] != 0 ? &v : nullptr, reinterpret_cast<GameObject*>(a[4])));
      break;
    }
    case 14: p->pausePath(); break;
    case 15: p->resumePath(); break;
    case 16: p->rethinkPath(uint32_t(a[0])); break;
    case 17: out[0] = bits(float(p->getMoveDistanceLeft())); break;
    case 18: out[0] = w(p->getMovePath()); break;
    case 19: p->setMoveWayPath(reinterpret_cast<_WayPath*>(a[0]), int32_t(a[1])); break;
    case 20: p->addMoveWayPoint(vec(0), int32_t(a[3])); break;
    case 21: p->setMoveGlobalPath(reinterpret_cast<GlobalPathStep*>(a[0]), int32_t(a[1])); break;
    case 22: p->requestMovePath(int32_t(a[0]), uint32_t(a[1]), int32_t(a[2])); break;
    case 23: out[0] = uint32_t(p->calcMovePath(int32_t(a[0]), uint32_t(a[1]), int32_t(a[2]))); break;
    case 24: {
      vector_3d v = vec(0);
      out[0] = uint32_t(p->getNextWayPoint(v, int32_t(a[3])));
      put(v);
      break;
    }
    case 25: put(p->calcWithdrawGoal(fl(a[0]))); break;
    case 26: out[0] = uint32_t(p->movingOverBlownBridge()); break;
    case 27: p->setMoveSpeedType(int32_t(a[0])); break;
    case 28: p->setMoveSpeedVelocity(fl(a[0])); break;
    case 29: out[0] = w(p->getVehicle()); break;
    // Part 2a's (MC1-98). k: one of the pilot's orders (0..2 tacOrder, 3 lastTacOrder, 4 curTacOrder).
    case 30: out[0] = uint32_t(p->enableTacOrderQueue()); break;
    case 31: out[0] = uint32_t(p->peekQueuedTacOrder(order(p, a[0]))); break;
    case 32: p->clearTacOrderQueue(); break;
    case 33: p->clearCurTacOrder(int32_t(a[0]), int32_t(a[1])); break;
    case 34: p->setGeneralTacOrder(*order(p, a[0])); break;
    case 35: p->setAlarmTacOrder(*order(p, a[0]), int32_t(a[1])); break;
    case 36: out[0] = uint32_t(p->triggerAlarm(int32_t(a[0]), uint32_t(a[1]))); break;
    case 37: out[0] = uint32_t(p->handleAlarm(int32_t(a[0]), uint32_t(a[1]))); break;
    case 38: p->clearAlarm(int32_t(a[0])); break;
    case 39: out[0] = uint32_t(p->getAlarmTriggers(int32_t(a[0]), reinterpret_cast<uint32_t*>(a[1]))); break;
    case 40: out[0] = w(p->getLastTarget()); break;
    case 41: p->setLastTarget(reinterpret_cast<GameObject*>(a[0]), int32_t(a[1]), int32_t(a[2])); break;
    case 42: p->clearAttackOrders(); break;
    case 43: p->attackOrders.init(); break;
    case 44: p->calcRank(); break;
    case 45: p->radioMessage(int32_t(a[0]), int32_t(a[1])); break;
    case 46: out[0] = uint32_t(p->handleOwnVehicleIncapacitation(uint32_t(a[0]))); break;
    case 47: out[0] = uint32_t(p->handleOwnVehicleDestruction(uint32_t(a[0]))); break;
    case 48: out[0] = uint32_t(p->handleOwnVehicleWithdrawn()); break;
    // Part 2b's (MC1-99).
    case 49: out[0] = uint32_t(p->setAttackTarget(reinterpret_cast<GameObject*>(a[0]))); break;
    case 50: p->setAttackTargetPoint(vec(0)); break;
    case 51: out[0] = uint32_t(p->closeStatusWindow()); break;
    case 52: out[0] = uint32_t(p->orderWait(int32_t(a[0]), int32_t(a[1]), int32_t(a[2]), int32_t(a[3]))); break;
    case 53: out[0] = uint32_t(p->orderStop(int32_t(a[0]), int32_t(a[1]))); break;
    case 54:
      out[0] = uint32_t(p->orderMoveToPoint(int32_t(a[0]), int32_t(a[1]), int32_t(a[2]), vec(3), int32_t(a[6]),
                                            uint32_t(a[7])));
      break;
    case 55:
      out[0] = uint32_t(p->orderMoveToObject(int32_t(a[0]), int32_t(a[1]), int32_t(a[2]),
                                             reinterpret_cast<GameObject*>(a[3]), int32_t(a[4]), uint32_t(a[5])));
      break;
    case 56:
      out[0] = uint32_t(p->orderJumpToPoint(int32_t(a[0]), int32_t(a[1]), int32_t(a[2]), vec(3), int32_t(a[6])));
      break;
    case 57:
      out[0] = uint32_t(p->orderJumpToObject(int32_t(a[0]), int32_t(a[1]), int32_t(a[2]),
                                             reinterpret_cast<GameObject*>(a[3]), int32_t(a[4])));
      break;
    case 58:
      out[0] = uint32_t(p->orderTraversePath(int32_t(a[0]), int32_t(a[1]), int32_t(a[2]),
                                             reinterpret_cast<_WayPath*>(a[3]), uint32_t(a[4])));
      break;
    case 59:
      out[0] = uint32_t(p->orderPatrolPath(int32_t(a[0]), int32_t(a[1]), int32_t(a[2]),
                                           reinterpret_cast<_WayPath*>(a[3])));
      break;
    case 60: out[0] = uint32_t(p->orderPowerUp(int32_t(a[0]), int32_t(a[1]))); break;
    case 61: out[0] = uint32_t(p->orderPowerDown(int32_t(a[0]), int32_t(a[1]))); break;
    case 62: out[0] = uint32_t(p->orderUseSpeed(fl(a[0]))); break;
    case 63:
      out[0] = uint32_t(p->orderAttackObject(int32_t(a[0]), int32_t(a[1]), reinterpret_cast<GameObject*>(a[2]),
                                             int32_t(a[3]), int32_t(a[4]), int32_t(a[5]), int32_t(a[6]),
                                             uint32_t(a[7])));
      break;
    case 64:
      out[0] = uint32_t(p->orderAttackPoint(int32_t(a[0]), int32_t(a[1]), vec(2), int32_t(a[5]), int32_t(a[6]),
                                            int32_t(a[7]), uint32_t(a[8])));
      break;
    case 65: out[0] = uint32_t(p->orderWithdraw(int32_t(a[0]), int32_t(a[1]), vec(2))); break;
    case 66: out[0] = uint32_t(p->orderEject(int32_t(a[0]), int32_t(a[1]), int32_t(a[2]))); break;
    case 67: out[0] = uint32_t(p->orderUseFireRange(int32_t(a[0]))); break;
    case 68: out[0] = uint32_t(p->orderUseFireOdds(int32_t(a[0]))); break;
    case 73:
      out[0] = uint32_t(p->orderRefit(int32_t(a[0]), reinterpret_cast<GameObject*>(a[1]), uint32_t(a[2])));
      break;
    case 74:
      out[0] = uint32_t(p->orderGetFixed(int32_t(a[0]), reinterpret_cast<GameObject*>(a[1]), uint32_t(a[2])));
      break;
    case 75:
      out[0] = uint32_t(p->orderLoadIntoCarrier(int32_t(a[0]), reinterpret_cast<GameObject*>(a[1]), uint32_t(a[2])));
      break;
    case 76: out[0] = uint32_t(p->orderDeployElementals(int32_t(a[0]), uint32_t(a[1]))); break;
    case 77:
      out[0] = uint32_t(p->orderCapture(int32_t(a[0]), reinterpret_cast<GameObject*>(a[1]), uint32_t(a[2])));
      break;
    case 70: reinterpret_cast<Mover*>(a[0])->playMessage(int32_t(a[1]), int32_t(a[2])); break;
    // Part 2d's (MC1-104): checkAlarms; an alarm's own handler by the alarm's number (6 and 7 with the cause a[1]).
    case 71: out[0] = uint32_t(p->checkAlarms()); break;
    case 72: {
      static int32_t (MechWarrior::*const plain[NUM_ALARMS])() = {
          &MechWarrior::handleTargetOfWeaponFire, &MechWarrior::handleHitByWeaponFire,
          &MechWarrior::handleDamageTakenRate, &MechWarrior::handleUnitMateDeath,
          &MechWarrior::handleFriendlyVehicleCrippled, &MechWarrior::handleFriendlyVehicleDestruction, nullptr, nullptr,
          &MechWarrior::handleOwnVehicleWithdrawn, &MechWarrior::handleMoraleBreak, &MechWarrior::handleCollision,
          &MechWarrior::handleCollisionAlert, &MechWarrior::handleKilledTarget, &MechWarrior::handleUnitMateFiredWeapon,
          &MechWarrior::handlePlayerOrder, &MechWarrior::handleNoMovePath, &MechWarrior::handleGateClosing};
      const auto alarm = int32_t(a[0]);
      if (alarm == 6) out[0] = uint32_t(p->handleOwnVehicleIncapacitation(uint32_t(a[1])));
      else if (alarm == 7) out[0] = uint32_t(p->handleOwnVehicleDestruction(uint32_t(a[1])));
      else out[0] = uint32_t((p->*plain[alarm])());
      break;
    }
    case 69:
      out[0] = uint32_t(p->orderOrbitPoint(vec(0)));
      out[1] = uint32_t(orderOrbitObject(nullptr));
      out[2] = uint32_t(orderUseOrbitRange(0, 0.0f));
      break;
    // MC1-152's: the orders taken, queued and run, the brain, the actions.
    case 78: p->setCurTacOrder(*order(p, a[0])); break;
    case 79: p->setPlayerTacOrder(*order(p, a[0]), int32_t(a[1])); break;
    case 80: out[0] = uint32_t(p->removeQueuedTacOrder(order(p, a[0]))); break;
    case 81: p->executeTacOrderQueue(); break;
    case 82: out[0] = uint32_t(p->runBrain()); break;
    case 83: p->updateActions(); break;
    case 84: order(p, a[0])->copyAttackParams(*order(p, a[1])); break;
    case 85:  // Duh a[0] for the call, 0 after; the clock a[1]
      events.Duh = int32_t(a[0]);
      events.scenarioTime = fl(a[1]);
      out[0] = uint32_t(p->mainDecisionTree());
      events.Duh = 0;
      break;
    case 87: out[0] = uint32_t(p->getAggressiveness(int32_t(a[0]))); break;
    case 88:  // the clock a[0], then updateActions
      events.scenarioTime = fl(a[0]);
      p->updateActions();
      break;
    case 86: {  // the target a[0], the point a[2..4] given when a[1]: the status into +0x3dc
      vector_3d v = vec(2);
      out[0] = uint32_t(p->calcWeaponsStatus(reinterpret_cast<GameObject*>(a[0]), reinterpret_cast<int32_t*>(p->field3dc),
                                             a[1] != 0 ? &v : nullptr));
      break;
    }
    default: break;
  }
}
// vectorOffset(from, to, reverse).
PROBE void probe_mw_vector_offset(const float* from, const float* to, int32_t reverse, float* out) {
  const vector_3d v = vectorOffset({from[0], from[1], from[2]}, {to[0], to[1], to[2]}, reverse);
  out[0] = v.x, out[1] = v.y, out[2] = v.z;
}
// A tactical order's functions on order k (0..2 tacOrder, 3 lastTacOrder, 4 curTacOrder): 0 init(), 1 init(origin,
// code, unitOrder), 2 getWayPoint(i), 3 setWayPoint(i, v), 4 isMoveOrder, 5 isWayPathOrder, 6 copied (the copy
// constructor) into order a[0], 7 destroy; part 2a's (MC1-98): 8 operator= from order a[0], 9 initWayPath(the list at
// a[0]), 10 addWayPoint(v, run), 11 setId(the pilot), 12 getParamData(a[0] the time or 0, a[1] the 14 words), 13
// pack, 14 unpack, 15 setGroupFlag(i, set), 16 getGroup(commander, a[1] the movers, a[2] the point), 17 the getters
// (getRamTarget, getJumpTarget; isGroupOrder, isCombatOrder, isJumpOrder in out[1..3]); part 2c's (MC1-100): 18
// execute(the pilot) (its radio message in out[1]), 19 status(the pilot).
PROBE void probe_mw_order(MechWarrior* p, int32_t k, int32_t fn, const uint64_t* a, uint64_t* out) {
  TacticalOrder& t = *order(p, uint64_t(k));
  out[0] = out[1] = out[2] = out[3] = 0;
  switch (fn) {
    case 0: t.init(); break;
    case 1: t.init(int32_t(a[0]), int32_t(a[1]), int32_t(a[2])); break;
    case 2: {
      const vector_3d v = t.getWayPoint(int32_t(a[0]));
      out[1] = bits(v.x), out[2] = bits(v.y), out[3] = bits(v.z);
      break;
    }
    case 3: t.setWayPoint(int32_t(a[0]), {fl(a[1]), fl(a[2]), fl(a[3])}); break;
    case 4: out[0] = uint32_t(t.isMoveOrder()); break;
    case 5: out[0] = uint32_t(t.isWayPathOrder()); break;
    case 6: ::new (order(p, a[0])) TacticalOrder(t); break;
    case 7: t.destroy(); break;
    case 8: t = *order(p, a[0]); break;
    case 9: t.initWayPath(reinterpret_cast<LocationNode*>(a[0])); break;
    case 10: t.addWayPoint({fl(a[0]), fl(a[1]), fl(a[2])}, int32_t(a[3])); break;
    case 11: t.setId(p); break;
    case 12: out[0] = uint32_t(t.getParamData(reinterpret_cast<float*>(a[0]), reinterpret_cast<int32_t*>(a[1]))); break;
    case 13: out[0] = uint32_t(t.pack(nullptr, nullptr)); break;
    case 14: out[0] = uint32_t(t.unpack()); break;
    case 15: t.setGroupFlag(int32_t(a[0]), int32_t(a[1])); break;
    case 16:
      out[0] = uint32_t(t.getGroup(int32_t(a[0]), reinterpret_cast<Mover**>(a[1]), reinterpret_cast<Mover**>(a[2]), 0));
      break;
    case 17:
      out[0] = w(a[0] == 0 ? t.getRamTarget() : t.getJumpTarget());
      out[1] = uint32_t(t.isGroupOrder()), out[2] = uint32_t(t.isCombatOrder()), out[3] = uint32_t(t.isJumpOrder());
      break;
    case 18: {
      int32_t message = 0;
      out[0] = uint32_t(t.execute(p, &message));
      out[1] = uint32_t(message);
      break;
    }
    case 19: out[0] = uint32_t(t.status(p)); break;
    default: break;
  }
}
// A TacticalOrder made (operator new: systemHeap's block, its address) or let go.
PROBE TacticalOrder* probe_mw_order_new() { return new TacticalOrder; }
PROBE void probe_mw_order_delete(TacticalOrder* t) { delete t; }
// The order's block in systemHeap (operator new keeps the object apart from it: heapObjectNew).
PROBE uint32_t probe_mw_order_block(const TacticalOrder* t) { return heapObjectAddress(systemHeap, t); }

// ---- MechWarrior's globals and the manager
// 0 numWarriors, 1 LastMoveCalcErr, 2 MoveMarginOfError[1], 3 MovementUpdateFrequency, 4-5 GroupMoveTrailLen, 6
// DefaultAttackRadius, 7 InitWayPath; part 2a's: 8 TacOrderQueuePos, 9 numWarriorsInCombat, 10-13 SkillWeightings,
// 14-17 WarriorRankScale, 18 useSound, 19 IsUnitOrder, 20 CurObjectClass, 21 CurAlarm (floats as their bits).
PROBE void probe_mw_globals(int32_t* out) {
  out[0] = MechWarrior::numWarriors, out[1] = LastMoveCalcErr, out[2] = int32_t(bits(MoveMarginOfError[1]));
  out[3] = int32_t(bits(MovementUpdateFrequency)), out[4] = GroupMoveTrailLen[0];
  out[5] = GroupMoveTrailLen[1], out[6] = int32_t(bits(DefaultAttackRadius)), out[7] = InitWayPath;
  out[8] = TacOrderQueuePos, out[9] = numWarriorsInCombat;
  for (int32_t i = 0; i < 4; ++i)
    out[10 + i] = int32_t(bits(SkillWeightings[i])), out[14 + i] = int32_t(bits(WarriorRankScale[i]));
  out[18] = useSound, out[19] = IsUnitOrder, out[20] = CurObjectClass, out[21] = CurAlarm;
}
PROBE void probe_mw_set_globals(const int32_t* in) {
  MechWarrior::numWarriors = in[0], LastMoveCalcErr = in[1], MoveMarginOfError[1] = fl(uint32_t(in[2]));
  MovementUpdateFrequency = fl(uint32_t(in[3])), GroupMoveTrailLen[0] = in[4];
  GroupMoveTrailLen[1] = in[5], DefaultAttackRadius = fl(uint32_t(in[6])), InitWayPath = in[7];
  TacOrderQueuePos = in[8], numWarriorsInCombat = in[9];
  for (int32_t i = 0; i < 4; ++i)
    SkillWeightings[i] = fl(uint32_t(in[10 + i])), WarriorRankScale[i] = fl(uint32_t(in[14 + i]));
  useSound = in[18], IsUnitOrder = in[19], CurObjectClass = in[20], CurAlarm = in[21];
}
// TacOrderQueue's entries from i (n of them, 0x18 bytes each, no pointers): read into out, or written from in.
PROBE void probe_mw_queue(int32_t i, int32_t n, const uint8_t* in, uint8_t* out) {
  static_assert(sizeof(QueuedTacOrder) == 0x18, "QueuedTacOrder");
  if (in) std::memcpy(&TacOrderQueue[i], in, size_t(n) * 0x18);
  if (out) std::memcpy(out, &TacOrderQueue[i], size_t(n) * 0x18);
}
// The pilot's radio: made (no .PAK, enabled, owned by the pilot; answers it) or let go (none).
PROBE Radio* probe_mw_radio(MechWarrior* p, int32_t make) {
  delete p->radio;
  p->radio = nullptr;
  if (make) {
    p->radio = new Radio;
    p->radio->owner = p;
  }
  return p->radio;
}
PROBE SortList* probe_mw_sort_list() { return MechWarrior::sortList; }
PROBE void probe_mw_set_sort_list(SortList* s) { MechWarrior::sortList = s; }

// ---- The hooks, logged in probe_gameobj's log: 57 Mover::addRadioChunk (vehicle, message), 60
// Mover::calcOptimalRange (vehicle, target). The unit's jump and an elemental's carrier (TacticalOrder::status,
// codes 5 and 0x10) answer what the test read from the original's memory; the part 2e orders and the refit's end
// stay unset (the test gives none).
PROBE void probe_mw_hooks() {
  WarriorHooks& h = warriorHooks;
  h = WarriorHooks{};
  h.jumpLanded = [](Mover*) { return jumpAnswer; };
  h.addRadioChunk = [](Mover* v, int32_t message) { log({57, w(v), uint32_t(message)}); };
  probeIfaceWarriorLog = true;
  interfaceHooks.called = probeIfaceCalled;
  h.addPilotKillStat = [](Mover* v, int32_t killClass) { log({62, w(v), uint32_t(killClass)}); };
}
// The brain's selection (ablgen.h): CurGroup, CurObject, CurWarrior, CurContact into out, then set from in (when
// given).
PROBE void probe_mw_cur(const uint64_t* in, uint64_t* out) {
  out[0] = w(CurGroup), out[1] = w(CurObject), out[2] = w(CurWarrior), out[3] = w(CurContact);
  if (in == nullptr) return;
  CurGroup = reinterpret_cast<void*>(in[0]), CurObject = reinterpret_cast<void*>(in[1]);
  CurWarrior = reinterpret_cast<void*>(in[2]), CurContact = reinterpret_cast<void*>(in[3]);
}
// objectList for the alarms (the original's world has one, a list with no objects: its part ids below 0x1000
// MoverRoster's) on 1, none again on 0.
PROBE void probe_mw_object_list(int32_t on) {
  static ObjectQueue* queue = nullptr;
  if (queue == nullptr) {  // (never deleted)
    queue = ::new ObjectQueue;
    queue->addList(::new ObjectQueueNode(DEFAULT_LIST_ID));
  }
  objectList = on ? queue : nullptr;
}
// KillSkill's six values (loadMoverGameSystem's, not ported: the test sets them).
PROBE void probe_mw_kill_skill(const float* six) { std::memcpy(KillSkill, six, sizeof KillSkill); }
PROBE void probe_mw_unhook() {
  probeIfaceWarriorLog = false;
  warriorHooks = WarriorHooks{};
  multiplayer = server = 0;
  events.MPlayer = nullptr;
  jumpAnswer = 0;
  carrierAnswer = nullptr;
  mplayerSlots.clear();
}
// What the unit's jump and the elemental's carrier hooks answer (TacticalOrder::status, codes 5 and 0x10).
// MC1-225: MechWarrior::getAttackers and getAttackerInfo on a pilot whose list (+0x128, 8 bytes each) and count (+0x2b8) are
// set from the original's layout; scenarioTime set. Returns the count, the ids in `out` (up to 50); the info's index or -1.
PROBE int32_t probe_mw_attackers(const uint32_t* records, int32_t count, float now, float seconds, uint32_t* out, uint32_t askId,
                                 int32_t* index) {
  MechWarrior pilot;
  std::memcpy(pilot.field128, records, sizeof pilot.field128);
  pilot.field2b8 = count;
  events.scenarioTime = now;
  const int32_t found = pilot.getAttackers(out, seconds);
  MechWarrior::AttackerRec* rec = pilot.getAttackerInfo(askId);
  *index = rec == nullptr ? -1 : int32_t(rec - reinterpret_cast<MechWarrior::AttackerRec*>(pilot.field128));
  return found;
}
PROBE void probe_mw_unit(int32_t jump, GameObject* carrier) { jumpAnswer = jump, carrierAnswer = carrier; }
// The pilot's status window: a stand-in whose destroy is logged (59), or none.
PROBE void probe_mw_status_window(MechWarrior* p, int32_t open) {
  struct StandIn : aObject {
    void destroy() override { log({59}); }
  };
  static StandIn* window = ::new StandIn;
  p->statusWindow = open ? window : nullptr;
}
// The hooks' answers: the network game's flags, MPlayer's mover slots from its +0x64.
PROBE void probe_mw_answers(int32_t isMultiplayer, int32_t isServer, Mover* const* slots, int32_t n) {
  MultiPlayer& player = testMultiPlayer();
  multiplayer = isMultiplayer, server = isServer;
  mplayerSlots.assign(slots, slots + n);
  player.isServer = isServer;
  for (int32_t i = 0; i < 24; i++) player.roster[i] = slotAt(i);
  for (int32_t c = 0; c < NUM_NET_COMMANDERS; c++)  // +0xc4 follows the roster in the original's memory
    for (int32_t i = 0; i < 12; i++) player.commanderSlot(c * 12 + i) = slotAt(24 + int64_t(c) * 12 + i);
  events.MPlayer = isMultiplayer ? &player : nullptr;
}
// A plain block of systemHeap's (a path, a name), or a request in PathManager's pool (the manager's block plus its
// record's 0x24 bytes): its 32-bit address. 0 for none.
PROBE uint32_t probe_mw_system_address(const void* p) {
  if (p == nullptr) return 0;
  const auto* q = static_cast<const QueuedTacOrder*>(p);
  if (q >= TacOrderQueue && q < TacOrderQueue + TAC_ORDER_QUEUE_LEN)
    return 0x007e4960 + uint32_t(q - TacOrderQueue) * 0x18;  // TacOrderQueue (no heap: the exe's own)
  const auto* rec = static_cast<const _PathQueueRec*>(p);
  if (PathManager && rec >= PathManager->pool && rec < PathManager->pool + MAX_PATH_REQUESTS)
    return heapObjectAddress(systemHeap, PathManager) + uint32_t(rec - PathManager->pool) * 0x24;
  return systemHeap->addressOf(p);
}
// LongRangeMovementEnabled, the three teams'.
PROBE void probe_mw_long_range(const int32_t* three) { std::memcpy(LongRangeMovementEnabled, three, 12); }
// A MechWarriorManager's functions: 0 new (answers it), 1 init(i), 2 destroy, 3 set(i, pilot), 4 get(i), 5 its
// list's block (systemHeap's address), 6 delete, 7 numWarriors.
PROBE uint64_t probe_mw_manager(MechWarriorManager* m, int32_t fn, int32_t i, MechWarrior* p) {
  switch (fn) {
    case 0: return uint64_t(reinterpret_cast<uintptr_t>(new MechWarriorManager));
    case 1: m->init(i); break;
    case 2: m->destroy(); break;
    case 3: m->set(i, p); break;
    case 4: return uint64_t(reinterpret_cast<uintptr_t>(m->get(i)));
    case 5: return m->warriorBlocks ? systemHeap->addressOf(m->warriorBlocks) : 0;
    case 6: delete m; break;
    case 7: return uint32_t(m->numWarriors);
    default: break;
  }
  return 0;
}
