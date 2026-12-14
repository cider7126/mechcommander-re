// The probe's terrain objects, trees and fires (MC1-78): read and set in the original's layout and their functions
// called, the fires' list read, the hooks they reach logged. For tests/differential/test_terrobjs.py (on
// test_trains.py's world: probe_trains.cpp).
#include <cstdint>
#include <cstring>
#include <vector>

#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Sound/soundsys.h"
#include "Terrain/terrain.h"
#include "Color/Color.h"
#include "Engine/ceglist.h"
#include "Engine/cepoly.h"
#include "Engine/crater.h"
#include "Engine/elements.h"
#include "Lib/Heap.h"
#include "Object/collsn.h"
#include "Object/fire.h"
#include "Object/objevnt.h"
#include "Object/objtype.h"
#include "Object/smokmgr.h"
#include "Object/terrobj.h"
#include "Object/train.h"
#include "Object/tree.h"
#include "Object/wchunk.h"
#include "gui/events.h"
#include "sprite/actor.h"
#include "sprite/sprtmgr.h"
#include "mission/scenario.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

// probe_gameobj.cpp's and probe_trains.cpp's.
extern "C" void probe_go_get(GameObject* o, uint8_t* img, uint64_t* ptrs);
extern "C" void probe_go_set(GameObject* o, const uint8_t* img, const uint64_t* ptrs);
extern "C" int32_t probe_tr_kind(GameObject* o);
extern "C" int32_t probe_dl_element(int32_t kind, const void* e, uint32_t* out);
int32_t probe_fx_polygon(const PolygonElement* poly, uint32_t* out);  // (probe_effects.cpp)

