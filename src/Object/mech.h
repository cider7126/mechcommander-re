#pragma once
// object\mech: a BattleMech's type (the original's L:\mcx\Object\Mech.cpp, the type). docs/objects.md.
#include <string>
#include <vector>

#include "Object/mover.h"
#include "Object/objtype.h"
#include "gui/awindow.h"

class aObject;
class File;

class DynamicsType;

// How mechs avoid crashing into each other, when their type's MovementSystem block doesn't say.
extern int32_t DefaultMechCrashAvoidSelf;  // 0x00790e40 1
extern int32_t DefaultMechCrashAvoidPath;  // 0x00790e44 1
extern int32_t DefaultMechCrashBlockSelf;  // 0x00790e48 1
extern int32_t DefaultMechCrashBlockPath;  // 0x00790e4c 1
extern float DefaultMechCrashYieldTime;    // 0x00790e50 2.0
extern int32_t MechPilotCheckConditions[2];      // 0x00790e2c {25, 25}
extern int32_t MechPilotCheckTerrainEffect[64];  // 0x007de54c
extern int32_t AttackerMoveModifier[9];          // 0x00790d30
extern int8_t CriticalHitTable[4];          // 0x00790d54
extern int8_t MechTransferHitTable[8];      // 0x00790e18
extern int8_t MechHitLocationTable[12][11];  // 0x00790d94
extern float mechCollisionThreshold;             // 0x007de64c
extern float objectCollisionThreshold;           // 0x007de650
extern float tonnageCollisionThreshold;          // 0x007de654
extern float treeDeflection;                     // 0x007de658
extern float mechPivotAngle;                     // 0x007de65c
extern float mechPivotThrottle;                  // 0x007de660
class FitIniFile;
// MCX.EXE 2.99.7.2601 @ 0x00674ac0 ?loadMechGameSystem@@YAJPAVFitIniFile@@@Z (loadMechGameSystem)
int32_t loadMechGameSystem(FitIniFile* gameSystemFile);
// The speed the last move step allows the vehicle (updateMovePath's: 100 meters, or what is left of the last step).
extern float MaxVelocityMag;               // 0x007de664
extern int32_t DefaultMechJumpCost;         // 0x00790e54 5000
extern int32_t MechJumpOffsets[7];          // 0x00790e58

class BattleMechType : public ObjectType {
 public:
  uint32_t id = 0;                         // +0x30 General's ID
  char* name = nullptr;                    // +0x34 in systemHeap
  uint8_t alignment = 0;                   // +0x38 Type: 1 Inner Sphere, 0xff Clan (unitAlignmentByte)
  uint8_t chassis = 0;                     // +0x39
  float tonnageClass = 0;                  // +0x3c
  uint32_t endoSteel = 0;                  // +0x40 read as a byte
  float internalStructureTonnage = 0;      // +0x44
  uint8_t internalStructure[8] = {};       // +0x48 Head, CenterTorso, LeftTorso, RightTorso, LeftArm, RightArm,
                                           //       LeftLeg, RightLeg (unset by the constructor)
  int32_t field50 = 0;                     // +0x50 (set by the constructor only)
  int32_t field54 = 0;                     // +0x54 (unset by the constructor)
  DynamicsType* dynamics = nullptr;        // +0x58 a MechDynamicsType
  // The hot spot files (shapesPath + HotSpotFileName: .hsp, .out, .inf, .jmp), all in objectTypeCache.
  uint8_t* hotSpotTable = nullptr;         // +0x5c the .hsp's packet numHotSpotPackets: 32 bytes per gesture
  uint32_t numHotSpotPackets = 0;          // +0x60 the gestures
  uint32_t numWeapons = 0;                 // +0x64
  uint32_t numOthers = 0;                  // +0x68
  uint32_t* numFramesPerHotSpot = nullptr; // +0x6c per gesture (the .inf's Gesture%d)
  uint32_t* weapons = nullptr;             // +0x70 the mech FIT's HotSpots weapon%d
  uint32_t* hotSpots = nullptr;            // +0x74 per gesture, the .hsp's packet (its address in the heap)
  uint8_t* jumpData = nullptr;             // +0x78 the .jmp whole
  uint32_t* outlines = nullptr;            // +0x7c per gesture, the .out's packet's address (0 when empty)
  int32_t footprintType = 1;               // +0x80
  uint32_t rightArmPiece = -1;             // +0x84 Debris' types
  uint32_t leftArmPiece = -1;              // +0x88
  uint32_t destroyedPiece = -1;            // +0x8c
  int32_t crashAvoidSelf = 0;              // +0x90
  int32_t crashAvoidPath = 0;              // +0x94
  int32_t crashBlockSelf = 0;              // +0x98
  int32_t crashBlockPath = 0;              // +0x9c
  float crashYieldTime = 0;                // +0xa0
  float explosionDamage = 0;               // +0xa4
  float explosionRadius = 0;               // +0xa8

