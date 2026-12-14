#pragma once
// object\warrior: a unit's pilot (the original's G:\mcx\Object\Warrior.cpp, MechWarrior, 0x1e5c bytes in systemHeap).
// Part 1 (MC1-96): the pilot made, set in its unit, and its movement: its move goal, its way path and long-range
// route, and the paths it asks for. Part 2a (MC1-98): its order queue, alarms, last target, rank and radio, and the
// tactical order itself. The order* functions (2b), the order's execute (2c), the brain and combat follow
// (WarriorHooks until then). docs/pilots.md.
#include <cstddef>
#include <cstdint>

#include "ai/move.h"
#include "gui/awindow.h"

class File;
class FitIniFile;
class aObject;
class GameObject;
class Mover;
class MoverGroup;
class Radio;
class SortList;
class Team;
class MechWarrior;

// A way path as a list (LocationNode, 0x14 bytes, named in initWayPath's symbol): a point, its run flag at +0xc, the
// next at +0x10.
struct LocationNode {
  vector_3d pos{};
  int32_t runFlag = 0;
  LocationNode* nextNode = nullptr;
};

// A tactical order (TacticalOrder, 0x138 bytes): what a pilot was told to do, by whom, and where.
// docs/pilots.md, "Tactical orders".
class TacticalOrder {
 public:
  static constexpr int32_t MAX_WAYPOINTS = 15;

  uint32_t id = 0;                      // +0x000
  float time = 0;                       // +0x004 when it was given (scenarioTime)
  float field8 = 0;                     // +0x008
  float clearedTime = 0;                // +0x00c
  int32_t unitOrder = 0;                // +0x010
  int32_t origin = 0;                   // +0x014 who gave it (2 the default)
  int32_t code = 0;                     // +0x018 2 or 3 a move, 6 or 7 a way path, 0x10 an attack, 0x13...
  int32_t field1c = 0;                  // +0x01c
  int32_t field20 = 0;                  // +0x020
  vector_3d wayPoints[MAX_WAYPOINTS]{};  // +0x024
  uint8_t fieldd8 = 0;                  // +0x0d8 (calcMovePath's re-route: the pilot told to run)
  uint8_t fieldd9[0xf]{};               // +0x0d9
  int32_t fielde8 = 0;                  // +0x0e8
  int32_t fieldec = 0;                  // +0x0ec
  int32_t fieldf0 = 0;                  // +0x0f0
  int32_t fieldf4 = 0;                  // +0x0f4
  int32_t fieldf8 = 0;                  // +0x0f8
  int32_t attackKind = 0;               // +0x0fc 2: ram the target
  int32_t attackRange = 0;              // +0x100 (Mover::calcMoveGoal reads the current order's)
  int32_t field104 = 0;                 // +0x104
  int32_t field108 = 0;                 // +0x108
  int32_t field10c = 0;                 // +0x10c
  vector_3d field110{};                 // +0x110 (code 0x11's point)
  GameObject* target = nullptr;         // +0x11c
  int32_t field120 = 0;                 // +0x120
  int32_t field124 = 0;                 // +0x124 (rethinkPath: the selection index it asks the path with)
  uint8_t field128 = 0;                 // +0x128
  uint8_t field129 = 0;                 // +0x129 the group's point, by its place in the commander's roster (0xf none)
  uint8_t field12a[2]{};                // +0x12a
  int32_t field12c = 0;                 // +0x12c the group, a bit for each place in the commander's roster
  int32_t field130 = 0;                 // +0x130 pack's two words (docs/pilots.md, "Packing an order")
  int32_t field134 = 0;                 // +0x134

  // MCX.EXE 2.99.7.2601 @ 0x006c54a0 ??2TacticalOrder@@SAPAXI@Z (TacticalOrder::operator new)
  static void* operator new(size_t size) noexcept;
  // MCX.EXE 2.99.7.2601 @ 0x006c54c0 ??3TacticalOrder@@SAXPAX@Z (TacticalOrder::operator delete)
  static void operator delete(void* p) noexcept;

  // MCX.EXE 2.99.7.2601 @ 0x006c54e0 ?init@TacticalOrder@@QAEXXZ (TacticalOrder::init)
  void init();
  // MCX.EXE 2.99.7.2601 @ 0x006c5510 ?init@TacticalOrder@@QAEXW4OrderOriginType@@W4TacticalOrderCode@@H@Z
  // (TacticalOrder::init)
  void init(int32_t newOrigin, int32_t newCode, int32_t newUnitOrder);
  // MCX.EXE 2.99.7.2601 @ 0x006c7a30 ?destroy@TacticalOrder@@QAEXXZ (TacticalOrder::destroy)
  void destroy() {}
  // MCX.EXE 2.99.7.2601 @ 0x006c5650 ?getWayPoint@TacticalOrder@@QAE?AVvector_3d@@J@Z (TacticalOrder::getWayPoint)
  vector_3d getWayPoint(int32_t index) const;
  // MCX.EXE 2.99.7.2601 @ 0x006c5690 ?setWayPoint@TacticalOrder@@QAEXJVvector_3d@@@Z (TacticalOrder::setWayPoint)
  void setWayPoint(int32_t index, vector_3d point);
  // MCX.EXE 2.99.7.2601 @ 0x006c5780 ?isMoveOrder@TacticalOrder@@QAEHXZ (TacticalOrder::isMoveOrder)
  int32_t isMoveOrder() const { return code == 2 || code == 3; }
  // MCX.EXE 2.99.7.2601 @ 0x006c57a0 ?isWayPathOrder@TacticalOrder@@QAEHXZ (TacticalOrder::isWayPathOrder)
  int32_t isWayPathOrder() const { return code == 6 || code == 7; }
  // MCX.EXE 2.99.7.2601 @ 0x00602ea0 ??0TacticalOrder@@QAE@AAV0@@Z (TacticalOrder::TacticalOrder, the copy): all
  // 0x138 bytes, as the default copy.
  TacticalOrder() = default;
  TacticalOrder(const TacticalOrder&) = default;
  // The order by value: every field but the two pad bytes at +0x12a, then destroy() on the copy.
  TacticalOrder& operator=(TacticalOrder order);