namespace {

template <class T>
T at(const uint8_t* img, int off) {
  T v;
  std::memcpy(&v, img + off, sizeof v);
  return v;
}
template <class T>
void put(uint8_t* img, int off, T v) {
  std::memcpy(img + off, &v, sizeof v);
}
uint32_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
float fl(uint64_t w) {
  float f;
  const uint32_t u = uint32_t(w);
  std::memcpy(&f, &u, 4);
  return f;
}
uint64_t ptr(const void* p) { return reinterpret_cast<uint64_t>(p); }

uint32_t appearanceBlock(const void* p) {
  return p != nullptr ? heapObjectAddress(AppearanceTypeList::appearanceHeap, p) : 0;
}
uint32_t systemBlock(const void* p) { return p != nullptr ? systemHeap->addressOf(p) : 0; }

std::vector<uint64_t> toLog;
void log(std::initializer_list<uint64_t> words) {
  toLog.push_back(words.size());
  toLog.insert(toLog.end(), words);
}

// A shape's place: the sensor shapes (probe_trains.cpp's, 0x10 + k, by their header's frame count there: not
// reachable from here, so any shape outside the heaps below answers 0xff); (heap, address) for the sprite
// manager's shape heap (1), the smoke shapes' (2), the craters' (3), the types' (4); (0, 0) none.
void shapePlace(const uint8_t* shape, uint32_t* out) {
  out[0] = out[1] = 0;
  if (shape == nullptr) return;
  if (events.scenario != nullptr)
    for (int k = 0; k < 5; k++)
      if (shape == events.scenario->sensorShapes[k]) {
        out[0] = uint32_t(0x10 + k);
        return;
      }
  UserHeap* heaps[4] = {spriteManager != nullptr ? spriteManager->shapeHeap : nullptr,
                        smokeManager != nullptr ? smokeManager->sphereHeap : nullptr,
                        craterManager != nullptr ? craterManager->shapeHeap : nullptr,
                        ObjectTypeManager::objectTypeCache};
  for (int k = 0; k < 4; k++) {
    UserHeap* h = heaps[k];
    if (h != nullptr && h->heap != nullptr && shape >= h->heap && shape < h->heap + h->totalSize) {
      out[0] = uint32_t(k + 1);
      out[1] = h->addressOf(shape);
      return;
    }
  }
  out[0] = 0xff;
}

// The fields Tree and TerrainObject share (+0x84 to +0xcc), into the image and back.
template <class T>
void pieceGet(T* t, uint8_t* img, uint64_t* ptrs) {
  put(img, 0x84, t->justCreated);
  put(img, 0x88, appearanceBlock(t->appearance));
  put(img, 0x8c, t->pixelOffsetX), put(img, 0x90, t->pixelOffsetY);
  put(img, 0x94, t->vertexNumber), put(img, 0x98, t->blockNumber);
  put(img, 0x9c, t->field9c), put(img, 0xa0, t->fieldA0), put(img, 0xa4, t->fieldA4), put(img, 0xa8, t->fieldA8);
  put(img, 0xac, t->fieldAc), put(img, 0xb0, t->fieldB0);
  put(img, 0xb4, t->tileCol), put(img, 0xb8, t->tileRow);
  put(img, 0xbc, t->tileX), put(img, 0xc0, t->tileY), put(img, 0xc4, t->tileElevation);
  put(img, 0xc8, t->onFire);
  ptrs[7] = ptr(t->fire);
}
template <class T>
void pieceSet(T* t, const uint8_t* img) {
  t->justCreated = at<int32_t>(img, 0x84);
  t->pixelOffsetX = at<int32_t>(img, 0x8c), t->pixelOffsetY = at<int32_t>(img, 0x90);
  t->vertexNumber = at<int32_t>(img, 0x94), t->blockNumber = at<int32_t>(img, 0x98);
  t->field9c = at<int32_t>(img, 0x9c), t->fieldA0 = at<int32_t>(img, 0xa0), t->fieldA4 = at<int32_t>(img, 0xa4);
  t->fieldA8 = at<int32_t>(img, 0xa8), t->fieldAc = at<int32_t>(img, 0xac), t->fieldB0 = at<int32_t>(img, 0xb0);
  t->tileCol = at<int32_t>(img, 0xb4), t->tileRow = at<int32_t>(img, 0xb8);
  t->tileX = at<float>(img, 0xbc), t->tileY = at<float>(img, 0xc0), t->tileElevation = at<float>(img, 0xc4);
  t->onFire = at<int32_t>(img, 0xc8);
}

// The calls both classes share, by number (test_terrobjs.py's PIECE_FUNCTIONS).
template <class T>
bool pieceCall(T* t, int32_t fn, const uint64_t* a, uint64_t* out) {
  auto G = [&](int k) { return reinterpret_cast<GameObject*>(a[k]); };
  switch (fn) {
    case 0: out[0] = uint32_t(t->update()); return true;
    case 1: t->render(); return true;
    case 2: out[0] = uint32_t(t->isVisible(eye)); return true;
    case 3: out[0] = uint32_t(t->kill()); return true;
    case 4: t->init(); return true;
    case 5: {
      ObjectEvent event;
      event.type = int32_t(a[0]), event.value = int32_t(a[1]);
      out[0] = uint32_t(t->handleEvent(&event));
      return true;
    }
    case 6: {
      int32_t block = int32_t(a[0]), vertex = int32_t(a[1]);
      t->getBlockAndVertexNumber(block, vertex);
      out[0] = uint32_t(block), out[1] = uint32_t(vertex);
      return true;
    }
    case 7: {
      _WeaponShotInfo shot;
      shot.attacker = G(0), shot.masterId = int32_t(a[1]), shot.damage = fl(a[2]);
      shot.hitLocation = int32_t(a[3]), shot.entryAngle = fl(a[4]);
      out[0] = uint32_t(t->handleWeaponHit(a[5] != 0 ? &shot : nullptr, int32_t(a[6])));
      return true;
    }
    case 8: t->killFireObject(); return true;
    case 9: t->setTerrainPosition(vector_2d{fl(a[0]), fl(a[1])}, vector_2d{fl(a[2]), fl(a[3])}); return true;
    case 10: t->lightOnFire(fl(a[0])); return true;
    case 11: out[0] = appearanceBlock(t->getAppearance()); return true;
    case 12: out[0] = uint32_t(t->objectType->handleCollision(t, G(0))); return true;
    case 13: out[0] = uint32_t(t->objectType->handleDestruction(t, nullptr)); return true;
    case 14: out[0] = uint32_t(t->isRevealed()); return true;
    default: return false;
  }
}

}  // namespace

// The object's kind: 8 a tree, 9 a terrain object, 10 a fire; else probe_tr_kind's.
PROBE int32_t probe_to_kind(GameObject* o) {
  if (dynamic_cast<Tree*>(o) != nullptr) return 8;
  if (dynamic_cast<TerrainObject*>(o) != nullptr) return 9;
  if (dynamic_cast<Fire*>(o) != nullptr) return 10;
  return probe_tr_kind(o);
}

