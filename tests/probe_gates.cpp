// The probe's gates (MC1-92): read and set in the original's layout, their functions called, the type's fields set,
// the unit's isJumping stood in for, GameEvents' forceGatesClosed set. For tests/differential/test_gates.py (on
// test_terrobjs.py's world: probe_terrobj.cpp).
#include <cstdint>
#include <cstring>

#include "Appear/apprtype.h"
#include "Camera/camera.h"
#include "Engine/celement.h"
#include "Lib/Heap.h"
#include "Object/gate.h"
#include "Object/objevnt.h"
#include "Object/wchunk.h"
#include "gui/events.h"
#include "sprite/puactor.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

extern "C" void probe_go_get(GameObject* o, uint8_t* img, uint64_t* ptrs);
extern "C" void probe_go_set(GameObject* o, const uint8_t* img, const uint64_t* ptrs);
extern "C" int32_t probe_mt_kind(GameObject* o);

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

}  // namespace

// The object's kind: 14 a gate; else probe_mt_kind's.
PROBE int32_t probe_gt_kind(GameObject* o) {
  if (dynamic_cast<Gate*>(o) != nullptr) return 14;
  return probe_mt_kind(o);
}

// The gate in the original's layout (0x100 bytes). The pointers apart: BigGameObject's 7, then [7] its fire, [8] the
// unit in it (offender). Heap blocks' addresses go in the image (the appearance's, the name's in systemHeap).
PROBE void probe_gt_get(GameObject* o, uint8_t* img, uint64_t* ptrs) {
  std::memset(img, 0, 0x100);
  std::memset(ptrs, 0, 12 * sizeof(uint64_t));
  probe_go_get(o, img, ptrs);
  auto* g = dynamic_cast<Gate*>(o);
  if (g == nullptr) return;
  put(img, 0x84, g->justCreated);
  put(img, 0x88, appearanceBlock(g->appearance));
  put(img, 0x8c, g->pixelOffsetX), put(img, 0x90, g->pixelOffsetY);
  put(img, 0x94, g->vertexNumber), put(img, 0x98, g->blockNumber);
  put(img, 0x9c, g->field9c), put(img, 0xa0, g->fieldA0), put(img, 0xa4, g->fieldA4), put(img, 0xa8, g->fieldA8);
  put(img, 0xac, g->fieldAc), put(img, 0xb0, g->fieldB0);
  put(img, 0xb4, g->tileCol), put(img, 0xb8, g->tileRow);
  put(img, 0xbc, g->tileX), put(img, 0xc0, g->tileY), put(img, 0xc4, g->tileElevation);
  put(img, 0xc8, g->onFire);
  ptrs[7] = ptr(g->fire);
  put(img, 0xd0, g->fieldD0);
  put(img, 0xd4, g->destroyed), put(img, 0xd8, g->lockedOpen), put(img, 0xdc, g->lockedClosed);
  put(img, 0xe0, g->wantOpen), put(img, 0xe4, g->open), put(img, 0xe8, g->opening), put(img, 0xec, g->closed);
  put(img, 0xf0, g->closing), put(img, 0xf4, g->dying);
  put(img, 0xf8, systemBlock(g->name));
  ptrs[8] = ptr(g->offender);
}

