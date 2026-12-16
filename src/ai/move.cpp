#include "ai/move.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/Packet.h"
#include "Lib/Pqueue.h"
#include "Lib/Routines.h"
#include "Lib/aError.h"
#include "Object/gameobj.h"
#include "Object/mech.h"
#include "Object/objblck.h"
#include "Object/object.h"
#include "Object/objque.h"
#include "Object/objtype.h"
#include "Object/warrior.h"
#include "Terrain/terrain.h"
#include "Terrain/vertex.h"
#include "abl/ablgen.h"
#include "crt/fixed.h"
#include "crt/ftol.h"
#include "crt/x87trig.h"

extern const char* ExceptionGameMsg;  // 0x0080bb04

static_assert(sizeof(MapTile) == 8 && sizeof(PreservedTile) == 8, "the map's cells are the original's");
static_assert(sizeof(MoveChunk) == 0x58 && offsetof(MoveChunk, data) == 0x54, "MoveChunk is laid out as the original");
static_assert(sizeof(PathStep) == 0x1c && offsetof(PathStep, direction) == 0x18, "a path step is the original's");
static_assert(sizeof(MovePath) == 0x1610 && offsetof(MovePath, stepList) == 0x28 &&
                  offsetof(MovePath, globalStep) == 0x160c,
              "MovePath is laid out as the original");