// The object in the original's layout (0x100 bytes room). The pointers apart: BigGameObject's 7, then [7] a tree's
// or terrain object's fire (an object), a fire's owner; [8] a fire's light. A heap block's address goes in the image
// (the appearance's, the fire's arrays').
PROBE void probe_to_get(GameObject* o, uint8_t* img, uint64_t* ptrs) {
  std::memset(img, 0, 0x100);
  std::memset(ptrs, 0, 12 * sizeof(uint64_t));
  probe_go_get(o, img, ptrs);
  if (auto* t = dynamic_cast<Tree*>(o)) {
    pieceGet(t, img, ptrs);
    put(img, 0xd0, t->falling), put(img, 0xd4, t->fallen), put(img, 0xd8, t->hit);
    const float* f = &t->frame.i.x;
    for (int k = 0; k < 9; k++) put(img, 0xdc + 4 * k, f[k]);
  } else if (auto* t = dynamic_cast<TerrainObject*>(o)) {
    pieceGet(t, img, ptrs);
  } else if (auto* f = dynamic_cast<Fire*>(o)) {
    put(img, 0x84, f->appearances != nullptr ? heapObjectAddress(systemHeap, f->appearances) : 0u);
    put(img, 0x88, f->appearanceClass), put(img, 0x8c, f->justCreated);
    put(img, 0x90, systemBlock(f->states)), put(img, 0x94, systemBlock(f->timeLeft));
    put(img, 0x98, f->extentRadius), put(img, 0x9c, f->done);
    put(img, 0xa4, systemBlock(f->offsets)), put(img, 0xa8, systemBlock(f->delays));
    put(img, 0xb0, f->lastSeen);
    ptrs[7] = ptr(f->owner), ptrs[8] = ptr(f->light);
  }
}

// Fields set from the original's layout (the pointers and the heap blocks kept).
PROBE void probe_to_set(GameObject* o, const uint8_t* img) {
  uint64_t ptrs[7];
  uint8_t base[0x84];
  probe_go_get(o, base, ptrs);
  std::memcpy(base, img, 0x84);
  probe_go_set(o, base, ptrs);
  if (auto* t = dynamic_cast<Tree*>(o)) {
    pieceSet(t, img);
    t->falling = at<int32_t>(img, 0xd0), t->fallen = at<int32_t>(img, 0xd4), t->hit = at<int32_t>(img, 0xd8);
    float* f = &t->frame.i.x;
    for (int k = 0; k < 9; k++) f[k] = at<float>(img, 0xdc + 4 * k);
  } else if (auto* t = dynamic_cast<TerrainObject*>(o)) {
    pieceSet(t, img);
  } else if (auto* f = dynamic_cast<Fire*>(o)) {
    f->appearanceClass = at<uint32_t>(img, 0x88), f->justCreated = at<int32_t>(img, 0x8c);
    f->extentRadius = at<float>(img, 0x98), f->done = at<int32_t>(img, 0x9c), f->lastSeen = at<int32_t>(img, 0xb0);
  }
}

// A fire's flames: each its appearance's block, state, time left, offset (3) and delay (floats' bits). Returns the
// flames.
PROBE int32_t probe_to_flames(GameObject* o, uint32_t* out, int32_t room) {
  auto* f = dynamic_cast<Fire*>(o);
  if (f == nullptr || f->appearances == nullptr) return 0;
  const int32_t n = static_cast<FireType*>(f->objectType)->totalFireShapes;
  for (int32_t i = 0; i < n && 7 * i + 6 < room; i++) {
    uint32_t* w = out + 7 * i;
    w[0] = appearanceBlock(f->appearances[i]), w[1] = uint32_t(f->states[i]), w[2] = bits(f->timeLeft[i]);
    w[3] = bits(f->offsets[i].x), w[4] = bits(f->offsets[i].y), w[5] = bits(f->offsets[i].z);
    w[6] = bits(f->delays[i]);
  }
  return n;
}
// A flame's state, time left and delay set (the arrays are the original's, so the test sets both sides).
PROBE void probe_to_set_flame(GameObject* o, int32_t i, int32_t state, float time, float delay) {
  if (auto* f = dynamic_cast<Fire*>(o)) f->states[i] = state, f->timeLeft[i] = time, f->delays[i] = delay;
}