  void initWayPath(LocationNode* path);
  void addWayPoint(vector_3d point, int32_t run);
  // MCX.EXE 2.99.7.2601 @ 0x006a8130 ??0_TacOrderAttackParams@@QAE@AAU0@@Z (_TacOrderAttackParams, the copy)
  void copyAttackParams(const TacticalOrder& from);  // +0x0f8 to +0x11b
  // MCX.EXE 2.99.7.2601 @ 0x006c5720 ?getRamTarget@TacticalOrder@@QAEPAVGameObject@@XZ (TacticalOrder::getRamTarget)
  GameObject* getRamTarget() const { return code == 0x10 && attackKind == 2 ? target : nullptr; }
  // MCX.EXE 2.99.7.2601 @ 0x006c5740 ?getJumpTarget@TacticalOrder@@QAEPAVGameObject@@XZ
  // (TacticalOrder::getJumpTarget)
  GameObject* getJumpTarget() const { return code == 4 ? target : nullptr; }
  // MCX.EXE 2.99.7.2601 @ 0x006c5750 ?isGroupOrder@TacticalOrder@@QAEHXZ (TacticalOrder::isGroupOrder)
  int32_t isGroupOrder() const { return unitOrder; }
  // MCX.EXE 2.99.7.2601 @ 0x006c5760 ?isCombatOrder@TacticalOrder@@QAEHXZ (TacticalOrder::isCombatOrder)
  int32_t isCombatOrder() const { return code == 0x10 || code == 0x11; }
  // MCX.EXE 2.99.7.2601 @ 0x006c57c0 ?isJumpOrder@TacticalOrder@@QAEHXZ (TacticalOrder::isJumpOrder)
  int32_t isJumpOrder() const { return code == 4 || code == 5; }
  void setId(MechWarrior* pilot);
  int32_t getParamData(float* paramTime, int32_t* params);
  int32_t pack(MoverGroup* group, Mover* point);
  int32_t unpack();
  void setGroupFlag(int32_t index, int32_t set);
  int32_t getGroup(int32_t commander, Mover** movers, Mover** point, int32_t unused);
  // MCX.EXE 2.99.7.2601 @ 0x006c6030 ?execute@TacticalOrder@@QAEJPAVMechWarrior@@AAJ@Z (TacticalOrder::execute)
  int32_t execute(MechWarrior* pilot, int32_t* message);
  // MCX.EXE 2.99.7.2601 @ 0x006c6b80 ?status@TacticalOrder@@QAEJPAVMechWarrior@@@Z (TacticalOrder::status)
  int32_t status(MechWarrior* pilot);
};
// The original's layout up to the target (the stores past the way points land here: docs/pilots.md, "Way points past
// the fifteenth"); from the target on the port's 8-byte pointer moves the rest.
static_assert(offsetof(TacticalOrder, wayPoints) == 0x24 && offsetof(TacticalOrder, fieldd8) == 0xd8 &&
                  offsetof(TacticalOrder, field110) == 0x110 && offsetof(TacticalOrder, target) >= 0x11c,
              "TacticalOrder");

// MCX.EXE 2.99.7.2601 @ 0x006a2a10 ?compareTacOrderId@@YAJJJ@Z (compareTacOrderId)
int32_t compareTacOrderId(int32_t a, int32_t b);

// A queued order (_QueuedTacOrder, 0x18 bytes, in TacOrderQueue): the order's id, its first way point and
// pack's two words.
struct QueuedTacOrder {
  uint32_t orderId = 0;
  vector_3d firstWayPoint{};
  int32_t packed[2] = {};
};
constexpr int32_t TAC_ORDER_QUEUE_LEN = 2000;  // TacOrderQueue's places
constexpr int32_t PILOT_QUEUE_LEN = 16;        // a pilot's share of them

// A pilot's attack (_AttackOrders, 0x28 bytes at the pilot's +0x1dd4; the comments give its own offsets).
struct _AttackOrders {
  float issuedAt = 0;             // +0x00 (init: the scenario's time)
  uint8_t field04 = 0;            // +0x04 (init: 1)
  uint8_t pad05[3]{};
  int32_t type = 0;               // +0x08 the attack orders' attack type (3: kept on a disabled target)
  GameObject* target = nullptr;   // +0x0c setAttackTarget's
  vector_3d targetPoint{};        // +0x10 setAttackTargetPoint's
  int32_t field1c = 0;            // +0x1c (init: -1; orderAttackObject's last word, orderAttackPoint's -1)
  int32_t pursue = 0;             // +0x20 the unit moves to its target (the orders' flag 0x10)
  float targetTime = 0;           // +0x24 when setAttackTarget set it (clearAttackOrders: -1)

  void init();
};

