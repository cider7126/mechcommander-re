#pragma once
// object\baseobj.h and object\gameobj.h: the base every object in the world is built from (the original's
// L:\mcx\Object\Baseobj.cpp and Gameobj.cpp). BaseObject is the root, GameObject an object with a type and a place,
// BigGameObject one with a team, damage and contacts (every unit, building and tree). docs/objects.md, "The objects".
//
// Each class keeps the original's fields at their original offsets in its comments; the port's object is a C++
// object beside a block of the original's size in objectCache (heapObjectNew), as the types are. The virtual
// functions are in the original's vtable order, slot by slot (+0x00 the first).
#include <cstddef>
#include <cstdint>
#include <new>

#include "Lib/cvmath.h"
#include "crt/acos.h"
#include "Object/contact.h"
#include "Object/objque.h"
#include "ai/move.h"

class File;
class FitIniFile;
class MechWarrior;
class ObjectType;
class Team;
struct ObjectEvent;
struct _WeaponShotInfo;

// The original's frame_of_ref: three unit vectors, the object's own axes (getFrame).
// MCX.EXE 2.99.7.2601 @ 0x0067d670 ??4frame_of_ref@@QAEAAV0@AAV0@@Z (frame_of_ref::operator=): the struct's own memberwise copy, never declared.
struct frame_of_ref {
  vector_3d i;  // +0x00 the object's facing (the appearances' rotation: its angle from UnitX)
  vector_3d j;  // +0x0c
  vector_3d k;  // +0x18

  // MCX.EXE 2.99.7.2601 @ 0x0065b550 ?reset_to_world_frame@frame_of_ref@@QAEAAV1@XZ
  // (frame_of_ref::reset_to_world_frame)
  frame_of_ref& resetToWorldFrame() {
    i = UnitX;
    j = UnitY;
    k = UnitZ;
    return *this;
  }
  // MCX.EXE 2.99.7.2601 @ 0x0067af50 ?my_acos@frame_of_ref@@QAEMM@Z (frame_of_ref::my_acos)
  double myAcos(float x) const {
    if (!(double(x) >= -1.0)) x = -1.0f;  // 0x67af56 (NaN too)
    if (double(x) > 1.0) x = 1.0f;         // 0x67af6d
    return crt_acos(x);
  }
};
// MCX.EXE 2.99.7.2601 @ 0x00644af0 (NULL_frame_of_ref's initializer, from UnitX, UnitY, UnitZ): never read; preserved
inline frame_of_ref NULL_frame_of_ref{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};  // 0x007d8f60

// A frame turned about z by the angle whose sine is s and cosine c, and by 45 degrees: the original does both inline
// where a car or a vehicle needs them.
void turnFrame(frame_of_ref& f, float s, float c);
void turn45(frame_of_ref& f);

// The salvage an object leaves: a list (each item's next at +4), its items let go with the object.
// (MC1-66's setsalvage makes them: its two numbers in the first two bytes; nothing reads the other two.)
struct SalvageItem {
  uint8_t field00 = 0;  // +0x00 setsalvage's first number
  uint8_t field01 = 0;  // +0x01 its second
  uint8_t field02[2] = {};
  SalvageItem* next = nullptr;  // +0x04
};

// A mover's weight class (getMechClass): 0 not a mech, then light, medium, heavy, assault.
enum MechClass : int32_t { MECH_CLASS_NONE = 0, MECH_CLASS_LIGHT, MECH_CLASS_MEDIUM, MECH_CLASS_HEAVY, MECH_CLASS_ASSAULT };

// GameMap (0x00807fd8) and GameObjectMap (0x00807fe0) calls.
void removeFromGameObjectMap(class GameObject* object);
int32_t scenarioMapLineOfSight(vector_3d from, vector_3d to);
int32_t scenarioMapLineOfFire(vector_3d from, vector_3d to);

