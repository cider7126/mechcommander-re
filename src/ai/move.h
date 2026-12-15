#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "Lib/cvmath.h"

class File;
class FitIniFile;
class GameObject;
class MechWarrior;
class ObjectBlockManager;
class PriorityQueue;
struct ObjectQueueNode;
struct _ObjectPosition;

struct MapTile {
  uint32_t word0;
  uint32_t word1;

  // MCX.EXE 2.99.7.2601 @ 0x00686910 ?getCellPassable@_MapTile@@QAEKJJ@Z (_MapTile::getCellPassable)
  uint32_t getCellPassable(int32_t cellRow, int32_t cellCol) const {
    const uint32_t bit = (uint32_t(cellRow) * 3u + uint32_t(cellCol)) * 2u;
    return (word0 & (0x4000u << (bit & 31))) >> ((bit + 0xe) & 31);
  }
  // MCX.EXE 2.99.7.2601 @ 0x0068a100 ?getCellPathLocked@_MapTile@@QAEKJJ@Z (_MapTile::getCellPathLocked)
  uint32_t getCellPathLocked(int32_t cellRow, int32_t cellCol) const {
    const uint32_t k = uint8_t(cellCol + cellRow * 3);
    return ((0x8000u << (k & 31)) & word1) >> ((k + 0xf) & 31);
  }
  // MCX.EXE 2.99.7.2601 @ 0x0068ab30 ?setCellPathLocked@_MapTile@@QAEXJJK@Z (_MapTile::setCellPathLocked)
  void setCellPathLocked(int32_t cellRow, int32_t cellCol, uint32_t value) {
    const uint32_t k = uint8_t(cellCol + cellRow * 3);
    word1 = (value << ((k + 0xf) & 31)) | (~(0x8000u << (k & 31)) & word1);
  }
};

constexpr int32_t MAX_MAP_TILES = 240;
constexpr int32_t MAX_MAP_CELLS = MAX_MAP_TILES * 3;
constexpr int32_t MAX_PRESERVED_TILES = 300;

struct PreservedTile {
  int16_t row;
  int16_t col;
  uint32_t word0;
};

class ScenarioMap {
 public:
  MapTile* map = nullptr;       // +0x000
  int32_t height = 0;           // +0x004
  int32_t width = 0;            // +0x008
  int32_t baseElevation = 0;    // +0x00c
  // FIX (A): docs/fixes.md (ScenarioMap).
  int32_t numPreserved = 0;
  PreservedTile preserved[MAX_PRESERVED_TILES] = {};  // +0x014
  uint8_t* pathMap = nullptr;   // +0x974
  // FIX (A): docs/fixes.md (ScenarioMap).
  std::vector<PreservedTile> overflow;

  static void* operator new(size_t size) noexcept;
  static void operator delete(void* p);

  void init(int32_t numColumns, int32_t numRows);
  int32_t init(File* mapFile);
  int32_t init(void* scenario);
  int32_t write(File* mapFile);
  void destroy();
  void print(char* fileName, int32_t row, int32_t col, int32_t rows, int32_t cols);

  int32_t inBounds(int32_t row, int32_t col);
  MapTile getTile(int32_t row, int32_t col);
  void worldToMapPos(vector_3d pos, int32_t& tileRow, int32_t& tileCol, int32_t& cellRow, int32_t& cellCol);
  void worldToMapTilePos(vector_3d pos, int32_t& tileRow, int32_t& tileCol);
  int32_t cellPassable(vector_3d pos);
  float getTerrainElevation(vector_3d pos);

