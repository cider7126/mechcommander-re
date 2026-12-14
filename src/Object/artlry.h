#pragma once
// object\artlry: an artillery strike and the camera drone a sensor strike launches, and their types (the original's
// L:\mcx\Object\artlry.cpp). docs/objects.md, "Artillery and the camera drone".
#include <cstddef>
#include <cstdint>

#include "Object/gameobj.h"
#include "Object/objtype.h"
#include "Vfx/canvas.h"

class Camera;
class GVAppearance;
class SensorSystem;

// The map and terrain calls the hooks default to. FIX (A): none with no object map or terrain.
void mapTileCellToWorldPos(int32_t tileRow, int32_t tileCol, int32_t cellRow, int32_t cellCol, vector_3d& pos);
void addToGameObjectMap(GameObject* object);
void updateGameObjectMap(GameObject* object, int32_t arg);
void terrainMarkRadiusSeen(vector_3d& position, vector_3d& facing, float arc, float range, uint8_t who);

void interfaceRefreshStrikeButtons();
float scenarioDroneSightRange();

void networkAddArtilleryChunk(int32_t commanderId, int32_t strikeType, vector_3d position, int32_t seconds);
void networkAddMineChunk(int32_t mineRow, int32_t mineCol, int32_t team, int32_t state, int32_t kind);

struct ArtilleryHooks {
  // theInterface's four artillery buttons (its +0x9c, then +0x74c on): each one's vtable +0x40.
  void (*refreshStrikeButtons)() = interfaceRefreshStrikeButtons;  // stands for 0x0064df00-0x0064df22: theInterface 0x007ab1dc +0x9c, each button's vtable +0x40
  // test seams: MPlayer's (0x007a9e2c) addArtilleryChunk (0x00605c80) and addMineChunk (0x00605d10) (MC1-278)
  void (*addArtilleryChunk)(int32_t commanderId, int32_t strikeType, vector_3d position, int32_t time) =
      networkAddArtilleryChunk;
  void (*addMineChunk)(int32_t row, int32_t col, int32_t state, int32_t size, int32_t kind) = networkAddMineChunk;
  // mapTileCellToWorldPos (0x006b93f0): a movement cell's world position.
  void (*mapTileCellToWorldPos)(int32_t row, int32_t col, int32_t cellRow, int32_t cellCol, vector_3d& pos) = ::mapTileCellToWorldPos;  // stands for mapTileCellToWorldPos 0x006b93f0
  // GameObjectMap's (0x00807fe0) addObject and updateObject.
  void (*addToObjectMap)(GameObject* object) = addToGameObjectMap;  // stands for ObjectMap::addObject 0x006bb4d0
  void (*updateObjectMap)(GameObject* object, int32_t arg) = updateGameObjectMap;  // stands for ObjectMap::updateObject 0x006bb5f0
  // scenario's (0x00809404) +0x278: the sight range (the drone halves it).
  float (*scenarioSightRange)() = scenarioDroneSightRange;  // stands for scenario +0x278 at 0x0066e23f
  // The drone's land revealed (Terrain::markRadiusSeen, 0x0073c600): unset, land's own.
  void (*markRadiusSeen)(vector_3d& position, vector_3d& facing, float arc, float range, uint8_t who) = terrainMarkRadiusSeen;  // stands for Terrain::markRadiusSeen 0x0073c600
};
extern ArtilleryHooks artilleryHooks;

extern GameObject* BadGuy;          // 0x007de668 the last to hit a camera drone
extern int32_t MineExplosion;       // 0x00808c98 a mine's explosion type
extern float MineSplashDamage;      // 0x00808c8c
extern float MineSplashRange;       // 0x00808bc0 meters
extern float MineDamage;            // 0x00808fd8 a mine's hit on what sets it off
extern float MineWaitTime;          // 0x008093e0 seconds a vehicle on a tile waits before it lays a mine there
extern int32_t NumCameraDrones;     // 0x007dd018 the drones launched (their ids from 0x802c8)
extern uint8_t launchedColor;       // 0x0078e518 0x1f (nothing reads it)
// The artillery types CallArtillery makes, by strike type (0x0078e4f8).
extern const int32_t ArtilleryTypes[8];