// The functions, by number (test_terrobjs.py's): a tree's and a terrain object's PIECE_FUNCTIONS, then 15 getFrame,
// 16 setFrame (a tree), 17 setDamage(long) (a terrain object); a fire's FIRE_FUNCTIONS. Arguments: words (pointers
// as the port's); the answer in out[0..8].
PROBE int32_t probe_to_call(GameObject* o, int32_t fn, const uint64_t* a, uint64_t* out) {
  for (int k = 0; k < 9; k++) out[k] = 0;
  if (auto* t = dynamic_cast<Tree*>(o)) {
    if (pieceCall(t, fn, a, out)) return 1;
    if (fn == 15) {
      const frame_of_ref f = t->getFrame();
      const float* w = &f.i.x;
      for (int k = 0; k < 9; k++) out[k] = bits(w[k]);
      return 1;
    }
    if (fn == 16) {
      frame_of_ref f;
      float* w = &f.i.x;
      for (int k = 0; k < 9; k++) w[k] = fl(a[k]);
      t->setFrame(f);
      return 1;
    }
    return 0;
  }
  if (auto* t = dynamic_cast<TerrainObject*>(o)) {
    if (pieceCall(t, fn, a, out)) return 1;
    if (fn == 17) {
      t->setDamage(int32_t(a[0]));
      return 1;
    }
    return 0;
  }
  auto* f = dynamic_cast<Fire*>(o);
  if (f == nullptr) return 0;
  switch (fn) {
    case 0: out[0] = uint32_t(f->update()); return 1;
    case 1: f->render(); return 1;
    case 2: out[0] = uint32_t(f->isVisible(int32_t(a[0]))); return 1;
    case 3: out[0] = uint32_t(f->kill()); return 1;
    case 5: f->handleStaticCollision(); return 1;
    case 6: out[0] = bits(f->getExtentRadius()); return 1;
    case 7: f->setExtentRadius(fl(a[0])); return 1;
    case 8: f->finishFireNow(); return 1;
    case 9: f->addTimeLeftToBurn(fl(a[0])); return 1;
    case 10: out[0] = uint32_t(f->isRevealed()); return 1;
    case 11: out[0] = appearanceBlock(f->getAppearancePtr()); return 1;
    case 12: out[0] = uint32_t(f->objectType->handleCollision(f, reinterpret_cast<GameObject*>(a[0]))); return 1;
    case 13: out[0] = uint32_t(f->objectType->handleDestruction(f, nullptr)); return 1;
    default: return 0;
  }
}

// The fires' globals: maxFiresBurning set, the list let go, currentFireIndex set.
PROBE void probe_to_fires(int32_t maxFires, int32_t index) {
  freeMaxFiresList();
  maxFiresBurning = maxFires;
  currentFireIndex = index;
}
// The grid's radius (CollisionSystem::gridRadius, the extent's limit).
PROBE void probe_to_grid(uint32_t radius) { CollisionSystem::gridRadius = radius; }
// maxFiresList: out[0] currentFireIndex, out[1] the list's block, then maxFiresBurning slots (each the fire, the
// port's). Returns the words.
PROBE int32_t probe_to_fire_list(uint64_t* out, int32_t room) {
  int32_t n = 0;
  out[n++] = uint32_t(currentFireIndex);
  out[n++] = Fire::maxFiresList != nullptr ? heapObjectAddress(systemHeap, Fire::maxFiresList) : 0u;
  for (int32_t k = 0; Fire::maxFiresList != nullptr && k < maxFiresBurning && n < room; k++)
    out[n++] = ptr(Fire::maxFiresList[k]);
  return n;
}
// somethingOnFire, and set.
PROBE int32_t probe_to_something_on_fire(int32_t set) {
  const int32_t was = somethingOnFire;
  if (set >= 0) somethingOnFire = set;
  return was;
}

