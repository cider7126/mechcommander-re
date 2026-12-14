// The probe's shots (MC1-77): bullets, lasers and projectile lasers read and set in the original's layout and their
// functions called. For tests/differential/test_shots.py (on test_effects.py's world: probe_effects.cpp).
#include <cstdint>
#include <cstring>

#include "Appear/apprtype.h"
#include "Lib/Heap.h"
#include "Object/artlry.h"
#include "Object/bullet.h"
#include "Object/laser.h"
#include "Object/objwtch.h"
#include "Object/prjlase.h"
#include "ai/move.h"
#include "sprite/armactor.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

// probe_gameobj.cpp's: BigGameObject's 0x84 bytes and its pointers (7 words).
extern "C" void probe_go_get(GameObject* o, uint8_t* img, uint64_t* ptrs);
extern "C" void probe_go_set(GameObject* o, const uint8_t* img, const uint64_t* ptrs);
// probe_effects.cpp's: an effect's kind (0..3, -1 another).
extern "C" int32_t probe_fx_kind(GameObject* o);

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
uint64_t bits(float f) {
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

// A shot's info in the original's 0x14 bytes, its attacker apart (ptrs).
void getShot(const _WeaponShotInfo& s, uint8_t* img, int off, uint64_t* attacker) {
  *attacker = ptr(s.attacker);
  put(img, off + 4, s.masterId), put(img, off + 8, s.damage), put(img, off + 0xc, s.hitLocation);
  put(img, off + 0x10, s.entryAngle);
}
void setShot(_WeaponShotInfo& s, const uint8_t* img, int off) {
  s.masterId = at<int32_t>(img, off + 4), s.damage = at<float>(img, off + 8);
  s.hitLocation = at<int32_t>(img, off + 0xc), s.entryAngle = at<float>(img, off + 0x10);
}
void getVector(const vector_3d& v, uint8_t* img, int off) {
  put(img, off, v.x), put(img, off + 4, v.y), put(img, off + 8, v.z);
}
vector_3d vectorAt(const uint8_t* img, int off) {
  return {at<float>(img, off), at<float>(img, off + 4), at<float>(img, off + 8)};
}

}  // namespace

// The object's kind: 4 Bullet, 5 Laser, 6 ProjectileLaser; else probe_fx_kind's.
PROBE int32_t probe_sh_kind(GameObject* o) {
  if (dynamic_cast<Bullet*>(o) != nullptr) return 4;
  if (dynamic_cast<Laser*>(o) != nullptr) return 5;
  if (dynamic_cast<ProjectileLaser*>(o) != nullptr) return 6;
  return probe_fx_kind(o);
}

// The shot in the original's layout (0x130 bytes at most; its target position's value at 0x130). The pointers apart:
// BigGameObject's 7, then [7] the owner, [8] the target, [9] the target position (set or not), [10] the appearance's
// block, [11] the smoke, [12] the light, [13..17] the shots' attackers (a laser's one in [13]).
PROBE void probe_sh_get(GameObject* o, uint8_t* img, uint64_t* ptrs) {
  std::memset(img, 0, 0x140);
  std::memset(ptrs, 0, 18 * sizeof(uint64_t));
  probe_go_get(o, img, ptrs);
  if (auto* b = dynamic_cast<Bullet*>(o)) {
    put(img, 0x84, b->justCreated);
    ptrs[7] = ptr(b->owner), put(img, 0x8c, b->ownerHotSpot), ptrs[8] = ptr(b->target);
    put(img, 0x94, b->targetHotSpot);
    ptrs[9] = b->targetPosition != nullptr;
    if (b->targetPosition != nullptr) getVector(*b->targetPosition, img, 0x130);
    put(img, 0x9c, b->closest), ptrs[10] = appearanceBlock(b->appearance), put(img, 0xa4, b->numShots);
    for (int k = 0; k < 5; k++) getShot(b->shots[k], img, 0xa8 + 0x14 * k, &ptrs[13 + k]);
    ptrs[11] = ptr(b->smoke), getVector(b->flight, img, 0x110), ptrs[12] = ptr(b->light);
    put(img, 0x120, b->depth);
  } else if (auto* l = dynamic_cast<Laser*>(o)) {
    img[0x84] = l->stage;
    put(img, 0x88, l->timer), put(img, 0x8c, l->cool), put(img, 0x90, l->hot);
    ptrs[7] = ptr(l->owner.object), put(img, 0x98, l->ownerHotSpot), ptrs[8] = ptr(l->target.object);
    put(img, 0xa0, l->fieldA0);
    ptrs[9] = l->targetPosition != nullptr;
    if (l->targetPosition != nullptr) getVector(*l->targetPosition, img, 0x130);
    getShot(l->shot, img, 0xa8, &ptrs[13]);
    put(img, 0xbc, l->effectMade), put(img, 0xc0, l->frame), put(img, 0xc4, l->animTimer);
    put(img, 0xc8, l->frameTimer), put(img, 0xcc, l->justCreated), put(img, 0xd0, l->hitDealt);
  } else if (auto* p = dynamic_cast<ProjectileLaser*>(o)) {
    put(img, 0x84, p->justCreated);
    ptrs[7] = ptr(p->owner), put(img, 0x8c, p->ownerHotSpot), ptrs[8] = ptr(p->target);
    put(img, 0x94, p->targetHotSpot);
    ptrs[9] = p->targetPosition != nullptr;
    if (p->targetPosition != nullptr) getVector(*p->targetPosition, img, 0x130);
    put(img, 0x9c, p->closest), ptrs[10] = appearanceBlock(p->appearance);
    getShot(p->shot, img, 0xa4, &ptrs[13]);
    getVector(p->head, img, 0xb8), getVector(p->bulgeLeft, img, 0xc4), getVector(p->bulgeRight, img, 0xd0);
    getVector(p->tail, img, 0xdc), getVector(p->bulge, img, 0xe8);
    ptrs[11] = ptr(p->smoke), getVector(p->smokeFlight, img, 0xf8);
    const float* f = &p->frame.i.x;
    for (int k = 0; k < 9; k++) put(img, 0x104 + 4 * k, f[k]);
    ptrs[12] = ptr(p->light), put(img, 0x12c, p->depth);
  }
}

