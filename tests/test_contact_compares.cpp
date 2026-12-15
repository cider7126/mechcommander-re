// The sensors' compares (docs/contacts.md) where the differential test doesn't reach: the x87 senses a NaN takes in
// SensorSystem::onSensors, calcTeamEffect, calcTeamMultipliers, updateContacts and updateScan.
#include <cmath>
#include <cstdint>
#include <limits>
#include <new>

#include "Object/contact.h"
#include "Object/gameobj.h"
#include "Object/team.h"
#include "gui/events.h"
#include "ai/move.h"
#include "check.h"

namespace {

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();

struct Unit : GameObject {
  int32_t side = -1;
  vector_3d getPosition() override { return position; }
  int32_t getAlignment() override { return side; }
  int32_t getAwake() override { return 1; }
  int32_t getExists() override { return 1; }
  int32_t getExistsAndAwake() override { return 1; }
};

alignas(Unit) unsigned char ownerSpace[sizeof(Unit)];
alignas(Unit) unsigned char targetSpace[sizeof(Unit)];
alignas(SensorSystem) unsigned char sensorSpace[sizeof(SensorSystem)];

struct Scene {
  SensorSystem* sensor = ::new (sensorSpace) SensorSystem;
  Unit* owner = ::new (ownerSpace) Unit;
  Unit* target = ::new (targetSpace) Unit;
  float savedScale = metersPerWorldUnit;
  ContactHooks savedHooks = contactHooks;
  Scene() {
    metersPerWorldUnit = 1.0f;
    owner->objectClass = 0x10;
    sensor->owner = owner;
    sensor->teamIndex = 0;
    sensor->range = 100.0f;
    sensor->skillRanges[0] = 50.0f;
    sensor->multiplier = 1.0f;
  }
  ~Scene() {
    metersPerWorldUnit = savedScale;
    contactHooks = savedHooks;
  }
  int32_t seen(float x) {
    target->position = {x, 0.0f, 0.0f};
    return sensor->onSensors(target);
  }
};

}  // namespace

// A NaN range sees nothing (0x65961b: 0x41); a target a NaN away is in range (0x659790: 0x41).
TEST(contact_compares_nan_on_sensors) {
  Scene s;
  EXPECT(s.seen(10.0f) == 1);  // (the controls)
  EXPECT(s.seen(60.0f) == 0);
  EXPECT(s.seen(kNaN) == 1);
  s.sensor->range = kNaN;
  EXPECT(s.seen(10.0f) == 0);
}

// A mover's sensor with no ECM: a target a NaN away passes the ECM test (0x65974c: 0x41) straight to the range test,
// past the dying-target test.
TEST(contact_compares_nan_on_sensors_mover) {
  Scene s;
  s.owner->objectClass = 2;
  contactHooks.sensorRangeIndex = nullptr;
  contactHooks.sensorSlot = [](GameObject*) -> uint8_t { return 0; };
  contactHooks.ecmSlot = [](GameObject*) -> uint8_t { return 0xff; };
  contactHooks.slotBroken = [](GameObject*, uint8_t) -> int32_t { return 0; };
  s.target->status = 5;
  EXPECT(s.seen(10.0f) == 0);  // (the control: a dying target)
  EXPECT(s.seen(kNaN) == 1);
}

// A NaN jamming is taken over the ECM (0x659072: C0), and over the allies' (0x659171: C0); a NaN multiplier time
// is the scenario time's (0x65909e: C3), the multipliers kept.
TEST(contact_compares_nan_team_effect) {
  Scene s;
  Team* const saved[3] = {innerSphereTeam, clanTeam, alliedTeam};
  Team jammer;
  _SystemTracker tracker;
  tracker.object = s.target;
  tracker.effect = kNaN;
  jammer.jammerList = &tracker;
  EXPECT(std::isnan(s.sensor->calcTeamEffect(&jammer)));
  innerSphereTeam = &jammer, clanTeam = nullptr, alliedTeam = nullptr;
  const float savedTime = events.scenarioTime;
  events.scenarioTime = 5.0f;
  s.sensor->multiplierTime = 0.0f;
  s.sensor->calcTeamMultipliers();
  EXPECT(std::isnan(s.sensor->teamMultipliers[0]) && std::isnan(s.sensor->teamMultipliers[2]));
  s.sensor->teamMultipliers[0] = 0.5f;
  s.sensor->multiplierTime = kNaN;
  s.sensor->calcTeamMultipliers();
  EXPECT(s.sensor->teamMultipliers[0] == 0.5f);
  jammer.jammerList = nullptr;
  events.scenarioTime = savedTime;
  innerSphereTeam = saved[0], clanTeam = saved[1], alliedTeam = saved[2];
}

// A NaN range stops updateContacts (0x6592e6: C3) and updateScan (0x6593dc: C3), and a NaN last scan time stops
// updateContacts (0x659333: C3): the multipliers' time isn't touched.
TEST(contact_compares_nan_updates) {
  Scene s;
  Team team;
  s.sensor->team = &team;
  Team* const saved[3] = {innerSphereTeam, clanTeam, alliedTeam};
  innerSphereTeam = clanTeam = alliedTeam = nullptr;
  const float savedTime = events.scenarioTime;
  const int32_t savedTurn = events.turn;
  events.scenarioTime = 5.0f, events.turn = 3;
  s.sensor->updateContacts();
  EXPECT(s.sensor->multiplierTime == 5.0f);  // (the control)
  s.sensor->multiplierTime = 0.0f;
  s.sensor->lastScanTime = kNaN;
  s.sensor->updateContacts();
  EXPECT(s.sensor->multiplierTime == 0.0f);
  s.sensor->lastScanTime = 0.0f;
  s.sensor->range = kNaN;
  s.sensor->updateContacts();
  EXPECT(s.sensor->multiplierTime == 0.0f);
  s.sensor->nextScanTime = 0.0f;
  s.sensor->updateScan(0);
  EXPECT(s.sensor->lastScanTime == 0.0f && s.sensor->multiplierTime == 0.0f);
  s.sensor->range = 100.0f;
  s.sensor->updateScan(0);
  EXPECT(s.sensor->lastScanTime == 5.0f);  // (the control)
  s.sensor->team = nullptr;
  events.scenarioTime = savedTime, events.turn = savedTurn;
  innerSphereTeam = saved[0], clanTeam = saved[1], alliedTeam = saved[2];
}
