#pragma once
#include <cstddef>
#include <cstdint>

#include "Lib/cvmath.h"

class BitFlag;
class ByteFlag;
class Camera;
class MapBlockManager;
class TacticalMap;
class TerrainTileManager;
class TerrainTiles;
class UserHeap;
class VertexManager;
struct TerrainBlock;
struct Vertex;
struct PANE;
struct WINDOW;

class TerrainWindow {
 public:
  Camera* camera = nullptr;      // +0x04
  int32_t cameraActive = 0;      // +0x08
  vector_3d position{};          // +0x0c
  Vertex* vertices = nullptr;    // +0x18
  TerrainBlock* tiles = nullptr; // +0x1c
  int32_t numVertices = 0;       // +0x20
  int32_t numTiles = 0;          // +0x24
  int32_t windowNumber = -1;     // +0x28
  vector_2d topLeft{};           // +0x2c

  // MCX.EXE 2.99.7.2601 @ 0x0073bd30 ??_ETerrainWindow@@UAEPAXI@Z (TerrainWindow::`vector_deleting_destructor')
  virtual ~TerrainWindow() { destroy(); }
  virtual void render(int32_t hazeLevel, uint8_t pass);

  static void* operator new(size_t size) noexcept;
  static void operator delete(void* p);

  int32_t init(Camera* camera, int32_t number);
  void destroy();
  int32_t cameraIsActive();
  float getTerrainElevation(vector_3d& pos);
  int32_t getVertexScreenPos(int32_t block, int32_t vertex, vector_2d& screen);
  void markSeen(vector_3d& pos, vector_3d& facing, float arc, float range, uint8_t who);
  int32_t cameraShowsPosition(vector_3d& pos);
  int32_t update(int32_t force);
  void renderHaze(int32_t hazeLevel, uint8_t pass);
  void drawLines();
  void drawTopView();
  void drawVertices();
};

class Terrain {
 public:
  int32_t field04 = 0;             // +0x04
  int32_t field08 = 0;             // +0x08
  int32_t field0c = 0;             // +0x0c
  int32_t field10 = 0;             // +0x10
  TerrainWindow* windows = nullptr;  // +0x14
  int32_t numberOfWindows = 0;     // +0x18
  uint32_t terrainHeapSize = 0;    // +0x1c
  int32_t field20 = 0;             // +0x20
  float viewSin = 0;               // +0x24
  float viewCos = 0;               // +0x28
  int32_t field2c = 0;             // +0x2c

  void init();
  int32_t init(const char* name);
  void destroy();
  TerrainWindow* getTerrainWindow(int32_t window);
  TerrainWindow* newWindow(Camera* camera);
  void killWindow(Camera* camera);
  int32_t update();
  void projectTerrain(vector_3d& pos, vector_2d& screen100, vector_2d& screen50);
  void render(int32_t hazeLevel, uint8_t pass, Camera* camera);
  void renderHaze(int32_t hazeLevel, uint8_t pass);
  void drawTopView();
  void drawVertices();
  void drawLines();
  void setOverlayTile(int32_t block, int32_t vertex, int32_t tile);
  int32_t getOverlayTile(int32_t block, int32_t vertex);
  void setTile(int32_t block, int32_t vertex, int32_t tile);
  int32_t getTile(int32_t block, int32_t vertex);
  float getTerrainElevation(vector_3d& pos);
  float getTerrainAngle(vector_3d& pos, vector_3d* normal);
  vector_3d getTerrainNormal(vector_3d& pos);
  void updateAllObjects();
  void markSeen(vector_3d& pos, vector_3d& facing, float arc, float range, uint8_t who);
  void markRadiusSeen(vector_3d& pos, vector_3d& facing, float arc, float range, uint8_t who);
  void flipBuffers();
  void copyBuffers(int32_t x, int32_t y);