MoveHooks moveHooks;
ScenarioMap* GameMap = nullptr;
GlobalMap* GlobalMoveMap = nullptr;
ObjectMap* GameObjectMap = nullptr;
MovePathManager* PathManager = nullptr;
PriorityQueue* openList = nullptr;
GameObject* MovingObject = nullptr;
int32_t MoveChunkUnpackErr = 0;
int32_t NumPathsInQueue = 0;
int32_t PreserveMapTiles = 0;
int32_t MaxMovePathSteps = 0;
float tileRowToWorldCoord[MAX_MAP_TILES];
float tileColToWorldCoord[MAX_MAP_TILES];
float cellRowToWorldCoord[MAX_MAP_CELLS];
float cellColToWorldCoord[MAX_MAP_CELLS];
float cellToWorldCoord[3];
int32_t tileMulMAPCELL_DIM[MAX_MAP_TILES];
float MetersPerCell = 0;
float MapCellDiagonal = 0;
float HalfMapCell = 0;
float VerticesMapSideDivTwo = 0;
float MetersMapSideDivTwo = 0;
float metersPerWorldUnit = 0.2994f;
float worldUnitsPerMeter = 3.34f;
int32_t OverlayWeightIndex[75];
int32_t OverlayWeightTable[5 * 0x2a3];
const int8_t rowShift[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
const int8_t colShift[8] = {0, 1, 1, 1, 0, -1, -1, -1};
const int8_t mineLayout[4][9] = {{}, {}, {1, 0, 1, 0, 1, 0, 1, 0, 1}, {}};
const int8_t OverlayIsBridge[76] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
    1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
const int8_t OverlayIsClosedGate[76] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 1, 0, 1, 0};
const int8_t OverlayIsDirtRoad[76] = {
    0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
const int32_t adjCellTable[9][8][4] = {
    {{-1, 0, 2, 0}, {-1, 0, 2, 1}, {0, 0, 0, 1}, {0, 0, 1, 1}, {0, 0, 1, 0}, {0, -1, 1, 2}, {0, -1, 0, 2},
     {-1, -1, 2, 2}},
    {{-1, 0, 2, 1}, {-1, 0, 2, 2}, {0, 0, 0, 2}, {0, 0, 1, 2}, {0, 0, 1, 1}, {0, 0, 1, 0}, {0, 0, 0, 0}, {-1, 0, 2, 0}},
    {{-1, 0, 2, 2}, {-1, 1, 2, 0}, {0, 1, 0, 0}, {0, 1, 1, 0}, {0, 0, 1, 2}, {0, 0, 1, 1}, {0, 0, 0, 1}, {-1, 0, 2, 1}},
    {{0, 0, 0, 0}, {0, 0, 0, 1}, {0, 0, 1, 1}, {0, 0, 2, 1}, {0, 0, 2, 0}, {0, -1, 2, 2}, {0, -1, 1, 2}, {0, -1, 0, 2}},
    {{0, 0, 0, 1}, {0, 0, 0, 2}, {0, 0, 1, 2}, {0, 0, 2, 2}, {0, 0, 2, 1}, {0, 0, 2, 0}, {0, 0, 1, 0}, {0, 0, 0, 0}},
    {{0, 0, 0, 2}, {0, 1, 0, 0}, {0, 1, 1, 0}, {0, 1, 2, 0}, {0, 0, 2, 2}, {0, 0, 2, 1}, {0, 0, 1, 1}, {0, 0, 0, 1}},
    {{0, 0, 1, 0}, {0, 0, 1, 1}, {0, 0, 2, 1}, {1, 0, 0, 1}, {1, 0, 0, 0}, {1, -1, 0, 2}, {0, -1, 2, 2}, {0, -1, 1, 2}},
    {{0, 0, 1, 1}, {0, 0, 1, 2}, {0, 0, 2, 2}, {1, 0, 0, 2}, {1, 0, 0, 1}, {1, 0, 0, 0}, {0, 0, 2, 0}, {0, 0, 1, 0}},
    {{0, 0, 1, 2}, {0, 1, 1, 0}, {0, 1, 2, 0}, {1, 1, 0, 0}, {1, 0, 0, 2}, {1, 0, 0, 1}, {0, 0, 2, 1}, {0, 0, 1, 1}}};
const int32_t GateOverlayTable[3][8] = {
    {71, 72, 73, 74, 67, 68, 69, 70}, {-1, -1, -1, -1, -1, -1, -1, -1}, {67, 68, 69, 70, 71, 72, 73, 74}};

namespace {
// FIX (A): docs/fixes.md (worldToMapPos).
int32_t upTo(int32_t n, int32_t size) { return n < size ? n : size; }

// FIX (A): docs/fixes.md (worldToMapPos).
float entry(const float* table, int32_t size, int32_t i) { return i >= 0 && i < size ? table[i] : 0.0f; }

void fillTables(int32_t rows, int32_t cols) {
  for (int32_t i = 0; i < MAX_MAP_TILES; i++) tileMulMAPCELL_DIM[i] = i * 3;
  const float half = Terrain::metersMapSide * 0.5f;
  for (int32_t i = 0; i < upTo(rows, MAX_MAP_TILES); i++)
    tileRowToWorldCoord[i] = float(double(half) - double(float(i)) * double(Terrain::metersPerVertex));
  for (int32_t i = 0; i < upTo(cols, MAX_MAP_TILES); i++)
    tileColToWorldCoord[i] = float(double(float(i)) * double(Terrain::metersPerVertex) - double(half));
  const double cell = double(Terrain::metersPerVertex) * double(0.33333334f);
  for (int32_t i = 0; i < 3; i++) cellToWorldCoord[i] = float(double(i) * cell);
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006b9660 ??2ScenarioMap@@SAPAXI@Z (ScenarioMap::operator_new)
void* ScenarioMap::operator new(size_t size) noexcept { return heapObjectNew(systemHeap, size, 0x978); }

// MCX.EXE 2.99.7.2601 @ 0x006b9680 ??3ScenarioMap@@SAXPAX@Z (ScenarioMap::operator_delete)
void ScenarioMap::operator delete(void* p) { heapObjectDelete(systemHeap, p); }

// MCX.EXE 2.99.7.2601 @ 0x006b96a0 ?init@ScenarioMap@@QAEXJJ@Z (ScenarioMap::init)
void ScenarioMap::init(int32_t numColumns, int32_t numRows) {
  MetersPerCell = Terrain::metersPerVertexDivMAPCELL_DIM;
  fillTables(numRows, numColumns);
  const double cell = double(Terrain::metersPerVertex) * double(0.33333334f);  // 0x6b97b7: not rounded
  width = numColumns;
  height = numRows;
  VerticesMapSideDivTwo = float(double(float(Terrain::verticesBlockSide * Terrain::blocksMapSide)) * 0.5);
  MetersMapSideDivTwo = Terrain::metersMapSide * 0.5f;
  MapCellDiagonal = float(cell * double(metersPerWorldUnit) * 1.4142);
  HalfMapCell = float(cell * 0.5);
  const uint32_t cells = uint32_t(numColumns * numRows);
  map = static_cast<MapTile*>(systemHeap->malloc(cells * 8));
  if (!map) Fatal(0, "Not enough Memory for ScenarioMap", nullptr);
  memclear(map, int(cells * 8));
  pathMap = static_cast<uint8_t*>(systemHeap->malloc(cells));
  if (!pathMap) Fatal(0, " No RAM for pathMap ", nullptr);
  memclear(pathMap, int(cells));
}

// MCX.EXE 2.99.7.2601 @ 0x006b9840 ?init@ScenarioMap@@QAEJPAVFile@@@Z (ScenarioMap::init)
int32_t ScenarioMap::init(File* mapFile) {
  MetersPerCell = Terrain::metersPerVertexDivMAPCELL_DIM;
  MapCellDiagonal = float(double(Terrain::metersPerVertex) * double(0.33333334f) * double(metersPerWorldUnit) * 1.4142);
  HalfMapCell = float(double(Terrain::metersPerVertex) * double(0.33333334f) * 0.5);
  VerticesMapSideDivTwo = float((Terrain::verticesBlockSide * Terrain::blocksMapSide) / 2);
  MetersMapSideDivTwo = Terrain::metersMapSide * 0.5f;
  const int32_t rows = mapFile->readLong();
  height = rows;
  const int32_t cols = mapFile->readLong();
  width = cols;
  fillTables(rows, cols);
  const float half = Terrain::metersMapSide * 0.5f;
  for (int32_t i = 0; i < upTo(rows * 3, MAX_MAP_CELLS); i++)
    cellRowToWorldCoord[i] = float(double(half) - double(float(i)) * double(MetersPerCell));
  for (int32_t i = 0; i < upTo(cols * 3, MAX_MAP_CELLS); i++)
    cellColToWorldCoord[i] = float(double(float(i)) * double(MetersPerCell) - double(half));
  baseElevation = mapFile->readLong();
  const uint32_t cells = uint32_t(cols * rows);
  map = static_cast<MapTile*>(systemHeap->malloc(cells * 8));
  if (!map) Fatal(0, "Not enough Memory for ScenarioMap", nullptr);
  mapFile->read(reinterpret_cast<uint8_t*>(map), int32_t(cells * 8));
  pathMap = static_cast<uint8_t*>(systemHeap->malloc(cells));
  if (!pathMap) Fatal(0, " No RAM for pathMap ", nullptr);
  memclear(pathMap, int(cells));
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ba060 ?init@ScenarioMap@@QAEJPAVScenario@@@Z (ScenarioMap::init)
int32_t ScenarioMap::init(void* /*scenario*/) { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x006b9a80 ?write@ScenarioMap@@QAEJPAVFile@@@Z (ScenarioMap::write)
int32_t ScenarioMap::write(File* mapFile) {
  mapFile->writeLong(height);
  const int32_t cols = width;
  mapFile->writeLong(cols);
  mapFile->writeLong(baseElevation);
  mapFile->write(reinterpret_cast<const uint8_t*>(map), cols * height * 8);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006bb3f0 ?destroy@ScenarioMap@@QAEXXZ (ScenarioMap::destroy)
void ScenarioMap::destroy() {
  if (map) {
    systemHeap->free(map);
    map = nullptr;
  }
  if (pathMap) {
    systemHeap->free(pathMap);
    pathMap = nullptr;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006bb290 ?print@ScenarioMap@@QAEXPADJJJJ@Z (ScenarioMap::print)
// FIX (A): docs/fixes.md (ScenarioMap::print).
void ScenarioMap::print(char* fileName, int32_t row, int32_t col, int32_t rows, int32_t cols) {
  File* f = new File;
  f->create(fileName);
  for (int32_t r = row; r < row + rows; r++) {
    char line[500];
    line[0] = '\0';
    for (int32_t c = col; c < col + cols; c++)
      std::strncat(line, (map[width * r + c].word0 & 0x55554000) != 0 ? "." : "X", sizeof line - 1 - std::strlen(line));
    std::strncat(line, "\n", sizeof line - 1 - std::strlen(line));
    f->writeString(line);
  }
  f->writeString("\n");
  f->close();
  delete f;
}

// MCX.EXE 2.99.7.2601 @ 0x006c3920 ?inBounds@ScenarioMap@@QAEHJJ@Z (ScenarioMap::inBounds)
int32_t ScenarioMap::inBounds(int32_t row, int32_t col) {
  return row > -1 && row < height && col > -1 && col < width;
}

MapTile ScenarioMap::cellAt(int32_t row, int32_t col) const {
  const int64_t i = int64_t(width) * row + col;
  if (map == nullptr || i < 0 || i >= int64_t(width) * height) return MapTile{0, 0};
  return map[i];
}

// MCX.EXE 2.99.7.2601 @ 0x006c3950 ?getTile@ScenarioMap@@QAE?AU_MapTile@@JJ@Z (ScenarioMap::getTile)
MapTile ScenarioMap::getTile(int32_t row, int32_t col) {
  Assert(row >= 0 && row < height && col >= 0 && col < width, 0, " Map Tile out of bounds ", nullptr);
  return cellAt(row, col);
}

// MCX.EXE 2.99.7.2601 @ 0x0064fd80 ?worldToMapPos@ScenarioMap@@QAEXVvector_3d@@AAJ111@Z (ScenarioMap::worldToMapPos)
void ScenarioMap::worldToMapPos(vector_3d pos, int32_t& tileRow, int32_t& tileCol, int32_t& cellRow,
                                int32_t& cellCol) {
  const int32_t c = int16_t(crt_ftol(std::floor(double(Terrain::OneOvermetersPerVertex) * double(pos.x) +
                                                double(VerticesMapSideDivTwo))));
  tileCol = c;
  const int32_t r = int16_t(crt_ftol(std::floor((double(MetersMapSideDivTwo) - double(pos.y)) *
                                                double(Terrain::OneOvermetersPerVertex))));
  tileRow = r;
  cellCol = crt_ftol((double(pos.x) - double(entry(tileColToWorldCoord, MAX_MAP_TILES, c))) / double(MetersPerCell));
  cellRow = crt_ftol((double(entry(tileRowToWorldCoord, MAX_MAP_TILES, r)) - double(pos.y)) / double(MetersPerCell));
}

// MCX.EXE 2.99.7.2601 @ 0x006515e0 ?worldToMapTilePos@ScenarioMap@@QAEXVvector_3d@@AAJ1@Z (ScenarioMap::worldToMapTilePos)
void ScenarioMap::worldToMapTilePos(vector_3d pos, int32_t& tileRow, int32_t& tileCol) {
  tileCol = int16_t(crt_ftol(std::floor(double(Terrain::OneOvermetersPerVertex) * double(pos.x) +
                                        double(VerticesMapSideDivTwo))));
  tileRow = int16_t(crt_ftol(std::floor((double(MetersMapSideDivTwo) - double(pos.y)) *
                                        double(Terrain::OneOvermetersPerVertex))));
}

// MCX.EXE 2.99.7.2601 @ 0x006b9ad0 ?cellPassable@ScenarioMap@@QAEHVvector_3d@@@Z (ScenarioMap::cellPassable)
// FIX (A): docs/fixes.md (ScenarioMap::cellPassable).
int32_t ScenarioMap::cellPassable(vector_3d pos) {
  int32_t tileRow, tileCol, cellRow, cellCol;
  worldToMapPos(pos, tileRow, tileCol, cellRow, cellCol);
  const uint32_t shift = (uint32_t(cellRow) * 3u + uint32_t(cellCol)) * 2u;
  return int32_t((cellAt(tileRow, tileCol).word0 & (0x4000u << (shift & 31))) >> ((shift + 14) & 31));
}

// MCX.EXE 2.99.7.2601 @ 0x006b8f70 ?worldCoordToMapCell@@YAXVvector_3d@@AAJ1@Z (worldCoordToMapCell)
void worldCoordToMapCell(vector_3d pos, int32_t& row, int32_t& col) {
  col = crt_ftol((double(MetersMapSideDivTwo) + double(pos.x)) / double(Terrain::metersPerVertexDivMAPCELL_DIM));
  row = crt_ftol((double(MetersMapSideDivTwo) - double(pos.y)) / double(Terrain::metersPerVertexDivMAPCELL_DIM));
}

// MCX.EXE 2.99.7.2601 @ 0x006ba540 ?getTerrainElevation@ScenarioMap@@QAEMVvector_3d@@@Z (ScenarioMap::getTerrainElevation)
float ScenarioMap::getTerrainElevation(vector_3d pos) {
  TerrainCorner corner = terrainCorner(pos);
  const int32_t last = Terrain::blocksMapSide * Terrain::verticesBlockSide - 2;
  if (corner.row < 0) corner.row = 0;
  if (corner.row > last) corner.row = last;
  if (corner.col < 0) corner.col = 0;
  if (corner.col > last) corner.col = last;
  Assert(corner.row >= 0 && corner.row < GameMap->height && corner.col >= 0 && corner.col < GameMap->width, 0,
         " move:terrelev MapTile Out of Bounds ", nullptr);
  Assert(corner.row + 1 >= 0 && corner.row + 1 < GameMap->height && corner.col + 1 >= 0 &&
             corner.col + 1 < GameMap->width,
         0, " move:terrelev2 MapTile Out of Bounds ", nullptr);
  const int32_t rows[4] = {corner.row, corner.row, corner.row + 1, corner.row + 1};
  const int32_t cols[4] = {corner.col, corner.col + 1, corner.col + 1, corner.col};
  for (int32_t i = 0; i < 4; i++)
    Assert(rows[i] >= 0 && rows[i] < GameMap->height && cols[i] >= 0 && cols[i] < GameMap->width, 0,
           " Map Tile out of bounds ", nullptr);
  const TerrainPlane t = terrainPlane(corner, pos, true);
  if (!(t.nz < 0.0f || t.nz > 0.0f)) {  // 0x6baa09: C3
    Fatal(0, " Vertical Terrain ", nullptr);
    return 0.0f;
  }
  return t.height();
}

namespace {
// FIX (A): docs/fixes.md (tileMul).
int32_t tileMul(int32_t i) { return i >= 0 && i < MAX_MAP_TILES ? tileMulMAPCELL_DIM[i] : i * 3; }

uint32_t cellBits(uint32_t word, int32_t cellRow, int32_t cellCol, uint32_t low, uint32_t first) {
  const uint32_t shift = (uint32_t(cellRow) * 3u + uint32_t(cellCol)) * 2u;
  return (word & (low << (shift & 31))) >> ((shift + first) & 31);
}
uint32_t passableBit(uint32_t word0, int32_t cellRow, int32_t cellCol) {
  return cellBits(word0, cellRow, cellCol, 0x4000, 14);
}

// FIX (A): docs/fixes.md (cellAt).
MapTile* cellPtr(ScenarioMap* m, int32_t row, int32_t col) {
  const int64_t i = int64_t(m->width) * row + col;
  if (m->map == nullptr || i < 0 || i >= int64_t(m->width) * m->height) return nullptr;
  return &m->map[i];
}
MapTile cellOf(ScenarioMap* m, int32_t row, int32_t col) { return m->cellAt(row, col); }

// vector_3d::magnitude 0x00664a30
double magnitude(float x, float y, float z) {
  return std::sqrt(double(x) * x + double(y) * y + double(z) * z);
}

uint32_t blockAddress(const void* p) { return p ? heapObjectAddress(systemHeap, p) : 0; }

void storeWords(const void* p, const uint32_t* words, int32_t count) {
  if (p == nullptr || systemHeap == nullptr) return;
  std::memcpy(systemHeap->at(heapObjectAddress(systemHeap, p)), words, size_t(count) * 4);
}

void storeRecord(const _ObjectPosition* r) {
  if (r == nullptr) return;
  const uint32_t w[9] = {blockAddress(r->object), uint32_t(r->row), uint32_t(r->col), uint32_t(r->cellRow),
                         uint32_t(r->cellCol), uint32_t(r->mapCellRow), uint32_t(r->mapCellCol),
                         blockAddress(r->prev), blockAddress(r->next)};
  storeWords(r, w, 9);
}

void storeRows(const ObjectMap* m) {
  if (m->rows == nullptr) return;
  for (int32_t i = 0; i < m->height; i++) {
    const uint32_t w = blockAddress(m->rows[i]);
    std::memcpy(systemHeap->at(heapObjectAddress(systemHeap, m->rows) + uint32_t(i) * 4), &w, 4);
  }
}

void storeObjectMap(const ObjectMap* m) {
  const uint32_t w[4] = {m->mapBlock, uint32_t(m->height), uint32_t(m->width), blockAddress(m->rows)};
  storeWords(m, w, 4);
}

void storeManager(const MovePathManager* m) {
  if (m == nullptr || systemHeap == nullptr) return;
  std::vector<uint32_t> w(0x2a3c / 4);
  for (int32_t i = 0; i < MAX_PATH_REQUESTS; i++) {
    const _PathQueueRec& r = m->pool[i];
    uint32_t* o = &w[size_t(i) * 9];
    std::memcpy(&o[0], &r.priority, 4);
    o[1] = r.pilotBlock;
    o[2] = uint32_t(r.selectionIndex), o[3] = r.moveParams, o[4] = uint32_t(r.field10), o[5] = uint32_t(r.field14);
    o[6] = uint32_t(r.initPos), o[7] = blockAddress(r.prev), o[8] = blockAddress(r.next);
  }
  const uint32_t base = heapObjectAddress(systemHeap, m);
  const auto at = [&](const _PathQueueRec* r) {
    return r ? base + uint32_t(reinterpret_cast<const uint8_t*>(r) - reinterpret_cast<const uint8_t*>(m->pool)) /
                          sizeof(_PathQueueRec) * 0x24
             : 0u;
  };
  for (int32_t i = 0; i < MAX_PATH_REQUESTS; i++) {
    w[size_t(i) * 9 + 7] = at(m->pool[i].prev);
    w[size_t(i) * 9 + 8] = at(m->pool[i].next);
  }
  w[0x2a30 / 4] = at(m->queueFront), w[0x2a34 / 4] = at(m->queueEnd), w[0x2a38 / 4] = at(m->freeList);
  std::memcpy(systemHeap->at(base), w.data(), 0x2a3c);
}

// FIX (A): docs/fixes.md (stepOf).
PathStep stepOf(const MovePath* path, int32_t i) {
  PathStep s{};
  const int64_t at = 0x28 + int64_t(i) * 0x1c;
  if (at >= 0 && at + 0x1c <= int64_t(sizeof(MovePath)))
    std::memcpy(&s, reinterpret_cast<const uint8_t*>(path) + at, sizeof s);
  return s;
}

}  // namespace

MapTile* ScenarioMap::tileAt(int32_t row, int32_t col) { return cellPtr(this, row, col); }

PathStep MovePath::step(int32_t i) const { return stepOf(this, i); }

void ScenarioMap::setCellPathLocked(int32_t row, int32_t col, int32_t cellRow, int32_t cellCol, uint32_t value) {
  if (MapTile* t = cellPtr(this, row, col)) t->setCellPathLocked(cellRow, cellCol, value);
}

namespace {

int32_t runEnd(const MovePath* path, int32_t& start, int32_t range) {
  if (start == -1) start = path->curStep;
  int32_t end = start + range;
  if (path->numStepsWhenNotPaused <= start + range) end = path->numStepsWhenNotPaused;
  return end;
}

const int32_t deltaDir[3][3] = {{7, 0, 1}, {6, -1, 2}, {5, 4, 3}};  // 0x00795880
int32_t cellDirToCell(int32_t tileRow1, int32_t tileCol1, int32_t cellRow1, int32_t cellCol1, int32_t tileRow2,
                      int32_t tileCol2, int32_t cellRow2, int32_t cellCol2) {
  const int32_t r = tileMul(tileRow2) + cellRow2 - tileMul(tileRow1) - cellRow1 + 1;
  const int32_t c = tileMul(tileCol2) + cellCol2 - tileMul(tileCol1) - cellCol1 + 1;
  if (r < 0 || r > 2 || c < 0 || c > 2 || deltaDir[r][c] == -1) return -2;
  return deltaDir[r][c];
}

void writeDebugFile(const char* name, const char* text) {
  if (moveHooks.writeDebugFile) moveHooks.writeDebugFile(name, text);
}

// FIX (A): docs/fixes.md (appendChunkMsg).
void appendChunkMsg(const char* text) {
  strncat(ChunkDebugMsg, text, sizeof(ChunkDebugMsg) - strlen(ChunkDebugMsg) - 1);
}

const char* moverName(GameObject* mover) {
  const char* name = moveHooks.moverName ? moveHooks.moverName(mover) : nullptr;
  return name ? name : "(null)";
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006b8eb0 ?worldCoordToMapCoord@@YAXVvector_3d@@AAJ111@Z (worldCoordToMapCoord)
void worldCoordToMapCoord(vector_3d pos, int32_t& tileRow, int32_t& tileCol, int32_t& cellRow, int32_t& cellCol) {
  const int32_t c = crt_ftol(double(Terrain::OneOvermetersPerVertex) * double(pos.x) + double(VerticesMapSideDivTwo));
  tileCol = c;
  const int32_t r = crt_ftol((double(MetersMapSideDivTwo) - double(pos.y)) * double(Terrain::OneOvermetersPerVertex));
  tileRow = r;
  cellCol = crt_ftol((double(pos.x) - double(entry(tileColToWorldCoord, MAX_MAP_TILES, c))) / double(MetersPerCell));
  cellRow = crt_ftol((double(entry(tileRowToWorldCoord, MAX_MAP_TILES, r)) - double(pos.y)) / double(MetersPerCell));
}

// MCX.EXE 2.99.7.2601 @ 0x006b8f30 ?worldCoordToMapTile@@YAXVvector_3d@@AAJ1@Z (worldCoordToMapTile)
void worldCoordToMapTile(vector_3d pos, int32_t& tileRow, int32_t& tileCol) {
  tileCol = crt_ftol(double(Terrain::OneOvermetersPerVertex) * double(pos.x) + double(VerticesMapSideDivTwo));
  tileRow = crt_ftol((double(MetersMapSideDivTwo) - double(pos.y)) * double(Terrain::OneOvermetersPerVertex));
}

// MCX.EXE 2.99.7.2601 @ 0x006b8fb0 ?relativePositionToPoint@@YA?AVvector_3d@@V1@MMK@Z (relativePositionToPoint)
vector_3d relativePositionToPoint(vector_3d point, float angle, float distance, uint32_t flags) {
  const double d = -(double(worldUnitsPerMeter) * double(distance));
  const double rad = double(angle) * 0.017453292519943295;
  const float sinf_ = float(crtSin(rad));
  const double cosv = crtCos(rad);
  const float offX = float(double(sinf_) * d);
  const float offY = float(cosv * d);
  const double endX = double(offX) + double(point.x);
  const float endY = float(double(offY) + double(point.y));
  const bool outward = (flags & 2) != 0;
  float startX, startY, toX, toY;
  if (outward) {
    startX = point.x, startY = point.y, toX = float(endX), toY = endY;
  } else {
    startX = float(endX), startY = endY, toX = point.x, toY = point.y;
  }
  const double dx = double(toX) - double(startX);
  const float dxf = float(dx);
  const float dyf = float(double(toY) - double(startY));
  const double len = std::sqrt(double(dyf) * dyf + double(dxf) * dxf);
  const float lenf = float(len);
  double dirX = dx;
  float dirY = dyf;
  if (len < 0.0 || len > 0.0) {  // 0x6b9063: C3, a NaN too
    dirX = double(dxf) / double(lenf);
    dirY = float(double(dyf) / double(lenf));
  }
  const float step = float(double(Terrain::metersPerVertex) * double(0.33333334f) * 0.5);
  const float stepX = float(dirX * double(step));
  const double stepYd = double(dirY) * double(step);
  const float stepY = float(stepYd);
  const double stepLen = std::sqrt(stepYd * double(stepY) + double(stepX) * stepX);
  if (!(stepLen < 0.0 || stepLen > 0.0)) return vector_3d{point.x, point.y, 0.0f};  // 0x6b90b2: C3, a NaN too

  // vector_2d's operator- 0x00664e40
  const float diffX = float(double(startX) - double(toX));
  const float diffY = float(double(startY) - double(toY));
  const float dist = float(std::sqrt(double(diffX) * diffX + double(diffY) * diffY));
  float curX = startX, curY = startY, traveled = 0.0f;
  const auto passable = [&](float x, float y) {
    int32_t tileRow, tileCol, cellRow, cellCol;
    GameMap->worldToMapPos(vector_3d{x, y, 0.0f}, tileRow, tileCol, cellRow, cellCol);
    return passableBit(cellOf(GameMap, tileRow, tileCol).word0, cellRow, cellCol);
  };
  uint32_t open = passable(curX, curY);
  float prevX = curX, prevY = curY;
  while ((outward ? open != 0 : open == 0) && !(traveled >= dist)) {  // 0x6b91ac, 0x6b927f: C0
    prevX = curX, prevY = curY;
    curX = float(double(stepX) + double(curX));
    curY = float(double(stepY) + double(curY));
    const double a = double(curX) - double(startX), b = double(curY) - double(startY);
    traveled = float(std::sqrt(b * b + a * a));
    open = passable(curX, curY);
  }
  const double lim = double(Terrain::metersMapSide) * 0.5 - double(Terrain::metersPerVertex);
  if (!(prevX >= -lim)) prevX = float(-lim);  // 0x6b935b: C0
  if (prevX > lim) prevX = float(lim);
  if (!(prevY >= -lim)) prevY = float(-lim);  // 0x6b937b: C0
  if (prevY > lim) prevY = float(lim);
  const float z = GameMap->getTerrainElevation(vector_3d{prevX, prevY, 0.0f});
  return vector_3d{prevX, prevY, z};
}

// MCX.EXE 2.99.7.2601 @ 0x006b93f0 ?mapTileCellToWorldPos@@YAXJJJJAAVvector_3d@@@Z (mapTileCellToWorldPos)
void mapTileCellToWorldPos(int32_t tileRow, int32_t tileCol, int32_t cellRow, int32_t cellCol, vector_3d& pos) {
  pos.z = 0.0f;
  pos.x = float(double(entry(tileColToWorldCoord, MAX_MAP_TILES, tileCol)) +
                double(entry(cellToWorldCoord, 3, cellCol)) + double(HalfMapCell));
  pos.y = float(double(entry(tileRowToWorldCoord, MAX_MAP_TILES, tileRow)) -
                double(entry(cellToWorldCoord, 3, cellRow)) - double(HalfMapCell));
}

// MCX.EXE 2.99.7.2601 @ 0x006b9440 ?mapCellToWorldPos@@YAXJJAAVvector_3d@@@Z (mapCellToWorldPos)
void mapCellToWorldPos(int32_t cellRow, int32_t cellCol, vector_3d& pos) {
  pos.x = float(double(HalfMapCell) + double(entry(cellColToWorldCoord, MAX_MAP_CELLS, cellCol)));
  pos.y = float(double(entry(cellRowToWorldCoord, MAX_MAP_CELLS, cellRow)) - double(HalfMapCell));
  pos.z = 0.0f;
}

// MCX.EXE 2.99.7.2601 @ 0x006b9480 ?DebugOpenList@@YAXPAD@Z (DebugOpenList)
void DebugOpenList(char* message) {
  std::string text = message ? message : "";
  char line[512];
  if (MovingObject) {
    snprintf(line, sizeof(line), "MovingObject = %s [%d]\n", moverName(MovingObject), MovingObject->partId);
    text += line;
    if (MovingObject->objectClass == 4) text += "Is an elemental!\n";
  }
  text += "\nOPENLIST INFO\n";
  const int32_t n = openList ? openList->numItems : 0;
  snprintf(line, sizeof(line), "NumItems = %d\n", n);
  text += line;
  for (int32_t i = 0; i < n; i++) {
    // FIX (A): docs/fixes.md (DebugOpenList).
    if (openList->pqList == nullptr || i > openList->maxItems) break;
    const PQNode& item = openList->pqList[i];
    snprintf(line, sizeof(line), "Item: %04d\n     key: %d\n      id: %d\n     row: %d\n     col: %d\n", i,
             item.key, item.id, item.data[0], item.data[1]);
    text += line;
  }
  writeDebugFile("openlist.dbg", text.c_str());
}

// MCX.EXE 2.99.7.2601 @ 0x006b9b40 ?calcTileTypeFromIndex@@YAJJ@Z (calcTileTypeFromIndex)
int32_t calcTileTypeFromIndex(int32_t index) {
  for (int32_t t = 1; t <= 0x28; t++)
    if (index < t * 0x4f) return t;
  static const int32_t limits[][2] = {{0xc6e, 0x29}, {0xc84, 0x2a}, {0xc88, 0x2b}, {0xc96, 0x2c}, {0xca4, 0x2d},
                                      {0xcb0, 0x2e}, {0xcbc, 0x2f}, {0xcc8, 0x30}, {0xcd4, 0x31}, {0xce0, 0x32},
                                      {0xcec, 0x33}, {0xcf4, 0x34}, {0xcfc, 0x35}, {0xd15, 0x3a}, {0xd22, 0x36},
                                      {0xd30, 0x38}, {0xd3e, 0x37}};
  for (const auto& l : limits)
    if (index < l[0]) return l[1];
  return index > 0xd65 ? 0 : 2;
}

// MCX.EXE 2.99.7.2601 @ 0x006b9e80 ?calcOverlayTypeFromIndex@@YAJJ@Z (calcOverlayTypeFromIndex)
int32_t calcOverlayTypeFromIndex(int32_t i) {
  if (i == 0x29) return 0;
  if ((0xd01 < i && i < 0xd0a) || (0xe7d < i && i < 0xe82)) return 0x3b;
  if ((0xd09 < i && i < 0xd0e) || (0xd65 < i && i < 0xd6e)) return 0x3e;
  if ((0xd0d < i && i < 0xd12) || (0xd6d < i && i < 0xd76)) return 0x3f;
  if (i < 0xd51 || (0xda7 < i && i < 0xdbc)) return 0x3c;
  if (i < 0xd64 || (0xdbb < i && i < 0xdce)) return 0x3d;
  if (i < 0xd82) return 0x42;
  if (i < 0xd95) return 0x40;
  if (i < 0xda8) return 0x41;
  if (i < 0xdcd) return 0;
  if (i < 0xde1) {
    if (i < 0xdd1) return 1;
    if (i < 0xdd4) return 2;
    return i - 0xdd1;
  }
  if (i < 0xdf4) {
    if (i < 0xde4) return 0x10;
    if (i < 0xde7) return 0x11;
  } else if (0xdf7 < i) {
    if (i < 0xe07) return 0x25;
    if (i < 0xe16) return 0x26;
    if (i < 0xe25) return 0x27;
    if (i < 0xe34) return 0x28;
    if (i < 0xe42) return i - 0xe0b;
    if (i < 0xe51) return 0x37;
    if (i < 0xe60) return 0x38;
    if (i < 0xe6f) return 0x39;
    return i > 0xe7d ? 0 : 0x3a;
  }
  return i - 0xdd5;
}

int8_t isBridge(uint32_t overlay) {
  return overlay < 76 ? OverlayIsBridge[overlay] : OverlayIsClosedGate[overlay - 76];
}

namespace {
int8_t isClosedGate(uint32_t overlay) {
  return overlay < 76 ? OverlayIsClosedGate[overlay] : OverlayIsDirtRoad[overlay - 76];
}

MapTile* stepCell(const PathStep& s) { return GameMap ? cellPtr(GameMap, s.tileRow, s.tileCol) : nullptr; }
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006ba070 ?spreadState@ScenarioMap@@QAEXJJJ@Z (ScenarioMap::spreadState)
void ScenarioMap::spreadState(int32_t cellRow, int32_t cellCol, int32_t radius) {
  if (cellRow < 0 || cellRow >= height * 3 || cellCol < 0 || cellCol >= width * 3 || radius <= 0) return;
  const int32_t tileRow = cellRow / 3, tileCol = cellCol / 3;
  MapTile& cell = map[width * tileRow + tileCol];
  if (PreserveMapTiles && (cell.word0 & 0x2000) == 0) {
    const PreservedTile saved{int16_t(tileRow), int16_t(tileCol), cell.word0};
    // FIX (A): docs/fixes.md (ScenarioMap::spreadState).
    if (numPreserved < MAX_PRESERVED_TILES)
      preserved[numPreserved] = saved;
    else
      overflow.push_back(saved);
    cell.word0 |= 0x2000;
    numPreserved++;
  }
  const uint32_t shift = uint32_t(((cellRow - tileRow * 3) * 3 + (cellCol - tileCol * 3)) * 2);
  cell.word0 &= ~(0x4000u << (shift & 31));
  for (int32_t dir = 0; dir < 8; dir++) spreadState(cellRow + rowShift[dir], cellCol + colShift[dir], radius - 1);
}

// MCX.EXE 2.99.7.2601 @ 0x006ba190 ?placeObject@ScenarioMap@@QAEJVvector_3d@@M@Z (ScenarioMap::placeObject)
int32_t ScenarioMap::placeObject(vector_3d position, float radius) {
  int32_t row, col;
  worldCoordToMapCell(position, row, col);
  double cells = double(radius) / (double(metersPerWorldUnit) * double(Terrain::metersPerVertexDivMAPCELL_DIM));
  if (cells > 0.5 && cells < 1.0) cells = 1.0;
  spreadState(row, col, crt_ftol(cells));
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ba210 ?placeObjects@ScenarioMap@@QAEJPAUObjectQueueNode@@@Z (ScenarioMap::placeObjects)
int32_t ScenarioMap::placeObjects(ObjectQueueNode* objects) {
  for (BaseObject* o = objects->head; o != nullptr; o = o->queueNext) {
    if (o->getUseMe() == 0 || o->getObjectType() == nullptr) continue;
    const float radius = o->getObjectType()->extentRadius;
    placeObject(static_cast<GameObject*>(o)->getPosition(), radius);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ba290 ?placeTerrainObject@ScenarioMap@@QAEXPAVGameObject@@@Z (ScenarioMap::placeTerrainObject)
void ScenarioMap::placeTerrainObject(GameObject* /*object*/) {}

// MCX.EXE 2.99.7.2601 @ 0x006ba2a0 ?placeTerrainObjects@ScenarioMap@@QAEXPAVObjectBlockManager@@@Z (ScenarioMap::placeTerrainObjects)
void ScenarioMap::placeTerrainObjects(ObjectBlockManager* manager) {
  PacketFile* file = manager->objectFile;
  const uint32_t cells = uint32_t(width * height);
  uint8_t* marks = static_cast<uint8_t*>(systemHeap->malloc(cells));
  memclear(marks, int(cells));
  for (int32_t block = 0; block < Terrain::blocksMapSide * Terrain::blocksMapSide; block++) {
    if (file == nullptr || !file->isOpen()) continue;
    file->seekPacket(block);
    const int32_t size = file->getPacketSize();
    if (size == 0) continue;
    uint8_t* data = static_cast<uint8_t*>(systemHeap->malloc(uint32_t(size)));
    if (data == nullptr) {
      Fatal(0, "Cannot place terrain objects", nullptr);
      continue;  // FIX (A): docs/fixes.md (ScenarioMap::placeTerrainObjects).
    }
    std::memset(data, 0xff, size_t(size));
    file->readPacket(block, data);
    for (int32_t i = 0; i < int32_t(uint32_t(size) / 11); i++) {
      const uint8_t* r = data + i * 11;
      int16_t f[5];
      std::memcpy(f, r, 10);
      if (f[0] == -1) continue;
      GameObject* object = createObject(f[0]);
      const vector_2d a{float(int32_t(f[1])), float(int32_t(f[2]))};
      const vector_2d b{float(int32_t(uint16_t(f[3]))), float(int32_t(uint16_t(f[4])))};
      object->setTerrainPosition(a, b);
      object->update();
      placeTerrainObject(object);
      delete object;
    }
    systemHeap->free(data);
  }
  for (uint32_t i = 0; marks != nullptr && map != nullptr && i < cells; i++)
    map[i].word1 = (uint32_t(marks[i] & 0xfe) << 6) | (map[i].word1 & 0xfffffe7f);
  systemHeap->free(marks);
}

// MCX.EXE 2.99.7.2601 @ 0x006ba4c0 ?updateMovingObjects@ScenarioMap@@QAEXXZ (ScenarioMap::updateMovingObjects)
void ScenarioMap::updateMovingObjects() {
  PreserveMapTiles = 1;
  if (clanMechList) placeObjects(clanMechList);  // FIX (A): docs/fixes.md (ScenarioMap::updateMovingObjects).
  if (innerSphereMechList) placeObjects(innerSphereMechList);
  PreserveMapTiles = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006ba500 ?restorePreservedMap@ScenarioMap@@QAEXXZ (ScenarioMap::restorePreservedMap)
void ScenarioMap::restorePreservedMap() {
  for (int32_t i = 0; i < numPreserved; i++) {
    const PreservedTile& p = i < MAX_PRESERVED_TILES ? preserved[i] : overflow[size_t(i - MAX_PRESERVED_TILES)];
    if (MapTile* t = cellPtr(this, p.row, p.col)) t->word0 = p.word0;
  }
  overflow.clear();
  numPreserved = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006baa80 ?getLOS@ScenarioMap@@QAEJVvector_3d@@@Z (ScenarioMap::getLOS)
int32_t ScenarioMap::getLOS(vector_3d pos) {
  int32_t tileRow, tileCol, cellRow, cellCol;
  worldToMapPos(pos, tileRow, tileCol, cellRow, cellCol);
  return cellBits(cellOf(this, tileRow, tileCol).word0, cellRow, cellCol, 0x8000, 15) != 0;
}

namespace {
// FIX (A): docs/fixes.md (mineAt).
uint32_t mineAt(uint32_t layout, int32_t cellRow, int32_t cellCol) {
  const int64_t i = int64_t(layout) * 9 + cellRow * 3 + cellCol;
  return i >= 0 && i < 36 ? uint32_t(int32_t(mineLayout[i / 9][i % 9])) : 0;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006baaf0 ?getInnerSphereMine@ScenarioMap@@QAEKJJJJ@Z (ScenarioMap::getInnerSphereMine)
uint32_t ScenarioMap::getInnerSphereMine(int32_t row, int32_t col, int32_t cellRow, int32_t cellCol) {
  return mineAt((cellOf(this, row, col).word1 >> 0xb) & 3, cellRow, cellCol);
}

// MCX.EXE 2.99.7.2601 @ 0x006bab30 ?getClanMine@ScenarioMap@@QAEKJJJJ@Z (ScenarioMap::getClanMine)
uint32_t ScenarioMap::getClanMine(int32_t row, int32_t col, int32_t cellRow, int32_t cellCol) {
  return mineAt((cellOf(this, row, col).word1 >> 0xd) & 3, cellRow, cellCol);
}

// MCX.EXE 2.99.7.2601 @ 0x006bab70 ?getLOF@ScenarioMap@@QAEJVvector_3d@@@Z (ScenarioMap::getLOF)
int32_t ScenarioMap::getLOF(vector_3d pos) {
  if (pos.z < getTerrainElevation(pos)) return 0;
  int32_t tileRow, tileCol, cellRow, cellCol;
  worldToMapPos(pos, tileRow, tileCol, cellRow, cellCol);
  return passableBit(cellOf(this, tileRow, tileCol).word0, cellRow, cellCol) != 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006bac10 ?lineOfSight@ScenarioMap@@QAEHVvector_3d@@0@Z (ScenarioMap::lineOfSight)
int32_t ScenarioMap::lineOfSight(vector_3d from, vector_3d to) {
  const double dx = double(to.x) - double(from.x);
  float dy = float(double(to.y) - double(from.y));
  const double dz = double(to.z) - double(from.z);
  float dz_ = float(dz);
  const double len = std::sqrt((double(dy) * dy + dz * dz) + dx * dx);
  double dirX = dx;
  if (len < 0.0 || len > 0.0) {  // 0x6bac4b: C3
    dirX = dx / len;
    dy = float(double(dy) / len);
    dz_ = float(double(dz_) / len);
  }
  const float step = float(double(metersPerWorldUnit) * double(Terrain::metersPerVertexDivMAPCELL_DIM) * double(0.33f));
  const float stepX = float(dirX * double(step));
  const float stepY = float(double(dy) * double(step));
  const float stepZ = float(double(dz_) * double(step));
  const float dist = float(magnitude(float(double(from.x) - double(to.x)), float(double(from.y) - double(to.y)),
                                     float(double(from.z) - double(to.z))) *
                           double(metersPerWorldUnit));
  updateMovingObjects();
  const double curX = double(stepX) + double(from.x);
  vector_3d cur{float(curX), float(double(stepY) + double(from.y)), float(double(stepZ) + double(from.z))};
  float rx = float(curX - double(from.x));
  float ry = float(double(cur.y) - double(from.y));
  float rz = float(double(cur.z) - double(from.z));
  double traveled = std::sqrt((double(rz) * rz + double(ry) * ry) + double(rx) * rx) * double(metersPerWorldUnit);
  int32_t clear = 1;
  while (!(traveled >= double(dist))) {  // 0x6bad4f: C0
    if (getLOS(cur) == 0) clear = 0;
    cur.x = float(double(cur.x) + double(stepX));
    cur.y = float(double(cur.y) + double(stepY));
    cur.z = float(double(cur.z) + double(stepZ));
    rx = float(double(cur.x) - double(from.x));
    ry = float(double(cur.y) - double(from.y));
    rz = float(double(cur.z) - double(from.z));
    traveled = magnitude(rx, ry, rz) * double(metersPerWorldUnit);
    if (!clear) break;
    if (std::isnan(traveled) || std::isnan(dist)) break;  // FIX (bug): docs/fixes.md (ScenarioMap::lineOfSight)
  }
  restorePreservedMap();
  return clear;
}

// MCX.EXE 2.99.7.2601 @ 0x006bae00 ?lineOfFire@ScenarioMap@@QAEHVvector_3d@@0@Z (ScenarioMap::lineOfFire)
int32_t ScenarioMap::lineOfFire(vector_3d from, vector_3d to) {
  const double dx = double(to.x) - double(from.x);
  const double dyd = double(to.y) - double(from.y);
  float dy = float(dyd);
  const double len = std::sqrt(dyd * double(dy) + dx * dx);
  double dirX = dx;
  if (len < 0.0 || len > 0.0) {  // 0x6bae24: C3
    dirX = dx / len;
    dy = float(double(dy) / len);
  }
  const float step = float(double(Terrain::metersPerVertexDivMAPCELL_DIM) * double(0.33f));
  const float stepX = float(dirX * double(step));
  const float stepY = float(double(dy) * double(step));
  const double a = double(from.x) - double(to.x), b = double(from.y) - double(to.y);
  const float dist = float(std::sqrt(a * a + b * b));
  float curX = float(double(stepX) + double(from.x)), curY = float(double(stepY) + double(from.y));
  double rx = double(curX) - double(from.x), ry = double(curY) - double(from.y);
  double traveled = std::sqrt(ry * ry + rx * rx);
  int32_t clear = 1;
  while (!(traveled >= double(dist))) {  // 0x6baebf: C0
    if (getLOS(vector_3d{curX, curY, 0.0f}) == 0) clear = 0;
    curX = float(double(curX) + double(stepX));
    curY = float(double(curY) + double(stepY));
    rx = double(curX) - double(from.x), ry = double(curY) - double(from.y);
    traveled = std::sqrt(ry * ry + rx * rx);
    if (!clear) break;
    if (std::isnan(traveled) || std::isnan(dist)) break;  // FIX (bug): docs/fixes.md (ScenarioMap::lineOfFire)
  }
  return clear;
}

// MCX.EXE 2.99.7.2601 @ 0x006baf30 ?lineOfSensor@ScenarioMap@@QAEXVvector_3d@@0AAJ1@Z (ScenarioMap::lineOfSensor)
// (terrainBlocks)
void ScenarioMap::lineOfSensor(vector_3d from, vector_3d to, int32_t& terrainBlocks, int32_t& objectBlocks) {
  float dX = float(double(to.x) - double(from.x));
  float dY = float(double(to.y) - double(from.y));
  const float dz0 = float(double(to.z) - double(from.z));
  double dZ = dz0;
  const double m = magnitude(dX, dY, dz0);
  if (m < 0.0 || m > 0.0) {  // 0x6baf5e: C3
    dX = float(double(dX) / m);
    dY = float(double(dY) / m);
    dZ = double(dz0) / m;
  }
  const double step = double(metersPerWorldUnit) * double(Terrain::metersPerVertexDivMAPCELL_DIM) * 2.0;
  dX = float(double(dX) * step);
  dY = float(double(dY) * step);
  const float stepZ = float(dZ * step);
  const float dist = float(magnitude(float(double(from.x) - double(to.x)), float(double(from.y) - double(to.y)),
                                     float(double(from.z) - double(to.z))) *
                           double(metersPerWorldUnit));
  updateMovingObjects();
  vector_3d cur{float(double(dX) + double(from.x)), float(double(dY) + double(from.y)),
                float(double(stepZ) + double(from.z))};
  float rx = float(double(cur.x) - double(from.x)), ry = float(double(cur.y) - double(from.y)),
        rz = float(double(cur.z) - double(from.z));
  double traveled = double(float(std::sqrt((double(rz) * rz + double(ry) * ry) + double(rx) * rx) *
                                 double(metersPerWorldUnit)));
  int32_t lastRow, lastCol;
  worldToMapTilePos(from, lastRow, lastCol);
  terrainBlocks = 0;
  objectBlocks = 0;
  while (!(traveled >= double(dist))) {  // 0x6bb084, 0x6bb1ae: C0
    int32_t row, col;
    worldToMapTilePos(cur, row, col);
    if (row != lastRow || col != lastCol) {
      if (getTerrainElevation(cur) > cur.z) terrainBlocks++;
      // FIX (A): docs/fixes.md (ScenarioMap::lineOfSensor).
      if (GameObjectMap) objectBlocks += GameObjectMap->getNumSensorBlockingObjects(row, col);
      objectBlocks += (cellOf(this, row, col).word1 & 0x1000000) == 0x1000000;
      lastRow = row, lastCol = col;
    }
    cur.x = float(double(cur.x) + double(dX));
    cur.y = float(double(cur.y) + double(dY));
    cur.z = float(double(cur.z) + double(stepZ));
    rx = float(double(cur.x) - double(from.x));
    ry = float(double(cur.y) - double(from.y));
    rz = float(double(cur.z) - double(from.z));
    traveled = std::sqrt((double(rz) * rz + double(ry) * ry) + double(rx) * rx) * double(metersPerWorldUnit);
    if (std::isnan(traveled) || std::isnan(dist)) break;  // FIX (bug): docs/fixes.md (ScenarioMap::lineOfSensor)
  }
  restorePreservedMap();
}

// MCX.EXE 2.99.7.2601 @ 0x006bb1d0 ?getOverlayWeight@ScenarioMap@@QAEJJJJJPAVMover@@@Z (ScenarioMap::getOverlayWeight)
int32_t ScenarioMap::getOverlayWeight(int32_t row, int32_t col, int32_t cellRow, int32_t cellCol, GameObject* mover) {
  int32_t overlay = int32_t(cellOf(this, row, col).word1 & 0x7f);
  if (overlay == 0) return 0;
  const int32_t weightClass = moveHooks.overlayWeightClass ? moveHooks.overlayWeightClass(mover) : 0;
  if (overlay >= 0x43 && overlay <= 0x4a) {
    // FIX (A): docs/fixes.md (ScenarioMap::getOverlayWeight).
    const int64_t i = (int64_t(mover->getAlignment()) + 1) * 8 + (overlay - 67);
    overlay = i >= 0 && i < 24 ? GateOverlayTable[i / 8][i % 8] : -1;
    if (overlay == -1) return 20000;
  }
  // FIX (A): docs/fixes.md (ScenarioMap::getOverlayWeight).
  if (overlay < 0 || overlay >= 75) return 0;
  const int64_t i = int64_t(OverlayWeightIndex[overlay]) + int64_t(weightClass) * 0x2a3 + cellRow * 3 + cellCol;
  return i >= 0 && i < 5 * 0x2a3 ? OverlayWeightTable[i] : 0;
}


namespace {
void storeRow(const ObjectMap* m, int32_t row) {
  if (m->rows == nullptr || row < 0 || row >= m->height) return;
  int32_t n = 0;
  for (const _ObjectPosition* r = m->rows[row]; r != nullptr && n < 0x10000; r = r->next, n++) storeRecord(r);
  storeRows(m);
}

void linkRecord(ObjectMap* m, _ObjectPosition* rec, int32_t row) {
  // FIX (A): docs/fixes.md (linkRecord).
  if (m->rows == nullptr || row < 0 || row >= m->height) return;
  _ObjectPosition* node = m->rows[row];
  if (node == nullptr) {
    rec->prev = nullptr;
    rec->next = nullptr;
    m->rows[row] = rec;
    return;
  }
  if (rec->col > node->col) {
    while (node->next != nullptr) {
      _ObjectPosition* next = node->next;
      Assert(node != next, 0, " Bad ObjPosition Next ", nullptr);
      node = next;
      if (node->col >= rec->col) break;
    }
    if (rec->col > node->col) {
      rec->prev = node;
      rec->next = nullptr;
      node->next = rec;
      return;
    }
  }
  rec->next = node;
  rec->prev = node->prev;
  node->prev = rec;
  if (rec->prev == nullptr)
    m->rows[row] = rec;
  else
    rec->prev->next = rec;
}

void unlinkRecord(ObjectMap* m, _ObjectPosition* rec) {
  if (rec->prev)
    rec->prev->next = rec->next;
  else if (m->rows != nullptr && rec->row >= 0 && rec->row < m->height)  // FIX (A): docs/fixes.md (unlinkRecord).
    m->rows[rec->row] = rec->next;
  if (rec->next) rec->next->prev = rec->prev;
}

void freeRecord(_ObjectPosition* rec) {
  if (rec) heapObjectDelete(systemHeap, rec);
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006bb430 ??2ObjectMap@@SAPAXI@Z (ObjectMap::operator_new)
void* ObjectMap::operator new(size_t size) noexcept { return heapObjectNew(systemHeap, size, 0x10); }

// MCX.EXE 2.99.7.2601 @ 0x006bb450 ??3ObjectMap@@SAXPAX@Z (ObjectMap::operator_delete)
void ObjectMap::operator delete(void* p) { heapObjectDelete(systemHeap, p); }

// MCX.EXE 2.99.7.2601 @ 0x006bb470 ?init@ObjectMap@@QAEXPAVScenarioMap@@@Z (ObjectMap::init)
void ObjectMap::init(ScenarioMap* scenarioMap) {
  map = scenarioMap;
  mapBlock = blockAddress(scenarioMap);
  width = scenarioMap->width;
  height = scenarioMap->height;
  rows = static_cast<_ObjectPosition**>(heapObjectNew(systemHeap, size_t(height) * sizeof(_ObjectPosition*),
                                                      uint32_t(height) * 4));
  if (rows == nullptr) {
    Fatal(0, "Not enough Memory for ObjectMap", nullptr);
    storeObjectMap(this);
    return;  // FIX (A): docs/fixes.md (ObjectMap::init).
  }
  std::memset(rows, 0, size_t(height) * sizeof(_ObjectPosition*));
  memclear(systemHeap->at(heapObjectAddress(systemHeap, rows)), height * 4);
  storeObjectMap(this);
}

// MCX.EXE 2.99.7.2601 @ 0x006bb4d0 ?addObject@ObjectMap@@QAEXPAVGameObject@@@Z (ObjectMap::addObject)
void ObjectMap::addObject(GameObject* object) {
  int32_t tileRow, tileCol, cellRow, cellCol;
  GameMap->worldToMapPos(object->getPosition(), tileRow, tileCol, cellRow, cellCol);
  void* block = heapObjectNew(systemHeap, sizeof(_ObjectPosition), 0x24);
  if (block == nullptr) {
    Fatal(0, " No RAM for ObjectPosition ", nullptr);
    return;  // FIX (A): docs/fixes.md (ObjectMap::addObject).
  }
  uint32_t left[2];
  std::memcpy(left, systemHeap->at(heapObjectAddress(systemHeap, block)) + 0x14, 8);
  _ObjectPosition* rec = new (block) _ObjectPosition;
  rec->object = object;
  rec->row = tileRow, rec->col = tileCol, rec->cellRow = cellRow, rec->cellCol = cellCol;
  rec->mapCellRow = int32_t(left[0]), rec->mapCellCol = int32_t(left[1]);
  rec->prev = rec->next = nullptr;
  object->setObjPosition(rec);
  linkRecord(this, rec, tileRow);
  storeRecord(rec);
  storeRow(this, tileRow);
}

// MCX.EXE 2.99.7.2601 @ 0x006bb5f0 ?updateObject@ObjectMap@@QAEHPAVGameObject@@H@Z (ObjectMap::updateObject)
int32_t ObjectMap::updateObject(GameObject* object, int32_t /*unused*/) {
  int32_t row, col, cellRow, cellCol;
  GameMap->worldToMapPos(object->getPosition(), row, col, cellRow, cellCol);
  // FIX (A): docs/fixes.md (ObjectMap::updateObject).
  const int32_t typeId = object->getObjectType() ? object->getObjectType()->objTypeNum : 0;
  char text[0x400];
  snprintf(text, sizeof(text), "Bad Cell - Object: %d   Positionx: %s   Positiony: %s\t CRow: %d   CCol: %d", typeId,
           crtFixed(object->getPosition().x, 6).c_str(), crtFixed(object->getPosition().y, 6).c_str(), cellRow,
           cellCol);
  Assert(cellRow >= 0 && cellRow <= 2, uint32_t(cellRow), text, nullptr);
  Assert(cellCol >= 0 && cellCol <= 2, uint32_t(cellCol), text, nullptr);
  if (row <= -1 || row >= GameMap->height || col <= -1 || col >= GameMap->width) {
    snprintf(text, sizeof(text), "Object: %d   Positionx: %s   Positiony: %s\t TRow: %d   TCol: %d", typeId,
             crtFixed(object->getPosition().x, 6).c_str(), crtFixed(object->getPosition().y, 6).c_str(), row, col);
    const int32_t c = object->objectClass;
    Assert(!(c == 2 || c == 3 || c == 4 || c == 8), 0, text, nullptr);
    removeObject(object);
    return 0;
  }
  Assert(row >= 0 && row < height, 0, " Object moved off map ", nullptr);
  Assert(col >= 0 && col < width, 0, " Object moved off map ", nullptr);
  _ObjectPosition* rec = object->getObjPosition();
  if (rec == nullptr) return 1;  // FIX (A): docs/fixes.md (ObjectMap::updateObject).
  if (rec->row != row || rec->col != col) {
    const int32_t oldRow = rec->row;
    unlinkRecord(this, rec);
    rec->row = row;
    rec->col = col;
    linkRecord(this, rec, row);
    storeRow(this, oldRow);
  }
  rec->cellRow = cellRow;
  rec->cellCol = cellCol;
  rec->mapCellRow = tileMul(row) + cellRow;
  rec->mapCellCol = tileMul(col) + cellCol;
  storeRecord(rec);
  storeRow(this, row);
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006bb900 ?removeObject@ObjectMap@@QAEXPAVGameObject@@@Z (ObjectMap::removeObject)
void ObjectMap::removeObject(GameObject* object) {
  _ObjectPosition* rec = object->getObjPosition();
  if (rec) {
    unlinkRecord(this, rec);
    const int32_t row = rec->row;
    freeRecord(rec);
    storeRow(this, row);
  }
  object->setObjPosition(nullptr);
}

// MCX.EXE 2.99.7.2601 @ 0x006bb960 ?getNumObjects@ObjectMap@@QAEJJJ@Z (ObjectMap::getNumObjects)
int32_t ObjectMap::getNumObjects(int32_t row, int32_t col) {
  ObjectMap* m = GameObjectMap;
  // FIX (A): docs/fixes.md (ObjectMap::getNumObjects).
  if (m == nullptr || m->rows == nullptr || row < 0 || row >= m->height) return 0;
  const _ObjectPosition* r = m->rows[row];
  while (r != nullptr && r->col < col) r = r->next;
  int32_t n = 0;
  for (; r != nullptr && r->col < col + 1; r = r->next)
    if (r->object != nullptr) n++;
  return n;
}

// MCX.EXE 2.99.7.2601 @ 0x006bb9b0 ?getNumSensorBlockingObjects@ObjectMap@@QAEJJJ@Z (ObjectMap::getNumSensorBlockingObjects)
int32_t ObjectMap::getNumSensorBlockingObjects(int32_t row, int32_t col) {
  ObjectMap* m = GameObjectMap;
  if (m == nullptr || m->rows == nullptr || row < 0 || row >= m->height) return 0;  // FIX (A): docs/fixes.md (ObjectMap::getNumSensorBlockingObjects).
  const _ObjectPosition* r = m->rows[row];
  while (r != nullptr && r->col < col) r = r->next;
  int32_t n = 0;
  for (; r != nullptr && r->col < col + 1; r = r->next)
    if (r->object != nullptr && r->object->objectClass != 0x15) n++;
  return n;
}

// MCX.EXE 2.99.7.2601 @ 0x006bba10 ?freeObjectList@@YAXPAU_ObjectPosition@@@Z (freeObjectList)
void freeObjectList(_ObjectPosition* list) {
  if (list == nullptr) return;
  freeObjectList(list->next);
  if (list->object) list->object->setObjPosition(nullptr);
  freeRecord(list);
}

// MCX.EXE 2.99.7.2601 @ 0x006bba50 ?destroy@ObjectMap@@QAEXXZ (ObjectMap::destroy)
void ObjectMap::destroy() {
  for (int32_t i = 0; rows != nullptr && i < height; i++) {
    if (rows[i]) {
      freeObjectList(rows[i]);
      rows[i] = nullptr;
    }
  }
  storeRows(this);
  if (rows) heapObjectDelete(systemHeap, rows);
  rows = nullptr;
  storeObjectMap(this);
}


// MCX.EXE 2.99.7.2601 @ 0x006bbaa0 ?DebugMoveChunk@@YAXPAVMover@@PAVMoveChunk@@1@Z (DebugMoveChunk)
void DebugMoveChunk(GameObject* mover, MoveChunk* chunk1, MoveChunk* chunk2) {
  // FIX (A): docs/fixes.md (DebugMoveChunk).
  char line[0x200];
  ChunkDebugMsg[0] = '\0';
  if (mover) {
    snprintf(line, sizeof(line), "Mover = %s (%d)\n", moverName(mover), mover->partId);
    appendChunkMsg(line);
    const vector_3d p = mover->getPosition();
    snprintf(line, sizeof(line), "Mover World Pos = (%s, %s, %s)\n", crtFixed(p.x, 4).c_str(),
             crtFixed(p.y, 4).c_str(), crtFixed(p.z, 4).c_str());
    appendChunkMsg(line);
    const _ObjectPosition* at = mover->getObjPosition();
    _ObjectPosition none;  // FIX (A): docs/fixes.md (DebugMoveChunk).
    if (at == nullptr) at = &none;
    snprintf(line, sizeof(line), "Mover Obj Pos = [%d, %d, %d, %d]\n", at->row, at->col, at->cellRow, at->cellCol);
    appendChunkMsg(line);
    if (mover->getPilot() == nullptr) appendChunkMsg("NULL pilot!\n");
    vector_3d goal{};
    if (mover->objectClass == 2 && static_cast<Mover*>(mover)->isJumping(&goal)) {
      int32_t tileRow, tileCol, cellRow, cellCol;
      worldCoordToMapCoord(goal, tileRow, tileCol, cellRow, cellCol);
      snprintf(line, sizeof(line), "Jumping to [%d, %d, %d, %d]\n", tileRow, tileCol, cellRow, cellCol);
      appendChunkMsg(line);
    }
    appendChunkMsg("\n");
  }
  MoveChunk* chunks[2] = {chunk1, chunk2};
  for (int32_t k = 0; k < 2; k++) {
    const MoveChunk* c = chunks[k];
    if (c == nullptr) continue;
    appendChunkMsg(k == 0 ? "CHUNK1\n" : "\nCHUNK2\n");
    for (int32_t i = 0; i < 4; i++) {
      snprintf(line, sizeof(line), "stepPos[%d] = (%d, %d, %d, %d)\n", i, c->stepCoords[i][0], c->stepCoords[i][1],
               c->stepCoords[i][2], c->stepCoords[i][3]);
      appendChunkMsg(line);
    }
    snprintf(line, sizeof(line), "stepRelPos = %d, %d, %d\n", c->stepRelation[0], c->stepRelation[1],
             c->stepRelation[2]);
    appendChunkMsg(line);
    snprintf(line, sizeof(line), "numSteps = %d\n", c->numSteps);
    appendChunkMsg(line);
    snprintf(line, sizeof(line), "run = %c\n", c->run != 0 ? 'T' : 'F');
    appendChunkMsg(line);
  }
  writeDebugFile("mvchunk.dbg", ChunkDebugMsg);
  ExceptionGameMsg = ChunkDebugMsg;
}

// MCX.EXE 2.99.7.2601 @ 0x006bc060 ??2MoveChunk@@SAPAXI@Z (MoveChunk::operator_new)
void* MoveChunk::operator new(size_t size) noexcept {
  return systemHeap ? systemHeap->malloc(uint32_t(size)) : std::malloc(size);
}

// MCX.EXE 2.99.7.2601 @ 0x006bc090 ??3MoveChunk@@SAXPAX@Z (MoveChunk::operator_delete)
void MoveChunk::operator delete(void* p) {
  if (systemHeap)
    systemHeap->free(p);
  else
    std::free(p);
}

// MCX.EXE 2.99.7.2601 @ 0x0065b5b0 ?init@MoveChunk@@QAEXXZ (MoveChunk::init)
void MoveChunk::init() {
  stepCoords[0][0] = -1;
  stepCoords[0][1] = -1;
  numSteps = 0;
  run = 0;
  data = 0;
}

namespace {
void setChunkStep(MoveChunk* c, int32_t i, const PathStep& s) {
  c->stepCoords[i][0] = s.tileRow, c->stepCoords[i][1] = s.tileCol;
  c->stepCoords[i][2] = s.cellRow, c->stepCoords[i][3] = s.cellCol;
  if (i == 1)
    c->stepRelation[0] = cellDirToCell(c->stepCoords[0][0], c->stepCoords[0][1], c->stepCoords[0][2],
                                       c->stepCoords[0][3], c->stepCoords[1][0], c->stepCoords[1][1],
                                       c->stepCoords[1][2], c->stepCoords[1][3]);
  else
    c->stepRelation[i - 1] = s.direction;
}

void startAtMover(MoveChunk* c, GameObject* mover) {
  const _ObjectPosition* at = mover->getObjPosition();
  _ObjectPosition none;  // FIX (A): docs/fixes.md (startAtMover).
  if (at == nullptr) at = &none;
  c->stepCoords[0][0] = at->row, c->stepCoords[0][1] = at->col;
  c->stepCoords[0][2] = at->cellRow, c->stepCoords[0][3] = at->cellCol;
  c->stepRelation[0] = c->stepRelation[1] = c->stepRelation[2] = 0;
  c->numSteps = 1;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006bc0c0 ?build@MoveChunk@@QAEXPAVMover@@PAVMovePath@@1@Z (MoveChunk::build)
void MoveChunk::build(GameObject* mover, MovePath* path1, MovePath* path2) {
  startAtMover(this, mover);
  if (path1 != nullptr && path1->numSteps > 0) {
    const int32_t total = path1->numSteps;
    int32_t reachedEnd = 1;
    if (path1->curStep < total) {
      const int32_t cur = path1->curStep;
      const PathStep s = stepOf(path1, cur);
      const bool same = stepCoords[0][0] == s.tileRow && stepCoords[0][1] == s.tileCol &&
                        stepCoords[0][2] == s.cellRow && stepCoords[0][3] == s.cellCol;
      int32_t from = cur, count;
      if (same || cellDirToCell(stepCoords[0][0], stepCoords[0][1], stepCoords[0][2], stepCoords[0][3], s.tileRow,
                                s.tileCol, s.cellRow, s.cellCol) == -2) {
        stepCoords[0][0] = s.tileRow, stepCoords[0][1] = s.tileCol;
        stepCoords[0][2] = s.cellRow, stepCoords[0][3] = s.cellCol;
        from = cur + 1;
      }
      count = total - from;
      reachedEnd = count < 3;
      if (count >= 3) count = 3;
      numSteps = count;
      for (int32_t i = 0; i < numSteps; i++) setChunkStep(this, i + 1, stepOf(path1, from + i));
      numSteps++;
    }
    const bool continues = path2 != nullptr && path1->globalStep > -1 && path2->globalStep == path1->globalStep + 1;
    if (reachedEnd && continues && path2->numStepsWhenNotPaused > 0 && numSteps < 4) {
      int32_t n = 4 - numSteps;
      if (path2->numSteps < n) n = path2->numSteps;
      int32_t i = numSteps;
      for (int32_t k = 0; k < n; k++, i++) {
        Assert(i <= 3, uint32_t(i), " MoveChunk.build: path2 and bad curStep > MOVECHUNK_NUM_STEPS ", nullptr);
        if (i > 3) break;  // FIX (A): docs/fixes.md (MoveChunk::build).
        setChunkStep(this, i, stepOf(path2, k));
      }
      numSteps += n;
      Assert(numSteps <= 4, uint32_t(i), " MoveChunk.build: path2 and bad curStep > MOVECHUNK_NUM_STEPS ", nullptr);
    }
  }
  if (numSteps < 1 || numSteps > 4) startAtMover(this, mover);
  MechWarrior* pilot = mover->getPilot();
  // FIX (A): docs/fixes.md (MoveChunk::build).
  run = pilot != nullptr ? pilot->moveOrders.running : 0;
  if (run != 0 && mover->objectClass == 2) {
    if (const auto* mech = dynamic_cast<const BattleMech*>(mover))
      run = mech->legStatus == 0 ? 1 : 0;  // 0x6bc5cf: +0x8a8
  }
  data = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006bc5f0 ?build@MoveChunk@@QAEXPAVMover@@Vvector_3d@@@Z (MoveChunk::build)
void MoveChunk::build(GameObject* /*mover*/, vector_3d jumpGoal) {
  worldCoordToMapCoord(jumpGoal, stepCoords[0][0], stepCoords[0][1], stepCoords[0][2], stepCoords[0][3]);
  stepRelation[0] = stepRelation[1] = stepRelation[2] = 0;
  numSteps = 1;
  run = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006bc660 ?pack@MoveChunk@@QAEXPAVMover@@@Z (MoveChunk::pack)
// (1)
void MoveChunk::pack(GameObject* mover) {
  uint32_t d = (uint32_t(tileMul(stepCoords[0][1]) + stepCoords[0][3]) << 3) |
               (uint32_t(tileMul(stepCoords[0][0]) + stepCoords[0][2]) << 13) | uint32_t(numSteps * 2 - 2);
  if (run) d |= 1;
  d = (d << 3) | uint32_t(stepRelation[0]);
  d = (d << 3) | uint32_t(stepRelation[1]);
  d = (d << 3) | uint32_t(stepRelation[2]);
  data = d;
  if (numSteps < 1 || numSteps > 4) {
    DebugMoveChunk(mover, this, nullptr);
    char text[0x400];
    snprintf(text, sizeof(text), " MoveChunk.pack: bad numSteps %d (save mvchunk.dbg file) ", numSteps);
    Assert(0, uint32_t(numSteps), text, nullptr);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006bc710 ?unpack@MoveChunk@@QAEXPAVMover@@@Z (MoveChunk::unpack)
void MoveChunk::unpack(GameObject* mover) {
  MoveChunkUnpackErr = 0;
  const uint32_t d = data;
  stepRelation[2] = int32_t(d & 7);
  stepRelation[1] = int32_t((d >> 3) & 7);
  stepRelation[0] = int32_t((d >> 6) & 7);
  run = int32_t((d >> 9) & 1);
  numSteps = int32_t((d >> 10) & 3) + 1;
  const int32_t colCell = int32_t((d >> 12) & 0x3ff);
  stepCoords[0][1] = colCell / 3;
  stepCoords[0][3] = colCell - tileMul(colCell / 3);
  data = d >> 22;
  const int32_t rowCell = int32_t(data & 0x3ff);
  stepCoords[0][0] = rowCell / 3;
  stepCoords[0][2] = rowCell - tileMul(rowCell / 3);
  if (numSteps < 1 || numSteps > 4) {
    MoveChunkUnpackErr = 1;
    return;
  }
  for (int32_t k = 0; k < numSteps - 1; k++) {
    if (k < 0 || k > 2) {
      MoveChunkUnpackErr = 2;
      return;
    }
    const int32_t rel = stepRelation[k];
    if (rel < 0 || rel > 7) {
      MoveChunkUnpackErr = 3;
      return;
    }
    const int32_t* a = adjCellTable[stepCoords[k][2] * 3 + stepCoords[k][3]][rel];
    stepCoords[k + 1][0] = stepCoords[k][0] + a[0];
    stepCoords[k + 1][1] = stepCoords[k][1] + a[1];
    stepCoords[k + 1][2] = a[2];
    stepCoords[k + 1][3] = a[3];
  }
  if (numSteps < 1 || numSteps > 4) {
    DebugMoveChunk(mover, this, nullptr);
    char text[0x400];
    snprintf(text, sizeof(text), " MoveChunk.unpack: bad numSteps %d (save mvchunk.dbg file) ", numSteps);
    Assert(0, uint32_t(numSteps), text, nullptr);
  }
}

namespace {
// FIX (A): docs/fixes.md (chunkWord).
int32_t chunkWord(const MoveChunk* c, int64_t offset) {
  if (offset < 0 || offset + 4 > int64_t(sizeof(MoveChunk))) return 0;
  int32_t w;
  std::memcpy(&w, reinterpret_cast<const uint8_t*>(c) + offset, 4);
  return w;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006bc8d0 ?equalTo@MoveChunk@@QAEHPAVMover@@PAV1@@Z (MoveChunk::equalTo)
int32_t MoveChunk::equalTo(GameObject* mover, MoveChunk* chunk) {
  if (numSteps != chunk->numSteps || run != chunk->run) {
    DebugMoveChunk(mover, this, chunk);
    return 0;
  }
  for (int32_t i = 0; i < numSteps; i++)
    for (int32_t j = 0; j < 4; j++)
      if (chunkWord(this, i * 16 + j * 4) != chunkWord(chunk, i * 16 + j * 4)) {
        DebugMoveChunk(mover, this, chunk);
        return 0;
      }
  for (int32_t i = 0; i < numSteps - 1; i++)
    if (chunkWord(this, 0x40 + i * 4) != chunkWord(chunk, 0x40 + i * 4)) {
      DebugMoveChunk(mover, this, chunk);
      return 0;
    }
  return 1;
}


// MCX.EXE 2.99.7.2601 @ 0x006bc9b0 ??2MovePath@@SAPAXI@Z (MovePath::operator_new)
void* MovePath::operator new(size_t size) noexcept {
  return systemHeap ? systemHeap->malloc(uint32_t(size)) : std::malloc(size);
}

// MCX.EXE 2.99.7.2601 @ 0x006bc9e0 ??3MovePath@@SAXPAX@Z (MovePath::operator_delete)
void MovePath::operator delete(void* p) {
  if (systemHeap)
    systemHeap->free(p);
  else
    std::free(p);
}

// MCX.EXE 2.99.7.2601 @ 0x006bca10 ?init@MovePath@@QAEJJ@Z (MovePath::init)
int32_t MovePath::init(int32_t steps) {
  numSteps = steps;
  numStepsWhenNotPaused = steps;
  if (MaxMovePathSteps < steps) {
    MaxMovePathSteps = steps;
    return steps;
  }
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006bca40 ?clear@MovePath@@QAEXXZ (MovePath::clear)
void MovePath::clear() {
  if (numSteps > 0) unmark();
  goal = vector_3d{0.0f, 0.0f, 0.0f};
  numSteps = 0;
  numStepsWhenNotPaused = 0;
  curStep = 0;
  cost = 0;
  marked = 0;
  globalStep = -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006bca80 ?destroy@MovePath@@QAEXXZ (MovePath::destroy)
void MovePath::destroy() { numSteps = 0; }

// MCX.EXE 2.99.7.2601 @ 0x006bca90 ?getDistanceLeft@MovePath@@QAEMVvector_3d@@J@Z (MovePath::getDistanceLeft)
// Returned as st0 holds it.
double MovePath::getDistanceLeft(vector_3d position, int32_t step) {
  if (step == -1) step = curStep;
  const PathStep s = stepOf(this, step);
  const double a = double(position.x) - double(s.destination.x);
  const double b = double(position.y) - double(s.destination.y);
  const float c = float(double(position.z) - double(s.destination.z));
  const double len = std::sqrt((b * b + double(c) * c) + a * a);
  return len * double(metersPerWorldUnit) + double(s.distanceToGoal);
}

namespace {
// FIX (A): docs/fixes.md (pathCount).
uint8_t* pathCount(const PathStep& s) {
  if (GameMap == nullptr || GameMap->pathMap == nullptr) return nullptr;
  const int64_t i = int64_t(GameMap->width) * s.tileRow + s.tileCol;
  return i >= 0 && i < int64_t(GameMap->width) * GameMap->height ? &GameMap->pathMap[i] : nullptr;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006bcaf0 ?mark@MovePath@@QAEXXZ (MovePath::mark)
void MovePath::mark() {
  if (marked) return;
  for (int32_t i = 0; i < numSteps; i++) {
    if (uint8_t* p = pathCount(stepOf(this, i))) ++*p;
    Assert(1, 0, " Negative pathMap Count ", nullptr);
  }
  marked = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006bcb70 ?unmark@MovePath@@QAEXXZ (MovePath::unmark)
void MovePath::unmark() {
  if (!marked) return;
  for (int32_t i = 0; i < numSteps; i++) {
    if (uint8_t* p = pathCount(stepOf(this, i))) --*p;
    Assert(1, 0, " Negative pathMap Count ", nullptr);
  }
  marked = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006bcbf0 ?lock@MovePath@@QAEXJJK@Z (MovePath::lock)
void MovePath::lock(int32_t start, int32_t range, uint32_t setting) {
  const int32_t end = runEnd(this, start, range);
  for (int32_t i = start; i < end; i++) {
    const PathStep s = stepOf(this, i);
    MapTile* t = stepCell(s);
    if (t == nullptr) continue;  // FIX (A): docs/fixes.md (MovePath::lock).
    const uint32_t k = uint32_t(s.cellRow * 3 + s.cellCol);
    t->word1 = (setting << ((k + 15) & 31)) | (t->word1 & ~(0x8000u << (k & 31)));
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006bcc90 ?isLocked@MovePath@@QAEHJJPAH@Z (MovePath::isLocked)
int32_t MovePath::isLocked(int32_t start, int32_t range, int32_t* reachedEnd) {
  if (start == -1) start = curStep;
  int32_t end = start + range;
  if (reachedEnd) *reachedEnd = 0;
  if (end >= numStepsWhenNotPaused) {
    if (reachedEnd) *reachedEnd = 1;
    end = numStepsWhenNotPaused;
  }
  for (int32_t i = start; i < end; i++) {
    const PathStep s = stepOf(this, i);
    const MapTile* t = stepCell(s);
    const uint32_t k = uint32_t(s.cellRow * 3 + s.cellCol);
    if ((((t ? t->word1 : 0) & (0x8000u << (k & 31))) >> ((k + 15) & 31)) != 0) return 1;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006bcd40 ?isBlocked@MovePath@@QAEHJJPAH@Z (MovePath::isBlocked)
int32_t MovePath::isBlocked(int32_t start, int32_t range, int32_t* reachedEnd) {
  if (start == -1) start = curStep;
  int32_t end = start + range;
  if (reachedEnd) *reachedEnd = 0;
  if (end >= numStepsWhenNotPaused) {
    if (reachedEnd) *reachedEnd = 1;
    end = numStepsWhenNotPaused;
  }
  for (int32_t i = start; i < end; i++) {
    const PathStep s = stepOf(this, i);
    const MapTile* t = stepCell(s);
    if (passableBit(t ? t->word0 : 0, s.cellRow, s.cellCol) == 0) return 1;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006bce00 ?crossesBridge@MovePath@@QAEJJJ@Z (MovePath::crossesBridge)
int32_t MovePath::crossesBridge(int32_t start, int32_t range) {
  const int32_t end = runEnd(this, start, range);
  for (int32_t i = start; i < end; i++) {
    const PathStep s = stepOf(this, i);
    const MapTile* t = stepCell(s);
    if (!isBridge((t ? t->word1 : 0) & 0x7f)) continue;
    GlobalMap* g = GlobalMoveMap;
    if (g == nullptr) return -1;  // FIX (A): docs/fixes.md (MovePath::crossesBridge).
    const int64_t at = int64_t(g->width) * s.tileRow + s.tileCol;
    // FIX (A): docs/fixes.md (MovePath::crossesBridge).
    if (at < 0 || at >= int64_t(g->width) * g->height) return -1;
    if (g->areaMapSmall) {
      const int32_t area = g->areaMapSmall[at];
      return area != 0xff ? area : -1;
    }
    if (g->areaMap == nullptr) return -1;
    const int32_t area = g->areaMap[at];
    return area >= 0 ? area : -1;
  }
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006bcee0 ?crossesTile@MovePath@@QAEJJJJJ@Z (MovePath::crossesTile)
int32_t MovePath::crossesTile(int32_t start, int32_t range, int32_t tileRow, int32_t tileCol) {
  const int32_t end = runEnd(this, start, range);
  for (int32_t i = start; i < end; i++) {
    const PathStep s = stepOf(this, i);
    if (s.tileRow == tileRow && s.tileCol == tileCol) return i;
  }
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006bcf40 ?crossesClosedClanGate@MovePath@@QAEJJJ@Z (MovePath::crossesClosedClanGate)
int32_t MovePath::crossesClosedClanGate(int32_t /*start*/, int32_t /*range*/) { return -1; }

// MCX.EXE 2.99.7.2601 @ 0x006bcf50 ?crossesClosedISGate@MovePath@@QAEJJJ@Z (MovePath::crossesClosedISGate)
int32_t MovePath::crossesClosedISGate(int32_t /*start*/, int32_t /*range*/) { return -1; }

// MCX.EXE 2.99.7.2601 @ 0x006bcf60 ?crossesClosedGate@MovePath@@QAEJJJ@Z (MovePath::crossesClosedGate)
int32_t MovePath::crossesClosedGate(int32_t start, int32_t range) {
  const int32_t end = runEnd(this, start, range);
  for (int32_t i = start; i < end; i++) {
    const MapTile* t = stepCell(stepOf(this, i));
    if (isClosedGate((t ? t->word1 : 0) & 0x7f)) return i;
  }
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006bcfd0 ?setMoveChunk@MovePath@@QAEXPAVMoveChunk@@@Z (MovePath::setMoveChunk)
void MovePath::setMoveChunk(MoveChunk* chunk) {
  const int32_t n = chunk->numSteps;
  for (int32_t i = 0; i < n; i++) {
    PathStep s = stepOf(this, i);
    s.tileRow = int16_t(chunkWord(chunk, i * 16));
    s.tileCol = int16_t(chunkWord(chunk, i * 16 + 4));
    s.cellRow = int16_t(chunkWord(chunk, i * 16 + 8));
    s.cellCol = int16_t(chunkWord(chunk, i * 16 + 12));
    s.destination.x = float(double(entry(cellToWorldCoord, 3, s.cellCol)) +
                            double(entry(tileColToWorldCoord, MAX_MAP_TILES, s.tileCol)) + double(HalfMapCell));
    s.destination.y = float(double(entry(tileRowToWorldCoord, MAX_MAP_TILES, s.tileRow)) -
                            double(entry(cellToWorldCoord, 3, s.cellRow)) - double(HalfMapCell));
    s.distanceToGoal = 0.0f;
    s.destination.z = 0.0f;
    s.direction = 0;
    if (i < MAX_STEPS_PER_MOVEPATH) stepList[i] = s;  // FIX (A): docs/fixes.md (MovePath::setMoveChunk).
  }
  numStepsWhenNotPaused = n;
  numSteps = n;
  curStep = 0;
  const PathStep last = stepOf(this, n - 1);
  goal = last.destination;
  target = vector_3d{0.0f, 0.0f, 0.0f};
  marked = 0;
  cost = -1;
  globalStep = -1;
}

// MCX.EXE 2.99.7.2601 @ 0x006bd0d0 ?getMoveChunk@MovePath@@QAEXPAVMoveChunk@@JJH@Z (MovePath::getMoveChunk)
void MovePath::getMoveChunk(MoveChunk* /*chunk*/, int32_t /*start*/, int32_t /*range*/, int32_t /*run*/) {}

// MCX.EXE 2.99.7.2601 @ 0x006c39b0 ?setDestination@MovePath@@QAEXJVvector_3d@@@Z (MovePath::setDestination)
void MovePath::setDestination(int32_t step, vector_3d destination) {
  const int64_t at = 0x34 + int64_t(step) * 0x1c;
  // FIX (A): docs/fixes.md (MovePath::setDestination).
  if (at >= 0 && at + 12 <= int64_t(sizeof(MovePath)))
    std::memcpy(reinterpret_cast<uint8_t*>(this) + at, &destination, 12);
}


// MCX.EXE 2.99.7.2601 @ 0x006bd0e0 ??2MovePathManager@@SAPAXI@Z (MovePathManager::operator_new)
void* MovePathManager::operator new(size_t size) noexcept { return heapObjectNew(systemHeap, size, 0x2a3c); }

// MCX.EXE 2.99.7.2601 @ 0x006bd100 ??3MovePathManager@@SAXPAX@Z (MovePathManager::operator_delete)
void MovePathManager::operator delete(void* p) { heapObjectDelete(systemHeap, p); }

// MCX.EXE 2.99.7.2601 @ 0x006bd120 ?init@MovePathManager@@QAEJXZ (MovePathManager::init)
int32_t MovePathManager::init() {
  if (systemHeap) {
    const uint8_t* block = systemHeap->at(heapObjectAddress(systemHeap, this));
    for (int32_t i = 0; i < MAX_PATH_REQUESTS; i++) {
      const uint8_t* r = block + i * 0x24;
      std::memcpy(&pool[i].priority, r, 4);
      std::memcpy(&pool[i].field10, r + 0x10, 4);
      std::memcpy(&pool[i].field14, r + 0x14, 4);
      std::memcpy(&pool[i].initPos, r + 0x18, 4);
    }
  }
  for (int32_t i = 0; i < MAX_PATH_REQUESTS; i++) {
    pool[i].pilot = nullptr;
    pool[i].pilotBlock = 0;
    pool[i].selectionIndex = 0;
    pool[i].moveParams = 0;
    pool[i].prev = i > 0 ? &pool[i - 1] : nullptr;
    pool[i].next = i < MAX_PATH_REQUESTS - 1 ? &pool[i + 1] : nullptr;
  }
  queueFront = nullptr;
  queueEnd = nullptr;
  NumPathsInQueue = 0;
  freeList = &pool[0];
  storeManager(this);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006bd180 ?destroy@MovePathManager@@QAEXXZ (MovePathManager::destroy)
void MovePathManager::destroy() {}

// MCX.EXE 2.99.7.2601 @ 0x006bd190 ?remove@MovePathManager@@QAEXPAU_PathQueueRec@@@Z (MovePathManager::remove)
void MovePathManager::remove(_PathQueueRec* rec) {
  _PathQueueRec* prev = rec->prev;
  _PathQueueRec* next = rec->next;
  if (prev)
    prev->next = next;
  else
    queueFront = next;
  if (next)
    next->prev = prev;
  else
    queueEnd = prev;
  rec->prev = nullptr;
  rec->next = freeList;
  freeList = rec;
  NumPathsInQueue--;
  storeManager(this);
}

// MCX.EXE 2.99.7.2601 @ 0x006bd1f0 ?remove@MovePathManager@@QAEPAU_PathQueueRec@@PAVMechWarrior@@@Z (MovePathManager::remove)
_PathQueueRec* MovePathManager::remove(MechWarrior* pilot) {
  _PathQueueRec* rec = pilot->queuedRequest;
  if (rec == nullptr) return nullptr;
  remove(rec);
  pilot->queuedRequest = nullptr;
  return rec;
}

// MCX.EXE 2.99.7.2601 @ 0x006bd230 ?request@MovePathManager@@QAEXPAVMechWarrior@@JKMJ@Z (MovePathManager::request)
void MovePathManager::request(MechWarrior* pilot, int32_t selectionIndex, uint32_t moveParams, float priority,
                              int32_t initPos) {
  remove(pilot);
  _PathQueueRec* rec = freeList;
  if (rec == nullptr) {
    Fatal(0, " Too many pilots calcing paths ", nullptr);
    return;  // FIX (A): docs/fixes.md (MovePathManager::request).
  }
  freeList = rec->next;
  if (freeList) freeList->prev = nullptr;
  rec->selectionIndex = selectionIndex;
  rec->initPos = initPos;
  rec->priority = priority;
  rec->pilot = pilot;
  rec->pilotBlock = blockAddress(pilot);
  rec->moveParams = moveParams;
  if (queueEnd == nullptr) {
    rec->prev = nullptr;
    rec->next = nullptr;
    queueEnd = rec;
    queueFront = rec;
  } else {
    _PathQueueRec* last = nullptr;
    _PathQueueRec* node = queueEnd;
    while (node != nullptr && !(node->priority > priority)) {  // 0x6bd298: test ah,0x41
      last = node;
      node = node->prev;
    }
    if (node != nullptr) {
      rec->prev = node;
      rec->next = node->next;
      node->next = rec;
      if (rec->next)
        rec->next->prev = rec;
      else
        queueEnd = rec;
    } else {
      rec->prev = nullptr;
      rec->next = last;
      last->prev = rec;
      queueFront = rec;
    }
  }
  pilot->queuedRequest = rec;
  NumPathsInQueue++;
  storeManager(this);
}

// MCX.EXE 2.99.7.2601 @ 0x006bd310 ?calcPath@MovePathManager@@QAEXXZ (MovePathManager::calcPath)
void MovePathManager::calcPath() {
  _PathQueueRec* rec = queueFront;
  if (rec == nullptr) return;
  remove(rec);
  MechWarrior* pilot = rec->pilot;
  pilot->queuedRequest = nullptr;
  if (pilot->vehicle != nullptr) pilot->calcMovePath(rec->selectionIndex, rec->moveParams, rec->initPos);
}

// MCX.EXE 2.99.7.2601 @ 0x006bd350 ?update@MovePathManager@@QAEXXZ (MovePathManager::update)
void MovePathManager::update() {
  for (int32_t i = 0; i < 5 && queueFront != nullptr; i++) calcPath();
}

// MCX.EXE 2.99.7.2601 @ 0x006bdf80 ?isLRBlocked@@YAHPAU_MapTile@@@Z (isLRBlocked)
int32_t isLRBlocked(MapTile* tile) {
  const uint32_t w = tile->word0;
  bool b[9];
  for (int32_t k = 0; k < 9; k++) b[k] = ((~w >> (14 + 2 * k)) & 1) != 0;
  return (b[0] && b[1] && b[2]) || (b[3] && b[4] && b[5]) || (b[6] && b[7] && b[8]) || (b[0] && b[3] && b[6]) ||
         (b[1] && b[4] && b[7]) || (b[2] && b[5] && b[8]);
}

// MCX.EXE 2.99.7.2601 @ 0x006c1470 ?cellFacing@@YAJPAVGameObject@@@Z (cellFacing)
int32_t cellFacing(GameObject* object) {
  if (object == nullptr) return 0;
  vector_3d p = object->getPosition();
  p.y = float(double(p.y) + 50.0);
  const float f = object->relFacingTo(p, -1);
  if (f < -157.5f) return 4;
  if (f < -112.5f) return 3;
  if (f < -67.5f) return 2;
  if (f < -22.5f) return 1;
  if (f < 22.5f) return 0;
  if (f < 67.5f) return 7;
  if (f < 112.5f) return 6;
  if (f < 157.5f) return 5;
  return 4;
}


static_assert(sizeof(MoveMapNode) == 0x18, "a MoveMap node is the original's");

GameObject* RamObject = nullptr;
int32_t ClearBridgeTiles = 0;
int32_t JumpOnBlocked = 0;
int32_t FindingEscapePath = 0;
int32_t DebugMovePathType = 0;
int32_t GoalIsDoor = 0;
int32_t MaxHPrime = 1000;
const int32_t cellShift[NUM_CELL_OFFSETS][2] = {
    {-1, 0}, {-1, 1}, {0, 1}, {1, 1}, {1, 0}, {1, -1}, {0, -1}, {-1, -1},
    {-2, 0}, {-2, 2}, {0, 2}, {2, 2}, {2, 0}, {2, -2}, {0, -2}, {-2, -2},
    {-3, 0}, {-3, 3}, {0, 3}, {3, 3}, {3, 0}, {3, -3}, {0, -3}, {-3, -3},
    {-3, 2}, {-2, 3}, {2, 3}, {3, 2}, {3, -2}, {2, -3}, {-2, -3}, {-3, -2},
    {-4, 0}, {-4, 4}, {0, 4}, {4, 4}, {4, 0}, {4, -4}, {0, -4}, {-4, -4},
    {-5, 0}, {-5, 5}, {0, 5}, {5, 5}, {5, 0}, {5, -5}, {0, -5}, {-5, -5},
    {-6, 0}, {-6, 6}, {0, 6}, {6, 6}, {6, 0}, {6, -6}, {0, -6}, {-6, -6},
    {-7, 0}, {-7, 7}, {0, 7}, {7, 7}, {7, 0}, {7, -7}, {0, -7}, {-7, -7},
    {-8, 0}, {-8, 8}, {0, 8}, {8, 8}, {8, 0}, {8, -8}, {0, -8}, {-8, -8},
    {-9, 0}, {-9, 9}, {0, 9}, {9, 9}, {9, 0}, {9, -9}, {0, -9}, {-9, -9},
    {-10, 0}, {-10, 10}, {0, 10}, {10, 10}, {10, 0}, {10, -10}, {0, -10}, {-10, -10},
    {-11, 0}, {-11, 11}, {0, 11}, {11, 11}, {11, 0}, {11, -11}, {0, -11}, {-11, -11},
    {-12, 0}, {-12, 12}, {0, 12}, {12, 12}, {12, 0}, {12, -12}, {0, -12}, {-12, -12}};
const int8_t reverseShift[NUM_CELL_OFFSETS] = {
    4,  5,  6,  7,  0,  1,  2,  3,  12, 13, 14, 15, 8,  9,  10, 11, 20, 21, 22, 23, 16, 17, 18, 19, 28, 29,  30,
    31, 24, 25, 26, 27, 36, 37, 38, 39, 32, 33, 34, 35, 44, 45, 46, 47, 40, 41, 42, 43, 52, 53, 54, 55, 48,  49,
    50, 51, 60, 61, 62, 63, 56, 57, 58, 59, 68, 69, 70, 71, 64, 65, 66, 67, 76, 77, 78, 79, 72, 73, 74, 75,  84,
    85, 86, 87, 80, 81, 82, 83, 92, 93, 94, 95, 88, 89, 90, 91, 100, 101, 102, 103, 96, 97, 98, 99};
const int32_t IsDiagonalStep[NUM_CELL_OFFSETS] = {0, 1, 0, 1, 0, 1, 0, 1};
const int32_t StepAdjDir[9] = {-1, 0, 2, 2, 4, 4, 6, 6, 0};
const int32_t adjClippedCell[8][2] = {{0, 0}, {0, 2}, {2, 2}, {2, 4}, {4, 4}, {4, 6}, {6, 6}, {6, 0}};  // 0x00790c10
const int32_t adjTile[4][2] = {{-1, 0}, {0, 1}, {1, 0}, {0, -1}};
float cellShiftDistance[NUM_CELL_OFFSETS];
char doorCellState[0x400];

namespace {
int32_t PathDistancesSet = 0;    // 0x00808024
int32_t EscapeDistancesSet = 0;  // 0x00808028

const int32_t BridgeWeights[12] = {0x14e, 0x151, 0x154, 0x160, 0x163, 0x166, 0x1f0, 0x1f3, 0x1f6, 0x202, 0x205, 0x208};

const vector_3d NoPosition = {-999999.0f, -999999.0f, -999999.0f};

int32_t wrapAdd(int32_t a, int32_t b) { return int32_t(uint32_t(a) + uint32_t(b)); }
int32_t wrapMul(int32_t a, int32_t b) { return int32_t(uint32_t(a) * uint32_t(b)); }
int32_t cellDistance(int32_t a, int32_t b) { return a < b ? wrapAdd(b, -a) : wrapAdd(a, -b); }

// FIX (A): docs/fixes.md (cellDistance).
MoveMapNode OutsideNode;

MoveMapNode* nodeAt(MoveMap* m, int64_t i) {
  if (m->map != nullptr && i >= 0 && i < m->numNodes) return &m->map[i];
  OutsideNode = MoveMapNode{10000, -1, 0, 0, -1, 0};
  return &OutsideNode;
}

void addCost(MoveMapNode* n, int32_t add) {
  const int32_t v = wrapAdd(n->cost, add);
  n->cost = v < 1 ? 1 : v;
}

// FIX (A): docs/fixes.md (weightAt).
int32_t weightAt(const int32_t* weights, int64_t i) {
  const uintptr_t p = reinterpret_cast<uintptr_t>(weights);
  const uintptr_t lo = reinterpret_cast<uintptr_t>(OverlayWeightTable);
  const uintptr_t hi = reinterpret_cast<uintptr_t>(OverlayWeightTable + 5 * 0x2a3);
  if (weights == nullptr) return 0;
  if (p < lo || p >= hi) return weights[i];
  const int64_t at = int64_t((p - lo) / 4) + i;
  return at >= 0 && at < 5 * 0x2a3 ? OverlayWeightTable[at] : 0;
}
void addWeight(int32_t* weights, int32_t i, int32_t add) {
  const uintptr_t p = reinterpret_cast<uintptr_t>(weights);
  const uintptr_t lo = reinterpret_cast<uintptr_t>(OverlayWeightTable);
  const uintptr_t hi = reinterpret_cast<uintptr_t>(OverlayWeightTable + 5 * 0x2a3);
  if (weights == nullptr) return;
  if (p < lo || p >= hi) {
    weights[i] = wrapAdd(weights[i], add);
    return;
  }
  const int64_t at = int64_t((p - lo) / 4) + i;
  if (at >= 0 && at < 5 * 0x2a3) OverlayWeightTable[at] = wrapAdd(OverlayWeightTable[at], add);
}

void shiftBridgeWeights(MoveMap* m, int32_t add) {
  for (int32_t w : BridgeWeights) addWeight(m->overlayWeightTable, w, add);
}

uint32_t weightsAddress(const int32_t* weights) {
  const uintptr_t p = reinterpret_cast<uintptr_t>(weights);
  const uintptr_t lo = reinterpret_cast<uintptr_t>(OverlayWeightTable);
  if (weights == nullptr) return 0;
  if (p >= lo && p < reinterpret_cast<uintptr_t>(OverlayWeightTable + 5 * 0x2a3)) return 0x00804728u + uint32_t(p - lo);
  const auto* b = reinterpret_cast<const uint8_t*>(weights);
  if (systemHeap && systemHeap->heap && b >= systemHeap->heap && b < systemHeap->heap + systemHeap->tSize())
    return systemHeap->addressOf(weights);
  return 0;
}

uint32_t floatBits(float f) {
  uint32_t w;
  std::memcpy(&w, &f, 4);
  return w;
}

void storeMoveMap(const MoveMap* m) {
  const uint32_t w[34] = {uint32_t(m->ULr), uint32_t(m->ULc), uint32_t(m->cellULr), uint32_t(m->cellULc),
                          uint32_t(m->maxWidth), uint32_t(m->maxHeight), uint32_t(m->maxCellWidth),
                          uint32_t(m->maxCellHeight), uint32_t(m->width), uint32_t(m->height),
                          uint32_t(m->cellWidth), uint32_t(m->cellHeight),
                          m->map && systemHeap ? systemHeap->addressOf(m->map) : 0,
                          floatBits(m->start.x), floatBits(m->start.y), floatBits(m->start.z),
                          uint32_t(m->startR), uint32_t(m->startC),
                          floatBits(m->goal.x), floatBits(m->goal.y), floatBits(m->goal.z),
                          uint32_t(m->goalR), uint32_t(m->goalC), uint32_t(m->door), uint32_t(m->areaSide),
                          uint32_t(m->doorDirection),
                          floatBits(m->target.x), floatBits(m->target.y), floatBits(m->target.z),
                          uint32_t(m->clearCost), uint32_t(m->jumpCost), uint32_t(m->numOffsets),
                          floatBits(m->calcTime), weightsAddress(m->overlayWeightTable)};
  storeWords(m, w, 34);
}

// FIX (A): docs/fixes.md (mapPos).
void mapPos(vector_3d pos, int32_t& tileRow, int32_t& tileCol, int32_t& cellRow, int32_t& cellCol) {
  tileRow = tileCol = cellRow = cellCol = 0;
  if (GameMap) GameMap->worldToMapPos(pos, tileRow, tileCol, cellRow, cellCol);
}

// FIX (A): docs/fixes.md (movingAlignment).
int32_t movingAlignment() { return MovingObject ? MovingObject->getAlignment() : 0; }

// FIX (A): docs/fixes.md (movingIsVehicle).
bool movingIsVehicle() { return MovingObject != nullptr && MovingObject->objectClass == 3; }

bool countsAsMover(GameObject* m) {
  return m->objectClass != 4 && m != MovingObject && m != RamObject && m->isDisabled() == 0;
}

}  // namespace

int32_t areaAt(int32_t row, int32_t col) {
  const GlobalMap* g = GlobalMoveMap;
  if (g == nullptr) return -1;
  const int64_t i = int64_t(g->width) * row + col;
  if (i < 0 || i >= int64_t(g->width) * g->height) return -1;
  if (g->areaMapSmall) return g->areaMapSmall[i] == 0xff ? -1 : g->areaMapSmall[i];
  if (g->areaMap == nullptr) return -1;
  return g->areaMap[i] < 0 ? -1 : g->areaMap[i];
}

namespace {

struct DoorRecord {
  int16_t row = 0;        // +0x00
  int16_t col = 0;        // +0x02
  uint8_t cellRow = 0;    // +0x04
  uint8_t cellCol = 0;    // +0x05
  int8_t length = 0;      // +0x06
  int16_t area = 0;       // +0x0d
  int8_t direction = 0;   // +0x13
};
// FIX (A): docs/fixes.md (doorAt).
DoorRecord doorAt(int32_t door) {
  DoorRecord d;
  const GlobalMap* g = GlobalMoveMap;
  if (g == nullptr || g->doors == nullptr || door < 0 || door >= g->numDoors) return d;
  const uint8_t* p = reinterpret_cast<const uint8_t*>(g->doors) + int64_t(door) * 0x3b;
  std::memcpy(&d.row, p, 2);
  std::memcpy(&d.col, p + 2, 2);
  d.cellRow = p[4];
  d.cellCol = p[5];
  d.length = int8_t(p[6]);
  std::memcpy(&d.area, p + 0xd, 2);
  d.direction = int8_t(p[0x13]);
  return d;
}

int32_t stepCost(const MoveMap* m, int32_t i, int32_t cost) {
  if (i < 8) return IsDiagonalStep[i] ? wrapAdd(cost, cost / 2) : cost;
  return JumpOnBlocked ? m->jumpCost : wrapAdd(cost, m->jumpCost);
}

// FIX (A): docs/fixes.md (offsetsTried).
int32_t offsetsTried(const MoveMap* m) { return m->numOffsets < NUM_CELL_OFFSETS ? m->numOffsets : NUM_CELL_OFFSETS; }

bool stepOpen(MoveMap* m, int32_t row, int32_t col, int32_t i) {
  return !IsDiagonalStep[i] || m->adjacentCellOpen(row, col, StepAdjDir[i]) ||
         m->adjacentCellOpen(row, col, StepAdjDir[i + 1]);
}

// FIX (A): docs/fixes.md (stepOpen).
PathStep OutsideStep;
PathStep* stepAt(MovePath* path, int32_t i) {
  if (i >= 0 && i < MAX_STEPS_PER_MOVEPATH) return &path->stepList[i];
  OutsideStep = PathStep{};
  return &OutsideStep;
}

}  // namespace

float cellX(int32_t col) {
  return float((double(col) + 0.5) * double(MetersPerCell) - double(Terrain::metersMapSide) * 0.5);
}
float cellY(int32_t row) {
  return float((double(Terrain::metersMapSide) * 0.5 - double(row) * double(MetersPerCell)) -
               double(MetersPerCell) * 0.5);
}

namespace {

void setStepCell(PathStep* s, int32_t row, int32_t col) {
  const int16_t tileRow = int16_t(row / 3);
  const int16_t tileCol = int16_t(col / 3);
  s->tileRow = tileRow;
  s->tileCol = tileCol;
  s->cellRow = int16_t(int16_t(row) - tileRow * 3);
  s->cellCol = int16_t(int16_t(col) - tileCol * 3);
}

int32_t findPath(MoveMap* m, MovePath* path, vector_3d* goalWorldPos, int32_t* cellReached, bool escape) {
  if (escape) {
    MaxHPrime = 500;
  } else {
    if (m->goalR < 0 || m->goalR >= m->cellHeight || m->goalC < 0 || m->goalC >= m->cellWidth) {
      // FIX (A): docs/fixes.md (findPath).
      char text[256];
      const double y = (double(Terrain::metersMapSide) * 0.5 - double(m->goalR) * double(MetersPerCell)) -
                       double(MetersPerCell) * 0.5;
      snprintf(text, sizeof text, " Bad Move Goal: %d [%d(%d), %d(%d)], (%s, %s, %s)", DebugMovePathType,
               m->goalR, m->cellHeight, m->goalC, m->cellWidth, crtFixed(double(cellX(m->goalC)), 2).c_str(),
               crtFixed(y, 2).c_str(), crtFixed(0.0, 2).c_str());
      Fatal(0, text, nullptr);
    }
    const int32_t distance = wrapAdd(cellDistance(m->goalR, m->startR), cellDistance(m->goalC, m->startC));
    MaxHPrime = int16_t(crt_ftol(std::floor(double(distance) * 2.5)));
    if (MaxHPrime < 500) MaxHPrime = 500;
  }
  if (openList == nullptr) {
    openList = new PriorityQueue;
    openList->pqList = nullptr;
    openList->numItems = 0;
    openList->init(5000, -2000000);
  }
  MoveMapNode* start = m->node(m->startR, m->startC);
  start->g = 0;
  const int32_t startH =
      escape ? 10 : wrapAdd(cellDistance(m->goalR, m->startR), cellDistance(m->goalC, m->startC));
  start->hPrime = startH;
  start->fPrime = startH;
  PQNode item = {startH, wrapAdd(m->startC, wrapMul(m->startR, 1000)), {m->startR, m->startC}};
  openList->numItems = 0;
  if (openList->insert(item) != 0) Fatal(0, "PathFind OPEN overflow", nullptr);
  start->flags |= 1;

  int32_t row = -1;
  int32_t col = -1;
  bool found = false;
  char text[256];
  while (openList->numItems != 0) {
    openList->remove(item);
    row = item.data[0];
    col = item.data[1];
    MoveMapNode* n = m->node(row, col);
    const int32_t parentG = n->g;
    const uint32_t flags = n->flags;
    n->flags = (flags & ~1u) | 2;
    if (flags & 8) {
      found = true;
      break;
    }
    for (int32_t i = 0; i < offsetsTried(m); i++) {
      if (!stepOpen(m, row, col, i)) continue;
      const int32_t r2 = row + cellShift[i][0];
      const int32_t c2 = col + cellShift[i][1];
      if (r2 < 0 || r2 >= m->cellHeight || c2 < 0 || c2 >= m->cellWidth) continue;
      MoveMapNode* nb = m->node(r2, c2);
      if (nb->cost >= 10000) continue;
      if (nb->hPrime == -1)
        nb->hPrime = escape ? 10 : wrapAdd(cellDistance(r2, m->goalR), cellDistance(c2, m->goalC));
      if (nb->hPrime >= MaxHPrime) continue;
      const int32_t dir = reverseShift[i];
      const int32_t cost = stepCost(m, i, nb->cost);
      Assert(cost > 0, 0, " MoveMap.propogateCost: bad cost 3", nullptr);
      const int32_t newG = wrapAdd(cost, parentG);
      const int32_t id = wrapAdd(c2, wrapMul(r2, 1000));
      if (nb->flags & 1) {
        if (newG < nb->g) {
          nb->parent = dir;
          nb->g = newG;
          nb->fPrime = wrapAdd(nb->hPrime, newG);
          if (const int32_t at = openList->find(id)) {
            openList->change(at, nb->fPrime);
          } else {
            snprintf(text, sizeof text,
                     escape ? "MoveMap.calcEscapePath: Cannot find movemap node [%d, %d, %d, %d] for change\n"
                            : "MoveMap.calcPath: Cannot find movemap node [%d, %d, %d, %d] for change\n",
                     r2, c2, id, i);
            DebugOpenList(text);
          }
        }
      } else if (nb->flags & 2) {
        if (newG < nb->g) {
          nb->parent = dir;
          Assert(cost > 0, 0, " MoveMap.propogateCost: bad cost ", nullptr);
          if (parentG < 0) Fatal(0, "Negative g-cost in MoveMap", nullptr);
          if (newG < nb->g) {
            nb->g = newG;
            nb->cost = cost;
            nb->fPrime = wrapAdd(nb->hPrime, newG);
            if ((nb->flags & 1) == 0) {
              for (int32_t j = 0; j < offsetsTried(m); j++) {
                if (!stepOpen(m, r2, c2, j)) continue;
                const int32_t r3 = r2 + cellShift[j][0];
                const int32_t c3 = c2 + cellShift[j][1];
                if (r3 < 0 || r3 >= m->cellHeight || c3 < 0 || c3 >= m->cellWidth) continue;
                MoveMapNode* next = m->node(r3, c3);
                if (next->cost >= 10000 || next->hPrime == -1 || next->hPrime >= MaxHPrime) continue;
                const int32_t dir3 = reverseShift[j];
                Assert(next->cost > 0, 0, " MoveMap.propogateCost: bad cost 1", nullptr);
                const int32_t cost3 = stepCost(m, j, next->cost);
                if (dir3 != next->parent) {
                  if (next->g <= wrapAdd(nb->g, cost3)) continue;
                  next->parent = dir3;
                }
                m->propogateCost(r3, c3, cost3, nb->g);
              }
            } else if (const int32_t at = openList->find(id)) {
              openList->change(at, nb->fPrime);
            } else {
              snprintf(text, sizeof text,
                       "MoveMap.propogateCost: Cannot find movemap node [%d, %d, %d] for change\n", r2, c2, id);
              DebugOpenList(text);
            }
          }
        }
      } else {
        nb->parent = dir;
        nb->g = newG;
        nb->fPrime = wrapAdd(newG, nb->hPrime);
        PQNode next = {nb->fPrime, id, {r2, c2}};
        if (openList->insert(next) != 0) Fatal(0, "PathFind OPEN overflow", nullptr);
        nb->flags |= 1;
      }
    }
  }

  if (ClearBridgeTiles) shiftBridgeWeights(m, 10000);
  if (!found) return 0;

  // FIX (A): docs/fixes.md (findPath).
  int32_t ignored[2];
  if (cellReached == nullptr) cellReached = ignored;
  cellReached[0] = row;
  cellReached[1] = col;
  int32_t numSteps = 0;
  for (int32_t r = row, c = col; r != m->startR || c != m->startC;) {
    const int32_t parent = m->node(r, c)->parent;
    numSteps++;
    // FIX (A): docs/fixes.md (findPath).
    if (parent < 0 || parent >= NUM_CELL_OFFSETS) break;
    r += cellShift[parent][0];
    c += cellShift[parent][1];
  }
  if (m->doorDirection != -1) numSteps++;
  path->goal = vector_3d{0, 0, 0};
  path->numSteps = 0;
  path->numStepsWhenNotPaused = 0;
  path->curStep = 0;
  path->cost = 0;
  path->marked = 0;
  path->globalStep = -1;
  if (numSteps == 0) return path->numSteps;

  path->init(numSteps);
  path->target = m->target;
  path->cost = m->node(row, col)->g;
  int32_t step = numSteps;
  if (m->doorDirection == -1) {
    if (goalWorldPos == nullptr) {
      path->goal = m->goal;
    } else {
      const float x = cellX(m->cellULc + col);
      const float y = cellY(m->cellULr + row);
      goalWorldPos->z = 0;
      path->goal.z = 0;
      goalWorldPos->x = x;
      goalWorldPos->y = y;
      path->goal.x = x;
      path->goal.y = y;
    }
  } else {
    step = numSteps - 1;
    stepAt(path, step)->direction = int8_t(m->doorDirection << 1);
    const int32_t d = m->doorDirection >= 0 && m->doorDirection < 4 ? m->doorDirection : 0;  // FIX (A): docs/fixes.md (findPath).
    const int32_t r = adjTile[d][0] + m->cellULr + row;
    const int32_t c = m->cellULc + adjTile[d][1] + col;
    cellReached[0] = r;
    cellReached[1] = c;
    const float x = cellX(c);
    const float y = cellY(r);
    path->setDestination(step, vector_3d{x, y, 0});
    PathStep* s = stepAt(path, step);
    s->distanceToGoal = 0;
    setStepCell(s, r, c);
    path->goal = vector_3d{x, y, 0};
    if (goalWorldPos) *goalWorldPos = vector_3d{x, y, 0};
  }
  int32_t& distancesSet = escape ? EscapeDistancesSet : PathDistancesSet;
  if (!distancesSet) {
    const double cell = double(metersPerWorldUnit) * double(Terrain::metersPerVertexDivMAPCELL_DIM);
    for (int32_t i = 0; i < NUM_CELL_OFFSETS; i++) {
      const double r = cellShift[i][0];
      const double c = cellShift[i][1];
      cellShiftDistance[i] = float(std::sqrt(r * r + c * c) * cell);
    }
    distancesSet = 1;
  }
  for (int32_t r = row, c = col; r != m->startR || c != m->startC;) {
    step--;
    MoveMapNode* n = m->node(r, c);
    const int32_t parent = n->parent;
    if (parent < 0 || parent >= NUM_CELL_OFFSETS) break;  // FIX (A): docs/fixes.md (findPath).
    const int8_t dir = reverseShift[parent];
    stepAt(path, step)->direction = dir;
    const int32_t absRow = m->cellULr + r;
    const int32_t absCol = m->cellULc + c;
    const float y = cellY(absRow);
    float distance = 0;
    if (step != numSteps - 1 || dir > 7) {
      const PathStep* next = stepAt(path, step + 1);
      // FIX (A): docs/fixes.md (findPath).
      const float add = next->direction >= 0 ? cellShiftDistance[next->direction] : 0.0f;
      distance = next->distanceToGoal + add;
    }
    stepAt(path, step)->distanceToGoal = distance;
    path->setDestination(step, vector_3d{cellX(absCol), y, 0});
    setStepCell(stepAt(path, step), absRow, absCol);
    n->flags |= 4;
    r += cellShift[parent][0];
    c += cellShift[parent][1];
  }
  return path->numSteps;
}
}  // namespace

namespace {
const void* NewMoveMap = nullptr;
}  // namespace

// MoveMap::MoveMap 0x00733125
MoveMap::MoveMap() {
  if (this == NewMoveMap) storeMoveMap(this);
  NewMoveMap = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006c0c60 ??2MoveMap@@SAPAXI@Z (MoveMap::operator_new)
void* MoveMap::operator new(size_t size) noexcept {
  NewMoveMap = heapObjectNew(systemHeap, size, 0x88);
  return const_cast<void*>(NewMoveMap);
}

// MCX.EXE 2.99.7.2601 @ 0x006c0c80 ??3MoveMap@@SAXPAX@Z (MoveMap::operator_delete)
void MoveMap::operator delete(void* p) { heapObjectDelete(systemHeap, p); }

MoveMapNode* MoveMap::node(int32_t row, int32_t col) { return nodeAt(this, int64_t(maxCellWidth) * row + col); }

// MCX.EXE 2.99.7.2601 @ 0x006c0ca0 ?init@MoveMap@@QAEXJJ@Z (MoveMap::init)
void MoveMap::init(int32_t newWidth, int32_t newHeight) {
  maxWidth = width = newWidth;
  maxHeight = height = newHeight;
  maxCellHeight = cellHeight = wrapMul(newHeight, 3);
  maxCellWidth = cellWidth = wrapMul(newWidth, 3);
  const uint32_t bytes = uint32_t(maxCellHeight) * uint32_t(maxCellWidth) * 0x18;
  map = systemHeap ? static_cast<MoveMapNode*>(systemHeap->malloc(bytes)) : nullptr;
  numNodes = map ? int32_t(bytes / 0x18) : 0;
  if (map == nullptr) Fatal(0, "Not enough Memory for MoveMap", nullptr);
  clear();
}

// MCX.EXE 2.99.7.2601 @ 0x006c0d10 ?clear@MoveMap@@QAEXXZ (MoveMap::clear)
void MoveMap::clear() {
  const int32_t count = wrapMul(cellHeight, maxCellWidth);
  // FIX (A): docs/fixes.md (MoveMap::clear).
  for (int32_t i = 0; i < count && i < numNodes; i++) {
    map[i].parent = -1;
    map[i].flags = 0;
    map[i].hPrime = -1;
  }
  goal = vector_3d{0, 0, 0};
  target = NoPosition;
  storeMoveMap(this);
}

// MCX.EXE 2.99.7.2601 @ 0x006c0d60 ?placeMovers@MoveMap@@QAEXH@Z (MoveMap::placeMovers)
void MoveMap::placeMovers(int32_t /*unused*/) {
  for (int32_t side = 0; side < 2; side++) {
    ObjectQueueNode* list = side == 0 ? innerSphereMechList : clanMechList;
    if (list == nullptr) continue;  // FIX (A): docs/fixes.md (MoveMap::placeMovers).
    for (BaseObject* o = list->head; o != nullptr; o = o->queueNext) {
      GameObject* mech = static_cast<GameObject*>(o);
      if (!countsAsMover(mech)) continue;
      const _ObjectPosition* pos = mech->getObjPosition();
      if (pos == nullptr) continue;  // FIX (A): docs/fixes.md (MoveMap::placeMovers).
      const int32_t r = (pos->row - ULr) * 3 + pos->cellRow;
      const int32_t c = (pos->col - ULc) * 3 + pos->cellCol;
      if (r < 0 || r >= cellHeight || c < 0 || c >= cellWidth || (r == startR && c == startC)) continue;
      MoveMapNode* n = node(r, c);
      if (n->flags & 8) continue;
      MechWarrior* pilot = mech->getPilot();
      MovePath* path = movePathOf(pilot);
      if (path == nullptr || path->numSteps != 0) continue;
      n->flags |= 0x10;
      const bool bridge = isBridge(GameMap ? GameMap->cellAt(pos->row, pos->col).word1 & 0x7f : 0) != 0;
      int32_t cost = n->cost;
      if (side == 0)
        cost = wrapAdd(cost, bridge ? 0xd05 : 20000);
      else if (!bridge)
        cost = wrapAdd(cost, 20000);
      n->cost = cost < 1 ? 1 : cost;
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006c0ff0 ?init@MoveMap@@QAEJPAVFitIniFile@@@Z (MoveMap::init)
int32_t MoveMap::init(FitIniFile* file) {
  int32_t result = file->seekBlock("Header");
  if (result != 0) return result;
  char fileType[128];
  result = file->readIdString("FileType", fileType, 0x7f);
  if (result != 0) return result;
  if (std::strcmp(fileType, "MoveMap") != 0) return -1;
  result = file->seekBlock("MapData");
  if (result != 0) return result;
  result = file->readIdLong("Height", height);
  if (result != 0) return result;
  result = file->readIdLong("Width", width);
  if (result != 0) return result;
  init(height, width);
  const uint32_t size = uint32_t(wrapMul(height, width));
  char* costs = static_cast<char*>(systemHeap->malloc(size));
  result = file->readIdCharArray("VertexCost", costs, size);
  if (result != 0) return result;
  for (int32_t r = 0; r < height; r++)
    for (int32_t c = 0; c < width; c++)
      for (int32_t dr = 0; dr < 3; dr++)
        for (int32_t dc = 0; dc < 3; dc++) {
          // FIX (A): docs/fixes.md (MoveMap::init).
          const int64_t at = int64_t(width) * r + c;
          const int32_t cost = costs && at >= 0 && at < int64_t(size) ? int8_t(costs[at]) : 0;
          nodeAt(this, int64_t(cellWidth) * (r * 3 + dr) + c * 3 + dc)->cost = cost;
        }
  systemHeap->free(costs);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006c11b0 ?setTarget@MoveMap@@QAEXVvector_3d@@@Z (MoveMap::setTarget)
void MoveMap::setTarget(vector_3d newTarget) {
  target = newTarget;
  storeMoveMap(this);
}

// MCX.EXE 2.99.7.2601 @ 0x006c11d0 ?setStart@MoveMap@@QAEXPAVvector_3d@@JJ@Z (MoveMap::setStart)
void MoveMap::setStart(vector_3d* pos, int32_t row, int32_t col) {
  start = pos ? *pos : NoPosition;
  if (row == -1) {
    // FIX (A): docs/fixes.md (MoveMap::setStart).
    int32_t tileRow, tileCol, cellRow, cellCol;
    mapPos(pos ? *pos : NoPosition, tileRow, tileCol, cellRow, cellCol);
    startR = cellRow + (tileRow - ULr) * 3;
    startC = cellCol + (tileCol - ULc) * 3;
  } else {
    startR = row;
    startC = col;
  }
  storeMoveMap(this);
}

// MCX.EXE 2.99.7.2601 @ 0x006c1270 ?setGoal@MoveMap@@QAEXVvector_3d@@JJ@Z (MoveMap::setGoal)
void MoveMap::setGoal(vector_3d pos, int32_t row, int32_t col) {
  goal = pos;
  if (row == -1) {
    int32_t tileRow, tileCol, cellRow, cellCol;
    mapPos(goal, tileRow, tileCol, cellRow, cellCol);
    goalR = cellRow + (tileRow - ULr) * 3;
    goalC = cellCol + (tileCol - ULc) * 3;
  } else {
    goalR = row;
    goalC = col;
  }
  doorDirection = -1;
  GoalIsDoor = 0;
  storeMoveMap(this);
}

// MCX.EXE 2.99.7.2601 @ 0x006c1310 ?setGoal@MoveMap@@QAEXJJ@Z (MoveMap::setGoal)
void MoveMap::setGoal(int32_t area, int32_t doorIndex) {
  goal = NoPosition;
  door = doorIndex;
  GoalIsDoor = 1;
  static const int32_t directions[8] = {-1, -1, 1, 3, 2, 0, -1, -1};
  const DoorRecord d = doorAt(doorIndex);
  areaSide = d.area == area;
  Assert(d.direction == 1 || d.direction == 2, 0, " MoveMap: Bad Area Door Direction in setGoal() ", nullptr);
  const int64_t i = areaSide + int64_t(d.direction) * 2;
  // FIX (A): docs/fixes.md (MoveMap::setGoal).
  doorDirection = i >= 0 && i < 8 ? directions[i] : -1;
  const int32_t half = d.length / 2;
  if (doorDirection == 0 || doorDirection == 2) {
    goalR = d.row * 3 + areaSide + (d.cellRow - cellULr);
    goalC = (d.col * 3 + d.cellCol - cellULc) + half;
  } else if (doorDirection == 1 || doorDirection == 3) {
    goalR = (d.cellRow - cellULr) + d.row * 3 + half;
    goalC = (d.col * 3 + d.cellCol - cellULc) + areaSide;
  }
  storeMoveMap(this);
}

namespace {
void setUpBlock(MoveMap* m, int32_t ulRow, int32_t ulCol, int32_t rows, int32_t cols, int32_t* weights,
                int32_t clearCost, int32_t jumpCost, int32_t offsets) {
  if (m->map == nullptr) {
    m->init(rows, cols);
  } else {
    m->width = cols;
    m->height = rows;
    m->cellWidth = wrapMul(cols, 3);
    m->cellHeight = wrapMul(rows, 3);
    m->clear();
  }
  m->ULr = ulRow;
  m->ULc = ulCol;
  m->cellULc = wrapMul(ulCol, 3);
  m->cellULr = wrapMul(ulRow, 3);
  m->overlayWeightTable = weights ? weights : OverlayWeightTable;
  m->clearCost = clearCost;
  m->jumpCost = jumpCost;
  m->numOffsets = offsets;
  storeMoveMap(m);
}

void setTileCosts(MoveMap* m, int32_t tileRow, int32_t tileCol, MapTile tile, int32_t lockCost, uint32_t moveParams) {
  const int32_t r0 = tileRow * 3;
  const int32_t c0 = tileCol * 3;
  for (int32_t k = 0; k < 9; k++)
    m->node(r0 + k / 3, c0 + k % 3)->cost = passableBit(tile.word0, k / 3, k % 3) ? m->clearCost : 10000;
  const uint32_t overlay = tile.word1 & 0x7f;
  if (overlay != 0) {
    int32_t gate = int32_t(overlay);
    if (overlay >= 0x43 && overlay <= 0x4a) {
      // FIX (A): docs/fixes.md (setTileCosts).
      const int64_t i = (int64_t(movingAlignment()) + 1) * 8 + (int32_t(overlay) - 67);
      gate = i >= 0 && i < 24 ? GateOverlayTable[i / 8][i % 8] : -1;
    }
    if (gate == -1) {
      for (int32_t k = 0; k < 9; k++) addCost(m->node(r0 + k / 3, c0 + k % 3), 20000);
    } else {
      // FIX (A): docs/fixes.md (setTileCosts).
      const int32_t base = gate < 75 ? OverlayWeightIndex[gate] : 0;
      for (int32_t k = 0; k < 9; k++)
        addCost(m->node(r0 + k / 3, c0 + k % 3), weightAt(m->overlayWeightTable, int64_t(base) + k));
    }
  }
  uint32_t locks = (tile.word1 >> 15) & 0x1ff;
  if (locks != 0 && (moveParams & 0x80) != 0)
    for (int32_t k = 0; k < 9; k++, locks >>= 1)
      if (locks & 1) addCost(m->node(r0 + k / 3, c0 + k % 3), lockCost);
}

void addTileCost(MoveMap* m, int32_t tileRow, int32_t tileCol, int32_t add) {
  for (int32_t k = 0; k < 9; k++) addCost(m->node(tileRow * 3 + k / 3, tileCol * 3 + k % 3), add);
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006c15a0 ?setUp@MoveMap@@QAEJPAVScenarioMap@@JJJJPAVvector_3d@@JJV3@JJPAJJJJK@Z (MoveMap::setUp)
int32_t MoveMap::setUp(ScenarioMap* scenarioMap, int32_t ulRow, int32_t ulCol, int32_t rows, int32_t cols,
                       vector_3d* startPos, int32_t startRow, int32_t startCol, vector_3d goalPos, int32_t goalRow,
                       int32_t goalCol, int32_t* weights, int32_t newClearCost, int32_t newJumpCost, int32_t offsets,
                       uint32_t moveParams) {
  setUpBlock(this, ulRow, ulCol, rows, cols, weights, newClearCost, newJumpCost, offsets);
  setStart(startPos, startRow, startCol);
  setGoal(goalPos, goalRow, goalCol);
  if (ClearBridgeTiles) shiftBridgeWeights(this, -10000);
  const bool sideCosts =
      !(movingIsVehicle() && moveHooks.vehicleSkipsMines && moveHooks.vehicleSkipsMines(MovingObject) != 0);
  const int32_t lockCost = int32_t(uint32_t(clearCost) << 3);
  for (int32_t tr = 0; tr < height; tr++)
    for (int32_t tc = 0; tc < width; tc++) {
      const int32_t row = ULr + tr;
      const int32_t col = ULc + tc;
      if (GameMap == nullptr || !GameMap->inBounds(row, col)) continue;
      Assert(scenarioMap->inBounds(row, col), 0, " Map Tile out of bounds ", nullptr);
      const MapTile tile = scenarioMap->cellAt(row, col);
      setTileCosts(this, tr, tc, tile, lockCost, moveParams);
      if (sideCosts) {
        const int32_t align = movingAlignment();
        const uint32_t danger = (tile.word1 >> (align == -1 ? 0x19 : 0x1b)) & 3;
        if (danger != 0) addTileCost(this, tr, tc, int32_t(uint32_t(clearCost) << danger));
        const uint32_t mines = (tile.word1 >> (align == -1 ? 0xb : 0xd)) & 3;
        if (mines == 3 || mines == 1) addTileCost(this, tr, tc, wrapMul(int32_t(uint32_t(clearCost) << mines), -2));
      }
      if (movingIsVehicle() && moveHooks.vehicleSeeksMiddles && moveHooks.vehicleSeeksMiddles(MovingObject) != 0)
        addCost(node(tr * 3 + 1, tc * 3 + 1), wrapMul(clearCost, -16));
    }
  if (FindingEscapePath == 0)
    node(goalR, goalC)->flags |= 8;
  else
    markEscapeGoalCells(goalPos);
  if (moveParams & 0x40) placeMovers(1);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006c1c00 ?markEscapeGoalCells@MoveMap@@QAEJVvector_3d@@@Z (MoveMap::markEscapeGoalCells)
int32_t MoveMap::markEscapeGoalCells(vector_3d pos) {
  int32_t tileRow, tileCol, cellRow, cellCol;
  mapPos(pos, tileRow, tileCol, cellRow, cellCol);
  const int32_t startArea = areaAt(tileRow, tileCol);
  for (int32_t tr = 0; tr < height; tr++)
    for (int32_t tc = 0; tc < width; tc++) {
      const int32_t row = ULr + tr;
      const int32_t col = ULc + tc;
      if (GameMap == nullptr || !GameMap->inBounds(row, col)) continue;
      const int32_t area = areaAt(row, col);
      // FIX (A): docs/fixes.md (MoveMap::markEscapeGoalCells).
      const int32_t cost = moveHooks.globalPathCost ? moveHooks.globalPathCost(area, startArea)
                           : GlobalMoveMap        ? GlobalMoveMap->getPathCost(area, startArea)
                                                  : 0;
      if (area == startArea || cost > 0)
        for (int32_t k = 0; k < 9; k++) node(tr * 3 + k / 3, tc * 3 + k % 3)->flags |= 8;
    }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006c1db0 ?setUp@MoveMap@@QAEJPAVScenarioMap@@JJJJPAVvector_3d@@JJJJV3@PAJJJJK@Z (MoveMap::setUp)
int32_t MoveMap::setUp(ScenarioMap* scenarioMap, int32_t ulRow, int32_t ulCol, int32_t rows, int32_t cols,
                       vector_3d* startPos, int32_t startRow, int32_t startCol, int32_t area, int32_t doorIndex,
                       vector_3d goalPos, int32_t* weights, int32_t newClearCost, int32_t newJumpCost,
                       int32_t offsets, uint32_t moveParams) {
  setUpBlock(this, ulRow, ulCol, rows, cols, weights, newClearCost, newJumpCost, offsets);
  setStart(startPos, startRow, startCol);
  setGoal(area, doorIndex);
  if (ClearBridgeTiles) shiftBridgeWeights(this, -10000);
  for (int32_t tr = 0; tr < height; tr++)
    for (int32_t tc = 0; tc < width; tc++) {
      const int32_t row = ULr + tr;
      const int32_t col = ULc + tc;
      if (GameMap == nullptr || !GameMap->inBounds(row, col)) continue;
      Assert(scenarioMap->inBounds(row, col), 0, " Map Tile out of bounds ", nullptr);
      const MapTile tile = scenarioMap->cellAt(row, col);
      setTileCosts(this, tr, tc, tile, clearCost, moveParams);
      const uint32_t danger = (tile.word1 >> (movingAlignment() == -1 ? 0x19 : 0x1b)) & 3;
      if (danger != 0) addTileCost(this, tr, tc, int32_t(uint32_t(clearCost) << danger));
    }
  if (markGoalCells(goalPos) == 0) return -1;
  if (moveParams & 0x40) placeMovers(1);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006c22f0 ?markGoalCells@MoveMap@@QAEJVvector_3d@@@Z (MoveMap::markGoalCells)
int32_t MoveMap::markGoalCells(vector_3d pos) {
  const DoorRecord d = doorAt(door);
  if (d.length > 0) std::memset(doorCellState, 1, size_t(d.length));
  Assert(door >= 0 && GlobalMoveMap != nullptr && door < GlobalMoveMap->numDoors, 0, " FUDGE 1", nullptr);
  Assert(d.direction == 1 || d.direction == 2, 0, " FUDGE 2", nullptr);
  const int32_t length = d.length;
  Assert(length >= 1 && length <= 0x3ff, 0, " FUDGE 3", nullptr);
  const int32_t rowStart = tileMul(d.row) + d.cellRow;
  const int32_t colStart = tileMul(d.col) + d.cellCol;
  for (int32_t side = 0; side < 2; side++) {
    ObjectQueueNode* list = side == 0 ? innerSphereMechList : clanMechList;
    if (list == nullptr) continue;  // FIX (A): docs/fixes.md (MoveMap::markGoalCells).
    BaseObject* at = nullptr;
    for (BaseObject* o = list->Traverse(at); o != nullptr; o = list->Traverse(at)) {
      at = o;
      GameObject* mech = static_cast<GameObject*>(o);
      if (!countsAsMover(mech)) continue;
      const _ObjectPosition* p = mech->getObjPosition();
      if (p == nullptr) continue;  // FIX (A): docs/fixes.md (MoveMap::markGoalCells).
      int32_t index;
      if (d.direction == 1) {
        if (p->mapCellRow < rowStart || p->mapCellRow >= d.length + rowStart || p->mapCellCol < colStart ||
            p->mapCellCol >= colStart + 2)
          continue;
        index = p->mapCellRow - rowStart;
      } else {
        if (p->mapCellRow < rowStart || p->mapCellRow >= rowStart + 2 || p->mapCellCol < colStart ||
            p->mapCellCol >= d.length + colStart)
          continue;
        index = p->mapCellCol - colStart;
      }
      Assert(index >= 0 && index < d.length, 0, " Bad Cell Index ", nullptr);
      if (index >= 0 && index < 0x400) doorCellState[index] = 0;  // FIX (A): docs/fixes.md (MoveMap::markGoalCells).
    }
  }
  int32_t tileRow, tileCol, cellRow, cellCol;
  mapPos(pos, tileRow, tileCol, cellRow, cellCol);
  const int32_t posR = cellRow + (tileRow * 3 - cellULr);
  const int32_t posC = cellCol + (tileCol * 3 - cellULc);
  const int32_t half = length / 2;
  const int32_t spread = clearCost / 2;
  int32_t count = 0;
  // FIX (A): docs/fixes.md (MoveMap::markGoalCells).
  auto cellFree = [](int32_t i) { return i >= 0 && i < 0x400 && doorCellState[i] != 0; };
  if (doorDirection == 0 || doorDirection == 2) {
    const int32_t first = goalC - half;
    if ((areaSide == 0 ? posR == goalR + 1 : posR == goalR - 1) && first <= posC && posC < first + length) {
      node(goalR, posC)->flags |= 8;
      return 1;
    }
    for (int32_t i = 0; i < length; i++)
      if (cellFree(i)) {
        MoveMapNode* n = node(goalR, first + i);
        n->flags |= 8;
        count++;
        addCost(n, wrapMul(i < half ? half - i : i - half, spread));
      }
  } else if (doorDirection == 1 || doorDirection == 3) {
    const int32_t first = goalR - half;
    if (posC == goalC - areaSide * 2 + 1 && first <= posR && posR < length + first) {
      node(posR, goalC)->flags |= 8;
      return 1;
    }
    for (int32_t i = 0; i < length; i++)
      if (cellFree(i)) {
        MoveMapNode* n = node(first + i, goalC);
        n->flags |= 8;
        count++;
        addCost(n, wrapMul(i < half ? half - i : i - half, spread));
      }
  }
  return count;
}

// MCX.EXE 2.99.7.2601 @ 0x006c2b10 ?calcPath@MoveMap@@QAEJPAVMovePath@@PAVvector_3d@@PAJ@Z (MoveMap::calcPath)
int32_t MoveMap::calcPath(MovePath* path, vector_3d* goalWorldPos, int32_t* cellReached) {
  return findPath(this, path, goalWorldPos, cellReached, false);
}

// MCX.EXE 2.99.7.2601 @ 0x006c39e0 ?adjacentCellOpen@MoveMap@@IAEHJJJ@Z (MoveMap::adjacentCellOpen)
int32_t MoveMap::adjacentCellOpen(int32_t row, int32_t col, int32_t dir) {
  // FIX (A): docs/fixes.md (MoveMap::adjacentCellOpen).
  if (dir < 0 || dir >= NUM_CELL_OFFSETS) return 0;
  const int32_t r = row + cellShift[dir][0];
  const int32_t c = col + cellShift[dir][1];
  if (r < 0 || r >= cellHeight || c < 0 || c >= cellWidth) return 0;
  MoveMapNode* n = node(r, c);
  if (n->flags & 0x10) return 0;
  const uint32_t mask = movingAlignment() == -1 ? 0x6000000u : 0x18000000u;
  Assert(GameMap != nullptr && GameMap->inBounds(r, c), 0, " Map Tile out of bounds ", nullptr);
  const uint32_t word1 = GameMap ? GameMap->cellAt(r, c).word1 : 0;
  if (word1 & mask) return 0;
  return n->cost < 10000;
}

// MCX.EXE 2.99.7.2601 @ 0x006c3b30 ?propogateCost@MoveMap@@IAEXJJJJ@Z (MoveMap::propogateCost)
// (or the open list's key changed, when it is open)
void MoveMap::propogateCost(int32_t row, int32_t col, int32_t cost, int32_t g) {
  Assert(cost > 0, 0, " MoveMap.propogateCost: bad cost ", nullptr);
  if (g < 0) Fatal(0, "Negative g-cost in MoveMap", nullptr);
  MoveMapNode* n = node(row, col);
  const int32_t newG = wrapAdd(g, cost);
  if (newG >= n->g) return;
  n->cost = cost;
  n->g = newG;
  n->fPrime = wrapAdd(n->hPrime, newG);
  if (n->flags & 1) {
    const int32_t id = wrapAdd(col, wrapMul(row, 1000));
    if (const int32_t at = openList->find(id)) {
      openList->change(at, n->fPrime);
    } else {
      char text[128];
      snprintf(text, sizeof text, "MoveMap.propogateCost: Cannot find movemap node [%d, %d, %d] for change\n", row,
               col, id);
      DebugOpenList(text);
    }
    return;
  }
  for (int32_t i = 0; i < offsetsTried(this); i++) {
    if (!stepOpen(this, row, col, i)) continue;
    const int32_t r = row + cellShift[i][0];
    const int32_t c = col + cellShift[i][1];
    if (r < 0 || r >= cellHeight || c < 0 || c >= cellWidth) continue;
    MoveMapNode* next = node(r, c);
    if (next->cost >= 10000 || next->hPrime == -1 || next->hPrime >= MaxHPrime) continue;
    const int32_t dir = reverseShift[i];
    Assert(next->cost > 0, 0, " MoveMap.propogateCost: bad cost 1", nullptr);
    const int32_t stepped = stepCost(this, i, next->cost);
    if (dir != next->parent) {
      if (next->g <= wrapAdd(n->g, stepped)) continue;
      next->parent = dir;
    }
    propogateCost(r, c, stepped, n->g);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006c3fb0 ?calcEscapePath@MoveMap@@QAEJPAVMovePath@@PAVvector_3d@@PAJ@Z (MoveMap::calcEscapePath)
int32_t MoveMap::calcEscapePath(MovePath* path, vector_3d* goalWorldPos, int32_t* cellReached) {
  return findPath(this, path, goalWorldPos, cellReached, true);
}

// MCX.EXE 2.99.7.2601 @ 0x006c4c90 ?writeDebug@MoveMap@@QAEXPAVFile@@@Z (MoveMap::writeDebug)
// FIX (A): docs/fixes.md (MoveMap::writeDebug).
void MoveMap::writeDebug(File* file) {
  char line[128];
  snprintf(line, sizeof line, "Time = %s\n\n", crtFixed(double(calcTime), 6).c_str());
  file->writeString(line);
  snprintf(line, sizeof line, "Start = (%d, %d)\n", startR, startC);
  file->writeString(line);
  snprintf(line, sizeof line, "Goal = (%d, %d)\n", goalR, goalC);
  file->writeString(line);
  file->writeString("\n");
  char cell[12] = {};
  for (int32_t part = 0; part < 3; part++) {
    file->writeString(part == 0 ? "PARENT:\n" : part == 1 ? "MAP:\n" : "PATH:\n");
    file->writeString("-------\n");
    for (int32_t r = 0; r < cellHeight; r++) {
      std::string text;
      for (int32_t c = 0; c < cellWidth; c++) {
        const MoveMapNode* n = node(r, c);
        const bool isStart = startR == r && startC == c;
        const bool isGoal = goalR == r && goalC == c;
        if (part == 0) {
          if (isStart)
            snprintf(cell, sizeof cell, "S");
          else if (n->parent == -1)
            snprintf(cell, sizeof cell, ".");
          else if (n->flags & 4)
            snprintf(cell, sizeof cell, "X");
          else
            snprintf(cell, sizeof cell, "%d", n->parent);
        } else if (part == 1) {
          if (isGoal)
            snprintf(cell, sizeof cell, "G");
          else if (isStart)
            snprintf(cell, sizeof cell, "S");
          else if (n->cost == clearCost)
            snprintf(cell, sizeof cell, ".");
          else if (n->cost >= 10000)
            snprintf(cell, sizeof cell, " ");
          else if (n->cost < 0x100)
            snprintf(cell, sizeof cell, "o");
        } else {
          const char* mark = isGoal                 ? "G"
                             : isStart              ? "S"
                             : (n->flags & 4)       ? "*"
                             : n->cost == clearCost ? "."
                             : n->cost < 10000      ? "o"
                                                    : " ";
          snprintf(cell, sizeof cell, "%s", mark);
        }
        text += cell;
      }
      text += "\n";
      file->writeString(text.c_str());
    }
    file->writeString("\n");
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006c5190 ?destroy@MoveMap@@QAEXXZ (MoveMap::destroy)
void MoveMap::destroy() {
  if (map != nullptr) {
    systemHeap->free(map);
    map = nullptr;
    numNodes = 0;
  }
  storeMoveMap(this);
}
