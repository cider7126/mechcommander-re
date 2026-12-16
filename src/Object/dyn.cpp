// The original's L:\mcx\Object\Dyn.cpp (the types). docs/objects.md, "Dynamics".
#include "Object/dyn.h"

#include <cmath>

#include "Lib/Heap.h"
#include "Object/gameobj.h"
#include "gui/asystem.h"
#include "Object/objtype.h"
#include "crt/x87trig.h"

void* DynamicsType::operator new(size_t size, uint32_t originalSize) noexcept {
  return typeHeapRunning() ? heapObjectNew(ObjectTypeManager::objectTypeCache, size, originalSize) : nullptr;
}

void DynamicsType::operator delete(void* p) noexcept {
  if (typeHeapRunning()) {
    heapObjectDelete(ObjectTypeManager::objectTypeCache, p);
  } else {
    heapObjectAbandon(p);
  }
}

void DynamicsType::operator delete(void* p, uint32_t) noexcept { DynamicsType::operator delete(p); }

uint32_t DynamicsType::blockOf(const void* p) { return heapObjectAddress(ObjectTypeManager::objectTypeCache, p); }

// MCX.EXE 2.99.7.2601 @ 0x0065a440 ?init@DynamicsType@@UAEJPAVFitIniFile@@@Z (DynamicsType::init)
int32_t DynamicsType::init(FitIniFile*) { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x0065a3e0 ?destroy@DynamicsType@@UAEXXZ (DynamicsType::destroy)
void DynamicsType::destroy() {}

// MCX.EXE 2.99.7.2601 @ 0x0065a970 ?getDynamicsTypeClass@DynamicsType@@UAEKXZ (DynamicsType::getDynamicsTypeClass)
uint32_t DynamicsType::getDynamicsTypeClass() { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x0065a3f0 ?createInstance@DynamicsType@@UAEPAVDynamics@@XZ (DynamicsType::createInstance)
Dynamics* DynamicsType::createInstance() { return new (0xc) Dynamics; }

bool objectHeapRunning() { return objectCache != nullptr && objectCache->heapSize != 0; }

void* Dynamics::operator new(size_t size, uint32_t originalSize) noexcept {
  return objectHeapRunning() ? heapObjectNew(objectCache, size, originalSize) : nullptr;
}

void Dynamics::operator delete(void* p) noexcept {
  if (objectHeapRunning()) {
    heapObjectDelete(objectCache, p);
  } else {
    heapObjectAbandon(p);
  }
}

void Dynamics::operator delete(void* p, uint32_t) noexcept { Dynamics::operator delete(p); }

uint32_t Dynamics::blockOf(const void* p) { return heapObjectAddress(objectCache, p); }

// MCX.EXE 2.99.7.2601 @ 0x0065a4b0 ?init@Dynamics@@UAEJPAVDynamicsType@@PAVGameObject@@@Z (Dynamics::init)
int32_t Dynamics::init(DynamicsType* dynamicsType, GameObject* owner) {
  type = dynamicsType;
  object = owner;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0065a4a0 ?destroy@Dynamics@@UAEXXZ (Dynamics::destroy)
void Dynamics::destroy() {}

// MCX.EXE 2.99.7.2601 @ 0x0065a4d0 ?update@Dynamics@@UAEJXZ (Dynamics::update)
int32_t Dynamics::update() { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x0065a410 ?brake@Dynamics@@UAEJXZ (Dynamics::brake)
int32_t Dynamics::brake() { return 0; }

// MCX.EXE 2.99.7.2601 @ 0x0065a420 ?getDynamicsClass@Dynamics@@UAEKXZ (Dynamics::getDynamicsClass)
uint32_t Dynamics::getDynamicsClass() { return 0; }

// Not an original function: the x87 sequence MechDynamics::update (0x00683c40) and GroundVehicleDynamics::update
// (0x00668ee4) each write inline, products and sums rounded where they store them.
void turnMoverFrame(GameObject* mover, float yawDegrees) {
  frame_of_ref f = mover->getFrame();
  const double angle = double(yawDegrees) * kDegreesToRadians;
  const float s = float(crtSin(angle));
  const double c = crtCos(angle);
  const vector_3d i = f.i;
  const vector_3d j = f.j;
  const double jxS = double(j.x) * s;
  const float jyS = float(double(j.y) * s);
  const float jzS = float(double(j.z) * s);
  const float iyC = float(double(i.y) * c);
  const float izC = float(double(i.z) * c);
  f.i.y = float(double(iyC) + double(jyS));
  f.i.z = float(double(izC) + double(jzS));
  f.i.x = float(c * double(i.x) + jxS);
  const float ixS = float(double(i.x) * s);
  const float iyS = float(double(i.y) * s);
  const float izS = float(double(i.z) * s);
  const float jxC = float(double(j.x) * c);
  const float jyC = float(double(j.y) * c);
  f.j.y = float(double(jyC) - double(iyS));
  f.j.z = float(c * double(j.z) - double(izS));
  f.j.x = float(double(jxC) - double(ixS));
  mover->setFrame(f);
}

// Not an original function: ElementalDynamics::update's (0x0065a654) turn, the sine and cosine stored as floats and
// every product and sum a float.
void turnMoverFrameFloat(GameObject* mover, float yawDegrees) {
  frame_of_ref f = mover->getFrame();
  const double angle = double(yawDegrees) * kDegreesToRadians;
  const float s = float(crtSin(angle));
  const float c = float(crtCos(angle));
  const vector_3d i = f.i;
  const vector_3d j = f.j;
  f.i.x = j.x * s + c * i.x;
  f.i.y = j.y * s + i.y * c;
  f.i.z = j.z * s + i.z * c;
  f.j.x = j.x * c - i.x * s;
  f.j.y = j.y * c - i.y * s;
  f.j.z = j.z * c - i.z * s;
  mover->setFrame(f);
}

// Not an original function: GroundVehicleDynamics::update (0x00669063) and ElementalDynamics::update (0x0065a828)
// end with the same code. The flip tests mirror the x87 flags: a NaN gap counts as below 0, a NaN acceleration as
// below 0 too.
void stepVelocity(float& velocity, float& accel, double wanted) {
  const double gapWide = wanted - double(velocity);
  const float gap = float(gapWide);
  const bool below = !(gapWide >= 0.0);
  if ((below && accel > 0.0f) || (gap > 0.0f && !(accel >= 0.0f))) accel = -accel;
  const double step = double(shell.frameLength) * double(accel);
  const double move = !(std::fabs(double(gap)) >= std::fabs(step)) ? double(gap) : step;
  velocity = float(move + double(velocity));
}