// An alarm's record (0x2c bytes, 17 at the pilot's +0xa84): what set it off this time, up to 10 causes.
struct AlarmRecord {
  static constexpr int32_t TRIGGER_SLOTS = 10;
  uint8_t field0 = 0;
  uint8_t triggerCount = 0;               // getAlarmTriggers' count
  uint8_t pad[2]{};
  uint32_t triggers[TRIGGER_SLOTS] = {};  // the causes, the first 10
};
static_assert(sizeof(AlarmRecord) == 0x2c, "AlarmRecord");

// A way path: the points a pilot was told to go through, in order (the original's _WayPath, read by
// setMoveWayPath: a count, then the points from +8).
struct _WayPath {
  int32_t numPoints = 0;                                   // +0x00
  int32_t field04 = 0;                                     // +0x04
  vector_3d points[TacticalOrder::MAX_WAYPOINTS]{};        // +0x08
  uint8_t mode[TacticalOrder::MAX_WAYPOINTS] = {};         // +0xbc each point's (run) flag
  uint8_t pad_cb = 0;
};
// orderTraversePath and orderPatrolPath copy a way path whole over an order's +0x1c to +0xe8.
static_assert(sizeof(_WayPath) == 0xcc, "_WayPath");

// A pilot's movement (_MoveOrders, 0x1044 bytes at the pilot's +0xd90; the comments give the pilot's offsets).
struct _MoveOrders {
  float time = 0;                          // +0xd90
  uint8_t origin = 0;                      // +0xd94
  uint8_t pad_d95[3]{};
  int32_t moveSpeedType = 0;               // +0xd98
  float moveSpeedVelocity = 0;             // +0xd9c
  int8_t spriteState = 0;                  // +0xda0
  int8_t spritePercent = 0;                // +0xda1
  uint8_t pad_da2[2]{};
  int32_t goalKind = 0;                    // +0xda4 -1 none, 0 a place, else the goal object's part id
  GameObject* goalTarget = nullptr;        // +0xda8
  vector_3d goalTargetPos{};               // +0xdac
  vector_3d goalPoint{};                   // +0xdb8
  float fielddc4 = 0;                      // +0xdc4 (calcMovePath: when the path is next looked at)
  int32_t fielddc8 = 0;                    // +0xdc8
  vector_3d wayPoints[TacticalOrder::MAX_WAYPOINTS]{};  // +0xdcc
  int8_t numWayPoints = 0;                 // +0xe80
  int8_t wayPointIndex = 0;                // +0xe81
  int8_t patrol = 0;                       // +0xe82
  int8_t routeKind = 0;                    // +0xe83 0 none, 1 a short path, 2 a long-range route
  vector_3d routeGoals[2]{};               // +0xe84 [1] (+0xe90) the long route's last goal
  vector_3d pathEnd{};                     // +0xe9c the way point the path ends at
  GlobalPathStep route[MAX_GLOBAL_PATH_STEPS]{};       // +0xea8
  int8_t numRouteSteps = 0;                // +0x1da8
  int8_t routeStep = 0;                    // +0x1da9
  uint8_t pad_1daa[2]{};
  MovePath* movePath[2] = {};              // +0x1dac the path followed, and the next one
  float rerouteTime = 0;                   // +0x1db4
  int32_t moveMode = 0;                    // +0x1db8
  int32_t moveModeGoal = 0;                // +0x1dbc
  int32_t field1dc0 = 0;                   // +0x1dc0
  float yieldUntil = 0;                    // +0x1dc4 > -1: yielding (its path held) until then
  int32_t yielding = 0;                    // +0x1dc8
  float waitUntil = 0;                     // +0x1dcc
  int32_t running = 0;                     // +0x1dd0

  // MCX.EXE 2.99.7.2601 @ 0x006a2160 ?init@_MoveOrders@@QAEXXZ (_MoveOrders::init)
  void init();
};

// What the pilot reaches that later stories port (the unit classes' own fields and Mover's weapons; the network game,
// MPlayer 0x007a9e2c, and the unit's radio chunk): hooks.
// Unset, each does nothing and answers 0 or none, but where it says otherwise (docs/pilots.md lists them).
void vehicleAddRadioChunk(Mover* vehicle, int32_t message);

void networkAddPilotKillStat(Mover* vehicle, int32_t vehicleClass);
struct WarriorHooks {
  // Status of a jump to an object (code 5): the unit's own jump word (+0x8b4: BattleMech's, Elemental's,
  // GroundVehicle's) set, and its appearance's +0xec (MechActor::jumping) clear (MC1-108).
  int32_t (*jumpLanded)(Mover* vehicle) = nullptr;  // reads Mover +0x8b4
  // MPlayer's +0xc4 table (12 movers for each commander).
  // Mover::addRadioChunk(0, message) (0x00687bb0) on the pilot's unit: the message sent to the other machines.
  void (*addRadioChunk)(Mover* vehicle, int32_t message) = ::vehicleAddRadioChunk;  // Mover::addRadioChunk 0x00687bb0
  // test seam: MPlayer's (0x007a9e2c) addPilotKillStat (0x00605e70) (MC1-278)
  void (*addPilotKillStat)(Mover* vehicle, int32_t killClass) = networkAddPilotKillStat;
};
extern WarriorHooks warriorHooks;

// The movement errors calcMovePath answers (and puts in LastMoveCalcErr): docs/pilots.md, "calcMovePath".
constexpr int32_t NUM_ALARMS = 0x11;
extern char* pilotAlarmFunctionName[NUM_ALARMS];  // 0x007931e8

