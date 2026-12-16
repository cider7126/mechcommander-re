#include "Terrain/vertex.h"

#include <cmath>
#include <cstring>

#include "Camera/camera.h"
#include "Color/Color.h"
#include "crt/x87cmp.h"
#include "Engine/bitflag.h"
#include "Engine/celement.h"
#include "Engine/ceglist.h"
#include "Engine/elements.h"
#include "Lib/Cident.h"
#include "Lib/Heap.h"
#include "Lib/Packet.h"
#include "Lib/aError.h"
#include "Object/team.h"
#include "Terrain/terrain.h"
#include "Terrain/terrtxm.h"
#include "Vfx/sprites.h"
#include "ai/move.h"
#include "crt/acos.h"
#include "crt/ftol.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "mission/scenario.h"

namespace {
constexpr uint32_t OLD_FORMAT_SIZE_1 = 0x23318;
constexpr uint32_t OLD_FORMAT_SIZE_2 = 0x4f2ec;

void unit(float v[3]) {
  const double length = std::sqrt(double(v[2]) * double(v[2]) + double(v[1]) * double(v[1]) + double(v[0]) * double(v[0]));
  if (length != 0.0) {
    v[0] = float(double(v[0]) / length);
    v[1] = float(double(v[1]) / length);
    v[2] = float(double(v[2]) / length);
  }
}
}


float cellHeight(uint32_t word0) {
  const uint32_t level = ((word0 >> 7) & 0x3f) + uint32_t(GameMap->baseElevation);
  return float(double(level) * double(Terrain::metersPerElevLevel));
}

TerrainCorner terrainCorner(const vector_3d& pos) {
  TerrainCorner c;
  const double meters = Terrain::metersPerVertex;
  const double over = Terrain::OneOvermetersPerVertex;
  c.left = float(meters * std::floor(over * double(pos.x)));
  c.top = float(meters * (std::floor(over * double(pos.y)) + 1.0));
  c.colScale = over * double(c.left);
  c.rowScale = float(over * double(c.top));
  const int32_t half = Terrain::blocksMapSide * Terrain::verticesBlockSide >> 1;
  c.col = crt_ftol(std::floor(c.colScale)) + half;
  c.row = half - crt_ftol(std::floor(double(c.rowScale)));
  return c;
}

TerrainTriangle terrainTriangle(const TerrainCorner& corner, const vector_3d& pos) {
  TerrainTriangle t;
  const MapTile c00 = GameMap->cellAt(corner.row, corner.col);
  const MapTile c01 = GameMap->cellAt(corner.row, corner.col + 1);
  const MapTile c11 = GameMap->cellAt(corner.row + 1, corner.col + 1);
  const MapTile c10 = GameMap->cellAt(corner.row + 1, corner.col);
  const double meters = Terrain::metersPerVertex;
  const float x = float(std::floor(corner.colScale) * meters);
  const float y = float(std::floor(double(corner.rowScale)) * meters);
  t.e00 = cellHeight(c00.word0);
  const double dx = std::fabs(double(pos.x) - double(corner.left));
  const double dy = std::fabs(double(corner.top) - double(pos.y));
  const float stepX = float((double(x) + meters) - double(x));
  const float stepY = float((double(y) - meters) - double(y));
  auto rise = [&](const MapTile& c) { return float(double(cellHeight(c.word0)) - double(t.e00)); };
  if (dx <= dy) {
    t.v1[0] = 0.0f;
    t.v1[1] = stepY;
    t.v1[2] = rise(c10);
  } else {
    t.v1[0] = stepX;
    t.v1[1] = 0.0f;
    t.v1[2] = rise(c01);
  }
  t.v2[0] = stepX;
  t.v2[1] = stepY;
  t.v2[2] = rise(c11);
  unit(t.v1);
  unit(t.v2);
  t.nx = double(t.v2[2]) * double(t.v1[1]) - double(t.v2[1]) * double(t.v1[2]);
  t.ny = double(t.v1[2]) * double(t.v2[0]) - double(t.v2[2]) * double(t.v1[0]);
  t.nz = double(t.v2[1]) * double(t.v1[0]) - double(t.v1[1]) * double(t.v2[0]);
  return t;
}