  void spreadState(int32_t cellRow, int32_t cellCol, int32_t radius);
  int32_t placeObject(vector_3d position, float radius);
  int32_t placeObjects(ObjectQueueNode* objects);
  void placeTerrainObject(GameObject* object);
  void placeTerrainObjects(ObjectBlockManager* manager);
  void updateMovingObjects();
  void restorePreservedMap();
  int32_t getLOS(vector_3d pos);
  uint32_t getInnerSphereMine(int32_t row, int32_t col, int32_t cellRow, int32_t cellCol);
  uint32_t getClanMine(int32_t row, int32_t col, int32_t cellRow, int32_t cellCol);
  int32_t getLOF(vector_3d pos);
  int32_t lineOfSight(vector_3d from, vector_3d to);
  int32_t lineOfFire(vector_3d from, vector_3d to);
  void lineOfSensor(vector_3d from, vector_3d to, int32_t& terrainBlocks, int32_t& objectBlocks);
  int32_t getOverlayWeight(int32_t row, int32_t col, int32_t cellRow, int32_t cellCol, GameObject* mover);

  // FIX (A): docs/fixes.md (ScenarioMap).
  MapTile cellAt(int32_t row, int32_t col) const;
  // The tile in the map's cells, none for a tile outside them (cellAt's FIX (A)).
  MapTile* tileAt(int32_t row, int32_t col);
  // MCX.EXE 2.99.7.2601 @ 0x0068a130 ?getCellPathLocked@ScenarioMap@@QAEKJJJJ@Z (ScenarioMap::getCellPathLocked)
  // FIX (A): docs/fixes.md (ScenarioMap).
  uint32_t getCellPathLocked(int32_t row, int32_t col, int32_t cellRow, int32_t cellCol) const {
    return cellAt(row, col).getCellPathLocked(cellRow, cellCol);
  }
  // MCX.EXE 2.99.7.2601 @ 0x0068ab70 ?setCellPathLocked@ScenarioMap@@QAEXJJJJK@Z (ScenarioMap::setCellPathLocked)
  // FIX (A): docs/fixes.md (ScenarioMap).
  void setCellPathLocked(int32_t row, int32_t col, int32_t cellRow, int32_t cellCol, uint32_t value);
};

struct _ObjectPosition {
  GameObject* object = nullptr;     // +0x00
  int32_t row = 0;                  // +0x04
  int32_t col = 0;                  // +0x08
  int32_t cellRow = 0;              // +0x0c
  int32_t cellCol = 0;              // +0x10
  int32_t mapCellRow = 0;           // +0x14
  int32_t mapCellCol = 0;           // +0x18
  _ObjectPosition* prev = nullptr;  // +0x1c
  _ObjectPosition* next = nullptr;  // +0x20
};

class ObjectMap {
 public:
  ScenarioMap* map = nullptr;          // +0x00
  int32_t height = 0;                  // +0x04
  int32_t width = 0;                   // +0x08
  _ObjectPosition** rows = nullptr;    // +0x0c
  uint32_t mapBlock = 0;               // +0x00 as the original's; FIX (A): docs/fixes.md (ObjectMap::destroy).

  static void* operator new(size_t size) noexcept;
  static void operator delete(void* p);
  void init(ScenarioMap* scenarioMap);
  void addObject(GameObject* object);
  int32_t updateObject(GameObject* object, int32_t unused);
  void removeObject(GameObject* object);
  int32_t getNumObjects(int32_t row, int32_t col);
  int32_t getNumSensorBlockingObjects(int32_t row, int32_t col);
  void destroy();
};

class MoveChunk {
 public:
  int32_t stepCoords[4][4];   // +0x00
  int32_t stepRelation[3];    // +0x40
  int32_t numSteps;           // +0x4c
  int32_t run;                // +0x50
  uint32_t data;              // +0x54

  static void* operator new(size_t size) noexcept;
  static void operator delete(void* p);
  void init();
  void build(GameObject* mover, class MovePath* path1, class MovePath* path2);
  void build(GameObject* mover, vector_3d jumpGoal);
  void pack(GameObject* mover);
  void unpack(GameObject* mover);
  int32_t equalTo(GameObject* mover, MoveChunk* chunk);
};

struct PathStep {
  int16_t tileRow;        // +0x00
  int16_t tileCol;        // +0x02
  int16_t cellRow;        // +0x04
  int16_t cellCol;        // +0x06
  float distanceToGoal;   // +0x08
  vector_3d destination;  // +0x0c
  int8_t direction;       // +0x18
  uint8_t pad19[3];
};

