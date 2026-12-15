// object\collsn: the collision system (the original's L:\mcx\Object\Collsn.cpp). docs/collision.md.
#include "Object/collsn.h"

#include <cmath>
#include <cstring>
#include <new>
#include <vector>

#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/aError.h"
#include "Object/gameobj.h"
#include "Object/objque.h"
#include "Object/mover.h"
#include "Object/objtype.h"
#include "ai/move.h"
#include "crt/ftol.h"
#include "crt/x87cmp.h"
#include "fixes/fixes.h"
#include "gui/asystem.h"

CollisionHooks collisionHooks;

CollisionSystem* collisionSystem = nullptr;
GlobalCollisionAlert* globalCollisionAlert = nullptr;

UserHeap* CollisionSystem::collisionHeap = nullptr;
uint32_t CollisionSystem::xGridSize = 0;
uint32_t CollisionSystem::yGridSize = 0;
uint32_t CollisionSystem::gridRadius = 0;
uint32_t CollisionSystem::maxObjects = 0;
uint32_t CollisionSystem::maxCollisions = 0;
uint32_t CollisionSystem::numCollisions = 0;
float CollisionSystem::alertTime = 0;
float CollisionSystem::warningDist = 0;

void moverStopInfo(GameObject* mover, float& stopTime, float& stopDistance) {
  static_cast<Mover*>(mover)->getStopInfo(stopTime, stopDistance);  // 0x0065b810, vtable +0x208
}

namespace {

// collisionHeap made and running (its heapSize, +0x28, not 0), as the grid's new, delete and tables test it.
bool collisionHeapRunning() {
  return CollisionSystem::collisionHeap != nullptr && CollisionSystem::collisionHeap->heapSize != 0;
}

void storeWords(UserHeap* heap, const void* table, uint32_t offset, const uint32_t* words, int32_t count) {
  if (heap == nullptr || table == nullptr) return;
  std::memcpy(heap->at(heapObjectAddress(heap, table) + offset), words, size_t(count) * 4);
}

void clearBlock(UserHeap* heap, const void* table, uint32_t bytes) {
  if (heap == nullptr || table == nullptr) return;
  std::memset(heap->at(heapObjectAddress(heap, table)), 0, bytes);
}

uint32_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

vector_3d scaled(const vector_3d& v, float s) {
  return {float(double(v.x) * s), float(double(v.y) * s), float(double(v.z) * s)};
}
vector_3d added(const vector_3d& a, const vector_3d& b) {
  return {float(double(a.x) + b.x), float(double(a.y) + b.y), float(double(a.z) + b.z)};
}
vector_3d less(const vector_3d& a, const vector_3d& b) {
  return {float(double(a.x) - b.x), float(double(a.y) - b.y), float(double(a.z) - b.z)};
}

// FIX (A): an object a collision destroys is taken off its list then, but deleted when the outermost collision call
// (a Pass: checkObjects, the grid's, the detects, checkExtents, processCollisions) ends. The original deletes it at
// once and goes on reading it (the grid still holds it for its later pairs, checkObjects' walk reads its next,
// detectCollision asks it for alerts), freed memory. No type in the game answers yes to both
// handleCollision and handleDestruction, so it never happens in play (docs/collision.md).
int32_t passes = 0;
std::vector<GameObject*> destroyedInPass;

struct Pass {
  Pass() { passes++; }
  ~Pass() {
    if (--passes > 0) return;
    std::vector<GameObject*> dead;
    dead.swap(destroyedInPass);
    for (GameObject* object : dead) delete object;
  }
};

void removeFromObjectList(GameObject* object) {
  if (objectList == nullptr) return;  // FIX (A): the original reads its head through address 0
  for (ObjectQueueNode* list = objectList->head; list != nullptr; list = list->next) {
    if (passes == 0) {
      if (list->remove(object) != 0) return;
      continue;
    }
    BaseObject* previous = nullptr;
    BaseObject* at = list->head;
    while (at != nullptr && at != object) {
      previous = at;
      at = at->queueNext;
    }
    if (at == nullptr) continue;
    list->removeNode(previous, at);
    destroyedInPass.push_back(object);
    return;
  }
}

}  // namespace

// ---- GlobalCollisionAlert

