// The object queue and the block manager (MC1-58) for tests/differential/test_objque.py: stand-in objects whose
// virtual functions log each call and answer what the test set, beside the original's (docs/objects.md, "The object
// queue").
#include <array>
#include <map>
#include <cstdint>
#include <cstring>
#include <new>
#include <vector>

#include "Appear/appear.h"
#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Engine/celement.h"
#include "Object/bridge.h"
#include "Object/gameobj.h"
#include "Object/objblck.h"
#include "Lib/Heap.h"
#include "Object/object.h"
#include "Object/objevnt.h"
#include "Object/objque.h"
#include "Object/objtype.h"
#include "Object/objwtch.h"
#include "Object/team.h"
#include "Terrain/terrain.h"
#include "gui/aobject.h"
#include "gui/events.h"
#include "sprite/sprtmgr.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
std::vector<std::array<int64_t, 5>> qlog;
void L(int64_t a, int64_t b, int64_t c = 0, int64_t d = 0, int64_t e = 0) { qlog.push_back({a, b, c, d, e}); }
int64_t bitsOf(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

// What each stand-in answers.
struct QAnswers {
  int32_t update = 1, control = 0, group = 0, disabled = 0, destroyed = 0, transport = 0, visible = 0;
  float damage = 0, distance = 0;
  ObjectType* type = nullptr;
  void* appearance = nullptr;
};

class QObj : public GameObject {
 public:
  int32_t id = 0;
  QAnswers a;
  uint8_t image[0x200] = {};  // the class's own fields (from +0x38), as the original's layout
  static void operator delete(void* p) { ::operator delete(p); }
  ~QObj() override { L(id, 0x0c); }
  ObjectType* getObjectType() override {
    L(id, 0x10);
    return a.type;
  }
  int32_t update() override {
    L(id, 0x18);
    return a.update;
  }
  void render() override { L(id, 0x1c); }
  void* getAppearance() override {
    L(id, 0x20);
    return a.appearance;
  }
  int32_t handleEvent(ObjectEvent* event) override {
    L(id, 0x24, int64_t(reinterpret_cast<uintptr_t>(event)));
    return 0;
  }
  int32_t underPlayerControl() override {
    L(id, 0x2c);
    return a.control;
  }
  int32_t getGroupId() override {
    L(id, 0x30);
    return a.group;
  }
  void setPartId(int32_t id_) override {
    L(id, 0x3c, id_);
    partId = id_;
  }
  void setTerrainPosition(const vector_2d& p, const vector_2d& q) override {
    L(id, 0x78, bitsOf(p.x), bitsOf(p.y), bitsOf(q.x) << 32 | bitsOf(q.y));
  }
  int32_t isDisabled() override {
    L(id, 0xb8);
    return a.disabled;
  }
  int32_t isDestroyed() override {
    L(id, 0xbc);
    return a.destroyed;
  }
  int32_t killAnswer = 0;
  int32_t kill() override {
    L(id, 0x14);
    return killAnswer;
  }
  float getDamage() override {
    L(id, 0xc0);
    return a.damage;
  }
  void setDamage(float d) override { L(id, 0xc4, bitsOf(d)); }
  float distanceFrom(const vector_3d& goal) override {
    L(id, 0xd8, bitsOf(goal.x), bitsOf(goal.y), bitsOf(goal.z));
    return a.distance;
  }
  int32_t inTransport() override {
    L(id, 0x11c);
    return a.transport;
  }
  int32_t getWindowsVisible() override {
    L(id, 0x18c);
    return a.visible;
  }
};

class QApp : public Appearance {
 public:
  int32_t id = 0;
  AppearanceType* type = nullptr;
  AppearanceType* getAppearanceType() override {
    L(id, 0x14);
    return type;
  }
  int32_t recalcBounds(Camera* camera) override {
    L(id, 0x1c, int64_t(reinterpret_cast<uintptr_t>(camera)));
    return 0;
  }
};

class QWin : public aObject {
 public:
  int32_t id = 0, gx = 0, gy = 0;
  Camera* camera = nullptr;
  static void operator delete(void* p) { ::operator delete(p); }
  int32_t globalX() override {
    L(id, 0x38);
    return gx;
  }
  int32_t globalY() override {
    L(id, 0x3c);
    return gy;
  }
};

std::vector<int32_t> classOfType(0x1000, 9);
// What createObject gives an object of each class: its own fields' image and its type.
std::map<int32_t, std::pair<std::array<uint8_t, 0x200>, ObjectType*>> templates;
std::vector<QObj*> made;
int32_t nextId = 100000;
Team team;

// The block manager's createObject (the real one): objectTypeManager a manager of a base type of every number the
// classes' table covers (its objects made by the createInstance hook), only while the manager makes objects: the
// objects' destroy would ask it to let their types go. Never deleted (its types aren't in the types' heap).
struct BlockTypes {
  ObjectTypeManager* saved = objectTypeManager;
  BlockTypes() {
    static ObjectTypeManager* types = [] {
      auto* m = ::new ObjectTypeManager;
      for (int32_t n = 0; n < 0x1000; ++n) {
        auto* type = ::new ObjectType;
        type->objTypeNum = n;
        m->add(type);
      }
      return m;
    }();
    objectTypeManager = types;
  }
  ~BlockTypes() { objectTypeManager = saved; }
};
}  // namespace