struct GameObjectHooks {
  // ObjectMap::removeObject on GameObjectMap.
  void (*removeFromObjectMap)(class GameObject* object) = removeFromGameObjectMap;  // stands for ObjectMap::removeObject 0x006bb900
  // ScenarioMap::lineOfSight and lineOfFire on GameMap, from one point to another: 1 when clear (unset: 1).
  int32_t (*mapLineOfSight)(vector_3d from, vector_3d to) = scenarioMapLineOfSight;  // stands for ScenarioMap::lineOfSight 0x006bac10
  int32_t (*mapLineOfFire)(vector_3d from, vector_3d to) = scenarioMapLineOfFire;  // stands for ScenarioMap::lineOfFire 0x006bae00
};
extern GameObjectHooks gameObjectHooks;

extern float BlockCaptureRange;  // 0x007dfe90 (read from the mover file's BlockCaptureRange, a later story's)
// clearLineOfFire's saved bits: the 9 movement cells' line-of-fire bits of the map tile an object stands on.
extern int32_t objCellArray[9];  // 0x007dd0dc
// A debugging switch: objects draw their extent circles (nothing in the game sets it).
extern int32_t drawExtents;  // 0x007dd020
// The tonnage each mech class starts at (Mech.obj's data; getMechClass reads 1 to 3).
// Mech.obj's: by a target's speed, the first row whose speed is at least it, and the modifier to hit it (the
// elementals' calcCV reads it too).
extern int32_t TargetMoveModifierTable[5][2];  // 0x00790d58
extern float MechClassWeights[5];  // 0x00790d80

// ---- BaseObject: 0x14 bytes.
class BaseObject {
 public:
  int32_t objectClass = 0;        // +0x04 the object's class (9 GameObject, 10 BigGameObject, 2 a mech...)
  int32_t field08 = 0;            // +0x08
  int32_t partId = -1;            // +0x0c its id in the world
  BaseObject* queueNext = nullptr;  // +0x10 the next in its ObjectQueue

  BaseObject() = default;

  // MCX.EXE 2.99.7.2601 @ 0x006519b0 ??2BaseObject@@SAPAXI@Z (BaseObject::operator new)
  // From objectCache, a block of the original's size; Fatal 0xeeeffeee when it's full.
  static void* operator new(size_t size, uint32_t originalSize) noexcept;
  // MCX.EXE 2.99.7.2601 @ 0x006519f0 ??3BaseObject@@SAXPAX@Z (BaseObject::operator delete)
  static void operator delete(void* p) noexcept;
  static void operator delete(void* p, uint32_t originalSize) noexcept;
  // The object's block in objectCache (its 32-bit address).
  static uint32_t blockOf(const void* p);

  virtual int32_t init(ObjectType* type);     // +0x00
  virtual void init();                        // +0x04
  virtual void destroy();                     // +0x08
  virtual ~BaseObject();                      // +0x0c (the scalar deleting destructor)
  virtual ObjectType* getObjectType();        // +0x10
  virtual int32_t kill();                     // +0x14
  virtual int32_t update();                   // +0x18
  virtual void render();                      // +0x1c
  virtual void* getAppearance();              // +0x20
  virtual int32_t handleEvent(ObjectEvent* event);  // +0x24
  virtual vector_3d getPositionFromHS(uint32_t hotSpot);  // +0x28
  virtual int32_t underPlayerControl();       // +0x2c
  virtual int32_t getGroupId();               // +0x30
  virtual int32_t getUseMe();                 // +0x34
  virtual void setAwake(int32_t awake);       // +0x38
  virtual void setPartId(int32_t id);         // +0x3c
  virtual void handleStaticCollision();       // +0x40
  virtual void getBlockAndVertexNumber(int32_t& block, int32_t& vertex);  // +0x44
};

// ---- GameObject: 0x38 bytes.
class GameObject : public BaseObject {
 public:
  ObjectType* objectType = nullptr;  // +0x14
  vector_3d position{};              // +0x18
  int32_t field24 = 0;               // +0x24
  int32_t selected = 0;              // +0x28 1 while selected
  int32_t field2c = 0;               // +0x2c
  int32_t status = 0;                // +0x30 1 or 2 disabled, 2 destroyed
  int32_t alignment = 0;             // +0x34 its side (getAlignment)

