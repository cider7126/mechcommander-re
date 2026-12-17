// MultiPlayer's guards (MC1-275, docs/fixes.md: MultiPlayer and the callbacks): where the original reads or writes
// past its object, or through no mission or Logistics. Under the address sanitizer, a read or write past our memory
// fails the run.
#include <cmath>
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
#include "Object/comndr.h"
#include "Object/gameobj.h"
#include "Object/group.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/team.h"
#include "Object/turret.h"
#include "ai/move.h"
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
    lastAssert.clear();
    handleAppPlayerCheckInReceipt(2, body);
    EXPECT(lastAssert.find("CHECKIN MESSAGE CRAPPED") != std::string::npos);  // 0x602120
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

// updateServer (0x608610): a NaN scenario time is past the next update (test ah, 1 after fcomp: C0 set when unordered).
TEST(multiplayer_update_server_nan_time) {
  Saved saved;
  MultiPlayer p;
  network(p, {0, 1});
  p.messageBuffer = n9Buffer;
  const float time = events.scenarioTime, next = nextPlayerUpdate;
  events.scenarioTime = std::nanf("");
  nextPlayerUpdate = 0.0f;
  EXPECT(p.updateServer() == 0 && nextPlayerUpdate == 1.0f);
  events.scenarioTime = 2.0f;
  EXPECT(p.updateServer() == 0 && nextPlayerUpdate == 2.0f && p.updateServer() == 0 && nextPlayerUpdate == 2.0f);
  events.scenarioTime = time;
  nextPlayerUpdate = next;
}

// --- N10 (MC1-277): the orders and the units' states
namespace {
class N10Mover : public Mover {
 public:
  MechWarrior* pilot = nullptr;
  int32_t moves = 0, statuses = 0, orders = 0;
  MechWarrior* getPilot() override { return pilot; }
  vector_3d getPosition() override { return vector_3d{1.0f, 2.0f, 3.0f}; }
  int32_t handleTacticalOrder(TacticalOrder, int32_t, int32_t) override { return ++orders, 0; }
  int32_t buildMoveChunk() override { return 0; }
  int32_t buildStatusChunk() override { return 0; }
  int32_t handleMoveChunk(uint32_t) override { return ++moves, 0; }
  int32_t handleStatusChunk(int32_t, uint32_t) override { return ++statuses, 0; }
  int32_t isWeaponMissile(int32_t) override { return 0; }
};
class N10Turret : public Turret {
 public:
  int32_t getAwake() override { return 1; }
};
// A server or client in a mission with two players.
struct InMission {
  Scenario scenario;
  Commander* table[MAX_COMMANDERS];
  InMission(MultiPlayer& p, int32_t server) {
    network(p, {0, 1});
    p.messageBuffer = n9Buffer;
    p.isServer = server;
    NumLANPlayers = 2;
    events.scenario = &scenario;
    std::memcpy(table, CommanderTable, sizeof table);
    std::memset(CommanderTable, 0, sizeof CommanderTable);
  }
  ~InMission() { std::memcpy(CommanderTable, table, sizeof table); }
};
int32_t jumpers = 0, groupOrders = 0, groupGoals = 0, setGroups = 0;
void countOrders() {
  jumpers = groupOrders = groupGoals = setGroups = 0;
  multiPlayerHooks.terrainElevation = [](vector_3d&) { return 0.0f; };
  multiPlayerHooks.calcJumpGoals = [](vector_3d, int32_t count, vector_3d*, GameObject*) { return jumpers = count; };
  multiPlayerHooks.groupHandleTacticalOrder = [](MoverGroup*, TacticalOrder, int32_t, vector_3d* goals, int32_t) {
    ++groupOrders;
    if (goals != nullptr) ++groupGoals;
    return 0;
  };
  multiPlayerHooks.setGroup = [](Commander*, int32_t, int32_t, GameObject**, int32_t) { return ++setGroups, 0; };
}
}  // namespace