// Fields set from the original's layout (the pointers and the heap blocks kept).
PROBE void probe_gt_set(GameObject* o, const uint8_t* img) {
  uint64_t ptrs[7];
  uint8_t base[0x84];
  probe_go_get(o, base, ptrs);
  std::memcpy(base, img, 0x84);
  probe_go_set(o, base, ptrs);
  auto* g = dynamic_cast<Gate*>(o);
  if (g == nullptr) return;
  g->justCreated = at<int32_t>(img, 0x84);
  g->pixelOffsetX = at<int32_t>(img, 0x8c), g->pixelOffsetY = at<int32_t>(img, 0x90);
  g->vertexNumber = at<int32_t>(img, 0x94), g->blockNumber = at<int32_t>(img, 0x98);
  g->field9c = at<int32_t>(img, 0x9c), g->fieldA0 = at<int32_t>(img, 0xa0), g->fieldA4 = at<int32_t>(img, 0xa4);
  g->fieldA8 = at<int32_t>(img, 0xa8), g->fieldAc = at<int32_t>(img, 0xac), g->fieldB0 = at<int32_t>(img, 0xb0);
  g->tileCol = at<int32_t>(img, 0xb4), g->tileRow = at<int32_t>(img, 0xb8);
  g->tileX = at<float>(img, 0xbc), g->tileY = at<float>(img, 0xc0), g->tileElevation = at<float>(img, 0xc4);
  g->onFire = at<int32_t>(img, 0xc8);
  g->fieldD0 = at<int32_t>(img, 0xd0);
  g->destroyed = at<int32_t>(img, 0xd4), g->lockedOpen = at<int32_t>(img, 0xd8);
  g->lockedClosed = at<int32_t>(img, 0xdc), g->wantOpen = at<int32_t>(img, 0xe0), g->open = at<int32_t>(img, 0xe4);
  g->opening = at<int32_t>(img, 0xe8), g->closed = at<int32_t>(img, 0xec), g->closing = at<int32_t>(img, 0xf0);
  g->dying = at<int32_t>(img, 0xf4);
}

// The unit in it (+0xfc), an object of the test's or none.
PROBE void probe_gt_set_offender(GameObject* o, GameObject* unit) {
  if (auto* g = dynamic_cast<Gate*>(o)) g->offender = unit;
}

// The functions, by number (test_gates.py's FUNCTIONS): 0 update, 1 render, 2 isVisible(eye), 3 kill, 5 handleEvent,
// 6 getBlockAndVertexNumber, 7 handleWeaponHit, 8 killFireObject, 9 setTerrainPosition, 10 lightOnFire,
// 11 getAppearance, 12 the type's handleCollision, 13 its handleDestruction, 14 isRevealed, 15 openGate,
// 16 blowAnyOffendingObject, 17 destroyGate, 19 setAlignment, 26 init(), 29 isBuilding. Arguments: words (pointers as
// the port's); the answer in out. Returns 0 when it isn't a gate or the number isn't known.
PROBE int32_t probe_gt_call(GameObject* o, int32_t fn, const uint64_t* a, uint64_t* out) {
  for (int k = 0; k < 9; k++) out[k] = 0;
  auto* g = dynamic_cast<Gate*>(o);
  if (g == nullptr) return 0;
  auto G = [&](int k) { return reinterpret_cast<GameObject*>(a[k]); };
  switch (fn) {
    case 0: out[0] = uint32_t(g->update()); return 1;
    case 1: g->render(); return 1;
    case 2: out[0] = uint32_t(g->isVisible(eye)); return 1;
    case 3: out[0] = uint32_t(g->kill()); return 1;
    case 5: {
      ObjectEvent event;
      event.type = int32_t(a[0]), event.value = int32_t(a[1]);
      out[0] = uint32_t(g->handleEvent(&event));
      return 1;
    }
    case 6: {
      int32_t block = int32_t(a[0]), vertex = int32_t(a[1]);
      g->getBlockAndVertexNumber(block, vertex);
      out[0] = uint32_t(block), out[1] = uint32_t(vertex);
      return 1;
    }
    case 7: {
      _WeaponShotInfo shot;
      shot.attacker = G(0), shot.masterId = int32_t(a[1]), shot.damage = fl(a[2]);
      shot.hitLocation = int32_t(a[3]), shot.entryAngle = fl(a[4]);
      out[0] = uint32_t(g->handleWeaponHit(a[5] != 0 ? &shot : nullptr, int32_t(a[6])));
      return 1;
    }
    case 8: g->killFireObject(); return 1;
    case 9: g->setTerrainPosition(vector_2d{fl(a[0]), fl(a[1])}, vector_2d{fl(a[2]), fl(a[3])}); return 1;
    case 10: g->lightOnFire(fl(a[0])); return 1;
    case 11: out[0] = appearanceBlock(g->getAppearance()); return 1;
    case 12: out[0] = uint32_t(g->objectType->handleCollision(g, G(0))); return 1;
    case 13: out[0] = uint32_t(g->objectType->handleDestruction(g, nullptr)); return 1;
    case 14: out[0] = uint32_t(g->isRevealed()); return 1;
    case 15: g->openGate(); return 1;
    case 16: g->blowAnyOffendingObject(); return 1;
    case 17: g->destroyGate(int32_t(a[0])); return 1;
    case 19: g->setAlignment(int32_t(a[0])); return 1;
    case 26: g->init(); return 1;
    case 29: out[0] = uint32_t(g->isBuilding()); return 1;
    default: return 0;
  }
}