  static int32_t verticesBlockSide;          // 0x00809f0c
  static int32_t blocksMapSide;              // 0x00809f10
  static int32_t blocksToCache;              // 0x00809f14
  static int32_t totalBlocks;                // 0x00809f18
  static int32_t totalVertices;              // 0x00809f1c
  static int32_t visibleVerticesPerSide;     // 0x00809f20
  static int32_t visibleBlocksPerSide;       // 0x00809f24
  static float metersPerElevLevel;           // 0x00809f28
  static float metersPerVertex;              // 0x00809f2c
  static float OneOvermetersPerVertex;       // 0x00809f30
  static float OneOververticesBlockSide;     // 0x00809f34
  static int32_t verticesMapSide;            // 0x00809f38
  static float metersPerVertexDivMAPCELL_DIM;  // 0x00809f3c
  static float metersMapSide;                // 0x00809f40
  static float metersBlockSide;              // 0x00809f44
  static UserHeap* terrainHeap;              // 0x00809f48
  static PANE* terrainPane;                  // 0x00809f4c
  static WINDOW* terrainWindow;              // 0x00809f50
  static char* terrainName;                  // 0x00809f54
  static int32_t* screenPosX;                // 0x00809f58
  static int32_t* screenPosY;                // 0x00809f5c
  static int32_t* blockOffsets;              // 0x00809f60
  static int32_t currentPass;                // 0x00809f08
  static int32_t forceRedraw;                // 0x007a33f8
  static MapBlockManager* mapBlockManager;   // 0x00809ee0
  static void* terrainObjectManager;         // 0x00809ee4
  static TerrainTiles* terrainTiles;         // 0x00809ee8
  static VertexManager* vertexManager;       // 0x00809eec
  static TerrainTileManager* terrainTileManager;  // 0x00809ef0
  static TacticalMap* terrainTacticalMap;    // 0x00809ef4
  static ByteFlag* terrainVisibleBits;       // 0x00809ef8
  static BitFlag* ISSeenBits;                // 0x00809efc
  static ByteFlag* ClanVisibleBits;          // 0x00809f00
  static BitFlag* ClanSeenBits;              // 0x00809f04
  static vector_3d mapTopLeft3d100;          // 0x008099a8
  static vector_3d mapTopLeft3d50;           // 0x008099c0
  static vector_2d mapTopLeft2d100;          // 0x00809488
  static vector_2d mapTopLeft2d50;           // 0x008099b8
};

extern class GlobalMap* GlobalMoveMap;  // 0x00807fdc

extern Terrain* land;                  // 0x00809f64
extern int32_t drawTerrainTiles;       // 0x007a33f0
extern int32_t drawTerrainOverlays;    // 0x007a33f4
extern int32_t useOldProject;          // 0x0080941c
extern int32_t useNonIntegerAdditive;  // 0x00809420
extern int32_t projectAll;             // 0x00809f74
extern uint8_t forceAlways;            // 0x00809f6c
extern int32_t numTerrainFaces;        // 0x0080a40c
extern vector_2d prevPosition;         // 0x00809490
extern uint32_t blockMemSize;          // 0x00809f70
extern int32_t usedBlockList[0x144];   // 0x00809498
extern int32_t moverBlockList[0x144];  // 0x008099cc
extern int32_t visualRangeTable[256];  // 0x008087c0

// The object blocks' init, destroy and update on Terrain::terrainObjectManager (0x00809ee4), the hooks' defaults.
int32_t terrainObjectBlocksInit(const char* name);
void terrainObjectBlocksDestroy();
void terrainObjectBlocksUpdateAll();

struct TerrainHooks {
  int32_t (*objectBlocksInit)(const char* name) = terrainObjectBlocksInit;  // stands for ObjectBlockManager::init 0x0068d180
  void (*objectBlocksDestroy)() = terrainObjectBlocksDestroy;  // stands for ObjectBlockManager::destroy 0x0068d120
  void (*objectBlocksUpdateAll)() = terrainObjectBlocksUpdateAll;  // stands for ObjectBlockManager::updateAllObjects 0x0068dc90
  int32_t (*tacticalMapInit)(TacticalMap* map) = nullptr;  // FIX (A): docs/fixes.md (TerrainHooks::tacticalMapInit): the callers' tests only
  void (*sizes)(int32_t* visibleVerticesPerSide, uint32_t* tileHeapSize) = nullptr;  // UPGRADE (widescreen): docs/widescreen-missions.md (Terrain::init 0x0073b360)
  bool anySizeWindow = false;  // UPGRADE (widescreen): docs/widescreen-missions.md (makeLists 0x00748200)
};
extern TerrainHooks terrainHooks;

void RevealAll();
void addBlockToList(int32_t block);
void addMoverToList(int32_t block);
void clearList();
void clearMoverList();