// A unit's pilot (MechWarrior, 0x1e5c bytes; made beside its block in systemHeap).
class MechWarrior {
 public:
  char* name = nullptr;                    // +0x000 (systemHeap)
  char* callsign = nullptr;                // +0x004
  char* picture = nullptr;                 // +0x008 its picture's file
  char* pilotVideo = nullptr;              // +0x00c
  char* pilotAudio = nullptr;              // +0x010
  char* brainName = nullptr;               // +0x014
  int32_t field18 = 0;                     // +0x018
  int32_t paintScheme = 0;                 // +0x01c
  int8_t rank = 0;                         // +0x020
  int8_t skills[4] = {};                   // +0x021 piloting, jumping, sensors, gunnery
  int8_t professionalism = 0;              // +0x025
  int8_t field26 = 0;                      // +0x026
  int8_t decorum = 0;                      // +0x027
  int8_t field28 = 0;                      // +0x028
  int8_t aggressiveness = 0;               // +0x029
  int8_t courage = 0;                      // +0x02a
  int8_t startCourage = 0;                 // +0x02b
  float wounds = 0;                        // +0x02c
  int32_t field30 = 0;                     // +0x030
  int32_t field34 = 0;                     // +0x034
  int32_t ejects = 0;                      // +0x038
  int32_t field3c = 0;                     // +0x03c
  float field40 = 0;                       // +0x040
  int32_t field44 = 0;                     // +0x044
  int32_t field48 = 0;                     // +0x048
  float field4c = 0;                       // +0x04c
  int32_t field50 = 0;                     // +0x050 the last radio message
  int32_t field54 = 0;                     // +0x054 (the radio's answer to it)
  float field58 = 0;                       // +0x058 when it was sent
  int32_t notMineYet = 0;                  // +0x05c
  Team* team = nullptr;                    // +0x060
  Mover* vehicle = nullptr;                // +0x064
  int8_t alignment = 0;                    // +0x068 its team's
  uint8_t field69[3]{};                    // +0x069
  uint8_t field6c[0x7c]{};                 // +0x06c
  int32_t fielde8 = 0;                     // +0x0e8 (BattleMechType::handleCollision 0x6755c9)
  int32_t fieldec = 0;                     // +0x0ec
  int32_t fieldf0 = 0;                     // +0x0f0 (BattleMechType::handleCollision 0x6755c9)
  float skillLevel[4] = {};                // +0x0f4
  float skillPoints[4] = {};               // +0x104
  int8_t originalSkills[4] = {};           // +0x114
  int8_t latestSkills[4] = {};             // +0x118
  int32_t descIndex = 0;                   // +0x11c
  int32_t nameIndex = 0;                   // +0x120
  float field124 = 0;                      // +0x124
  uint8_t field128[0x190]{};               // +0x128
  int32_t field2b8 = 0;                    // +0x2b8
  float attackRadius = 0;                  // +0x2bc
  uint8_t field2c0[0xc8]{};                // +0x2c0
  uint32_t brain = 0;                      // +0x388 its ABLModule (an ABL address)
  int32_t alarmFns[NUM_ALARMS] = {};       // +0x38c the brain's function for each alarm (0 none)
  float field3d0 = 0;                      // +0x3d0
  float field3d4 = 0;                      // +0x3d4
  float field3d8 = 0;                      // +0x3d8
  uint8_t field3dc[0x80]{};                // +0x3dc
  int32_t field45c = 0;                    // +0x45c
  int32_t field460 = 0;                    // +0x460 tacOrder[0] (the general order) is set
  int32_t field464 = 0;                    // +0x464 tacOrder[1] (the player's)
  int32_t field468 = 0;                    // +0x468 tacOrder[2] (the alarm's)
  TacticalOrder tacOrder[3];               // +0x46c
  TacticalOrder lastTacOrder;              // +0x814
  TacticalOrder curTacOrder;               // +0x94c
  AlarmRecord alarms[NUM_ALARMS];          // +0xa84
  int32_t fieldd70 = 0;                    // +0xd70 the alarm order's priority
  int32_t fieldd74 = 0;                    // +0xd74
  int32_t fieldd78 = 0;                    // +0xd78
  int32_t fieldd7c = 0;                    // +0xd7c the queue under way (executeTacOrderQueue's)
  uint8_t fieldd80[4]{};                   // +0xd80 [0]: an order is queued
  QueuedTacOrder* queuedOrders = nullptr;  // +0xd84 its 16 places in TacOrderQueue
  int32_t fieldd88 = 0;                    // +0xd88 the next order's id (1 to 255)
  int32_t fieldd8c = 0;                    // +0xd8c
  _MoveOrders moveOrders;                  // +0xd90
  _AttackOrders attackOrders;              // +0x1dd4
  int32_t field1dfc = 0;                   // +0x1dfc
  int32_t field1e00 = 0;                   // +0x1e00
  float field1e04 = 0;                     // +0x1e04
  float field1e08 = 0;                     // +0x1e08
  int32_t field1e0c = 0;                   // +0x1e0c
  int32_t field1e10 = 0;                   // +0x1e10
  float field1e14 = 0;                     // +0x1e14 (Mover::calcMoveGoal: the range it keeps)
  float field1e18 = 0;                     // +0x1e18
  int32_t field1e1c = 0;                   // +0x1e1c
  int32_t field1e20 = 0;                   // +0x1e20
  int32_t field1e24 = 0;                   // +0x1e24
  GameObject* targetObject = nullptr;      // +0x1e28 (getLastTarget's)
  float targetSetTime = 0;                 // +0x1e2c
  int32_t targetKeepDisabled = 0;          // +0x1e30 kept while it is disabled
  int32_t targetOwnSide = 0;               // +0x1e34 a target on its own side
  int32_t field1e38 = 0;                   // +0x1e38 set: getLastTarget sets +0xa44 to 3
  uint8_t field1e3c[4]{};                  // +0x1e3c [0]: whose order it follows (0 general, 1 player, 2 alarm)
  _PathQueueRec* queuedRequest = nullptr;  // +0x1e40 its waiting path request (MovePathManager's)
  int32_t debugFlag = 0;                   // +0x1e44
  aObject* statusWindow = nullptr;         // +0x1e48 its WarriorStatusWindow
  Radio* radio = nullptr;                  // +0x1e4c
  uint8_t oldPilot = 0;                    // +0x1e50
  uint8_t field1e51[3]{};                  // +0x1e51
  int32_t field1e54 = 0;                   // +0x1e54
  int32_t field1e58 = 0;                   // +0x1e58

