#include "Terrain/terrain.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

#include "Camera/camera.h"
#include "Engine/bitflag.h"
#include "Engine/ceglist.h"
#include "Engine/celement.h"
#include "Engine/elements.h"
#include "Lib/Cident.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "iface/iface.h"
#include "Terrain/terrmap.h"
#include "Terrain/terrtxm.h"
#include "Terrain/vertex.h"
#include "Object/objblck.h"
#include "ai/move.h"
#include "crt/ftol.h"
#include "Vfx/sprites.h"
#include "Vfx/vfx.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "mission/scenario.h"
#include "crt/x87trig.h"

int32_t Terrain::verticesBlockSide = 0;
int32_t Terrain::blocksMapSide = 0;
int32_t Terrain::blocksToCache = 0;
int32_t Terrain::totalBlocks = 0;
int32_t Terrain::totalVertices = 0;
int32_t Terrain::visibleVerticesPerSide = 0;
int32_t Terrain::visibleBlocksPerSide = 0;
float Terrain::metersPerElevLevel = 0;
float Terrain::metersPerVertex = 0;
float Terrain::OneOvermetersPerVertex = 0;
float Terrain::OneOververticesBlockSide = 0;
int32_t Terrain::verticesMapSide = 0;
float Terrain::metersPerVertexDivMAPCELL_DIM = 0;
float Terrain::metersMapSide = 0;
float Terrain::metersBlockSide = 0;
UserHeap* Terrain::terrainHeap = nullptr;
PANE* Terrain::terrainPane = nullptr;
WINDOW* Terrain::terrainWindow = nullptr;
char* Terrain::terrainName = nullptr;
int32_t* Terrain::screenPosX = nullptr;
int32_t* Terrain::screenPosY = nullptr;
int32_t* Terrain::blockOffsets = nullptr;
int32_t Terrain::currentPass = 0;
int32_t Terrain::forceRedraw = 1;
MapBlockManager* Terrain::mapBlockManager = nullptr;
void* Terrain::terrainObjectManager = nullptr;
TerrainTiles* Terrain::terrainTiles = nullptr;
VertexManager* Terrain::vertexManager = nullptr;
TerrainTileManager* Terrain::terrainTileManager = nullptr;
TacticalMap* Terrain::terrainTacticalMap = nullptr;
ByteFlag* Terrain::terrainVisibleBits = nullptr;
BitFlag* Terrain::ISSeenBits = nullptr;
ByteFlag* Terrain::ClanVisibleBits = nullptr;
BitFlag* Terrain::ClanSeenBits = nullptr;
vector_3d Terrain::mapTopLeft3d100{};
vector_3d Terrain::mapTopLeft3d50{};
vector_2d Terrain::mapTopLeft2d100{};
vector_2d Terrain::mapTopLeft2d50{};

Terrain* land = nullptr;
vector_2d prevPosition{};
uint32_t blockMemSize = 0;
int32_t usedBlockList[0x144];
int32_t moverBlockList[0x144];
int32_t visualRangeTable[256];
TerrainHooks terrainHooks;

int32_t terrainObjectBlocksInit(const char* name) {
  return static_cast<ObjectBlockManager*>(Terrain::terrainObjectManager)->init(name);  // 0x0068d180
}
void terrainObjectBlocksDestroy() {
  static_cast<ObjectBlockManager*>(Terrain::terrainObjectManager)->destroy();  // 0x0068d120
}
void terrainObjectBlocksUpdateAll() {
  static_cast<ObjectBlockManager*>(Terrain::terrainObjectManager)->updateAllObjects();  // 0x0068dc90
}

namespace {
constexpr int32_t NO_RAM_FOR_TERRAIN = -0x4555fff0;  // 0xbaaa0010
constexpr int32_t LIST_LONGS = 0x144;

void vertexOf(const vector_3d& pos, int32_t& col, int32_t& row) {
  const double over = Terrain::OneOvermetersPerVertex;
  const float fromTop = float(double(Terrain::mapTopLeft3d100.y) - double(pos.y));
  const float c = float(std::floor(over * (double(pos.x) - double(Terrain::mapTopLeft3d100.x))));
  const float r = float(std::floor(over * double(fromTop)));
  col = crt_ftol(std::floor(double(c)));
  row = crt_ftol(std::floor(double(r)));
}

void addToList(int32_t* list, int32_t block) {
  for (int32_t i = 0; i < LIST_LONGS; i++) {
    if (list[i] == block) return;
    if (list[i] == -1) {
      list[i] = block;
      return;
    }
  }
}

void clearOne(int32_t* list) {
  if (blockMemSize == 0) blockMemSize = 0x510;
  // FIX (A): docs/fixes.md (clearList).
  std::memset(list, 0xff, blockMemSize < sizeof(usedBlockList) ? blockMemSize : sizeof(usedBlockList));
}
}

// MCX.EXE 2.99.7.2601 @ 0x0073b1f0 ?RevealAll@@YAXXZ (RevealAll)
void RevealAll() {
  if (land == nullptr) return;
  vector_3d middle{0.0f, 0.0f, 0.0f};
  vector_3d facing{0.0f, 0.0f, 0.0f};
  land->markRadiusSeen(middle, facing, 360.0f, 10000.0f, 1);
}

// MCX.EXE 2.99.7.2601 @ 0x0073b240 ?addBlockToList@@YAXJ@Z (addBlockToList)
void addBlockToList(int32_t block) { addToList(usedBlockList, block); }

// MCX.EXE 2.99.7.2601 @ 0x0073b280 ?addMoverToList@@YAXJ@Z (addMoverToList)
void addMoverToList(int32_t block) { addToList(moverBlockList, block); }

// MCX.EXE 2.99.7.2601 @ 0x0073b2c0 ?clearList@@YAXXZ (clearList)
void clearList() { clearOne(usedBlockList); }

// MCX.EXE 2.99.7.2601 @ 0x0073b2f0 ?clearMoverList@@YAXXZ (clearMoverList)
void clearMoverList() { clearOne(moverBlockList); }

