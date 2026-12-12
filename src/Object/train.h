#pragma once
// object\train: the trains (the original's L:\mcx\Object\train.cpp): a train of cars on its track, each car an
// object, and their type. docs/trains.md.
#include <cstddef>
#include <cstdint>

#include "Object/gameobj.h"
#include "Object/objtype.h"

class GVAppearance;
class TrainCar;
struct _WeaponShotInfo;

void networkAddMineChunk(int32_t mineRow, int32_t mineCol, int32_t team, int32_t state, int32_t kind);
struct TrainHooks {
  // test seam: MPlayer's (0x007a9e2c) addMineChunk (0x00605d10) (MC1-278)
  void (*addMineChunk)(int32_t row, int32_t col, int32_t state, int32_t size, int32_t kind) = networkAddMineChunk;
};
extern TrainHooks trainHooks;

extern float carOffset;  // 0x00792d9c 84: how far beyond the last car AddCar puts a new one (world units)

// 0xc bytes.
struct TrainListEntry {
  TrainCar* car = nullptr;          // +0x00
  TrainListEntry* next = nullptr;   // +0x04 toward the tail
  TrainListEntry* prev = nullptr;   // +0x08

  // MCX.EXE 2.99.7.2601 @ 0x0069c340 ??2TrainListEntry@@SAPAXI@Z (TrainListEntry::operator new)
  static void* operator new(size_t size) noexcept;
  // MCX.EXE 2.99.7.2601 @ 0x0069c360 ??3TrainListEntry@@SAXPAX@Z (TrainListEntry::operator delete)
  static void operator delete(void* p) noexcept;
  // MCX.EXE 2.99.7.2601 @ 0x0069c380 ??0TrainListEntry@@QAE@XZ (TrainListEntry::TrainListEntry)
  TrainListEntry() { init(); }
  void init();
};

// 0x2c bytes, systemHeap.
class Train {
 public:
  TrainListEntry* head = nullptr;  // +0x00
  int32_t numCars = 0;             // +0x04
  float speed = 0;                 // +0x08 meters a second along its direction (negative: backing)
  float accel = 0;                 // +0x0c the cars' greatest (RecalcInfo)
  float decel = 0;                 // +0x10
  float maxSpeed = 0;              // +0x14 the cars' least
  float targetSpeed = 0;           // +0x18 the mission's, held within +-maxSpeed
  int32_t direction = 0;           // +0x1c the track's: 45, -45, 135 or -135 degrees (the mission's)
  vector_3d position{};            // +0x20 the head car's (RecalcInfo)

  // MCX.EXE 2.99.7.2601 @ 0x006991b0 ??2Train@@SAPAXI@Z (Train::operator new)
  static void* operator new(size_t size) noexcept;
  // MCX.EXE 2.99.7.2601 @ 0x006991d0 ??3Train@@SAXPAX@Z (Train::operator delete)
  static void operator delete(void* p) noexcept;
  // MCX.EXE 2.99.7.2601 @ 0x006991f0 ??0Train@@QAE@XZ (Train::Train)
  Train() { init(); }
  // MCX.EXE 2.99.7.2601 @ 0x00699200 ??1Train@@QAE@XZ (Train::~Train)
  ~Train();

  void init();
  void destroy();
  void Update();
  int32_t AddCar(TrainCar* car);
  int32_t RemoveCar(TrainCar* car, int32_t keepTrain);
  void RecalcInfo();
  float GetTotalTonnage();
};

// The trains (0x104 bytes, systemHeap), made by the mission.
class TrainManager {
 public:
  Train* trains[64] = {};  // +0x000
  int32_t count = 0;       // +0x100

  // MCX.EXE 2.99.7.2601 @ 0x0069c3a0 ??2TrainManager@@SAPAXI@Z (TrainManager::operator new)
  static void* operator new(size_t size) noexcept;
  // MCX.EXE 2.99.7.2601 @ 0x0069c3c0 ??3TrainManager@@SAXPAX@Z (TrainManager::operator delete)
  static void operator delete(void* p) noexcept;
  TrainManager() { init(); }

  void init();
  void destroy();
  Train* CreateTrain();
  void RemoveTrain(Train* train);
  void UpdateTrains();
};
extern TrainManager* trainManager;  // 0x007e4958
// The port's: whether a train is one Train::operator new made and delete hasn't let go (FIX (A), docs/trains.md).
bool trainIsLive(const Train* train);