  static int32_t numWarriors;   // 0x007f04e4
  static SortList* sortList;    // 0x007f04ec

  // MCX.EXE 2.99.7.2601 @ 0x006a17d0 ??2MechWarrior@@SAPAXI@Z (MechWarrior::operator new)
  static void* operator new(size_t size) noexcept;
  // MCX.EXE 2.99.7.2601 @ 0x006a17f0 ??3MechWarrior@@SAXPAX@Z (MechWarrior::operator delete)
  static void operator delete(void* p) noexcept;

  void lobotomy();
  void init();
  int32_t init(FitIniFile* file);
  void destroy();

  MoverGroup* getGroup();
  Mover* getPoint();
  int32_t onHomeTeam();
  int32_t underHomeCommand();
  void setTeam(Team* newTeam);
  void setVehicle(GameObject* newVehicle);
  // MCX.EXE 2.99.7.2601 @ 0x006a2e70 ?setBrainName@MechWarrior@@QAEXPAD@Z (MechWarrior::setBrainName)
  void setBrainName(const char* newName);
  // MCX.EXE 2.99.7.2601 @ 0x006a2ec0 ?setBrain@MechWarrior@@QAEJJ@Z (MechWarrior::setBrain)
  int32_t setBrain(int32_t brainHandle);
  int32_t getVehicleStatus();
  // MCX.EXE 2.99.7.2601 @ 0x006a36d0 ?getVehicle@MechWarrior@@QAEPAVMover@@XZ (MechWarrior::getVehicle)
  Mover* getVehicle() { return vehicle; }
  int32_t isJumping(vector_3d* jumpGoal);

  // MCX.EXE 2.99.7.2601 @ 0x006a30c0 ?getAttackerInfo@MechWarrior@@QAEPAU_AttackerRec@@K@Z (MechWarrior::getAttackerInfo)
  struct AttackerRec {
    uint32_t attackerId;  // +0x00
    float lastTime;       // +0x04 scenarioTime when it last attacked
  };
  AttackerRec* getAttackerInfo(uint32_t attackerId);
  // MCX.EXE 2.99.7.2601 @ 0x006a3100 ?getAttackers@MechWarrior@@QAEJPAKM@Z (MechWarrior::getAttackers)
  int32_t getAttackers(uint32_t* list, float seconds);

  void clearMoveOrders();
  int32_t setMoveGoal(int32_t type, vector_3d* location, GameObject* object);
  void pausePath();
  void resumePath();
  void rethinkPath(uint32_t strategy);
  double getMoveDistanceLeft();
  MovePath* getMovePath();
  void setMoveWayPath(_WayPath* way, int32_t patrol);
  void addMoveWayPoint(vector_3d wayPoint, int32_t patrol);
  void setMoveGlobalPath(GlobalPathStep* steps, int32_t numSteps);
  void requestMovePath(int32_t selectionIndex, uint32_t moveParams, int32_t initPos);
  int32_t calcMovePath(int32_t selectionIndex, uint32_t moveParams, int32_t initPos);
  int32_t getNextWayPoint(vector_3d& wayPoint, int32_t unused);
  vector_3d calcWithdrawGoal(float withdrawRange);
  int32_t movingOverBlownBridge();
  void setMoveSpeedType(int32_t type);
  void setMoveSpeedVelocity(float velocity);

  // Part 2a (MC1-98).
  int32_t enableTacOrderQueue();
  int32_t peekQueuedTacOrder(TacticalOrder* order);
  void clearTacOrderQueue();
  void clearCurTacOrder(int32_t set, int32_t mode);
  void setGeneralTacOrder(TacticalOrder order);
  void setAlarmTacOrder(TacticalOrder order, int32_t priority);
  // MCX.EXE 2.99.7.2601 @ 0x006a26f0 ?removeQueuedTacOrder@MechWarrior@@QAEJPAVTacticalOrder@@@Z
  int32_t removeQueuedTacOrder(TacticalOrder* order);
  // MCX.EXE 2.99.7.2601 @ 0x006a2a50 ?updateClientOrderQueue@MechWarrior@@QAEXJ@Z
  void updateClientOrderQueue(int32_t orderId);
  // MCX.EXE 2.99.7.2601 @ 0x006a25e0 ?addQueuedTacOrder@MechWarrior@@QAEJVTacticalOrder@@@Z
  int32_t addQueuedTacOrder(TacticalOrder order);
  // MCX.EXE 2.99.7.2601 @ 0x006a28a0 ?executeTacOrderQueue@MechWarrior@@QAEXXZ
  void executeTacOrderQueue();
  // MCX.EXE 2.99.7.2601 @ 0x006a6c70 ?setCurTacOrder@MechWarrior@@QAEXVTacticalOrder@@@Z
  void setCurTacOrder(TacticalOrder order);
  // MCX.EXE 2.99.7.2601 @ 0x006a7010 ?setPlayerTacOrder@MechWarrior@@QAEXVTacticalOrder@@H@Z
  void setPlayerTacOrder(TacticalOrder order, int32_t queued);
  // MCX.EXE 2.99.7.2601 @ 0x006a2fd0 ?runBrain@MechWarrior@@QAEJXZ
  int32_t runBrain();
  // MCX.EXE 2.99.7.2601 @ 0x006a7640 ?updateActions@MechWarrior@@QAEXXZ
  void updateActions();

