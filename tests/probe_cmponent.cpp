// The parts table (MC1-62) for tests/differential/test_cmponent.py: MasterComponent and the table's free functions
// (docs/objects.md, "The parts table").
#include <cstdint>
#include <cstring>

#include "Lib/Heap.h"
#include "Object/cmponent.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

PROBE int32_t probe_mc_init_list(const char* name, int32_t count, float rangeFactor, float sensorFactor) {
  return initMasterComponentListEXCEL(name, count, rangeFactor, sensorFactor);
}
// NumMasterComponents, the list's address in systemHeap (0: none), the four ids.
PROBE void probe_mc_globals(int32_t* out) {
  out[0] = NumMasterComponents;
  out[1] = MasterComponentList != nullptr ? int32_t(systemHeap->addressOf(MasterComponentList)) : 0;
  out[2] = MasterArmActuatorID;
  out[3] = MasterLegActuatorID;
  out[4] = MasterClanAntiMissileSystemID;
  out[5] = MasterInnerSphereAntiMissileSystemID;
}
PROBE void probe_mc_set_ids(int32_t clan, int32_t innerSphere) {
  MasterClanAntiMissileSystemID = clan;
  MasterInnerSphereAntiMissileSystemID = innerSphere;
}
PROBE MasterComponent* probe_mc_list() { return MasterComponentList; }
PROBE void probe_mc_set_list(MasterComponent* list, int32_t count) {
  MasterComponentList = list;
  NumMasterComponents = count;
}
PROBE int32_t probe_mc_init_excel(MasterComponent* c, char* line, uint8_t id, float rangeFactor, float sensorFactor) {
  return c->initEXCEL(line, id, rangeFactor, sensorFactor);
}
PROBE void probe_mc_multiply(MasterComponent* c, float factor) { c->multiplyWeaponRanges(factor); }
PROBE void probe_mc_multiply_all(float factor) { multiplyMasterWeaponRanges(factor); }
PROBE int32_t probe_mc_offensive(MasterComponent* c) { return c->isOffensiveWeapon(); }
PROBE int32_t probe_mc_defensive(MasterComponent* c) { return c->isDefensiveWeapon(); }
// operator new and delete: the block's address in systemHeap.
PROBE uint32_t probe_mc_new() { return systemHeap->addressOf(new MasterComponent); }
PROBE void probe_mc_destroy(uint32_t address) { reinterpret_cast<MasterComponent*>(systemHeap->at(address))->destroy(); }
PROBE void probe_mc_delete(uint32_t address) { delete reinterpret_cast<MasterComponent*>(systemHeap->at(address)); }
