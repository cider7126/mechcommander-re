// The teams' compares (docs/teams.md) where the differential test doesn't reach: the x87 senses a NaN takes in
// calcEscapeVector and getECMEffect.
#include <cmath>
#include <cstdint>
#include <limits>
#include <new>

#include "Object/gameobj.h"
#include "Object/cmponent.h"
#include "Object/team.h"
#include "ai/move.h"
#include "check.h"

namespace {

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();

struct Unit : GameObject {
  vector_3d getPosition() override { return position; }
  int32_t getExistsAndAwake() override { return 1; }
};

alignas(Unit) unsigned char unitSpace[3][sizeof(Unit)];
Unit* units[3];

vector_3d escape(vector_3d second, float range, float moverZ = 0.0f, bool secondFirst = false) {
  for (int32_t i = 0; i < 3; i++) units[i] = ::new (unitSpace[i]) Unit;
  const float savedScale = metersPerWorldUnit;
  metersPerWorldUnit = 1.0f;
  units[0]->position = {0.0f, 0.0f, moverZ};
  units[1]->position = {10.0f, 0.0f, 0.0f};
  units[2]->position = second;
  const TeamHooks saved = teamHooks;
  teamHooks.moverFromPartId = [](int32_t partId) -> GameObject* { return units[partId]; };
  Team team;
  int32_t roster[2] = {secondFirst ? 2 : 1, secondFirst ? 1 : 2};
  team.roster = roster;
  team.rosterSize = 2;
  const vector_3d away = team.calcEscapeVector(units[0], range);
  team.roster = nullptr;
  team.rosterSize = 0;
  teamHooks = saved;
  metersPerWorldUnit = savedScale;
  return away;
}

}  // namespace

// A NaN range takes every mover in (0x698005: 0x41); a mover at a NaN distance is the farthest (0x698056: C0) and
// left out of the sum (0x6980c4: C0), the rest made NaN by it; a NaN height (not in the distance) leaves a NaN
// length, which isn't divided by (0x698127: C3). Listed first, the NaN mover is passed over and the rest stand.
TEST(team_compares_nan_escape) {
  vector_3d away = escape({0.0f, 50.0f, 0.0f}, 20.0f);  // (the control: only the first in range)
  EXPECT(away.x == -1.0f && away.y == 0.0f);
  away = escape({0.0f, 50.0f, 0.0f}, kNaN);
  EXPECT(away.x < 0.0f && away.y < 0.0f);
  away = escape({kNaN, 0.0f, 0.0f}, 100.0f);
  EXPECT(std::isnan(away.x) && std::isnan(away.y));
  away = escape({0.0f, 50.0f, 0.0f}, 20.0f, kNaN);
  EXPECT(away.x == -10.0f && away.y == 0.0f && std::isnan(away.z));
  away = escape({kNaN, 0.0f, 0.0f}, 100.0f, 0.0f, true);
  EXPECT(away.x == -1.0f && away.y == 0.0f);
}

// A carrier a NaN away is in the ECM's reach (0x697efe: 0x41). No component table: reach and effect 0.
TEST(team_compares_nan_ecm) {
  auto* carrier = ::new (unitSpace[0]) Unit;
  const float savedScale = metersPerWorldUnit;
  auto* const savedList = MasterComponentList;
  metersPerWorldUnit = 1.0f;
  MasterComponentList = nullptr;
  Team team;
  _SystemTracker tracker;
  tracker.object = carrier;
  tracker.component = 0x26;
  team.ecmList = &tracker;
  EXPECT(team.getECMEffect({10.0f, 0.0f, 0.0f}) == 1.0f);  // (the controls)
  EXPECT(team.getECMEffect({0.0f, 0.0f, 0.0f}) == 0.0f);
  EXPECT(team.getECMEffect({kNaN, 0.0f, 0.0f}) == 0.0f);
  team.ecmList = nullptr;
  metersPerWorldUnit = savedScale;
  MasterComponentList = savedList;
}