// ---- Stand-ins.
PROBE void probe_oq_reset() {
  qlog.clear();
  made.clear();
  objectQueueHooks.eventCamera = [](aObject* w) -> Camera* {
    auto* win = static_cast<QWin*>(w);
    L(win->id, 0x100);
    return win->camera;
  };
  objectQueueHooks.classField = [](BaseObject* o, int32_t offset) -> int32_t {
    int32_t v;
    std::memcpy(&v, static_cast<QObj*>(o)->image + offset, 4);
    return v;
  };
  objectBlockHooks.setClassField = [](BaseObject* o, int32_t offset, int32_t bits) {
    std::memcpy(static_cast<QObj*>(o)->image + offset, &bits, 4);
  };
  objectBlockHooks.classSetup = [](GameObject* g, int32_t cls, uint8_t flags) {
    auto* o = static_cast<QObj*>(g);
    if (cls == 0x10) o->image[0xd4] = uint8_t(flags >> 4);
    if (cls == 0x1b) {
      const int32_t one = 1;
      std::memcpy(o->image + 0xe0, &one, 4);
      std::memcpy(o->image + 0xdc, &one, 4);
      int32_t sensor;
      std::memcpy(&sensor, o->image + 0x10c, 4);
      if (sensor != 0) L(sensor, 0x1001);  // SensorSystem::disable (its own address, as the test wrote it)
      int32_t appearance;
      std::memcpy(&appearance, o->image + 0x88, 4);
      L(appearance, 0x1002, 5, 0xff);  // the appearance's +0x34 (5, 0xff)
    }
    if (cls == 0x1f) L(o->id, 0x1003, 1);  // Gate::destroyGate(1)
  };
  objectBlockHooks.addToTurretRoster = [](GameObject* g) { L(static_cast<QObj*>(g)->id, 0x1004); };
  // What createObject makes (through blockTypes' types): an object of the type's class from the class's template.
  objectTypeHooks.createInstance = [](ObjectType* type) -> GameObject* {
    const int32_t typeNum = type->objTypeNum;
    auto* o = ::new QObj;
    o->id = nextId++;
    o->objectClass = typeNum >= 0 && typeNum < 0x1000 ? classOfType[size_t(typeNum)] : 9;
    auto t = templates.find(o->objectClass);
    if (t != templates.end()) {
      std::memcpy(o->image, t->second.first.data(), 0x200);
      o->objectType = o->a.type = t->second.second;
    }
    L(o->id, 0x2000, typeNum);
    made.push_back(o);
    return o;
  };
}
PROBE void probe_oq_unhook() {
  objectQueueHooks = ObjectQueueHooks{};
  objectBlockHooks = ObjectBlockHooks{};
  objectTypeHooks.createInstance = nullptr;
  objectList = nullptr, clanMechList = innerSphereMechList = nullptr;
}
PROBE int32_t probe_oq_log(int64_t* out, int32_t max) {
  const int32_t n = int32_t(qlog.size());
  for (int32_t i = 0; i < n && i < max; ++i) std::memcpy(out + 5 * i, qlog[size_t(i)].data(), 40);
  qlog.clear();
  return n;
}