// 0x00605960, 0x006059c0, 0x00605a20, 0x006065e0: a 13th local mover and a 25th on the roster Fatal and then write
// past their lists; a player outside the 11 rows (NUM_NET_COMMANDERS) writes outside them; no session manager calls through 0.
// The port writes nothing past them.
TEST(multiplayer_rosters_full) {
  Saved saved;
  MultiPlayer p;
  N10Mover* m[26];
  for (N10Mover*& x : m) x = ::new N10Mover;
  for (int32_t i = 0; i < 13; i++) p.addToLocalMovers(m[i]);
  EXPECT(p.numLocalMovers == 12 && m[11]->localMoverId == 11 && m[12]->localMoverId == -1);
  EXPECT(asserts == 1 && lastAssert.find("Too many local movers for network player") != std::string::npos);
  for (int32_t i = 0; i < 25; i++) p.addToMoverRoster(m[i]);
  EXPECT(p.numMovers == 24 && m[23]->netRosterIndex == 23 && m[24]->netRosterIndex == -1);
  EXPECT(asserts == 2 && lastAssert.find("Too many movers for multiplay") != std::string::npos);
  uint8_t before[sizeof(MultiPlayer)];
  std::memcpy(before, static_cast<void*>(&p), sizeof p);
  for (int32_t player : {-1, 11, 0x7fffffff}) p.addToPlayerMoverRoster(player, m[25]);
  EXPECT(std::memcmp(before, static_cast<void*>(&p), sizeof p) == 0);
  EXPECT(asserts == 2);
  p.sessionManager = nullptr;
  EXPECT(p.processReceiveList() == 0 && asserts == 3);
}

// 0x00607840, 0x00607a30, 0x00607c00, 0x00607d90, 0x00607f70, 0x00603270, 0x00603440: a roster place with no mover or
// turret asserts (as the original) and then calls through 0; a mover with no pilot reads its order id through 0. The
// port skips them, the others sent and taken.
TEST(multiplayer_unit_updates_with_gaps) {
  Saved saved;
  MultiPlayer p;
  InMission mission(p, 0);
  MechWarrior pilot;
  pilot.curTacOrder.id = 0x42;
  auto* a = ::new N10Mover;
  auto* b = ::new N10Mover;
  a->pilot = &pilot;
  p.roster[0] = a, p.roster[1] = nullptr, p.roster[2] = b, p.numMovers = 3;
  auto* turret = ::new N10Turret;
  p.turretRoster[0] = nullptr, p.turretRoster[1] = turret, p.numTurrets = 2;
  std::memset(n9Buffer, 0xcc, sizeof n9Buffer);
  EXPECT(p.sendMoverUpdate(0) == 0);
  EXPECT(asserts == 1 && lastAssert.find("SendMoverUpdate: No Mover") != std::string::npos);
  EXPECT(n9Buffer[0x1c] == 0x42 && n9Buffer[0x1d] == 0xcc && n9Buffer[0x1e] == 0xcc);
  std::memset(n9Buffer, 0xcc, sizeof n9Buffer);
  EXPECT(p.sendTurretUpdate(0) == 0 && n9Buffer[4] == 0xcc && n9Buffer[5] == 0xff);
  EXPECT(asserts == 2 && lastAssert.find("SendTurretUpdate: No Turret") != std::string::npos);
  turret->numFireChunks[0] = 1;
  EXPECT(p.sendMoverWeaponFireUpdate(0) == 0 && p.sendTurretWeaponFireUpdate(0) == 0);
  EXPECT(p.sendMoverCriticalHitUpdate(0) == 0 && asserts == 2);
  uint8_t body[0x40] = {0x19, 0x10};
  std::memcpy(body + 2, &p.moverUpdateNumber, 2);
  handleAppMoverUpdate(2, body);
  EXPECT(a->moves == 1 && a->statuses == 1 && b->moves == 1 && b->statuses == 1);
  EXPECT(asserts == 3 && lastAssert.find("handleAppMoveUpdate: No Mover") != std::string::npos);
  body[0] = 0x1a;
  std::memcpy(body + 2, &p.turretUpdateNumber, 2);
  body[4] = 0, body[5] = 2;
  handleAppTurretUpdate(2, body);
  EXPECT(turret->target == b);
  EXPECT(asserts == 4 && lastAssert.find("handleAppTurretUpdate: No Turret") != std::string::npos);
}