// getTerrainElevation 0x006ba9db
// newTerrainElevation 0x007493b9
TerrainPlane terrainPlane(const TerrainCorner& corner, const vector_3d& pos, bool scenarioMap) {
  TerrainPlane p;
  const MapTile c00 = GameMap->cellAt(corner.row, corner.col);
  const MapTile c01 = GameMap->cellAt(corner.row, corner.col + 1);
  const MapTile c11 = GameMap->cellAt(corner.row + 1, corner.col + 1);
  const MapTile c10 = GameMap->cellAt(corner.row + 1, corner.col);
  const double meters = Terrain::metersPerVertex;
  const float x = float(std::floor(corner.colScale) * meters);
  const float y = float(std::floor(double(corner.rowScale)) * meters);
  auto level = [](const MapTile& c) {
    return double(((c.word0 >> 7) & 0x3f) + uint32_t(GameMap->baseElevation)) * double(Terrain::metersPerElevLevel);
  };
  p.e00 = scenarioMap ? double(float(level(c00))) : level(c00);
  const double dx = std::fabs(double(pos.x) - double(corner.left));
  p.dx = float(dx);
  p.dy = float(std::fabs(double(corner.top) - double(pos.y)));
  const double stepY = float(double(float(double(y) - meters)) - double(y));
  double a[2], b[3];
  float a3;
  if (!(dx > double(p.dy))) {  // 0x6ba834, 0x74926d: test ah,0x41
    a[0] = 0.0;
    a[1] = stepY;
    a3 = float(level(c10) - p.e00);
    b[0] = double(float(double(x) + meters)) - double(x);
  } else {
    a[0] = (double(x) + meters) - double(x);
    a[1] = 0.0;
    a3 = float(double(float(level(c01))) - p.e00);
    b[0] = float(a[0]);
  }
  b[1] = stepY;
  b[2] = float(double(float(level(c11))) - p.e00);
  double la = std::sqrt(a[1] * a[1] + double(a3) * double(a3) + a[0] * a[0]);
  if (scenarioMap) la = float(la);
  double ra = double(a3);
  if (la < 0.0 || la > 0.0) {  // 0x6ba967, 0x749396: C3
    a[0] /= la;
    a[1] /= la;
    ra = float(double(a3) / la);
  }
  double lb = scenarioMap ? double(float(std::sqrt(b[1] * b[1] + b[0] * b[0] + b[2] * b[2])))
                          : std::sqrt(b[0] * b[0] + b[2] * b[2] + b[1] * b[1]);
  if (lb < 0.0 || lb > 0.0) {  // 0x6ba9af, 0x7493da: C3
    b[0] /= lb;
    b[1] /= lb;
    b[2] /= lb;
  }
  p.nx = float(b[2] * a[1] - b[1] * ra);
  p.ny = float(ra * b[0] - b[2] * a[0]);
  p.nz = float(b[1] * a[0] - a[1] * b[0]);
  return p;
}

float TerrainPlane::height() const {
  double x = nx, y = ny, z = nz;
  if (!(z >= 0.0)) {  // 0x6baa37, 0x749451: C0
    x = -x;
    y = -y;
    z = -z;
  }
  return float(-(-double(dy) * (y / z) + (x / z) * double(dx)) + e00);
}


// MCX.EXE 2.99.7.2601 @ 0x00747cf0 ??2MapBlockManager@@SAPAXI@Z (MapBlockManager::operator_new)
void* MapBlockManager::operator new(size_t size) noexcept {
  return heapObjectNew(Terrain::terrainHeap, size, 0x3c);
}

// MCX.EXE 2.99.7.2601 @ 0x00747d10 ??3MapBlockManager@@SAXPAX@Z (MapBlockManager::operator_delete)
void MapBlockManager::operator delete(void* p) { heapObjectDelete(Terrain::terrainHeap, p); }