// Fields set from the original's layout (the pointers kept).
PROBE void probe_sh_set(GameObject* o, const uint8_t* img) {
  uint64_t ptrs[7];
  uint8_t base[0x84];
  probe_go_get(o, base, ptrs);
  std::memcpy(base, img, 0x84);
  probe_go_set(o, base, ptrs);
  if (auto* b = dynamic_cast<Bullet*>(o)) {
    b->justCreated = at<int32_t>(img, 0x84), b->ownerHotSpot = at<uint32_t>(img, 0x8c);
    b->targetHotSpot = at<uint32_t>(img, 0x94), b->closest = at<float>(img, 0x9c);
    b->numShots = at<int32_t>(img, 0xa4);
    for (int k = 0; k < 5; k++) setShot(b->shots[k], img, 0xa8 + 0x14 * k);
    b->flight = vectorAt(img, 0x110), b->depth = at<int32_t>(img, 0x120);
  } else if (auto* l = dynamic_cast<Laser*>(o)) {
    l->stage = img[0x84], l->timer = at<float>(img, 0x88), l->cool = at<uint32_t>(img, 0x8c);
    l->hot = at<uint32_t>(img, 0x90), l->ownerHotSpot = at<uint32_t>(img, 0x98), l->fieldA0 = at<int32_t>(img, 0xa0);
    setShot(l->shot, img, 0xa8);
    l->effectMade = at<int32_t>(img, 0xbc), l->frame = at<int32_t>(img, 0xc0), l->animTimer = at<float>(img, 0xc4);
    l->frameTimer = at<float>(img, 0xc8), l->justCreated = at<int32_t>(img, 0xcc), l->hitDealt = at<int32_t>(img, 0xd0);
  } else if (auto* p = dynamic_cast<ProjectileLaser*>(o)) {
    p->justCreated = at<int32_t>(img, 0x84), p->ownerHotSpot = at<uint32_t>(img, 0x8c);
    p->targetHotSpot = at<uint32_t>(img, 0x94), p->closest = at<float>(img, 0x9c);
    setShot(p->shot, img, 0xa4);
    p->head = vectorAt(img, 0xb8), p->bulgeLeft = vectorAt(img, 0xc4), p->bulgeRight = vectorAt(img, 0xd0);
    p->tail = vectorAt(img, 0xdc), p->bulge = vectorAt(img, 0xe8), p->smokeFlight = vectorAt(img, 0xf8);
    float* f = &p->frame.i.x;
    for (int k = 0; k < 9; k++) f[k] = at<float>(img, 0x104 + 4 * k);
    p->depth = at<int32_t>(img, 0x12c);
  }
}