// 0x00603590, 0x00603730: the movers named from roster place 22 on, four of them: the original takes places 24 and 25
// from MultiPlayer's next words (the first commander's movers) and adds the chunks to them. The port adds them only
// to the roster's; 0x00603650: a turret number with no turret, skipped (the original calls through 0).
TEST(multiplayer_fire_past_the_roster) {
  Saved saved;
  MultiPlayer p;
  InMission mission(p, 0);
  N10Mover* m[26];
  for (int32_t i = 0; i < 26; i++) {
    m[i] = ::new N10Mover;
    if (i < 24) p.roster[i] = m[i];
  }
  p.numMovers = 24;
  p.commanders[0][0] = m[24], p.commanders[0][1] = m[25];
  uint8_t body[0x80] = {0x1b, 0x10};
  body[8] = 22, body[9] = 4;
  for (int32_t i = 0; i < 4; i++) body[10 + i] = 1;
  handleAppMoverWeaponFireUpdate(2, body);
  EXPECT(m[22]->numWeaponFireChunks[1] == 1 && m[23]->numWeaponFireChunks[1] == 1);
  EXPECT(m[24]->numWeaponFireChunks[1] == 0 && m[25]->numWeaponFireChunks[1] == 0);
  std::memset(body + 10, 0, 0x40);
  body[0] = 0x1d;
  for (int32_t i = 0; i < 4; i++) body[10 + i] = 1, body[0x22 + i] = 1;
  handleAppMoverCriticalHitUpdate(2, body);
  EXPECT(m[22]->numCriticalHitChunks[1] == 1 && m[23]->numRadioChunks[1] == 1);
  EXPECT(m[24]->numCriticalHitChunks[1] == 0 && m[25]->numRadioChunks[1] == 0);
  auto* turret = ::new N10Turret;
  p.turretRoster[0] = turret, p.numTurrets = 1;
  std::memset(body + 8, 0, 0x40);
  body[0] = 0x1c, body[8] = 2, body[9] = 1, body[10] = 1 | 5 << 2;
  handleAppTurretWeaponFireUpdate(2, body);
  EXPECT(turret->numFireChunks[1] == 1 && asserts == 0);
}

// 0x006025b0, 0x00603040: orders for a commander that isn't there call its groups through 0 (vtable +0x18); one of
// that commander's groups that isn't there is called through 0 (+0x34); jumpers past the 72 goals write past them
// on the stack. The port gives no group the order, the jump goals stop at 72 and the groups past them get none.
// 0x00607220: a part's mover with no pilot reads its order queue through 0; the port leaves it. A jump at no one
// asserts "JumpToObject is NULL" (Parser::SendTacOrder's row).
TEST(multiplayer_orders_without_commander_or_groups) {
  Saved saved;
  MultiPlayer p;
  InMission mission(p, 1);
  countOrders();
  uint8_t body[0x1a] = {0x16, 0x10};
  body[8] = 0, body[9] = 0x1e;
  body[0x12] = 2;  // a move to a place
  handleAppPlayerOrder(2, body);
  EXPECT(groupOrders == 0 && jumpers == 0 && asserts == 0);
  uint8_t group[0x10] = {0x17, 0x10};
  handleAppPlayerMoverGroup(2, group);
  EXPECT(setGroups == 0 && asserts == 1 && lastAssert.find("bad pointMover") != std::string::npos);
  Commander commander;
  MoverGroup groups[4];
  for (int32_t g = 0; g < 4; g++) groups[g].numMovers = 40, commander.groups[g] = &groups[g];
  commander.groups[2] = nullptr;
  CommanderTable[0] = &commander;
  body[0x12] = 4;  // a jump to a place
  handleAppPlayerOrder(2, body);
  EXPECT(jumpers == 72 && groupOrders == 3 && groupGoals == 2);
  body[0x12] = 5;  // a jump at roster place 0, none there
  handleAppPlayerOrder(2, body);
  EXPECT(asserts == 2 && lastAssert.find("JumpToObject is NULL") != std::string::npos && groupOrders == 6);
  static N10Mover* pilotless = nullptr;
  pilotless = ::new N10Mover;
  pilotless->localMoverId = 0;
  multiPlayerHooks.findObjectFromPart = [](int32_t) -> BaseObject* { return pilotless; };
  TacticalOrder order;
  order.init();
  order.code = 2;
  int32_t parts[1] = {7};
  EXPECT(p.sendPlayerOrder(0, &order, 0, 1, parts, 0, nullptr, 0) == 0 && pilotless->orders == 0);
}

