// The ground vehicles' probe (tests/differential/test_gvehicles.py): a GroundVehicle's fields past Mover's in the
// original's layout and its functions by number.
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Object/gvehicl.h"
#include "Object/mover.h"
#include "Object/objtype.h"
#include "Object/team.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

extern "C" int32_t probe_el_kind(GameObject* o);

namespace {
uint32_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
template <class T>
void put(uint8_t* img, int off, T v) {
  std::memcpy(img + off, &v, sizeof v);
}
template <class T>
T at(const uint8_t* img, int off) {
  T v;
  std::memcpy(&v, img + off, sizeof v);
  return v;
}
}  // namespace

// 14 for a GroundVehicle, else the elementals' probe's kinds.
PROBE int32_t probe_gv_kind(GameObject* o) {
  return dynamic_cast<GroundVehicle*>(o) != nullptr ? 14 : probe_el_kind(o);
}

// The fields from +0x8a0 (0xa8 bytes); the pointers apart, port pointers: [0] the smoke, [1..10] carried, [11..14]
// the seats' pilots, [15] the marine. The crew's name is its block's address in systemHeap.
PROBE void probe_gv_tail(GroundVehicle* v, uint8_t* out, uint64_t* ptrs) {
  std::memset(out, 0, 0xa8);
  std::memset(ptrs, 0, 16 * sizeof(uint64_t));
  put(out, 0x00, v->field8a0), put(out, 0x04, v->field8a4), put(out, 0x08, v->field8a8);
  put(out, 0x0c, v->turretRotation), put(out, 0x10, v->field8b0), put(out, 0x14, v->field8b4);
  put(out, 0x18, v->field8b8), put(out, 0x1c, int32_t(v->statusWindow != nullptr)), put(out, 0x24, v->field8c4);
  put(out, 0x28, v->canRefit), put(out, 0x2c, v->refitting), put(out, 0x30, v->mineSweeper);
  put(out, 0x34, v->field8d4), put(out, 0x38, v->layingMines), put(out, 0x3c, v->minesToLay);
  put(out, 0x40, v->field8e0), put(out, 0x44, v->field8e4), put(out, 0x48, v->canCarry);
  put(out, 0x84, v->seats);
  put(out, 0x88, v->crew != nullptr ? systemHeap->addressOf(v->crew) : 0u);
  put(out, 0x8c, v->notMineYet), put(out, 0x94, v->field934), put(out, 0x98, v->battleRating);
  put(out, 0x9c, v->descIndex), put(out, 0xa0, v->nameIndex), put(out, 0xa4, v->mineWaitTime);
  ptrs[0] = reinterpret_cast<uint64_t>(v->smoke);
  for (int i = 0; i < 10; ++i) ptrs[1 + i] = reinterpret_cast<uint64_t>(v->carried[i]);
  for (int i = 0; i < 4; ++i) ptrs[11 + i] = reinterpret_cast<uint64_t>(v->seatPilots[i]);
  ptrs[15] = reinterpret_cast<uint64_t>(v->marine);
}
// The same set (the crew's name kept, the test never sets it).
PROBE void probe_gv_set_tail(GroundVehicle* v, const uint8_t* in, const uint64_t* ptrs) {
  v->field8a0 = at<int32_t>(in, 0x00), v->field8a4 = at<int32_t>(in, 0x04), v->field8a8 = at<int32_t>(in, 0x08);
  v->turretRotation = at<float>(in, 0x0c), v->field8b0 = at<int32_t>(in, 0x10), v->field8b4 = at<int32_t>(in, 0x14);
  v->field8b8 = at<int32_t>(in, 0x18);
  if (at<int32_t>(in, 0x1c) == 0) v->statusWindow = nullptr;
  v->field8c4 = at<int32_t>(in, 0x24);
  v->canRefit = at<int32_t>(in, 0x28), v->refitting = at<int32_t>(in, 0x2c), v->mineSweeper = at<int32_t>(in, 0x30);
  v->field8d4 = at<float>(in, 0x34), v->layingMines = at<int32_t>(in, 0x38), v->minesToLay = at<int32_t>(in, 0x3c);
  v->field8e0 = at<int32_t>(in, 0x40), v->field8e4 = at<int32_t>(in, 0x44), v->canCarry = at<int32_t>(in, 0x48);
  v->seats = at<uint8_t>(in, 0x84), v->notMineYet = at<int32_t>(in, 0x8c), v->field934 = at<int32_t>(in, 0x94);
  v->battleRating = at<int32_t>(in, 0x98), v->descIndex = at<int32_t>(in, 0x9c), v->nameIndex = at<int32_t>(in, 0xa0);
  v->mineWaitTime = at<float>(in, 0xa4);
  v->smoke = reinterpret_cast<GameObject*>(ptrs[0]);
  for (int i = 0; i < 10; ++i) v->carried[i] = reinterpret_cast<GameObject*>(ptrs[1 + i]);
  for (int i = 0; i < 4; ++i) v->seatPilots[i] = reinterpret_cast<MechWarrior*>(ptrs[11 + i]);
  v->marine = reinterpret_cast<Mover*>(ptrs[15]);
}

// The vehicle's functions by number (test_gvehicles.py's FUNCTIONS); a's words in, out's words back.
PROBE int32_t probe_gv_call(GroundVehicle* v, int32_t fn, const uint64_t* a, uint64_t* out) {
  auto I = [&](int k) { return int32_t(uint32_t(a[k])); };
  auto P = [&](int k) { return reinterpret_cast<void*>(a[k]); };
  switch (fn) {
    case 0: return v->GroundVehicle::init(), 0;
    case 1: return v->GroundVehicle::init(static_cast<ObjectType*>(P(0)));
    case 2: return v->GroundVehicle::init(static_cast<FitIniFile*>(P(0)));
    case 3: return v->GroundVehicle::setControl(uint32_t(a[0]), uint32_t(a[1]), 0);
    case 4: return v->GroundVehicle::calcCV(I(0));
    case 5: out[0] = bits(v->GroundVehicle::getTotalEffectiveness()); return 0;
    case 6: return v->GroundVehicle::disable(I(0)), 0;
    case 7: return v->GroundVehicle::destroy(), 0;
    case 8: return v->createVehiclePilot(), 0;
    case 9: {
      const vector_3d p = v->GroundVehicle::getPositionFromHS(uint32_t(a[0]));
      out[0] = bits(p.x), out[1] = bits(p.y), out[2] = bits(p.z);
      return 0;
    }
    case 10: return v->GroundVehicle::getIfaceName() == v->ifaceName ? 1 : 0;
    case 11: return v->setTeam(static_cast<Team*>(P(0)));
  }
  return -0x7777;
}

// A plate of the armor the test sets (the 8-byte records at +0x10c: the current points, the maximum a byte).
PROBE void probe_gv_armor(GroundVehicle* v, int32_t k, float cur, int32_t maximum) {
  auto* plate = static_cast<MoverArmorLocation*>(v->armor) + k;
  plate->cur = cur;
  plate->max = uint8_t(maximum);
}

// Body location i in the original's 20 bytes: the first word, the data's presence (+8), the structure left (+0xc),
// the most (+0x11) and the state (+0x12); the other bytes zero.
PROBE void probe_gv_body(GroundVehicle* v, int32_t i, uint8_t* out) {
  std::memset(out, 0, 0x14);
  const MoverBodyLocation& b = v->body[i];
  std::memcpy(out, b.field00, 4);
  put(out, 0x08, b.data != nullptr ? 1u : 0u);
  put(out, 0x0c, b.curStructure);
  out[0x11] = b.maxStructure, out[0x12] = b.state;
}
