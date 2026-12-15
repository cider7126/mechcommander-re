#pragma once
// object\elemdyn: how an elemental moves (the original's L:\mcx\Object\Elemdyn.cpp, the type). docs/objects.md,
// "Dynamics".
#include "Object/dyn.h"

class ElementalDynamicsType : public DynamicsType {
 public:
  int32_t maxElementalYawRate = 0;  // +0x04
  float maxAccel = 0;               // +0x08
  float maxVelocity = 0;            // +0x0c

  int32_t init(FitIniFile* dynamicsFile) override;
  // MCX.EXE 2.99.7.2601 @ 0x0065a510 ?destroy@ElementalDynamicsType@@UAEXXZ (ElementalDynamicsType::destroy)
  void destroy() override {}
  Dynamics* createInstance() override;
  // MCX.EXE 2.99.7.2601 @ 0x0065abf0 ?getDynamicsTypeClass@ElementalDynamicsType@@UAEKXZ (ElementalDynamicsType::getDynamicsTypeClass)
  uint32_t getDynamicsTypeClass() override { return 3; }
};

class ElementalDynamics : public Dynamics {
 public:
  int32_t field0c = 0;   // +0x0c
  float maxAccel = 0;    // +0x10 its type's maxAccel (init)
  float velocity = 0;    // +0x14

  int32_t init(DynamicsType* dynamicsType, GameObject* owner) override;
  int32_t update() override;
  // MCX.EXE 2.99.7.2601 @ 0x0065a5d0 ?destroy@ElementalDynamics@@UAEXXZ (ElementalDynamics::destroy)
  void destroy() override {}
  // MCX.EXE 2.99.7.2601 @ 0x0065a5c0 ?getDynamicsClass@ElementalDynamics@@UAEKXZ (ElementalDynamics::getDynamicsClass)
  uint32_t getDynamicsClass() override { return 3; }
  // MCX.EXE 2.99.7.2601 @ 0x0065a5b0 ?getVelocity@ElementalDynamics@@UAEMXZ (ElementalDynamics::getVelocity)
  float getVelocity() override { return velocity; }
};