// 0x00620cff: the ABL debugger's loop gives MPlayer's messages a turn (processReceiveList, which asserts with no
// session manager), none with no MPlayer.
TEST(multiplayer_abl_debugger_receives) {
  Saved saved;
  MultiPlayer p;
  network(p, {0, 1});
  p.sessionManager = nullptr;
  ablGameState.processReceiveList();
  EXPECT(asserts == 1);
  events.MPlayer = nullptr;
  ablGameState.processReceiveList();
  EXPECT(asserts == 1);
}

// --- N11 (MC1-278): the hits and the world's state
namespace {
class N11Mover : public N10Mover {
 public:
  int32_t hits = 0;
  int32_t handleWeaponHit(_WeaponShotInfo*, int32_t) override { return ++hits, 0; }
};
int32_t refits = 0, radios = 0, explosions = 0;
void countWorld() {
  refits = radios = explosions = 0;
  multiPlayerHooks.doRefit = [](Mover*, float, float&, int32_t) { return ++refits, 0; };
  multiPlayerHooks.radioMessage = [](MechWarrior*, int32_t, int32_t) { ++radios; };
  multiPlayerHooks.createExplosion = [](int32_t, vector_3d&, float, float) { ++explosions; };
  multiPlayerHooks.terrainElevation = [](vector_3d&) { return 0.0f; };
  multiPlayerHooks.findObjectFromPart = [](int32_t) -> BaseObject* { return nullptr; };
}
void putWord(uint8_t* body, int32_t at, uint32_t word) { std::memcpy(body + at, &word, 4); }
}  // namespace

// 0x00605b00: a chunk past the list's 0x400 Fatals, then writes past the list (into the 0x18 bytes left of the
// object, then past it); a chunk type past the ten tallies (an artillery chunk for commander 8) counts in the
// globals after WorldStateChunkTally (0x007a9e34). The port adds neither.
TEST(multiplayer_world_state_list_full) {
  Saved saved;
  MultiPlayer p;
  network(p, {0, 1});
  p.numWorldStateChunks = MAX_WORLD_STATE_CHUNKS;
  EXPECT(p.addMissionScriptMessageChunk(1, 2) == MAX_WORLD_STATE_CHUNKS && asserts == 1);
  p.numWorldStateChunks = 0;
  int32_t tally[10];
  std::memcpy(tally, WorldStateChunkTally, sizeof tally);
  EXPECT(p.addArtilleryChunk(8, 0, vector_3d{}, 0) == 1 && asserts > 1);
  EXPECT(std::memcmp(tally, WorldStateChunkTally, sizeof tally) == 0 && p.worldStateChunks[0] == 10);
}

// 0x00605e70, 0x006016c0: a kill with no vehicle reads its roster place through 0; with no MPlayer, the bound of
// the roster place is read through 0. The port adds nothing, and bounds the place by 0.
TEST(multiplayer_kill_stat_without_vehicle_or_mplayer) {
  Saved saved;
  MultiPlayer p;
  network(p, {0, 1});
  EXPECT(p.addPilotKillStat(nullptr, 1) == 0 && p.numWorldStateChunks == 0 && asserts == 0);
  events.MPlayer = nullptr;
  WorldStateChunk chunk;
  chunk.buildPilotKillStat(0, 1);
  EXPECT(asserts == 1 && lastAssert.find("bad mover index") != std::string::npos);
  networkAddMineChunk(0, 0, 0, 0, 0);
  networkAddPilotKillStat(nullptr, 1);
  networkAddMissionScriptMessageChunk(1, 1);
  EXPECT(asserts == 1);
}

