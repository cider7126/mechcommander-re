// The purchase screen's pilots and components probe (tests/differential/test_logistics_purpilots.py, MC1-256): lists of pilots for hire
// made through the port, the calls on them, and their state dumped as numbers.
#include <cstdint>
#include <cstring>
#include <vector>

#include "Object/warrior.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "logistics/purchase.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
std::vector<PurPilotList*> ppLists;

void putText(std::vector<int32_t>& out, const char* s, size_t max) {
  for (size_t i = 0; i < max && s[i] != 0; ++i) out.push_back(uint8_t(s[i]));
  out.push_back(-1);
}

PurPilotData* nodeAt(PurPilotList* list, int32_t index) {
  PurPilotData* node = list->head;
  for (int32_t i = 0; node != nullptr && i < index; ++i) node = node->next;
  return node;
}
}  // namespace

PROBE void probe_pp_ranks(const float* weights, const float* scale, const int32_t* costs) {
  for (int32_t i = 0; i < 4; ++i) {
    SkillWeightings[i] = weights[i];
    WarriorRankScale[i] = scale[i];
    logFields.pilotCost[i] = costs[i];
  }
}

PROBE int32_t probe_pp_new_list() {
  ppLists.push_back(new PurPilotList{});
  return int32_t(ppLists.size()) - 1;
}

PROBE void probe_pp_clear() {
  for (PurPilotList* list : ppLists) delete list;
  ppLists.clear();
}

// The calls on a pilot list: 0 addPilot(io, b), 1 removePilot(a), 2 setPilotStatus(a, b), 3 getPilotInfo(a) (its index or -1),
// 4 getVisiblePilotCount, 5 destroy, 6 calcRank of node a with the skills b, c, b + c, b - c, 7 loadDescription of node a (its
// description forgotten, its descIndex b) with the argument c, 8 a node's status a set to b.
PROBE int32_t probe_pp_op(int32_t h, int32_t op, int32_t a, int32_t b, int32_t c, char* io) {
  PurPilotList* list = ppLists[size_t(h)];
  PurPilotData* node = nodeAt(list, a);
  switch (op) {
    case 0: return list->addPilot(io, b);
    case 1: return list->removePilot(a);
    case 2: list->setPilotStatus(a, b); return 0;
    case 3: {
      PurPilotData* found = nullptr;
      if (list->getPilotInfo(a, found) != 0) return -1;
      int32_t at = 0;
      for (PurPilotData* n = list->head; n != found; n = n->next) ++at;
      return at;
    }
    case 4: return list->getVisiblePilotCount();
    case 5: list->destroy(); return 0;
    case 6: {
      if (node == nullptr) return -9;
      node->piloting = char(b), node->gunnery = char(c), node->jumping = char(b + c), node->sensors = char(b - c);
      node->rank = 0;
      node->calcRank();
      return node->rank;
    }
    case 7: {
      if (node == nullptr) return -9;
      node->description = nullptr;
      node->descIndex = b;
      node->loadDescription(c);
      return 0;
    }
    case 8: {
      if (node == nullptr) return -9;
      node->status = b;
      return 0;
    }
    default: return -1000;
  }
}

PROBE int32_t probe_pp_dump(int32_t h, int32_t* out, int32_t room) {
  std::vector<int32_t> v;
  PurPilotList* list = ppLists[size_t(h)];
  v.push_back(list->count);
  v.push_back(list->head != nullptr);
  for (PurPilotData* n = list->head; n != nullptr && v.size() < 300000; n = n->next) {
    putText(v, n->profile, 0x21);
    putText(v, n->callsign, 0x15);
    putText(v, n->audio, 0xff);
    v.push_back(n->nameIndex);
    v.push_back(n->piloting), v.push_back(n->gunnery), v.push_back(n->jumping), v.push_back(n->sensors);
    v.push_back(n->wounds);
    v.push_back(n->rank), v.push_back(n->cost), v.push_back(n->descIndex), v.push_back(n->status);
    if (n->description != nullptr)
      putText(v, n->description, 0x400);
    else
      v.push_back(-2);
    v.push_back(n->block != nullptr);
    if (n->block != nullptr) v.push_back(static_cast<PilotPurchaseBlock*>(n->block)->pilot == n);
    v.push_back(n->next != nullptr);
  }
  if (int32_t(v.size()) > room) return -int32_t(v.size());
  std::memcpy(out, v.data(), v.size() * 4);
  return int32_t(v.size());
}