constexpr int32_t MAX_STEPS_PER_MOVEPATH = 200;

class MovePath {
 public:
  vector_3d goal;                               // +0x0000
  vector_3d target;                             // +0x000c
  int32_t numSteps;                             // +0x0018
  int32_t numStepsWhenNotPaused;                // +0x001c
  int32_t curStep;                              // +0x0020
  int32_t cost;                                 // +0x0024
  PathStep stepList[MAX_STEPS_PER_MOVEPATH];    // +0x0028
  int32_t marked;                               // +0x1608
  int32_t globalStep;                           // +0x160c

  static void* operator new(size_t size) noexcept;
  static void operator delete(void* p);
  int32_t init(int32_t numSteps);
  void clear();
  void destroy();
  double getDistanceLeft(vector_3d position, int32_t step);
  void mark();
  void unmark();
  void lock(int32_t start, int32_t range, uint32_t setting);
  int32_t isLocked(int32_t start, int32_t range, int32_t* reachedEnd);
  int32_t isBlocked(int32_t start, int32_t range, int32_t* reachedEnd);
  int32_t crossesBridge(int32_t start, int32_t range);
  int32_t crossesTile(int32_t start, int32_t range, int32_t tileRow, int32_t tileCol);
  int32_t crossesClosedClanGate(int32_t start, int32_t range);
  int32_t crossesClosedISGate(int32_t start, int32_t range);
  int32_t crossesClosedGate(int32_t start, int32_t range);
  void setMoveChunk(MoveChunk* chunk);
  void getMoveChunk(MoveChunk* chunk, int32_t start, int32_t range, int32_t run);
  void setDestination(int32_t step, vector_3d destination);
  // FIX (A): docs/fixes.md (stepOf).
  PathStep step(int32_t i) const;
};

struct _PathQueueRec {
  float priority = 0;              // +0x00
  MechWarrior* pilot = nullptr;    // +0x04
  int32_t selectionIndex = 0;      // +0x08
  uint32_t moveParams = 0;         // +0x0c
  int32_t field10 = 0;             // +0x10
  int32_t field14 = 0;             // +0x14
  int32_t initPos = 0;             // +0x18
  _PathQueueRec* prev = nullptr;   // +0x1c
  _PathQueueRec* next = nullptr;   // +0x20
  uint32_t pilotBlock = 0;
};

constexpr int32_t MAX_PATH_REQUESTS = 300;

class MovePathManager {
 public:
  _PathQueueRec pool[MAX_PATH_REQUESTS];  // +0x0000
  _PathQueueRec* queueFront = nullptr;    // +0x2a30
  _PathQueueRec* queueEnd = nullptr;      // +0x2a34
  _PathQueueRec* freeList = nullptr;      // +0x2a38

  static void* operator new(size_t size) noexcept;
  static void operator delete(void* p);
  int32_t init();
  void destroy();
  void remove(_PathQueueRec* rec);
  _PathQueueRec* remove(MechWarrior* pilot);
  void request(MechWarrior* pilot, int32_t selectionIndex, uint32_t moveParams, float priority, int32_t initPos);
  void calcPath();
  void update();
};

#pragma pack(push, 1)
struct DoorInfo {
  int16_t door;  // +0x0
  int8_t side;   // +0x2
};
struct DoorLink {
  int16_t door;  // +0x0
  int8_t side;   // +0x2
  int32_t cost;  // +0x3
};
struct GlobalMapArea {
  int16_t sectorRow;  // +0x00
  int16_t sectorCol;  // +0x02
  uint32_t doors;     // +0x04
  int32_t type;       // +0x08
  int8_t numDoors;    // +0x0c
  int32_t field0d;    // +0x0d
  int32_t field11;    // +0x11
  int32_t field15;    // +0x15
  int32_t closed;     // +0x19
  int32_t field1d;    // +0x1d
  int32_t field21;    // +0x21
  int32_t field25;    // +0x25
};
struct GlobalMapDoor {
  int16_t row;            // +0x00
  int16_t col;            // +0x02
  uint8_t cellRow;        // +0x04
  uint8_t cellCol;        // +0x05
  int8_t length;          // +0x06
  int32_t open;           // +0x07
  int16_t area[2];        // +0x0b
  int16_t field0f[2];     // +0x0f
  int8_t direction[2];    // +0x13
  int8_t numLinks[2];     // +0x15
  uint32_t links[2];      // +0x17
  int32_t cost;           // +0x1f
  int32_t parent;         // +0x23
  int32_t entrySide;      // +0x27
  uint32_t flags;         // +0x2b
  int32_t g;              // +0x2f
  int32_t hPrime;         // +0x33
  int32_t fPrime;         // +0x37
};
#pragma pack(pop)
static_assert(sizeof(DoorInfo) == 3 && sizeof(DoorLink) == 7, "the original's records");
static_assert(sizeof(GlobalMapArea) == 0x29 && sizeof(GlobalMapDoor) == 0x3b, "the original's records");