// 0x006038a0: a hit or refit on a roster place with no unit, or a part not found, calls through 0. The port skips it.
TEST(multiplayer_hits_on_targets_not_found) {
  Saved saved;
  MultiPlayer p;
  InMission mission(p, 0);
  countWorld();
  auto* mover = ::new N11Mover;
  p.roster[0] = mover;
  p.numMovers = 24;
  uint8_t body[0x40] = {0x1e, 0x10};
  body[8] = 4;
  putWord(body, 9, 4u << 2 | 0u << 12 | 7u << 17 | 2u << 20);              // roster place 0: a hit
  putWord(body, 13, 4u << 2 | 5u << 12 | 7u << 17 | 2u << 20);             // place 5, none there
  putWord(body, 17, 4u << 2 | 5u << 12 | 7u << 17 | 2u << 20 | 1u << 26);  // a refit at place 5
  putWord(body, 21, 1u | 4u << 2 | 3u << 15);                              // a part not found
  handleAppWeaponHitUpdate(2, body);
  EXPECT(mover->hits == 1 && refits == 0 && asserts == 0);
}

// 0x00603b20: a mine with no map, or on a tile past it, writes outside the map; a kill on a unit with no pilot
// counts through 0; a kill of class 7 counts past the pilot's seven tallies and radios the word after the table
// at 0x007890c0. The port marks no tile, and counts and radios nothing for either.
TEST(multiplayer_world_state_off_the_map_and_pilots) {
  Saved saved;
  MultiPlayer p;
  InMission mission(p, 0);
  countWorld();
  ScenarioMap* const mapBefore = GameMap;
  Team* const homeBefore = homeTeam;
  GameMap = nullptr;
  uint8_t body[0x40] = {0x1f, 0x10};
  body[8] = 1;
  putWord(body, 10, 0u | 3u << 4 | 3u << 14 | 5u << 24);  // a mine at cell (3, 3), exploding
  handleAppWorldStateUpdate(2, body);
  EXPECT(explosions == 1 && asserts == 0);
  ScenarioMap map;
  MapTile tiles[4] = {};
  map.map = tiles, map.height = 2, map.width = 2;
  GameMap = &map;
  putWord(body, 10, 0u | 3u << 4 | 30u << 14 | 1u << 24);  // tile row 10, past the map's 2
  handleAppWorldStateUpdate(2, body);
  putWord(body, 10, 0u | 3u << 4 | 3u << 14 | 1u << 24);  // tile (1, 1)
  handleAppWorldStateUpdate(2, body);
  EXPECT(tiles[0].word1 == 0 && tiles[1].word1 == 0 && tiles[2].word1 == 0 && tiles[3].word1 == 1u << 11);
  GameMap = mapBefore;
  auto* pilotless = ::new N11Mover;
  auto* piloted = ::new N11Mover;
  piloted->pilot = ::new MechWarrior;
  piloted->pilot->team = homeTeam = reinterpret_cast<Team*>(&map);
  p.roster[0] = pilotless, p.roster[1] = piloted;
  body[8] = 3;
  putWord(body, 10, 9u | 1u << 4 | 0u << 7);   // class 1 on place 0, no pilot
  putWord(body, 14, 9u | 7u << 4 | 1u << 7);   // class 7 on place 1
  putWord(body, 18, 9u | 6u << 4 | 1u << 7);   // class 6 on place 1
  handleAppWorldStateUpdate(2, body);
  EXPECT(piloted->pilot->killCount(6) == 1 && radios == 1 && asserts == 0);
  homeTeam = homeBefore;
}

// 0x00608160, 0x00608270: with no message buffer the original writes through 0; the port sends nothing (and
// sendWeaponHitUpdate's loop ends).
TEST(multiplayer_world_senders_without_buffer) {
  Saved saved;
  MultiPlayer p;
  network(p, {0, 1});
  p.messageBuffer = nullptr;
  p.numWeaponHitChunks = 3, p.numWorldStateChunks = 2;
  EXPECT(p.sendWeaponHitUpdate(0) == 0 && p.sendWorldStateUpdate(0) == 0 && asserts == 0);
  EXPECT(p.numWeaponHitChunks == 3 && p.numWorldStateChunks == 2);
}