  // MCX.EXE 2.99.7.2601 @ 0x00651b20 ??0GameObject@@QAE@XZ (GameObject::GameObject)
  GameObject();
  ~GameObject() override;

  int32_t init(ObjectType* type) override;
  void init() override;
  void destroy() override;
  ObjectType* getObjectType() override;
  int32_t kill() override;
  int32_t update() override;
  void render() override;
  vector_3d getPositionFromHS(uint32_t hotSpot) override;
  int32_t getUseMe() override;
  void getBlockAndVertexNumber(int32_t& block, int32_t& vertex) override;
  virtual int32_t init(FitIniFile* file);    // +0x48
  virtual int32_t onScreen();                // +0x4c
  virtual int32_t calcHitLocation(GameObject* attacker, int32_t weapon, int32_t attackSource, int32_t attackType);  // +0x50
  virtual void reduceAntiMissileAmmo(int32_t shots);  // +0x54
  virtual int32_t fireAntiMissileSystem(int32_t missiles, int32_t& shot);  // +0x58
  virtual int32_t handleWeaponHit(_WeaponShotInfo* shot, int32_t addMultiplayChunk);  // +0x5c
  virtual int32_t setControl(uint32_t type, uint32_t kind, int32_t id);  // +0x60
  virtual void killFireObject();             // +0x64
  virtual Team* getTeam();                   // +0x68
  virtual vector_3d getPosition();           // +0x6c
  virtual vector_3d relativePosition(float angle, float distance, uint32_t flags);  // +0x70
  virtual void setPosition(const vector_3d& newPosition);  // +0x74
  virtual void setTerrainPosition(const vector_2d& a, const vector_2d& b);  // +0x78
  virtual int32_t isPotentialContact();      // +0x7c
  virtual void setPotentialContact(int32_t level);  // +0x80
  virtual _PotentialContact* getPotentialContact();  // +0x84
  virtual void updateContactStatus(Team* team);  // +0x88
  virtual int32_t incContactCount(int32_t teamId);  // +0x8c
  virtual void setContactTagged(int32_t teamId, int32_t tagged);  // +0x90
  virtual int32_t getContactTagged(int32_t teamId);  // +0x94
  virtual int32_t getContactType(int32_t teamId);  // +0x98
  virtual int32_t getContactType(int32_t teamId, int32_t& tagged);  // +0x9c
  virtual vector_3d getVelocity();           // +0xa0
  virtual vector_2d getScreenPos(int32_t camera);  // +0xa4
  virtual void setVelocity(const vector_3d& velocity);  // +0xa8
  virtual frame_of_ref getFrame();           // +0xac
  virtual void setFrame(const frame_of_ref& frame);  // +0xb0
  virtual int32_t isCrippled();              // +0xb4
  virtual int32_t isDisabled();              // +0xb8
  virtual int32_t isDestroyed();             // +0xbc
  virtual float getDamage();                 // +0xc0
  virtual void setDamage(float newDamage);   // +0xc4
  virtual void setAlignment(int32_t newAlignment);  // +0xc8
  virtual void setCommanderId(int32_t id);   // +0xcc
  virtual int32_t getCommanderId();          // +0xd0
  virtual int32_t write(File* file);         // +0xd4
  virtual float distanceFrom(const vector_3d& goal);  // +0xd8
  virtual int32_t lineOfSight(GameObject* target);  // +0xdc
  virtual int32_t lineOfSight(vector_3d target);  // +0xe0
  virtual int32_t lineOfFire(GameObject* target);  // +0xe4
  virtual float relFacingTo(vector_3d goal, int32_t isMover);  // +0xe8
  virtual float relViewFacingTo(vector_3d goal);  // +0xec
  virtual int32_t openStatusWindow(int32_t x, int32_t y, int32_t w, int32_t h);  // +0xf0
  virtual int32_t closeStatusWindow();       // +0xf4
  virtual int32_t getMoveState();            // +0xf8
  virtual void setSelected(int32_t set);     // +0xfc
  virtual void orderWithdraw();              // +0x100
  virtual int32_t isWithdrawing();           // +0x104
  virtual float getExtentRadius();           // +0x108
  virtual void setExtentRadius(float radius);  // +0x10c
  virtual MechWarrior* getPilot();           // +0x110
  virtual int32_t isBuilding();              // +0x114
  virtual MechClass getMechClass();          // +0x118
  virtual int32_t inTransport();             // +0x11c
  virtual int32_t isCaptureable();           // +0x120
  virtual int32_t isPrison();                // +0x124
  virtual int32_t getAwake();                // +0x128
  virtual int32_t getExists();               // +0x12c
  virtual int32_t getExistsAndAwake();       // +0x130
  virtual void setUseMe(int32_t useMe);      // +0x134
  virtual void setExists(int32_t exists);    // +0x138
  virtual void setCaptured();                // +0x13c
  virtual void clearCaptured();              // +0x140
  virtual int32_t isCaptured();              // +0x144
  virtual void setTonnage(float tons);       // +0x148
  virtual float getTonnage();                // +0x14c
  virtual void setHeat(float heat);          // +0x150
  virtual float getHeat();                   // +0x154
  virtual void setCollisionFreeFrom(GameObject* object);  // +0x158
  virtual GameObject* getCollisionFreeFrom();  // +0x15c
  virtual void setCollisionFreeTime(float time);  // +0x160
  virtual float getCollisionFreeTime();      // +0x164
  virtual void setObjPosition(_ObjectPosition* objPosition);  // +0x168
  virtual _ObjectPosition* getObjPosition();  // +0x16c
  virtual void damageObject(float dmg);      // +0x170
  virtual int32_t getAlignment();            // +0x174
  virtual void setExplDmg(float dmg);        // +0x178
  virtual void setExplRad(float rad);        // +0x17c
  virtual float getExplDmg();                // +0x180
  virtual void setSalvage(SalvageItem* items);  // +0x184
  virtual SalvageItem* getSalvage();         // +0x188
  virtual int32_t getWindowsVisible();       // +0x18c
  virtual int32_t isRevealed();              // +0x190
  virtual GameObject* getCaptureBlocker(int32_t alignment);  // +0x194
  virtual void clearLineOfFire();            // +0x198
  virtual void restoreLineOfFire();          // +0x19c
  virtual int32_t getCurCV();                // +0x1a0
  virtual int32_t getMaxCV();                // +0x1a4
  virtual void setCurCV(int32_t cv);         // +0x1a8
  virtual int32_t isMarine();                // +0x1ac
  virtual float getRefitPoints();            // +0x1b0
  virtual int32_t burnRefitPoints(float points);  // +0x1b4
  virtual void incrementAttackers();         // +0x1b8
  virtual void decrementAttackers();         // +0x1bc
  virtual int32_t getNumAttackers();         // +0x1c0
};

