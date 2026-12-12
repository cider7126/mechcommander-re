// The original's L:\mcx\network\multplyr.cpp.
#include "network/multplyr.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include "Lib/Inifile.h"
#include "Object/gvehicl.h"

#include "Lib/File.h"
#include "Lib/aError.h"
#include "Object/mover.h"
#include "Sound/soundsys.h"
#include "abl/abldbug.h"
#include "LinkUp/linkup.h"
#include "Object/turret.h"
#include "Object/wchunk.h"
#include "gui/events.h"
#include "HonorB.h"
#include "Lib/Heap.h"
#include "LinkUp/dpgroup.h"
#include "LinkUp/dpmessage.h"
#include "LinkUp/dpplayer.h"
#include "LinkUp/session.h"
#include "LinkUp/sessionmanager.h"
#include "Object/warrior.h"
#include "gui/asystem.h"
#include "logistics/logdlg.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"

// MCX.EXE 2.99.7.2601 @ 0x00605f50 ?addWeaponHitChunk@MultiPlayer@@QAEJPAVWeaponHitChunk@@@Z (MultiPlayer::addWeaponHitChunk)
// FIX (A): docs/fixes.md (MultiPlayer::addWeaponHitChunk).
int32_t MultiPlayer::addWeaponHitChunk(WeaponHitChunk* chunk) {
  if (numWeaponHitChunks == MAX_WEAPON_HIT_CHUNKS) {
    Fatal(0, " MultiPlayer::addWeaponHitChunk--Too many weaponhit chunks ");
    return numWeaponHitChunks;
  }
  chunk->pack();
  WeaponHitChunk check;
  check.hitLocation = int8_t(0xff);
  check.data = chunk->data;
  check.unpack();
  if (chunk->equalTo(&check) == 0)
    Fatal(0, " MultiPlayer.addWeaponHitChunk: WeaponHit chunks don't match (save whchunk.dbg file) ");
  weaponHitChunks[numWeaponHitChunks] = chunk->data;
  ++numWeaponHitChunks;
  return numWeaponHitChunks;
}

// MCX.EXE 2.99.7.2601 @ 0x00605aa0 ?addToTurretRoster@MultiPlayer@@QAEXPAVTurret@@@Z (MultiPlayer::addToTurretRoster)
void MultiPlayer::addToTurretRoster(Turret* turret) {
  if (numTurrets == 0x40) {
    Fatal(0, " Too many turrets for multiplay ");
    return;  // FIX (A): Fatal returned (a test's): the original wrote the 65th past the roster (0x605acf)
  }
  turretRoster[numTurrets] = turret;
  turret->rosterIndex = numTurrets;
  numTurrets++;
}

// MCX.EXE 2.99.7.2601 @ 0x00606040 ?addWeaponHitChunk@MultiPlayer@@QAEJPAVGameObject@@PAU_WeaponShotInfo@@H@Z (MultiPlayer::addWeaponHitChunk)
int32_t MultiPlayer::addWeaponHitChunk(GameObject* target, _WeaponShotInfo* shot, int32_t refit) {
  WeaponHitChunk chunk;
  chunk.hitLocation = int8_t(0xff);
  chunk.build(target, shot, refit);
  return addWeaponHitChunk(&chunk);
}

bool inNetworkGame() { return events.MPlayer != nullptr; }

SessionManager* networkSessionManager() {
  return events.MPlayer != nullptr ? static_cast<SessionManager*>(static_cast<MultiPlayer*>(events.MPlayer)->sessionManager)
                                   : nullptr;
}
uint32_t sessionLocalPlayerId(void* sessionManager) {
  auto* manager = static_cast<SessionManager*>(sessionManager);
  return manager != nullptr && manager->localPlayer != nullptr ? manager->localPlayer->id : 0;
}
uint32_t networkLocalPlayerId() { return sessionLocalPlayerId(networkSessionManager()); }
FIDPPlayer* networkPlayer(uint32_t id) {
  SessionManager* manager = networkSessionManager();
  return manager != nullptr ? manager->GetPlayer(id) : nullptr;
}
FIDPPlayer* networkPlayerNumber(int32_t number) {
  SessionManager* manager = networkSessionManager();
  return manager != nullptr ? manager->GetPlayerNumber(number) : nullptr;
}

bool isNetworkServer() { return events.MPlayer != nullptr && static_cast<MultiPlayer*>(events.MPlayer)->isServer != 0; }

GameObject* networkRosterMover(int32_t index) {
  if (events.MPlayer == nullptr || index < 0 || index >= 24) return nullptr;
  return static_cast<MultiPlayer*>(events.MPlayer)->roster[index];
}

namespace {
MultiPlayer* player() { return static_cast<MultiPlayer*>(events.MPlayer); }
}  // namespace
int32_t networkRosterCount() { return player() != nullptr ? player()->numMovers : 0; }
int32_t networkTeamTarget() { return player() != nullptr ? player()->teamTarget : 0; }
int32_t networkLocalPlayer() { return player() != nullptr ? player()->localPlayer : 0; }
int32_t networkMissionHeld() { return player() != nullptr ? player()->held : 0; }
uint32_t networkResult() { return player() != nullptr ? player()->result : 0; }
GameObject* networkCommanderMover(int32_t commander, int32_t index) {
  const int64_t at = int64_t(commander) * 12 + index;  // 0x6c5fd9, 0x6c6014: +0xc4 + 4 * (commander * 12 + index)
  if (player() == nullptr || at < 0 || at >= NUM_NET_COMMANDERS * 12) return nullptr;  // FIX (A): past the table
  return (&player()->commanders[0][0])[at];
}

int32_t networkTeam() { return player() != nullptr ? player()->localTeam : 0; }
int32_t networkHomeTeamCount() {
  FLinkedList<uint32_t>* team = player() != nullptr ? player()->playersOnHomeTeam() : nullptr;
  return team != nullptr ? team->count : 0;
}
const char* networkLocalPlayerName() {
  SessionManager* manager = networkSessionManager();
  return manager != nullptr && manager->localPlayer != nullptr ? manager->localPlayer->shortName : "";
}

void sendWeaponHitChunk(GameObject* target, _WeaponShotInfo* shot, int32_t refit) {
  if (events.MPlayer != nullptr) static_cast<MultiPlayer*>(events.MPlayer)->addWeaponHitChunk(target, shot, refit);
}

// MCX.EXE 2.99.7.2601 @ 0x00601230 ?loadMultiplayerGameSystem@@YAJPAVFitIniFile@@@Z (loadMultiplayerGameSystem)
int32_t loadMultiplayerGameSystem(FitIniFile* gameSystemFile) {
  const int32_t result = gameSystemFile->seekBlock("Multiplayer");
  if (result != 0) return result;
  return gameSystemFile->readIdFloat("WarpFactor", WarpFactor);
}

MultiPlayerHooks multiPlayerHooks;

// MCX.EXE 2.99.7.2601 @ 0x006067d0 ?sendPlayerCheckIn@MultiPlayer@@QAEJXZ (MultiPlayer::sendPlayerCheckIn)
int32_t MultiPlayer::sendPlayerCheckIn() {
  uint8_t* const message = messageBuffer;
  if (message == nullptr) return 0;  // FIX (A): docs/fixes.md (MultiPlayer::sendPlayerCheckIn).
  for (int32_t k = 0; k < 6; k++) message[2 + k] = 0;
  uint16_t type = 0;
  type |= 0x1000;
  type &= 0xfc00;
  type |= 0xf;
  std::memcpy(message, &type, 2);
  message[8] = uint8_t(localPlayer);
  message[9] = uint8_t(localTeam);
  if (isServer != 0) {
    multiPlayerHooks.handleAppPlayerCheckIn(sessionLocalPlayerId(sessionManager), message);
  } else if (sessionManager != nullptr) {  // FIX (A): docs/fixes.md (MultiPlayer::sendPlayerCheckIn).
    static_cast<SessionManager*>(sessionManager)->SendMessageToServerGuaranteed(message, 10);
  }
  return 0;
}

int32_t BadSessionCounter = 0;    // 0x007a9e10
int32_t NumLANPlayers = 0;        // 0x007a9e14
int32_t scenarioPrepared = 0;     // 0x007a9e28
uint32_t LastConnectionType = 0;  // 0x007a9dd0
int32_t whackTimer = 0;           // 0x00808664

namespace {
SessionManager* managerOf(MultiPlayer* player) { return static_cast<SessionManager*>(player->sessionManager); }
MultiPlayer* mplayer() { return static_cast<MultiPlayer*>(events.MPlayer); }
}  // namespace

