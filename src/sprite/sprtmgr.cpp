#include "sprite/sprtmgr.h"
#include "Vfx/canvas.h"

#include <cstdlib>
#include <cstring>
#include <new>

#include "Appear/apprtype.h"
#include "Lib/Cident.h"
#include "Lib/Heap.h"
#include "Lib/Packet.h"
#include "Lib/Routines.h"
#include "Lib/aError.h"
#include "Sound/soundsys.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "sprite/vfxshape.h"

SpriteManager* spriteManager = nullptr;
int32_t use90PixelSprite = 0;
void (*shapeReadHook)(const uint8_t*, int32_t, int32_t, int32_t, int32_t) = nullptr;  // UPGRADE (sharp ground): docs/sharp-terrain.md
int32_t gRestartRender = 0;
int32_t dumpedRecent = 0;
int32_t dynamicFrameTiming = 1;

uint32_t heapBlockOf(const PacketFile* file) { return fileObjectBlock(file); }
uint32_t heapBlockOf(const Shape* shape) { return heapObjectAddress(spriteManager->dataHeap, shape); }

namespace {
void deleteFile(PacketFile* f) { delete f; }
}

Shape* SpriteManager::newShape() {
  void* p = heapObjectNew(dataHeap, sizeof(Shape), 0x14);
  if (p == nullptr) return nullptr;
  auto* shape = new (p) Shape;
  // FIX (A): docs/fixes.md (SpriteManager::newShape).
  std::memcpy(&shape->orphanOwner, dataHeap->at(heapObjectAddress(dataHeap, shape)) + 0x10, 4);
  shapeBlocks[heapObjectAddress(dataHeap, shape)] = shape;
  return shape;
}

// FIX (A): docs/fixes.md (SpriteManager::deleteShape).
void SpriteManager::deleteShape(Shape* shape) {
  const uint32_t image[5] = {shape->frameList ? shapeHeap->addressOf(shape->frameList) : 0,
                             shape->stupidHeader ? shapeHeap->addressOf(shape->stupidHeader) : 0,
                             shape->lastTurnUsed, heapObjectAddress(dataHeap, shape->next),
                             shape->owner ? AppearanceType::blockOf(shape->owner) : shape->orphanOwner};
  std::memcpy(dataHeap->at(heapObjectAddress(dataHeap, shape)), image, sizeof image);
  shapeBlocks.erase(heapObjectAddress(dataHeap, shape));
  shape->~Shape();
  heapObjectDelete(dataHeap, shape);
}

Shape* SpriteManager::shapeAt(uint32_t block) const {
  if (block == 0) return nullptr;
  const auto it = shapeBlocks.find(block);
  return it == shapeBlocks.end() ? nullptr : it->second;
}

template <>
Shape* HeapTable<Shape>::operator[](int32_t i) const {
  return spriteManager->shapeAt(words[i]);
}

void SpriteManager::clearOwnerAt(uint32_t block) {
  if (block == 0) return;
  if (Shape* s = shapeAt(block)) {
    s->setOwner(nullptr);
    return;
  }
  if (block + 0x14 <= dataHeap->heapEnd) std::memset(dataHeap->at(block) + 0x10, 0, 4);
}

void SpriteManager::dropFromTables(const Shape* shape) {
  if (appearanceTypeList == nullptr) return;
  const uint32_t block = heapObjectAddress(dataHeap, shape);
  for (AppearanceType* t = appearanceTypeList->head; t != nullptr; t = t->next) {
    HeapTable<Shape>* table = t->frameTable();
    if (table == nullptr || table->words == nullptr) continue;
    for (int32_t i = 0; i < table->count; ++i) {
      if (table->words[i] == block) table->set(i, nullptr);
    }
  }
}

