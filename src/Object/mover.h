#pragma once
// object\mover: the base of every unit that moves, mech, vehicle and elemental (the original's
// L:\mcx\Object\Mover.cpp and the inline functions of mover.h). This is its core: the class laid out, init and
// destroy, its place and facing, its lines of fire and sensors, and its move goals, paths and path locks. The
// weapons are later stories'. docs/movers.md.
#include <cstddef>
#include <cstdint>

#include "Object/gameobj.h"
#include "Object/wchunk.h"
#include "ai/move.h"

class Appearance;
class Control;
class Dynamics;
class MechWarrior;
class SortList;
class TacticalOrder;
class MoverGroup;
class SensorSystem;
class FitIniFile;
class Team;
struct _SystemTracker;

extern float FireArc[3];                        // 0x007dfea4 a mech's, a vehicle's and an elemental's
extern int32_t NumLocationCriticalSpaces[8];    // 0x00790bdc a mech's body locations' critical spaces
extern int32_t MechSalvageChance;               // 0x00790e3c the percent chance a destroyed mech's left whole
extern float DefaultAttackRange;                // 0x00791894 getFireRange(-4)
extern int32_t SimpleMovePathRange;             // 0x0079482c the short path's window, in tiles each way
extern float ElementalTargetNoJumpDistance;     // 0x0078f100 an elemental this near its target doesn't jump
extern int32_t goalMap[39][39];                 // 0x007de670 calcMoveGoal's scores
extern int32_t LongRangeMovementEnabled[3];     // 0x007dfe98 by team: whether its pilots take the long-range map's routes
// The gunnery skill points a kill earns (handleKilledTarget): by the mech class of a mech killed (0 to 4), then a
// vehicle's (4 too) and an elemental's (5). loadMoverGameSystem's KillSkillValues.
extern float KillSkill[6];                      // 0x007e36d0
extern MoveMap* PathFindMap;                    // 0x007e36f0 the map the movers' short paths are found on

class Mover;

// A mover's network status message (0x30 bytes, vtable 0x0077db18). docs/vehicles.md.
struct StatusChunk {
  // +0x00 the vtable
  int32_t field04 = 0;   // +0x04
  uint8_t field08 = 0;   // +0x08
  int32_t field0c = 0;   // +0x0c
  int32_t field10 = 0;   // +0x10
  int32_t field14 = 0;   // +0x14
  uint8_t field18 = 0;   // +0x18
  int16_t field1a = -1;  // +0x1a
  int16_t field1c = -1;  // +0x1c
  int32_t field20 = 0;   // +0x20
  int32_t field24 = 0;   // +0x24
  int32_t field28 = 0;   // +0x28
  uint32_t data = 0;     // +0x2c Mover +0x20c (Mover::init clears it, StatusChunk::init doesn't)

  // MCX.EXE 2.99.7.2601 @ 0x00685460 ??2StatusChunk@@SAPAXI@Z (StatusChunk::operator new)
  static void* operator new(size_t size) noexcept;
  // MCX.EXE 2.99.7.2601 @ 0x00685490 ??3StatusChunk@@SAXPAX@Z (StatusChunk::operator delete)
  static void operator delete(void* p) noexcept;

  void init();
  // MCX.EXE 2.99.7.2601 @ 0x006854c0 ?build@StatusChunk@@UAEXPAVMover@@@Z (StatusChunk::build)
  void build(Mover* mover);
  // MCX.EXE 2.99.7.2601 @ 0x006854d0 ?pack@StatusChunk@@UAEXPAVMover@@@Z (StatusChunk::pack)
  void pack(Mover* mover);
  // MCX.EXE 2.99.7.2601 @ 0x00685630 ?unpack@StatusChunk@@UAEXPAVMover@@@Z (StatusChunk::unpack)
  void unpack(Mover* mover);
  // MCX.EXE 2.99.7.2601 @ 0x006857e0 ?equalTo@StatusChunk@@QAEHPAV1@@Z (StatusChunk::equalTo)
  int32_t equalTo(StatusChunk* other);
};
extern int32_t StatusChunkUnpackErr;  // 0x007e36fc

// MCX.EXE 2.99.7.2601 @ 0x006848a0 ?DebugStatusChunk@@YAXPAVMover@@PAVStatusChunk@@1@Z (DebugStatusChunk)
void DebugStatusChunk(Mover* mover, StatusChunk* first, StatusChunk* second);
// StatusChunk::equalTo's call of it (0x00685886): no mover.
void statusChunkDebug(StatusChunk* first, StatusChunk* second);

struct StatusChunkHooks {
  void (*debugStatusChunk)(StatusChunk* first, StatusChunk* second) = statusChunkDebug;
};
extern StatusChunkHooks statusChunkHooks;

// An inventory item (0x1c bytes): its part in the master list, and a block at +0x18 from objectCache.
// docs/movers.md, "The inventory".
struct MoverInventoryItem {
  uint8_t masterId = 0;       // +0x00 (setTeam passes it to the team's ECM and jammers)
  uint8_t health = 0;         // +0x01 its part's (the master list's +0x41)
  uint8_t field02[2] = {};    // +0x02 (init(FitIniFile) leaves them)
  int32_t broken = 0;         // +0x04 not 0: it no longer works
  uint8_t facesForward = 0;   // +0x08 a weapon's FacesForward
  uint8_t field09 = 0;        // +0x09 (init(FitIniFile) leaves it)
  int16_t startAmount = 0;    // +0x0a ammo: the amount it came with
  int16_t amount = 0;         // +0x0c ammo: the amount left (the others' 1)
  int16_t ammoType = 0;       // +0x0e a weapon's ammo type, its index in the ammo totals (-1 none)
  float readyTime = 0;        // +0x10 a weapon's: when it is ready again
  uint8_t field14 = 0;        // +0x14 (init(FitIniFile)'s 0xff)
  uint8_t field15 = 0;        // +0x15 (init(FitIniFile) leaves it)
  int16_t effectiveness = 0;  // +0x16 a weapon's: its damage over its recycle time, times its long range
  void* data = nullptr;       // +0x18 a weapon's range ratings (NumRangeRatings pairs of words)
};
static_assert(offsetof(MoverInventoryItem, broken) == 4 && offsetof(MoverInventoryItem, ammoType) == 0xe &&
                  offsetof(MoverInventoryItem, effectiveness) == 0x16 && offsetof(MoverInventoryItem, data) == 0x18,
              "the item's fields at the original's offsets");

