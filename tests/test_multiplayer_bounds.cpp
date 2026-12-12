// MultiPlayer's guards (MC1-275, docs/fixes.md: MultiPlayer and the callbacks): where the original reads or writes
// past its object, or through no mission or Logistics. Under the address sanitizer, a read or write past our memory
// fails the run.
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string>

#include "Lib/Inifile.h"
#include "check.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "logistics/logistics.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "netsession.h"
#include "network/multplyr.h"

namespace {
int32_t asserts = 0;
std::string lastAssert;
struct Saved {
  void* player = events.MPlayer;
  Mission* mission = events.mission;
  Scenario* scenario = events.scenario;
  void* log = globalLogPtr;
  const AssertHooks assertsSaved = assertHooks;
  const MultiPlayerHooks hooks = multiPlayerHooks;
  const LogScreenHooks screen = logScreenHooks;
  const SessionManagerHooks session = sessionManagerHooks;
  const int32_t lobby = launchedFromLobby, lan = NumLANPlayers, prepared = scenarioPrepared, bad = BadSessionCounter;
  Saved() {
    asserts = 0;
    assertHooks.showDialog = [](const char* text, uint32_t) {
      ++asserts;
      lastAssert = text ? text : "";
      assertState.errorReturn = ERROR_RETURN_IGNORE;
    };
    multiPlayerHooks = {};
    logScreenHooks.destroyMultiplayer = [] {};
  }
  ~Saved() {
    events.MPlayer = player, events.mission = mission, events.scenario = scenario, globalLogPtr = log;
    assertHooks = assertsSaved, multiPlayerHooks = hooks, logScreenHooks = screen, sessionManagerHooks = session;
    launchedFromLobby = lobby, NumLANPlayers = lan, scenarioPrepared = prepared, BadSessionCounter = bad;
    testSessionClear();
    testSessionManager().localId = 0;
    testSessionManager().isServer = 0;
  }
};
// A MultiPlayer on the tests' manager, its players 1 to 3 (numbers given), the local one 1.
MultiPlayer& network(MultiPlayer& p, std::initializer_list<int32_t> numbers) {
  SessionManager& m = testSessionClear();
  uint32_t id = 1;
  for (int32_t n : numbers) {
    FIDPPlayer* player = testSessionAdd(id, n, "P", id == 1);
    player->x5e4 = 1;
    ++id;
  }
  m.localId = 1;  // (GetPlayers reads the list as it is)
  p.sessionManager = &m;
  events.MPlayer = &p;
  return p;
}
}  // namespace

// 0x006087f0: an active player numbered outside 0 to 5 asserts "Invalid player number", then reads checkedIn past
// its six; the port answers not all checked in.
TEST(multiplayer_all_checked_in_bad_number) {
  Saved saved;
  MultiPlayer p;
  network(p, {0, 7, 1});
  for (int32_t& c : p.checkedIn) c = 1;
  for (int32_t& c : p.sessionCheckedIn) c = 1;  // (checkedIn[7] the original's sessionCheckedIn[1])
  std::memset(p.playerName, 'x', sizeof p.playerName);  // (checkedIn[-1] its playerName's last four)
  EXPECT(p.allPlayersCheckedIn() == 0 && asserts == 1 && lastAssert.find("Invalid player number") != std::string::npos);
  network(p, {0, -1});
  EXPECT(p.allPlayersCheckedIn() == 0 && asserts == 2);
  network(p, {0, 5});
  EXPECT(p.allPlayersCheckedIn() == 1 && asserts == 2);
}

// 0x006046a0 kind 0x2d: a sender not found (the original reads its number through 0) or numbered past 5 (written past
// sessionCheckedIn): "PNUM BAD", nothing written.
TEST(multiplayer_session_check_in_bad_sender) {
  Saved saved;
  MultiPlayer p;
  network(p, {0, 9});
  globalLogPtr = nullptr;
  uint8_t before[sizeof(MultiPlayer)];
  std::memcpy(before, static_cast<void*>(&p), sizeof p);
  uint8_t body[8] = {0x2d, 0};
  for (uint32_t from : {7u, 2u}) {
    FIDPMessage message(1, 0x200);
    message.SetMessageBuffer(body, 8);
    message.fromId = from;
    MultiPlayerApplicationCallback(&message, 0);
  }
  EXPECT(asserts == 2 && lastAssert.find("PNUM BAD") != std::string::npos);
  EXPECT(std::memcmp(before, static_cast<void*>(&p), sizeof p) == 0);
  FIDPMessage good(1, 0x200);
  good.SetMessageBuffer(body, 8);
  good.fromId = 1;
  MultiPlayerApplicationCallback(&good, 0);
  EXPECT(p.sessionCheckedIn[0] == 1 && asserts == 2);
}