// MCX.EXE 2.99.7.2601 @ 0x00656ad0 ?init@GlobalCollisionAlert@@QAEJK@Z (GlobalCollisionAlert::init)
int32_t GlobalCollisionAlert::init(uint32_t maxCollisionAlerts) {
  maxAlerts = maxCollisionAlerts;
  // FIX (A): no systemHeap, no alerts (the original's malloc reads through address 0).
  alerts = systemHeap == nullptr ? nullptr
                                 : static_cast<CollisionAlertRecord*>(heapObjectNew(
                                       systemHeap, size_t(maxCollisionAlerts) * sizeof(CollisionAlertRecord),
                                       maxCollisionAlerts << 4));
  if (alerts == nullptr) return COLLISION_NO_ALERT_RAM;
  purgeRecords();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00656b10 ?destroy@GlobalCollisionAlert@@QAEXXZ (GlobalCollisionAlert::destroy)
void GlobalCollisionAlert::destroy() {
  if (systemHeap != nullptr) heapObjectDelete(systemHeap, alerts);  // FIX (A): none, nothing to give back
  alerts = nullptr;
  numAlerts = 0;
  maxAlerts = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00656b30 ?addRecord@GlobalCollisionAlert@@QAEJPAVGameObject@@0MM@Z (GlobalCollisionAlert::addRecord)
int32_t GlobalCollisionAlert::addRecord(GameObject* object1, GameObject* object2, float distance, float time) {
  if (numAlerts >= maxAlerts) return COLLISION_ALERTS_FULL;
  CollisionAlertRecord& r = alerts[numAlerts];
  r.object1 = object1;
  r.object2 = object2;
  r.distance = distance;
  r.time = time;
  const uint32_t w[4] = {BaseObject::blockOf(object1), BaseObject::blockOf(object2), bits(distance), bits(time)};
  storeWords(systemHeap, alerts, numAlerts * 16, w, 4);
  numAlerts++;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00656b90 ?findAlert@GlobalCollisionAlert@@QAEPAUCollisionAlertRecord@@PAVGameObject@@PAU2@@Z (GlobalCollisionAlert::findAlert)
// The next alert after startRecord (from the first, without one) that names the object. Never called.
CollisionAlertRecord* GlobalCollisionAlert::findAlert(GameObject* object, CollisionAlertRecord* startRecord) {
  uint32_t i = 0;
  if (startRecord != nullptr) {
    int32_t k = 0;
    for (; k < int32_t(numAlerts); k++)
      if (&alerts[k] == startRecord) break;
    i = uint32_t(k + 1);
  }
  const uint32_t n = numAlerts;
  if (i < n && int32_t(i) < int32_t(n)) {
    for (; int32_t(i) < int32_t(n); i++)
      if (alerts[i].object1 == object || alerts[i].object2 == object) return &alerts[i];
  }
  return nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00656c00 ?purgeRecords@GlobalCollisionAlert@@QAEXXZ (GlobalCollisionAlert::purgeRecords)
void GlobalCollisionAlert::purgeRecords() {
  numAlerts = 0;
  for (int32_t i = 0; i < int32_t(maxAlerts); i++) alerts[i] = CollisionAlertRecord{};
  if (int32_t(maxAlerts) > 0) clearBlock(systemHeap, alerts, maxAlerts * 16);
}

// ---- CollisionGrid

// MCX.EXE 2.99.7.2601 @ 0x00656c30 ??2CollisionGrid@@SAPAXI@Z (CollisionGrid::operator new)
void* CollisionGrid::operator new(size_t size) noexcept {
  if (!collisionHeapRunning()) return nullptr;
  return heapObjectNew(CollisionSystem::collisionHeap, size, 0x48);
}

// MCX.EXE 2.99.7.2601 @ 0x00656c60 ??3CollisionGrid@@SAXPAX@Z (CollisionGrid::operator delete)
void CollisionGrid::operator delete(void* p) noexcept {
  if (collisionHeapRunning())
    heapObjectDelete(CollisionSystem::collisionHeap, p);
  else
    heapObjectAbandon(p);
}

// MCX.EXE 2.99.7.2601 @ 0x00656c80 ?init@CollisionGrid@@QAEJAAVvector_3d@@@Z (CollisionGrid::init)
// The first time, the tables from collisionHeap; each time, every square and node cleared.
int32_t CollisionGrid::init(vector_3d& newOrigin) {
  UserHeap* heap = CollisionSystem::collisionHeap;
  if (gridIsGo == 0) {
    xSize = CollisionSystem::xGridSize;
    ySize = CollisionSystem::xGridSize;
    gridRadius = CollisionSystem::gridRadius;
    maxObjects = CollisionSystem::maxObjects;
    gridSize = xSize * ySize * 4;
    nodeSize = maxObjects << 3;
    // FIX (A): a grid whose bytes pass 32 bits gets no table (the original's wrapped, and add wrote past it).
    const bool fits = uint64_t(xSize) * ySize * 4 == gridSize;
    if (collisionHeapRunning() && fits)
      grid = static_cast<CollisionGridNode**>(
          heapObjectNew(heap, size_t(gridSize / 4) * sizeof(CollisionGridNode*), gridSize));
    if (grid == nullptr) return COLLISION_NO_GRID_RAM;
    if (collisionHeapRunning())
      nodes = static_cast<CollisionGridNode*>(
          heapObjectNew(heap, size_t(maxObjects) * sizeof(CollisionGridNode), nodeSize));
    if (nodes == nullptr) return COLLISION_NO_NODE_RAM;
    gridIsGo = 1;
    gridXOffset = float(uint32_t((xSize + 1) * gridRadius) >> 1);
    gridYOffset = float(uint32_t((ySize + 1) * gridRadius) >> 1);
    gridXCheck = float(gridRadius * xSize);
    gridYCheck = float(gridRadius * ySize);
  }
  std::memset(grid, 0, size_t(gridSize / 4) * sizeof(CollisionGridNode*));
  clearBlock(heap, grid, gridSize);
  std::memset(static_cast<void*>(nodes), 0, size_t(nodeSize / 8) * sizeof(CollisionGridNode));
  clearBlock(heap, nodes, nodeSize);
  nextAvailableNode = 0;
  giantObjects = nullptr;
  gridOrigin = newOrigin;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00656dd0 ?destroy@CollisionGrid@@QAEXXZ (CollisionGrid::destroy)
void CollisionGrid::destroy() {
  if (gridIsGo == 0) return;
  if (collisionHeapRunning()) {
    heapObjectDelete(CollisionSystem::collisionHeap, nodes);
    nodes = nullptr;
    heapObjectDelete(CollisionSystem::collisionHeap, grid);
    grid = nullptr;
  } else {
    heapObjectAbandon(nodes);
    heapObjectAbandon(grid);
  }
  ySize = 0;
  xSize = 0;
  gridRadius = 0;
  giantObjects = nullptr;
  grid = nullptr;
  nodes = nullptr;
  nextAvailableNode = 0;
  gridOrigin = {0, 0, 0};
  gridIsGo = 0;
}

void CollisionGrid::storeNode(uint32_t index) {
  UserHeap* heap = CollisionSystem::collisionHeap;
  if (heap == nullptr) return;
  const CollisionGridNode& n = nodes[index];
  const uint32_t base = heapObjectAddress(heap, nodes);
  const uint32_t w[2] = {BaseObject::blockOf(n.object),
                         n.next ? base + uint32_t(n.next - nodes) * 8 : 0u};
  storeWords(heap, nodes, index * 8, w, 2);
}

void CollisionGrid::storeSquare(uint32_t index) {
  UserHeap* heap = CollisionSystem::collisionHeap;
  if (heap == nullptr) return;
  const uint32_t w = grid[index] ? heapObjectAddress(heap, nodes) + uint32_t(grid[index] - nodes) * 8 : 0u;
  storeWords(heap, grid, index * 4, &w, 1);
}

// MCX.EXE 2.99.7.2601 @ 0x00656e30 ?add@CollisionGrid@@QAEJKPAVGameObject@@@Z (CollisionGrid::add)
int32_t CollisionGrid::add(uint32_t gridIndex, GameObject* object) {
  // FIX (A): a grid whose tables weren't made holds nothing (checkObjects stops with a Fatal first; the original
  // writes through address 0).
  if (grid == nullptr || nodes == nullptr) return 0;
  const uint32_t n = nextAvailableNode;
  if (n >= maxObjects) return COLLISION_OUT_OF_NODES;
  if (gridIndex >= ySize * xSize) return COLLISION_OFF_GRID;
  CollisionGridNode* node = &nodes[n];
  nextAvailableNode = n + 1;
  node->next = grid[gridIndex];
  grid[gridIndex] = node;
  node->object = object;
  storeNode(n);
  storeSquare(gridIndex);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00656e90 ?add@CollisionGrid@@QAEJPAVGameObject@@@Z (CollisionGrid::add)
// An object that can collide (+0x24) into the square under it, or, wider than a square, onto the giants' list.
int32_t CollisionGrid::add(GameObject* object) {
  if (object->field24 == 0) return 0;
  if (grid == nullptr || nodes == nullptr) return 0;  // FIX (A): no tables, as add(gridIndex)
  const uint32_t n = nextAvailableNode;
  if (n >= maxObjects) return COLLISION_OUT_OF_NODES;
  const float radius = float(gridRadius);
  if (!(object->getExtentRadius() > radius)) {
    double x = double(object->getPosition().x) + gridXOffset;
    if (!(x >= 0.0)) x = 0.0;
    if (!(x < gridXCheck)) x = double(gridXCheck) - 1.0;
    const float column = float(x / radius);
    double y = double(object->getPosition().y) + gridYOffset;
    if (!(y >= 0.0)) y = 0.0;
    if (!(y < gridYCheck)) y = double(gridYCheck) - 1.0;
    const int32_t row = crt_ftol(std::floor(y / radius));
    const int32_t col = crt_ftol(std::floor(double(column)));
    return add(uint32_t(col + int32_t(xSize) * row), object);
  }
  CollisionGridNode* node = &nodes[n];
  nextAvailableNode = n + 1;
  node->next = giantObjects;
  giantObjects = node;
  node->object = object;
  storeNode(n);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00656fc0 ?createGrid@CollisionGrid@@QAEXXZ (CollisionGrid::createGrid)
// Every pair that might touch: the giants among themselves; then each square's objects against the giants, the rest
// of their square, and the squares to the right, below right and below (not below left: a pair that straddles
// that corner is never checked).
void CollisionGrid::createGrid() {
  const Pass pass;
  for (CollisionGridNode* node = giantObjects; node != nullptr; node = node->next)
    if (node->next != nullptr) checkGrid(node->object, node->next);
  if (grid == nullptr) return;  // FIX (A): no tables, no squares (the original reads through address 0)
  const int32_t w = int32_t(xSize), h = int32_t(ySize);
  for (int32_t y = 0; y < h; y++) {
    for (int32_t x = 0; x < w; x++) {
      const int32_t i = w * y + x;
      for (CollisionGridNode* node = grid[i]; node != nullptr; node = node->next) {
        GameObject* object = node->object;
        if (giantObjects != nullptr) checkGrid(object, giantObjects);
        if (node->next != nullptr) checkGrid(object, node->next);
        if (x < w - 1) {
          if (grid[i + 1] != nullptr) checkGrid(object, grid[i + 1]);
          if (y < h - 1 && grid[w + i + 1] != nullptr) checkGrid(object, grid[w + i + 1]);
        }
        if (y < h - 1 && grid[w + i] != nullptr) checkGrid(object, grid[w + i]);
      }
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006570f0 ?checkGrid@CollisionGrid@@QAEXPAVGameObject@@PAUCollisionGridNode@@@Z (CollisionGrid::checkGrid)
// The object against each in a list, but the pairs of classes that never meet (0x1d, 0x1e and 0x1f among
// themselves, 5 with 5).
void CollisionGrid::checkGrid(GameObject* object, CollisionGridNode* area) {
  const Pass pass;
  while (area != nullptr && CollisionSystem::numCollisions < CollisionSystem::maxCollisions) {
    GameObject* other = area->object;
    area = area->next;
    if (object == nullptr || other == nullptr) continue;
    object->getObjectType();
    other->getObjectType();
    const int32_t a = object->objectClass;
    if (a == 0x1e && other->objectClass == 0x1e) continue;
    if (a == 0x1f && (other->objectClass == 0x1f || other->objectClass == 0x1e)) continue;
    if (a == 0x1e && other->objectClass == 0x1f) continue;
    if (a == 0x1d && other->objectClass == 0x1d) continue;
    if (a == 5 && other->objectClass == 5) continue;
    collisionSystem->detectCollision(object, other);
  }
}

// ---- CollisionSystem

// MCX.EXE 2.99.7.2601 @ 0x00657190 ??2CollisionSystem@@SAPAXI@Z (CollisionSystem::operator new)
void* CollisionSystem::operator new(size_t size) noexcept {
  if (systemHeap == nullptr || systemHeap->heapSize == 0) return nullptr;
  return heapObjectNew(systemHeap, size, 0x24);
}

// MCX.EXE 2.99.7.2601 @ 0x006571c0 ??3CollisionSystem@@SAXPAX@Z (CollisionSystem::operator delete)
void CollisionSystem::operator delete(void* p) noexcept {
  if (systemHeap != nullptr && systemHeap->heapSize != 0)
    heapObjectDelete(systemHeap, p);
  else
    heapObjectAbandon(p);
}

// MCX.EXE 2.99.7.2601 @ 0x006571e0 ?init@CollisionSystem@@QAEJPAVFitIniFile@@@Z (CollisionSystem::init)
// The scenario file's CollisionSystem block; then the heap (0xffff bytes, whatever CollisionHeapSize says), the
// records, the grid and the alerts. The first error ends it.
int32_t CollisionSystem::init(FitIniFile* scenarioFile) {
  int32_t result = scenarioFile->seekBlock("CollisionSystem");
  if (result != 0) return result;
  if ((result = scenarioFile->readIdULong("XGridSize", xGridSize)) != 0) return result;
  if ((result = scenarioFile->readIdULong("YGridSize", yGridSize)) != 0) return result;
  if ((result = scenarioFile->readIdULong("GridRadius", gridRadius)) != 0) return result;
  if ((result = scenarioFile->readIdULong("MaxObjects", maxObjects)) != 0) return result;
  maxObjects = 0x4b0;
  if ((result = scenarioFile->readIdULong("MaxCollisions", maxCollisions)) != 0) return result;
  if ((result = scenarioFile->readIdULong("MaxPending", maxPending)) != 0) return result;
  if ((result = scenarioFile->readIdFloat("WarningDist", warningDist)) != 0) return result;
  if ((result = scenarioFile->readIdFloat("AlertTime", alertTime)) != 0) return result;
  uint32_t numAlerts = 0;
  if ((result = scenarioFile->readIdULong("NumAlerts", numAlerts)) != 0) return result;
  uint32_t heapSize = 0;
  if ((result = scenarioFile->readIdULong("CollisionHeapSize", heapSize)) != 0) return result;
  heapSize = 0xffff;

  collisionHeap = new (std::nothrow) UserHeap;
  if (collisionHeap == nullptr) return COLLISION_NO_HEAP;
  if ((result = collisionHeap->init(heapSize, nullptr)) != 0) return result;

  collisionList = static_cast<CollisionRecord*>(
      heapObjectNew(collisionHeap, size_t(maxCollisions) * sizeof(CollisionRecord), maxCollisions << 4));
  if (collisionList == nullptr) return COLLISION_NO_RECORD_RAM;
  field08 = 0;
  clearBlock(collisionHeap, collisionList, (maxCollisions & 0x0fffffff) << 4);

  collisionGrid = new CollisionGrid;
  if (collisionGrid == nullptr) return COLLISION_NO_GRID;
  mainList = nullptr;
  field14 = 0;

  globalCollisionAlert = new GlobalCollisionAlert;
  return globalCollisionAlert->init(numAlerts);
}

// MCX.EXE 2.99.7.2601 @ 0x00657430 ?checkObjects@CollisionSystem@@QAEXXZ (CollisionSystem::checkObjects)
// Each frame: the grid cleared and filled from objectList's first three lists (the default list and the two
// sides' mechs; the blocks' lists after them never), each object's handleStaticCollision run as it goes in; then
// every pair checked. An object with no type sends the walk back to its list's head (FIX (bug): it steps on).
void CollisionSystem::checkObjects() {
  const Pass pass;
  vector_3d origin{0, 0, 0};
  // FIX (A): a grid whose tables couldn't be made (too big for collisionHeap, or past 32 bits) stops the game with
  // a plain message; the original ignored the error and wrote the objects' nodes through address 0.
  if (const int32_t made = collisionGrid->init(origin); made != 0) {
    Fatal(uint32_t(made), "The mission's collision grid is too big");
    return;
  }
  globalCollisionAlert->purgeRecords();
  field10 = 0;
  mainList = nullptr;
  numCollisions = 0;
  const uint32_t records = (maxCollisions & 0x0fffffff);
  for (uint32_t i = 0; i < records; i++) collisionList[i] = CollisionRecord{};
  clearBlock(collisionHeap, collisionList, records << 4);

  int32_t counts[3] = {};
  int32_t listNum = 0;
  GameObject* object = nullptr;
  // FIX (A): no objectList, nothing to add (the original reads its head through address 0).
  ObjectQueueNode* list = objectList ? objectList->head : nullptr;
  while (list != nullptr && listNum < 3) {
    if (object != nullptr && object->getObjectType() != nullptr) {
      counts[listNum]++;
      if (collisionGrid->add(object) != 0) Fatal(0xffffffff, " No More Collision Nodes ", nullptr);
      object->handleStaticCollision();
      object = static_cast<GameObject*>(object->queueNext);
    } else if (object != nullptr && mcfix::bugFixes()) {
      // A list object with no type: the original goes back to its list's head, putting the objects before it in
      // the grid again until its nodes run out (Fatal "No More Collision Nodes"), or, if none of them can collide,
      // for ever. Play can't make one (every object comes from createObject, with its type). FIX (bug): step on.
      object = static_cast<GameObject*>(object->queueNext);
    } else {
      object = static_cast<GameObject*>(list->head);
    }
    if (object == nullptr) {
      list = list->next;
      listNum++;
    }
  }
  (void)counts;
  collisionGrid->createGrid();
}

// MCX.EXE 2.99.7.2601 @ 0x00657530 ?checkAlarums@CollisionSystem@@QAEXXZ (CollisionSystem::checkAlarums)
// Every pair of mechs on each side through checkCollisionAlerts, each found by walking its list from the head.
// Never called.
void CollisionSystem::checkAlarums() {
  for (ObjectQueueNode* list : {innerSphereMechList, clanMechList}) {
    if (list == nullptr) continue;
    int32_t count = 0;
    for (BaseObject* at = list->head; at != nullptr; at = at->queueNext) count++;
    const auto nth = [list](int32_t k) {
      BaseObject* at = nullptr;
      do {
        at = at == nullptr ? list->head : at->queueNext;
      } while (at != nullptr && k-- > 0);
      return static_cast<GameObject*>(at);
    };
    for (int32_t i = 0; i < count - 1; i++)
      for (int32_t j = i + 1; j < count; j++) checkCollisionAlerts(nth(i), nth(j), 1);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00657680 ?detectCollision@CollisionSystem@@QAEXPAVGameObject@@0@Z (CollisionSystem::detectCollision)
// Two movers (classes below 5) meet when they stand in the same movement cell; anything else when their circles
// overlap across the ground, then the alert check (which only movers pass, so it never adds one from here).
void CollisionSystem::detectCollision(GameObject* obj1, GameObject* obj2) {
  const Pass pass;
  if (obj1->objectClass < 5 && obj2->objectClass < 5) {
    int32_t block1, vertex1, block2, vertex2;
    obj1->getBlockAndVertexNumber(block1, vertex1);
    obj2->getBlockAndVertexNumber(block2, vertex2);
    if (block1 != block2 || vertex1 != vertex2) return;
    // FIX (A): a mover with no place on the object map meets nothing (the original reads through address 0).
    if (obj1->getObjPosition() == nullptr || obj2->getObjPosition() == nullptr) return;
    if (obj1->getObjPosition()->cellRow != obj2->getObjPosition()->cellRow) return;
    if (obj1->getObjPosition()->cellCol != obj2->getObjPosition()->cellCol) return;
    checkExtents(obj1, obj2, 0.0f);
    return;
  }
  const vector_3d p1 = obj1->getPosition();
  const vector_3d p2 = obj2->getPosition();
  const float dx = float(double(p2.x) - p1.x);
  const float dy = float(double(p2.y) - p1.y);
  const float r1 = obj1->getExtentRadius();
  const double reach = double(obj2->getExtentRadius()) + r1;
  if (reach * reach > double(dy) * dy + double(dx) * dx) checkExtents(obj1, obj2, 0.0f);
  checkCollisionAlerts(obj1, obj2, 1);
}

// MCX.EXE 2.99.7.2601 @ 0x006577e0 ?detectStaticCollision@CollisionSystem@@QAEXPAVGameObject@@0@Z (CollisionSystem::detectStaticCollision)
// An object against one that stays put (a building, a tree): their circles overlap across the ground, and for a
// mover (2, 3, 4) or class 8 against anything but classes 0x15 and 0x18, its movement cell can't be crossed.
void CollisionSystem::detectStaticCollision(GameObject* obj1, GameObject* obj2) {
  const Pass pass;
  const vector_3d p1 = obj1->getPosition();
  const vector_3d p2 = obj2->getPosition();
  const float dx = float(double(p2.x) - p1.x);
  const float dy = float(double(p2.y) - p1.y);
  const float r1 = obj1->getExtentRadius();
  const double reach = double(obj2->getExtentRadius()) + r1;
  if (!(reach * reach > double(dy) * dy + double(dx) * dx)) return;
  const int32_t c = obj1->objectClass;
  if ((c == 2 || c == 3 || c == 4 || c == 8) && obj2->objectClass != 0x15 && obj2->objectClass != 0x18) {
    // FIX (A): with no place on the object map, no map, or a tile off it, the cell isn't looked at (the original
    // reads through address 0 or past the map).
    const _ObjectPosition* at = obj1->getObjPosition();
    if (at != nullptr && GameMap != nullptr && GameMap->map != nullptr && at->row >= 0 && at->row < GameMap->height &&
        at->col >= 0 && at->col < GameMap->width) {
      const int32_t cellCol = obj1->getObjPosition()->cellCol;
      const int32_t cellRow = obj1->getObjPosition()->cellRow;
      const int32_t col = obj1->getObjPosition()->col;
      const int32_t row = obj1->getObjPosition()->row;
      const uint32_t shift = uint32_t(cellCol + cellRow * 3) * 2;
      const uint32_t word = GameMap->map[GameMap->width * row + col].word0;
      if (((word & (0x4000u << (shift & 31))) >> ((shift + 14) & 31)) != 0) return;
    }
  }
  checkExtents(obj1, obj2, 0.0f);
}

// MCX.EXE 2.99.7.2601 @ 0x00657910 ?checkCollisionAlerts@CollisionSystem@@QAEMPAVGameObject@@0H@Z (CollisionSystem::checkCollisionAlerts)
// Two mechs or vehicles of a side (or any pair with a vehicle) within warningDist across the ground and closing:
// the seconds until they are nearest, and an alert (addAlert) if their circles overlap then. -1 for none; the time,
// below 0, for a pair moving apart.
float CollisionSystem::checkCollisionAlerts(GameObject* obj1, GameObject* obj2, int32_t addAlert) {
  if (obj1 == nullptr || obj2 == nullptr) return -1.0f;
  const vector_3d p1 = obj1->getPosition();
  const vector_3d p2 = obj2->getPosition();
  const vector_3d apart = less(p2, p1);
  const float groundDistance = float(double(apart.y) * apart.y + double(apart.x) * apart.x);
  obj1->getExtentRadius();
  obj2->getExtentRadius();
  if (obj1->objectClass != 2 && obj1->objectClass != 3) return -1.0f;
  if (obj2->objectClass != 2 && obj2->objectClass != 3) return -1.0f;
  if (obj1->getAlignment() != obj2->getAlignment() && obj1->objectClass != 3 && obj2->objectClass != 3)
    return -1.0f;
  if (!x87Below(double(groundDistance), double(warningDist))) return -1.0f;  // 0x657a27
  const vector_3d v1 = obj1->getVelocity();
  const vector_3d v2 = obj2->getVelocity();
  const vector_3d closing = less(scaled(v2, worldUnitsPerMeter), scaled(v1, worldUnitsPerMeter));
  float time = 1.0e7f;
  const double speed = (double(closing.z) * closing.z + double(closing.y) * closing.y) + double(closing.x) * closing.x;
  if (speed < 0.0 || speed > 0.0) {
    const double along = (double(apart.z) * closing.z + double(closing.y) * apart.y) + double(closing.x) * apart.x;
    time = float(-(along / speed));
    if (!(time >= 0.0f)) return time;
  }
  float stop1 = 0, stop2 = 0, unused1 = 0, unused2 = 0;
  if (collisionHooks.getStopInfo != nullptr) {
    collisionHooks.getStopInfo(obj1, stop1, unused1);
    collisionHooks.getStopInfo(obj2, stop2, unused2);
  }
  if (time > stop1 && time > stop2) return -1.0f;
  const vector_3d there1 = added(scaled(scaled(v1, time), worldUnitsPerMeter), p1);
  const vector_3d there2 = p2 + scaled(scaled(v2, time), worldUnitsPerMeter);
  const vector_3d gap = there2 - there1;
  const float distance = float(double(gap.y) * gap.y + double(gap.x) * gap.x);
  const float r1 = obj1->getExtentRadius();
  const double reach = double(obj2->getExtentRadius()) + r1;
  if (!x87Below(double(distance), reach * reach)) return -1.0f;  // 0x657d10
  if (addAlert != 0) globalCollisionAlert->addRecord(obj1, obj2, distance, time);
  return time;
}

// MCX.EXE 2.99.7.2601 @ 0x00657d50 ?checkExtents@CollisionSystem@@QAEXPAVGameObject@@0M@Z (CollisionSystem::checkExtents)
// Each object's type told of the collision; one its type then says is destroyed leaves objectList.
void CollisionSystem::checkExtents(GameObject* obj1, GameObject* obj2, float) {
  const Pass pass;
  ObjectType* type1 = obj1->getObjectType();
  ObjectType* type2 = obj2->getObjectType();
  const int32_t hit1 = type1->handleCollision(obj1, obj2);
  const int32_t hit2 = type2->handleCollision(obj2, obj1);
  if (hit1 != 0 && type1->handleDestruction(obj1, obj2) != 0) removeFromObjectList(obj1);
  if (hit2 != 0 && type2->handleDestruction(obj2, obj1) != 0) removeFromObjectList(obj2);
}

// MCX.EXE 2.99.7.2601 @ 0x00657e00 ?processCollisions@CollisionSystem@@QAEXXZ (CollisionSystem::processCollisions)
// The pending list, as checkExtents does each pair, a destroyed object struck from the records after it. Never
// called, and nothing adds to the list.
void CollisionSystem::processCollisions() {
  const Pass pass;
  for (CollisionRecord* r = mainList; r != nullptr; r = r->next) {
    GameObject* obj1 = r->object1;
    if (obj1 == nullptr) continue;
    GameObject* obj2 = r->object2;
    if (obj2 == nullptr) continue;
    ObjectType* type1 = obj1->getObjectType();
    ObjectType* type2 = obj2->getObjectType();
    const int32_t hit1 = type1->handleCollision(obj1, obj2);
    const int32_t hit2 = type2->handleCollision(obj2, obj1);
    if (hit1 != 0 && type1->handleDestruction(obj1, obj2) != 0) {
      removeCollisions(obj1, r);
      removeFromObjectList(obj1);
    }
    if (hit2 != 0 && type2->handleDestruction(obj2, obj1) != 0) {
      removeCollisions(obj2, r);
      removeFromObjectList(obj2);
    }
    r->object1 = nullptr;
    r->object2 = nullptr;
    storeRecord(r);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00657f10 ?removeCollisions@CollisionSystem@@QAEXPAVGameObject@@PAUCollisionRecord@@@Z (CollisionSystem::removeCollisions)
// The object struck from the records after this one.
void CollisionSystem::removeCollisions(GameObject* object, CollisionRecord* record) {
  for (CollisionRecord* r = record->next; r != nullptr; r = r->next) {
    if (r->object1 == object) r->object1 = nullptr;
    if (r->object2 == object) r->object2 = nullptr;
    storeRecord(r);
  }
}

void CollisionSystem::storeRecord(const CollisionRecord* record) {
  if (collisionHeap == nullptr || collisionList == nullptr) return;
  if (record < collisionList || record >= collisionList + maxCollisions) return;
  const uint32_t base = heapObjectAddress(collisionHeap, collisionList);
  const uint32_t w[4] = {BaseObject::blockOf(record->object1), BaseObject::blockOf(record->object2), bits(record->time),
                         record->next ? base + uint32_t(record->next - collisionList) * 16 : 0u};
  storeWords(collisionHeap, collisionList, uint32_t(record - collisionList) * 16, w, 4);
}

// MCX.EXE 2.99.7.2601 @ 0x00657f40 ?findNextPending@CollisionSystem@@IAEPAUCollisionRecord@@XZ (CollisionSystem::findNextPending)
CollisionRecord* CollisionSystem::findNextPending() { return nullptr; }

// MCX.EXE 2.99.7.2601 @ 0x00657f50 ?addPendingCollision@CollisionSystem@@QAEJPAVGameObject@@0M@Z (CollisionSystem::addPendingCollision)
int32_t CollisionSystem::addPendingCollision(GameObject*, GameObject*, float) { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x00657f60 ?timeToImpact@CollisionSystem@@QAEMPAVGameObject@@0@Z (CollisionSystem::timeToImpact)
// 0 for two already touching; else the seconds until they meet, if they close and meet within a frame's length;
// else -1. Never called.
float CollisionSystem::timeToImpact(GameObject* obj1, GameObject* obj2) {
  const vector_3d p1 = obj1->getPosition();
  const vector_3d p2 = obj2->getPosition();
  vector_3d apart = less(p2, p1);
  const float groundDistance = float(double(apart.y) * apart.y + double(apart.x) * apart.x);
  const float r1 = obj1->getExtentRadius();
  const double reach = double(obj2->getExtentRadius()) + r1;
  const float reach2 = float(reach * reach);
  if (x87Below(double(groundDistance), double(reach2))) return 0.0f;  // 0x658019
  const vector_3d v1 = obj1->getVelocity();
  const vector_3d v2 = obj2->getVelocity();
  const float frame = shell.frameLength;
  const vector_3d next1 = added(scaled(v1, frame), p1);
  const vector_3d next2 = added(scaled(v2, frame), p2);
  vector_3d move1 = less(next1, p1);
  vector_3d move2 = next2 - p2;
  if (!((move1 | move2) >= 0.0)) {
    vector_3d closing = v2 - v1;
    const float along = float(apart | closing);
    const double when = -(double(along) / (closing | closing));
    const float time = float(when);
    if (!(when > double(frame))) {
      const vector_3d nearest = apart + closing * time;
      if (!(double(nearest.y) * nearest.y + double(nearest.x) * nearest.x >= double(reach2))) return time;
    }
  }
  return -1.0f;
}

// MCX.EXE 2.99.7.2601 @ 0x00658290 ?destroy@CollisionSystem@@QAEXXZ (CollisionSystem::destroy)
// The grid, then the heap (the records with it), then the alerts.
void CollisionSystem::destroy() {
  if (collisionGrid != nullptr) {
    collisionGrid->destroy();
    delete collisionGrid;
  }
  collisionGrid = nullptr;
  if (collisionHeap != nullptr) {
    heapObjectAbandon(collisionList);
    collisionList = nullptr;
    delete collisionHeap;
  }
  collisionHeap = nullptr;
  if (globalCollisionAlert != nullptr) {
    globalCollisionAlert->destroy();
    delete globalCollisionAlert;
  }
  globalCollisionAlert = nullptr;
}