// A body location (0x14 bytes): a block at +0x08 from objectCache.
struct MoverBodyLocation {
  uint8_t field00[8] = {};
  void* data = nullptr;      // +0x08
  float curStructure = 0;    // +0x0c the internal structure left (a refit mends it)
  uint8_t field10 = 0;       // +0x10
  uint8_t maxStructure = 0;  // +0x11
  uint8_t state = 0;         // +0x12 0 sound, 1 damaged, 2 destroyed
  uint8_t field13 = 0;       // +0x13
};

// An armor location (8 bytes, the block at +0x10c): what is left, and the most it holds. A refit vehicle's fifth
// holds its refit points (GroundVehicle::getRefitPoints).
struct MoverArmorLocation {
  float cur;  // +0x00
  uint8_t max;  // +0x04
  uint8_t field05[3];
};

// ---- Mover: 0x8a0 bytes, class 8, vtable 0x0077d7ac.
class Mover : public BigGameObject {
 public:
  int32_t field84 = 0;                     // +0x84 (init leaves it)
  vector_3d positionNormal{};              // +0x88 the ground's normal where it stands
  vector_3d velocity{};                    // +0x94
  frame_of_ref frame{UnitX, UnitY, UnitZ};  // +0xa0 reset to the world's by the constructor
  char* ifaceName = nullptr;               // +0xc4 the interface's name for it, a systemHeap copy
  char name[0x24] = {};                    // +0xc8 (init leaves it)
  float damageRateTally = 0;               // +0xec
  float damageRateCheckTime = 1.0f;        // +0xf0
  float field_f4 = 0;                      // +0xf4
  MoverBodyLocation* body = nullptr;       // +0xf8 heapObjectNew(objectCache), 0x14 a location
  int8_t numBodyLocations = 0;             // +0xfc
  int32_t field100 = 0;                    // +0x100
  uint8_t field104[8] = {};                // +0x104 (init leaves them)
  void* armor = nullptr;                   // +0x10c from objectCache
  uint8_t numArmorLocations = 0;           // +0x110
  MoverInventoryItem* inventory = nullptr;  // +0x114 heapObjectNew(objectCache), 0x1c an item
  uint8_t numOther = 0;                    // +0x118 the inventory: the non-weapon items, then
  uint8_t numWeapons = 0;                  // +0x119 the weapons,
  uint8_t numAmmos = 0;                    // +0x11a then the ammo (destroy frees the first two kinds' blocks)
  int32_t* ammoTypeTotals = nullptr;       // +0x11c from objectCache: 3 words an ammo type
  int8_t numAmmoTypes = 0;                 // +0x120
  MechWarrior* pilot = nullptr;            // +0x124
  SensorSystem* sensor = nullptr;          // +0x128
  _SystemTracker* jammer = nullptr;        // +0x12c the team's jammer it carries
  _SystemTracker* ecm = nullptr;           // +0x130 the team's ECM it carries
  uint8_t field134[4] = {0xff, 0xff, 0xff, 0xff};  // +0x134 inventory indices (0xff none)
  uint8_t ecmItem = 0xff;                  // +0x138 the ECM's inventory index
  uint8_t field139 = 0xff;                 // +0x139
  uint8_t jammerItem = 0xff;               // +0x13a the jammer's inventory index
  uint8_t field13b = 0;                    // +0x13b
  float minRange = 0;                      // +0x13c the largest of its weapons' minimum ranges (init leaves it)
  uint8_t longRangeWeapon = 0;             // +0x140 its longest-range weapon's inventory index, 0xff none
  uint8_t shortRangeWeapon = 0;            // +0x141 its shortest-range weapon's, 0xff none (init leaves it)
  uint8_t field142[2] = {};                // +0x142 (init leaves them)
  float maxWeaponEffectiveness = 0;        // +0x144 its weapons' effectiveness, all of them (init leaves it)
  float weaponEffectiveness = 0;           // +0x148 its working weapons' (init leaves it)
  float optimalRange = -1.0f;              // +0x14c getFireRange(-1)
  uint8_t field150[0x20] = {};             // +0x150 (init leaves them)
  float field170 = -1.0f;                  // +0x170
  int32_t field174 = 0;                    // +0x174
  float maxMoveSpeed = 0;                  // +0x178 calcMovePath's speed (init writes 0)
  int32_t shutDownThisFrame = 0;           // +0x17c set by shutDown
  int32_t startUpThisFrame = 0;            // +0x180 set by startUp
  int32_t disableThisFrame = 0;            // +0x184 set by disable
  MoverGroup* group = nullptr;             // +0x188
  int32_t field18c = -1;                   // +0x18c
  int32_t field190 = -1;                   // +0x190
  int8_t commanderId = 0;                  // +0x194
  int32_t pilotCheckModifier = -1;         // +0x198 forcePilotingCheck makes a negative one 0
  int32_t field19c = 0;                    // +0x19c
  int32_t field1a0 = 0;                    // +0x1a0
  int32_t field1a4 = 0;                    // +0x1a4
  int32_t field1a8 = 0;                    // +0x1a8
  int32_t field1ac = 0;                    // +0x1ac
  float field1b0 = -1.0f;                  // +0x1b0
  float effectivenessTime = 0;             // +0x1b4 when calcWeaponEffectiveness last ran
  int32_t field1b8 = 0;                    // +0x1b8
  GameObject* challenger = nullptr;        // +0x1bc setChallenger's, getChallenger lets it go once disabled
  uint8_t field1c0 = 0xff;                 // +0x1c0
  Appearance* appearance = nullptr;        // +0x1c4
  Control* control = nullptr;              // +0x1c8
  Dynamics* dynamics = nullptr;            // +0x1cc
  int32_t field1d0 = 0;                    // +0x1d0
  char* netPlayerName = nullptr;           // +0x1d4 a network game's: 0x100 bytes from objectTypeCache
  int32_t localMoverId = -1;               // +0x1d8 not negative for a mover this machine runs
  int32_t netRosterIndex = -1;             // +0x1dc
  StatusChunk statusChunk;                 // +0x1e0
  MoveChunk moveChunk{};                   // +0x210
  int32_t numWeaponFireChunks[2] = {};     // +0x268
  uint32_t weaponFireChunks[2][0x80] = {};  // +0x270 (init leaves them)
  int32_t numCriticalHitChunks[2] = {};    // +0x670
  uint8_t criticalHitChunks[2][0x80] = {};  // +0x678 (init leaves them)
  int32_t numRadioChunks[2] = {};          // +0x778
  uint8_t radioChunks[2][8] = {};          // +0x780 (init leaves them)
  int32_t field790 = 0;                    // +0x790
  float field794 = 1.0f;                   // +0x794
  uint8_t field798[4] = {};                // +0x798 (init leaves it)
  int32_t checkMapEdge = 0;                // +0x79c setPosition tells its type when it's off the map's diamond
  int32_t field7a0 = 0;                    // +0x7a0
  int32_t field7a4 = 0;                    // +0x7a4
  int32_t field7a8 = 0;                    // +0x7a8
  int32_t field7ac = 0;                    // +0x7ac (init leaves it)
  vector_3d lastValidPosition{};           // +0x7b0 (init leaves it)
  int32_t field7bc = 0;                    // +0x7bc (init leaves it)
  float lastHustleTime = -999.0f;          // +0x7c0 when it last stood on a bridge or ford (updateHustleTime)
  uint8_t field7c4[4] = {};                // +0x7c4 (init leaves them)
  float field7c8 = 0;                      // +0x7c8 (init leaves it; an elemental's init(type) sets 1000)
  GameObject* refitPartner = nullptr;      // +0x7cc the unit refitting it, or that it refits (TacticalOrder 0x16, 0x17)
  int32_t crashAvoidSelf = 1;              // +0x7d0
  int32_t crashAvoidPath = 1;              // +0x7d4
  int32_t crashBlockSelf = 1;              // +0x7d8 the lock's radius where it stands (updatePathLock)
  int32_t crashBlockPath = 1;              // +0x7dc the steps ahead it locks (updatePathLock)
  float crashYieldTime = 1.5f;             // +0x7e0
  int32_t pathLockLength = 0;              // +0x7e4 the steps locked in pathLockList
  int32_t pathLockList[10][4] = {};        // +0x7e8 each locked step's tile row, col, cell row, col
  int32_t overlayWeightClass = 0;          // +0x888
  float timeToClearSelection = 0;          // +0x88c
  float stationaryTime = 0;                // +0x890 how long the target has stood still (init leaves it)
  GameObject* stationaryTarget = nullptr;  // +0x894 the target calcAttackChance counts it for (init leaves it)
  int32_t salvageRoll = -999;              // +0x898 RollDice(MechSalvageChance) once, -999 before
  int32_t field89c = 0;                    // +0x89c