// A field of the gate's type set, by its offset in the original's GateType: ObjectType's explosion (+0x14), DmgLevel,
// BlownEffectId, BasePixelOffsetX and Y, ExplosionDamage and Radius, OpenRadius, LittleExtent, BlocksLineOfFire.
PROBE int32_t probe_gt_type_field(GameObject* o, int32_t off, uint32_t w) {
  auto* g = dynamic_cast<Gate*>(o);
  if (g == nullptr) return 0;
  auto* t = static_cast<GateType*>(g->objectType);
  switch (off) {
    case 0x14: t->explosionObject = int32_t(w); return 1;
    case 0x30: t->dmgLevel = w; return 1;
    case 0x34: t->blownEffectId = w; return 1;
    case 0x44: t->basePixelOffsetX = int32_t(w); return 1;
    case 0x48: t->basePixelOffsetY = int32_t(w); return 1;
    case 0x4c: t->explosionDamage = fl(w); return 1;
    case 0x50: t->explosionRadius = fl(w); return 1;
    case 0x54: t->openRadius = fl(w); return 1;
    case 0x58: t->littleExtent = fl(w); return 1;
    case 0x60: t->blocksLineOfFire = int32_t(w); return 1;
    default: return 0;
  }
}

// The gate's appearance (the image's +0x88), and its haze table (+0x64, render's): -1 no appearance, 0 none, 1 one.
PROBE Appearance* probe_gt_appearance(GameObject* o) {
  auto* g = dynamic_cast<Gate*>(o);
  return g != nullptr ? g->appearance : nullptr;
}
PROBE int32_t probe_gt_haze(GameObject* o) {
  auto* g = dynamic_cast<Gate*>(o);
  if (g == nullptr || g->appearance == nullptr) return -1;
  return g->appearance->hazeTable != nullptr ? 1 : 0;
}

// GameEvents' forceGatesClosed (0x007ab1e8).
PROBE void probe_gt_force_closed(int32_t v) { events.forceGatesClosed = v; }

// The gate's name's text.
PROBE const char* probe_gt_name(GameObject* o) {
  auto* g = dynamic_cast<Gate*>(o);
  return g != nullptr ? g->name : nullptr;
}

// The element pool's memory emptied (the test's frames start from zeros on both sides: an element that doesn't name
// itself, a pop-up's, keeps the bytes before it, which differ between the original's region and the port's pool).
PROBE void probe_gt_clear_elements() {
  // (before the frame's reset: the part handed out since the last, from the edge up)
  if (ElementPool::poolHeap == nullptr || ElementPool::poolHeap->getHeapPtr() == nullptr) return;
  const int64_t from = ElementPool::dataEdge > 0 ? (2 * int64_t(ElementPool::dataEdge)) & ~int64_t(7) : 0;
  std::memset(ElementPool::poolHeap->getHeapPtr() + from, 0, size_t(2 * int64_t(ElementPool::size) - from));
}