struct GlobalPathStep {
  int32_t field00;      // +0x00
  int32_t area;         // +0x04
  int32_t exitDoor;     // +0x08
  uint8_t field0c[0x18];
  int32_t exitCell[2];  // +0x24
  int32_t costLeft;     // +0x2c
};
static_assert(sizeof(GlobalPathStep) == 0x30, "the original's step");
constexpr int32_t MAX_GLOBAL_PATH_STEPS = 0x50;

class GlobalMap {
 public:
  int32_t startRow = 0;              // +0x00
  int32_t startCol = 0;              // +0x04
  int32_t height = 0;                // +0x08
  int32_t width = 0;                 // +0x0c
  int32_t sectorDim = 12;            // +0x10
  int32_t sectorHeight = 0;          // +0x14
  int32_t sectorWidth = 0;           // +0x18
  int32_t numAreas = 0;              // +0x1c
  int32_t numDoors = 0;              // +0x20
  int32_t numDoorInfos = 0;          // +0x24
  int32_t numDoorLinks = 0;          // +0x28
  uint8_t* areaMapSmall = nullptr;   // +0x2c
  int16_t* areaMap = nullptr;        // +0x30
  GlobalMapArea* areas = nullptr;    // +0x34
  GlobalMapDoor* doors = nullptr;    // +0x38
  DoorInfo* doorInfos = nullptr;     // +0x3c
  DoorLink* doorLinks = nullptr;     // +0x40
  GlobalMapDoor* doorBuildList = nullptr;  // +0x44
  // FIX (A): docs/fixes.md (GlobalMap).
  uint8_t* pathCostTable = nullptr;
  int32_t costTableCol = 0;          // +0x4c
  int32_t goalSectorRow = 0;         // +0x50
  int32_t goalSectorCol = 0;         // +0x54
  bool inHeap = false;

  static int32_t minTileR;           // 0x00807fa8
  static int32_t maxTileR;           // 0x00807fac
  static int32_t minTileC;           // 0x00807fb0
  static int32_t maxTileC;           // 0x00807fb4