// The functions, by number (test_shots.py's FUNCTIONS). Arguments: words (pointers as the port's); the answer in
// out[0..8].
PROBE int32_t probe_sh_call(GameObject* o, int32_t fn, const uint64_t* a, uint64_t* out) {
  auto* bullet = dynamic_cast<Bullet*>(o);
  auto* laser = dynamic_cast<Laser*>(o);
  auto* bolt = dynamic_cast<ProjectileLaser*>(o);
  auto G = [&](int k) { return reinterpret_cast<GameObject*>(a[k]); };
  auto V = [&](int k) { return vector_3d{fl(a[k]), fl(a[k + 1]), fl(a[k + 2])}; };
  for (int k = 0; k < 9; k++) out[k] = 0;
  switch (fn) {
    case 0: out[0] = uint32_t(o->update()); return 1;
    case 1: o->render(); return 1;
    case 2: out[0] = uint32_t(static_cast<BigGameObject*>(o)->onScreen()); return 1;
    case 4: out[0] = uint32_t(o->kill()); return 1;
    case 5: o->init(); return 1;
    case 14: {
      const frame_of_ref f = o->getFrame();
      const float* w = &f.i.x;
      for (int k = 0; k < 9; k++) out[k] = bits(w[k]);
      return 1;
    }
    case 15: {
      frame_of_ref f;
      float* w = &f.i.x;
      for (int k = 0; k < 9; k++) w[k] = fl(a[k]);
      o->setFrame(f);
      return 1;
    }
    case 23:
      out[0] = appearanceBlock(bullet ? bullet->getAppearancePtr() : bolt ? bolt->getAppearancePtr() : nullptr);
      return 1;
    case 25: out[0] = uint32_t(bullet ? bullet->isVisible() : bolt ? bolt->isVisible() : 0); return 1;
    case 26: {
      // connect(owner, position, info (a[4]: none when 0; its words a[5..9]), hot spot a[10])
      _WeaponShotInfo info;
      info.attacker = G(5), info.masterId = int32_t(a[6]), info.damage = fl(a[7]);
      info.hitLocation = int32_t(a[8]), info.entryAngle = fl(a[9]);
      _WeaponShotInfo* given = a[4] != 0 ? &info : nullptr;
      if (bullet) bullet->connect(G(0), V(1), int32_t(a[10]));
      if (laser) laser->connect(G(0), V(1), given, int32_t(a[10]));
      if (bolt) bolt->connect(G(0), V(1), given, int32_t(a[10]));
      return 1;
    }
    case 27:
      if (bullet) bullet->setOwner(G(0));
      if (bolt) bolt->setOwner(G(0));
      return 1;
    case 28:
      if (bullet) bullet->setTarget(G(0));
      if (bolt) bolt->setTarget(G(0));
      return 1;
    case 29:
      if (bullet) bullet->setTargetPosition(V(0));
      if (laser) laser->setTargetPosition(V(0));
      if (bolt) bolt->setTargetPosition(V(0));
      return 1;
    default: return 0;
  }
}

// A laser's watcher (0 its owner's, 1 its target's): the address the watcher list keeps.
PROBE uint64_t probe_sh_watcher(GameObject* o, int32_t which) {
  auto* l = dynamic_cast<Laser*>(o);
  if (l == nullptr) return 0;
  return ptr(which == 0 ? &l->owner.object : &l->target.object);
}
// The watcher list: its count, then each watcher's address (up to room).
PROBE int32_t probe_sh_watchers(uint64_t* out, int32_t room) {
  if (objectWatchers == nullptr) return -1;
  const int32_t n = objectWatchers->numWatchers;
  for (int32_t k = 0; k < n && k < room; k++) out[k] = ptr(objectWatchers->watchers[k]);
  return n;
}

// The laser buffer, its pane and window: their addresses in systemHeap (0 for none).
PROBE void probe_sh_laser_blocks(uint32_t* out) {
  out[0] = laserEffectBuffer != nullptr ? systemHeap->addressOf(laserEffectBuffer) : 0;
  out[1] = laserPane != nullptr ? systemHeap->addressOf(laserPane) : 0;
  out[2] = laserWindow != nullptr ? systemHeap->addressOf(laserWindow) : 0;
}

// The mines: their explosion's type, damage and range; a map cell's word1 read and set.
PROBE void probe_sh_mines(int32_t type, float damage, float range) {
  MineExplosion = type;
  MineSplashDamage = damage;
  MineSplashRange = range;
}
PROBE uint32_t probe_sh_cell(int32_t index) { return GameMap != nullptr ? GameMap->map[index].word1 : 0; }
PROBE void probe_sh_set_cell(int32_t index, uint32_t word1) {
  if (GameMap != nullptr) GameMap->map[index].word1 = word1;
}
// A laser's target (its watcher set, as the weapons that fire it set it).
PROBE void probe_sh_laser_target(GameObject* o, GameObject* target) {
  if (auto* l = dynamic_cast<Laser*>(o)) l->target.setWatcher(target);
}
// The map cell a world position falls in (row x width + column), -1 off the map.
PROBE int32_t probe_sh_cell_of(float x, float y, float z) {
  if (GameMap == nullptr) return -1;
  int32_t row = 0, col = 0, cellRow = 0, cellCol = 0;
  GameMap->worldToMapPos(vector_3d{x, y, z}, row, col, cellRow, cellCol);
  if (row < 0 || row >= GameMap->height || col < 0 || col >= GameMap->width) return -1;
  return row * GameMap->width + col;
}