  BattleMechType() { init(); }
  void init();
  int32_t init(File* objFile, uint32_t fileSize) override;
  // MCX.EXE 2.99.7.2601 @ 0x006903a0 ??_EBattleMechType@@UAEPAXI@Z (BattleMechType::`vector deleting destructor')
  ~BattleMechType() override { BattleMechType::destroy(); }
  void destroy() override;
  GameObject* createInstance() override;
  int32_t handleCollision(GameObject* collidee, GameObject* collider) override;
  int32_t handleDestruction(GameObject* collidee, GameObject* collider) override;
  int32_t loadHotSpots(FitIniFile* mechFile);
};

// A critical space (8 bytes; NumLocationCriticalSpaces of them a body location, the block at its +0x08).
struct MechCriticalSpace {
  uint8_t item;          // +0x00 its inventory index, 0xff empty
  uint8_t pad[3];        // +0x01 the heap block's
  int32_t field04;       // +0x04 the profile's second number
};

class BattleMech;
void realSetJetOwner(GameObject* jet, BaseObject* owner);
struct BattleMechHooks {
  void (*setJetOwner)(GameObject* jet, BaseObject* owner) = realSetJetOwner;  // Jet::setOwner 0x00672f60; a test seam
  GameObject* (*createJet)() = nullptr;  // createObject(0x1c6) in createJumpFX (0x0067b14d); a test seam (null: createObject)
  int32_t (*updateJet)(GameObject* jet) = nullptr;  // Jet::update 0x00672b20, slot +0x18; a test seam (null: the object's own)
};
extern const int8_t MechStateByGesture[28];  // 0x00790bc0
extern BattleMechHooks battleMechHooks;

class BattleMech;

// ---- MechStatusWindow: 0x4c4 bytes, vtable 0x0077f124. docs/mechs.md, "Drawn".
class MechStatusWindow : public aTitleWindow {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4c4); }
  // MCX.EXE 2.99.7.2601 @ 0x006829f0 ??_EMechStatusWindow@@UAEPAXI@Z (MechStatusWindow::`vector deleting destructor')
  ~MechStatusWindow() override = default;
  using aTitleWindow::init;
  void init(int32_t x, int32_t y, int32_t w, int32_t h, BattleMech* forMech);
  void resize(int32_t w, int32_t h) override;
  void draw() override;
  void handleEvent(aEvent* event) override;
  void display() override;
  // +0x134 MCX.EXE 2.99.7.2601 @ 0x006829e0 ?getMech@MechStatusWindow@@UAEPAVBattleMech@@XZ (MechStatusWindow::getMech)
  virtual BattleMech* getMech() { return mech; }

  BattleMech* mech = nullptr;  // +0x4c0
};

struct MechStatusLine {
  int32_t x, y;
  std::string text;
};
// 0x00683110 without the title: docs/mechs.md, "Drawn".
std::vector<MechStatusLine> mechStatusLines(BattleMech* m);