// MCX.EXE 2.99.7.2601 @ 0x0064dda0 ?CallArtillery@@YAXJJVvector_3d@@JH@Z (CallArtillery)
void CallArtillery(int32_t commanderId, int32_t strikeType, vector_3d position, int32_t time, int32_t commanderLast);

// 0x14 bytes, systemHeap.
struct ArtilleryChunk {
  int8_t commanderId = 0;  // +0x00
  int8_t strikeType = 0;   // +0x01
  int32_t row = 0;         // +0x04 its movement cell
  int32_t col = 0;         // +0x08
  int8_t seconds = 0;      // +0x0c build's last argument
  uint32_t data = 0;       // +0x10 pack's word

  // MCX.EXE 2.99.7.2601 @ 0x0064dfa0 ??2ArtilleryChunk@@SAPAXI@Z (ArtilleryChunk::operator new)
  static void* operator new(size_t size);
  // MCX.EXE 2.99.7.2601 @ 0x0064dfd0 ??3ArtilleryChunk@@SAXPAX@Z (ArtilleryChunk::operator delete)
  static void operator delete(void* p);
  void build(int32_t commander, int32_t type, vector_3d position, int32_t secs);
  void pack();
  void unpack();
  int32_t equalTo(ArtilleryChunk* chunk);
};
static_assert(sizeof(ArtilleryChunk) == 0x14, "ArtilleryChunk is the original's 0x14 bytes");

// ---- Artillery: 0xd8 bytes, vtable 0x0077c350.
class Artillery : public BigGameObject {
 public:
  int32_t justCreated = 1;       // +0x84 setJustCreated still to run
  uint32_t currentFrame = 0;     // +0x88
  float frameTime = 0;           // +0x8c seconds animated
  int32_t lastFrame = 0;         // +0x90 the frames counted so far
  float boundsLeft = 0;          // +0x94 recalcBounds'
  float boundsTop = 0;           // +0x98
  float boundsRight = 0;         // +0x9c
  float boundsBottom = 0;        // +0xa0
  float timeToImpact = -1.0f;    // +0xa4 seconds
  float timeToLaunch = -1.0f;    // +0xa8
  float sensorRange = 0;         // +0xac
  float sensorTime = 0;          // +0xb0
  SensorSystem* sensor = nullptr;  // +0xb4
  float startTime = 0;           // +0xb8
  int32_t impactDone = 0;        // +0xbc
  int32_t sensorActive = 0;      // +0xc0
  char timeString[8] = {};       // +0xc4 "m:ss", drawn over it
  int32_t commanderLast = 1;     // +0xcc CallArtillery's last argument
  int32_t soundPlayed = 0;       // +0xd0
  int32_t* explosionsDone = nullptr;  // +0xd4 a flag an explosion, systemHeap

  Artillery() { objectClass = 7; }
  ~Artillery() override;

  int32_t init(ObjectType* type) override;
  void init() override;
  void destroy() override;
  int32_t kill() override;
  int32_t update() override;
  void render() override;
  int32_t handleEvent(ObjectEvent* event) override;
  void handleStaticCollision() override;
  int32_t onScreen() override;

  void setJustCreated();
  void setSensorData(Team* team, float time, float range);
  int32_t recalcBounds(Camera* camera);
  void drawSelectBox(uint8_t color);

 private:
  int32_t fireExplosions();
};

// ---- CameraDrone: 0xc4 bytes, vtable 0x0077c910.
class CameraDrone : public BigGameObject {
 public:
  int8_t direction = -1;       // +0x84 0 north, 1 east, 2 south, 3 west: its square spiral's leg
  int8_t step = 1;             // +0x85 the leg's length, tiles
  int32_t targetRow = -1;      // +0x88 the tile it flies to
  int32_t targetCol = -1;      // +0x8c
  float velocity = 0;          // +0x90 meters a second
  int32_t health = 0;          // +0x94 the type's maxDamage, less each hit
  frame_of_ref frame{UnitX, UnitY, UnitZ};  // +0x98
  float startTime = -1.0f;     // +0xbc
  GVAppearance* appearance = nullptr;  // +0xc0

  CameraDrone() { objectClass = 0x1c; }
  ~CameraDrone() override;

