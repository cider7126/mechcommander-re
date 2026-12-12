#pragma once
// object\fire: a fire and its type (the original's L:\mcx\Object\fire.cpp): flames burning on a terrain object, a
// tree or a building, spreading to what they touch. docs/fire.md.
#include "Object/gameobj.h"
#include "Object/objtype.h"

class VFXAppearance;
struct _WeaponShotInfo;

void networkAddLightOnFireChunk(GameObject* object, int32_t seconds);
struct FireHooks {
  // test seam: MPlayer's (0x007a9e2c) addLightOnFireChunk (0x00605d90) (MC1-278)
  void (*addLightOnFireChunk)(GameObject* object, int32_t time) = networkAddLightOnFireChunk;
};
extern FireHooks fireHooks;

extern float maxFireBurnTime;     // 0x0078f334 5: no flame's time left grows past it (addTimeLeftToBurn)
extern int32_t maxFiresBurning;   // 0x007dd0d0 the mission's MaxFiresBurning: the fires alive at once
extern int32_t currentFireIndex;  // 0x007dd0d4 the slot in Fire::maxFiresList the last fire took

// ---- Fire: 0xb4 bytes, class 6, vtable 0x0077ddc0. Its type's flames, each an appearance at an offset that starts
class Fire : public BigGameObject {
 public:
  VFXAppearance** appearances = nullptr;  // +0x84 one a flame, systemHeap
  uint32_t appearanceClass = 0;           // +0x88 the appearance type's class (2) (unset by createInstance)
  int32_t justCreated = 0;                // +0x8c its first update still to run
  int32_t* states = nullptr;              // +0x90 a flame's: its type's NumLoops to start, 999 while it burns,
  float* timeLeft = nullptr;              // +0x94 a flame's seconds left to burn, maxFireBurnTime to start
  float extentRadius = 0;                 // +0x98 0 until a flame burns out, then the type's MaxExtentRadius
  int32_t done = 0;                       // +0x9c 1 once a flame burned out or finishFireNow
  GameObject* owner = nullptr;            // +0xa0 the object burning, or none
  vector_3d* offsets = nullptr;           // +0xa4 a flame's from the fire's position
  float* delays = nullptr;                // +0xa8 a flame's seconds before it starts
  GameObject* light = nullptr;            // +0xac its type's light, or none
  int32_t lastSeen = 0;                   // +0xb0 the turn a flame was last on screen

  static Fire** maxFiresList;  // 0x007dd0d8

  Fire() { objectClass = 6; }
  // MCX.EXE 2.99.7.2601 @ 0x006605f0 ??_EFire@@UAEPAXI@Z (Fire's vector deleting destructor)
  ~Fire() override { Fire::destroy(); }

  int32_t init(ObjectType* type) override;
  // MCX.EXE 2.99.7.2601 @ 0x00660560 ?init@Fire@@UAEXXZ (Fire::init)
  void init() override {
    justCreated = 0;
    appearances = nullptr;
    extentRadius = 0;
    done = 0;
    owner = nullptr;
    offsets = nullptr;
    delays = nullptr;
    states = nullptr;
    timeLeft = nullptr;
    light = nullptr;
    lastSeen = 0;
  }
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x006605b0 ?kill@Fire@@UAEJXZ (Fire::kill)
  int32_t kill() override { return 0; }
  int32_t update() override;
  void render() override;
  void handleStaticCollision() override;
  // MCX.EXE 2.99.7.2601 @ 0x006605d0 ?getExtentRadius@Fire@@UAEMXZ (Fire::getExtentRadius)
  float getExtentRadius() override { return extentRadius; }
  // MCX.EXE 2.99.7.2601 @ 0x006605e0 ?setExtentRadius@Fire@@UAEXM@Z (Fire::setExtentRadius)
  void setExtentRadius(float radius) override { extentRadius = radius; }
  int32_t isRevealed() override;
  // MCX.EXE 2.99.7.2601 @ 0x006605c0 ?getAppearancePtr@Fire@@UAEPAVAppearance@@XZ (Fire::getAppearancePtr)
  virtual VFXAppearance* getAppearancePtr() { return appearances[0]; }  // +0x1d0

  int32_t isVisible(int32_t flame);
  void finishFireNow();
  void addTimeLeftToBurn(float time);
};

// The port's: Fire::maxFiresList let go (the mission's end, inline at 0x00737059, frees its block; Scenario::destroy).
void freeMaxFiresList();

// isn't one (FIX (A): the original treats whatever it made as a fire, docs/fire.md).
Fire* asFire(GameObject* object);

class FireType : public ObjectType {
 public:
  // MCX.EXE 2.99.7.2601 @ 0x00690780 ?init@FireType@@QAEXXZ (FireType::init)
  uint32_t dmgLevel = 0;               // +0x30
  uint32_t soundEffectId = -1;         // +0x34
  uint32_t lightObjectId = 0;          // +0x38 -1 when not given (unset by the constructor)
  uint32_t startLoopFrame = 0;         // +0x3c (unset by the constructor)
  uint32_t endLoopFrame = 0;           // +0x40 (unset by the constructor)
  uint32_t numLoops = 0;               // +0x44 (unset by the constructor)
  float maxExtentRadius = 0;           // +0x48
  float timeToMaxExtent = 0;           // +0x4c
  int32_t totalFireShapes = 1;         // +0x50
  float* fireOffsetX = nullptr;        // +0x54 systemHeap, totalFireShapes each
  float* fireOffsetY = nullptr;        // +0x58
  float* fireDelay = nullptr;          // +0x5c
  int32_t* fireRandomOffsetX = nullptr;// +0x60
  int32_t* fireRandomOffsetY = nullptr;// +0x64
  int32_t* fireRandomDelay = nullptr;  // +0x68

  int32_t init(File* objFile, uint32_t fileSize) override;
  // MCX.EXE 2.99.7.2601 @ 0x006907d0 ??_EFireType@@UAEPAXI@Z (FireType::`vector deleting destructor')
  ~FireType() override { FireType::destroy(); }
  void destroy() override;
  GameObject* createInstance() override;
  int32_t handleCollision(GameObject* collidee, GameObject* collider) override;
  // MCX.EXE 2.99.7.2601 @ 0x00660c40 ?handleDestruction@FireType@@UAEHPAVGameObject@@0@Z (FireType::handleDestruction)
  int32_t handleDestruction(GameObject*, GameObject*) override { return 0; }
};