// An object: its id (the log's), class, part id, the image of its own fields, its answers (7 ints: update, control,
// group, disabled, destroyed, transport, visible), damage, distance, type and appearance.
PROBE QObj* probe_oq_obj_new(int32_t id, int32_t cls, int32_t partId) {
  auto* o = ::new QObj;
  o->id = id, o->objectClass = cls, o->partId = partId;
  return o;
}
PROBE void probe_oq_obj_answers(QObj* o, const int32_t* ints, float damage, float distance, ObjectType* type,
                                void* appearance) {
  o->a = QAnswers{ints[0], ints[1], ints[2], ints[3], ints[4], ints[5], ints[6], damage, distance, type, appearance};
}
PROBE void probe_oq_obj_image(QObj* o, const uint8_t* image) { std::memcpy(o->image, image, 0x200); }
PROBE void probe_oq_obj_get(QObj* o, uint8_t* image, int32_t* fields, BaseObject** next) {
  std::memcpy(image, o->image, 0x200);
  fields[0] = o->objectClass, fields[1] = o->partId, fields[2] = o->field24, fields[3] = o->status, fields[4] = o->id;
  *next = o->queueNext;
}
PROBE void probe_oq_obj_next(BaseObject* o, BaseObject* next) { o->queueNext = next; }
PROBE int32_t probe_oq_made(QObj** out, int32_t max) {
  const int32_t n = int32_t(made.size());
  for (int32_t i = 0; i < n && i < max; ++i) out[i] = made[size_t(i)];
  made.clear();
  return n;
}
PROBE void probe_oq_classes(const int32_t* table) { classOfType.assign(table, table + 0x1000); }
PROBE void probe_oq_next_id(int32_t id) { nextId = id; }
PROBE void probe_oq_template(int32_t cls, const uint8_t* image, ObjectType* type) {
  std::array<uint8_t, 0x200> img;
  std::memcpy(img.data(), image, 0x200);
  templates[cls] = {img, type};
}

// A type: its number, extent and five levels from +0x30 (a MiscTerrainObjectType: every class's DmgLevel is +0x30).
PROBE ObjectType* probe_oq_type_new(int32_t num, float extent, const uint32_t* levels) {
  auto* t = ::new MiscTerrainObjectType;
  t->objTypeNum = num, t->extentRadius = extent;
  t->wallDmgLevel = levels[0], t->mediumWallDmgLevel = levels[1], t->lightWallDmgLevel = levels[2];
  t->bridgeDmgLevel = levels[3], t->forestDmgLevel = levels[4];
  return t;
}
PROBE AppearanceType* probe_oq_apptype_new(const int32_t* bounds) {
  auto* t = ::new AppearanceType;
  t->upperLeftX = bounds[0], t->upperLeftY = bounds[1], t->lowerRightX = bounds[2], t->lowerRightY = bounds[3];
  return t;
}
// An appearance: its id, +0x08, its screen bounds and screen position (getScreenPos with no camera).
PROBE QApp* probe_oq_app_new(int32_t id, int32_t field08, const float* bounds, float sx, float sy,
                             AppearanceType* type) {
  auto* a = ::new QApp;
  a->id = id, a->field08 = field08, a->type = type;
  a->upperLeftX = bounds[0], a->upperLeftY = bounds[1], a->lowerRightX = bounds[2], a->lowerRightY = bounds[3];
  a->screenPos = vector_2d{sx, sy};
  return a;
}
PROBE Camera* probe_oq_camera_new(int32_t scale) {
  auto* c = ::new Camera;
  c->cameraScale = scale;
  return c;
}
PROBE QWin* probe_oq_win_new(int32_t id, int32_t gx, int32_t gy, Camera* camera) {
  auto* w = ::new QWin;
  w->id = id, w->gx = gx, w->gy = gy, w->camera = camera;
  return w;
}
PROBE ObjectEvent* probe_oq_event_new(int32_t x, int32_t y, aObject* window) {
  auto* e = ::new ObjectEvent;
  e->event.x = x, e->event.y = y, e->eventObject = window;
  return e;
}

// ---- The lists.
PROBE ObjectQueueNode* probe_oq_node_new(const char* name) { return ::new ObjectQueueNode(name); }
PROBE void probe_oq_node_init(ObjectQueueNode* n, const char* name, int32_t block) { n->init(name, block); }
PROBE void probe_oq_node_set(ObjectQueueNode* n, ObjectQueueNode* next, BaseObject* head, BaseObject* tail,
                             int32_t block) {
  n->next = next, n->head = head, n->tail = tail, n->blockNumber = block;
}
PROBE void probe_oq_node_get(ObjectQueueNode* n, char* name, void** ptrs, int32_t* block) {
  std::memcpy(name, n->id, 8);
  ptrs[0] = n->next, ptrs[1] = n->head, ptrs[2] = n->tail;
  *block = n->blockNumber;
}
PROBE ObjectQueue* probe_oq_queue_new() { return ::new ObjectQueue; }
PROBE void probe_oq_queue_set(ObjectQueue* q, ObjectQueueNode* head, ObjectQueueNode* tail) {
  q->head = head, q->tail = tail;
}
PROBE void probe_oq_queue_get(ObjectQueue* q, void** ptrs) { ptrs[0] = q->head, ptrs[1] = q->tail; }