// ---- BigGameObject: 0x84 bytes.
class BigGameObject : public GameObject {
 public:
  float tonnage = 0;                         // +0x38
  _ObjectPosition* objPosition = nullptr;    // +0x3c
  Team* team = nullptr;                      // +0x40
  _PotentialContact* potentialContact = nullptr;  // +0x44
  float damage = 0;                          // +0x48
  GameObject* collisionFreeFrom = nullptr;   // +0x4c
  float collisionFreeTime = 0;               // +0x50
  vector_2d screenPos{};                     // +0x54 where onScreen last put it
  uint8_t flags = 5;                         // +0x5c 1 awake, 2 exists, 4 use me, 8 captured
  int32_t windowsVisible = 0;                // +0x60 the turn onScreen last saw it
  float explRad = 0;                         // +0x64
  float explDmg = 0;                         // +0x68
  SalvageItem* salvage = nullptr;            // +0x6c
  int32_t maxCV = 0;                         // +0x70
  int32_t curCV = 0;                         // +0x74
  int32_t field78 = 0;                       // +0x78
  float field7c = 0;                         // +0x7c
  int32_t numAttackers = 0;                  // +0x80

  BigGameObject();
  ~BigGameObject() override;

  int32_t init(ObjectType* type) override;
  void init() override;
  void destroy() override;
  int32_t kill() override;
  int32_t update() override;
  void render() override;
  int32_t getUseMe() override;
  void setAwake(int32_t awake) override;
  int32_t init(FitIniFile* file) override;
  int32_t onScreen() override;
  Team* getTeam() override;
  int32_t isPotentialContact() override;
  void setPotentialContact(int32_t level) override;
  _PotentialContact* getPotentialContact() override;
  void updateContactStatus(Team* team) override;
  void setContactTagged(int32_t teamId, int32_t tagged) override;
  int32_t getContactTagged(int32_t teamId) override;
  int32_t getContactType(int32_t teamId) override;
  int32_t getContactType(int32_t teamId, int32_t& tagged) override;
  vector_2d getScreenPos(int32_t camera) override;
  float getDamage() override;
  void setDamage(float newDamage) override;
  void setAlignment(int32_t newAlignment) override;
  void setCommanderId(int32_t id) override;
  int32_t getCommanderId() override;
  int32_t write(File* file) override;
  int32_t isBuilding() override;
  MechClass getMechClass() override;
  int32_t inTransport() override;
  int32_t isCaptureable() override;
  int32_t isPrison() override;
  int32_t getAwake() override;
  int32_t getExists() override;
  int32_t getExistsAndAwake() override;
  void setUseMe(int32_t useMe) override;
  void setExists(int32_t exists) override;
  void setCaptured() override;
  void clearCaptured() override;
  int32_t isCaptured() override;
  void setTonnage(float tons) override;
  float getTonnage() override;
  void setCollisionFreeFrom(GameObject* object) override;
  GameObject* getCollisionFreeFrom() override;
  void setCollisionFreeTime(float time) override;
  float getCollisionFreeTime() override;
  void setObjPosition(_ObjectPosition* objPosition) override;
  _ObjectPosition* getObjPosition() override;
  void damageObject(float dmg) override;
  void setExplDmg(float dmg) override;
  void setExplRad(float rad) override;
  float getExplDmg() override;
  void setSalvage(SalvageItem* items) override;
  SalvageItem* getSalvage() override;
  int32_t getWindowsVisible() override;
  int32_t getCurCV() override;
  int32_t getMaxCV() override;
  void setCurCV(int32_t cv) override;
  void incrementAttackers() override;
  void decrementAttackers() override;
  int32_t getNumAttackers() override;
  virtual int32_t setTeam(Team* newTeam);    // +0x1c4
  virtual int32_t getContactCount(int32_t teamId);  // +0x1c8
  virtual int32_t getVitalInfo(void* info);  // +0x1cc
};

// ---- What several objects' functions do inline, written once.

class Camera;

// objectList's first list's tail, as CallArtillery, Artillery::update and CreateExplosion add inline (nothing when
// there is no list or no object). FIX (A): no objectList at all: the original read through the null one.
void addToFirstList(GameObject* object);

// Camera 1's view of an object, as the effects' onScreen (Artillery, CameraDrone, Explosion, Light, Debris) begin:
// where the terrain's projection of it falls, in screenPos. The camera, or none when camera 1 is missing or off.
Camera* projectOnScreen(BigGameObject* object);

// The 3x3 terrain blocks round block, as Artillery's and Explosion's handleStaticCollision walk them: each object
// on each block's TBlk list, then its RBlk list, given to detect (when there is one) with object.
void checkBlockObjects(GameObject* object, int32_t block, void (*detect)(GameObject* object, GameObject* other));
// The same walk over three blocks from each of three rows' first (Fire::handleStaticCollision's rows differ).
void checkBlockRows(GameObject* object, const int32_t rowStarts[3],
                    void (*detect)(GameObject* object, GameObject* other));