// MCX.EXE 2.99.7.2601 @ 0x00747d30 ?destroy@MapBlockManager@@QAEXXZ (MapBlockManager::destroy)
void MapBlockManager::destroy() {
  if (elvFile) {
    elvFile->close();
    delete elvFile;
  }
  elvFile = nullptr;
  systemHeap->free(blocks);
  blocks = nullptr;
  HeapManager::destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x00747d80 ?init@MapBlockManager@@QAEJPADJJ@Z (MapBlockManager::init)
int32_t MapBlockManager::init(const char* name, int32_t numBlocks, int32_t blockBytes) {
  FullPathFileName elvName;
  elvName.init(terrainPath, name, ".elv");
  auto* file = new PacketFile;
  elvFile = file;
  int32_t result = file->open(elvName, READ, 50);
  if (result != 0) return result;
  if (file->fileSize() == OLD_FORMAT_SIZE_1 || file->fileSize() == OLD_FORMAT_SIZE_2 ||
      file->fileSize() == OLD_FORMAT_SIZE_2)
    Fatal(0xffffffff, " Old Map format.  Resave in Teditor! ", nullptr);
  if (blocks == nullptr) {
    const int32_t count = numBlocks + 1;
    result = createHeap(uint32_t(count * blockBytes));
    if (result != 0) return result;
    result = commitHeap(0);
    if (result != 0) return result;
    uint8_t* base = getHeapPtr();
    blocks = static_cast<uint32_t*>(systemHeap->malloc(uint32_t(count) * 4));
    for (int32_t i = 0; i < count; i++) {
      const int32_t vertices = Terrain::verticesBlockSide * Terrain::verticesBlockSide;
      blocks[i] = addressOf(base + vertices * i * 8);
      elvFile->readPacket(i, at(blocks[i]));
    }
  }
  const uint32_t longs = uint32_t(numBlocks) * 4;
  blockList = static_cast<int32_t*>(Terrain::terrainHeap->malloc(longs));
  field24 = static_cast<int32_t*>(Terrain::terrainHeap->malloc(longs));
  field38 = static_cast<int32_t*>(Terrain::terrainHeap->malloc(longs));
  field34 = static_cast<float*>(Terrain::terrainHeap->malloc(uint32_t(numBlocks) * 8));
  for (int32_t i = 0; i < numBlocks; i++) blockList[i] = -1;
  elvFile->close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00747f70 ?blockPtr@MapBlockManager@@QAEPAUPrecompVertex@@J@Z (MapBlockManager::blockPtr)
PrecompVertex* MapBlockManager::blockPtr(int32_t block) {
  const int32_t count = Terrain::blocksMapSide * Terrain::blocksMapSide;
  if (block < 0 || block >= count) block = count;
  return reinterpret_cast<PrecompVertex*>(at(blocks[block]));
}

// MCX.EXE 2.99.7.2601 @ 0x00747fa0 ?getTopLeftElevation@MapBlockManager@@QAEMXZ (MapBlockManager::getTopLeftElevation)
float MapBlockManager::getTopLeftElevation() {
  if (elvFile == nullptr) return 0.0f;
  return float(double(float(blockPtr(0)[0].elevation)) * double(Terrain::metersPerElevLevel));
}

// MCX.EXE 2.99.7.2601 @ 0x00748590 ?setOverlayTile@MapBlockManager@@QAEXJJJ@Z (MapBlockManager::setOverlayTile)
void MapBlockManager::setOverlayTile(int32_t block, int32_t vertex, int32_t tile) {
  int16_t& t = reinterpret_cast<PrecompVertex*>(at(blocks[block]))[vertex].overlayTile;
  t = int16_t(t + int16_t(tile));
}

// MCX.EXE 2.99.7.2601 @ 0x007485b0 ?getOverlayTile@MapBlockManager@@QAEJJJ@Z (MapBlockManager::getOverlayTile)
int32_t MapBlockManager::getOverlayTile(int32_t block, int32_t vertex) {
  return reinterpret_cast<PrecompVertex*>(at(blocks[block]))[vertex].overlayTile;
}

// MCX.EXE 2.99.7.2601 @ 0x007485d0 ?setTile@MapBlockManager@@QAEXJJJ@Z (MapBlockManager::setTile)
void MapBlockManager::setTile(int32_t block, int32_t vertex, int32_t tile) {
  int16_t& t = reinterpret_cast<PrecompVertex*>(at(blocks[block]))[vertex].tile;
  t = int16_t(t + int16_t(tile));
}

// MCX.EXE 2.99.7.2601 @ 0x007485f0 ?getTile@MapBlockManager@@QAEJJJ@Z (MapBlockManager::getTile)
int32_t MapBlockManager::getTile(int32_t block, int32_t vertex) {
  return reinterpret_cast<PrecompVertex*>(at(blocks[block]))[vertex].tile;
}

// MCX.EXE 2.99.7.2601 @ 0x00747fd0 ?update@MapBlockManager@@QAEJAAVvector_3d@@J@Z (MapBlockManager::update)
int32_t MapBlockManager::update(vector_3d& pos, int32_t window) {
  if (events.turn == 1) {
    auto* spare = reinterpret_cast<PrecompVertex*>(at(blocks[Terrain::blocksMapSide * Terrain::blocksMapSide]));
    for (int32_t i = 0; i < Terrain::verticesBlockSide * Terrain::verticesBlockSide; i++)
      spare[i].elevation = uint8_t(uint8_t(GameMap->baseElevation) + 1);
  }
  const vector_3d& tl = Terrain::mapTopLeft3d100;
  const float down = float(double(tl.y) - double(pos.y));
  blockCol = int16_t(crt_ftol(std::floor(std::fabs((double(tl.x) - double(pos.x)) / double(Terrain::metersBlockSide)))));
  blockRow = int16_t(crt_ftol(std::floor(std::fabs(double(down) / double(Terrain::metersBlockSide)))));
  const int32_t block = blockRow * Terrain::blocksMapSide + blockCol;
  field24[window] = block;
  if (block != blockList[window]) blockList[window] = block;
  float* first = &field34[window * 2];
  first[0] = float((double(pos.x) - double(tl.x)) * double(Terrain::OneOvermetersPerVertex));
  first[1] = float((double(tl.y) - double(pos.y)) * double(Terrain::OneOvermetersPerVertex));
  const int32_t col = crt_ftol(std::floor(double(first[0])));
  const int32_t row = crt_ftol(std::floor(double(first[1])));
  const int32_t half = Terrain::visibleVerticesPerSide >> 1;
  const int32_t colInBlock = col % Terrain::verticesBlockSide, rowInBlock = row % Terrain::verticesBlockSide;
  const int32_t left = crt_ftol(std::floor(double(float(double(col) - double(half)))));
  const int32_t top = crt_ftol(std::floor(double(float(double(row) - double(half)))));
  land->getTerrainWindow(window)->topLeft.x = float(double(left) * double(Terrain::metersPerVertex) + double(tl.x));
  land->getTerrainWindow(window)->topLeft.y = float(double(tl.y) - double(top) * double(Terrain::metersPerVertex));
  int32_t c = left < 0 ? left + 20 : left % Terrain::verticesBlockSide;
  int32_t r = top < 0 ? top + 20 : top % Terrain::verticesBlockSide;
  if (colInBlock >= 15) c += 20;
  if (rowInBlock >= 15) r += 20;
  first[0] = float(c);
  first[1] = float(r);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00748200 ?makeLists@MapBlockManager@@QAEXPAVVertex@@AAJPAVTerrainBlock@@1J@Z (MapBlockManager::makeLists)
void MapBlockManager::makeLists(Vertex* vertices, int32_t& numVertices, TerrainBlock* tiles, int32_t& numTiles,
                                int32_t window) {
  const int32_t vbs = Terrain::verticesBlockSide, bms = Terrain::blocksMapSide;
  if (terrainHooks.anySizeWindow) {  // UPGRADE (widescreen): docs/widescreen-missions.md
    const vector_3d& tl = Terrain::mapTopLeft3d100;
    const TerrainWindow* tw = land->getTerrainWindow(window);
    const int32_t left = crt_ftol(std::floor((double(tw->topLeft.x) - double(tl.x)) / double(Terrain::metersPerVertex) + 0.5));
    const int32_t top = crt_ftol(std::floor((double(tl.y) - double(tw->topLeft.y)) / double(Terrain::metersPerVertex) + 0.5));
    const int32_t side = Terrain::visibleVerticesPerSide, mapSide = bms * vbs;
    numVertices = 0;
    Vertex* v = vertices;
    for (int32_t i = 0; i < side; i++) {
      for (int32_t j = 0; j < side; j++, v++, numVertices++) {
        const int32_t row = top + i, col = left + j;
        const bool onMap = row >= 0 && col >= 0 && row < mapSide && col < mapSide;
        const int32_t vr = ((row % vbs) + vbs) % vbs, vc = ((col % vbs) + vbs) % vbs;
        const int32_t b = onMap ? (row / vbs) * bms + col / vbs : bms * bms;
        PrecompVertex* pv = blockPtr(b);
        if (pv == nullptr) Fatal(0, " MapBlock Not Cached ");
        v->pVertex = addressOf(pv + vbs * vr + vc);
        v->blockNum = int16_t(onMap ? b : -1);
        v->vertexNum = int16_t(vr * vbs + vc);
        v->posTile = uint32_t(row) * 0x10000u + (uint32_t(col) & 0xffffu);
      }
    }
    numTiles = 0;
    Vertex* r = vertices;
    for (int32_t i = 0; i < side - 1; i++, r += side)
      for (int32_t j = 0; j < side - 1; j++, tiles++, numTiles++) tiles->init(r + j, r + j + 1, r + j + side + 1, r + j + side);
    return;
  }
  float* first = &field34[window * 2];
  int32_t firstCol = int16_t(crt_ftol(std::floor(double(first[0]))));
  int32_t vrow = int16_t(crt_ftol(std::floor(double(first[1]))));
  if (firstCol >= vbs) {
    field38[window] += 1;
    const double moved = double(first[0]) - double(vbs);
    first[0] = float(moved);
    field24[window] += 1;
    firstCol = int16_t(crt_ftol(std::floor(moved)));
  }
  if (vrow >= vbs) {
    field38[window] += bms;
    const double moved = double(first[1]) - double(vbs);
    first[1] = float(moved);
    field24[window] += bms;
    vrow = int16_t(crt_ftol(std::floor(moved)));
  }
  numVertices = 0;
  const int32_t start = field24[window];
  blockRow = start / bms - 1;
  const int32_t firstBlockCol = start % bms - 1;
  blockCol = firstBlockCol;
  const int32_t spare = bms * bms;
  auto block = [&](int32_t b) {
    PrecompVertex* p = blockPtr(b);
    if (p == nullptr) Fatal(0, " Terrain System has trashed Memory! ");
    return p;
  };
  PrecompVertex* pv = block(blockRow >= 0 && blockCol >= 0 ? blockRow * bms + blockCol : spare) + (vbs * vrow + firstCol);
  Vertex* v = vertices;
  for (int32_t i = 0; i < Terrain::visibleVerticesPerSide; i++) {
    int32_t vcol = firstCol;
    for (int32_t j = 0; j < Terrain::visibleVerticesPerSide; j++) {
      v->pVertex = addressOf(pv);
      v->blockNum = int16_t(int16_t(blockRow) * int16_t(bms) + int16_t(blockCol));
      v->vertexNum = int16_t(vrow * vbs + vcol);
      v->posTile = uint32_t(blockRow * vbs + vrow) * 0x10000u + (uint32_t(blockCol * vbs + vcol) & 0xffffu);
      v++;
      numVertices++;
      vcol++;
      pv++;
      if (vcol == vbs) {
        vcol = 0;
        blockCol++;
        pv = block(blockCol < bms ? blockRow * bms + blockCol : spare) + vbs * vrow;
      }
    }
    vrow++;
    blockCol = firstBlockCol;
    if (vrow == vbs) {
      vrow = 0;
      blockRow++;
    }
    const bool onMap = blockCol >= 0 && blockRow >= 0 && blockCol <= bms - 1 && blockRow <= bms - 1;
    pv = blockPtr(onMap ? blockRow * bms + blockCol : spare);
    if (pv == nullptr) Fatal(0, " MapBlock Not Cached ");
    pv += vbs * vrow + firstCol;
  }
  const int32_t side = Terrain::visibleVerticesPerSide;
  numTiles = 0;
  Vertex* row = vertices;
  for (int32_t i = 0; i < side - 1; i++, row += side) {
    for (int32_t j = 0; j < side - 1; j++) {
      Vertex* corner = row + j;
      tiles->init(corner, corner + 1, corner + side + 1, corner + side);
      tiles++;
      numTiles++;
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00748610 ?markSeen@MapBlockManager@@QAEXAAVvector_2d@@PAVVertex@@AAVvector_3d@@2MME@Z (MapBlockManager::markSeen)
void MapBlockManager::markSeen(vector_2d*, Vertex*, vector_3d&, vector_3d&, float, float, uint8_t) {}

// MCX.EXE 2.99.7.2601 @ 0x00748620 ?terrainAngle@MapBlockManager@@QAEMAAVvector_3d@@PAV2@@Z (MapBlockManager::terrainAngle)
// FIX (A): docs/fixes.md (MapBlockManager::terrainAngle).
float MapBlockManager::terrainAngle(vector_3d& pos, vector_3d* normal) {
  const TerrainCorner corner = terrainCorner(pos);
  for (int32_t i = 0; i < 4; i++) {
    const int32_t r = corner.row + (i >> 1), c = corner.col + ((i == 1 || i == 2) ? 1 : 0);
    Assert(r >= 0 && r < GameMap->height && c >= 0 && c < GameMap->width, 0, " Map Tile out of bounds ", nullptr);
  }
  const TerrainTriangle t = terrainTriangle(corner, pos);
  vector_3d n{float(t.nx), float(t.ny), float(t.nz)};
  float angle;
  if (x87Equal(double(n.z), 0.0)) {  // 0x748a6e (C3)
    angle = t.e00;
  } else {
    float v[3] = {n.x, n.y, n.z};
    unit(v);
    n = vector_3d{v[0], v[1], v[2]};
    angle = float(crt_acos(double(n.z)) * 57.2957795132);
  }
  if (normal) *normal = n;
  return angle;
}

// MCX.EXE 2.99.7.2601 @ 0x00748ae0 ?terrainNormal@MapBlockManager@@QAE?AVvector_3d@@AAV2@@Z (MapBlockManager::terrainNormal)
vector_3d MapBlockManager::terrainNormal(vector_3d& pos) {
  const TerrainCorner corner = terrainCorner(pos);
  for (int32_t i = 0; i < 4; i++) {
    const int32_t r = corner.row + (i >> 1), c = corner.col + ((i == 1 || i == 2) ? 1 : 0);
    Assert(r >= 0 && r < GameMap->height && c >= 0 && c < GameMap->width, 0, " Map Tile out of bounds ", nullptr);
  }
  const TerrainTriangle t = terrainTriangle(corner, pos);
  const float* a = t.v1;
  const float* b = t.v2;
  vector_3d n{float(double(b[1]) * double(a[2]) - double(b[2]) * double(a[1])),
              float(double(b[2]) * double(a[0]) - double(a[2]) * double(b[0])),
              float(double(a[1]) * double(b[0]) - double(b[1]) * double(a[0]))};
  if (!(double(n.z) >= 0.0)) {  // 0x748f2e (C0)
    // operator& 0x006649e0
    n = vector_3d{float(double(b[2]) * double(a[1]) - double(b[1]) * double(a[2])),
                  float(double(b[0]) * double(a[2]) - double(b[2]) * double(a[0])),
                  float(double(b[1]) * double(a[0]) - double(b[0]) * double(a[1]))};
  }
  normalize(n);
  return n;
}

// MCX.EXE 2.99.7.2601 @ 0x00748f80 ?terrainElevation@MapBlockManager@@QAEMAAVvector_3d@@@Z (MapBlockManager::terrainElevation)
float MapBlockManager::terrainElevation(vector_3d& pos) { return newTerrainElevation(pos); }

// MCX.EXE 2.99.7.2601 @ 0x00749500 ?generateRandomBlock@MapBlockManager@@QAEXPAUPrecompVertex@@@Z (MapBlockManager::generateRandomBlock)
void MapBlockManager::generateRandomBlock(PrecompVertex* block) {
  const int32_t n = Terrain::verticesBlockSide * Terrain::verticesBlockSide;
  for (int32_t i = 0; i < n; i++) {
    block[i].elevation = uint8_t(GameMap->baseElevation);
    block[i].field1 = 0;
    block[i].tile = 0x29;
    block[i].overlayTile = 0x29;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00748fa0 ?newTerrainElevation@@YAMAAVvector_3d@@@Z (newTerrainElevation)
float newTerrainElevation(vector_3d& pos) {
  const TerrainCorner corner = terrainCorner(pos);
  const int32_t row = corner.row, col = corner.col;
  if (row < 0 || row >= GameMap->height || col < 0 || col >= GameMap->width) return 0.0f;
  if (row + 1 < 0 || row + 1 >= GameMap->height || col + 1 < 0 || col + 1 >= GameMap->width) return 0.0f;
  const MapTile c00 = GameMap->cellAt(row, col);
  const uint32_t overlay = c00.word1 & 0x7f;
  if (overlay == 0x25 || overlay == 0x26 || overlay == 0x27 || overlay == 0x28) {
    uint32_t l00 = (c00.word0 >> 7) & 0x3f;
    const uint32_t l01 = (GameMap->cellAt(row, col + 1).word0 >> 7) & 0x3f;
    const uint32_t l11 = (GameMap->cellAt(row + 1, col + 1).word0 >> 7) & 0x3f;
    const uint32_t l10 = (GameMap->cellAt(row + 1, col).word0 >> 7) & 0x3f;
    if (l01 == l00 && l01 == l11 && l11 == l10) {
      l00++;
    } else {
      if (l00 < l01) l00 = l01;
      if (l00 < l11) l00 = l11;
      if (l00 < l10) l00 = l10;
    }
    return float(double(int32_t(uint32_t(GameMap->baseElevation) + l00)) * double(Terrain::metersPerElevLevel));
  }
  const TerrainPlane t = terrainPlane(corner, pos, false);
  if (t.nz < 0.0f || t.nz > 0.0f) return t.height();  // 0x749434: C3
  return float(t.e00);
}


// MCX.EXE 2.99.7.2601 @ 0x00749540 ??2VertexManager@@SAPAXI@Z (VertexManager::operator_new)
void* VertexManager::operator new(size_t size) noexcept {
  return heapObjectNew(Terrain::terrainHeap, size, 0x24);
}

// MCX.EXE 2.99.7.2601 @ 0x00749560 ??3VertexManager@@SAXPAX@Z (VertexManager::operator_delete)
void VertexManager::operator delete(void* p) { heapObjectDelete(Terrain::terrainHeap, p); }

// MCX.EXE 2.99.7.2601 @ 0x00749580 ??2TerrainTileManager@@SAPAXI@Z (TerrainTileManager::operator_new)
void* TerrainTileManager::operator new(size_t size) noexcept {
  return heapObjectNew(Terrain::terrainHeap, size, 0x24);
}

// MCX.EXE 2.99.7.2601 @ 0x007495a0 ??3TerrainTileManager@@SAXPAX@Z (TerrainTileManager::operator_delete)
void TerrainTileManager::operator delete(void* p) { heapObjectDelete(Terrain::terrainHeap, p); }


PrecompVertex* Vertex::precomp() { return reinterpret_cast<PrecompVertex*>(Terrain::mapBlockManager->at(pVertex)); }

Vertex* TerrainBlock::vertex(int32_t i) {
  return reinterpret_cast<Vertex*>(Terrain::vertexManager->at(vertices[i]));
}

namespace {
constexpr uint32_t SHAPE_TABLE_ID = 0x48414e44;

TerrainTile* cachedTile(int32_t tile) {
  TerrainTiles* tiles = Terrain::terrainTiles;
  if (tile >= tiles->numTiles) return nullptr;
  TerrainTile* entry = &tiles->tiles[tile];
  if (entry->data == NO_TILE) return nullptr;
  if (entry->data == 0) {
    tileCacheMiss++;
    return tiles->readTile(tile);
  }
  tileCacheHits++;
  entry->turn = events.turn;
  return entry;
}

int32_t zoomOffset() {
  const uint32_t half = eye->cameraScale == 1 ? 1u : 0u;
  return half == 1 ? Terrain::terrainTiles->halfTiles : Terrain::terrainTiles->field04;
}

uint32_t visibleCorners(TerrainBlock& b) {
  uint32_t visible = 0;
  for (int32_t i = 0; i < 4; i++) {
    const uint32_t pos = b.vertex(i)->posTile;
    const uint32_t col = pos & 0xffff, row = uint32_t(int32_t(pos) >> 16);
    ByteFlag* now = homeTeam->alignment != -1 ? Terrain::terrainVisibleBits : Terrain::ClanVisibleBits;
    if (now->getFlag(row, col) != 0) visible++;
    BitFlag* seen = homeTeam->alignment == -1 ? Terrain::ClanSeenBits : Terrain::ISSeenBits;
    (void)seen->getFlag(row, col);
  }
  return visible;
}

uint8_t* hazeTable(int32_t hazeLevel, uint32_t visible) {
  const int32_t inc = eye->hazeInc * int32_t(visible);
  const int32_t level = hazeLevel < 0 && inc + hazeLevel > 0 ? 0 : hazeLevel + inc;
  return gamePalette->getHazePalette(level);
}

uint8_t* const FOGGED = reinterpret_cast<uint8_t*>(intptr_t(-1));
}

// UPGRADE (sharp ground): docs/sharp-terrain.md
uint32_t terrainCornersSeen(TerrainBlock& b) { return visibleCorners(b); }
uint8_t* terrainHazeTable(int32_t hazeLevel, uint32_t visible) { return hazeTable(hazeLevel, visible); }

// MCX.EXE 2.99.7.2601 @ 0x007495c0 ?init@TerrainBlock@@QAEJPAVVertex@@000@Z (TerrainBlock::init)
int32_t TerrainBlock::init(Vertex* topLeft, Vertex* topRight, Vertex* bottomRight, Vertex* bottomLeft) {
  VertexManager* m = Terrain::vertexManager;
  vertices[0] = m->addressOf(topLeft);
  vertices[1] = m->addressOf(topRight);
  vertices[2] = m->addressOf(bottomRight);
  vertices[3] = m->addressOf(bottomLeft);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x007495e0 ?draw@TerrainBlock@@QAEXJE@Z (TerrainBlock::draw)
void TerrainBlock::draw(int32_t hazeLevel, uint8_t /*pass*/) {
  Vertex* v0 = vertex(0);
  int32_t redraws = v0->redraw + vertex(1)->redraw + vertex(2)->redraw + vertex(3)->redraw;
  if (v0->clipped + vertex(1)->clipped + vertex(2)->clipped + vertex(3)->clipped == 4) return;
  uint8_t* table = nullptr;
  bool fogged = true;
  if (hazeLevel != 0x7fff) {
    const uint32_t visible = visibleCorners(*this);
    if (visible != visibleCount) {
      redraws++;
      for (int32_t i = 0; i < 4; i++) vertex(i)->moved = 1;
    }
    if (visible != 4) table = hazeTable(hazeLevel, visible);
    fogged = visible == 0;
  }
  if (fogged) table = FOGGED;
  tileCacheReqs++;
  const int32_t number = v0->precomp()->tile;
  TerrainTile* entry = number < 0 ? nullptr : cachedTile(number + zoomOffset());
  TerrainTiles* tiles = Terrain::terrainTiles;
  tile = entry == nullptr ? 0 : tiles->tileHeap->addressOf(entry);
  numTerrainFaces++;
  if (entry != nullptr && entry->data != 0 && redraws != 0)
    VFX_nTile_draw(globalPane, tiles->picture(*entry), v0->px, v0->py, table);
}

// MCX.EXE 2.99.7.2601 @ 0x00749860 ?drawOverlay@TerrainBlock@@QAEXJE@Z (TerrainBlock::drawOverlay)
void TerrainBlock::drawOverlay(int32_t hazeLevel, uint8_t /*pass*/) {
  Vertex* v0 = vertex(0);
  Vertex* v1 = vertex(1);
  Vertex* v2 = vertex(2);
  Vertex* v3 = vertex(3);
  if (v0->clipped + v1->clipped + v2->clipped + v3->clipped == 4) return;
  if (hazeLevel == 0x7fff) return;
  const uint32_t visible = visibleCorners(*this);
  if (visible != visibleCount) visibleCount = uint8_t(visible);
  uint8_t* table = nullptr;
  if (visible != 4) table = hazeTable(hazeLevel, visible);
  if (visible == 0) return;
  numTerrainFaces++;
  TerrainTiles* tiles = Terrain::terrainTiles;
  const int32_t offset = zoomOffset();
  auto drawShape = [&](TerrainTile* entry) {
    uint8_t* picture = entry == nullptr ? nullptr : tiles->picture(*entry);
    if (picture == nullptr) return true;
    uint32_t id;
    std::memcpy(&id, picture, 4);
    if (id != SHAPE_TABLE_ID) return false;
    fastShapeDraw(globalPane, picture, 0, v0->px, v0->py, table, 0);
    return true;
  };
  tileCacheReqs++;
  PrecompVertex* p0 = v0->precomp();
  const int32_t number = p0->overlayTile;
  TerrainTile* entry = number < 0 ? nullptr : cachedTile(number + offset);
  overlay = entry == nullptr ? 0 : tiles->tileHeap->addressOf(entry);
  if (!drawShape(entry)) return;
  const int32_t bms = Terrain::blocksMapSide, vbs = Terrain::verticesBlockSide;
  const int32_t col = (v0->blockNum % bms) * vbs + v0->vertexNum % vbs;
  const int32_t row = (v0->blockNum / bms) * vbs + v0->vertexNum / vbs;
  Assert(row >= 0 && row < GameMap->height && col >= 0 && col < GameMap->width, 0, " bldng MapTile Out of Bounds ");
  const uint32_t word1 = GameMap->cellAt(row, col).word1;
  const uint32_t clanEdge = word1 >> 13 & 3, isEdge = word1 >> 11 & 3;
  auto drawEdge = [&]() {
    const uint8_t e0 = p0->elevation, e1 = v1->precomp()->elevation, e3 = v3->precomp()->elevation,
                  e2 = v2->precomp()->elevation;
    const uint8_t top = e1 <= e0 ? e1 : e0, bottom = e3 <= e2 ? e3 : e2;
    int32_t lowest;
    if (top < bottom) lowest = e0 < e1 ? e0 : e1;
    else lowest = e3 <= e2 ? e3 : e2;
    tileCacheReqs++;
    const int32_t edge = ((e0 * 3 + e1) * 3 + e2) * 3 - lowest * 40 + 0xed1 + e3;
    if (edge < 0) return true;
    return drawShape(cachedTile(edge + offset));
  };
  bool cliff = false;
  if (homeTeam == innerSphereTeam) {
    if (isEdge == 2 && !drawEdge()) return;
    if (homeTeam != innerSphereTeam || events.scenario->godMode != 0) {
      if (clanEdge == 2) {
        if (!drawEdge()) return;
      } else if (clanEdge == 3) {
        cliff = true;
      }
    } else if (clanEdge == 3) {
      cliff = true;
    }
  } else if (clanEdge == 2) {
    if (!drawEdge()) return;
  } else if (clanEdge == 3) {
    cliff = true;
  }
  if (!cliff && isEdge != 3) return;
  tileCacheReqs++;
  drawShape(cachedTile(offset + 0xf21));
}

// MCX.EXE 2.99.7.2601 @ 0x00749ee0 ?drawLine@TerrainBlock@@QAEXJH@Z (TerrainBlock::drawLine)
void TerrainBlock::drawLine(int32_t color, int32_t /*pass*/) {
  Vertex* v[4] = {vertex(0), vertex(1), vertex(2), vertex(3)};
  if (v[0]->clipped + v[1]->clipped + v[2]->clipped + v[3]->clipped == 4) return;
  for (int32_t i = 0; i < 4; i++) {
    const Vertex* a = v[i];
    const Vertex* b = v[(i + 1) & 3];
    const vector_2d from{float(a->px), float(a->py)}, to{float(b->px), float(b->py)};
    ElementList->add(new LineElement(from, to, color, nullptr, v[0]->py, -1));
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0074a0a0 ?drawHaze@TerrainBlock@@QAEXJE@Z (TerrainBlock::drawHaze)
void TerrainBlock::drawHaze(int32_t, uint8_t) {}