  int32_t init(ObjectType* type) override;
  void init() override;
  void destroy() override;
  int32_t kill() override;
  int32_t update() override;
  void render() override;
  void* getAppearance() override;
  int32_t handleEvent(ObjectEvent* event) override;
  int32_t onScreen() override;
  int32_t handleWeaponHit(_WeaponShotInfo* shot, int32_t addMultiplayChunk) override;
  frame_of_ref getFrame() override;

  void findNextTargetTile();
};

class ArtilleryType : public ObjectType {
 public:
  uint8_t* shape = nullptr;            // +0x30 ArtillerySpriteName's shape file, in the sprite manager's shape RAM
  uint32_t frameCount = 0;             // +0x34
  uint32_t startFrame = 0;             // +0x38
  float frameRate = 0;                 // +0x3c
  float nominalTimeToImpact = 0;       // +0x40
  float nominalTimeToLaunch = 0;       // +0x44 impact time - 10 when not given
  float nominalDamage = 0;             // +0x48
  float nominalMajorRange = 0;         // +0x4c
  float nominalMajorHits = 0;          // +0x50
  float nominalMinorRange = 0;         // +0x54
  float nominalMinorHits = 0;          // +0x58
  float nominalSensorTime = 0;         // +0x5c
  float nominalSensorRange = 0;        // +0x60
  float fontScale = 0;                 // +0x64
  float fontXOffset = 0;               // +0x68
  float fontYOffset = 0;               // +0x6c
  uint32_t fontColor = 0;              // +0x70
  int32_t numExplosions = 0;           // +0x74 only with damage
  float* explosionOffsetX = nullptr;   // +0x78 systemHeap, numExplosions each
  float* explosionOffsetY = nullptr;   // +0x7c
  float* explosionDelay = nullptr;     // +0x80
  int32_t explosionsPerExplosion = 0;  // +0x84
  int32_t explosionRandomOffsetX = 0;  // +0x88
  int32_t explosionRandomOffsetY = 0;  // +0x8c
  int32_t minArtilleryHeadRange = 0;   // +0x90 5 when not given
  // docs/sprites.md, "Damaged shapes"), FIX (A).
  sprites::TableHold shapeHold;

  int32_t init(File* objFile, uint32_t fileSize) override;
  // MCX.EXE 2.99.7.2601 @ 0x00690850 ??_EArtilleryType@@UAEPAXI@Z (ArtilleryType::`vector deleting destructor')
  ~ArtilleryType() override { ArtilleryType::destroy(); }
  void destroy() override;
  GameObject* createInstance() override;
  int32_t handleCollision(GameObject* collidee, GameObject* collider) override;
  // MCX.EXE 2.99.7.2601 @ 0x0064f8f0 ?handleDestruction@ArtilleryType@@UAEHPAVGameObject@@0@Z (ArtilleryType::handleDestruction)
  int32_t handleDestruction(GameObject*, GameObject*) override { return 0; }
};

class CameraDroneType : public ObjectType {
 public:
  float maxVelocity = 0;  // +0x30 (unset by the constructor)
  int32_t maxDamage = 0;  // +0x34 (unset by the constructor)
  int32_t brValue = 0;    // +0x38 BRValue, 0 when not given (unset by the constructor)

  int32_t init(File* objFile, uint32_t fileSize) override;
  // MCX.EXE 2.99.7.2601 @ 0x006908a0 ??_ECameraDroneType@@UAEPAXI@Z (CameraDroneType::`vector deleting destructor')
  ~CameraDroneType() override { CameraDroneType::destroy(); }
  // MCX.EXE 2.99.7.2601 @ 0x00650e80 ?destroy@CameraDroneType@@UAEXXZ (CameraDroneType::destroy)
  void destroy() override {}
  GameObject* createInstance() override;
  // MCX.EXE 2.99.7.2601 @ 0x00690890 ?handleCollision@CameraDroneType@@UAEHPAVGameObject@@0@Z (CameraDroneType::handleCollision)
  int32_t handleCollision(GameObject*, GameObject*) override { return 0; }
  int32_t handleDestruction(GameObject* collidee, GameObject* collider) override;
};