  // Part 3b (MC1-153): the decision tree.
  // MCX.EXE 2.99.7.2601 @ 0x006a2560 ?getAggressiveness@MechWarrior@@QAEJH@Z
  int32_t getAggressiveness(int32_t inCombat);
  // MCX.EXE 2.99.7.2601 @ 0x006a4d60 ?calcWeaponsStatus@MechWarrior@@QAEJPAVGameObject@@PAJPAVvector_3d@@@Z
  int32_t calcWeaponsStatus(GameObject* target, int32_t* status, vector_3d* point);
  // MCX.EXE 2.99.7.2601 @ 0x006a7690 ?mainDecisionTree@MechWarrior@@QAEJXZ
  int32_t mainDecisionTree();
  // Part 3c (MC1-193).
  // MCX.EXE 2.99.7.2601 @ 0x006a81d0 ?debugPrint@MechWarrior@@QAEXPADH@Z
  void debugPrint(char* s, int32_t debugMode);
  // MCX.EXE 2.99.7.2601 @ 0x006a8200 ?debugOrders@MechWarrior@@QAEXXZ
  void debugOrders();
  // MCX.EXE 2.99.7.2601 @ 0x006a5000 ?combatDecisionTree@MechWarrior@@QAEJXZ
  int32_t combatDecisionTree();
  // MCX.EXE 2.99.7.2601 @ 0x006a5c70 ?movementDecisionTree@MechWarrior@@QAEHXZ
  int32_t movementDecisionTree();
  int32_t statusCell(int32_t i) const;
  bool outsideFireBand(Mover* unit, const vector_3d& goal);
  int32_t weaponsMoveFlags(Mover* unit, int32_t vehicleFlags);
  int32_t rangeRethought(Mover* unit, GameObject* target);
  int32_t triggerAlarm(int32_t alarm, uint32_t cause);
  // MCX.EXE 2.99.7.2601 @ 0x006a3060 ?updateAttackerStatus@MechWarrior@@QAEXKM@Z (MechWarrior::updateAttackerStatus)
  void updateAttackerStatus(uint32_t attackerPartId, float time);
  int32_t handleAlarm(int32_t alarm, uint32_t cause);
  void clearAlarm(int32_t alarm);
  int32_t getAlarmTriggers(int32_t alarm, uint32_t* triggers);
  GameObject* getLastTarget();
  void setLastTarget(GameObject* target, int32_t keepDisabled, int32_t flag1e38);
  void setCurrentTarget(GameObject* target);
  void clearAttackOrders();
  // MCX.EXE 2.99.7.2601 @ 0x006a3300 ?getAttackTargetPosition@MechWarrior@@QAEPAVGameObject@@AAVvector_3d@@@Z (MechWarrior::getAttackTargetPosition)
  // Never called; preserved.
  GameObject* getAttackTargetPosition(vector_3d& position);
  // MCX.EXE 2.99.7.2601 @ 0x006a2920 ?lockTacOrderQueue@MechWarrior@@QAEXXZ (MechWarrior::lockTacOrderQueue)
  // Never called; preserved.
  void lockTacOrderQueue() { fieldd78 = 1; }
  // MCX.EXE 2.99.7.2601 @ 0x006a2930 ?unlockTacOrderQueue@MechWarrior@@QAEXXZ (MechWarrior::unlockTacOrderQueue)
  // Never called; preserved.
  void unlockTacOrderQueue() { fieldd78 = 0; }
  // MCX.EXE 2.99.7.2601 @ 0x006a2b90 ?checkSkill@MechWarrior@@QAEJJM@Z (MechWarrior::checkSkill)
  // Never called; preserved.
  int32_t checkSkill(int32_t skill, float modifier);
  // MCX.EXE 2.99.7.2601 @ 0x006a8170 ?setDebugFlag@MechWarrior@@QAEXKH@Z (MechWarrior::setDebugFlag)
  // Never called; preserved.
  void setDebugFlag(uint32_t flag, int32_t on) {
    if (on != 0)
      debugFlag |= int32_t(flag);
    else
      debugFlag &= int32_t(~flag);
  }
  // MCX.EXE 2.99.7.2601 @ 0x006a81b0 ?getDebugFlag@MechWarrior@@QAEHK@Z (MechWarrior::getDebugFlag)
  // Never called; preserved.
  int32_t getDebugFlag(uint32_t flag) { return (uint32_t(debugFlag) & flag) != 0 ? 1 : 0; }
  void calcRank();
  void radioMessage(int32_t message, int32_t send);
  // MCX.EXE 2.99.7.2601 @ 0x006a2c10 ?injure@MechWarrior@@QAEHMH@Z (MechWarrior::injure)
  int32_t injure(float damage, int32_t tryEject);
  // MCX.EXE 2.99.7.2601 @ 0x006a2d50 ?eject@MechWarrior@@QAEXXZ (MechWarrior::eject)
  void eject();
  int32_t handleOwnVehicleIncapacitation(uint32_t cause);
  int32_t handleOwnVehicleDestruction(uint32_t cause);
  int32_t handleOwnVehicleWithdrawn();

