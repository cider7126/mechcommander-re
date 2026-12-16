#pragma once
#include <cstdint>
#include <unordered_map>

#include "sprite/heaptable.h"

class AppearanceType;
class PacketFile;
class Shape;
class UserHeap;

using PacketFileTable = HeapTable<PacketFile>;

// UPGRADE (sharp ground): docs/sharp-terrain.md
extern void (*shapeReadHook)(const uint8_t* frames, int32_t fileNum, int32_t packet, int32_t part, int32_t from90);

class SpriteManager {
 public:
  UserHeap* shapeHeap = nullptr;   // +0x00
  UserHeap* dataHeap = nullptr;    // +0x04
  int32_t numShapeFiles = 0;       // +0x08
  uint32_t shapeHeapSize = 0;      // +0x0c
  PacketFileTable shapeFiles90;
  PacketFileTable shapeFiles;      // +0x14
  PacketFileTable mechFiles[4];
  PacketFileTable mechFiles90[4];  // +0x28
  Shape* lruHead = nullptr;        // +0x38
  Shape* lruTail = nullptr;        // +0x3c
  std::unordered_map<uint32_t, Shape*> shapeBlocks;

  int32_t init(uint32_t shapeHeapSize, uint32_t dataHeapSize, const char* shapeFileName);
  int32_t initMechPacketFiles();
  void destroy();

  uint8_t* mallocShapeRAM(uint32_t size);
  void freeShapeRAM(void* p);
  void* mallocDataRAM(uint32_t size);
  void freeDataRAM(void* p);
  static void walkShapeHeap();
  static void walkDataHeap();
  void dumpLRU(uint32_t size);
  void dumpALL();

  Shape* getShapeData(uint32_t packet, uint32_t frame, int32_t turn, AppearanceType* owner, int32_t unused);
  Shape* getMechShapeData(uint32_t fileNum, uint32_t packet, int32_t part, int32_t turn, AppearanceType* owner,
                          int32_t use90);
  void touchMechShapeData(uint32_t fileNum, uint32_t packet, int32_t part);
  int32_t getShapeSize(uint32_t packet, uint32_t frame);
  int32_t getShapePackets(uint32_t packet);

  Shape* newShape();
  void deleteShape(Shape* shape);
  // FIX (A): docs/fixes.md (SpriteManager::forgetOwner).
  void forgetOwner(AppearanceType* owner);
  Shape* shapeAt(uint32_t block) const;
  void clearOwnerAt(uint32_t block);
  // FIX (bug): docs/fixes.md (SpriteManager::forgetOwner).
  void dropFromTables(const Shape* shape);

 private:
  PacketFile* shapeFile(uint32_t packet);
};

extern SpriteManager* spriteManager;  // 0x007d871c
extern int32_t use90PixelSprite;       // 0x007d8708
extern int32_t gRestartRender;         // 0x007d8714
extern int32_t dumpedRecent;           // 0x007d8718
extern int32_t dynamicFrameTiming;     // 0x00794734