  GlobalMap();
  static void* operator new(size_t size) noexcept;
  static void operator delete(void* p);
  int32_t calcArea(int32_t row, int32_t col);
  void init(int32_t numRows, int32_t numCols);
  int32_t init(File* file);
  int32_t write(File* file);
  int32_t setTempArea(int32_t row, int32_t col, int32_t unused);
  int32_t fillNorthSouthBridgeArea(ScenarioMap* map, int32_t row, int32_t col, int32_t area);
  int32_t fillEastWestBridgeArea(ScenarioMap* map, int32_t row, int32_t col, int32_t area);
  int32_t fillNorthSouthRailroadBridgeArea(ScenarioMap* map, int32_t row, int32_t col, int32_t area);
  int32_t fillEastWestRailroadBridgeArea(ScenarioMap* map, int32_t row, int32_t col, int32_t area);
  int32_t fillArea(ScenarioMap* map, int32_t row, int32_t col, int32_t area);
  void calcSectorAreas(ScenarioMap* map, int32_t sectorRow, int32_t sectorCol);
  void calcAreas(ScenarioMap* map);
  void calcBridges(ScenarioMap* map);
  void beginDoorProcessing();
  void addDoor(int32_t area1, int32_t area2, int32_t row, int32_t col, int32_t cellRow, int32_t cellCol,
               int32_t length, int32_t direction);
  void endDoorProcessing();
  int32_t numAreaDoors(int32_t area);
  void getAreaDoors(int32_t area, DoorInfo* doorList);
  void calcGlobalDoors(ScenarioMap* map);
  void calcAreaDoors();
  int32_t calcLinkCost(int32_t fromDoor, int32_t area, int32_t toDoor);
  void calcDoorLinks();
  void calcSectorPaths(ScenarioMap* map, int32_t sectorRow, int32_t sectorCol);
  void calcPathCostTable();
  int32_t exitDirection(int32_t doorIndex, int32_t fromArea);
  void getDoorTiles(int32_t area, int32_t door, GlobalMapDoor* doorTiles);
  vector_3d getDoorWorldPos(int32_t area, int32_t door, int32_t* cell);
  int32_t init(ScenarioMap* map, int32_t row, int32_t col, int32_t numRows, int32_t numCols);
  void setStartDoor(int32_t startArea);
  void resetStartDoor(int32_t startArea);
  void setGoalDoor(int32_t goalArea);
  void resetGoalDoor(int32_t goalArea);
  int32_t calcHPrime(int32_t door);
  int32_t calcPath(int32_t startArea, int32_t goalArea, GlobalPathStep* path);
  void propogateCost(int32_t door, int32_t cost, int32_t entrySide, int32_t g);
  int32_t calcPath(vector_3d start, vector_3d goal, GlobalPathStep* path);
  int32_t getPathCost(int32_t startArea, int32_t goalArea);
  void openDoor(int32_t door);
  void closeDoor(int32_t door);
  void closeArea(int32_t area);
  void print(char* fileName, int32_t row, int32_t col, int32_t rows, int32_t cols);
  void destroy();
};

// FIX (A): docs/fixes.md (GlobalMap).
int32_t areaAt(int32_t row, int32_t col);

int32_t moverOverlayWeightClass(GameObject* mover);
int32_t groundVehicleSkipsMines(GameObject* vehicle);
int32_t groundVehicleSeeksMiddles(GameObject* vehicle);

struct MoveHooks {
  const char* (*moverName)(GameObject* mover) = nullptr;  // FIX (A): the debug dump (docs/fixes.md)
  int32_t (*overlayWeightClass)(GameObject* mover) = moverOverlayWeightClass;  // stands for Mover vtable +0x204 in 0x006bb1d0
  void (*writeDebugFile)(const char* name, const char* text) = nullptr;  // FIX (A): the debug dump (docs/fixes.md)
  int32_t (*globalPathCost)(int32_t fromArea, int32_t toArea) = nullptr;  // inline in 0x006c1c00 (MoveMap::markEscapeGoalCells)
  int32_t (*vehicleSkipsMines)(GameObject* vehicle) = groundVehicleSkipsMines;  // stands for +0x8d0 at 0x006c1738
  int32_t (*vehicleSeeksMiddles)(GameObject* vehicle) = groundVehicleSeeksMiddles;  // stands for 0x006c1b20-0x006c1b37
};
extern MoveHooks moveHooks;

struct MoveMapNode {
  int32_t cost;     // +0x00
  int32_t parent;   // +0x04
  uint32_t flags;   // +0x08
  int32_t g;        // +0x0c
  int32_t hPrime;   // +0x10
  int32_t fPrime;   // +0x14
};

constexpr int32_t NUM_CELL_OFFSETS = 104;

