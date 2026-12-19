#include "Object/contact.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "abl/ablgame.h"
#include "check.h"
#include "gui/events.h"

TEST(abl_game_hooks_actual_time_reads_mission_clock) {
  const auto savedState = ablGameState;
  const auto savedGameHooks = ablGameHooks;
  const auto savedWarriorHooks = warriorHooks;
  const auto savedTeamHooks = teamHooks;
  const auto savedContactHooks = contactHooks;
  const float savedTime = events.actualTime;

  ablGameState.actualTime = nullptr;
  installGameHooks();

  EXPECT(ablGameState.actualTime != nullptr);

  if (ablGameState.actualTime != nullptr) {
    events.actualTime = 0.0f;
    EXPECT(ablGameState.actualTime() == 0.0f);

    events.actualTime = 5.25f;
    EXPECT(ablGameState.actualTime() == 5.25f);

    events.actualTime = 10.5f;
    EXPECT(ablGameState.actualTime() == 10.5f);
  }

  events.actualTime = savedTime;
  ablGameState = savedState;
  ablGameHooks = savedGameHooks;
  warriorHooks = savedWarriorHooks;
  teamHooks = savedTeamHooks;
  contactHooks = savedContactHooks;
}