// 0x00608960: no mission (the original writes its over through 0), no Logistics (read through 0 between missions),
// a leaving player not found for the dialog's name (read through 0, tests/test_gui.cpp gui_multiplayer_dialogs), more
// movers than the roster holds when the new server takes them (0x00608bee).
TEST(multiplayer_player_left_without_mission_or_logistics) {
  Saved saved;
  MultiPlayer p;
  network(p, {0, 1, 2});
  events.mission = nullptr;
  globalLogPtr = nullptr;
  launchedFromLobby = 0;
  events.EventsToMissionResultsScreen = 0;
  NumLANPlayers = 3;
  p.playerLeftGame(3);
  EXPECT(NumLANPlayers == 2 && asserts == 0);
  launchedFromLobby = 1;
  network(p, {0, 1});  // (two players in a lobbied game: the mission's over is set)
  p.playerLeftGame(2);
  EXPECT(NumLANPlayers == 1);
  network(p, {0, 1, 2});
  // the server's movers: past 24, the roster ends (the next 0x1e0 bytes are the commanders' lists)
  p.held = 1;
  p.isServer = 0;
  p.numMovers = 100000;
  testSessionManager().isServer = 1;
  p.playerLeftGame(3);
  EXPECT(p.isServer == 1 && asserts == 0);
  p.isServer = 0;
  p.setServer(1);
  EXPECT(p.isServer == 1 && p.serverId == 1);
}

// 0x00604300: no Logistics (the screens and the dialog through 0) and no mission (EndScenario on 0): the session is
// left all the same.
TEST(multiplayer_local_player_removed_without_logistics) {
  Saved saved;
  MultiPlayer p;
  network(p, {0, 1});
  globalLogPtr = nullptr;
  events.mission = nullptr;
  static int32_t destroyed = 0;
  destroyed = 0;
  logScreenHooks.destroyMultiplayer = [] { ++destroyed; };
  scenarioPrepared = 0;
  p.inMission = 1;
  handleLocalPlayerRemoved(2, nullptr);
  EXPECT(destroyed == 1 && p.inMission == 0 && p.localPlayer == -1 && LastConnectionType == 1);
  p.held = 1;
  handleLocalPlayerRemoved(2, nullptr);
  EXPECT(destroyed == 1 && p.held == 0 && asserts == 0);
}

// 0x006053f0 (never called): the server's own check-in written at checkedIn[CheckInId], past the six for an id of 6
// or more (or -1: no id and not the server in the file).
TEST(multiplayer_init_from_file_check_in_id_outside) {
  Saved saved;
  const std::filesystem::path dir = std::filesystem::path(MCG_TEST_TMP) / "multiplayer_init_file";
  std::filesystem::create_directories(dir);
  for (const char* id : {"9", "-1"}) {
    {
      std::ofstream fit(dir / "mp.fit", std::ios::binary);
      fit << "FITini\r\n[Multiplayer]\r\nb Server = FALSE\r\nl NumPlayers = 2\r\nl CheckInId = " << id
          << "\r\nl HomeTeam = 1\r\nf MoverUpdateFrequency = 0.5\r\nf WorldStateUpdateFrequency = 0.5\r\nFITend\r\n";
    }
    MultiPlayer p;
    network(p, {0, 1});
    testSessionManager().isServer = 1;
    sessionManagerHooks.setupLobbyConnection = [](SessionManager*, void (*)(), void (*)()) { return 0u; };
    sessionManagerHooks.createDirectPlay = []() -> IDirectPlay3* { return new TestDirectPlay; };
    launchedFromLobby = 0;
    FitIniFile file;
    EXPECT(file.open((dir / "mp.fit").string().c_str(), READ, 50) == 0 && file.seekBlock("Multiplayer") == 0);
    const MultiPlayer before = p;
    EXPECT(p.init(&file) == 0);
    EXPECT(p.isServer == 1 && p.localPlayer == std::atoi(id) && p.localTeam == 1);
    EXPECT(std::memcmp(p.sessionCheckedIn, before.sessionCheckedIn, sizeof p.sessionCheckedIn) == 0);
    EXPECT(std::memcmp(p.playerName, before.playerName, sizeof p.playerName) == 0);
    file.close();
    testSessionGroup(0, 0);
  }
}