  // Part 2d (MC1-104): the alarms each round, their handlers, the mission log, the brain's parameters.
  int32_t checkAlarms();
  int32_t handleTargetOfWeaponFire();
  int32_t handleHitByWeaponFire();
  int32_t handleCollision();
  int32_t handleDamageTakenRate();
  int32_t handleUnitMateDeath();
  int32_t handleFriendlyVehicleCrippled();
  int32_t handleFriendlyVehicleDestruction();
  int32_t handleMoraleBreak();
  int32_t handleCollisionAlert();
  int32_t handleKilledTarget();
  int32_t handleUnitMateFiredWeapon();
  int32_t handlePlayerOrder();
  int32_t handleNoMovePath();
  int32_t handleGateClosing();
  int32_t missionLog(File* file, int32_t indent);
  int32_t loadBrainParameters(FitIniFile* file, int32_t index);
  // The kill tallies at +0xb0 (two words each: the kills, a word nothing here reads), by handleKilledTarget's class.
  int32_t killCount(int32_t killClass) const;
  void setKillCount(int32_t killClass, int32_t count);

  // Part 2b (MC1-99): the orders. The first words are the order's group flag (its unitOrder) and, for most, whether
  // to act on it now, then its origin (who gave it: 1 a player's, which is kept as the general order).
  int32_t setAttackTarget(GameObject* target);
  // MCX.EXE 2.99.7.2601 @ 0x006aa0d0 ?setAttackTargetPoint@MechWarrior@@QAEXVvector_3d@@@Z
  // (MechWarrior::setAttackTargetPoint)
  void setAttackTargetPoint(vector_3d point) { attackOrders.targetPoint = point; }
  // MCX.EXE 2.99.7.2601 @ 0x006a8550 ?openStatusWindow@MechWarrior@@QAEJJJJJ@Z (MechWarrior::openStatusWindow)
  int32_t openStatusWindow(int32_t x, int32_t y, int32_t w, int32_t h);
  int32_t closeStatusWindow();
  // MCX.EXE 2.99.7.2601 @ 0x006a2940 ?getTacOrderQueue@MechWarrior@@QAEJPAU_QueuedTacOrder@@@Z (MechWarrior::getTacOrderQueue)
  int32_t getTacOrderQueue(QueuedTacOrder* out);
  int32_t orderWait(int32_t unitOrder, int32_t origin, int32_t seconds, int32_t clearTarget);
  int32_t orderStop(int32_t unitOrder, int32_t unused);
  int32_t orderMoveToPoint(int32_t unitOrder, int32_t now, int32_t origin, vector_3d goal, int32_t selectionIndex,
                           uint32_t flags);
  int32_t orderMoveToObject(int32_t unitOrder, int32_t now, int32_t origin, GameObject* object,
                            int32_t selectionIndex, uint32_t flags);
  int32_t orderJumpToPoint(int32_t unitOrder, int32_t now, int32_t origin, vector_3d goal, int32_t selectionIndex);
  int32_t orderJumpToObject(int32_t unitOrder, int32_t now, int32_t origin, GameObject* object,
                            int32_t selectionIndex);
  int32_t orderTraversePath(int32_t unitOrder, int32_t now, int32_t origin, _WayPath* way, uint32_t flags);
  int32_t orderPatrolPath(int32_t unitOrder, int32_t now, int32_t origin, _WayPath* way);
  int32_t orderPowerUp(int32_t unitOrder, int32_t origin);
  int32_t orderPowerDown(int32_t unitOrder, int32_t origin);
  int32_t orderUseSpeed(float speed);
  // MCX.EXE 2.99.7.2601 @ 0x006a99e0 ?orderOrbitPoint@MechWarrior@@QAEJVvector_3d@@@Z (MechWarrior::orderOrbitPoint):
  // empty; never called, preserved.
  int32_t orderOrbitPoint(vector_3d) { return 1; }
  int32_t orderAttackObject(int32_t unitOrder, int32_t origin, GameObject* target, int32_t type, int32_t method,
                            int32_t range, int32_t word, uint32_t flags);
  int32_t orderAttackPoint(int32_t unitOrder, int32_t origin, vector_3d point, int32_t type, int32_t method,
                           int32_t range, uint32_t flags);
  int32_t orderWithdraw(int32_t unitOrder, int32_t origin, vector_3d goal);
  int32_t orderEject(int32_t unitOrder, int32_t unused, int32_t origin);
  // MCX.EXE 2.99.7.2601 @ 0x006aa4a0 ?orderRefit@MechWarrior@@QAEJJPAVGameObject@@K@Z (MechWarrior::orderRefit)
  int32_t orderRefit(int32_t origin, GameObject* bay, uint32_t flags);
  // MCX.EXE 2.99.7.2601 @ 0x006aa630 ?orderGetFixed@MechWarrior@@QAEJJPAVGameObject@@K@Z (MechWarrior::orderGetFixed)
  int32_t orderGetFixed(int32_t origin, GameObject* bay, uint32_t flags);
  // MCX.EXE 2.99.7.2601 @ 0x006aa800 ?orderLoadIntoCarrier@MechWarrior@@QAEJJPAVGameObject@@K@Z
  // (MechWarrior::orderLoadIntoCarrier)
  int32_t orderLoadIntoCarrier(int32_t origin, GameObject* carrier, uint32_t flags);
  // MCX.EXE 2.99.7.2601 @ 0x006aa9a0 ?orderDeployElementals@MechWarrior@@QAEJJK@Z (MechWarrior::orderDeployElementals)
  int32_t orderDeployElementals(int32_t origin, uint32_t flags);
  // MCX.EXE 2.99.7.2601 @ 0x006aab20 ?orderCapture@MechWarrior@@QAEJJPAVGameObject@@K@Z (MechWarrior::orderCapture)
  int32_t orderCapture(int32_t origin, GameObject* target, uint32_t flags);
  int32_t orderUseFireRange(int32_t range);
  int32_t orderUseFireOdds(int32_t odds);
};