// MCX.EXE 2.99.7.2601 @ 0x0073b320 ?getTerrainWindow@Terrain@@QAEPAVTerrainWindow@@J@Z (Terrain::getTerrainWindow)
TerrainWindow* Terrain::getTerrainWindow(int32_t window) { return &windows[window]; }

// MCX.EXE 2.99.7.2601 @ 0x0073b340 ?init@Terrain@@UAEXXZ (Terrain::init)
void Terrain::init() {
  field0c = -1;
  field08 = 0;
  field10 = 0;
  windows = nullptr;
  numberOfWindows = 0;
  field04 = 1;
  field20 = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0073b360 ?init@Terrain@@QAEJPAD@Z (Terrain::init)
int32_t Terrain::init(const char* name) {
  clearList();
  clearMoverList();
  const size_t length = std::strlen(name);
  terrainName = static_cast<char*>(::operator new(length + 1));
  std::strncpy(terrainName, name, length);
  terrainName[length] = '\0';
  FullPathFileName fitName;
  fitName.init(terrainPath, name, ".fit");
  FitIniFile fit;
  int32_t result = fit.open(fitName, READ, 50);
  if (result != 0) return result;
  if ((result = fit.seekBlock("TerrainData")) != 0) return result;
  if ((result = fit.readIdLong("VerticesBlockSide", verticesBlockSide)) != 0) return result;
  if ((result = fit.readIdLong("BlocksMapSide", blocksMapSide)) != 0) return result;
  if ((result = fit.readIdFloat("MetersPerElevLevel", metersPerElevLevel)) != 0) return result;
  if ((result = fit.readIdFloat("MetersPerVertex", metersPerVertex)) != 0) return result;
  if ((result = fit.readIdLong("VisibleVerticesPerSide", visibleVerticesPerSide)) != 0) return result;
  if ((result = fit.readIdLong("NumberOfWindows", numberOfWindows)) != 0) return result;
  if ((result = fit.readIdULong("TerrainHeapSize", terrainHeapSize)) != 0) return result;
  if ((result = fit.seekBlock("TileData")) != 0) return result;
  uint32_t tileHeapSize = 0;
  if ((result = fit.readIdULong("TerrainTileHeapSize", tileHeapSize)) != 0) return result;
  char tileFileName[80];
  if ((result = fit.readIdString("TerrainTileFile", tileFileName, 0x4f)) != 0) return result;
  if (terrainHooks.sizes) terrainHooks.sizes(&visibleVerticesPerSide, &tileHeapSize);  // UPGRADE (widescreen): docs/widescreen-missions.md (0x0073b360, after the FIT)

  terrainHeap = new UserHeap;
  terrainHeapSize = uint32_t((verticesBlockSide * verticesBlockSide * 8 + 4) * blocksMapSide * blocksMapSide) +
                    0x18 + terrainHeapSize / 100;
  terrainHeap->init(terrainHeapSize, nullptr);
  totalBlocks = blocksMapSide * blocksMapSide;
  totalVertices = verticesBlockSide * verticesBlockSide;
  const int32_t mapVertices = totalBlocks * totalVertices;
  screenPosX = static_cast<int32_t*>(terrainHeap->malloc(uint32_t(mapVertices) * 4));
  screenPosY = static_cast<int32_t*>(terrainHeap->malloc(uint32_t(mapVertices) * 4));
  for (int32_t i = 0; i < mapVertices; i++) screenPosX[i] = 0x11111111;
  blockOffsets = static_cast<int32_t*>(terrainHeap->malloc(uint32_t(totalBlocks) * 4));
  for (int32_t i = 0; i < totalBlocks; i++) blockOffsets[i] = i * totalVertices;

  terrainTiles = new TerrainTiles;
  result = terrainTiles->init(tileFileName, int32_t(tileHeapSize));
  if (result != 0) return result;
  terrainTiles->preload(name);

  visibleBlocksPerSide =
      crt_ftol(std::floor(double(visibleVerticesPerSide) / double(verticesBlockSide) + 0.5));
  if ((visibleBlocksPerSide & 1) == 0) visibleBlocksPerSide++;
  if (visibleBlocksPerSide < 3) visibleBlocksPerSide = 3;
  const int32_t side = blocksMapSide * verticesBlockSide;
  metersBlockSide = float(double(verticesBlockSide) * double(metersPerVertex));
  metersMapSide = float(double(blocksMapSide) * double(metersBlockSide));
  OneOvermetersPerVertex = float(1.0 / double(metersPerVertex));
  blocksToCache = numberOfWindows * visibleBlocksPerSide * visibleBlocksPerSide;
  metersPerVertexDivMAPCELL_DIM = float(double(metersPerVertex) * double(0.33333334f));
  OneOververticesBlockSide = float(1.0 / double(verticesBlockSide));
  verticesMapSide = side >> 1;
  mapTopLeft3d100.x = metersMapSide * -0.5f;
  mapTopLeft3d100.y = metersMapSide * 0.5f;

  terrainVisibleBits = new ByteFlag;
  ISSeenBits = new BitFlag;
  ClanVisibleBits = new ByteFlag;
  ClanSeenBits = new BitFlag;
  terrainVisibleBits->init(uint32_t(side), uint32_t(side), 0);
  ISSeenBits->init(uint32_t(side), uint32_t(side), 0);
  ClanVisibleBits->init(uint32_t(side), uint32_t(side), 0);
  ClanSeenBits->init(uint32_t(side), uint32_t(side), 0);
  windows = new TerrainWindow[size_t(numberOfWindows)];

  mapBlockManager = new MapBlockManager;
  if (mapBlockManager == nullptr) return NO_RAM_FOR_TERRAIN;  // FIX (A): docs/fixes.md (Terrain::init).
  result = mapBlockManager->init(name, totalBlocks, totalVertices * 8);
  if (result != 0) return result;
  mapTopLeft3d100.z = mapBlockManager->getTopLeftElevation();

  const int32_t vertexBytes = visibleVerticesPerSide * visibleVerticesPerSide * 0x18;
  vertexManager = new VertexManager;
  if (vertexManager == nullptr) return NO_RAM_FOR_TERRAIN;  // FIX (A): docs/fixes.md (Terrain::init).
  if (vertexManager->windowVertices == nullptr) {
    if ((result = vertexManager->createHeap(uint32_t((vertexBytes + 4) * numberOfWindows))) != 0) return result;
    if ((result = vertexManager->commitHeap(0)) != 0) return result;
    vertexManager->windowVertices = reinterpret_cast<uint32_t*>(vertexManager->getHeapPtr());
    for (int32_t i = 0; i < numberOfWindows; i++)
      vertexManager->windowVertices[i] =
          vertexManager->addressOf(vertexManager->getHeapPtr() + numberOfWindows * 4 + i * vertexBytes);
  }
  const int32_t tileBytes = visibleVerticesPerSide * visibleVerticesPerSide * 0x1c;
  terrainTileManager = new TerrainTileManager;
  if (terrainTileManager == nullptr) return NO_RAM_FOR_TERRAIN;  // FIX (A): docs/fixes.md (Terrain::init).
  if (terrainTileManager->windowTiles == nullptr) {
    if ((result = terrainTileManager->createHeap(uint32_t((tileBytes + 4) * numberOfWindows))) != 0) return result;
    if ((result = terrainTileManager->commitHeap(0)) != 0) return result;
    terrainTileManager->windowTiles = reinterpret_cast<uint32_t*>(terrainTileManager->getHeapPtr());
    for (int32_t i = 0; i < numberOfWindows; i++)
      terrainTileManager->windowTiles[i] =
          terrainTileManager->addressOf(terrainTileManager->getHeapPtr() + i * tileBytes + numberOfWindows * 4);
  }

  terrainObjectManager = ::operator new(sizeof(ObjectBlockManager));  // 0x73bb74: 0x18 bytes; FIX (A): docs/fixes.md (Terrain::init)
  std::memset(terrainObjectManager, 0, sizeof(ObjectBlockManager));
  if (terrainHooks.objectBlocksInit && (result = terrainHooks.objectBlocksInit(name)) != 0) return result;
  terrainTacticalMap = new TacticalMap;  // 0x73bbc9, ctor 0x73bbdc
  const bool real = terrainHooks.tacticalMapInit == nullptr;  // FIX (A): docs/fixes.md (TerrainHooks::tacticalMapInit)
  if ((result = real ? terrainTacticalMap->init(0, 0) : terrainHooks.tacticalMapInit(terrainTacticalMap)) != 0)
    return result;  // 0x73bbee
  // 0x73bc14; FIX (A): docs/fixes.md (Terrain::init): with no interface the original writes through address 0.
  if (events.theInterface != nullptr) events.theInterface->tacMap = terrainTacticalMap;
  if (real) {
    events.screenWindow->addChild(terrainTacticalMap);  // 0x73bc2e
    terrainTacticalMap->draw();                         // 0x73bc39
  }
  fit.close();

  const float s = float(crtSin(0.523598775597));
  const float c = float(crtCos(0.523598775597));
  prevPosition = vector_2d{0.0f, 0.0f};
  field2c = 0;
  viewSin = s;
  viewCos = c;
  const vector_3d& tl = mapTopLeft3d100;
  mapTopLeft2d100.x = float(double(tl.x) * double(c) + double(tl.y) * double(c));
  mapTopLeft2d100.y = float(double(tl.x) * double(s) - double(tl.y) * double(s));
  mapTopLeft3d50.x = tl.x * 0.5f;
  mapTopLeft3d50.y = tl.y * 0.5f;
  mapTopLeft3d50.z = tl.z * 0.5f;
  const vector_3d& h = mapTopLeft3d50;
  mapTopLeft2d50.x = float(double(h.x) * double(c) + double(h.y) * double(c));
  mapTopLeft2d50.y = float(double(h.x) * double(s) - double(h.y) * double(s));
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0073bdb0 ?destroy@Terrain@@UAEXXZ (Terrain::destroy)
void Terrain::destroy() {
  if (terrainTiles) {
    terrainTiles->destroy();
    delete terrainTiles;
    terrainTiles = nullptr;
  }
  delete[] windows;
  windows = nullptr;
  delete mapBlockManager;
  mapBlockManager = nullptr;
  if (terrainObjectManager) {
    if (terrainHooks.objectBlocksDestroy) terrainHooks.objectBlocksDestroy();
    ::operator delete(terrainObjectManager);
  }
  terrainObjectManager = nullptr;
  if (vertexManager) {
    vertexManager->HeapManager::destroy();
    vertexManager->field1c = 0;
    vertexManager->windowVertices = nullptr;
    delete vertexManager;
  }
  vertexManager = nullptr;
  if (terrainTileManager) {
    terrainTileManager->HeapManager::destroy();
    terrainTileManager->field1c = 0;
    terrainTileManager->windowTiles = nullptr;
    delete terrainTileManager;
  }
  terrainTileManager = nullptr;
  if (terrainVisibleBits) {
    terrainVisibleBits->destroy();
    delete terrainVisibleBits;
  }
  terrainVisibleBits = nullptr;
  if (ISSeenBits) {
    ISSeenBits->destroy();
    delete ISSeenBits;
  }
  ISSeenBits = nullptr;
  if (ClanVisibleBits) {
    ClanVisibleBits->destroy();
    delete ClanVisibleBits;
  }
  ClanVisibleBits = nullptr;
  if (ClanSeenBits) {
    ClanSeenBits->destroy();
    delete ClanSeenBits;
  }
  ClanSeenBits = nullptr;
  if (terrainTacticalMap) {
    terrainTacticalMap->destroy();  // vtable +0x8
    delete terrainTacticalMap;
    terrainTacticalMap = nullptr;
  }
  if (terrainHeap) {
    terrainHeap->destroy();
    delete terrainHeap;
    terrainHeap = nullptr;
  }
  ::operator delete(terrainName);
  terrainName = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0073c040 ?setOverlayTile@Terrain@@QAEXJJJ@Z (Terrain::setOverlayTile)
void Terrain::setOverlayTile(int32_t block, int32_t vertex, int32_t tile) {
  mapBlockManager->setOverlayTile(block, vertex, tile);
}

// MCX.EXE 2.99.7.2601 @ 0x0073c060 ?getOverlayTile@Terrain@@QAEJJJ@Z (Terrain::getOverlayTile)
int32_t Terrain::getOverlayTile(int32_t block, int32_t vertex) { return mapBlockManager->getOverlayTile(block, vertex); }

// MCX.EXE 2.99.7.2601 @ 0x0073c080 ?setTile@Terrain@@QAEXJJJ@Z (Terrain::setTile)
void Terrain::setTile(int32_t block, int32_t vertex, int32_t tile) { mapBlockManager->setTile(block, vertex, tile); }

// MCX.EXE 2.99.7.2601 @ 0x0073c0a0 ?getTile@Terrain@@QAEJJJ@Z (Terrain::getTile)
int32_t Terrain::getTile(int32_t block, int32_t vertex) { return mapBlockManager->getTile(block, vertex); }

// MCX.EXE 2.99.7.2601 @ 0x0073c340 ?getTerrainElevation@Terrain@@QAEMAAVvector_3d@@@Z (Terrain::getTerrainElevation)
float Terrain::getTerrainElevation(vector_3d& pos) { return mapBlockManager->terrainElevation(pos); }

// MCX.EXE 2.99.7.2601 @ 0x0073c360 ?getTerrainAngle@Terrain@@QAEMAAVvector_3d@@PAV2@@Z (Terrain::getTerrainAngle)
float Terrain::getTerrainAngle(vector_3d& pos, vector_3d* normal) { return mapBlockManager->terrainAngle(pos, normal); }

// MCX.EXE 2.99.7.2601 @ 0x0073c380 ?getTerrainNormal@Terrain@@QAE?AVvector_3d@@AAV2@@Z (Terrain::getTerrainNormal)
vector_3d Terrain::getTerrainNormal(vector_3d& pos) { return mapBlockManager->terrainNormal(pos); }

// MCX.EXE 2.99.7.2601 @ 0x0073c3c0 ?updateAllObjects@Terrain@@QAEXXZ (Terrain::updateAllObjects)
void Terrain::updateAllObjects() {
  if (terrainHooks.objectBlocksUpdateAll) terrainHooks.objectBlocksUpdateAll();
}

// MCX.EXE 2.99.7.2601 @ 0x0073c3d0 ?markSeen@Terrain@@QAEXAAVvector_3d@@0MME@Z (Terrain::markSeen)
// FIX (A): docs/fixes.md (Terrain::markSeen).
void Terrain::markSeen(vector_3d& pos, vector_3d& /*facing*/, float arc, float /*range*/, uint8_t who) {
  if (arc < 360.0f || arc > 360.0f) return;  // 0x73c3e4 (C3)
  int32_t col, row;
  vertexOf(pos, col, row);
  uint32_t levels[4];
  const int32_t rows[4] = {row, row, row + 1, row + 1};
  const int32_t cols[4] = {col, col + 1, col + 1, col};
  for (int32_t i = 0; i < 4; i++) {
    Assert(rows[i] >= 0 && rows[i] < GameMap->height && cols[i] >= 0 && cols[i] < GameMap->width, 0,
           " Map Tile out of bounds ", nullptr);
    levels[i] = (GameMap->cellAt(rows[i], cols[i]).word0 >> 7) & 0x3f;
  }
  uint32_t top = levels[0];
  for (int32_t i = 1; i < 4; i++)
    if (top < levels[i]) top = levels[i];
  ByteFlag* bits = who == 1 ? terrainVisibleBits : ClanVisibleBits;
  bits->setCircle(uint32_t(col), uint32_t(row), uint32_t(visualRangeTable[top]));
}

// MCX.EXE 2.99.7.2601 @ 0x0073c600 ?markRadiusSeen@Terrain@@QAEXAAVvector_3d@@0MME@Z (Terrain::markRadiusSeen)
void Terrain::markRadiusSeen(vector_3d& pos, vector_3d& /*facing*/, float arc, float range, uint8_t who) {
  if (arc < 360.0f || arc > 360.0f) return;  // 0x73c616 (C3)
  const float vertices = float(double(worldUnitsPerMeter) * double(range) * double(OneOvermetersPerVertex));
  int32_t col, row;
  vertexOf(pos, col, row);
  ByteFlag* bits = who == 1 ? terrainVisibleBits : ClanVisibleBits;
  bits->setCircle(uint32_t(col), uint32_t(row), uint32_t(crt_ftol(vertices)));
}

// MCX.EXE 2.99.7.2601 @ 0x0073c6e0 ?flipBuffers@Terrain@@QAEXXZ (Terrain::flipBuffers)
void Terrain::flipBuffers() {}

// MCX.EXE 2.99.7.2601 @ 0x0073c6f0 ?copyBuffers@Terrain@@QAEXJJ@Z (Terrain::copyBuffers)
void Terrain::copyBuffers(int32_t, int32_t) {}

// MCX.EXE 2.99.7.2601 @ 0x0073c700 ??2TerrainWindow@@SAPAXI@Z (TerrainWindow::operator_new)
void* TerrainWindow::operator new(size_t size) noexcept { return heapObjectNew(Terrain::terrainHeap, size, 0x34); }

// MCX.EXE 2.99.7.2601 @ 0x0073c720 ??3TerrainWindow@@SAXPAX@Z (TerrainWindow::operator_delete)
void TerrainWindow::operator delete(void* p) { heapObjectDelete(Terrain::terrainHeap, p); }

// MCX.EXE 2.99.7.2601 @ 0x0073c7d0 ?destroy@TerrainWindow@@QAEXXZ (TerrainWindow::destroy)
void TerrainWindow::destroy() {
  camera = nullptr;
  cameraActive = 0;
  vertices = nullptr;
  tiles = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0073c7e0 ?cameraIsActive@TerrainWindow@@QAEHXZ (TerrainWindow::cameraIsActive)
int32_t TerrainWindow::cameraIsActive() { return camera == nullptr ? 0 : camera->active; }

// MCX.EXE 2.99.7.2601 @ 0x0073c800 ?getTerrainElevation@TerrainWindow@@QAEMAAVvector_3d@@@Z (TerrainWindow::getTerrainElevation)
float TerrainWindow::getTerrainElevation(vector_3d& pos) { return Terrain::mapBlockManager->terrainElevation(pos); }

// MCX.EXE 2.99.7.2601 @ 0x0073c890 ?markSeen@TerrainWindow@@QAEXAAVvector_3d@@0MME@Z (TerrainWindow::markSeen)
void TerrainWindow::markSeen(vector_3d& pos, vector_3d& facing, float arc, float range, uint8_t who) {
  Terrain::mapBlockManager->markSeen(&topLeft, vertices, pos, facing, arc, range, who);
}


int32_t drawTerrainTiles = 1;
int32_t drawTerrainOverlays = 1;
int32_t useOldProject = 0;
int32_t useNonIntegerAdditive = 0;
int32_t projectAll = 0;
uint8_t forceAlways = 0;
int32_t numTerrainFaces = 0;

// MCX.EXE 2.99.7.2601 @ 0x0073bfa0 ?newWindow@Terrain@@QAEPAVTerrainWindow@@PAVCamera@@@Z (Terrain::newWindow)
TerrainWindow* Terrain::newWindow(Camera* camera) {
  for (int32_t i = 0; i < numberOfWindows; i++)
    if (windows[i].camera == nullptr && windows[i].init(camera, i) == 0) return &windows[i];
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x0073c000 ?killWindow@Terrain@@QAEXPAVCamera@@@Z (Terrain::killWindow)
void Terrain::killWindow(Camera* camera) {
  for (int32_t i = 0; i < numberOfWindows; i++)
    if (windows[i].camera == camera) windows[i].destroy();
}

// MCX.EXE 2.99.7.2601 @ 0x0073c030 ?update@Terrain@@QAEJXZ (Terrain::update)
int32_t Terrain::update() {
  windows[0].update(0);
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x0073c0c0 ?projectTerrain@Terrain@@QAEXAAVvector_3d@@AAVvector_2d@@1@Z (Terrain::projectTerrain)
void Terrain::projectTerrain(vector_3d& pos, vector_2d& screen100, vector_2d& screen50) {
  auto project = [this](double x, double y, float z, const vector_3d& topLeft, const vector_2d& topLeft2d,
                        vector_2d& out) {
    const float down = float(double(topLeft.y) - y);
    const double right = x - double(topLeft.x);
    const int32_t sx = int16_t(crt_ftol(std::floor((right - double(down)) * double(viewCos))));
    out.x = float(double(sx) + double(topLeft2d.x));
    const int32_t sy = int16_t(crt_ftol(std::floor((double(float(right)) + double(down)) * double(viewSin))));
    const int32_t sz = int16_t(crt_ftol(std::floor(double(z))));
    out.y = float((double(topLeft2d.y) - double(sz)) + double(sy));
  };
  project(pos.x, pos.y, pos.z, mapTopLeft3d100, mapTopLeft2d100, screen100);
  project(double(pos.x) * 0.5, double(pos.y) * 0.5, float(double(pos.z) * 0.5), mapTopLeft3d50, mapTopLeft2d50,
          screen50);
}

// MCX.EXE 2.99.7.2601 @ 0x0073c230 ?render@Terrain@@QAEXJEPAVCamera@@@Z (Terrain::render)
void Terrain::render(int32_t hazeLevel, uint8_t pass, Camera* camera) {
  for (int32_t i = 0; i < numberOfWindows; i++)
    if (windows[i].camera == camera) windows[i].render(hazeLevel, pass);
}

// MCX.EXE 2.99.7.2601 @ 0x0073c270 ?renderHaze@Terrain@@QAEXJE@Z (Terrain::renderHaze)
void Terrain::renderHaze(int32_t hazeLevel, uint8_t pass) {
  for (int32_t i = 0; i < numberOfWindows; i++)
    if (windows[i].cameraIsActive()) windows[i].renderHaze(hazeLevel, pass);
}

// MCX.EXE 2.99.7.2601 @ 0x0073c2b0 ?drawTopView@Terrain@@QAEXXZ (Terrain::drawTopView)
void Terrain::drawTopView() {
  for (int32_t i = 0; i < numberOfWindows; i++)
    if (windows[i].cameraIsActive()) windows[i].drawTopView();
}

// MCX.EXE 2.99.7.2601 @ 0x0073c2e0 ?drawVertices@Terrain@@QAEXXZ (Terrain::drawVertices)
void Terrain::drawVertices() {
  for (int32_t i = 0; i < numberOfWindows; i++)
    if (windows[i].cameraIsActive()) windows[i].drawVertices();
}

// MCX.EXE 2.99.7.2601 @ 0x0073c310 ?drawLines@Terrain@@QAEXXZ (Terrain::drawLines)
void Terrain::drawLines() {
  for (int32_t i = 0; i < numberOfWindows; i++)
    if (windows[i].cameraIsActive()) windows[i].drawLines();
}

// MCX.EXE 2.99.7.2601 @ 0x0073c740 ?init@TerrainWindow@@QAEJPAVCamera@@J@Z (TerrainWindow::init)
int32_t TerrainWindow::init(Camera* cam, int32_t number) {
  VertexManager* vm = Terrain::vertexManager;
  TerrainTileManager* tm = Terrain::terrainTileManager;
  camera = cam;
  cameraActive = cam->active;
  const uint32_t vertexAddress = vm->windowVertices[number];
  vertices = vertexAddress == 0 ? nullptr : reinterpret_cast<Vertex*>(vm->at(vertexAddress));
  if (vertexAddress == 0) return -0x4555fff2;
  const uint32_t tileAddress = tm->windowTiles[number];
  tiles = tileAddress == 0 ? nullptr : reinterpret_cast<TerrainBlock*>(tm->at(tileAddress));
  if (tileAddress == 0) return -0x4555fff1;
  windowNumber = number;
  int32_t result = update(1);
  if (result == -0x5405213) {
    Terrain::mapBlockManager->makeLists(vertices, numVertices, tiles, numTiles, windowNumber);
    result = 0;
  }
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x0073c820 ?getVertexScreenPos@TerrainWindow@@QAEHJJAAVvector_2d@@@Z (TerrainWindow::getVertexScreenPos)
int32_t TerrainWindow::getVertexScreenPos(int32_t block, int32_t vertex, vector_2d& screen) {
  if (vertices != nullptr && numVertices != 0) {
    for (int32_t i = 0; i < numVertices; i++) {
      const Vertex& v = vertices[i];
      if (v.blockNum == block && v.vertexNum == vertex) {
        screen.x = float(v.px);
        screen.y = float(v.py);
        return 1;
      }
    }
  }
  screen.x = -10000.0f;
  screen.y = -10000.0f;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0073c8c0 ?cameraShowsPosition@TerrainWindow@@QAEHAAVvector_3d@@@Z (TerrainWindow::cameraShowsPosition)
int32_t TerrainWindow::cameraShowsPosition(vector_3d& pos) {
  if (camera == nullptr || camera->active == 0) return 0;
  const float side = float(double(Terrain::visibleVerticesPerSide) * double(Terrain::metersPerVertex));  // 0x73c8d5
  return topLeft.x <= pos.x && double(pos.x) <= double(side) + double(topLeft.x) && !(pos.y > topLeft.y) &&
                 !(double(topLeft.y) - double(side) > double(pos.y))  // 0x73c90a, 0x73c91a
             ? 1
             : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0073c940 ?update@TerrainWindow@@QAEHH@Z (TerrainWindow::update)
int32_t TerrainWindow::update(int32_t /*force*/) {
  if (events.scenario->alwaysRevealed == 0) Terrain::terrainVisibleBits->resetAll(0);
  if (events.scenario->godMode != 0) {
    Terrain::terrainVisibleBits->resetAll(1);
    Terrain::ISSeenBits->resetAll(1);
  }
  position = camera->position;
  vector_3d pos = camera->position;
  int32_t result = Terrain::mapBlockManager->update(pos, windowNumber);
  if (result == 0) {
    Terrain::mapBlockManager->makeLists(vertices, numVertices, tiles, numTiles, windowNumber);
    result = 0;
  }
  return result;
}

namespace {
vector_2d gridProject(const vector_3d& p) {
  const double scale = eye->cameraScale == 1 ? 0.5 : 1.0;
  const double vx = double(float(double(p.x) - double(eye->position.x))) * scale;
  const double vy = double(float(double(p.y) - double(eye->position.y))) * scale;
  const double vz = double(float(double(p.z) - double(eye->position.z))) * scale;
  const double c = eye->projCos, s = eye->projSin;
  return {float((vy * c + vx * c) + double(eye->halfWidth)), float(((vx * s + double(eye->halfHeight)) - vy * s) - vz)};
}

void gridBox(TerrainWindow* w, vector_3d corner, double width, double height, int32_t color) {
  constexpr int32_t GRID_DEPTH = -78000000;
  vector_2d p[4];
  corner.z = w->getTerrainElevation(corner);
  p[0] = gridProject(corner);
  corner.x = float(double(corner.x) + width);
  corner.z = w->getTerrainElevation(corner);
  p[1] = gridProject(corner);
  corner.y = float(double(corner.y) - height);
  corner.z = w->getTerrainElevation(corner);
  p[2] = gridProject(corner);
  corner.x = float(double(corner.x) - double(float(width)));
  corner.z = w->getTerrainElevation(corner);
  p[3] = gridProject(corner);
  ElementList->add(new LineElement(p[1], p[2], color, nullptr, GRID_DEPTH, -1));
  ElementList->add(new LineElement(p[2], p[3], color, nullptr, GRID_DEPTH, -1));
  ElementList->add(new LineElement(p[3], p[0], color, nullptr, GRID_DEPTH, -1));
  ElementList->add(new LineElement(p[1], p[0], color, nullptr, GRID_DEPTH, -1));
}
}

// MCX.EXE 2.99.7.2601 @ 0x0073ca10 ?render@TerrainWindow@@UAEXJE@Z (TerrainWindow::render)
void TerrainWindow::render(int32_t hazeLevel, uint8_t pass) {
  const vector_2d corner{float(double(topLeft.x) + 0.0), float(double(topLeft.y) - 0.0)};
  const int32_t total = Terrain::blocksMapSide * Terrain::blocksMapSide * Terrain::verticesBlockSide *
                        Terrain::verticesBlockSide;
  for (int32_t i = 0; i < total; i++) Terrain::screenPosX[i] = 0x11111111;
  Terrain::forceRedraw = 1;
  Vertex* v = vertices;
  float lastElevation = float(v->precomp()->elevation);
  int32_t gridCol = 0, gridRow = 0;
  if (events.drawTerrainGrid != 0) {
    const double inv = Terrain::OneOvermetersPerVertex, mpv = Terrain::metersPerVertex;
    const float left = float(std::floor(inv * double(corner.x)) * mpv);
    const float leftCells = float(double(left) * inv);
    const float topCells = float((std::floor(inv * double(corner.y)) * mpv) * inv);
    const int32_t c = crt_ftol(std::floor(double(leftCells)));
    const int32_t r = crt_ftol(std::floor(double(topCells)));
    const int32_t side = Terrain::blocksMapSide * Terrain::verticesBlockSide;
    gridCol = c + (side >> 1);
    gridRow = (side >> 1) - r;
    if (gridCol < 0) gridCol = 0;
    if (gridRow < 0) gridRow = 0;
    if (gridCol >= side) gridCol = side - 1;
    if (gridRow >= side) gridRow = side - 1;
  }
  const double scale = eye->cameraScale == 1 ? 0.5 : 1.0;
  const float step = float(scale * double(Terrain::metersPerVertex));
  const float rise = float(scale * double(Terrain::metersPerElevLevel));
  const int32_t rowStartCol = gridCol;
  vector_2d rowStart{};
  if (useOldProject != 0) {
    const double s = camera->cameraScale == 1 ? 0.5 : 1.0;
    const double vx = double(float(double(corner.x) - double(camera->position.x))) * s;
    const double vy = double(float(double(corner.y) - double(camera->position.y))) * s;
    const double vz =
        double(float(double(float(double(v->precomp()->elevation) * double(rise))) - double(camera->position.z))) * s;
    rowStart.x = float((vx * camera->projCos + vy * camera->projCos) + double(camera->halfWidth));
    rowStart.y = float(((vx * camera->projSin + double(camera->halfHeight)) - vy * camera->projSin) - vz);
  }
  float stepX = float(double(camera->projCos) * double(step));
  float stepY = float(double(camera->projSin) * double(step));
  float riseY = rise;
  if (useNonIntegerAdditive == 0) {
    stepX = float(std::floor(double(stepX)));
    stepY = float(std::floor(double(stepY)));
    riseY = float(std::floor(double(rise)));
  }
  // FIX (A): docs/fixes.md (TerrainWindow::render).
  int32_t movedX = 0, movedY = 0;
  auto place = [&](const vector_3d& p, vector_2d& at) {
    vector_2d s100, s50;
    land->projectTerrain(const_cast<vector_3d&>(p), s100, s50);
    if (eye->cameraScale == 1) {
      at.x = float((double(s50.x) - double(eye->screen50.x)) + double(eye->halfWidth));
      at.y = float((double(s50.y) - double(eye->screen50.y)) + double(eye->halfHeight));
      movedX = int16_t(crt_ftol(std::floor(double(eye->lastScreen50.x) - double(eye->screen50.x))));
      movedY = int16_t(crt_ftol(std::floor(double(eye->lastScreen50.y) - double(eye->screen50.y))));
    } else {
      at.x = float((double(s100.x) - double(eye->screen100.x)) + double(eye->halfWidth));
      at.y = float((double(s100.y) - double(eye->screen100.y)) + double(eye->halfHeight));
      movedX = int16_t(crt_ftol(std::floor(double(eye->lastScreen100.x) - double(eye->screen100.x))));
      movedY = int16_t(crt_ftol(std::floor(double(eye->lastScreen100.y) - double(eye->screen100.y))));
    }
  };
  {
    const vector_3d first{corner.x, corner.y,
                          float(double(v->precomp()->elevation) * double(Terrain::metersPerElevLevel))};
    if (useOldProject == 0) {
      place(first, rowStart);
    } else {
      vector_2d s100, s50;
      land->projectTerrain(const_cast<vector_3d&>(first), s100, s50);
    }
  }
  float rowElevation = lastElevation;
  const int32_t left = int16_t(crt_ftol(std::floor(-double(stepX))));
  const int32_t top = int16_t(crt_ftol(std::floor(-double(stepY))));
  const int32_t right = (globalPane->x1 - globalPane->x0) + int16_t(crt_ftol(std::floor(double(stepX))));
  const int32_t bottom = globalPane->y1 - globalPane->y0;
  vector_2d at = rowStart;
  int32_t col = 0, row = 0;
  const int32_t side = Terrain::blocksMapSide * Terrain::verticesBlockSide;
  for (int16_t counter = 0; counter < numVertices; counter++) {
    if (projectAll == 0) {
      if (counter != 0 && col != 0) {
        const float elevation = float(v->precomp()->elevation);
        at.x = float(double(at.x) + double(stepX));
        at.y = float(((double(lastElevation) - double(elevation)) * double(riseY) + double(at.y)) + double(stepY));
        lastElevation = elevation;
      }
    } else {
      const vector_3d p{float(double(col) * double(step) + double(topLeft.x)),
                        float(double(topLeft.y) - double(row) * double(step)),
                        float(double(v->precomp()->elevation) * double(rise))};
      place(p, at);
    }
    const int32_t px = int16_t(crt_ftol(std::floor(double(at.x))));
    v->px = px;
    const int32_t py = int16_t(crt_ftol(std::floor(double(at.y))));
    v->py = py;
    const int16_t block = v->blockNum;
    if (block >= 0 && v->vertexNum >= 0 && block < Terrain::blocksMapSide * Terrain::blocksMapSide &&
        v->vertexNum < Terrain::verticesBlockSide * Terrain::verticesBlockSide) {
      const int32_t i = Terrain::blockOffsets[block] + v->vertexNum;
      Terrain::screenPosX[i] = px;
      Terrain::screenPosY[i] = py;
    }
    v->moved = 0;
    v->redraw = 0;
    v->clipped = 0;
    if (px < left || px > right || py < top || py > bottom) v->clipped = 1;
    const bool smallMove = std::abs(movedX) < application->width() && std::abs(movedY) < application->height() &&
                           forceAlways == 0;
    if (!smallMove) Terrain::forceRedraw = 1;
    if (!smallMove || Terrain::forceRedraw != 0) {
      v->redraw = 1;
      v->moved = 1;
    }
    if (v->clipped == 0) {
      addBlockToList(block);
      const int32_t dx = px - movedX;
      if (dx < 0 && movedX > 0) v->redraw = 1;
      const double twoX = double(stepX) + double(stepX);
      if (!(double(dx) > twoX) && movedX > 0) v->moved = 1;
      const int32_t width = globalPane->x1 - globalPane->x0;
      if (dx > width && movedX < 0) v->redraw = 1;
      if (double(dx) >= double(width) - twoX && movedX < 0) v->moved = 1;  // 0x73d25b (C0)
      const int32_t dy = py - movedY;
      if (dy < 0 && movedY > 0) v->redraw = 1;
      const double twoY = double(stepY) + double(stepY);
      if (double(dy) <= twoY && movedY > 0) v->moved = 1;  // 0x73d28e (C0)
      const int32_t height = globalPane->y1 - globalPane->y0;
      if (double(dy) > double(height) - double(stepY) && movedY < 0) v->redraw = 1;  // 0x73d2b7 (C0|C3)
      if (double(dy) >= double(height) - twoY && movedY < 0) v->moved = 1;  // 0x73d2d3 (C0)
      if (v->clipped == 0 && events.drawTerrainGrid != 0 && eye->cameraScale != 1) {
        const double cell = double(Terrain::metersPerVertexDivMAPCELL_DIM) - 5.0;
        Assert(gridRow >= 0 && gridRow < GameMap->height && gridCol >= 0 && gridCol < GameMap->width, 0,
               " terrwindow:render MapTile Out of Bounds ");
        Assert(gridRow >= 0 && gridRow < GameMap->height && gridCol >= 0 && gridCol < GameMap->width, 0,
               " Map Tile out of bounds ");
        const MapTile tile = GameMap->cellAt(gridRow, gridCol);
        const float d = float(cell);
        for (int32_t k = 0, kr = 0; k < 9; kr++) {
          for (int32_t kc = 0; kc < 3; kc++, k++) {
            const vector_3d origin{
                float(double(float(double(col) * double(step) + double(topLeft.x))) + double(kc) * double(d)),
                float(double(float(double(topLeft.y) - double(row) * double(step))) - double(kr) * double(d)), 0.0f};
            if ((tile.word0 >> (14 + 2 * k) & 1) == 0) gridBox(this, origin, d, d, 0xfd);
            if ((tile.word0 >> (15 + 2 * k) & 1) == 0) gridBox(this, origin, d, d, 0xfc);
            if ((tile.word1 >> (15 + k) & 1) != 0) gridBox(this, origin, d, d, 0xfe);
          }
        }
      }
    }
    if (events.drawTerrainGrid != 0 && eye->cameraScale != 1) {
      const double cell = double(Terrain::metersPerVertexDivMAPCELL_DIM) - 5.0;
      const float d = float(cell);
      Assert(gridRow >= 0 && gridRow < GameMap->height && gridCol >= 0 && gridCol < GameMap->width, 0,
             " terrwindow:render MapTile Out of Bounds ");
      for (int32_t i = 0; i < GlobalMoveMap->numDoors; i++) {
        const uint8_t* door = reinterpret_cast<const uint8_t*>(GlobalMoveMap->doors) + i * 0x3b;
        int16_t doorRow, doorCol;
        std::memcpy(&doorRow, door, 2);
        std::memcpy(&doorCol, door + 2, 2);
        if (doorRow != gridRow || doorCol != gridCol) continue;
        int32_t w = 1, h = 1;
        if (door[0x13] == 1) h = int8_t(door[6]);
        if (door[0x13] == 2) w = int8_t(door[6]);
        const vector_3d origin{
            float(double(float(double(col) * double(step) + double(topLeft.x))) + double(door[5]) * double(d)),
            float(double(float(double(topLeft.y) - double(row) * double(step))) - double(door[4]) * double(d)), 0.0f};
        gridBox(this, origin, double(w) * double(d), double(h) * double(d), 0xea);
      }
    }
    col++;
    gridCol++;
    v++;
    if (col == Terrain::visibleVerticesPerSide) {
      row++;
      gridRow++;
      col = 0;
      gridCol = rowStartCol;
      if (row != Terrain::visibleVerticesPerSide) lastElevation = float(v->precomp()->elevation);
      rowStart.x = float(double(rowStart.x) - double(stepX));
      at.x = rowStart.x;
      rowStart.y =
          float(((double(rowElevation) - double(lastElevation)) * double(riseY) + double(rowStart.y)) + double(stepY));
      at.y = rowStart.y;
      rowElevation = lastElevation;
    }
    if (gridCol < 0) gridCol = 0;
    if (gridRow < 0) gridRow = 0;
    if (gridCol >= side) gridCol = side - 1;
    if (gridRow >= side) gridRow = side - 1;
  }
  if (drawTerrainTiles != 0) {
    ElementList->openGroup(50000000, 0);
    numTerrainFaces = 0;
    for (int16_t i = 0; i < numTiles; i++) tiles[i].draw(hazeLevel, pass);
  }
  if (drawTerrainOverlays != 0) {
    ElementList->openGroup(10000000, 0);
    numTerrainFaces = 0;
    for (int16_t i = 0; i < numTiles; i++) tiles[i].drawOverlay(hazeLevel, pass);
  }
  Terrain::forceRedraw = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0073eb00 ?renderHaze@TerrainWindow@@QAEXJE@Z (TerrainWindow::renderHaze)
void TerrainWindow::renderHaze(int32_t hazeLevel, uint8_t pass) {
  for (int32_t i = 0; i < numTiles; i++) tiles[i].drawHaze(hazeLevel, pass);
}

// MCX.EXE 2.99.7.2601 @ 0x0073eb30 ?drawLines@TerrainWindow@@QAEXXZ (TerrainWindow::drawLines)
void TerrainWindow::drawLines() {
  ElementList->openGroup(0x2fac970, 0);
  for (int32_t i = 0; i < numTiles; i++) tiles[i].drawLine(0xff, 1);
}

// MCX.EXE 2.99.7.2601 @ 0x0073eb70 ?drawTopView@TerrainWindow@@QAEXXZ (TerrainWindow::drawTopView)
// FIX (A): docs/fixes.md (TerrainWindow::drawTopView).
void TerrainWindow::drawTopView() {
  if (Terrain::currentPass != 0) return;
  for (int32_t i = 0; i < numVertices; i++) {
    vertices[i].px = 0;
    vertices[i].py = 0;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x0073ec00 ?drawVertices@TerrainWindow@@QAEXXZ (TerrainWindow::drawVertices)
// FIX (A): docs/fixes.md (TerrainWindow::drawVertices).
void TerrainWindow::drawVertices() {
  for (int32_t i = 0; i < numVertices; i++) AG_pixel_write(globalPane, 0, 0, 0x10);
}
