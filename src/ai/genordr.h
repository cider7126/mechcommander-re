#pragma once
#include <cstddef>
#include <cstdint>

#include "abl/ablgen.h"

class GameObject;
class MechWarrior;

// GeneralOrder: 0x10 bytes
class GeneralOrder {
 public:
  GameObject* object = nullptr;    // +0x00
  int32_t objectClass = 0;         // +0x04 the object's class
  MechWarrior* warrior = nullptr;  // +0x08 its pilot, for a mech, a vehicle, an elemental or a helicopter
  AblAddr module = 0;              // +0x0c an ABLModule

  static AblAddr orderParams;      // 0x00802508 ABLParam*, 3 parameters

  // MCX.EXE 2.99.7.2601 @ 0x006b8d20 ??2GeneralOrder@@SAPAXI@Z (GeneralOrder::operator new)
  static void* operator new(size_t size) noexcept;
  // MCX.EXE 2.99.7.2601 @ 0x006b8d40 ??3GeneralOrder@@SAXPAX@Z (GeneralOrder::operator delete)
  static void operator delete(void* p) noexcept;

  // MCX.EXE 2.99.7.2601 @ 0x006b8d60 ?init@GeneralOrder@@QAEXXZ (GeneralOrder::init)
  void init();
  // MCX.EXE 2.99.7.2601 @ 0x006b8d90 ?init@GeneralOrder@@QAEJPAVGameObject@@J@Z (GeneralOrder::init)
  int32_t init(GameObject* forObject, int32_t brainHandle);
  // MCX.EXE 2.99.7.2601 @ 0x006b8e30 ?execute@GeneralOrder@@QAEJXZ (GeneralOrder::execute)
  int32_t execute();
  // MCX.EXE 2.99.7.2601 @ 0x006b8e80 ?destroy@GeneralOrder@@QAEXXZ (GeneralOrder::destroy)
  void destroy();
};