void SpriteManager::forgetOwner(AppearanceType* owner) {
  const uint32_t block = AppearanceType::blockOf(owner);
  for (Shape* s = lruHead; s != nullptr; s = s->next) {
    if (s->owner == owner) {
      s->owner = nullptr;
      s->orphanOwner = block;
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006427e0 ?init@SpriteManager@@QAEJKKPAD@Z (SpriteManager::init)
int32_t SpriteManager::init(uint32_t shapeSize, uint32_t dataSize, const char* shapeFileName) {
  dataSize += 0x7d000;
  shapeHeapSize = shapeSize;
  shapeHeap = new UserHeap;
  if (shapeHeap == nullptr) return -0x3322ffff;
  int32_t result = shapeHeap->init(shapeSize, nullptr);
  if (result != 0) return result;
  shapeHeap->mallocFatals = 0;
  dataHeap = new UserHeap;
  if (dataHeap == nullptr) return -0x3322ffff;
  result = dataHeap->init(dataSize, nullptr);
  if (result != 0) return result;

  auto* counter = new PacketFile;
  if (counter == nullptr) return -0x3322ffff;
  FullPathFileName name90;
  name90.init(spritePath, shapeFileName, InDemo == 0 ? "90.pak" : ".pak");
  result = counter->open(name90.fullName, READ, 50);
  if (result != 0) {
    FullPathFileName cd;
    cd.init(CDspritePath, shapeFileName, "90.pak");
    result = counter->open(cd.fullName, READ, 50);
    if (result != 0) return result;
  }
  const int32_t count = counter->getNumPackets() + 1;
  numShapeFiles = count;
  counter->close();
  deleteFile(counter);

  const uint32_t bytes = uint32_t(count) * 4 + 4;
  if (!shapeFiles90.make(dataHeap, bytes)) return -0x3322ffff;
  memclear(shapeFiles90.words, int(bytes));
  if (!shapeFiles.make(dataHeap, bytes)) return -0x3322ffff;
  memclear(shapeFiles.words, int(bytes));
  auto* file90 = new PacketFile;
  shapeFiles90.set(0, file90);
  if (file90 == nullptr) return -0x3322ffff;
  result = file90->open(name90.fullName, READ, count);
  if (result != 0) {
    FullPathFileName cd;
    cd.init(CDspritePath, shapeFileName, "90.pak");
    result = file90->open(cd.fullName, READ, count);
    if (result != 0) return result;
  }
  FullPathFileName plain;
  plain.init(spritePath, shapeFileName, ".pak");
  auto* file = new PacketFile;
  shapeFiles.set(0, file);
  if (file == nullptr) return -0x3322ffff;
  result = file->open(plain.fullName, READ, count);
  if (result != 0) {
    FullPathFileName cd;
    cd.init(CDspritePath, shapeFileName, ".pak");
    result = file->open(cd.fullName, READ, count);
    if (result != 0) return result;
  }
  return initMechPacketFiles();
}

// MCX.EXE 2.99.7.2601 @ 0x00642b00 ?initMechPacketFiles@SpriteManager@@QAEJXZ (SpriteManager::initMechPacketFiles)
int32_t SpriteManager::initMechPacketFiles() {
  for (PacketFileTable& t : mechFiles) {
    if (!t.make(systemHeap, 100)) return -0x531fffc;
  }
  for (PacketFileTable& t : mechFiles) memclear(t.words, 100);
  static const char* const parts[4] = {"legs", "torsos", "rArms", "lArms"};
  static const char* const parts90[4] = {"legs90", "torsos90", "rArms90", "lArms90"};
  FullPathFileName names[4];
  FullPathFileName names90[4];
  auto open = [](PacketFileTable& t, FullPathFileName& name, const char* part) -> int32_t {
    name.init(spritePath, part, ".pak");
    auto* f = new PacketFile;
    t.set(0, f);
    if (f == nullptr) return -0x531fffc;
    int32_t r = f->open(name.fullName, READ, 50);
    if (r != 0) {
      FullPathFileName cd;
      cd.init(CDspritePath, part, ".pak");
      r = f->open(cd.fullName, READ, 50);
    }
    return r;
  };
  auto release = [&](int made, int made90) {
    for (int i = made90 - 1; i >= 0; --i) names90[i].destroy();
    for (int i = made - 1; i >= 0; --i) names[i].destroy();
  };
  for (int i = 0; i < 4; ++i) {
    const int32_t r = open(mechFiles[i], names[i], parts[i]);
    if (r != 0) {
      release(i + 1, 0);
      return r;
    }
  }
  // FIX (A): docs/fixes.md (SpriteManager::initMechPacketFiles).
  mechFiles90[0].make(systemHeap, 100);
  if (!mechFiles90[1].make(systemHeap, 100)) {
    release(4, 0);
    return -0x531fffc;
  }
  mechFiles90[2].make(systemHeap, 100);
  mechFiles90[3].make(systemHeap, 100);
  for (PacketFileTable& t : mechFiles90) {
    if (t.words != nullptr) memclear(t.words, 100);
  }
  if (use90PixelSprite != 0) {
    for (int i = 0; i < 4; ++i) {
      const int32_t r = open(mechFiles90[i], names90[i], parts90[i]);
      if (r != 0) {
        release(4, i + 1);
        return r;
      }
    }
    release(4, 4);
  } else {
    release(4, 0);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00643190 ?destroy@SpriteManager@@QAEXXZ (SpriteManager::destroy)
void SpriteManager::destroy() {
  for (PacketFileTable* t : {&shapeFiles90, &shapeFiles}) {
    // FIX (A): docs/fixes.md (SpriteManager::destroy).
    if (t->words == nullptr) continue;
    (*t)[0]->close();
    for (int32_t i = 1; i <= numShapeFiles; ++i) {
      if ((*t)[i] != nullptr) {
        deleteFile((*t)[i]);
        t->set(i, nullptr);
      }
    }
    if ((*t)[0] != nullptr) deleteFile((*t)[0]);
    t->set(0, nullptr);
  }
  const int order[4] = {1, 0, 3, 2};
  for (PacketFileTable* tables : {mechFiles, mechFiles90}) {
    const bool is90 = tables == mechFiles90;
    for (int k : order) {
      PacketFileTable& t = tables[k];
      // FIX (A): docs/fixes.md (SpriteManager::destroy).
      if (t.words == nullptr) continue;
      if (!is90 || t[0] != nullptr) t[0]->close();
      for (int i = 1; i <= 24; ++i) {
        if (t[i] != nullptr) {
          deleteFile(t[i]);
          t.set(i, nullptr);
        }
      }
      if (t[0] != nullptr) deleteFile(t[0]);
      t.set(0, nullptr);
      systemHeap->free(t.words);
      t.words = nullptr;
      t.forget();
    }
  }
  dataHeap->free(shapeFiles90.words);
  shapeFiles90.words = nullptr;
  shapeFiles90.forget();
  shapeFiles.forget();
  // FIX (A): docs/fixes.md (SpriteManager::destroy): the shape tables the shapes registered in the heaps go with them.
  if (dataHeap->heap != nullptr) sprites::forgetTablesIn(dataHeap->heap, dataHeap->totalSize);
  if (shapeHeap->heap != nullptr) sprites::forgetTablesIn(shapeHeap->heap, shapeHeap->totalSize);
  delete dataHeap;
  dataHeap = nullptr;
  shapeBlocks.clear();
  delete shapeHeap;
  shapeHeap = nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00643630 ?mallocShapeRAM@SpriteManager@@QAEPAEK@Z (SpriteManager::mallocShapeRAM)
uint8_t* SpriteManager::mallocShapeRAM(uint32_t size) {
  auto* p = static_cast<uint8_t*>(shapeHeap->malloc(size));
  dumpedRecent = 0;
  return p;
}

// MCX.EXE 2.99.7.2601 @ 0x00643650 ?freeShapeRAM@SpriteManager@@QAEXPAX@Z (SpriteManager::freeShapeRAM)
void SpriteManager::freeShapeRAM(void* p) { shapeHeap->free(p); }

// MCX.EXE 2.99.7.2601 @ 0x00643670 ?walkShapeHeap@SpriteManager@@SAXXZ (SpriteManager::walkShapeHeap)
void SpriteManager::walkShapeHeap() { spriteManager->shapeHeap->walkHeap(0, 0, nullptr); }

// MCX.EXE 2.99.7.2601 @ 0x00643690 ?walkDataHeap@SpriteManager@@SAXXZ (SpriteManager::walkDataHeap)
void SpriteManager::walkDataHeap() { spriteManager->dataHeap->walkHeap(0, 0, nullptr); }

// MCX.EXE 2.99.7.2601 @ 0x006436b0 ?mallocDataRAM@SpriteManager@@QAEPAXK@Z (SpriteManager::mallocDataRAM)
void* SpriteManager::mallocDataRAM(uint32_t size) { return dataHeap->malloc(size); }

// MCX.EXE 2.99.7.2601 @ 0x006436d0 ?freeDataRAM@SpriteManager@@QAEXPAX@Z (SpriteManager::freeDataRAM)
void SpriteManager::freeDataRAM(void* p) { dataHeap->free(p); }

// MCX.EXE 2.99.7.2601 @ 0x006436f0 ?dumpLRU@SpriteManager@@QAEXK@Z (SpriteManager::dumpLRU)
void SpriteManager::dumpLRU(uint32_t) {
  Shape* prev = nullptr;
  Shape* s = lruHead;
  while (true) {
    while (true) {
      while (true) {
        if (s == nullptr) {
          dumpedRecent = 1;
          return;
        }
        // FIX (A): docs/fixes.md (SpriteManager::dumpLRU).
        if ((s->owner == nullptr && s->orphanOwner == 0) || int32_t(s->lastTurnUsed) + 1 < events.turn) break;
        prev = s;
        s = s->next;
      }
      if (s != lruHead) break;
      lruHead = s->next;
      s->destroy();
      deleteShape(s);
      s = lruHead;
      prev = nullptr;
    }
    if (s == lruTail) break;
    prev->next = s->next;
    s->destroy();
    deleteShape(s);
    s = prev->next;
  }
  lruTail = prev;
  prev->next = nullptr;
  s->destroy();
  deleteShape(s);
  dumpedRecent = 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00643790 ?dumpALL@SpriteManager@@QAEXXZ (SpriteManager::dumpALL)
void SpriteManager::dumpALL() {
  Shape* s = lruHead;
  while (s != nullptr) {
    lruHead = s->next;
    s->destroy();
    deleteShape(s);
    s = lruHead;
  }
  dumpedRecent = 1;
}

PacketFile* SpriteManager::shapeFile(uint32_t packet) {
  // FIX (A): docs/fixes.md (SpriteManager::shapeFile).
  if (packet >= uint32_t(shapeFiles90.count)) return nullptr;
  PacketFile* f = shapeFiles90[int32_t(packet)];
  if (f != nullptr) return f;
  if (shapeFiles[int32_t(packet)] != nullptr) return shapeFiles[int32_t(packet)];
  PacketFile* whole90 = shapeFiles90[0];
  const int32_t r90 = whole90->seekPacket(int32_t(packet));
  PacketFile* whole = shapeFiles[0];
  const int32_t r = whole->seekPacket(int32_t(packet));
  if (r90 != 0 || r != 0) return nullptr;
  const int32_t size90 = whole90->getPacketSize();
  const int32_t size = whole->getPacketSize();
  PacketFileTable* table;
  int32_t openSize;
  if (size90 == 0) {
    if (size == 0) return nullptr;
    table = &shapeFiles;
    openSize = size;
  } else {
    table = &shapeFiles90;
    openSize = size90;
  }
  f = new PacketFile;
  table->set(int32_t(packet), f);
  if (f == nullptr) return nullptr;
  if (f->open((*table)[0], uint32_t(openSize), 50) != 0) return nullptr;
  return f;
}

namespace {
Shape* readShape(SpriteManager* sm, PacketFile* f, uint32_t frame, int32_t turn, AppearanceType* owner,
                 bool check) {
  if (f->seekPacket(int32_t(frame)) != 0) return nullptr;
  const uint32_t size = uint32_t(f->getPacketSize());
  if (size == 0) return nullptr;
  Shape* shape = sm->newShape();
  if (shape == nullptr) Fatal(0xffffffff, " No More Data Shape RAM ");
  uint8_t* block = sm->mallocShapeRAM(size);
  if (block == nullptr) {
    sm->dumpLRU(size);
    block = sm->mallocShapeRAM(size);
    if (block == nullptr) {
      sm->dumpALL();
      gRestartRender = 1;
      return nullptr;
    }
  }
  const uint32_t read = uint32_t(f->readPacket(int32_t(frame), block));
  if (check) Assert(read == size, read, " Bad Packet in Shape file ");
  shape->init(block, owner, int32_t(size));
  if (sm->lruHead == nullptr) {
    sm->lruTail = shape;
    sm->lruHead = shape;
  } else {
    Shape* last = sm->lruTail;
    sm->lruTail = shape;
    last->next = shape;
  }
  shape->next = nullptr;
  shape->lastTurnUsed = uint32_t(turn);
  return shape;
}
}

// MCX.EXE 2.99.7.2601 @ 0x006437d0 ?getShapeData@SpriteManager@@QAEPAVShape@@KKJPAVAppearanceType@@J@Z (SpriteManager::getShapeData)
Shape* SpriteManager::getShapeData(uint32_t packet, uint32_t frame, int32_t turn, AppearanceType* owner, int32_t) {
  PacketFile* f = shapeFile(packet);
  if (f == nullptr) return nullptr;
  Shape* shape = readShape(this, f, frame, turn, owner, true);
  if (shapeReadHook && shape) shapeReadHook(shape->frameList, -1, -1, -1, 0);  // UPGRADE (sharp ground): docs/sharp-terrain.md
  return shape;
}

// MCX.EXE 2.99.7.2601 @ 0x00643a00 ?getMechShapeData@SpriteManager@@QAEPAVShape@@KKJJPAVAppearanceType@@J@Z (SpriteManager::getMechShapeData)
Shape* SpriteManager::getMechShapeData(uint32_t fileNum, uint32_t packet, int32_t part, int32_t turn,
                                       AppearanceType* owner, int32_t use90) {
  // FIX (A): docs/fixes.md (SpriteManager::getMechShapeData).
  if (part < 0 || part > 3 || fileNum > 23) return nullptr;
  PacketFileTable& t = (use90PixelSprite != 0 && use90 != 0) ? mechFiles90[part] : mechFiles[part];
  const int32_t slot = int32_t(fileNum) + 1;
  if (t[slot] == nullptr) {
    auto* f = new PacketFile;
    t.set(slot, f);
    if (f == nullptr) return nullptr;
    if (t[0]->seekPacket(int32_t(fileNum)) != 0) return nullptr;
    if (f->open(t[0], uint32_t(t[0]->getPacketSize()), 50) != 0) return nullptr;
  }
  Shape* shape = readShape(this, t[slot], packet, turn, owner, false);
  if (shapeReadHook && shape) shapeReadHook(shape->frameList, int32_t(fileNum), int32_t(packet), part, &t == &mechFiles90[part]);  // UPGRADE (sharp ground): docs/sharp-terrain.md
  return shape;
}

// MCX.EXE 2.99.7.2601 @ 0x00643cf0 ?touchMechShapeData@SpriteManager@@QAEXKKJ@Z (SpriteManager::touchMechShapeData)
void SpriteManager::touchMechShapeData(uint32_t fileNum, uint32_t packet, int32_t part) {
  if (part < 0 || part > 3 || fileNum > 23) return;  // FIX (A): docs/fixes.md (SpriteManager::touchMechShapeData).
  PacketFileTable& t = mechFiles[part];
  const int32_t slot = int32_t(fileNum) + 1;
  if (t[slot] == nullptr) {
    auto* f = new PacketFile;
    t.set(slot, f);
    if (f == nullptr) return;
    if (t[0]->seekPacket(int32_t(fileNum)) != 0) return;
    if (f->open(t[0], uint32_t(t[0]->getPacketSize()), 50) != 0) return;
  }
  PacketFile* f = t[slot];
  if (f->seekPacket(int32_t(packet)) != 0) return;
  const uint32_t size = uint32_t(f->getPacketSize());
  if (size == 0) return;
  uint8_t* block = mallocShapeRAM(size);
  Assert(block != nullptr, size, " Preloader Crapped out.  Again. ");
  f->readPacket(int32_t(packet), block);
  freeShapeRAM(block);
}

// MCX.EXE 2.99.7.2601 @ 0x00643e40 ?getShapeSize@SpriteManager@@QAEJKK@Z (SpriteManager::getShapeSize)
int32_t SpriteManager::getShapeSize(uint32_t packet, uint32_t frame) {
  PacketFile* f = shapeFile(packet);
  if (f == nullptr || f->seekPacket(int32_t(frame)) != 0) return 0;
  return f->getPacketSize();
}

// MCX.EXE 2.99.7.2601 @ 0x00643f80 ?getShapePackets@SpriteManager@@QAEJK@Z (SpriteManager::getShapePackets)
int32_t SpriteManager::getShapePackets(uint32_t packet) {
  PacketFile* f = shapeFile(packet);
  return f != nullptr ? f->getNumPackets() : 0;
}
