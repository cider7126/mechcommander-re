// The ground vehicles' movement probe (tests/differential/test_gvmove.py): a GroundVehicle's type, dynamics,
// appearance and orders made for a world's mover, and each movement function called by number.
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "Object/control.h"
#include "Object/gvehctrl.h"
#include "Object/gvehdyn.h"
#include "Object/gvehicl.h"
#include "Object/mech.h"
#include "Object/mover.h"
#include "sprite/gvactor.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
GroundVehicle* vehicle(Mover* m) { return static_cast<GroundVehicle*>(m); }
}  // namespace

// A vehicle type whose dynamics are the given rates (turret, yaw, pivot, turret yaw limit), and the chassis byte.
PROBE GroundVehicleType* probe_gm_type_new(int32_t turret, int32_t yaw, int32_t pivot, int32_t turretYaw) {
  auto* type = ::new GroundVehicleType;
  auto* dynamics = ::new GroundVehicleDynamicsType;
  dynamics->maxTurretYawRate = turret;
  dynamics->maxVehicleYawRate = yaw;
  dynamics->maxVehiclePivotRate = pivot;
  dynamics->maxTurretYaw = turretYaw;
  type->dynamics = dynamics;
  return type;
}
PROBE void probe_gm_rates(GroundVehicleType* type, int32_t turret, int32_t yaw, int32_t pivot, int32_t turretYaw) {
  auto* dynamics = static_cast<GroundVehicleDynamicsType*>(type->dynamics);
  dynamics->maxTurretYawRate = turret;
  dynamics->maxVehicleYawRate = yaw;
  dynamics->maxVehiclePivotRate = pivot;
  dynamics->maxTurretYaw = turretYaw;
}
PROBE GVAppearance* probe_gm_appearance_new(int32_t state) {
  auto* appearance = ::new GVAppearance;
  appearance->state = state;
  return appearance;
}
PROBE void probe_gm_appearance_state(GVAppearance* appearance, int32_t state) { appearance->state = state; }

// The orders of the vehicle's control (made by the world), the 0x18 bytes of its data as the original lays them out.
PROBE void probe_gm_data_new(Mover* m) {
  if (m->control != nullptr && m->control->data == nullptr) m->control->data = ::new GroundVehicleControlData;
}
PROBE void probe_gm_data_drop(Mover* m) {
  if (m->control != nullptr) m->control->data = nullptr;
}
PROBE void probe_gm_data_get(Mover* m, uint8_t* out) {
  auto* data = static_cast<GroundVehicleControlData*>(m->control->data);
  std::memset(out, 0, 0x18);
  std::memcpy(out + 4, &data->flags, 4);
  out[8] = uint8_t(data->field08);
  out[9] = uint8_t(data->throttle);
  out[10] = uint8_t(data->field0a);
  std::memcpy(out + 0xc, &data->field0c, 4);
  std::memcpy(out + 0x10, &data->field10, 4);
  std::memcpy(out + 0x14, &data->field14, 4);
}
PROBE void probe_gm_data_set(Mover* m, const uint8_t* in) {
  auto* data = static_cast<GroundVehicleControlData*>(m->control->data);
  std::memcpy(&data->flags, in + 4, 4);
  data->field08 = int8_t(in[8]);
  data->throttle = int8_t(in[9]);
  data->field0a = int8_t(in[10]);
  std::memcpy(&data->field0c, in + 0xc, 4);
  std::memcpy(&data->field10, in + 0x10, 4);
  std::memcpy(&data->field14, in + 0x14, 4);
}

// The functions by number: 0 getSpeedState, 1 canMove, 2 getThrottle, 3 updateMovement (through the vtable), 4 pivotTo,
// 5 updateMoveStateGoal, 6 updateTurret(f), 7 calcThrottleLimits(low, high), 8 setNextMovePath(throttle),
// 9 setControlSettings(steer, throttle, turn, low, high), 10 updateMovePath(steer, throttle, turn, mode, low, high).
// `bytes` are the char references, `longs` the long ones, `turn` the float one.
PROBE int32_t probe_gm_call(Mover* m, int32_t fn, float f, int8_t* bytes, int32_t* longs, float* turn) {
  GroundVehicle* v = vehicle(m);
  switch (fn) {
    case 0: return v->getSpeedState();
    case 1: return v->canMove();
    case 2: return v->getThrottle();
    case 3: v->updateMovement(); return 0;
    case 4: return v->pivotTo();
    case 5: v->updateMoveStateGoal(); return 0;
    case 6: v->updateTurret(f); return 0;
    case 7: v->calcThrottleLimits(longs[0], longs[1]); return 0;
    case 8: v->setNextMovePath(bytes[1]); return 0;
    case 9: v->setControlSettings(bytes[0], bytes[1], *turn, longs[0], longs[1]); return 0;
    case 10: return v->updateMovePath(bytes[0], bytes[1], *turn, longs[0], longs[1], longs[2]);
    default: return -1;
  }
}

// The globals the movement reads and writes: the sweep time and the mine throttles (set), MaxVelocityMag (read),
// and the two throttle tables (177 then 225 floats).
PROBE void probe_gm_globals(float sweepTime, int32_t sweepThrottle, int32_t layThrottle) {
  gvSweepTime = sweepTime;
  MineSweepThrottle = sweepThrottle;
  MineLayThrottle = layThrottle;
}
PROBE float probe_gm_maxvel() { return MaxVelocityMag; }
PROBE void probe_gm_set_maxvel(float v) { MaxVelocityMag = v; }
PROBE void probe_gm_tables(float* out) {
  std::memcpy(out, TileThrottleMultiplier, sizeof TileThrottleMultiplier);
  std::memcpy(out + 177, OverlayThrottleMultiplier, sizeof OverlayThrottleMultiplier);
}

// The vehicle's fields the movement reads past the Mover's: field8a4 (+0x8a4), turretRotation (+0x8ac), field8b8
// (+0x8b8), mineSweeper (+0x8d0), field8d4 (+0x8d4), layingMines (+0x8d8), as six words.
PROBE void probe_gm_tail_set(Mover* m, const uint8_t* in) {
  GroundVehicle* v = vehicle(m);
  std::memcpy(&v->field8a4, in, 4);
  std::memcpy(&v->turretRotation, in + 4, 4);
  std::memcpy(&v->field8b8, in + 8, 4);
  std::memcpy(&v->mineSweeper, in + 12, 4);
  std::memcpy(&v->field8d4, in + 16, 4);
  std::memcpy(&v->layingMines, in + 20, 4);
}
PROBE void probe_gm_tail_get(Mover* m, uint8_t* out) {
  GroundVehicle* v = vehicle(m);
  std::memcpy(out, &v->field8a4, 4);
  std::memcpy(out + 4, &v->turretRotation, 4);
  std::memcpy(out + 8, &v->field8b8, 4);
  std::memcpy(out + 12, &v->mineSweeper, 4);
  std::memcpy(out + 16, &v->field8d4, 4);
  std::memcpy(out + 20, &v->layingMines, 4);
}