// The hooks the fires reach, logged as test_terrobjs.py's stand-ins log: 33 addLightOnFireChunk (the object, the
// time). The contacts are the real manager's (contacts.py).
PROBE void probe_to_hooks() {
  toLog.clear();
  fireHooks = FireHooks{};
  fireHooks.addLightOnFireChunk = [](GameObject* o, int32_t t) { log({33, ptr(o), uint32_t(t)}); };
}
PROBE void probe_to_unhook() {
  fireHooks = FireHooks{};
  freeMaxFiresList();
}
// The log since last read: each entry its length, then its words. Returns the words.
PROBE int32_t probe_to_log(uint64_t* out, int32_t n) {
  const int32_t size = int32_t(toLog.size());
  for (int32_t k = 0; k < size && k < n; k++) out[k] = toLog[size_t(k)];
  toLog.clear();
  return size;
}

// The draw list as probe_tr_list gives it, the types' heap's shapes (a tree's shadows) placed too (heap 4), and
// polygons (6, probe_fx_list's).
PROBE int32_t probe_to_list(uint32_t* out, int32_t room) {
  ElementBuffer& b = *ElementList;
  int32_t n = 0;
  out[n++] = uint32_t(b.numGroups);
  for (int32_t g = 0; g < b.numGroups && n + 3 < room; g++) {
    const ElementGroup& grp = b.groups[g];
    out[n++] = bits(grp.depth), out[n++] = uint32_t(grp.sortable), out[n++] = uint32_t(grp.count);
  }
  out[n++] = uint32_t(b.count);
  for (int32_t i = 0; i < b.count && n + 64 < room; i++) {
    if (const auto* e = dynamic_cast<const EllipseElement*>(b.elements[i])) {
      out[n++] = 7;
      out[n++] = bits(e->depth), out[n++] = bits(e->center.x), out[n++] = bits(e->center.y);
      out[n++] = bits(e->axes.x), out[n++] = bits(e->axes.y), out[n++] = uint32_t(e->color);
      continue;
    }
    if (const auto* l = dynamic_cast<const LineElement*>(b.elements[i])) {
      out[n++] = 0;
      out[n++] = 0, out[n++] = 0;
      n += probe_dl_element(0, l, out + n);
      continue;
    }
    if (const auto* poly = dynamic_cast<const PolygonElement*>(b.elements[i])) {
      n += probe_fx_polygon(poly, out + n);  // (a building's damage bars)
      continue;
    }
    const auto* v = dynamic_cast<const VFXElement*>(b.elements[i]);
    const auto* d = dynamic_cast<const DeltaElement*>(b.elements[i]);
    if (v == nullptr && d == nullptr) {
      out[n++] = 9;
      continue;
    }
    out[n++] = v != nullptr ? 4 : 3;
    shapePlace(v != nullptr ? v->shapes : d->shapes, out + n);
    n += 2;
    const int32_t k = probe_dl_element(v != nullptr ? 4 : 3, b.elements[i], out + n);
    const uint8_t* table = v != nullptr ? v->table : d->table;
    if (table != nullptr) {
      const uint8_t* f = gamePalette ? gamePalette->fadeTables : nullptr;
      const bool in = f != nullptr && table >= f && table < f + size_t(gamePalette->numFadeTables) * 0x100;
      out[n + 7] = in ? uint32_t(table - f) + 1 : 0xffffffffu;
    }
    n += k;
  }
  return n;
}

// A map vertex's place on the screen (Terrain::screenPosX/Y at index i: the block's first vertex plus its own).
PROBE void probe_to_screen_vertex(int32_t i, int32_t x, int32_t y) {
  Terrain::screenPosX[i] = x;
  Terrain::screenPosY[i] = y;
}
// The eye's haze (HazeLevel, HazeInc).
PROBE void probe_to_eye_haze(int32_t level, int32_t inc) {
  if (eye != nullptr) eye->hazeLevel = level, eye->hazeInc = inc;
}
// The object's type's extent radius (its bits), and set.
PROBE uint32_t probe_to_type_extent(GameObject* o) {
  return o->objectType != nullptr ? bits(o->objectType->extentRadius) : 0;
}
PROBE void probe_to_set_type_extent(GameObject* o, float radius) { o->objectType->extentRadius = radius; }
// A tree's or terrain object's appearance, or a fire's flame's.
PROBE Appearance* probe_to_appearance(GameObject* o, int32_t flame) {
  if (auto* t = dynamic_cast<Tree*>(o)) return t->appearance;
  if (auto* t = dynamic_cast<TerrainObject*>(o)) return t->appearance;
  if (auto* f = dynamic_cast<Fire*>(o)) return f->appearances != nullptr ? f->appearances[flame] : nullptr;
  return nullptr;
}
