// The probe's library leftovers (MC1-294): the heap's memory report (VMQuery and its text), the registry version check
// and write, the traffic log and SignedRandomNumber, with the Windows calls they make set by the test. For
// tests/differential/test_library_last.py.
#include <cstdint>
#include <cstring>

#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/cvmath.h"
#include "crt/rand.h"
#include "logistics/loggen.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

bool loadStringResources(const char* exePath);
int cLoadString(void* instance, uint32_t id, char* buffer, int bufferSize);

namespace {
template <class F>
F fn(void* p) {
  return reinterpret_cast<F>(p);
}
}  // namespace

// The report's Windows calls (VirtualQuery, GetSystemInfo, GetModuleFileNameA, GetProcessHeap), the test's.
PROBE void probe_lt_vm_hooks(void* query, void* granularity, void* module, void* heap) {
  heapVMHooks.virtualQuery = fn<decltype(heapVMHooks.virtualQuery)>(query);
  heapVMHooks.allocationGranularity = fn<decltype(heapVMHooks.allocationGranularity)>(granularity);
  heapVMHooks.moduleFileName = fn<decltype(heapVMHooks.moduleFileName)>(module);
  heapVMHooks.processHeap = fn<decltype(heapVMHooks.processHeap)>(heap);
  vmQueryGranularity = 0;
}
PROBE void probe_lt_vm_unhook() { heapVMHooks = HeapVMHooks{}; }
PROBE uint32_t probe_lt_granularity() { return vmQueryGranularity; }

PROBE uint32_t probe_lt_ntbug(uint32_t address, uint32_t* mbi, uint32_t length) {
  MemoryBasicInfo info;
  std::memcpy(&info, mbi, sizeof info);
  const uint32_t got = NTBug_VirtualQuery(address, &info, length);
  std::memcpy(mbi, &info, sizeof info);
  return got;
}
PROBE int32_t probe_lt_vmquery(uint32_t address, uint32_t* out) {
  static HeapManager manager;
  VMQUERY q;
  std::memset(&q, 0xcd, sizeof q);
  const int32_t r = manager.VMQuery(address, &q);
  std::memcpy(out, &q, sizeof q);
  return r;
}
PROBE void probe_lt_storage_text(uint32_t storage, char* out) {
  static HeapManager manager;
  std::strcpy(out, manager.GetMemStorageText(storage));
}
PROBE void probe_lt_protect_text(uint32_t protect, int32_t flags, char* out) {
  static HeapManager manager;
  manager.GetProtectText(protect, out, flags);
}
PROBE void probe_lt_rgn_line(const uint32_t* q, char* out, int32_t size) {
  static HeapManager manager;
  VMQUERY query;
  std::memcpy(&query, q, sizeof query);
  manager.ConstructRgnInfoLine(&query, out, size);
}
PROBE void probe_lt_blk_line(const uint32_t* q, char* out, int32_t size) {
  static HeapManager manager;
  VMQUERY query;
  std::memcpy(&query, q, sizeof query);
  manager.ConstructBlkInfoLine(&query, out, size);
}

// The registry: RegOpenKeyExA, RegQueryValueExA, RegSetValueExA and RegCloseKey, the test's; and the exe's string table (the version and
// the language texts).
PROBE void probe_lt_registry_hooks(void* open, void* query, void* set, void* close) {
  logRegistryHooks.openKey = fn<decltype(logRegistryHooks.openKey)>(open);
  logRegistryHooks.queryValue = fn<decltype(logRegistryHooks.queryValue)>(query);
  logRegistryHooks.setValue = fn<decltype(logRegistryHooks.setValue)>(set);
  logRegistryHooks.closeKey = fn<decltype(logRegistryHooks.closeKey)>(close);
}
PROBE void probe_lt_registry_unhook() { logRegistryHooks = LogRegistryHooks{}; }
PROBE int32_t probe_lt_load_strings(const char* exe) { return loadStringResources(exe) ? 1 : 0; }
PROBE int32_t probe_lt_cload(uint32_t id, char* buffer, int32_t size) { return cLoadString(nullptr, id, buffer, size); }
PROBE int32_t probe_lt_check() { return CheckRegistryVersionNumber() ? 1 : 0; }
PROBE void probe_lt_write() { WriteRegistryVersionNumber(); }

PROBE void probe_lt_seed(uint32_t seed) { crt_srand(seed); }
PROBE uint32_t probe_lt_seed_now() { return crt::randSeed(); }
PROBE int32_t probe_lt_signed_random(int32_t range) { return SignedRandomNumber(range); }

// The traffic log: createTrafficLog, and the file it made (0 none).
PROBE void probe_lt_traffic() { createTrafficLog(); }
PROBE void* probe_lt_traffic_file() { return fileTrafficLog; }
PROBE void probe_lt_traffic_name(char* out) { std::strcpy(out, fileTrafficLog != nullptr && fileTrafficLog->fileName != nullptr ? fileTrafficLog->fileName : ""); }
PROBE void probe_lt_traffic_reset() { fileTrafficLog = nullptr; }

// vector_3d's *= (by a float, or by its own x) and +=, on three floats.
PROBE void probe_lt_vec_mul(float* v, float s, int32_t alias) {
  vector_3d a{v[0], v[1], v[2]};
  if (alias != 0)
    a *= a.x;
  else
    a *= s;
  v[0] = a.x, v[1] = a.y, v[2] = a.z;
}
PROBE void probe_lt_vec_add(float* v, const float* w) {
  vector_3d a{v[0], v[1], v[2]};
  const vector_3d b{w[0], w[1], w[2]};
  a += b;
  v[0] = a.x, v[1] = a.y, v[2] = a.z;
}
