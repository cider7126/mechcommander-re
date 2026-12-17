// FIX (A): docs/fixes.md (sprites::TPtr).
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <map>

#include "Vfx/canvas.h"

namespace sprites {

namespace {

struct Range {
  uintptr_t end;
  uint32_t holders;
};
// FIX (A): docs/fixes.md (sprites::TPtr): never destroyed, for the holders destroyed at exit
std::map<uintptr_t, Range>& ranges() {
  static auto* const m = new std::map<uintptr_t, Range>;
  return *m;
}
uintptr_t lastStart = 0, lastEnd = 0;
uint32_t stale = 0;
#if !defined(NDEBUG) || defined(__SANITIZE_ADDRESS__)
bool assertStale = true;
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
bool assertStale = true;
#else
bool assertStale = false;
#endif
#else
bool assertStale = false;
#endif

}

void registerTable(const void* base, size_t size) {
  const uintptr_t start = reinterpret_cast<uintptr_t>(base), end = start + size;
  if (!base || size == 0) return;
  const auto same = ranges().find(start);
  if (same != ranges().end() && same->second.end == end) {
    ++same->second.holders;
    return;
  }
  auto it = ranges().upper_bound(start);
  if (it != ranges().begin()) --it;
  while (it != ranges().end() && it->first < end) {
    if (it->second.end > start) {
      ++stale;
      std::fprintf(stderr, "shape table registered over a stale one (%zu bytes): a block freed without forgetTable\n",
                   size_t(it->second.end - it->first));
      if (assertStale) {
        assert(!"a shape table's block was freed without forgetTable");
        std::abort();
      }
      it = ranges().erase(it);
    } else {
      ++it;
    }
  }
  ranges()[start] = Range{end, 1};
  lastStart = lastEnd = 0;
}

void forgetTable(const void* base) {
  const auto it = ranges().find(reinterpret_cast<uintptr_t>(base));
  if (it != ranges().end() && --it->second.holders == 0) ranges().erase(it);
  lastStart = lastEnd = 0;
}

void forgetTablesIn(const void* base, size_t size) {
  const uintptr_t start = reinterpret_cast<uintptr_t>(base), end = start + size;
  for (auto it = ranges().lower_bound(start); it != ranges().end() && it->first < end;) it = ranges().erase(it);
  lastStart = lastEnd = 0;
}

uint32_t staleTables() { return stale; }

size_t registeredTables() { return ranges().size(); }
bool assertOnStaleTables(bool on) {
  const bool was = assertStale;
  assertStale = on;
  return was;
}

TPtr tableAt(const void* p) {
  const uintptr_t a = reinterpret_cast<uintptr_t>(p);
  if (!(a >= lastStart && a < lastEnd)) {
    auto it = ranges().upper_bound(a);
    if (it == ranges().begin()) return TPtr{static_cast<const uint8_t*>(p), 0, 0};
    --it;
    if (a >= it->second.end) return TPtr{static_cast<const uint8_t*>(p), 0, 0};
    lastStart = it->first;
    lastEnd = it->second.end;
  }
  return TPtr{reinterpret_cast<const uint8_t*>(lastStart), int64_t(lastEnd - lastStart), int64_t(a - lastStart)};
}

}