class MoveMap {
 public:
  int32_t ULr = 0;                   // +0x00
  int32_t ULc = 0;                   // +0x04
  int32_t cellULr = 0;               // +0x08
  int32_t cellULc = 0;               // +0x0c
  int32_t maxWidth = 0;              // +0x10
  int32_t maxHeight = 0;             // +0x14
  int32_t maxCellWidth = 0;          // +0x18
  int32_t maxCellHeight = 0;         // +0x1c
  int32_t width = 0;                 // +0x20
  int32_t height = 0;                // +0x24
  int32_t cellWidth = 0;             // +0x28
  int32_t cellHeight = 0;            // +0x2c
  MoveMapNode* map = nullptr;        // +0x30
  vector_3d start{};                 // +0x34
  int32_t startR = -1;               // +0x40
  int32_t startC = -1;               // +0x44
  vector_3d goal{};                  // +0x48
  int32_t goalR = -1;                // +0x54
  int32_t goalC = -1;                // +0x58
  int32_t door = -1;                 // +0x5c
  int32_t areaSide = -1;             // +0x60
  int32_t doorDirection = -1;        // +0x64
  vector_3d target{-999999.0f, -999999.0f, -999999.0f};  // +0x68
  int32_t clearCost = 1;             // +0x74
  int32_t jumpCost = 0;              // +0x78
  int32_t numOffsets = 8;            // +0x7c
  float calcTime = 0;                // +0x80
  int32_t* overlayWeightTable = nullptr;  // +0x84
  int32_t numNodes = 0;

  MoveMap();
  static void* operator new(size_t size) noexcept;
  static void operator delete(void* p);
  void init(int32_t newWidth, int32_t newHeight);
  void clear();
  void placeMovers(int32_t unused);
  int32_t init(FitIniFile* file);
  void setTarget(vector_3d newTarget);
  void setStart(vector_3d* pos, int32_t row, int32_t col);
  void setGoal(vector_3d pos, int32_t row, int32_t col);
  void setGoal(int32_t area, int32_t doorIndex);
  int32_t setUp(ScenarioMap* scenarioMap, int32_t ulRow, int32_t ulCol, int32_t rows, int32_t cols,
                vector_3d* startPos, int32_t startRow, int32_t startCol, vector_3d goalPos, int32_t goalRow,
                int32_t goalCol, int32_t* weights, int32_t newClearCost, int32_t newJumpCost, int32_t offsets,
                uint32_t moveParams);
  int32_t markEscapeGoalCells(vector_3d pos);
  int32_t setUp(ScenarioMap* scenarioMap, int32_t ulRow, int32_t ulCol, int32_t rows, int32_t cols,
                vector_3d* startPos, int32_t startRow, int32_t startCol, int32_t area, int32_t doorIndex,
                vector_3d goalPos, int32_t* weights, int32_t newClearCost, int32_t newJumpCost, int32_t offsets,
                uint32_t moveParams);
  int32_t markGoalCells(vector_3d pos);
  int32_t calcPath(MovePath* path, vector_3d* goalWorldPos, int32_t* cellReached);
  int32_t adjacentCellOpen(int32_t row, int32_t col, int32_t dir);
  void propogateCost(int32_t row, int32_t col, int32_t cost, int32_t g);
  int32_t calcEscapePath(MovePath* path, vector_3d* goalWorldPos, int32_t* cellReached);
  void writeDebug(File* file);
  void destroy();

  // FIX (A): docs/fixes.md (nodeAt).
  MoveMapNode* node(int32_t row, int32_t col);
};