  static int32_t numMovers;   // 0x007e36f4
  static SortList* sortList;  // 0x007e36f8 made by the first mover's init (100 entries), let go with the last

  Mover() { objectClass = 8; }
  // MCX.EXE 2.99.7.2601 @ 0x0065bb70 ??_EMover@@UAEPAXI@Z (Mover's vector deleting destructor)
  ~Mover() override { Mover::destroy(); }

  // ---- BaseObject's, GameObject's and BigGameObject's, overridden.
  void init() override;
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x0065b7a0 ?getAppearance@Mover@@UAEPAVAppearance@@XZ (Mover::getAppearance)
  void* getAppearance() override { return appearance; }
  // MCX.EXE 2.99.7.2601 @ 0x0065bb00 ?getPositionFromHS@Mover@@UAE?AVvector_3d@@K@Z (Mover::getPositionFromHS)
  vector_3d getPositionFromHS(uint32_t) override { return {0.0f, 0.0f, 0.0f}; }
  // MCX.EXE 2.99.7.2601 @ 0x0065bb40 ?underPlayerControl@Mover@@UAEHXZ (Mover::underPlayerControl)
  int32_t underPlayerControl() override { return 1; }
  int32_t getGroupId() override;
  void setAwake(int32_t awake) override;
  void setPartId(int32_t id) override;
  vector_3d relativePosition(float angle, float distance, uint32_t flags) override;
  void setPosition(const vector_3d& newPosition) override;
  // MCX.EXE 2.99.7.2601 @ 0x0065b600 ?getVelocity@Mover@@UAE?AVvector_3d@@XZ (Mover::getVelocity)
  vector_3d getVelocity() override { return velocity; }
  // MCX.EXE 2.99.7.2601 @ 0x0065b630 ?setVelocity@Mover@@UAEXAAVvector_3d@@@Z (Mover::setVelocity)
  // Copies the other way: the mover's velocity into the caller's vector (docs/movers.md, "Quirks").
  void setVelocity(const vector_3d& newVelocity) override { const_cast<vector_3d&>(newVelocity) = velocity; }
  // MCX.EXE 2.99.7.2601 @ 0x0065b660 ?getFrame@Mover@@UAE?AVframe_of_ref@@XZ (Mover::getFrame)
  frame_of_ref getFrame() override { return frame; }
  // MCX.EXE 2.99.7.2601 @ 0x0065b6d0 ?setFrame@Mover@@UAEXAAVframe_of_ref@@@Z (Mover::setFrame)
  void setFrame(const frame_of_ref& newFrame) override { frame = newFrame; }
  void setAlignment(int32_t newAlignment) override;
  void setCommanderId(int32_t id) override;
  // MCX.EXE 2.99.7.2601 @ 0x0065b880 ?getCommanderId@Mover@@UAEJXZ (Mover::getCommanderId)
  int32_t getCommanderId() override { return commanderId; }
  int32_t lineOfSight(GameObject* target) override;
  int32_t lineOfSight(vector_3d target) override;
  int32_t lineOfFire(GameObject* target) override;
  float relFacingTo(vector_3d goal, int32_t isMover) override;
  float relViewFacingTo(vector_3d goal) override;
  void setSelected(int32_t set) override;
  int32_t isWithdrawing() override;
  // +0x54 MCX.EXE 2.99.7.2601 @ 0x00687290 ?reduceAntiMissileAmmo@Mover@@UAEXJ@Z (Mover::reduceAntiMissileAmmo)
  void reduceAntiMissileAmmo(int32_t shots) override;
  // +0x58 MCX.EXE 2.99.7.2601 @ 0x006872e0 ?fireAntiMissileSystem@Mover@@UAEJJAAJ@Z (Mover::fireAntiMissileSystem)
  int32_t fireAntiMissileSystem(int32_t missiles, int32_t& shot) override;
  // +0x190 MCX.EXE 2.99.7.2601 @ 0x00687d40 ?isRevealed@Mover@@UAEHXZ (Mover::isRevealed)
  int32_t isRevealed() override;
  // MCX.EXE 2.99.7.2601 @ 0x0065b890 ?getPilot@Mover@@UAEPAVMechWarrior@@XZ (Mover::getPilot)
  MechWarrior* getPilot() override { return pilot; }
  int32_t setTeam(Team* newTeam) override;
  int32_t getVitalInfo(void* info) override;
  // MCX.EXE 2.99.7.2601 @ 0x00687ff0 ?getProbeEffect@Mover@@QAEMXZ (Mover::getProbeEffect)
  float getProbeEffect();

