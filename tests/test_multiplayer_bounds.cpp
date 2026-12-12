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
#include "Object/gameobj.h"
#include "Object/warrior.h"
#include "abl/abldbug.h"
#include "abl/ablgen.h"
#include "logistics/loggen.h"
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

// --- MC1-276 (N9): the pre-game messages
namespace {
int32_t n9Calls = 0;
std::string n9Printed;
void n9Print(char* s) { n9Printed = s; }
class N9Mover : public BigGameObject {
 public:
  MechWarrior* pilot = nullptr;
  MechWarrior* getPilot() override { return pilot; }
};
uint8_t n9Buffer[0x1400];
}  // namespace

// 0x00601ea0, 0x006020f0, 0x006021b0: a check-in, receipt or ready numbered outside 0 to 5 asserts "CHECKIN MESSAGE
// CRAPPED" (the receipt asserts with no text), then writes the sender's id outside checkedIn; the port writes nothing.
// The ready message's lights through 0 (Logistics +0x04 none) are not called.
TEST(multiplayer_check_in_number_outside) {
  Saved saved;
  MultiPlayer p;
  network(p, {0, 1});
  p.messageBuffer = n9Buffer;
  p.isServer = 1, p.isHost = 1;
  static int32_t lights = 0;
  lights = 0;
  multiPlayerHooks.setPlayerStatus = [](aObject*, uint32_t, int32_t) { ++lights; };
  const LogisticsFields fields = logFields;
  logFields.networkWindow = nullptr;
  globalLogPtr = &n9Calls;
  for (int8_t number : {int8_t(6), int8_t(-1), int8_t(0x7f)}) {
    uint8_t before[sizeof(MultiPlayer)];
    std::memcpy(before, static_cast<void*>(&p), sizeof p);
    uint8_t body[16] = {0x0f, 0x10};
    body[8] = uint8_t(number);
    handleAppPlayerCheckIn(2, body);
    handleAppReadyForBattle(2, body);
    const int32_t wide = number;
    std::memcpy(body + 8, &wide, 4);
    handleAppPlayerCheckInReceipt(2, body);
    EXPECT(std::memcmp(before, static_cast<void*>(&p), sizeof p) == 0);
  }
  EXPECT(asserts == 9 && lights == 0);
  logFields = fields;
}

// 0x00601df0: a chat from no player in the session reads its name through 0; a name and line past the 256-byte buffer
// write past it. The port prints nothing for the first and cuts the second at 255.
TEST(multiplayer_chat_from_no_player_or_too_long) {
  Saved saved;
  MultiPlayer p;
  network(p, {0, 1});
  Debugger* const was = debugger;
  Debugger d{};
  d.init(n9Print, 0);
  debugger = &d;
  n9Printed = "unset";
  FIDPMessage message(1, 0x200);
  uint8_t body[0x200] = {0x0d, 0x10};
  std::memset(body + 9, 'y', 0x1f0);
  message.SetMessageBuffer(body, sizeof body);
  message.fromId = 7;
  handleAppChat(&message, nullptr);
  EXPECT(n9Printed == "unset");
  message.fromId = 1;
  handleAppChat(&message, nullptr);
  EXPECT(n9Printed.size() == 255 && n9Printed.rfind("P: yyy", 0) == 0);
  debugger = was;
}

// 0x00602260, 0x006022b0, 0x00602380, 0x00604160, 0x006041c0, 0x00604200: no Logistics (between games) reads its
// session screen through 0; the port does nothing.
TEST(multiplayer_pregame_without_logistics) {
  Saved saved;
  MultiPlayer p;
  network(p, {0, 1});
  globalLogPtr = nullptr;
  n9Calls = 0;
  auto count = [](auto...) { ++n9Calls; };
  multiPlayerHooks.assignPlayer = count;
  multiPlayerHooks.setTeam1RP = count;
  multiPlayerHooks.sessionScreenSlot40 = count;
  multiPlayerHooks.fileReport = count;
  multiPlayerHooks.loadMission = count;
  multiPlayerHooks.initializeMultiplayer = [] { ++n9Calls; };
  multiPlayerHooks.removeTimer = count;
  multiPlayerHooks.setUpSessionScreen = [] { return ++n9Calls; };
  multiPlayerHooks.playBettySample = [](uint32_t) { return ++n9Calls; };
  multiPlayerHooks.loadCampaign = [](const char*, const char*, int32_t, int32_t) { return ++n9Calls; };
  multiPlayerHooks.setUpBriefingScreen = [](int32_t) { return ++n9Calls; };
  uint8_t body[32] = {};
  body[8] = 1, body[0xc] = 1;
  for (auto* handler : {handleAppJoinTeam, handleAppRPUpdate, handleAppSwitchScreen, handleAppFileReport,
                        handleAppLoadMission, handleAppStart})
    handler(1, body);
  EXPECT(n9Calls == 0 && asserts == 0);
}