extern ScenarioMap* GameMap;                         // 0x00807fd8
extern GlobalMap* GlobalMoveMap;                     // 0x00807fdc
extern ObjectMap* GameObjectMap;                     // 0x00807fe0
extern MovePathManager* PathManager;                 // 0x00807fe4
extern PriorityQueue* openList;                      // 0x00807fcc
extern MoveMap* PathFindMap;                         // 0x007e36f0
extern int32_t BlockWallTiles;                       // 0x00794828
extern const int8_t OverlayIsDirtRoad[76];           // 0x00794f78
extern const int8_t TileIsWater[60];                 // 0x00794fc4
extern GameObject* MovingObject;                     // 0x00807fc4
extern int32_t MoveChunkUnpackErr;                   // 0x00807fb8
extern int32_t NumPathsInQueue;                      // 0x00807ff0
extern int32_t PreserveMapTiles;                     // 0x00808010
extern int32_t MaxMovePathSteps;                     // 0x0080801c
extern float tileRowToWorldCoord[MAX_MAP_TILES];     // 0x008035b8
extern float tileColToWorldCoord[MAX_MAP_TILES];     // 0x00803058
extern float cellRowToWorldCoord[MAX_MAP_CELLS];     // 0x00803be8
extern float cellColToWorldCoord[MAX_MAP_CELLS];     // 0x0080250c
extern float cellToWorldCoord[3];                    // 0x0080304c
extern int32_t tileMulMAPCELL_DIM[MAX_MAP_TILES];    // 0x00807be4
extern float MetersPerCell;                          // 0x00808014
extern float MapCellDiagonal;                        // 0x00807ff4
extern float HalfMapCell;                            // 0x00807ff8
extern float VerticesMapSideDivTwo;                  // 0x00807ffc
extern float MetersMapSideDivTwo;                    // 0x00808000
extern float metersPerWorldUnit;                     // 0x007a1c20
extern float worldUnitsPerMeter;                     // 0x007a1c1c
extern int32_t OverlayWeightIndex[75];               // 0x00803abc
extern int32_t OverlayWeightTable[5 * 0x2a3];        // 0x00804728
extern const int8_t rowShift[8];                     // 0x00794838
extern const int8_t colShift[8];                     // 0x00794840
extern const int8_t mineLayout[4][9];                // 0x00794dd4
extern const int8_t OverlayIsBridge[76];             // 0x00794ee0
int8_t isBridge(uint32_t overlay);
extern const int8_t OverlayIsClosedGate[76];         // 0x00794f2c
extern const int32_t adjCellTable[9][8][4];          // 0x00795000
extern const int32_t GateOverlayTable[3][8];         // 0x00795480
extern GameObject* RamObject;                        // 0x00807fc8
extern int32_t ClearBridgeTiles;                     // 0x00807fc0
extern int32_t JumpOnBlocked;                        // 0x00807fd0
extern int32_t FindingEscapePath;                    // 0x00807fd4
extern int32_t DebugMovePathType;                    // 0x00807fec
extern int32_t GoalIsDoor;                           // 0x00808004
extern int32_t MaxHPrime;                            // 0x00794df8
extern const int32_t cellShift[NUM_CELL_OFFSETS][2]; // 0x00794848
extern const int8_t reverseShift[NUM_CELL_OFFSETS];  // 0x00794b88
extern const int32_t IsDiagonalStep[NUM_CELL_OFFSETS];  // 0x00794bf0
extern const int32_t StepAdjDir[9];                  // 0x00794d90
extern const int32_t adjClippedCell[8][2];           // 0x00790c10
extern const int32_t adjTile[4][2];                  // 0x00794db4
extern float cellShiftDistance[NUM_CELL_OFFSETS];    // 0x00803418
extern char doorCellState[0x400];                    // 0x0080bf00

void worldCoordToMapCoord(vector_3d pos, int32_t& tileRow, int32_t& tileCol, int32_t& cellRow, int32_t& cellCol);
void worldCoordToMapTile(vector_3d pos, int32_t& tileRow, int32_t& tileCol);
void worldCoordToMapCell(vector_3d pos, int32_t& row, int32_t& col);
vector_3d relativePositionToPoint(vector_3d point, float angle, float distance, uint32_t flags);
void mapTileCellToWorldPos(int32_t tileRow, int32_t tileCol, int32_t cellRow, int32_t cellCol, vector_3d& pos);
void mapCellToWorldPos(int32_t cellRow, int32_t cellCol, vector_3d& pos);
void DebugOpenList(char* message);
int32_t calcTileTypeFromIndex(int32_t index);
int32_t calcOverlayTypeFromIndex(int32_t index);
void freeObjectList(_ObjectPosition* list);
void DebugMoveChunk(GameObject* mover, MoveChunk* chunk1, MoveChunk* chunk2);
int32_t isLRBlocked(MapTile* tile);
float cellX(int32_t col);
float cellY(int32_t row);
int32_t cellFacing(GameObject* object);