  // ---- Mover's own, in its vtable's order (the slots this story ports; the rest are later stories').
  using BaseObject::setPartId;
  // +0x1d0: the id from a squad's, a group's and a mover's numbers.
  virtual void setPartId(int32_t squad, int32_t group, int32_t mover);
  // +0x1d4 MCX.EXE 2.99.7.2601 @ 0x0065b6c0 ?getSpeedState@Mover@@UAEJXZ (Mover::getSpeedState)
  virtual int32_t getSpeedState() { return 0; }
  virtual float getTerrainAngle();  // +0x1d8
  virtual float getVelocityTilt();  // +0x1dc
  virtual int32_t lineOfFire(vector_3d target);  // +0x1e0
  virtual void lineOfSensor(GameObject* target, int32_t& terrainBlocks, int32_t& objectBlocks);  // +0x1e4
  // +0x1e8 MCX.EXE 2.99.7.2601 @ 0x00686ca0 ?handleTacticalOrder@Mover@@UAEJVTacticalOrder@@JH@Z (Mover::handleTacticalOrder)
  virtual int32_t handleTacticalOrder(TacticalOrder order, int32_t priority, int32_t pack);
  // +0x1ec MCX.EXE 2.99.7.2601 @ 0x006873c0 ?pilotingCheck@Mover@@UAEXKM@Z (Mover::pilotingCheck)
  virtual void pilotingCheck(uint32_t, float) { field1a8 = 0; }
  // +0x1f0 MCX.EXE 2.99.7.2601 @ 0x0065b7b0 ?forcePilotingCheck@Mover@@UAEXXZ (Mover::forcePilotingCheck)
  virtual void forcePilotingCheck() {
    if (pilotCheckModifier < 0) pilotCheckModifier = 0;
  }
  // +0x1f4 MCX.EXE 2.99.7.2601 @ 0x0065b7d0 ?canFireWeapons@Mover@@UAEHXZ (Mover::canFireWeapons)
  virtual int32_t canFireWeapons() { return 1; }
  // +0x1f8 MCX.EXE 2.99.7.2601 @ 0x006873d0 ?updateDamageTakenRate@Mover@@UAEXXZ (Mover::updateDamageTakenRate)
  virtual void updateDamageTakenRate();
  // +0x1fc MCX.EXE 2.99.7.2601 @ 0x0065b7e0 ?checkShortRangeCollision@Mover@@UAEJXZ (Mover::checkShortRangeCollision)
  virtual int32_t checkShortRangeCollision() { return 4; }
  // +0x200 MCX.EXE 2.99.7.2601 @ 0x0065b7f0 ?setOverlayWeightClass@Mover@@UAEXJ@Z (Mover::setOverlayWeightClass)
  virtual void setOverlayWeightClass(int32_t weightClass) { overlayWeightClass = weightClass; }
  // +0x204 MCX.EXE 2.99.7.2601 @ 0x0065b800 ?getOverlayWeightClass@Mover@@UAEJXZ (Mover::getOverlayWeightClass)
  virtual int32_t getOverlayWeightClass() { return overlayWeightClass; }
  // +0x208 MCX.EXE 2.99.7.2601 @ 0x0065b810 ?getStopInfo@Mover@@UAEXAAM0@Z (Mover::getStopInfo)
  virtual void getStopInfo(float&, float&) {}
  virtual int32_t getPathLocked(int32_t row, int32_t col, int32_t cellRow, int32_t cellCol, int32_t radius);  // +0x20c
  virtual void setPathLock(int32_t row, int32_t col, int32_t cellRow, int32_t cellCol, int32_t set,
                           int32_t radius);  // +0x210
  virtual int32_t getAdjacentCellPathLocked(int32_t row, int32_t col, int32_t cellRow, int32_t cellCol,
                                            int32_t dir);  // +0x214
  virtual void updatePathLock(int32_t set);                      // +0x218
  virtual int32_t getPathRangeLock(int32_t range, int32_t* lockingMover);     // +0x21c
  virtual int32_t setPathRangeLock(int32_t set, int32_t range);  // +0x220
  virtual int32_t getPathRangeBlocked(int32_t range, int32_t* blockingMover);  // +0x224
  // +0x228 MCX.EXE 2.99.7.2601 @ 0x0065b820 ?crashAvoidanceSystem@Mover@@UAEJXZ (Mover::crashAvoidanceSystem)
  virtual int32_t crashAvoidanceSystem() { return 0; }
  virtual void updateHustleTime();  // +0x22c
  // +0x230 MCX.EXE 2.99.7.2601 @ 0x0065b830 ?mineCheck@Mover@@UAEXXZ (Mover::mineCheck)
  virtual void mineCheck() {}
  // +0x234 MCX.EXE 2.99.7.2601 @ 0x0065b840 ?updateMovement@Mover@@UAEXXZ (Mover::updateMovement)
  virtual void updateMovement() {}
  virtual int32_t bounceToAdjCell();  // +0x238
  virtual int32_t setGroup(MoverGroup* newGroup);  // +0x23c
  virtual void setPilot(MechWarrior* newPilot);   // +0x240
  // +0x244 MCX.EXE 2.99.7.2601 @ 0x00687760 ?updateWeaponFireChunks@Mover@@UAEJJ@Z (Mover::updateWeaponFireChunks)
  virtual int32_t updateWeaponFireChunks(int32_t which);
  // MCX.EXE 2.99.7.2601 @ 0x006875c0 ?addWeaponFireChunk@Mover@@QAEXJPAVWeaponFireChunk@@@Z (Mover::addWeaponFireChunk)
  // Packs a shot's chunk and queues its word for the other machines (which 0 or 1). FIX (A): a full queue or a which past 1 queues nothing.
  void addWeaponFireChunk(int32_t which, WeaponFireChunk* chunk);
  // +0x248 MCX.EXE 2.99.7.2601 @ 0x00687b70 ?updateCriticalHitChunks@Mover@@UAEJJ@Z (Mover::updateCriticalHitChunks)
  virtual int32_t updateCriticalHitChunks(int32_t which);
  // +0x24c MCX.EXE 2.99.7.2601 @ 0x00687c90 ?updateRadioChunks@Mover@@UAEJJ@Z (Mover::updateRadioChunks)
  virtual int32_t updateRadioChunks(int32_t which);
  // MCX.EXE 2.99.7.2601 @ 0x00687a50 ?addCriticalHitChunk@Mover@@QAEJJJJ@Z (Mover::addCriticalHitChunk)
  int32_t addCriticalHitChunk(int32_t which, int32_t part, int32_t critical);
  // MCX.EXE 2.99.7.2601 @ 0x006875a0 ?clearWeaponFireChunks@Mover@@QAEJJ@Z (Mover::clearWeaponFireChunks)
  int32_t clearWeaponFireChunks(int32_t which);
  // MCX.EXE 2.99.7.2601 @ 0x00687630 ?addWeaponFireChunks@Mover@@QAEJJPAKJ@Z (Mover::addWeaponFireChunks)
  int32_t addWeaponFireChunks(int32_t which, uint32_t* words, int32_t count);
  // MCX.EXE 2.99.7.2601 @ 0x00687710 ?grabWeaponFireChunks@Mover@@QAEJJPAKJ@Z (Mover::grabWeaponFireChunks)
  int32_t grabWeaponFireChunks(int32_t which, uint32_t* words, int32_t most);
  // MCX.EXE 2.99.7.2601 @ 0x00687a30 ?clearCriticalHitChunks@Mover@@QAEJJ@Z (Mover::clearCriticalHitChunks)
  int32_t clearCriticalHitChunks(int32_t which);
  // MCX.EXE 2.99.7.2601 @ 0x00687ab0 ?addCriticalHitChunks@Mover@@QAEJJPAEJ@Z (Mover::addCriticalHitChunks)
  int32_t addCriticalHitChunks(int32_t which, uint8_t* bytes, int32_t count);
  // MCX.EXE 2.99.7.2601 @ 0x00687b30 ?grabCriticalHitChunks@Mover@@QAEJJPAE@Z (Mover::grabCriticalHitChunks)
  int32_t grabCriticalHitChunks(int32_t which, uint8_t* bytes);
  // MCX.EXE 2.99.7.2601 @ 0x00687b90 ?clearRadioChunks@Mover@@QAEJJ@Z (Mover::clearRadioChunks)
  int32_t clearRadioChunks(int32_t which);
  // MCX.EXE 2.99.7.2601 @ 0x00687bb0 ?addRadioChunk@Mover@@QAEJJE@Z (Mover::addRadioChunk)
  int32_t addRadioChunk(int32_t which, uint8_t message);
  // MCX.EXE 2.99.7.2601 @ 0x00687c00 ?addRadioChunks@Mover@@QAEJJPAEJ@Z (Mover::addRadioChunks)
  int32_t addRadioChunks(int32_t which, uint8_t* bytes, int32_t count);
  // MCX.EXE 2.99.7.2601 @ 0x00687c50 ?grabRadioChunks@Mover@@QAEJJPAE@Z (Mover::grabRadioChunks)
  int32_t grabRadioChunks(int32_t which, uint8_t* bytes);
  // +0x250 MCX.EXE 2.99.7.2601 @ 0x0065b8a0 ?getStatusChunk@Mover@@UAEPAVStatusChunk@@XZ (Mover::getStatusChunk)
  virtual StatusChunk* getStatusChunk() { return &statusChunk; }
  // +0x254 MCX.EXE 2.99.7.2601 @ 0x0065b8b0 ?buildStatusChunk@Mover@@UAEJXZ (Mover::buildStatusChunk)
  virtual int32_t buildStatusChunk() { return 0; }
  // +0x258 MCX.EXE 2.99.7.2601 @ 0x0065b8c0 ?handleStatusChunk@Mover@@UAEJJK@Z (Mover::handleStatusChunk)
  virtual int32_t handleStatusChunk(int32_t, uint32_t) { return 0; }
  // +0x25c MCX.EXE 2.99.7.2601 @ 0x0065b8d0 ?getMoveChunk@Mover@@UAEPAVMoveChunk@@XZ (Mover::getMoveChunk)
  virtual MoveChunk* getMoveChunk() { return &moveChunk; }
  // +0x260 MCX.EXE 2.99.7.2601 @ 0x0065b8e0 ?buildMoveChunk@Mover@@UAEJXZ (Mover::buildMoveChunk)
  virtual int32_t buildMoveChunk() { return 0; }
  // +0x264 MCX.EXE 2.99.7.2601 @ 0x0065b8f0 ?handleMoveChunk@Mover@@UAEJK@Z (Mover::handleMoveChunk)
  virtual int32_t handleMoveChunk(uint32_t) { return 0; }
  // +0x268 MCX.EXE 2.99.7.2601 @ 0x0065b900 ?calcCV@Mover@@UAEJH@Z (Mover::calcCV)
  virtual int32_t calcCV(int) { return 0; }
  // +0x270 MCX.EXE 2.99.7.2601 @ 0x0065b910 ?getBodyState@Mover@@UAEJXZ (Mover::getBodyState)
  virtual int32_t getBodyState() { return -1; }
  // +0x274 MCX.EXE 2.99.7.2601 @ 0x0065b920 ?getTotalEffectiveness@Mover@@UAEMXZ (Mover::getTotalEffectiveness)
  virtual float getTotalEffectiveness() { return 0.0f; }
  // +0x278: start's nearest passable point on the way to goal.
  virtual int32_t calcOffsetMoveGoal(vector_3d start, vector_3d goal, vector_3d& result);
  // +0x27c: where to stand to reach target (or goal), result written.
  virtual int32_t calcMoveGoal(GameObject* target, vector_3d goal, int32_t, int32_t, int32_t, int32_t,
                               vector_3d& result, uint32_t params);
  // +0x280: a long route's step, a path across area's sector to its door.
  virtual int32_t calcMovePath(MovePath* path, vector_3d start, int32_t area, int32_t door, vector_3d wayPoint,
                               vector_3d* goal, int32_t* cellReached, uint32_t params);
  // +0x284: a path to a point.
  virtual int32_t calcMovePath(MovePath* path, int32_t pathType, vector_3d start, vector_3d goal, int32_t* cellReached,
                               uint32_t params);
  virtual int32_t calcEscapePath(MovePath* path, vector_3d start, vector_3d goal, int32_t* cellReached,
                                 uint32_t params, vector_3d& escapeGoal);  // +0x288
  // +0x290 MCX.EXE 2.99.7.2601 @ 0x0068b360 ?weaponLocked@Mover@@UAEMJVvector_3d@@@Z (Mover::weaponLocked)
  virtual float weaponLocked(int32_t, vector_3d goal) { return relFacingTo(goal, -1); }
  // +0x298 MCX.EXE 2.99.7.2601 @ 0x0068b420 ?getWeaponsReady@Mover@@UAEJPAJJ@Z (Mover::getWeaponsReady)
  virtual int32_t getWeaponsReady(int32_t* list, int32_t count);
  // +0x29c MCX.EXE 2.99.7.2601 @ 0x0068b4f0 ?getWeaponsLocked@Mover@@UAEJPAJJ@Z (Mover::getWeaponsLocked)
  virtual int32_t getWeaponsLocked(int32_t* list, int32_t count);
  // +0x2a0 MCX.EXE 2.99.7.2601 @ 0x0068b660 ?getWeaponsInRange@Mover@@UAEJPAJJM@Z (Mover::getWeaponsInRange)
  virtual int32_t getWeaponsInRange(int32_t* list, int32_t count, float distance);
  // MCX.EXE 2.99.7.2601 @ 0x0068c2b0 ?tallyAmmo@Mover@@UAEJJ@Z (Mover::tallyAmmo)
  virtual int32_t tallyAmmo(int32_t masterId);
  // +0x2fc MCX.EXE 2.99.7.2601 @ 0x0068c540 ?sortWeapons@Mover@@UAEJPAJ0JJH@Z (Mover::sortWeapons)
  virtual int32_t sortWeapons(int32_t* list, int32_t* chances, int32_t count, int32_t notAll, int32_t unused);
  // MCX.EXE 2.99.7.2601 @ 0x00687df0 ?enemyRevealed@Mover@@QAEHXZ (Mover::enemyRevealed)
  int32_t enemyRevealed();
  // MCX.EXE 2.99.7.2601 @ 0x00687ea0 ?getDamageClass@Mover@@UAEXAAJAAH@Z (Mover::getDamageClass)
  virtual void getDamageClass(int32_t& damageClass, int32_t& destroyed);
  // MCX.EXE 2.99.7.2601 @ 0x00687fa0 ?getEcmEffect@Mover@@QAEMXZ (Mover::getEcmEffect)
  float getEcmEffect();
  // MCX.EXE 2.99.7.2601 @ 0x00688040 ?getVisualRange@Mover@@QAEMXZ (Mover::getVisualRange)
  float getVisualRange();
  // MCX.EXE 2.99.7.2601 @ 0x00688050 ?setChallenger@Mover@@QAEXPAVGameObject@@@Z (Mover::setChallenger)
  void setChallenger(GameObject* challenger);
  // MCX.EXE 2.99.7.2601 @ 0x00688060 ?getChallenger@Mover@@QAEPAVGameObject@@XZ (Mover::getChallenger)
  GameObject* getChallenger();
  // MCX.EXE 2.99.7.2601 @ 0x0068b340 ?getContacts@Mover@@UAEJPAJJJ@Z (Mover::getContacts)
  virtual int32_t getContacts(int32_t* list, int32_t flags, int32_t sortType);
  // MCX.EXE 2.99.7.2601 @ 0x00686b10 ?handleEvent@Mover@@UAEJPAVObjectEvent@@@Z (Mover::handleEvent)
  int32_t handleEvent(ObjectEvent* event) override;
  // +0x2a4 MCX.EXE 2.99.7.2601 @ 0x0068b760 ?getWeaponShots@Mover@@UAEJJ@Z (Mover::getWeaponShots)
  virtual int32_t getWeaponShots(int32_t weaponIndex);
  // +0x2a8 MCX.EXE 2.99.7.2601 @ 0x0068b7d0 ?getWeaponAmmoLevel@Mover@@UAEMJ@Z (Mover::getWeaponAmmoLevel) (its ST0)
  double getWeaponAmmoLevel(int32_t weaponIndex);
  // +0x2c4 MCX.EXE 2.99.7.2601 @ 0x0068c150 ?getMaxFireRange@Mover@@UAEMXZ (Mover::getMaxFireRange)
  virtual float getMaxFireRange();
  // +0x2ac MCX.EXE 2.99.7.2601 @ 0x0068b820 ?calcWeaponEffectiveness@Mover@@UAEXH@Z (Mover::calcWeaponEffectiveness)
  virtual void calcWeaponEffectiveness(int32_t setMax);
  // +0x2b8 MCX.EXE 2.99.7.2601 @ 0x0068bc40 ?calcOptimalRange@Mover@@UAEHPAVGameObject@@@Z (Mover::calcOptimalRange)
  // The range it likes to fight at, for the target (none: its pilot's last one): 1 when that changed.
  virtual int32_t calcOptimalRange(GameObject* target);
  // +0x2b4 MCX.EXE 2.99.7.2601 @ 0x0068ba50 ?calcAmmoTotals@Mover@@UAEXXZ (Mover::calcAmmoTotals)
  virtual void calcAmmoTotals();
  // +0x2b0 MCX.EXE 2.99.7.2601 @ 0x0068b950 ?calcWeaponRangeRatings@Mover@@UAEXXZ (Mover::calcWeaponRangeRatings)
  virtual void calcWeaponRangeRatings();
  // +0x2bc MCX.EXE 2.99.7.2601 @ 0x0068bf70 ?calcLongestRangeWeapon@Mover@@UAEJXZ (Mover::calcLongestRangeWeapon)
  virtual int32_t calcLongestRangeWeapon();
  virtual float getFireRange(int32_t which);  // +0x2c0
  // +0x2c8 MCX.EXE 2.99.7.2601 @ 0x0068c160 ?isWeaponIndex@Mover@@UAEHJ@Z (Mover::isWeaponIndex)
  virtual int32_t isWeaponIndex(int32_t itemIndex) {
    return itemIndex >= numOther && itemIndex < numOther + numWeapons ? 1 : 0;
  }
  // +0x2d4 MCX.EXE 2.99.7.2601 @ 0x0068c1a0 ?isWeaponMissile@Mover@@UAEHJ@Z (Mover::isWeaponMissile)
  virtual int32_t isWeaponMissile(int32_t itemIndex);
  // +0x294 MCX.EXE 2.99.7.2601 @ 0x0068b390 ?weaponInRange@Mover@@UAEJJM@Z (Mover::weaponInRange)
  // 0 out of range or under the minimum, 2 short, 3 medium, 4 long (a weapon's range classes against the distance).
  virtual int32_t weaponInRange(int32_t itemIndex, float distance);
  // +0x2d0 MCX.EXE 2.99.7.2601 @ 0x0068c230 ?isWeaponWorking@Mover@@UAEHJ@Z (Mover::isWeaponWorking)
  virtual int32_t isWeaponWorking(int32_t itemIndex);
  // +0x2cc MCX.EXE 2.99.7.2601 @ 0x0068c1e0 ?isWeaponReady@Mover@@UAEHJ@Z (Mover::isWeaponReady)
  virtual int32_t isWeaponReady(int32_t itemIndex);
  // +0x2d8 MCX.EXE 2.99.7.2601 @ 0x0068c270 ?startWeaponRecycle@Mover@@UAEXJ@Z (Mover::startWeaponRecycle)
  virtual void startWeaponRecycle(int32_t itemIndex);
  // +0x2e0 MCX.EXE 2.99.7.2601 @ 0x0068c3f0 ?reduceAmmo@Mover@@UAEJJJ@Z (Mover::reduceAmmo)
  virtual int32_t reduceAmmo(int32_t ammoMasterId, int32_t amount);
  // +0x2e4 MCX.EXE 2.99.7.2601 @ 0x0065b930 ?getNumAmmoTypes@Mover@@UAEJXZ (Mover::getNumAmmoTypes)
  virtual int32_t getNumAmmoTypes() { return numAmmoTypes; }
  virtual int32_t getAmmoType(int32_t ammoIndex);       // +0x2e8
  virtual int32_t getAmmoTypeTotal(int32_t ammoIndex);  // +0x2ec
  virtual int32_t getAmmoTypeStart(int32_t ammoIndex);  // +0x2f0
  // +0x2f4 MCX.EXE 2.99.7.2601 @ 0x0068c4f0 ?deductWeaponShot@Mover@@UAEXJJ@Z (Mover::deductWeaponShot)
  virtual void deductWeaponShot(int32_t itemIndex, int32_t shots);
  // +0x2f8 MCX.EXE 2.99.7.2601 @ 0x0068c310 ?needsRefit@Mover@@UAEHH@Z (Mover::needsRefit)
  // A mech with no refit under way and something short: armor or structure (not when ammoOnly), or ammo.
  virtual int32_t needsRefit(int32_t ammoOnly);
  // +0x300 MCX.EXE 2.99.7.2601 @ 0x0068c770 ?calcAttackChance@Mover@@UAEMPAVGameObject@@JMJMPAJPAVvector_3d@@@Z
  // MCX.EXE 2.99.7.2601 @ 0x0068c770 ?calcAttackChance@Mover@@UAEMPAVGameObject@@JMJMPAJPAVvector_3d@@@Z (its ST0, before a float)
  double attackChanceExact(GameObject* target, int32_t aimLocation, int32_t weapon, float modifiers, int32_t* rangeClass,
                           vector_3d* targetPoint);
  virtual float calcAttackChance(GameObject* target, int32_t aimLocation, float range, int32_t weapon, float modifiers,
                                 int32_t* rangeClass, vector_3d* targetPoint);
  // +0x304 MCX.EXE 2.99.7.2601 @ 0x0065b9a0 ?calcAttackModifier@Mover@@UAEMPAVGameObject@@JH@Z (Mover::calcAttackModifier)
  virtual float calcAttackModifier(GameObject*, int32_t, int) { return 0.0f; }
  // +0x308 MCX.EXE 2.99.7.2601 @ 0x0065b9b0 ?hitInventoryItem@Mover@@UAEJJH@Z (Mover::hitInventoryItem)
  virtual int32_t hitInventoryItem(int32_t, int) { return 0; }
  virtual void disable(int32_t cause);  // +0x30c
  virtual void shutDown();              // +0x310
  virtual void startUp();               // +0x314
  // +0x318 MCX.EXE 2.99.7.2601 @ 0x0065b9c0 ?destroyBodyLocation@Mover@@UAEXJ@Z (Mover::destroyBodyLocation)
  virtual void destroyBodyLocation(int32_t) {}
  // +0x31c MCX.EXE 2.99.7.2601 @ 0x0065b9d0 ?calcCriticalHit@Mover@@UAEXJ@Z (Mover::calcCriticalHit)
  virtual void calcCriticalHit(int32_t) {}
  // +0x320 MCX.EXE 2.99.7.2601 @ 0x0065b9e0 ?injureBodyLocation@Mover@@UAEJJM@Z (Mover::injureBodyLocation)
  virtual int32_t injureBodyLocation(int32_t, float) { return 0; }
  // +0x324 MCX.EXE 2.99.7.2601 @ 0x0068cab0 ?ammoExplosion@Mover@@UAEXJ@Z (Mover::ammoExplosion)
  virtual void ammoExplosion(int32_t itemIndex);
  // +0x328 MCX.EXE 2.99.7.2601 @ 0x0065b9f0 ?fireWeapon@Mover@@UAEJPAVGameObject@@MJJJPAVvector_3d@@@Z
  virtual int32_t fireWeapon(GameObject*, float, int32_t, int32_t, int32_t, vector_3d*) { return 0; }
  // +0x32c MCX.EXE 2.99.7.2601 @ 0x0065ba00 ?handleWeaponFire@Mover@@UAEJJPAVGameObject@@PAVvector_3d@@HMJJJJ@Z
  virtual int32_t handleWeaponFire(int32_t, GameObject*, vector_3d*, int, float, int32_t, int32_t, int32_t, int32_t) {
    return 0;
  }
  virtual float relFacingDelta(vector_3d goalA, vector_3d goalB);  // +0x330
  // +0x334 MCX.EXE 2.99.7.2601 @ 0x0065ba40 ?canPowerUp@Mover@@UAEHXZ (Mover::canPowerUp)
  virtual int32_t canPowerUp() { return 1; }
  // +0x338 MCX.EXE 2.99.7.2601 @ 0x0065ba50 ?canMove@Mover@@UAEHXZ (Mover::canMove)
  virtual int32_t canMove() { return 1; }
  // +0x33c MCX.EXE 2.99.7.2601 @ 0x0065ba60 ?canJump@Mover@@UAEHXZ (Mover::canJump)
  virtual int32_t canJump() { return 0; }
  virtual float getJumpRange(int32_t* numOffsets, int32_t* jumpCost);  // +0x340
  // +0x344 MCX.EXE 2.99.7.2601 @ 0x0065baa0 ?isJumping@Mover@@UAEHPAVvector_3d@@@Z (Mover::isJumping)
  virtual int32_t isJumping(vector_3d*) { return 0; }
  virtual float getFireArc();  // +0x348
  // MCX.EXE 2.99.7.2601 @ 0x00687d20 ?playMessage@Mover@@QAEXW4RadioMessageType@@H@Z (Mover::playMessage)
  // Its pilot's radio message, if it has a pilot. Called by unloading a carrier (TacticalOrder 0x19, MC1-108).
  void playMessage(int32_t message, int32_t send);
  // +0x34c MCX.EXE 2.99.7.2601 @ 0x0065bab0 ?calcMaxSpeed@Mover@@UAEMXZ (Mover::calcMaxSpeed)
  virtual float calcMaxSpeed() { return 0.0f; }
  // +0x350 MCX.EXE 2.99.7.2601 @ 0x0065bac0 ?calcSlowSpeed@Mover@@UAEMXZ (Mover::calcSlowSpeed)
  virtual float calcSlowSpeed() { return 0.0f; }
  // +0x354 MCX.EXE 2.99.7.2601 @ 0x0065bad0 ?calcModerateSpeed@Mover@@UAEMXZ (Mover::calcModerateSpeed)
  virtual float calcModerateSpeed() { return 0.0f; }
  // +0x358 MCX.EXE 2.99.7.2601 @ 0x0065bae0 ?calcSpriteSpeed@Mover@@UAEJMKAAJ0@Z (Mover::calcSpriteSpeed)
  virtual int32_t calcSpriteSpeed(float, uint32_t, int32_t& state, int32_t& percent) {
    state = 0;
    percent = 100;
    return -1;
  }
  // +0x35c MCX.EXE 2.99.7.2601 @ 0x0065bb20 ?getGestureStopDistance@Mover@@UAEMXZ (Mover::getGestureStopDistance)
  virtual float getGestureStopDistance() { return 0.0f; }
  // +0x360 MCX.EXE 2.99.7.2601 @ 0x0065bb30 ?handleEjection@Mover@@UAEJXZ (Mover::handleEjection)
  virtual int32_t handleEjection() { return 0; }
  // +0x364 MCX.EXE 2.99.7.2601 @ 0x0065bb50 ?calcExpectedTargetDamage@Mover@@UAEMXZ (Mover::calcExpectedTargetDamage)
  virtual float calcExpectedTargetDamage() { return 0.0f; }
  // +0x368 MCX.EXE 2.99.7.2601 @ 0x0065bb60 ?getIfaceName@Mover@@UAEPADXZ (Mover::getIfaceName)
  virtual const char* getIfaceName() { return "No Name"; }

