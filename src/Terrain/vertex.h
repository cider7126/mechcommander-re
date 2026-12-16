#pragma once
#include <cstddef>
#include <cstdint>

#include "Lib/Heap.h"
#include "Lib/cvmath.h"

class PacketFile;
struct MapTile;
struct TerrainTile;

struct PrecompVertex {
  uint8_t elevation;
  uint8_t field1;        // +1
  uint16_t field2;       // +2
  int16_t tile;
  int16_t overlayTile;
};

struct Vertex {
  uint32_t pVertex;    // +0x00
  int32_t px;          // +0x04
  int32_t py;          // +0x08
  int16_t blockNum;    // +0x0c
  int16_t vertexNum;   // +0x0e
  uint32_t posTile;    // +0x10
  uint8_t clipped;     // +0x14
  uint8_t redraw;      // +0x15
  uint8_t moved;       // +0x16
  uint8_t field17;     // +0x17

  PrecompVertex* precomp();
};
static_assert(sizeof(Vertex) == 0x18, "the original's size");

struct TerrainBlock {
  uint32_t vertices[4];  // +0x00
  uint32_t tile;         // +0x10
  uint32_t overlay;      // +0x14
  uint8_t field18[3];    // +0x18
  uint8_t visibleCount;  // +0x1b

  Vertex* vertex(int32_t i);
  int32_t init(Vertex* topLeft, Vertex* topRight, Vertex* bottomRight, Vertex* bottomLeft);
  void draw(int32_t hazeLevel, uint8_t pass);
  void drawOverlay(int32_t hazeLevel, uint8_t pass);
  void drawLine(int32_t color, int32_t pass);
  void drawHaze(int32_t hazeLevel, uint8_t pass);
};

// UPGRADE (sharp ground): docs/sharp-terrain.md
uint32_t terrainCornersSeen(TerrainBlock& b);
uint8_t* terrainHazeTable(int32_t hazeLevel, uint32_t visible);
static_assert(sizeof(TerrainBlock) == 0x1c, "the original's size");

class MapBlockManager : public HeapManager {
 public:
  uint32_t* blocks = nullptr;
  int32_t* blockList = nullptr;      // +0x20
  int32_t* field24 = nullptr;        // +0x24
  int32_t blockCol = 0;              // +0x28
  int32_t blockRow = 0;              // +0x2c
  PacketFile* elvFile = nullptr;     // +0x30
  float* field34 = nullptr;          // +0x34
  int32_t* field38 = nullptr;        // +0x38

  static void* operator new(size_t size) noexcept;
  static void operator delete(void* p);
  MapBlockManager() { HeapManager::init(); }
  ~MapBlockManager() override { destroy(); }

  void destroy();
  int32_t init(const char* name, int32_t numBlocks, int32_t blockBytes);
  PrecompVertex* blockPtr(int32_t block);
  float getTopLeftElevation();
  void setOverlayTile(int32_t block, int32_t vertex, int32_t tile);
  int32_t getOverlayTile(int32_t block, int32_t vertex);
  void setTile(int32_t block, int32_t vertex, int32_t tile);
  int32_t getTile(int32_t block, int32_t vertex);
  int32_t update(vector_3d& pos, int32_t window);
  void makeLists(Vertex* vertices, int32_t& numVertices, TerrainBlock* tiles, int32_t& numTiles, int32_t window);
  void markSeen(vector_2d* topLeft, Vertex* vertices, vector_3d& pos, vector_3d& facing, float arc, float range,
                uint8_t who);
  float terrainAngle(vector_3d& pos, vector_3d* normal);
  vector_3d terrainNormal(vector_3d& pos);
  float terrainElevation(vector_3d& pos);
  void generateRandomBlock(PrecompVertex* block);
};

class VertexManager : public HeapManager {
 public:
  int32_t field1c = 0;               // +0x1c
  uint32_t* windowVertices = nullptr;  // +0x20

  static void* operator new(size_t size) noexcept;
  static void operator delete(void* p);
  VertexManager() { HeapManager::init(); }
};

class TerrainTileManager : public HeapManager {
 public:
  int32_t field1c = 0;               // +0x1c
  uint32_t* windowTiles = nullptr;   // +0x20

  static void* operator new(size_t size) noexcept;
  static void operator delete(void* p);
  TerrainTileManager() { HeapManager::init(); }
};

float newTerrainElevation(vector_3d& pos);

struct TerrainCorner {
  float left;
  float top;
  double colScale;
  float rowScale;
  int32_t row;
  int32_t col;
};
TerrainCorner terrainCorner(const vector_3d& pos);

struct TerrainTriangle {
  float v1[3];
  float v2[3];
  double nx, ny, nz;
  float e00;
};
// FIX (A): docs/fixes.md (ScenarioMap::cellAt).
TerrainTriangle terrainTriangle(const TerrainCorner& corner, const vector_3d& pos);

struct TerrainPlane {
  float nx, ny, nz;
  float dx, dy;
  double e00;
  float height() const;
};
TerrainPlane terrainPlane(const TerrainCorner& corner, const vector_3d& pos, bool scenarioMap);
float cellHeight(uint32_t word0);