// 0x00606f70, 0x006023b0: past 24 movers the original reads the commanders' lists as movers; a roster place empty or
// a mover with no pilot is called through 0; no scenario, or a part with no mover, is read and written through 0.
TEST(multiplayer_start_scenario_roster_and_parts) {
  Saved saved;
  MultiPlayer p;
  network(p, {0, 1});
  p.messageBuffer = n9Buffer;
  N9Mover with, without;
  MechWarrior pilot;
  with.pilot = &pilot;
  pilot.ejects = 1;
  p.roster[0] = &with;
  p.roster[1] = &without;
  p.numMovers = 30;
  p.sendingToSelf = 1;
  events.scenario = nullptr;
  const uint32_t ids[8] = {1, 2};
  EXPECT(p.sendStartScenario(ids, "go") == 0);
  EXPECT(n9Buffer[0x20] == 1 && n9Buffer[0x21] == 0 && n9Buffer[0x22] == 0 && n9Buffer[0x37] == 0);
  EXPECT(asserts == 23 && lastAssert.find("no pilot") != std::string::npos);
  EXPECT(p.held == 1 && pilot.ejects == 1);
  Scenario scenario;
  ScenarioPart parts[3] = {};
  parts[1].commanderId = 0;
  parts[2].commanderId = 1;
  parts[2].object = &without;  // (not a mover)
  scenario.numParts = 2;
  scenario.parts = parts;
  events.scenario = &scenario;
  uint8_t body[0x60] = {};
  body[0x20] = 0;
  handleAppStartScenario(1, body);
  EXPECT(pilot.ejects == 0);
  scenario.parts = nullptr;
}

// 0x00603fb0: a file shorter than four bytes: its sum read past what was read (and malloc'd). The port's sum has
// the bytes there are, the rest 0.
TEST(multiplayer_check_sum_short_file) {
  const std::filesystem::path dir = std::filesystem::path(MCG_TEST_TMP) / "multiplayer_check_sum";
  std::filesystem::create_directories(dir);
  const std::string two = (dir / "two.dat").string(), none = (dir / "none.dat").string(), five = (dir / "five.dat").string();
  std::ofstream(two, std::ios::binary) << "\x12\x34";
  std::ofstream(none, std::ios::binary) << "";
  std::ofstream(five, std::ios::binary) << "ABCDE";
  EXPECT(getCheckSum(two.c_str()) == 0x3412u);
  EXPECT(getCheckSum(none.c_str()) == 0);
  EXPECT(getCheckSum(five.c_str()) == 0x44434241u);
  EXPECT(getCheckSum((dir / "missing.dat").string().c_str()) == 0);
}

// 0x00606690 to 0x00608610: no message buffer (+0x08) writes through 0; the senders send nothing.
TEST(multiplayer_senders_without_buffer) {
  Saved saved;
  MultiPlayer p;
  network(p, {0, 1});
  p.messageBuffer = nullptr;
  p.sendingToSelf = 1;
  const uint32_t ids[8] = {};
  uint8_t before[sizeof(MultiPlayer)];
  std::memcpy(before, static_cast<void*>(&p), sizeof p);
  EXPECT(p.sendChat(0, "hi") == 0 && p.sendPlayerSetup(0, 0, 0, 0, 0, 0) == 0 && p.sendStartPlanning() == 0);
  EXPECT(p.sendReadyForBattle() == 0 && p.sendPrepareScenario() == 0 && p.sendStartScenario(ids, "") == 0);
  EXPECT(p.sendEndScenario(0, 1) == 0 && p.sendFileInquiry("x") == 0 && p.updateServer() == 0);
  EXPECT(p.sendPlayerCheckInReceipt(0) == 0 && asserts == 0);
  EXPECT(std::memcmp(before, static_cast<void*>(&p), sizeof p) == 0);
}