  // Not virtual.
  // MCX.EXE 2.99.7.2601 @ 0x00687f40 ?getInventoryDamage@Mover@@QAEJJ@Z (Mover::getInventoryDamage)
  int32_t getInventoryDamage(int32_t itemIndex);
  GameObject* getPoint();
  void setLastValidPosition(vector_3d position);
  // The byte at the original's offset +0xc8 to +0x1d3 in our fields (a pointer's first four bytes are the
  // original's), nullptr in its padding. Elemental::init's anti-missile list runs on through them (elemntl.cpp).
  uint8_t* originalByte(int32_t offset);
  // The ammo totals' word k (3 a type), as the original reads it (mover.cpp).
  int32_t ammoWord(int64_t k) const;
};

// The range ratings each weapon keeps (init(FitIniFile)'s block of this many pairs of words; MOVER.OBJ's, 31).
extern int32_t NumRangeRatings;  // 0x00791898
extern float RangeRatingIncrement;  // 0x0079189c 30.0 (the mover file's)

// The refit's numbers (docs/pilots.md).
extern float RefitRange;         // 0x007dfe60 how near the refitter has to come
extern float RefitCostArray[3][2];  // 0x007dfe74 the points an armor point, a structure point and an ammo round cost (the first of each pair is read)
extern float RefitTime;          // 0x007dfe8c seconds a round of refit waits
extern float RefitAmount;        // 0x007dfe94 the points a round gives out