namespace {
uint8_t* newMessage(MultiPlayer* p, uint16_t kind) {
  uint8_t* const message = p->messageBuffer;
  if (message == nullptr) return nullptr;
  for (int32_t k = 0; k < 6; k++) message[2 + k] = 0;
  uint16_t type = 0;
  type |= 0x1000;
  type &= 0xfc00;
  type |= kind;
  std::memcpy(message, &type, 2);
  return message;
}
void put32(uint8_t* at, uint32_t value) { std::memcpy(at, &value, 4); }
uint32_t get32(const void* message, size_t offset) {
  uint32_t value;
  std::memcpy(&value, static_cast<const uint8_t*>(message) + offset, 4);
  return value;
}
int8_t get8(const void* message, size_t offset) { return int8_t(static_cast<const uint8_t*>(message)[offset]); }
aObject* sessionScreenOf() { return logFields.sessionScreen; }
}

void mpRemoveTimer(aObject* object, int16_t id) { application->RemoveTimer(object, id); }
int32_t mpPlayBettySample(uint32_t sample) { return soundSystem->playBettySample(sample); }
int32_t mpSetUpSessionScreen() { return static_cast<Logistics*>(globalLogPtr)->setUpSessionScreen(); }
int32_t mpLoadCampaign(const char* name, const char* ext, int32_t fromStart, int32_t keepPilots) {
  return static_cast<Logistics*>(globalLogPtr)->loadCampaign(name, ext, fromStart, keepPilots);
}
int32_t mpSetUpBriefingScreen(int32_t slide) { return static_cast<Logistics*>(globalLogPtr)->setUpBriefingScreen(slide); }

void mpSendChat(MultiPlayer* player, uint32_t to, const char* text) { player->sendChat(to, text); }
void mpSendPlayerSetup(MultiPlayer* player, uint32_t to, uint32_t server, uint32_t innerSphere, uint32_t clan, int32_t a,
                       int32_t b) {
  player->sendPlayerSetup(to, server, innerSphere, clan, uint32_t(a), uint32_t(b));
}
void mpSendStartScenario(MultiPlayer* player, uint32_t* ids, const char* text) { player->sendStartScenario(ids, text); }
void networkSendChat(uint32_t to, const char* text) { mplayer()->sendChat(to, text); }
void networkSendReadyForBattle() { mplayer()->sendReadyForBattle(); }
void networkSendEndScenario(uint32_t to, int32_t result) { mplayer()->sendEndScenario(to, result); }

uint32_t Networkframe = 0;       // 0x007ab214
uint32_t MP_Start_Time = 0;      // 0x007ab218
float nextPlayerUpdate = 0.0f;   // 0x007a9e5c