// ---- BattleMech: class 2, 0x958 bytes, vtable 0x0077ecb0. docs/mechs.md.
class BattleMech : public Mover {
 public:
  uint8_t mechClass = 0;       // +0x8a0 getMechClass's
  int32_t chassisBR = 0;       // +0x8a4 the profile's ChassisBR (100 without one)
  int8_t legStatus = 0;        // +0x8a8 0 sound, 2 one leg gone, 3 both
  int8_t torsoStatus = 0;      // +0x8a9 1 once the center torso's internal structure is damaged
  uint8_t armActuator[2] = {};  // +0x8aa the left and right arms' actuators' critical spaces' items
  uint8_t legActuator[2] = {};  // +0x8ac the left and right legs'
  uint8_t gyro = 0;            // +0x8ae
  uint8_t numJumpJets = 0;     // +0x8af
  float field8b0 = 0;          // +0x8b0
  int32_t jumping = 0;         // +0x8b4 set once the actor takes the jump gesture
  vector_3d jumpGoal{};        // +0x8b8 the jump's landing point
  float field8c4 = 0;          // +0x8c4
  int32_t field8c8 = 0;        // +0x8c8
  int32_t field8cc = 0;        // +0x8cc
  int32_t field8d0 = 0;        // +0x8d0
  int32_t field8d4 = 0;        // +0x8d4
  int32_t field8d8 = 0;        // +0x8d8
  int32_t field8dc = 0;        // +0x8dc
  float torsoRotation = 0;     // +0x8e0
  float rightArmRotation = 0;  // +0x8e4
  float leftArmRotation = 0;   // +0x8e8
  int32_t field8ec = 0;        // +0x8ec
  int32_t field8f0 = 0;        // +0x8f0
  aObject* statusWindow = nullptr;  // +0x8f4
  float field8f8 = 0;          // +0x8f8
  GameObject* smoke[4] = {};    // +0x8fc
  uint32_t smokeHotSpot[4] = {};  // +0x90c
  float smokeTime[4] = {};      // +0x91c
  GameObject* jets[2] = {};    // +0x92c, +0x930
  float maxTargetDamage = 0;   // +0x934
  char* ifaceString = nullptr;  // +0x938 in systemHeap
  int32_t pilotId = 0;         // +0x93c
  int32_t captureable = 0;     // +0x940 set when a mech was left whole for salvage
  int32_t notMineYet = 0;      // +0x944
  int32_t field948 = 0;        // +0x948
  int32_t descIndex = 0;       // +0x94c
  int32_t nameIndex = 0;       // +0x950
  int32_t nameVariant = 0;     // +0x954

  BattleMech() { objectClass = 2; }
  // MCX.EXE 2.99.7.2601 @ 0x00676970 ??_EBattleMech@@UAEPAXI@Z (BattleMech's vector deleting destructor)
  ~BattleMech() override { BattleMech::destroy(); }

