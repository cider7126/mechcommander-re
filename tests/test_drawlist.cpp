// The draw list where the port leaves the original (FIX (A), docs/drawlist.md), run under the address sanitizer
// too: the pool, list and window are each their own allocation of exactly their size.
#include <cstdint>
#include <cmath>
#include <cstring>
#include <limits>
#include <random>
#include <vector>

#include "Engine/ceglist.h"
#include "Engine/elements.h"
#include "Lib/Heap.h"
#include "Lib/cvmath.h"
#include "check.h"

namespace {

struct Screen {
  std::vector<uint8_t> pixels;
  WINDOW window{};
  PANE pane{};
  Screen(int32_t w, int32_t h) : pixels(size_t(w) * size_t(h), 7) {
    window = WINDOW{pixels.data(), w - 1, h - 1, nullptr, nullptr};
    pane = PANE{&window, 0, 0, w - 1, h - 1};
    globalPane = &pane;
  }
  ~Screen() { globalPane = nullptr; }
};

EllipseElement* ellipse(float x, float y, int32_t depth) {
  return new EllipseElement(vector_2d{x, y}, vector_2d{6.0f, 4.0f}, 3, depth);
}

}  // namespace

// A list given no groups: the original writes its group past its block; the port has room for the one group, and
// every openGroup only sets MaxObjectsDrawn.
TEST(drawlist_no_groups) {
  Screen screen(64, 48);
  EXPECT(ElementPool::init(0x100) == 0);
  ElementBuffer list;
  EXPECT(list.init(4, 0, 0) == 0);
  for (int frame = 0; frame < 3; ++frame) {
    ElementPool::reset();
    list.reset();
    MaxObjectsDrawn = 0;
    for (int k = 0; k < 6; ++k) {  // past the list's 4 elements too
      list.add(ellipse(10.0f + 8 * k, 20.0f, k % 3));
      list.openGroup();
      list.openGroup(5, 1);
    }
    list.sort();
    list.draw();
    EXPECT(list.count == 4);
    EXPECT(list.numGroups == 1);
    EXPECT(list.groups[0].count == 4);
    EXPECT(list.order()[0] == &list.groups[0]);
    EXPECT(MaxObjectsDrawn == 1);
    EXPECT(list.elements[0]->depth == 2.0f);  // greatest depth first
  }
  EXPECT(screen.pixels[20 * 64 + 4] == 3);  // the first ellipse's left edge
  list.free();
  ElementPool::free();
}

// Pools of every size, not only multiples of 4 (the game reads its size from its settings): each element lies inside
// the pool, 8-byte aligned, below the one made before it; the pool runs out as the original's does.
TEST(drawlist_pool_sizes) {
  std::mt19937 r(36);
  for (int32_t size = 1; size < 400; ++size) {  // 0: the heap refuses an empty block
    Screen screen(40, 30);
    EXPECT(ElementPool::init(size) == 0);
    ElementPool::reset();
    uint8_t* heap = ElementPool::poolHeap->getHeapPtr();
    uint8_t* above = heap + 2 * size;
    int32_t made = 0, edge = size;
    for (int k = 0; k < 40; ++k) {
      const int kind = int(r() % 3);
      const int32_t bytes = kind == 0 ? 0x20 : kind == 1 ? 0x28 : 0x3c;
      edge -= bytes;
      if (edge < 0) {
        EXPECT(ElementPool::addElement(bytes) == nullptr);
        break;
      }
      Element* e;
      size_t room;
      if (kind == 0) {
        e = ellipse(float(r() % 40), float(r() % 30), 0), room = sizeof(EllipseElement);
      } else if (kind == 1) {
        e = new LineElement(vector_2d{1, 1}, vector_2d{30, 20}, 5, nullptr, 0, -1), room = sizeof(LineElement);
      } else {
        static uint8_t notATable[4];
        e = new VFXElement(notATable, 3, 4, 0, 0, nullptr, 1, 0), room = sizeof(VFXElement);
      }
      auto* at = reinterpret_cast<uint8_t*>(e);
      EXPECT(reinterpret_cast<uintptr_t>(at) % 8 == 0);
      EXPECT(at >= heap && at + room <= above);
      e->draw();
      above = at;
      ++made;
    }
    EXPECT(ElementPool::elementCount == made + (edge < 0 ? 1 : 0));
    ElementPool::free();
  }
}

// The names copied for the crash report stop at the element's end and the names' block: a name and type with no 0
// (the original's strcpy reads on past the element, into whatever the pool holds next).
TEST(drawlist_names_unterminated) {
  Screen screen(16, 16);
  EXPECT(ElementPool::init(0x3c) == 0);
  ElementPool::reset();
  static uint8_t notATable[4];
  auto* e = new VFXElement(notATable, 1, 1, 0, 0, nullptr, 1, 0);
  std::memcpy(e->name, "ABCDEFGH", 8);
  std::memcpy(e->type, "IJKLMNOP", 8);
  // The rest of the pool not zero, so a copy that ran on would show.
  uint8_t* past = reinterpret_cast<uint8_t*>(e) + sizeof(VFXElement);
  std::memset(past, 'Q', size_t(ElementPool::poolHeap->getHeapPtr() + 2 * 0x3c - past));
  std::memset(CurrentVFXNames, 0xee, CURRENT_VFX_BYTES);
  e->draw();
  EXPECT(std::memcmp(CurrentVFX(), "ABCDEFGHIJKLMNOP", 17) == 0);
  EXPECT(uint8_t(CurrentVFXNames[17]) == 0xee);
  ElementPool::free();
}

// 0x006b14f8, 0x006b15f2, 0x006b1727: the sorts and the group's first depth take a NaN depth as below (C0 set on
// unordered).
TEST(drawlist_nan_depths) {
  const float nan = std::numeric_limits<float>::quiet_NaN();
  EXPECT(ElementPool::init(0x400) == 0);
  ElementBuffer list;
  EXPECT(list.init(8, 0, 4) == 0);
  ElementPool::reset();
  list.reset();
  list.current->first = 5.0f;
  list.current->last = 5.0f;
  EllipseElement* unknown = ellipse(10.0f, 20.0f, 0);
  unknown->depth = nan;
  list.add(unknown);
  EXPECT(std::isnan(list.current->first) && list.current->last == 5.0f);
  list.add(ellipse(12.0f, 20.0f, 1));
  list.current->sort();
  EXPECT(list.elements[0]->depth == 1.0f && std::isnan(list.elements[1]->depth));
  EXPECT(list.current->first == 1.0f && std::isnan(list.current->last));

  ElementPool::reset();
  list.reset();
  list.openGroup(1, 1);
  list.openGroup(2, 1);
  list.groups[0].depth = 1.0f;
  list.groups[1].depth = nan;
  list.sort();
  EXPECT(list.order()[0] == &list.groups[2] && list.order()[1] == &list.groups[1] && list.order()[2] == &list.groups[0]);
  list.free();
  ElementPool::free();
}