// MC1-279 (N12): the receive path fuzzed. Every message kind, its body random or cut short (the rest of LinkUp's
// 0x200-byte buffer zeros, 0xff or random), reaches MultiPlayerApplicationCallback 0x006046a0 in a mission with a full
// roster and turrets, as server and as client; the world's calls are seams that do nothing. Nothing reads or writes
// past the buffer or the game's tables (under the address sanitizer, a read past our memory fails the run).
namespace {
class FuzzMover : public N10Mover {
 public:
  int32_t handleWeaponHit(_WeaponShotInfo*, int32_t) override { return 0; }
};
void quietWorld() {
  MultiPlayerHooks& h = multiPlayerHooks;
  h.terrainElevation = [](vector_3d&) { return 0.0f; };
  h.calcJumpGoals = [](vector_3d, int32_t count, vector_3d*, GameObject*) { return count; };
  h.groupHandleTacticalOrder = [](MoverGroup*, TacticalOrder, int32_t, vector_3d*, int32_t) { return 0; };
  h.callArtillery = [](int32_t, int32_t, vector_3d, int32_t, int32_t) {};
  h.setGroup = [](Commander*, int32_t, int32_t, GameObject**, int32_t) { return 0; };
  h.findObjectFromPart = [](int32_t) -> BaseObject* { return nullptr; };
  h.createExplosion = [](int32_t, vector_3d&, float, float) {};
  h.lightOnFire = [](GameObject*, float) {};
  h.handleMultiplayMessage = [](int32_t, int32_t) {};
  h.radioMessage = [](MechWarrior*, int32_t, int32_t) {};
  h.doRefit = [](Mover*, float, float&, int32_t) { return 0; };
  h.removeTimer = [](aObject*, int16_t) {};
  h.playBettySample = [](uint32_t) { return 0; };
  h.setUpSessionScreen = [] { return 0; };
  h.loadCampaign = [](const char*, const char*, int32_t, int32_t) { return 0; };
  h.setUpBriefingScreen = [](int32_t) { return 0; };
  h.initializeMultiplayer = [] {};
  h.deleteMultiPlayer = [](MultiPlayer*) {};
  h.sendChat = nullptr, h.sendPlayerSetup = nullptr, h.sendStartScenario = nullptr;
}
}  // namespace

TEST(multiplayer_receive_fuzz) {
  uint32_t seed = 0x2791;
  const auto next = [&seed] { return seed = seed * 1103515245u + 12345u, seed >> 16; };
  for (int32_t server : {1, 0}) {
    Saved saved;
    MultiPlayer p;
    InMission mission(p, server);
    quietWorld();
    MechWarrior pilot;
    FuzzMover* movers[24];
    for (int32_t i = 0; i < 24; i++) {
      movers[i] = ::new FuzzMover;
      movers[i]->pilot = (i & 1) ? &pilot : nullptr;
      p.roster[i] = movers[i];
    }
    p.numMovers = 24;
    N10Turret* turrets[16];
    for (int32_t i = 0; i < 16; i++) p.turretRoster[i] = turrets[i] = ::new N10Turret;
    p.numTurrets = 16;
    ObjectQueue* const listBefore = objectList;
    ScenarioMap* const mapBefore = GameMap;
    ObjectQueue queue;
    objectList = &queue;
    ScenarioMap map;
    MapTile tiles[4] = {};
    map.map = tiles, map.height = 2, map.width = 2;
    GameMap = &map;
    auto* message = new FIDPMessage(0, 0x200);
    for (int32_t round = 0; round < 300; round++) {
      for (uint32_t kind = 0; kind < 0x30; kind++) {
        uint8_t* body = message->buffer;
        const uint32_t length = next() % 0x201;
        const int32_t tail = int32_t(next() % 3);
        for (uint32_t i = 0; i < 0x200; i++)
          body[i] = i < length ? uint8_t(next()) : tail == 0 ? 0 : tail == 1 ? 0xff : uint8_t(next());
        const uint16_t word = uint16_t((next() & 0xfc00) | kind);
        std::memcpy(body, &word, 2);
        message->fromId = 1 + next() % 3;
        if (kind == 9 || kind == 6 || kind == 0xc) continue;  // the session's own: leave and server switch (N8's tests)
        MultiPlayerApplicationCallback(message, 0);
      }
    }
    delete message;
    objectList = listBefore, GameMap = mapBefore;
    p.numMovers = 0, p.numTurrets = 0;
  }
  EXPECT(true);
}