  using Mover::init;
  int32_t init(ObjectType* type) override;  // +0x00
  void init() override;                     // +0x04
  void destroy() override;                  // +0x08
  // MCX.EXE 2.99.7.2601 @ 0x0067b780 ?update@BattleMech@@UAEJXZ (BattleMech::update)
  int32_t update() override;                // +0x18
  vector_3d getPositionFromHS(uint32_t hotSpot) override;  // +0x28
  int32_t init(FitIniFile* file) override;  // +0x48
  // MCX.EXE 2.99.7.2601 @ 0x0067e690 ?handleFall@BattleMech@@UAEHH@Z (BattleMech::handleFall)
  int32_t handleFall(int32_t) { return 0; }  // +0x37c
  void render() override;                   // +0x1c
  int32_t onScreen() override;              // +0x4c
  int32_t openStatusWindow(int32_t x, int32_t y, int32_t w, int32_t h) override;  // +0xf0
  int32_t closeStatusWindow() override;     // +0xf4
  int32_t getVitalInfo(void* info) override;  // +0x1cc
  int32_t setControl(uint32_t controlType, uint32_t dataType, int32_t id) override;  // +0x60
  // +0xb4 MCX.EXE 2.99.7.2601 @ 0x006768c0 ?isCrippled@BattleMech@@UAEHXZ (BattleMech::isCrippled)
  int32_t isCrippled() override { return legStatus == 2 || legStatus == 3 ? 1 : 0; }
  int32_t write(File* file) override;       // +0xd4
  // +0x120 MCX.EXE 2.99.7.2601 @ 0x00682a80 ?isCaptureable@BattleMech@@UAEHXZ (BattleMech::isCaptureable)
  int32_t isCaptureable() override;
  int32_t calcCV(int maximum) override;     // +0x268
  int32_t hitInventoryItem(int32_t item, int noEffects) override;     // +0x308
  void destroyBodyLocation(int32_t location) override;                 // +0x318
  void calcCriticalHit(int32_t location) override;                     // +0x31c
  int32_t injureBodyLocation(int32_t location, float damage) override;  // +0x320
  // +0x334 MCX.EXE 2.99.7.2601 @ 0x00678820 ?canPowerUp@BattleMech@@UAEHXZ (BattleMech::canPowerUp)
  int32_t canPowerUp() override { return 1; }
  // +0x338 MCX.EXE 2.99.7.2601 @ 0x00676940 ?canMove@BattleMech@@UAEHXZ (BattleMech::canMove)
  int32_t canMove() override { return legStatus != 3 ? 1 : 0; }
  // +0x33c MCX.EXE 2.99.7.2601 @ 0x00676950 ?canJump@BattleMech@@UAEHXZ (BattleMech::canJump)
  int32_t canJump() override { return numJumpJets != 0 ? 1 : 0; }
  // +0x368 MCX.EXE 2.99.7.2601 @ 0x00676960 ?getIfaceName@BattleMech@@UAEPADXZ (BattleMech::getIfaceName)
  const char* getIfaceName() override { return ifaceString; }
  // +0x36c MCX.EXE 2.99.7.2601 @ 0x00678220 ?init@BattleMech@@UAEJPAVFile@@@Z (BattleMech::init)
  virtual int32_t init(File*) { return 0; }
  virtual float getWeaponHeat(int32_t item);  // +0x370
  // MCX.EXE 2.99.7.2601 @ 0x0067a990 ?netUpdateMovement@BattleMech@@UAEXXZ (BattleMech::netUpdateMovement)
  virtual void netUpdateMovement();  // +0x374
  virtual void handleCriticalHit(int32_t location, int32_t critical);  // +0x378
  virtual float calcMaxTargetDamage();        // +0x380
  // MCX.EXE 2.99.7.2601 @ 0x00682bd0 ?calcExpectedTargetDamage@BattleMech@@UAEMPAVGameObject@@@Z
  virtual float calcExpectedTargetDamage(GameObject* target);  // +0x384
  int32_t calcHitLocation(GameObject* attacker, int32_t weapon, int32_t source, int32_t type) override;  // +0x50
  float relFacingTo(vector_3d goal, int32_t hitLocation) override;  // +0xe8
  int32_t isWeaponReady(int32_t itemIndex) override;                // +0x2cc
  float calcAttackChance(GameObject* target, int32_t aimLocation, float range, int32_t weapon, float modifiers,
                         int32_t* rangeClass, vector_3d* targetPoint) override;  // +0x300
  int32_t fireWeapon(GameObject* target, float range, int32_t weapon, int32_t attackType, int32_t aimLocation,
                     vector_3d* targetPoint) override;  // +0x328
  int32_t handleWeaponFire(int32_t weapon, GameObject* target, vector_3d* targetPoint, int hit, float entryAngle,
                           int32_t numMissiles, int32_t numMissilesHit, int32_t numAntiMissiles,
                           int32_t hitLocation) override;  // +0x32c
  // 0x0067e3d0's ST0.
  double attackChanceExact(GameObject* target, int32_t aimLocation, int32_t weapon, float modifiers,
                           int32_t* rangeClass, vector_3d* targetPoint);
  int32_t handleWeaponHit(_WeaponShotInfo* shot, int32_t addChunk) override;  // +0x5c
  int32_t handleEjection() override;                                         // +0x360
  float relViewFacingTo(vector_3d goal) override;                            // +0xec
  float weaponLocked(int32_t weapon, vector_3d goal) override;               // +0x290
  int32_t isWeaponWorking(int32_t itemIndex) override;                       // +0x2d0
  float getTotalEffectiveness() override;                                    // +0x274
  void pilotingCheck(uint32_t flags, float) override;                        // +0x1ec
  // MCX.EXE 2.99.7.2601 @ 0x0067e580 ?transferHitLocation@BattleMech@@QAEJJ@Z (BattleMech::transferHitLocation)
  int32_t transferHitLocation(int32_t location);
  int32_t updateCriticalHitChunks(int32_t which) override;  // +0x248
  int32_t buildStatusChunk() override;                      // +0x254
  int32_t handleStatusChunk(int32_t, uint32_t word) override;  // +0x258
  int32_t buildMoveChunk() override;                        // +0x260
  int32_t handleMoveChunk(uint32_t word) override;          // +0x264
  void handleStaticCollision() override;      // +0x40
  int32_t getSpeedState() override;           // +0x1d4
  int32_t crashAvoidanceSystem() override;    // +0x228
  void mineCheck() override;                  // +0x230
  float getJumpRange(int32_t* numOffsets, int32_t* jumpCost) override;  // +0x340
  int32_t isJumping(vector_3d* goal) override;  // +0x344
  void updateMovement() override;             // +0x234
  int32_t getBodyState() override;            // +0x270
  float calcMaxSpeed() override;              // +0x34c
  float calcSlowSpeed() override;             // +0x350
  float calcModerateSpeed() override;         // +0x354
  int32_t calcSpriteSpeed(float speed, uint32_t flags, int32_t& state, int32_t& percent) override;  // +0x358