extern float DelayedOrderTime;  // 0x00791790
extern float MoveTimeOut;  // 0x00793304
extern float MoveYieldTime;  // 0x00793308
extern float GroupOrderGoalOffset;  // 0x00791794
extern float MinRangeIncrement;  // 0x007918a0
extern float MinRangeModIncrement;  // 0x007918a4
extern float MaxWeaponRangeMod;  // 0x007918a8
extern float WeaponFireModifiers[30];  // 0x00790cb8
extern float RankVersusChassisCombatModifier[4][5];  // 0x00790c64
extern float SkillSuccess[4];  // 0x007dfeb0
extern int32_t AimedFireAbort;  // 0x007e36cc
extern int32_t AimedFireHitTable[3];  // 0x007e36c0
extern float DisableAttackModifier;  // 0x007918ac
extern float DisableGunneryModifier;  // 0x007918b0
extern float SalvageAttackModifier;  // 0x007918b4
extern float MaxStationaryTime;  // 0x007e3704
extern int32_t hitLevel[2];  // 0x007918bc
extern float PilotingCheckFactor;  // 0x007918b8
extern int32_t ClusterSizeSRM;  // 0x007918c4
extern int32_t ClusterSizeLRM;  // 0x007918c8
extern int32_t AntiMissileSystemStats[2][2];  // 0x007918cc
extern char ProfessionalismOffsetTable[5][2];  // 0x0079322c
extern char DecorumOffsetTable[5][2];  // 0x00793238
extern char AmmoConservationModifiers[2][2];  // 0x00793244
extern float PilotCheckHalfRate;  // 0x007918dc
extern int32_t PilotCheckModifierTable[2];  // 0x007932d4
extern float DamageRateFrequency;  // 0x007918e0
extern int32_t TargetRolo;  // 0x00791798
extern uint8_t AttitudeEffect[6][6];  // 0x007918e4
extern float CombatUpdateFrequency;  // 0x007932c0
extern float CommandUpdateFrequency;  // 0x007932c4
extern float PilotCheckUpdateFrequency;  // 0x007932cc
extern int32_t IncreaseCap;  // 0x00808778
extern float MaxPilotSkill;  // 0x0080877c
extern float MinPilotSkill;  // 0x00808750
extern int32_t PilotJumpMod;  // 0x007e3700
extern float SensorModifier[8];  // 0x0078eefc
extern float SensorBaseChance;  // 0x00791908
extern float SensorSkillFactor;  // 0x0079190c
extern float SensorBlockingObjectModifier;  // 0x00791910
extern float SensorShutDownMechModifier;  // 0x00791914
extern float SensorRangeModifier[4][2];  // 0x00791918
extern float SensorSizeModifier[3][2];  // 0x00791938
extern float SensorBlockingTerrain[2];  // 0x00791950
extern float SkillTry[4];  // 0x007dfe64
extern float SensorSkill;  // 0x007dfe34
extern float WeaponHit;  // 0x007e36e8

// MCX.EXE 2.99.7.2601 @ 0x00683e00 ?loadMoverGameSystem@@YAJPAVFitIniFile@@M@Z (loadMoverGameSystem)
int32_t loadMoverGameSystem(FitIniFile* gameSystemFile, float unused);

// The mover with this part id (0x200 to 0xfff), nullptr for any other.
Mover* getMoverFromPartId(int32_t partId);

// The weapon-fire message a mover is building (Mover.obj's; the static initializer 0x00683d80 is
// WeaponFireChunk's constructor, init written out).
extern WeaponFireChunk CurMoverWeaponFireChunk;  // 0x007dfe38
WeaponFireChunk startingWeaponFireChunk();       // 0x00683d80 (the value the global starts with)
// FIX (A): docs/fixes.md (moverField): the member at an original offset of a mover (nullptr: none).
void* moverField(BaseObject* object, int32_t offset);
