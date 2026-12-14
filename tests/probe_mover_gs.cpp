// loadMoverGameSystem (0x00683e00) and the globals it sets, for tests/differential/test_mover_gs.py.
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "Lib/Inifile.h"
#include "Object/contact.h"
#include "Object/gameobj.h"
#include "Object/mover.h"
#include "Object/warrior.h"
#include "ai/move.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
struct Global {
  uint32_t address;
  void* where;
  uint32_t size;
};
#define G(name, addr) {addr, &name, sizeof name}
const Global globals[] = {
    G(LongRangeMovementEnabled, 0x007dfe98), G(SimpleMovePathRange, 0x0079482c), G(DelayedOrderTime, 0x00791790),
    G(MoveTimeOut, 0x00793304), G(MoveYieldTime, 0x00793308), G(GroupMoveTrailLen, 0x007932fc),
    G(GroupOrderGoalOffset, 0x00791794), G(MoveMarginOfError, 0x00790e34), G(OverlayWeightIndex, 0x00803abc),
    G(OverlayWeightTable, 0x00804728), G(NumRangeRatings, 0x00791898), G(RangeRatingIncrement, 0x0079189c),
    G(MinRangeIncrement, 0x007918a0), G(MinRangeModIncrement, 0x007918a4), G(MaxWeaponRangeMod, 0x007918a8),
    G(BlockCaptureRange, 0x007dfe90), G(RefitTime, 0x007dfe8c), G(RefitRange, 0x007dfe60), G(RefitAmount, 0x007dfe94),
    G(RefitCostArray, 0x007dfe74), G(WeaponFireModifiers, 0x00790cb8),
    G(RankVersusChassisCombatModifier, 0x00790c64), G(FireArc, 0x007dfea4), G(AimedFireAbort, 0x007e36cc),
    G(AimedFireHitTable, 0x007e36c0), G(DisableAttackModifier, 0x007918ac), G(DisableGunneryModifier, 0x007918b0),
    G(SalvageAttackModifier, 0x007918b4), G(MaxStationaryTime, 0x007e3704), G(hitLevel, 0x007918bc),
    G(PilotingCheckFactor, 0x007918b8), G(ClusterSizeSRM, 0x007918c4), G(ClusterSizeLRM, 0x007918c8),
    G(AntiMissileSystemStats, 0x007918cc), G(DefaultAttackRadius, 0x0079330c), G(WarriorRankScale, 0x007932ec),
    G(ProfessionalismOffsetTable, 0x0079322c), G(DecorumOffsetTable, 0x00793238),
    G(AmmoConservationModifiers, 0x00793244), G(PilotCheckHalfRate, 0x007918dc),
    G(PilotCheckModifierTable, 0x007932d4), G(DamageRateFrequency, 0x007918e0), G(AttitudeEffect, 0x007918e4),
    G(MovementUpdateFrequency, 0x007932bc), G(CombatUpdateFrequency, 0x007932c0),
    G(CommandUpdateFrequency, 0x007932c4), G(ContactUpdateFrequency, 0x007932c8),
    G(PilotCheckUpdateFrequency, 0x007932cc), G(FireOddsTable, 0x007931d4), G(IncreaseCap, 0x00808778),
    G(MaxPilotSkill, 0x0080877c), G(MinPilotSkill, 0x00808750), G(PilotJumpMod, 0x007e3700),
    G(SensorAutomaticSuccess, 0x007dd0c0), G(SensorSkillMoveRange, 0x0078ee68),
    G(SensorSkillMoveFactor, 0x0078ee6c), G(SensorModifier, 0x0078eefc), G(SensorBaseChance, 0x00791908),
    G(SensorSkillFactor, 0x0079190c), G(SensorBlockingObjectModifier, 0x00791910),
    G(SensorShutDownMechModifier, 0x00791914), G(SensorRangeModifier, 0x00791918),
    G(SensorSizeModifier, 0x00791938), G(SensorBlockingTerrain, 0x00791950), G(SkillTry, 0x007dfe64),
    G(SkillSuccess, 0x007dfeb0), G(WeaponHit, 0x007e36e8), G(KillSkill, 0x007e36d0), G(SensorSkill, 0x007dfe34),
};
#undef G
}  // namespace

PROBE int32_t probe_mgs_load(FitIniFile* f) { return loadMoverGameSystem(f, 0.0f); }
PROBE int32_t probe_mgs_count() { return int32_t(sizeof globals / sizeof globals[0]); }
PROBE void probe_mgs_table(uint32_t* addresses, uint32_t* sizes) {
  for (size_t i = 0; i < sizeof globals / sizeof globals[0]; i++) addresses[i] = globals[i].address, sizes[i] = globals[i].size;
}
// Every global's bytes, in the table's order.
PROBE uint32_t probe_mgs_dump(uint8_t* out) {
  uint32_t n = 0;
  for (const Global& g : globals) std::memcpy(out + n, g.where, g.size), n += g.size;
  return n;
}
