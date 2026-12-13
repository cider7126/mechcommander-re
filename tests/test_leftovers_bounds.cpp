// The last game objects and orders (docs/objects.md, docs/abl.md): where the original reads or writes through address 0
// or past its memory, the port's guards (FIX (A), docs/fixes.md). Under the address sanitizer, a read or write past our
// memory fails the run.
#include <cstdint>
#include <cstring>

#include "Lib/Heap.h"
#include "Object/gameobj.h"
#include "Object/jet.h"
#include "Object/mover.h"
#include "Object/objtype.h"
#include "Object/warrior.h"
#include "ai/genordr.h"
#include "check.h"
#include "main.h"

// checkSkill: a skill outside 0 to 3 counts nothing and answers 0; the others count their tries and, on a pass, their
// successes (never skill 2's), as the original's.
TEST(leftovers_checkskill_range) {
  MechWarrior w;
  std::memset(w.field6c, 0, sizeof w.field6c);
  const float savedTry[4] = {SkillTry[0], SkillTry[1], SkillTry[2], SkillTry[3]};
  const float savedWin[4] = {SkillSuccess[0], SkillSuccess[1], SkillSuccess[2], SkillSuccess[3]};
  for (int32_t k = 0; k < 4; k++) SkillTry[k] = 1.0f, SkillSuccess[k] = 2.0f;
  for (int32_t bad : {-1, 4, 100, int32_t(0x80000000)}) EXPECT(w.checkSkill(bad, 1.0f) == 0);
  for (int32_t s = 0; s < 4; s++) {
    w.skills[s] = 100;  // times 2: always passes (the roll is under 100)
    const float before = w.skillPoints[s];
    EXPECT(w.checkSkill(s, 2.0f) >= 100);
    EXPECT(w.skillPoints[s] > before);
    int32_t tries, wins;
    std::memcpy(&tries, w.field6c + 4 + 8 * s, 4);
    std::memcpy(&wins, w.field6c + 0x24 + 8 * s, 4);
    EXPECT(tries == 1);
    EXPECT(wins == (s == 2 ? 0 : 1));
  }
  w.skills[0] = 0;
  EXPECT(w.checkSkill(0, 1.0f) < 0);  // never passes: the result is below 0
  for (int32_t k = 0; k < 4; k++) SkillTry[k] = savedTry[k], SkillSuccess[k] = savedWin[k];
}

// The debug flags and the order queue's lock.
TEST(leftovers_flags_and_lock) {
  MechWarrior w;
  w.debugFlag = 0;
  w.setDebugFlag(0x30, 1);
  EXPECT(w.getDebugFlag(0x10) == 1 && w.getDebugFlag(0x20) == 1 && w.getDebugFlag(0x40) == 0);
  w.setDebugFlag(0x10, 0);
  EXPECT(w.getDebugFlag(0x10) == 0 && w.getDebugFlag(0x20) == 1);
  w.lockTacOrderQueue();
  EXPECT(w.fieldd78 == 1);
  w.unlockTacOrderQueue();
  EXPECT(w.fieldd78 == 0);
}

// No target: the attack orders are cleared and the answer is 0.
TEST(leftovers_attack_target_position_none) {
  MechWarrior w;
  w.attackOrders.target = nullptr;
  vector_3d at{1, 2, 3};
  EXPECT(w.getAttackTargetPosition(at) == nullptr);
  EXPECT(at.x == 1 && at.y == 2 && at.z == 3);
}

// A general order with no object, no module memory, no pilot: nothing is read through 0.
TEST(leftovers_generalorder_no_object_no_module) {
  const AblAddr savedParams = GeneralOrder::orderParams;
  GeneralOrder::orderParams = 4;  // (ABL's stack heap isn't running here: init() leaves a set list)
  GeneralOrder order;
  order.init();
  EXPECT(order.object == nullptr && order.module == 0);
  EXPECT(order.init(nullptr, 5) == 0);
  EXPECT(order.object == nullptr && order.warrior == nullptr && order.module == 0);
  EXPECT(order.execute() == 0);  // no pilot, no module
  order.destroy();
  EXPECT(order.module == 0);
  GeneralOrder::orderParams = savedParams;
}

// Without the system heap, a general order's block is nothing (the original read the heap through 0).
TEST(leftovers_generalorder_no_heap) {
  UserHeap* saved = systemHeap;
  systemHeap = nullptr;
  EXPECT(GeneralOrder::operator new(0x10) == nullptr);
  GeneralOrder::operator delete(nullptr);
  systemHeap = saved;
}

// A jet with no owner, no sound system and no terrain: its first update clears justCreated and the later ones
// answer 1 without reading through the owner.
TEST(leftovers_jet_no_owner_no_world) {
  JetType type;
  type.soundEffectId = 3;
  Jet jet;
  jet.objectType = &type;
  jet.justCreated = 1;
  jet.owner = nullptr;
  EXPECT(jet.update() == 1);
  EXPECT(jet.justCreated == 0);
  EXPECT(jet.update() == 1);
}