// The pilot's status window: an aTitleWindow, 0x4c4 bytes, vtable 0x007801d0. docs/pilots.md.
class WarriorStatusWindow : public aTitleWindow {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4c4); }
  // MCX.EXE 2.99.7.2601 @ 0x006a85e0 ??_EWarriorStatusWindow@@UAEPAXI@Z (WarriorStatusWindow::`vector deleting destructor')
  ~WarriorStatusWindow() override = default;
  using aTitleWindow::init;
  void init(int32_t x, int32_t y, int32_t w, int32_t h, MechWarrior* forWarrior);
  void resize(int32_t w, int32_t h) override;
  void draw() override;
  void handleEvent(aEvent* event) override;
  void display() override;
  // +0x134 MCX.EXE 2.99.7.2601 @ 0x006a85d0 ?getWarrior@WarriorStatusWindow@@UAEPAVMechWarrior@@XZ (WarriorStatusWindow::getWarrior)
  virtual MechWarrior* getWarrior() { return warrior; }

  MechWarrior* warrior = nullptr;  // +0x4c0
};

// MCX.EXE 2.99.7.2601 @ 0x006a99f0 ?orderOrbitObject@@YAJPAVGameObject@@@Z (orderOrbitObject) and 0x006a9a00
// ?orderUseOrbitRange@@YAJJM@Z (orderUseOrbitRange): empty, each answers 1; never called, preserved (free functions
// in the exe, beside MechWarrior::orderOrbitPoint).
inline int32_t orderOrbitObject(GameObject*) { return 1; }
inline int32_t orderUseOrbitRange(int32_t, float) { return 1; }

// Every pilot in the mission (MechWarriorManager, 8 bytes).
class MechWarriorManager {
 public:
  int32_t numWarriors = 0;              // +0x0
  uint32_t* warriorBlocks = nullptr;    // +0x4 its list (systemHeap, the original's 4-byte entries): each pilot's block
  MechWarrior** warriorList = nullptr;  // the port's: the pilots themselves

  ~MechWarriorManager() { delete[] warriorList; }
  void init(int32_t count);
  void destroy();
  void set(int32_t index, MechWarrior* warrior);
  // MCX.EXE 2.99.7.2601 @ 0x006ab680 ?get@MechWarriorManager@@QAEPAVMechWarrior@@J@Z (MechWarriorManager::get)
  // FIX (A): an index outside the list answers none (the original read past it).
  MechWarrior* get(int32_t index) { return index >= 0 && index < numWarriors ? warriorList[index] : nullptr; }
};

// From a crossable start, that point with the ground's height. Otherwise it walks half-cell steps (from from toward
// to, or from to back toward from when reverse) through uncrossable cells and returns one step past the first
// crossable one, stopping once the walk covers the from-to distance; from when the two are the same point.
// docs/pilots.md, "vectorOffset".
vector_3d vectorOffset(vector_3d from, vector_3d to, int32_t reverse);

extern int32_t LastMoveCalcErr;                // 0x007f04f0
extern float MoveMarginOfError[2];             // 0x00790e34 ({5.0, 10.0}; gamesys.fit sets them)
extern float BrainUpdateFrequency;            // 0x007932b8 (2.0)
extern float MovementUpdateFrequency;          // 0x007932bc (5.0)
extern int32_t GroupMoveTrailLen[2];           // 0x007932fc ({0, 1}; gamesys.fit sets them)
extern float DefaultAttackRadius;              // 0x0079330c (275.0)
extern int32_t InitWayPath;                    // 0x00793310 (1)
extern float FireOddsTable[5];                 // 0x007931d4 ({20, 35, 50, 65, 80}): orderUseFireOdds' odds
extern const char* const SkillsTable[4];       // 0x00793248
extern QueuedTacOrder TacOrderQueue[TAC_ORDER_QUEUE_LEN];  // 0x007e4960
extern int32_t TacOrderQueuePos;               // 0x007f04f4
extern int32_t numWarriorsInCombat;            // 0x007f04e8
extern float SkillWeightings[4];               // 0x007932dc (1, 1, 1, 1)
extern float WarriorRankScale[4];              // 0x007932ec (60, 75, 85, 999)

// MCX.EXE 2.99.7.2601 @ 0x006c7a40 (DoRefit): one round of a refit on the mover (docs/movers.md, "Refit").
int32_t DoRefit(Mover* mover, float points, float& used, int32_t ammoOnly);

// A unit's pilot's path (getMovePath). FIX (A): no pilot, no path (the original calls through null).
inline MovePath* movePathOf(MechWarrior* pilot) { return pilot != nullptr ? pilot->getMovePath() : nullptr; }
