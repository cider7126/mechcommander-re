#include "Engine/ceglist.h"

#include "Lib/Heap.h"
#include "crt/x87cmp.h"

ElementBuffer* ElementList = nullptr;
Element** ElementBuffer::sortQueue = nullptr;

namespace {
// FIX (A): docs/fixes.md (ElementBuffer::init).
int32_t groupSlots(int32_t maxGroups) { return maxGroups > 0 ? maxGroups : 1; }
}

// MCX.EXE 2.99.7.2601 @ 0x006b1470 ?draw@ElementGroup@@QAEXXZ (ElementGroup::draw)
void ElementGroup::draw() {
  Element** e = buffer->elements + start;
  for (int32_t n = count; n > 0; --n, ++e) {
    (*e)->draw();
    ++numElements;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006b14b0 ?sort@ElementGroup@@QAEXXZ (ElementGroup::sort)
void ElementGroup::sort() {
  if (count == 0 || sortable == 0) return;
  Element** list = buffer->elements + start;
  if (count > 1 && ElementBuffer::sortQueue == nullptr) {
    Element** end = list + count;
    for (Element** i = list; i != end; ++i)
      for (Element** j = i; j != end; ++j) {
        Element* a = *i;
        if (x87Below(a->depth, (*j)->depth)) {  // 0x006b14f8
          *i = *j;
          *j = a;
        }
      }
  }
  first = list[0]->depth;
  last = list[count - 1]->depth;
}

// MCX.EXE 2.99.7.2601 @ 0x006b1540 ?reset@ElementGroup@@QAEXPAVElementBuffer@@@Z (ElementGroup::reset)
void ElementGroup::reset(ElementBuffer* b) {
  count = 0;
  buffer = b;
  depth = 0.0f;
  sortable = 1;
  start = b->count;
}

// MCX.EXE 2.99.7.2601 @ 0x006b1570 ??2ElementBuffer@@SAPAXI@Z (ElementBuffer::operator new)
void* ElementBuffer::operator new(size_t size) noexcept {
  return heapObjectNew(systemHeap, size, 0x24);  // FIX (A): docs/fixes.md (PaletteBlock, ElementBuffer operator new).
}

// MCX.EXE 2.99.7.2601 @ 0x006b1590 ??3ElementBuffer@@SAXPAX@Z (ElementBuffer::operator delete)
void ElementBuffer::operator delete(void* p) noexcept { heapObjectDelete(systemHeap, p); }

ElementGroup** ElementBuffer::order() const { return reinterpret_cast<ElementGroup**>(groups + groupSlots(maxGroups)); }

// MCX.EXE 2.99.7.2601 @ 0x006b15b0 ?add@ElementBuffer@@QAEXPAVElement@@@Z (ElementBuffer::add)
void ElementBuffer::add(Element* element) {
  if (!element || count >= maxElements) return;
  elements[count] = element;
  const float d = element->depth;
  ++count;
  ElementGroup* g = current;
  ++g->count;
  if (g->last < d) {
    g->last = element->depth;
    return;
  }
  if (x87Below(element->depth, g->first)) g->first = element->depth;  // 0x006b15f2
}

// MCX.EXE 2.99.7.2601 @ 0x006b1610 ?draw@ElementBuffer@@QAEXXZ (ElementBuffer::draw)
void ElementBuffer::draw() {
  ElementGroup** g = order();
  for (int32_t n = numGroups; n > 0; --n, ++g) (*g)->draw();
}

// MCX.EXE 2.99.7.2601 @ 0x006b1640 ?init@ElementBuffer@@QAEJJJJ@Z (ElementBuffer::init)
int32_t ElementBuffer::init(int32_t elementsMax, int32_t, int32_t groupsMax) {
  if (groupsMax == 0) maxGroups = 1;
  maxGroups = groupsMax;
  maxElements = elementsMax;
  // FIX (A): docs/fixes.md (ElementBuffer::init).
  const int32_t slots = groupSlots(groupsMax);
  const uint32_t original = uint32_t(elementsMax) * 4 + uint32_t(groupsMax) * (0x2c + 4);
  const uint32_t bytes = original == 0 ? 0  // 0x006b1698: docs/scenario.md (Loading a mission)
                                       : uint32_t(size_t(elementsMax) * sizeof(Element*) +
                                                  size_t(slots) * (sizeof(ElementGroup) + sizeof(ElementGroup*)));
  heap = new HeapManager;
  int32_t r = heap->createHeap(bytes);
  if (r == 0) {
    r = heap->commitHeap(bytes);
    if (r == 0) {
      elements = reinterpret_cast<Element**>(heap->getHeapPtr());
      groups = reinterpret_cast<ElementGroup*>(heap->getHeapPtr() + size_t(elementsMax) * sizeof(Element*));
      reset();
      r = 0;
    }
  }
  return r;
}

// MCX.EXE 2.99.7.2601 @ 0x006b16e0 ?sort@ElementBuffer@@QAEXXZ (ElementBuffer::sort)
void ElementBuffer::sort() {
  int32_t passes = numGroups;
  if (passes == 0) return;
  current->sort();
  ElementGroup** end = lastGroup;
  ElementGroup** begin = order();
  while (begin != end) {
    bool swapped = false;
    for (ElementGroup** p = begin; p != end; ++p) {
      if (x87Below(p[0]->depth, p[1]->depth)) {  // 0x006b1727
        swapped = true;
        ElementGroup* a = p[0];
        p[0] = p[1];
        p[1] = a;
      }
    }
    if (!swapped || --passes == 0) return;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006b1770 ?free@ElementBuffer@@QAEXXZ (ElementBuffer::free)
void ElementBuffer::free() {
  if (heap) {
    delete heap;
    heap = nullptr;
  }
  if (sortQueue) {
    ::operator delete(sortQueue);
    sortQueue = nullptr;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006b17b0 ?reset@ElementBuffer@@QAEXXZ (ElementBuffer::reset)
void ElementBuffer::reset() {
  count = 0;
  current = groups;
  numGroups = 1;
  groups[0].reset(this);
  lastGroup = order();
  *lastGroup = current;
}

// MCX.EXE 2.99.7.2601 @ 0x006b17f0 ?openGroup@ElementBuffer@@QAEXXZ (ElementBuffer::openGroup)
void ElementBuffer::openGroup() {
  if (maxGroups == 1) return;
  current->sort();
  if (maxGroups < numGroups + 1) {
    MaxObjectsDrawn = 1;
    return;
  }
  ++numGroups;
  ++current;
  current->reset(this);
  ++lastGroup;
  *lastGroup = current;
}

// MCX.EXE 2.99.7.2601 @ 0x006b1850 ?openGroup@ElementBuffer@@QAEXJH@Z (ElementBuffer::openGroup)
void ElementBuffer::openGroup(int32_t d, int32_t sortable) {
  if (maxGroups == 1) return;
  current->sort();
  if (maxGroups < numGroups + 1) {
    MaxObjectsDrawn = 1;
    return;
  }
  ++numGroups;
  ++current;
  current->reset(this);
  ++lastGroup;
  *lastGroup = current;
  const float f = float(d);
  current->depth = f;
  current->sortable = sortable;
  current->first = f;
  current->last = f;
}
