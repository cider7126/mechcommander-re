// The original's L:\mcx\network\multplyr.cpp.
#include "network/multplyr.h"

#include <cstdio>
#include <cstring>
#include <filesystem>

#include "Lib/Inifile.h"
#include "Object/gvehicl.h"

#include "Lib/aError.h"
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
    if (multiPlayerHooks.handleAppPlayerCheckIn != nullptr)
      multiPlayerHooks.handleAppPlayerCheckIn(
          sessionLocalPlayerId(sessionManager), message);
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
      if (multiPlayerHooks.sendPlayerSetup)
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
      if (multiPlayerHooks.sendChat) multiPlayerHooks.sendChat(this, 0, text);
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
      if (multiPlayerHooks.sendChat) multiPlayerHooks.sendChat(this, 0, text);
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
        if (multiPlayerHooks.sendStartScenario)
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
    if (multiPlayerHooks.sendPlayerSetup)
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