// The world: objectList and the mech lists; turn, gRestartRender, MaxObjectsDrawn, the four switches, the home
// team's id, eye; the block lists; MoverRoster; the terrain's vertex tables.
// Object.cpp (docs/objects.md, "Starting and ending the objects"): the globals cleared, objectTypeManager a stand-in
// (its init is test_objtypes'), so startObjects makes the lists and watchers.
PROBE void probe_oq_obj_kill(QObj* o, int32_t answer) { o->killAnswer = answer; }
PROBE void probe_oq_objects_reset(void* typeManager) {
  objectList = nullptr, clanMechList = innerSphereMechList = iconList = weaponList = nullptr;
  objectWatchers = nullptr;
  // An empty manager of the port's own (the objects' destructor asks it to let their type go).
  static ObjectTypeManager standIn;
  objectTypeManager = typeManager ? &standIn : nullptr;
}
PROBE int32_t probe_oq_start(int32_t typeHeap, int32_t objectHeap, int32_t maxWatchers) {
  return startObjects("object2", typeHeap, objectHeap, maxWatchers);
}
PROBE void probe_oq_end() { endObjects(); }
PROBE void probe_oq_destroy_object(QObj* o) { destroyObject(o); }
// objectList, clanMechList, innerSphereMechList, iconList, weaponList, objectWatchers; then the watchers' count, most
// and block address (in systemHeap).
PROBE void probe_oq_objects(void** out, int32_t* watchers) {
  out[0] = objectList, out[1] = clanMechList, out[2] = innerSphereMechList, out[3] = iconList, out[4] = weaponList;
  out[5] = objectWatchers;
  watchers[0] = objectWatchers ? objectWatchers->numWatchers : 0;
  watchers[1] = objectWatchers ? objectWatchers->maxWatchers : 0;
  watchers[2] = objectWatchers && objectWatchers->watchers ? int32_t(heapObjectAddress(systemHeap, objectWatchers->watchers)) : 0;
}

PROBE void probe_oq_lists(ObjectQueue* list, ObjectQueueNode* clan, ObjectQueueNode* innerSphere) {
  objectList = list, clanMechList = clan, innerSphereMechList = innerSphere;
}
PROBE void probe_oq_world(const int32_t* w, Camera* eyeCamera) {
  events.turn = w[0], gRestartRender = w[1], MaxObjectsDrawn = w[2];
  updateObjects = w[3], renderTerrainObjects = w[4], renderObjects = w[5], updateTerrainObjects = w[6];
  team.alignment = w[7];
  homeTeam = &team;
  eye = eyeCamera;
}
PROBE void probe_oq_block_lists(const int32_t* used, const int32_t* mover) {
  std::memcpy(usedBlockList, used, sizeof usedBlockList);
  std::memcpy(moverBlockList, mover, sizeof moverBlockList);
}
PROBE void probe_oq_roster(int32_t index, BaseObject* o) { MoverRoster[index] = o; }
PROBE void probe_oq_vertices(int32_t blocks, int32_t vertices, int32_t* offsets, int32_t* sx, int32_t* sy) {
  Terrain::totalBlocks = blocks, Terrain::totalVertices = vertices;
  Terrain::blockOffsets = offsets, Terrain::screenPosX = sx, Terrain::screenPosY = sy;
}
PROBE int32_t probe_oq_objects_in_list() { return ObjectQueue::objectsInList; }
PROBE void probe_oq_set_objects_in_list(int32_t n) { ObjectQueue::objectsInList = n; }