// ---- TrainCar: 0xd4 bytes, class 0x1d, vtable 0x0077fc44.
class TrainCar : public BigGameObject {
 public:
  char* name = nullptr;                     // +0x84 the type's name, a systemHeap copy
  GVAppearance* appearance = nullptr;       // +0x88
  frame_of_ref frame{UnitX, UnitY, UnitZ};  // +0x8c
  float speed = 0;                          // +0xb0 its train's, as the last move gave it
  int32_t derailed = 0;                     // +0xb4 1: off the rails (its train brakes and leaves it behind)
  int32_t removed = 0;                      // +0xb8 gone (into the water or a mined cell): no longer drawn
  int32_t onMap = 1;                        // +0xbc
  int32_t firstUpdate = 1;                  // +0xc0 cleared by the first update
  float damageTaken = 0;                    // +0xc4 the hits so far
  float lastHitAngle = 0;                   // +0xc8 the last hit's entry angle (unset by createInstance)
  int32_t sound = -1;                       // +0xcc the sample playing while it's seen, -1 none
  Train* train = nullptr;                   // +0xd0

  TrainCar() { objectClass = 0x1d; }
  // MCX.EXE 2.99.7.2601 @ 0x0069a310 ??_ETrainCar@@UAEPAXI@Z (TrainCar's vector deleting destructor)
  ~TrainCar() override { TrainCar::destroy(); }

  int32_t init(ObjectType* type) override;
  void init() override;
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x0069a300 ?kill@TrainCar@@UAEJXZ (TrainCar::kill)
  int32_t kill() override { return 0; }
  int32_t update() override;
  void render() override;
  // MCX.EXE 2.99.7.2601 @ 0x0069a2f0 ?getAppearance@TrainCar@@UAEPAVAppearance@@XZ (TrainCar::getAppearance)
  void* getAppearance() override { return appearance; }
  void handleStaticCollision() override;
  int32_t onScreen() override;
  int32_t handleWeaponHit(_WeaponShotInfo* shot, int32_t addMultiplayChunk) override;
  vector_3d relativePosition(float angle, float distance, uint32_t flags) override;
  frame_of_ref getFrame() override;
  void setFrame(const frame_of_ref& newFrame) override;
  float relFacingTo(vector_3d goal, int32_t isMover) override;
  int32_t isRevealed() override;
  using BaseObject::setPartId;
  // The class's own (vtable +0x1d0): the car's id from its train's number and its place in it.
  virtual void setPartId(int32_t trainNumber, int32_t carNumber);

  void derail(float angle);
  void mineCheck();
  float GetMaxAccel();
  float GetMaxDecel();
  float GetMaxSpeed();
};

class TrainCarType : public ObjectType {
 public:
  int32_t name = 0;                   // +0x30 a text id
  uint8_t explosionChance = 0;        // +0x34 "Explosion Chance" (nothing reads it)
  uint8_t explosionDamage = 0;        // +0x35 "Explosion Damage": the wreck's explosion's damage and radius
  uint8_t velocityMultiplier = 0;     // +0x36 "Velocity Multiplier" (nothing reads it)
  float topSpeed = 0;                 // +0x38
  float acceleration = 0;             // +0x3c
  float deceleration = 0;             // +0x40
  int32_t damage = 0;                 // +0x44 a car's health
  int32_t field48 = -1;               // +0x48 the sample a seen car plays (set by the constructor only: none)
  float tonnageClass = -1.0f;         // +0x4c a car's tonnage

  int32_t init(File* objFile, uint32_t fileSize) override;
  // MCX.EXE 2.99.7.2601 @ 0x00690a40 ??_ETrainCarType@@UAEPAXI@Z (TrainCarType::`vector deleting destructor')
  ~TrainCarType() override { TrainCarType::destroy(); }
  // MCX.EXE 2.99.7.2601 @ 0x0069a360 ?destroy@TrainCarType@@UAEXXZ (TrainCarType::destroy)
  void destroy() override {}
  GameObject* createInstance() override;
  int32_t handleCollision(GameObject* collidee, GameObject* collider) override;
  int32_t handleDestruction(GameObject* collidee, GameObject* collider) override;
};
