#include "ai/genordr.h"

#include "Lib/Heap.h"
#include "Object/gameobj.h"
#include "Object/warrior.h"

AblAddr GeneralOrder::orderParams = 0;  // 0x00802508

// MCX.EXE 2.99.7.2601 @ 0x006b8d20 ??2GeneralOrder@@SAPAXI@Z (GeneralOrder::operator new)
void* GeneralOrder::operator new(size_t size) noexcept {
  // FIX (A): docs/fixes.md (PaletteBlock, ElementBuffer operator new).
  return systemHeapRunning() ? heapObjectNew(systemHeap, size, 0x10) : nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x006b8d40 ??3GeneralOrder@@SAXPAX@Z (GeneralOrder::operator delete)
void GeneralOrder::operator delete(void* p) noexcept {
  if (systemHeapRunning()) heapObjectDelete(systemHeap, p);
}

// MCX.EXE 2.99.7.2601 @ 0x006b8d60 ?init@GeneralOrder@@QAEXXZ (GeneralOrder::init)
void GeneralOrder::init() {
  object = nullptr;
  objectClass = 0;
  warrior = nullptr;
  module = 0;
  if (orderParams == 0) orderParams = ABLi_createParamList(3);
}

// MCX.EXE 2.99.7.2601 @ 0x006b8d90 ?init@GeneralOrder@@QAEJPAVGameObject@@J@Z (GeneralOrder::init)
// FIX (A): docs/fixes.md (GeneralOrder): no object, or no memory for the module: the original reads and calls through 0.
int32_t GeneralOrder::init(GameObject* forObject, int32_t brainHandle) {
  object = forObject;
  warrior = nullptr;
  if (forObject == nullptr) return 0;
  objectClass = forObject->objectClass;
  if (objectClass == 2 || objectClass == 3 || objectClass == 4 || objectClass == 8) warrior = forObject->getPilot();
  if (brainHandle <= -1) return 0;
  module = ABLModule::create();
  if (module == 0) return 0;
  return ABLModule::at(module)->init(brainHandle);
}

// MCX.EXE 2.99.7.2601 @ 0x006b8e30 ?execute@GeneralOrder@@QAEJXZ (GeneralOrder::execute)
// FIX (A): docs/fixes.md (GeneralOrder): no pilot or no module: the original reads and calls through 0.
int32_t GeneralOrder::execute() {
  CurObjectClass = objectClass;
  CurObject = object;
  CurWarrior = warrior;
  CurGroup = warrior != nullptr ? warrior->getGroup() : nullptr;
  if (module != 0) ABLModule::at(module)->execute(orderParams);
  CurObject = nullptr;
  CurObjectClass = 0;
  CurWarrior = nullptr;
  CurGroup = nullptr;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006b8e80 ?destroy@GeneralOrder@@QAEXXZ (GeneralOrder::destroy)
void GeneralOrder::destroy() {
  if (module == 0) return;
  ABLModule::at(module)->destroy();
  ABLModule::operator_delete(module);
  module = 0;
}