  // MCX.EXE 2.99.7.2601 @ 0x00678c60 ?updateJump@BattleMech@@QAEHXZ (BattleMech::updateJump)
  int32_t updateJump();
  // MCX.EXE 2.99.7.2601 @ 0x00678e70 ?pivotTo@BattleMech@@QAEHXZ (BattleMech::pivotTo)
  int32_t pivotTo();
  // MCX.EXE 2.99.7.2601 @ 0x006794f0 ?updateMoveStateGoal@BattleMech@@QAEXXZ (BattleMech::updateMoveStateGoal)
  void updateMoveStateGoal();
  // MCX.EXE 2.99.7.2601 @ 0x006796f0 ?updateMovePath@BattleMech@@QAEHAAD0AAMAAJ222@Z (BattleMech::updateMovePath)
  int32_t updateMovePath(int8_t& steer, int8_t& throttle, float& turn, int32_t& gesture, int32_t& newMode,
                         int32_t& low, int32_t& high);
  // MCX.EXE 2.99.7.2601 @ 0x0067a440 ?netUpdateMovePath@BattleMech@@QAEHAAD0AAMAAJ222@Z (BattleMech::netUpdateMovePath)
  int32_t netUpdateMovePath(int8_t& steer, int8_t& throttle, float& turn, int32_t& gesture, int32_t& newMode,
                            int32_t& low, int32_t& high);
  // MCX.EXE 2.99.7.2601 @ 0x00679e10 ?setNextMovePath@BattleMech@@QAEXAADAAJ@Z (BattleMech::setNextMovePath)
  void setNextMovePath(int8_t& throttle, int32_t& gesture);
  // MCX.EXE 2.99.7.2601 @ 0x00679e60 ?updateTorso@BattleMech@@QAEXM@Z (BattleMech::updateTorso)
  void updateTorso(float yawDelta);
  // MCX.EXE 2.99.7.2601 @ 0x00679f90 ?setControlSettings@BattleMech@@QAEXAAD0AAMAAJ22@Z (BattleMech::setControlSettings)
  void setControlSettings(int8_t& steer, int8_t& throttle, float& turn, int32_t& gesture, int32_t& low,
                          int32_t& high);

  // MCX.EXE 2.99.7.2601 @ 0x0067b200 ?getJumpPosition@BattleMech@@QAE?AVvector_3d@@J@Z (BattleMech::getJumpPosition)
  vector_3d getJumpPosition(int32_t jet);
  // MCX.EXE 2.99.7.2601 @ 0x0067e5c0 ?startJump@BattleMech@@QAEJVvector_3d@@@Z (BattleMech::startJump)
  int32_t startJump(vector_3d goal);
  // MCX.EXE 2.99.7.2601 @ 0x0067b140 ?createJumpFX@BattleMech@@QAEXXZ (BattleMech::createJumpFX)
  void createJumpFX();
  // MCX.EXE 2.99.7.2601 @ 0x0067b1b0 ?endJumpFX@BattleMech@@QAEXXZ (BattleMech::endJumpFX)
  void endJumpFX();

  // MCX.EXE 2.99.7.2601 @ 0x006785b0 ?calcLegStatus@BattleMech@@QAEJXZ (BattleMech::calcLegStatus)
  int32_t calcLegStatus();
  // MCX.EXE 2.99.7.2601 @ 0x00678630 ?calcTorsoStatus@BattleMech@@QAEJXZ (BattleMech::calcTorsoStatus)
  int32_t calcTorsoStatus();
  // MCX.EXE 2.99.7.2601 @ 0x00683000 ?damageLoadedComponents@BattleMech@@QAEXXZ (BattleMech::damageLoadedComponents)
  void damageLoadedComponents();
};