// MCX.EXE 2.99.7.2601 @ 0x00606690 ?sendChat@MultiPlayer@@QAEJKPAD@Z (MultiPlayer::sendChat)
int32_t MultiPlayer::sendChat(uint32_t to, const char* text) {
  if (sessionManager == nullptr) return -1;
  uint8_t* const message = newMessage(this, 0xd);
  if (message == nullptr) return 0;  // FIX (A): docs/fixes.md (MultiPlayer::sendPlayerCheckIn)
  std::strcpy(reinterpret_cast<char*>(message + 9), text);
  message[8] = uint8_t(to == 0);
  managerOf(this)->SendMessageToGroupGuaranteed(to, message, uint32_t(std::strlen(text) + 10));
  if (sendingToSelf != 0) {
    const uint32_t id = managerOf(this)->localPlayer->id;
    FIDPMessage self(id, 0x200);
    self.fromId = id;
    self.SetMessageBuffer(message, uint32_t(std::strlen(text) + 10));
    chatCallback(&self, nullptr);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006068b0 ?sendPlayerSetup@MultiPlayer@@QAEJKKKKKK@Z (MultiPlayer::sendPlayerSetup)
int32_t MultiPlayer::sendPlayerSetup(uint32_t to, uint32_t, uint32_t innerSphere, uint32_t clan, uint32_t, uint32_t) {
  uint8_t* const message = newMessage(this, 0x10);
  if (message == nullptr) return 0;  // FIX (A): docs/fixes.md (MultiPlayer::sendPlayerCheckIn)
  put32(message + 8, allPlayerGroup);
  put32(message + 0xc, clan);
  put32(message + 0x10, innerSphere);
  if (numPlayers() > 1) {
    if (to == 0)
      managerOf(this)->SendMessageToGroupGuaranteed(0, message, 0x14);
    else
      managerOf(this)->SendMessageToPlayerGuaranteed(to, message, 0x14, 1);
  }
  if (sendingToSelf != 0) handleAppPlayerSetup(managerOf(this)->localPlayer->id, messageBuffer);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006069c0 ?sendPlayerCheckInReceipt@MultiPlayer@@QAEJJ@Z (MultiPlayer::sendPlayerCheckInReceipt): never called; preserved.
int32_t MultiPlayer::sendPlayerCheckInReceipt(int32_t number) {
  uint8_t* const message = messageBuffer;
  Assert(isServer == 0, 0, nullptr);
  if (newMessage(this, 0x11) == nullptr) return 0;  // FIX (A): docs/fixes.md (MultiPlayer::sendPlayerCheckIn)
  put32(message + 8, uint32_t(number));
  managerOf(this)->SendMessageToServerGuaranteed(message, 0xc);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00606a70 ?sendStartPlanning@MultiPlayer@@QAEJXZ (MultiPlayer::sendStartPlanning)
int32_t MultiPlayer::sendStartPlanning() {
  uint8_t* const message = newMessage(this, 0x13);
  if (message == nullptr) return 0;  // FIX (A): docs/fixes.md (MultiPlayer::sendPlayerCheckIn)
  managerOf(this)->SendMessageToGroupGuaranteed(0, message, 8);
  if (sendingToSelf != 0) {
    handleAppStartPlanning(managerOf(this)->localPlayer->id, message);
    for (int32_t i = 0; i < 6; i++) checkedIn[i] = 0;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00606b60 ?sendReadyForBattle@MultiPlayer@@QAEJXZ (MultiPlayer::sendReadyForBattle)
int32_t MultiPlayer::sendReadyForBattle() {
  uint8_t* const message = newMessage(this, 0xf);
  if (message == nullptr) return 0;  // FIX (A): docs/fixes.md (MultiPlayer::sendPlayerCheckIn)
  uint16_t type;
  std::memcpy(&type, message, 2);
  type &= 0xfc00;
  type |= 0x24;
  std::memcpy(message, &type, 2);
  message[8] = uint8_t(localPlayer);
  message[9] = uint8_t(localTeam);
  managerOf(this)->SendMessageToGroupGuaranteed(0, message, 10);
  handleAppReadyForBattle(managerOf(this)->localPlayer->id, message);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00606c50 ?sendPrepareScenario@MultiPlayer@@QAEJXZ (MultiPlayer::sendPrepareScenario)
int32_t MultiPlayer::sendPrepareScenario() {
  uint8_t* const message = newMessage(this, 0x23);
  if (message == nullptr) return 0;  // FIX (A): docs/fixes.md (MultiPlayer::sendPlayerCheckIn)
  managerOf(this)->SendMessageToGroupGuaranteed(0, message, 8);
  if (isHost != 0) {
    for (int32_t i = 0; i < 6; i++) checkedIn[i] = 0;
    if (globalLogPtr != nullptr && multiPlayerHooks.handlePrepareScenarioMessage)
      multiPlayerHooks.handlePrepareScenarioMessage();
    scenarioPrepared = 1;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00606f70 ?sendStartScenario@MultiPlayer@@QAEJPAKPAD@Z (MultiPlayer::sendStartScenario)
int32_t MultiPlayer::sendStartScenario(const uint32_t* ids, const char* text) {
  uint8_t* const message = newMessage(this, 0x14);
  if (message == nullptr) return 0;  // FIX (A): docs/fixes.md (MultiPlayer::sendPlayerCheckIn)
  MultiPlayer* const global = mplayer();
  for (int32_t i = 0; i < global->numPlayers(); i++) std::memcpy(message + 8 + i * 4, &ids[i], 4);
  const int32_t movers = global->numMovers < 24 ? global->numMovers : 24;  // FIX (A): docs/fixes.md (sendStartScenario)
  for (int32_t i = 0; i < movers; i++) {
    GameObject* mover = global->roster[i];
    MechWarrior* pilot = mover != nullptr ? mover->getPilot() : nullptr;  // vtable +0x110
    Assert(pilot != nullptr, 0, " sendStartScenario: no pilot ");
    message[0x20 + i] = 0;
    if (pilot != nullptr && pilot->ejects != 0) message[0x20 + i] |= 1;  // FIX (A): docs/fixes.md (sendStartScenario)
  }
  std::strcpy(reinterpret_cast<char*>(message + 0x38), text);
  managerOf(this)->SendMessageToGroupGuaranteed(0, message, uint32_t(std::strlen(text) + 0x39));
  if (sendingToSelf != 0) handleAppStartScenario(managerOf(this)->localPlayer->id, messageBuffer);
  for (int32_t i = 0; i < 6; i++) checkedIn[i] = 0;
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00607150 ?sendEndScenario@MultiPlayer@@QAEJKJ@Z (MultiPlayer::sendEndScenario)
int32_t MultiPlayer::sendEndScenario(uint32_t, int32_t result) {
  uint8_t* const message = newMessage(this, 0x15);
  if (message == nullptr) return 0;  // FIX (A): docs/fixes.md (MultiPlayer::sendPlayerCheckIn)
  put32(message + 8, uint32_t(result));
  managerOf(this)->SendMessageToGroupGuaranteed(0, message, 0xc);
  if (sendingToSelf != 0) handleAppEndScenario(managerOf(this)->localPlayer->id, messageBuffer);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00608420 ?sendFile@MultiPlayer@@QAEJPAD0@Z (MultiPlayer::sendFile): never called; preserved.
int32_t MultiPlayer::sendFile(const char* folder, const char* fileName) {
  managerOf(this)->BroadcastFile(fileName, folder, MultiPlayerFileSentCallback);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00608450 ?sendFileInquiry@MultiPlayer@@QAEJPAD@Z (MultiPlayer::sendFileInquiry)
int32_t MultiPlayer::sendFileInquiry(const char* name) {
  uint8_t* const message = newMessage(this, 0x25);
  if (message == nullptr) return 0;  // FIX (A): docs/fixes.md (MultiPlayer::sendPlayerCheckIn)
  std::memcpy(message + 8, name, std::strlen(name) + 1);
  managerOf(this)->SendMessageToGroupGuaranteed(allPlayerGroup, message, uint32_t(std::strlen(name) + 9));
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00608610 ?updateServer@MultiPlayer@@QAEJXZ (MultiPlayer::updateServer): never called; preserved.
int32_t MultiPlayer::updateServer() {
  uint8_t* const message = messageBuffer;
  if (message == nullptr) return 0;  // FIX (A): docs/fixes.md (MultiPlayer::sendPlayerCheckIn)
  if (nextPlayerUpdate < events.scenarioTime) {
    uint16_t type = 0;
    type &= 0xfc00;
    type |= 0x22;
    std::memcpy(message, &type, 2);
    managerOf(this)->SendMessageToServer(message, 6);
    nextPlayerUpdate = float(double(nextPlayerUpdate) + 1.0);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00601df0 ?handleAppChat@@YAXPAVFIDPMessage@@PAX@Z (handleAppChat)
void handleAppChat(FIDPMessage* message, void*) {
  FIDPPlayer* from = managerOf(mplayer())->GetPlayer(message->fromId);
  if (from == nullptr) return;  // FIX (A): docs/fixes.md (handleAppChat)
  const int32_t length = message->dataSize > 9 ? int32_t(message->dataSize - 9) : 0;
  char text[256];
  // FIX (A): docs/fixes.md (handleAppChat)
  std::snprintf(text, sizeof text, "%s: %.*s", from->shortName, length, reinterpret_cast<const char*>(message->buffer + 9));
  if (ABLi_getDebugger() != nullptr) ABLi_getDebugger()->print(text);
}

// MCX.EXE 2.99.7.2601 @ 0x00601ea0 ?handleAppPlayerCheckIn@@YAXKPBX@Z (handleAppPlayerCheckIn)
void handleAppPlayerCheckIn(uint32_t from, const void* message) {
  if (globalLogPtr != nullptr && logFields.networkWindow != nullptr && multiPlayerHooks.setPlayerStatus)
    multiPlayerHooks.setPlayerStatus(logFields.networkWindow, from, 2);
  MultiPlayer* p = mplayer();
  if (p->isServer == 0) return;
  const int8_t number = get8(message, 8);
  Assert(number >= 0 && number <= 5, 0, "CHECKIN MESSAGE CRAPPED");
  if (number >= 0 && number <= 5) p->checkedIn[number] = int32_t(from);  // FIX (A): docs/fixes.md (handleAppPlayerCheckIn)
  if (p->allPlayersCheckedIn() != 0) {
    p->sendingToSelf = 1;
    p->sendStartScenario(reinterpret_cast<uint32_t*>(p->checkedIn), "");
    p->sendingToSelf = 0;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00601f90 ?handleAppPlayerSetup@@YAXKPBX@Z (handleAppPlayerSetup)
void handleAppPlayerSetup(uint32_t, const void* message) {
  MultiPlayer* p = mplayer();
  SessionManager* manager = managerOf(p);
  if (p->localPlayer == -1) p->localPlayer = manager->localPlayer->playerNumber;
  p->initUpdateFrequencies();
  p->hostId = manager->serverId;
  p->serverId = p->hostId;
  p->allPlayerGroup = get32(message, 8);
  p->clanGroup = get32(message, 0xc);
  p->innerSphereGroup = get32(message, 0x10);
  if (p->localTeam == 0) {
    manager->AddPlayerToGroup(p->innerSphereGroup, 0);
    p->teamTarget = int32_t(p->innerSphereGroup);
    p->enemyGroup = p->clanGroup;
  } else if (p->localTeam == 1) {
    manager->AddPlayerToGroup(p->clanGroup, 0);
    p->teamTarget = int32_t(p->clanGroup);
    p->enemyGroup = p->innerSphereGroup;
  }
  manager->AddPlayerToGroup(p->allPlayerGroup, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x006020f0 ?handleAppPlayerCheckInReceipt@@YAXKPBX@Z (handleAppPlayerCheckInReceipt)
void handleAppPlayerCheckInReceipt(uint32_t from, const void* message) {
  MultiPlayer* p = mplayer();
  const int32_t number = int32_t(get32(message, 8));
  Assert(number >= 0 && number <= 5, 0, nullptr);
  if (number >= 0 && number <= 5) p->checkedIn[number] = int32_t(from);  // FIX (A): docs/fixes.md (handleAppPlayerCheckIn)
  if (p->allPlayersCheckedIn() != 0) {
    p->sendingToSelf = 1;
    p->sendStartPlanning();
    p->sendingToSelf = 0;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00602190 ?handleAppStartPlanning@@YAXKPBX@Z (handleAppStartPlanning)
void handleAppStartPlanning(uint32_t, const void*) { mplayer()->inMission = 1; }

// MCX.EXE 2.99.7.2601 @ 0x006021b0 ?handleAppReadyForBattle@@YAXKPBX@Z (handleAppReadyForBattle)
void handleAppReadyForBattle(uint32_t from, const void* message) {
  if (globalLogPtr == nullptr) return;
  // FIX (A): docs/fixes.md (handleAppPlayerCheckIn)
  if (logFields.networkWindow != nullptr && multiPlayerHooks.setPlayerStatus)
    multiPlayerHooks.setPlayerStatus(logFields.networkWindow, from, 2);
  MultiPlayer* p = mplayer();
  if (p->isHost == 0) return;
  const int8_t number = get8(message, 8);
  Assert(number >= 0 && number <= 5, 0, "CHECKIN MESSAGE CRAPPED");
  if (number >= 0 && number <= 5) p->checkedIn[number] = int32_t(from);  // FIX (A): docs/fixes.md (handleAppPlayerCheckIn)
  if (p->allPlayersCheckedIn() != 0) p->sendPrepareScenario();
}

// MCX.EXE 2.99.7.2601 @ 0x00602260 ?handleAppJoinTeam@@YAXKPBX@Z (handleAppJoinTeam)
void handleAppJoinTeam(uint32_t, const void* message) {
  if (globalLogPtr == nullptr) return;  // FIX (A): docs/fixes.md (handleAppJoinTeam)
  if (sessionScreenOf() != nullptr && multiPlayerHooks.assignPlayer)
    multiPlayerHooks.assignPlayer(sessionScreenOf(), get32(message, 8), get8(message, 0xc), get8(message, 0xd), 0);
}

// MCX.EXE 2.99.7.2601 @ 0x006022b0 ?handleAppRPUpdate@@YAXKPBX@Z (handleAppRPUpdate)
void handleAppRPUpdate(uint32_t, const void* message) {
  if (globalLogPtr == nullptr) return;  // FIX (A): docs/fixes.md (handleAppJoinTeam)
  aObject* screen = sessionScreenOf();
  if (screen == nullptr) return;
  const int32_t points = int32_t(get32(message, 8));
  const uint32_t team = get32(message, 0xc);
  if (team == 1 && multiPlayerHooks.setTeam1RP) multiPlayerHooks.setTeam1RP(screen, points);
  if (team == 2 && multiPlayerHooks.setTeam2RP) multiPlayerHooks.setTeam2RP(screen, points);
  if (multiPlayerHooks.sessionScreenSlot40) multiPlayerHooks.sessionScreenSlot40(screen);
}

// MCX.EXE 2.99.7.2601 @ 0x00602330 ?handleAppTechbaseChange@@YAXKPBX@Z (handleAppTechbaseChange)
void handleAppTechbaseChange(uint32_t, const void* message) {
  if (globalLogPtr != nullptr && sessionScreenOf() != nullptr && multiPlayerHooks.setTeamTechBase)
    multiPlayerHooks.setTeamTechBase(sessionScreenOf(), get8(message, 8), get8(message, 0xc));
}

// MCX.EXE 2.99.7.2601 @ 0x00602380 ?handleAppSwitchScreen@@YAXKPBX@Z (handleAppSwitchScreen)
void handleAppSwitchScreen(uint32_t, const void* message) {
  if (get32(message, 8) != 1) return;
  if (globalLogPtr == nullptr) return;  // FIX (A): docs/fixes.md (handleAppJoinTeam)
  multiPlayerHooks.setUpSessionScreen();
}

// MCX.EXE 2.99.7.2601 @ 0x006023b0 ?handleAppStartScenario@@YAXKPBX@Z (handleAppStartScenario)
void handleAppStartScenario(uint32_t, const void* message) {
  MultiPlayer* p = mplayer();
  Scenario* scenario = events.scenario;
  for (int32_t i = 1; scenario != nullptr && i <= scenario->numParts; i++) {  // FIX (A): docs/fixes.md (handleAppStartScenario)
    FIDPPlayer* player = managerOf(p)->GetPlayerNumber(scenario->parts[i].commanderId);
    if (player == nullptr) continue;
    // FIX (A): docs/fixes.md (handleAppStartScenario)
    auto* mover = dynamic_cast<Mover*>(scenario->parts[i].object);
    if (mover == nullptr) continue;
    mover->field1d0 = int32_t(player->id);
    if (mover->netPlayerName != nullptr) std::strncpy(mover->netPlayerName, player->shortName, 0xff);
  }
  const int32_t movers = p->numMovers < 24 ? p->numMovers : 24;  // FIX (A): docs/fixes.md (sendStartScenario)
  for (int32_t i = 0; i < movers; i++) {
    MechWarrior* pilot = p->roster[i] != nullptr ? p->roster[i]->getPilot() : nullptr;  // vtable +0x110
    if (pilot == nullptr) continue;  // FIX (A): docs/fixes.md (sendStartScenario)
    pilot->ejects = (static_cast<const uint8_t*>(message)[0x20 + i] & 1) != 0 ? 1 : 0;
  }
  p->held = 1;
  scenarioPrepared = 0;
  if (ABLi_getDebugger() != nullptr) ABLi_getDebugger()->print(static_cast<const char*>(message) + 0x38);
}

// MCX.EXE 2.99.7.2601 @ 0x00602590 ?handleAppEndScenario@@YAXKPBX@Z (handleAppEndScenario)
void handleAppEndScenario(uint32_t, const void* message) { mplayer()->result = get32(message, 8); }

// MCX.EXE 2.99.7.2601 @ 0x00603f80 ?handleAppPlayerUpdate@@YAXKPBX@Z (handleAppPlayerUpdate)
void handleAppPlayerUpdate(uint32_t, const void*) {
  Assert(mplayer()->isServer != 0, 0, "Sending player update to non-server");
}

// MCX.EXE 2.99.7.2601 @ 0x00603fb0 ?getCheckSum@@YAKPAD@Z (getCheckSum)
uint32_t getCheckSum(const char* fileName) {
  File file;
  uint32_t sum = 0;
  if (file.open(fileName, READ, 0x32) != 0) return 0;
  const uint32_t length = file.getLength();
  auto* data = static_cast<uint8_t*>(std::malloc(length));
  if (data == nullptr) return 0;
  file.read(data, int32_t(length));
  std::memcpy(&sum, data, length < 4 ? length : 4);  // FIX (A): docs/fixes.md (getCheckSum)
  std::free(data);
  file.close();
  return sum;
}

// MCX.EXE 2.99.7.2601 @ 0x00604070 ?handleAppFileInquiry@@YAXKPBX@Z (handleAppFileInquiry)
void handleAppFileInquiry(uint32_t from, const void* message) {
  const char* name = static_cast<const char*>(message) + 8;
  const uint32_t sum = getCheckSum(name);
  MultiPlayer* p = mplayer();
  uint8_t* const reply = newMessage(p, 0x26);
  if (reply == nullptr) return;  // FIX (A): docs/fixes.md (MultiPlayer::sendPlayerCheckIn)
  put32(reply + 8, sum);
  std::memmove(reply + 0xc, name, std::strlen(name) + 1);
  managerOf(p)->SendMessageToPlayerGuaranteed(from, reply, uint32_t(std::strlen(reinterpret_cast<char*>(reply + 0xc)) + 0xd), 1);
}

// MCX.EXE 2.99.7.2601 @ 0x00604160 ?handleAppFileReport@@YAXKPBX@Z (handleAppFileReport)
void handleAppFileReport(uint32_t from, const void* message) {
  if (globalLogPtr == nullptr) return;  // FIX (A): docs/fixes.md (handleAppJoinTeam)
  if (sessionScreenOf() != nullptr && multiPlayerHooks.fileReport)
    multiPlayerHooks.fileReport(sessionScreenOf(), from, get32(message, 8) != 0 ? 1 : 0);
}

// MCX.EXE 2.99.7.2601 @ 0x006041c0 ?handleAppLoadMission@@YAXKPBX@Z (handleAppLoadMission)
void handleAppLoadMission(uint32_t, const void* message) {
  if (globalLogPtr == nullptr) return;  // FIX (A): docs/fixes.md (handleAppJoinTeam)
  if (sessionScreenOf() != nullptr && multiPlayerHooks.loadMission)
    multiPlayerHooks.loadMission(sessionScreenOf(), static_cast<const char*>(message) + 0xc);
}

// MCX.EXE 2.99.7.2601 @ 0x00604200 ?handleAppStart@@YAXKPBX@Z (handleAppStart)
void handleAppStart(uint32_t, const void* message) {
  if (globalLogPtr == nullptr) return;  // FIX (A): docs/fixes.md (handleAppJoinTeam)
  multiPlayerHooks.removeTimer(sessionScreenOf(), 0);
  managerOf(mplayer())->SendLatencyInfo();
  multiPlayerHooks.playBettySample(0x19);
  if (multiPlayerHooks.initializeMultiplayer) multiPlayerHooks.initializeMultiplayer();
  multiPlayerHooks.loadCampaign(static_cast<const char*>(message) + 0xc, ".MPK", 0, 0);
  multiPlayerHooks.setUpBriefingScreen(0);
}

// MCX.EXE 2.99.7.2601 @ 0x006105d0 ?TestMsgCallback@@YAXPAVFIDPMessage@@PAX@Z (TestMsgCallback)
void TestMsgCallback(FIDPMessage* message, uintptr_t) { managerOf(mplayer())->GetPlayer(message->fromId); }

// MCX.EXE 2.99.7.2601 @ 0x006105f0 ?SendAndReceiveTestMessages@@YAXXZ (SendAndReceiveTestMessages)
void SendAndReceiveTestMessages() {
  SessionManager* manager = managerOf(mplayer());
  uint8_t message[0x10] = {};  // ebp-0x14
  const uint16_t type = 0x1064;
  std::memcpy(message, &type, 2);
  manager->applicationCallback = TestMsgCallback;
  manager->applicationContext = 0;
  MP_Start_Time = linkUpMilliseconds();
  for (;;) {
    uint32_t start;
    do {
      linkUpMilliseconds();
      const int16_t key = multiPlayerHooks.asyncKeyState ? multiPlayerHooks.asyncKeyState(0x1b) : 0;
      Assert((~uint8_t(key) & 1) != 0, 0, "User exited");
      manager->ProcessMessages();
      for (uint32_t i = 0; i < 2; i++) {
        put32(message + 8, Networkframe);
        put32(message + 0xc, i);
        manager->SendMessageToGroupGuaranteed(0, message, 0x10);
      }
      Networkframe++;
      start = linkUpMilliseconds();
    } while (start + 0x32 <= linkUpMilliseconds());
    while (linkUpMilliseconds() < start + 0x32) {
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00604e40 ??2MultiPlayer@@SAPAXI@Z (MultiPlayer::operator new)
void* MultiPlayer::operator new(size_t size) {
  if (systemHeap == nullptr) return ::operator new(size);
  return heapObjectNew(systemHeap, size, 0x2458);
}

// MCX.EXE 2.99.7.2601 @ 0x00604e80 ??3MultiPlayer@@SAXPAX@Z (MultiPlayer::operator delete)
void MultiPlayer::operator delete(void* block) {
  if (systemHeap == nullptr) {
    ::operator delete(block);
    return;
  }
  heapObjectDelete(systemHeap, block);
}

void deleteMultiPlayer(MultiPlayer* player) {
  if (player == nullptr) return;
  if (multiPlayerHooks.deleteMultiPlayer) {
    multiPlayerHooks.deleteMultiPlayer(player);
    return;
  }
  player->destroy();
  delete player;
}

// MCX.EXE 2.99.7.2601 @ 0x00604ec0 ?init@MultiPlayer@@QAEXXZ (MultiPlayer::init)
void MultiPlayer::init() {
  if (globalLogPtr != nullptr) logFields.missionNumber = -1;  // +0x0c
  sessionManager = nullptr;
  messageBuffer = nullptr;
  BadSessionCounter = 0;
  chatCallback = multiPlayerHooks.handleAppChat;
  initStartupParameters();
  isMPlayerGame = 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00604f20 ?init@MultiPlayer@@QAEJJJJ@Z (MultiPlayer::init)
int32_t MultiPlayer::init(int32_t, int32_t, int32_t) {
  sessionManager = SessionManager::GetGlobalPointer(nullptr);
  if (sessionManager == nullptr) {
    InitLinkUpHeap();
    LinkUpGuid application;
    application.data1 = 0x09608800, application.data2 = 0x4815, application.data3 = 0x11d2;
    const uint8_t data4[8] = {0x92, 0xd2, 0x00, 0x60, 0x97, 0x3c, 0xfb, 0x2c};
    std::memcpy(application.data4, data4, 8);
    sessionManager = new SessionManager(application);
    Assert(sessionManager != nullptr, 0, "Error creating sessionManager");
  }
  char folder[0x100] = {};
  std::error_code error;  // FIX (A): docs/fixes.md (MultiPlayer::init): _getcwd 0x007783ff.
  std::strncpy(folder, std::filesystem::current_path(error).string().c_str(), 0xfe);
  SessionManager* manager = managerOf(this);
  manager->SetHomeDirectory(folder);
  manager->applicationCallback = MultiPlayerApplicationCallback;
  manager->applicationContext = 0;
  manager->systemCallback = MultiPlayerSystemCallback;
  manager->systemContext = 0;
  manager->fileCallback = MultiPlayerFileReceivedCallback;
  manager->fileContext = 0;
  if (messageBuffer != nullptr) systemHeap->free(messageBuffer);
  messageBuffer = static_cast<uint8_t*>(systemHeap->malloc(0x1400));
  Assert(messageBuffer != nullptr, 0, " MultiPlayer: no RAM for msgBuffer ");
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00605110 ?initUpdateFrequencies@MultiPlayer@@QAEXXZ (MultiPlayer::initUpdateFrequencies)
void MultiPlayer::initUpdateFrequencies() {
  FitIniFile prefs;
  moverUpdateFrequency = -1.0f;
  turretUpdateFrequency = -1.0f;
  worldStateUpdateFrequency = -1.0f;
  const int32_t opened = prefs.open("prefs.cfg", READ, 0x32);
  Assert(opened == 0, 0, "Could not open prefs.cfg");
  if (prefs.seekBlock("Multiplayer") == 0) {
    if (prefs.readIdFloat("MoverUpdateFrequency", moverUpdateFrequency) != 0) moverUpdateFrequency = -1.0f;
    if (prefs.readIdFloat("TurretUpdateFrequency", turretUpdateFrequency) != 0) turretUpdateFrequency = -1.0f;
    if (prefs.readIdFloat("WorldStateUpdateFrequency", worldStateUpdateFrequency) != 0)
      worldStateUpdateFrequency = -1.0f;
  }
  prefs.close();
  const int32_t connection = managerOf(this)->connectionType;
  const bool slow = (connection == 2 || connection == 1) && launchedFromLobby == 0;
  if (moverUpdateFrequency < 0.0f || 5.0f < moverUpdateFrequency) moverUpdateFrequency = slow ? 0.2f : 0.33f;
  if (worldStateUpdateFrequency < 0.0f || 5.0f < worldStateUpdateFrequency)
    worldStateUpdateFrequency = slow ? 0.33f : 0.75f;
  if (turretUpdateFrequency < 0.0f || 5.0f < turretUpdateFrequency) turretUpdateFrequency = slow ? 0.5f : 1.0f;
  MultiplayBroadcastFrequencies[0] = moverUpdateFrequency;
  MultiplayBroadcastFrequencies[1] = turretUpdateFrequency;
  MultiplayBroadcastFrequencies[2] = worldStateUpdateFrequency;
}

// MCX.EXE 2.99.7.2601 @ 0x006053f0 ?init@MultiPlayer@@UAEJPAVFitIniFile@@@Z (MultiPlayer::init)
int32_t MultiPlayer::init(FitIniFile* file) {
  int32_t result = file->readIdBoolean("Server", isServer);
  Assert(result == 0, 0, " could not find Multiplayer:Server ");
  if (launchedFromLobby == 0) {
    result = file->readIdLong("NumPlayers", NumLANPlayers);
    Assert(result == 0, 0, " could not find Multiplayer:NumPlayers ");
  }
  if (shell.startupPakFile == nullptr) {
    result = file->readIdLong("CheckInId", localPlayer);
    if (result != 0) localPlayer = isServer == 0 ? -1 : 0;
  } else {
    localPlayer = isServer == 0 ? -1 : 0;
  }
  result = file->readIdLong("HomeTeam", localTeam);
  Assert(result == 0, 0, " could not find Multiplayer:HomeTeam ");
  SessionManager* manager = managerOf(this);
  const uint32_t lobby = sessionManagerHooks.setupLobbyConnection(manager, nullptr, nullptr);
  if (lobby == 0) {
    isServer = int32_t(manager->isServer);
    if (isServer != 0) {
      // FIX (A): docs/fixes.md (MultiPlayer::init(FitIniFile*)).
      if (localPlayer >= 0 && localPlayer < 6) checkedIn[localPlayer] = int32_t(manager->localPlayer->id);
      manager->CreateGroup(&allPlayerGroup, "AllPlayerGroup", nullptr, 0, 0);
      manager->CreateGroup(&innerSphereGroup, "InnerSphereGroup", nullptr, 0, 0);
      manager->CreateGroup(&clanGroup, "ClanGroup", nullptr, 0, 0);
      result = file->readIdFloat("MoverUpdateFrequency", moverUpdateFrequency);
      Assert(result == 0, 0, " could not find Multiplayer:MoverUpdateFrequency ");
      result = file->readIdFloat("WorldStateUpdateFrequency", worldStateUpdateFrequency);
      Assert(result == 0, 0, " could not find Multiplayer:WorldStateUpdateFrequency ");
    }
  } else if (lobby == uint32_t(DPERR_NOTLOBBIED)) {
    if (isServer != 0) {
      result = file->readIdFloat("MoverUpdateFrequency", moverUpdateFrequency);
      Assert(result == 0, 0, " could not find Multiplayer:MoverUpdateFrequency ");
      result = file->readIdFloat("WorldStateUpdateFrequency", worldStateUpdateFrequency);
      Assert(result == 0, 0, " could not find Multiplayer:WorldStateUpdateFrequency ");
    }
    uint32_t protocol = 0;
    result = file->readIdULong("Protocol", protocol);
    Assert(result == 0, uint32_t(result), " could not find protocol in Multiplayer info file");
    result = file->readIdString("SessionName", sessionName, 0x4f);
    Assert(result == 0, uint32_t(result), " could not find Multiplayer:SessionName ");
    result = file->readIdString("PlayerName", playerName, 0x4f);
    Assert(result == 0, uint32_t(result), " could not find Multiplayer:PlayerName ");
    Assert(int(manager->connectionTypes & protocol), 0, "Connection protocol specified is invalid.");
    const int32_t connected = manager->SetCurrentConnection(int32_t(protocol));
    Assert(connected == 0, 0, "Could not connect!");
  }
  return int32_t(lobby);
}

// MCX.EXE 2.99.7.2601 @ 0x006057d0 ?numPlayers@MultiPlayer@@QAEJXZ (MultiPlayer::numPlayers)
int32_t MultiPlayer::numPlayers() {
  int32_t count = NumLANPlayers;
  if (launchedFromLobby != 0) count = managerOf(this)->GetPlayers(nullptr)->count;
  return count;
}

// MCX.EXE 2.99.7.2601 @ 0x00605810 ?setupLobbyGame@MultiPlayer@@QAEJXZ (MultiPlayer::setupLobbyGame)
uint32_t MultiPlayer::setupLobbyGame() {
  SessionManager* manager = managerOf(this);
  const uint32_t result =
      sessionManagerHooks.setupLobbyConnection(manager, ShowConnectStatus, DestroyConnectStatusWindow);
  if (result == 0) {
    isMPlayerGame = 1;
    isServer = int32_t(manager->isServer);
    isHost = isServer;
    if (manager->connectionType != 0x10) NumLANPlayers = manager->GetPlayers(nullptr)->count;
    if (isServer != 0) {
      manager->CreateGroup(&allPlayerGroup, "AllPlayerGroup", nullptr, 0, 0);
      manager->CreateGroup(&innerSphereGroup, "InnerSphereGroup", nullptr, 0, 0);
      manager->CreateGroup(&clanGroup, "ClanGroup", nullptr, 0, 0);
      sendingToSelf = 1;
      MultiPlayer* global = mplayer();
      multiPlayerHooks.sendPlayerSetup(this, 0, global->serverId, global->innerSphereGroup, global->clanGroup, 0, 0);
      sendingToSelf = 0;
    }
  }
  return result;
}

// MCX.EXE 2.99.7.2601 @ 0x006061d0 ?connectIPX@MultiPlayer@@QAEJXZ (MultiPlayer::connectIPX)
int32_t MultiPlayer::connectIPX() {
  if (sessionManager == nullptr) return -1;
  managerOf(this)->SetCurrentConnection(2);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00606200 ?connectInternet@MultiPlayer@@QAEJPAD@Z (MultiPlayer::connectInternet): never called;
// preserved.
int32_t MultiPlayer::connectInternet(const char* address) {
  if (sessionManager == nullptr) return -1;
  managerOf(this)->ConnectTCP(address);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00606230 ?createSession@MultiPlayer@@QAEJPAD0J@Z (MultiPlayer::createSession)
int32_t MultiPlayer::createSession(const char* name, const char* player, int32_t maxPlayers) {
  if (name == nullptr) name = sessionName;
  if (player == nullptr) player = playerName;
  if (sessionManager == nullptr) return -1;
  SessionManager* manager = managerOf(this);
  FIDPSession session;
  session.SetName(name);
  session.desc.dwMaxPlayers = uint32_t(maxPlayers);
  if (manager->HostSession(session, player) != 0) return -1;
  isServer = 1;
  isHost = 1;
  serverId = manager->localPlayer->id;
  hostId = serverId;
  manager->CreateGroup(&allPlayerGroup, "AllPlayerGroup", nullptr, 0, 0);
  manager->CreateGroup(&innerSphereGroup, "InnerSphereGroup", nullptr, 0, 0);
  manager->CreateGroup(&clanGroup, "ClanGroup", nullptr, 0, 0);
  if (localTeam == 0) {
    manager->AddPlayerToGroup(innerSphereGroup, 0);
    teamTarget = int32_t(innerSphereGroup);
    enemyGroup = clanGroup;
  } else if (localTeam == 1) {
    manager->AddPlayerToGroup(clanGroup, 0);
    teamTarget = int32_t(clanGroup);
    enemyGroup = innerSphereGroup;
  }
  if (localPlayer == -1) localPlayer = 0;
  initUpdateFrequencies();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006064a0 ?joinSession@MultiPlayer@@QAEJPAD0@Z (MultiPlayer::joinSession)
int32_t MultiPlayer::joinSession(const char* name, const char* player) {
  if (sessionManager == nullptr) return -1;
  if (name == nullptr) name = sessionName;
  if (player == nullptr) player = playerName;
  SessionManager* manager = managerOf(this);
  FLinkedList<FIDPSession>* sessions = manager->GetSessions();
  const int32_t count = sessions->count;
  if (count == 0) return -1;
  sessions->current = sessions->head;
  for (int32_t i = 0; i < count; ++i) {
    FIDPSession* session = sessions->ReadAndNext();
    if (std::strcmp(session->desc.lpszSessionNameA, name) == 0) {
      if (manager->JoinSession(&session->desc.guidInstance, player) != 0) return -2;
      serverId = manager->serverId;
      return 0;
    }
  }
  return -1;
}

// MCX.EXE 2.99.7.2601 @ 0x00606620 ?sendToHost@MultiPlayer@@QAEJPAVFIMessageHeader@@JH@Z (MultiPlayer::sendToHost): never
// called; preserved.
int32_t MultiPlayer::sendToHost(uint8_t* message, int32_t size, int32_t guaranteed) {
  if (sessionManager == nullptr) return -1;
  if (isHost != 0) return -2;
  if (guaranteed == 0)
    managerOf(this)->SendMessageA(hostId, message, size);
  else
    managerOf(this)->SendMessageToPlayerGuaranteed(hostId, message, size, 1);
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00606d30 ?setServer@MultiPlayer@@QAEXK@Z (MultiPlayer::setServer)
void MultiPlayer::setServer(uint32_t id) {
  serverId = id;
  const int32_t wasServer = isServer;
  SessionManager* manager = managerOf(this);
  if (manager->isServer == 0) {
    isServer = 0;
  } else {
    isServer = 1;
    if (wasServer == 0) {
      char format[0x100];
      char text[0x200];
      cLoadString(nullptr, 0x378, format, 0xfe);
      std::snprintf(text, sizeof text, format, manager->localPlayer->shortName);
      sendingToSelf = 1;
      multiPlayerHooks.sendChat(this, 0, text);
      sendingToSelf = 0;
      for (int32_t i = 0; i < 6; ++i) checkedIn[i] = 0;
    }
  }
  if (held != 0 && isServer != 0 && wasServer == 0) takeOverMovers();
}

// MCX.EXE 2.99.7.2601 @ 0x00608690 ?playersInSession@MultiPlayer@@QAEHXZ (MultiPlayer::playersInSession)
int32_t MultiPlayer::playersInSession() { return managerOf(this)->GetPlayers(nullptr)->count; }

// MCX.EXE 2.99.7.2601 @ 0x006086c0 ?playersOnHomeTeam@MultiPlayer@@QAEPAV?$FLinkedList@K@@XZ (MultiPlayer::playersOnHomeTeam)
FLinkedList<uint32_t>* MultiPlayer::playersOnHomeTeam() {
  FIDPGroup* group = managerOf(this)->GetGroup(uint32_t(teamTarget));
  return group != nullptr ? &group->players : nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00608700 ?playersOnEnemyTeam@MultiPlayer@@QAEPAV?$FLinkedList@K@@XZ (MultiPlayer::playersOnEnemyTeam)
FLinkedList<uint32_t>* MultiPlayer::playersOnEnemyTeam() {
  FIDPGroup* group = managerOf(this)->GetGroup(enemyGroup);
  return group != nullptr ? &group->players : nullptr;
}

// MCX.EXE 2.99.7.2601 @ 0x00608740 ?isMyTeammate@MultiPlayer@@QAEHK@Z (MultiPlayer::isMyTeammate)
int32_t MultiPlayer::isMyTeammate(uint32_t id) {
  FLinkedList<uint32_t>* team = playersOnHomeTeam();
  if (team == nullptr) return 0;
  for (FLink<uint32_t>* link = team->head; link != nullptr; link = link->next) {
    if (link->data == nullptr) break;
    if (*link->data == id) return 1;
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x006087f0 ?allPlayersCheckedIn@MultiPlayer@@QAEHXZ (MultiPlayer::allPlayersCheckedIn)
int32_t MultiPlayer::allPlayersCheckedIn() {
  FLinkedList<FIDPPlayer>* players = managerOf(this)->GetPlayers(nullptr);
  for (FLink<FIDPPlayer>* link = players->head; link != nullptr; link = link->next) {
    FIDPPlayer* player = link->data;
    if (player == nullptr) break;
    if (player->x5e4 != 0) {
      const int32_t number = player->playerNumber;
      Assert(number >= 0 && number <= 5, 0, "Invalid player number");
      if (number < 0 || number > 5) return 0;  // FIX (A): docs/fixes.md (MultiPlayer::allPlayersCheckedIn).
      if (checkedIn[number] == 0) return 0;
    }
  }
  return 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006088f0 ?switchServers@MultiPlayer@@QAEXXZ (MultiPlayer::switchServers)
void MultiPlayer::switchServers() {
  if (isServer == 0) return;
  SessionManager* manager = managerOf(this);
  manager->SwitchServers();
  serverId = manager->serverId;
  isServer = manager->isServer == 0 ? 0 : 1;
}

// MCX.EXE 2.99.7.2601 @ 0x00608960 ?playerLeftGame@MultiPlayer@@QAEXK@Z (MultiPlayer::playerLeftGame)
void MultiPlayer::playerLeftGame(uint32_t id) {
  SessionManager* manager = managerOf(this);
  int32_t teammate = 0;
  if (manager->connectionType != 0x10) --NumLANPlayers;
  if (events.EventsToMissionResultsScreen != 0) return;
  const int32_t wasServer = isServer;
  if (id == hostId) {
    hostId = manager->serverId;
    hostLeft = 1;
    isHost = int32_t(manager->isServer);
  }
  if (manager->isServer != 0) {
    isServer = 1;
    FIDPPlayer* leaving = manager->GetPlayer(id);
    if (leaving != nullptr) {
      char format[0x100];
      char suffix[0x100];
      char text[0x300];
      cLoadString(nullptr, 0x382, format, 0xfe);
      cLoadString(nullptr, 0x383, suffix, 0xfe);
      std::snprintf(text, sizeof text, format, leaving->shortName);
      if (wasServer == 0) std::strncat(text, suffix, sizeof text - std::strlen(text) - 1);
      sendingToSelf = 1;
      multiPlayerHooks.sendChat(this, 0, text);
      sendingToSelf = 0;
    }
  }
  if (id == serverId && inMission != 0 && scenarioPrepared != 0) sendPlayerCheckIn();
  serverId = manager->serverId;
  if (events.mission != nullptr) {  // FIX (A): docs/fixes.md (MultiPlayer::playerLeftGame).
    if (launchedFromLobby == 0) {
      if (numPlayers() < 2) events.mission->over = 1;
    } else if (numPlayers() == 2) {
      events.mission->over = 1;
    }
  }
  if (held == 0) {
    if (inMission == 0) {
      if (globalLogPtr == nullptr) return;  // FIX (A): docs/fixes.md (MultiPlayer::playerLeftGame).
      if (logFields.currentScreen == logFields.sessionScreen || logFields.currentScreen == logFields.fileScreenA) {
        char message[0x100];
        char text[0x200];
        cLoadString(nullptr, launchedFromLobby == 0 ? 0x35f : 0x365, message, 0xfe);
        FIDPPlayer* leaving = managerOf(mplayer())->GetPlayer(id);
        // FIX (A): docs/fixes.md (MultiPlayer::playerLeftGame).
        std::snprintf(text, sizeof text, "%s %s", leaving != nullptr ? leaving->shortName : "", message);
        ReusableDialog* dialog = logFields.reusableDialog;
        dialog->setText(text);
        dialog->setTwoButton(0);
        dialog->callbackRoutine = multiPlayerHooks.cancelBool;
        dialog->button1->callback()->setExec(nullptr);
        dialog->button1->setUpPicture("bh_okay.tga");
        dialog->button1->setDownPicture("bg_okay.tga");
        dialog->button1->disabled = 0;
        dialog->button1->draw();
        dialog->timeout = 15000;
        dialog->activate();
      }
    } else {
      if (globalLogPtr != nullptr) {
        for (int32_t i = 0; i < 6; ++i) {
          if (playerGroups[i][0] == id) {
            if (playerGroups[i][1] == uint32_t(teamTarget)) teammate = 1;
            break;
          }
        }
        if (multiPlayerHooks.handleLostPlayer) multiPlayerHooks.handleLostPlayer(id, teammate);
      }
      if (isServer != 0 && allPlayersCheckedIn() != 0 && scenarioPrepared != 0) {
        sendingToSelf = 1;
        multiPlayerHooks.sendStartScenario(this, reinterpret_cast<uint32_t*>(checkedIn), "");
        sendingToSelf = 0;
      }
    }
  } else if (isServer != 0 && wasServer == 0) {
    takeOverMovers();
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00606e97 (setServer) and 0x00608bee (playerLeftGame): the movers on the roster put under the
// server's AI.
void MultiPlayer::takeOverMovers() {
  for (int32_t i = 0; i < numMovers; ++i) {
    if (i >= 24) break;  // FIX (A): docs/fixes.md (networkRosterMover).
    GameObject* mover = roster[i];
    if (mover == nullptr) continue;
    const int32_t result = mover->setControl(2, uint32_t(-1), -1);
    if (result != 0) Fatal(uint32_t(result), " MPlayer.setServer: unable to set ai control for mover ");
    MechWarrior* pilot = mover->getPilot();
    if (pilot != nullptr) {
      pilot->clearCurTacOrder(0, 0);
      pilot->field1e3c[0] = 0;
    }
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00608fc0 ?leaveSession@MultiPlayer@@QAEXXZ (MultiPlayer::leaveSession)
void MultiPlayer::leaveSession() {
  managerOf(this)->LeaveSession();
  initStartupParameters();
}

namespace {
// 0x00608fe0 and 0x006091c0's shared tail: the rosters, the check-ins and the update counters cleared.
void clearGame(MultiPlayer* p) {
  for (int32_t i = 0; i < 6; ++i) {
    p->checkedIn[i] = 0;
    for (int32_t k = 0; k < 12; ++k) p->commanders[i][k] = nullptr;
  }
  p->inMission = 0;
  p->held = 0;
  scenarioPrepared = 0;
  p->result = 0;
  for (int32_t i = 0; i < 24; ++i) p->roster[i] = nullptr;
  for (int32_t i = 0; i < 6; ++i) p->playerGroups[i][0] = 0, p->playerGroups[i][1] = 0;
  p->x414 = 0;
  p->x41c = 0;
  p->x420 = 0;
  p->x428 = 0;
  p->x430 = 0;
  p->x42c = 0;
  p->numWeaponHitChunks = 0;
  p->x143c = 0;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00608fe0 ?resetForNewGame@MultiPlayer@@QAEXXZ (MultiPlayer::resetForNewGame): never called;
// preserved.
void MultiPlayer::resetForNewGame() {
  if (teamTarget != 0) managerOf(this)->RemovePlayerFromGroup(uint32_t(teamTarget), 0);
  teamTarget = 0;
  enemyGroup = 0;
  x28 = 0;
  numMovers = 0;
  numTurrets = 0;
  sendingToSelf = 0;
  hostLeft = 0;
  localTeam = -1;
  clearGame(this);
}

// MCX.EXE 2.99.7.2601 @ 0x006091c0 ?initStartupParameters@MultiPlayer@@QAEXXZ (MultiPlayer::initStartupParameters)
void MultiPlayer::initStartupParameters() {
  allPlayerGroup = 0;
  innerSphereGroup = 0;
  clanGroup = 0;
  serverId = 0;
  teamTarget = 0;
  enemyGroup = 0;
  hostId = 0;
  x28 = 0;
  numMovers = 0;
  numTurrets = 0;
  sendingToSelf = 0;
  hostLeft = 0;
  isHost = 0;
  isServer = 0;
  localPlayer = -1;
  NumLANPlayers = 1;
  localTeam = -1;
  sessionName[0] = 0;
  playerName[0] = 0;
  clearGame(this);
}

// MCX.EXE 2.99.7.2601 @ 0x00609400 ?destroy@MultiPlayer@@QAEXXZ (MultiPlayer::destroy)
void MultiPlayer::destroy() {
  if (sessionManager != nullptr) managerOf(this)->destroy();  // vtable +4
  DestroyLinkUpHeap();
  if (messageBuffer != nullptr) {
    systemHeap->free(messageBuffer);
    messageBuffer = nullptr;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00601070 ?ShowConnectStatus@@YAXXZ (ShowConnectStatus)
void ShowConnectStatus() {
  char text[0x100];
  cLoadString(nullptr, 0x354, text, 0xfe);
  if (globalLogPtr == nullptr) return;
  ReusableDialog* dialog = logFields.reusableDialog;
  dialog->setText(text);
  if (dialog->button1 != nullptr) dialog->button1->ShowGUIWindow(0);  // vtable +0xfc
  if (dialog->button2 != nullptr) dialog->button2->ShowGUIWindow(0);
  logFields.reusableDialog->callbackRoutine = nullptr;
  logFields.reusableDialog->activate();
  UpdateDisplay(0, 0, 0, 0, 0);
}

// MCX.EXE 2.99.7.2601 @ 0x00601190 ?DestroyConnectStatusWindow@@YAXXZ (DestroyConnectStatusWindow)
void DestroyConnectStatusWindow() {
  if (globalLogPtr == nullptr) return;
  logFields.reusableDialog->deactivate(0);
  ReusableDialog* dialog = logFields.reusableDialog;
  if (dialog->button1 != nullptr) dialog->button1->ShowGUIWindow(1);  // vtable +0xfc
  if (dialog->button2 != nullptr) dialog->button2->ShowGUIWindow(1);
  dialog->setTwoButton(1);
}

// MCX.EXE 2.99.7.2601 @ 0x00601cf0 ?handleSysCreatePlayer@@YAXPAX@Z (handleSysCreatePlayer)
void handleSysCreatePlayer(const void* message) {
  MultiPlayer* p = mplayer();
  if (managerOf(p)->connectionType != 0x10) ++NumLANPlayers;
  if (p->isServer != 0) {
    uint32_t id;
    std::memcpy(&id, static_cast<const uint8_t*>(message) + 8, 4);
    multiPlayerHooks.sendPlayerSetup(p, id, p->serverId, p->innerSphereGroup, p->clanGroup, 0, 0);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00601d70 ?handleSysAddPlayerToGroup@@YAXPAX@Z (handleSysAddPlayerToGroup)
void handleSysAddPlayerToGroup(const void* message) {
  MultiPlayer* p = mplayer();
  uint32_t group, id;
  std::memcpy(&group, static_cast<const uint8_t*>(message) + 4, 4);
  std::memcpy(&id, static_cast<const uint8_t*>(message) + 8, 4);
  FIDPPlayer* player = managerOf(p)->GetPlayer(id);
  if (player != nullptr && player->playerNumber > -1 && player->playerNumber < 6) {
    p->playerGroups[player->playerNumber][0] = id;
    p->playerGroups[player->playerNumber][1] = group;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00601e80 ?handleAppNewServer@@YAXKPBX@Z (handleAppNewServer)
void handleAppNewServer(uint32_t, const void* message) {
  uint32_t id;
  std::memcpy(&id, static_cast<const uint8_t*>(message) + 8, 4);
  mplayer()->setServer(id);
}

// MCX.EXE 2.99.7.2601 @ 0x00604280 ?LostConnectionDialogExit@@YAXXZ (LostConnectionDialogExit)
void LostConnectionDialogExit() {
  MultiPlayer* p = mplayer();
  if (launchedFromLobby != 0) {
    killTheGame();
    return;
  }
  if (p != nullptr) {
    deleteMultiPlayer(p);
    events.MPlayer = nullptr;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00604300 ?handleLocalPlayerRemoved@@YAXKPBX@Z (handleLocalPlayerRemoved)
void handleLocalPlayerRemoved(uint32_t, const void*) {
  MultiPlayer* p = mplayer();
  LastConnectionType = uint32_t(managerOf(p)->connectionType);
  if (scenarioPrepared == 0 && p->held == 0) {
    p->inMission = 0;
    if (logScreenHooks.destroyMultiplayer) logScreenHooks.destroyMultiplayer();
    if (globalLogPtr != nullptr) {  // FIX (A): docs/fixes.md (handleLocalPlayerRemoved).
      if (logFields.currentScreen != logFields.mainScreen) whackTimer = 1;
      logFields.currentScreen->ShowGUIWindow(0);  // vtable +0xfc
      logFields.currentScreen = logFields.mainScreen;
      logFields.screenState = 1;
      Logistics().showLogScreen(1, 1);
    }
    p->leaveSession();
  } else {
    p->held = 0;
    p->leaveSession();
    if (events.mission != nullptr) events.mission->EndScenario();  // FIX (A): docs/fixes.md (handleLocalPlayerRemoved).
  }
  if (globalLogPtr == nullptr) return;  // FIX (A): docs/fixes.md (handleLocalPlayerRemoved).
  char text[0x200];
  cLoadString(nullptr, 0x369, text, 0xfe);
  ReusableDialog* dialog = logFields.reusableDialog;
  dialog->setText(text);
  dialog->setTwoButton(0);
  dialog->callbackRoutine = nullptr;
  dialog->button1->callback()->setExec(LostConnectionDialogExit);
  dialog->button1->setUpPicture("bh_okay.tga");
  dialog->button1->setDownPicture("bg_okay.tga");
  dialog->button1->disabled = 0;
  dialog->button1->draw();
  dialog->activate();
}

// MCX.EXE 2.99.7.2601 @ 0x00604560 ?MultiPlayerSystemCallback@@YAXPAVFIDPMessage@@PAX@Z (MultiPlayerSystemCallback)
void MultiPlayerSystemCallback(FIDPMessage* message, uintptr_t) {
  const uint8_t* body = message->buffer;
  uint32_t type, word1, word2;
  std::memcpy(&type, body, 4);
  std::memcpy(&word1, body + 4, 4);
  switch (type) {
    case DPSYS_CREATEPLAYERORGROUP:
      if (word1 == 1) handleSysCreatePlayer(body);
      break;
    case DPSYS_DESTROYPLAYERORGROUP:
      std::memcpy(&word2, body + 8, 4);
      if (word1 == 1) mplayer()->playerLeftGame(word2);
      break;
    case DPSYS_ADDPLAYERTOGROUP:
      handleSysAddPlayerToGroup(body);
      break;
    case DPSYS_SESSIONLOST:
      if (events.scenario == nullptr || events.scenario->noise == 0) {
        handleLocalPlayerRemoved(message->fromId, nullptr);
      } else {
        ++BadSessionCounter;
        if (BadSessionCounter > 10) killTheGame();
      }
      break;
    default:
      break;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006046a0 ?MultiPlayerApplicationCallback@@YAXPAVFIDPMessage@@PAX@Z (MultiPlayerApplicationCallback)
void MultiPlayerApplicationCallback(FIDPMessage* message, uintptr_t) {
  const uint8_t* body = message->buffer;
  const uint32_t from = message->fromId;
  uint16_t kind;
  std::memcpy(&kind, body, 2);
  MultiPlayer* p = mplayer();
  auto call = [&](NetHandler handler) {
    if (handler) handler(from, body);
  };
  const MultiPlayerHooks& h = multiPlayerHooks;
  switch (kind & 0x3ff) {
    case 6: handleAppNewServer(from, body); break;
    case 9: handleLocalPlayerRemoved(from, body); break;
    case 0xc:
      if (managerOf(p)->ReadyToChooseServer() != 0) p->switchServers();
      break;
    case 0xd:
      if (p->chatCallback) p->chatCallback(message, nullptr);
      break;
    case 0xf: call(h.handleAppPlayerCheckIn); break;
    case 0x10: call(h.handleAppPlayerSetup); break;
    case 0x11: call(h.handleAppPlayerCheckInReceipt); break;
    case 0x13: call(h.handleAppStartPlanning); break;
    case 0x14: call(h.handleAppStartScenario); break;
    case 0x15: call(h.handleAppEndScenario); break;
    case 0x16: call(h.handleAppPlayerOrder); break;
    case 0x17: call(h.handleAppPlayerMoverGroup); break;
    case 0x18: call(h.handleAppPlayerArtillery); break;
    case 0x19: call(h.handleAppMoverUpdate); break;
    case 0x1a: call(h.handleAppTurretUpdate); break;
    case 0x1b: call(h.handleAppMoverWeaponFireUpdate); break;
    case 0x1c: call(h.handleAppTurretWeaponFireUpdate); break;
    case 0x1d: call(h.handleAppMoverCriticalHitUpdate); break;
    case 0x1e: call(h.handleAppWeaponHitUpdate); break;
    case 0x1f: call(h.handleAppWorldStateUpdate); break;
    case 0x20:
      if (globalLogPtr != nullptr) call(h.handleDeployForceMessage);
      break;
    case 0x21:
      if (globalLogPtr != nullptr) call(h.handleRemoveForceMessage);
      break;
    case 0x22: call(h.handleAppPlayerUpdate); break;
    case 0x23:
      for (int32_t i = 0; i < 6; ++i) p->checkedIn[i] = 0;
      if (globalLogPtr != nullptr && h.handlePrepareScenarioMessage) h.handlePrepareScenarioMessage();
      scenarioPrepared = 1;
      break;
    case 0x24: call(h.handleAppReadyForBattle); break;
    case 0x25: call(h.handleAppFileInquiry); break;
    case 0x26: call(h.handleAppFileReport); break;
    case 0x27: call(h.handleAppLoadMission); break;
    case 0x28: call(h.handleAppStart); break;
    case 0x29: call(h.handleAppJoinTeam); break;
    case 0x2a: call(h.handleAppSwitchScreen); break;
    case 0x2b: call(h.handleAppRPUpdate); break;
    case 0x2c: call(h.handleAppTechbaseChange); break;
    case 0x2d: {
      FIDPPlayer* player = managerOf(p)->GetPlayer(from);
      // FIX (A): docs/fixes.md (MultiPlayerApplicationCallback).
      const int32_t number = player != nullptr ? player->playerNumber : -1;
      Assert(number >= 0 && number <= 5, 0, "PNUM BAD");
      if (number < 0 || number > 5) break;  // FIX (A): docs/fixes.md (MultiPlayerApplicationCallback).
      p->sessionCheckedIn[number] = 1;
      if (globalLogPtr != nullptr && logFields.sessionScreen != nullptr && h.someoneCheckedIn) h.someoneCheckedIn();
      break;
    }
    default:
      break;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00604e20 ?MultiPlayerFileSentCallback@@YAXPADPAX@Z (MultiPlayerFileSentCallback)
void MultiPlayerFileSentCallback(const char*, uintptr_t) {}

// MCX.EXE 2.99.7.2601 @ 0x00604e30 ?MultiPlayerFileReceivedCallback@@YAXPADPAX@Z (MultiPlayerFileReceivedCallback)
void MultiPlayerFileReceivedCallback(const char*, uintptr_t) {}