// ---- The calls: fn picks the function; a holds its arguments; the answer (a pointer or an int) and a float.
PROBE int64_t probe_oq_call(int32_t fn, void* self, const int64_t* a, float* f) {
  auto* node = static_cast<ObjectQueueNode*>(self);
  auto* queue = static_cast<ObjectQueue*>(self);
  auto ptr = [](int64_t v) { return reinterpret_cast<void*>(uintptr_t(v)); };
  auto obj = [&](int64_t v) { return static_cast<BaseObject*>(ptr(v)); };
  auto out = [](const void* p) { return int64_t(reinterpret_cast<uintptr_t>(p)); };
  auto ev = [&](int64_t v) { return static_cast<ObjectEvent*>(ptr(v)); };
  auto vec = [&](int32_t k) {
    float x, y, z;
    uint32_t u[3] = {uint32_t(a[k]), uint32_t(a[k + 1]), uint32_t(a[k + 2])};
    std::memcpy(&x, &u[0], 4), std::memcpy(&y, &u[1], 4), std::memcpy(&z, &u[2], 4);
    return vector_3d{x, y, z};
  };
  switch (fn) {
    case 0: return out(node->addNode(obj(a[0])));
    case 1: {
      BaseObject* at = obj(a[0]);
      BaseObject* r = node->Traverse(at);
      *reinterpret_cast<int64_t*>(f) = out(at);
      return out(r);
    }
    case 2: node->removeNode(obj(a[0]), obj(a[1])); return 0;
    case 3: node->destroy(); return 0;
    case 4: return node->remove(obj(a[0]));
    case 5: node->render(); return 0;
    case 6: node->update(); return 0;
    case 7: return out(node->findObjectFromEvent(ev(a[0]), int32_t(a[1])));
    case 8: return out(node->handleEvent(ev(a[0])));
    case 9: {
      std::memcpy(f, &a[3], 4);
      return out(node->findObject(vec(0), *f));
    }
    case 10: return node->makeObjDataBlock(static_cast<ObjData*>(ptr(a[0])));
    case 11: queue->addList(static_cast<ObjectQueueNode*>(ptr(a[0]))); return 0;
    case 12: return out(queue->findList(static_cast<const char*>(ptr(a[0]))));
    case 13: {
      BaseObject* at = obj(a[0]);
      BaseObject* r = queue->traverse(at);
      *reinterpret_cast<int64_t*>(f) = out(at);
      return out(r);
    }
    case 14: queue->render(); return 0;
    case 15: queue->update(); return 0;
    case 16: return out(queue->findObjectFromEvent(ev(a[0])));
    case 17: return out(queue->handleEvent(ev(a[0])));
    case 18: return out(queue->handleEvent(uint32_t(a[0]), ev(a[1])));
    case 19: return out(queue->findObject(vec(0)));
    case 20: return out(queue->findObjectId(int32_t(a[0])));
    case 21: return out(queue->findObjectFromPart(int32_t(a[0])));
    case 22: return out(queue->findObjectInGroup(obj(a[0]), int32_t(a[1])));
    case 23: return blockInList(int32_t(a[0]));
    case 24: return moverInList(int32_t(a[0]));
    case 25: {
      float x, y;
      const uint32_t ux = uint32_t(a[0]), uy = uint32_t(a[1]);
      std::memcpy(&x, &ux, 4), std::memcpy(&y, &uy, 4);
      return out(findObjectFromPos(x, y));
    }
    case 26: {
      IDString s;
      std::memcpy(s.id, ptr(a[0]), 8);
      s.init(static_cast<const char*>(ptr(a[1])));
      std::memcpy(ptr(a[0]), s.id, 8);
      return 0;
    }
    case 27: {
      IDString s;
      std::memcpy(s.id, ptr(a[0]), 8);
      return s == static_cast<const char*>(ptr(a[1]));
    }
    default: return -1;
  }
}

// ---- The block manager.
PROBE ObjectBlockManager* probe_ob_new() { return ::new ObjectBlockManager; }
PROBE int32_t probe_ob_init(ObjectBlockManager* m, const char* name) {
  BlockTypes types;
  return m->init(name);
}
PROBE int32_t probe_ob_update(ObjectBlockManager* m, int32_t readAll) {
  BlockTypes types;
  return m->update(readAll);
}
PROBE void probe_ob_update_all(ObjectBlockManager* m) { m->updateAllObjects(); }
PROBE void probe_ob_destroy_all(ObjectBlockManager* m) { m->destroyAllObjects(); }
PROBE void probe_ob_destroy(ObjectBlockManager* m) { m->destroy(); }
// heapSize, the heap, the packet buffer, the file; list i; vertexList.
PROBE void probe_ob_fields(ObjectBlockManager* m, uint64_t* out) {
  out[0] = m->heapSize, out[1] = reinterpret_cast<uintptr_t>(m->heap);
  out[2] = reinterpret_cast<uintptr_t>(m->packetBuffer), out[3] = reinterpret_cast<uintptr_t>(m->objectFile);
  out[4] = reinterpret_cast<uintptr_t>(vertexList);
}
PROBE ObjectQueueNode* probe_ob_list(ObjectBlockManager* m, int32_t i) { return m->lists[i]; }
PROBE const uint8_t* probe_ob_vertex_list() { return reinterpret_cast<const uint8_t*>(vertexList); }
