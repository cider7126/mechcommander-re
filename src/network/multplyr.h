#pragma once
// network\multplyr: the original's L:\mcx\network\multplyr.cpp.
#include <cstddef>
#include <cstdint>

#include "LinkUp/linkedlist.h"

#include "Lib/cvmath.h"

class FIDPMessage;
class GameObject;
class Mover;
class MoverGroup;
class TacticalOrder;
class WeaponHitChunk;
struct _WeaponShotInfo;

constexpr int32_t MAX_WEAPON_HIT_CHUNKS = 0x400;
constexpr int32_t MAX_WORLD_STATE_CHUNKS = 0x400;

constexpr int32_t NUM_NET_COMMANDERS = 11;  // 11 is an upper bound: the rows of 12 that fit from +0xc4 to +0x2e8 (0x6c5fd9); the asm has no count

class Turret;
class FitIniFile;
// MCX.EXE 2.99.7.2601 @ 0x00601230 ?loadMultiplayerGameSystem@@YAJPAVFitIniFile@@@Z (loadMultiplayerGameSystem)
int32_t loadMultiplayerGameSystem(FitIniFile* gameSystemFile);

// 0x1e bytes (0x00605b00's chunk, 0x00601280's block)
class WorldStateChunk {
 public:
  int8_t type = 0;           // +0x00
  int16_t row = -1;          // +0x01
  int16_t col = -1;          // +0x03
  int32_t partId = 0;        // +0x05
  int32_t block = 0;         // +0x09
  int32_t vertex = 0;        // +0x0d
  int8_t item = 0;           // +0x11
  int32_t param1 = 0;        // +0x12
  int32_t param2 = 0;        // +0x16
  uint32_t data = 0;         // +0x1a

  // MCX.EXE 2.99.7.2601 @ 0x00601280 ??2WorldStateChunk@@SAPAXI@Z (WorldStateChunk::operator new)
  static void* operator new(size_t size);
  // MCX.EXE 2.99.7.2601 @ 0x006012c0 ??3WorldStateChunk@@SAXPAX@Z (WorldStateChunk::operator delete)
  static void operator delete(void* block);
  // MCX.EXE 2.99.7.2601 @ 0x00601300 ?buildMine@WorldStateChunk@@QAEXJJJJJ@Z
  void buildMine(int32_t mineRow, int32_t mineCol, int32_t state, int32_t size, int32_t kind);
  // MCX.EXE 2.99.7.2601 @ 0x00601400 ?buildTerrainFire@WorldStateChunk@@QAEXPAVGameObject@@J@Z
  void buildTerrainFire(GameObject* object, int32_t seconds);
  // MCX.EXE 2.99.7.2601 @ 0x006014d0 ?buildArtillery@WorldStateChunk@@QAEXJJVvector_3d@@J@Z
  void buildArtillery(int32_t commanderId, int32_t strikeType, vector_3d position, int32_t seconds);
  // MCX.EXE 2.99.7.2601 @ 0x00601620 ?buildMissionScriptMessage@WorldStateChunk@@QAEXJJ@Z
  void buildMissionScriptMessage(int32_t code, int32_t param);
  // MCX.EXE 2.99.7.2601 @ 0x006016c0 ?buildPilotKillStat@WorldStateChunk@@QAEXJJ@Z
  void buildPilotKillStat(int32_t moverIndex, int32_t vehicleClass);
  // MCX.EXE 2.99.7.2601 @ 0x00601760 ?pack@WorldStateChunk@@QAEXXZ
  void pack();
  // MCX.EXE 2.99.7.2601 @ 0x00601a10 ?unpack@WorldStateChunk@@QAEXXZ
  void unpack();
  // MCX.EXE 2.99.7.2601 @ 0x00601c20 ?equalTo@WorldStateChunk@@QAEHPAV1@@Z
  int32_t equalTo(WorldStateChunk* chunk);
};
extern int32_t WorldStateChunkTally[10];  // 0x007a9e34

class MultiPlayer {
 public:
  // MCX.EXE 2.99.7.2601 @ 0x00604e40 ??2MultiPlayer@@SAPAXI@Z (MultiPlayer::operator new)
  static void* operator new(size_t size);
  // MCX.EXE 2.99.7.2601 @ 0x00604e80 ??3MultiPlayer@@SAXPAX@Z (MultiPlayer::operator delete)
  static void operator delete(void* block);
  virtual ~MultiPlayer() = default;
  // MCX.EXE 2.99.7.2601 @ 0x006053f0 ?init@MultiPlayer@@UAEJPAVFitIniFile@@@Z (vtable 0x0077a3c8 slot 0)
  virtual int32_t init(FitIniFile* file);

  void* sessionManager = nullptr;                // +0x04 the SessionManager (0x72f7b0)
  uint8_t* messageBuffer = nullptr;               // +0x08 (0x6067dc)
  uint32_t allPlayerGroup = 0;                    // +0x0c
  uint32_t innerSphereGroup = 0;                  // +0x10
  uint32_t clanGroup = 0;                         // +0x14
  int32_t teamTarget = 0;                         // +0x18 the home team's group, where a team chat goes (0x618358)
  uint32_t enemyGroup = 0;                        // +0x1c
  uint32_t serverId = 0;                          // +0x20 (CallStrike 0x6d2b05)
  uint32_t hostId = 0;                            // +0x24 (0x601ff8)
  int32_t numLocalMovers = 0;                     // +0x28 (0x605960)
  int32_t numMovers = 0;                          // +0x2c the movers on the roster (0x662d55, 0x6643ec, 0x685584)
  int32_t numTurrets = 0;                         // +0x30 the turrets on the roster (0x605aa0)
  Mover* localMovers[12] = {};                    // +0x34 this machine's movers (0x605960, 0x73651b)
  GameObject* roster[24] = {};                    // +0x64 the movers by roster index (0x609101, 0x6059cc)
  GameObject* commanders[6][12] = {};             // +0xc4 each commander's movers (0x6c5fd9, 0x6c6014); rows 6 to 10: commanderSlot
  Turret* turretRoster[0x40] = {};                // +0x1e4 the turrets by roster index (0x605aa0)
  int32_t sendingToSelf = 0;                      // +0x2e4 (0x601f51)
  int32_t isServer = 0;                           // +0x2e8 this machine is the server
  int32_t isHost = 0;                             // +0x2ec (0x6021e3)
  int32_t hostLeft = 0;                           // +0x2f0 (0x6089f6)
  int32_t localPlayer = 0;                        // +0x2f4 this machine's commander (0x7377e3)
  int32_t localTeam = 0;                          // +0x2f8 0 the Inner Sphere, 1 the Clans (0x731518)
  char sessionName[0x50] = {};                    // +0x2fc
  char playerName[0x50] = {};                     // +0x34c
  int32_t checkedIn[6] = {};                      // +0x39c (0x736711)
  int32_t sessionCheckedIn[6] = {};               // +0x3b4 (0x604d29)
  int32_t inMission = 0;                          // +0x3cc (0x602198)
  int32_t held = 0;                               // +0x3d0 the mission is held (0x7368b6)
  uint32_t result = 0;                            // +0x3d4 the server's result (0x7369d8)
  uint32_t playerGroups[6][2] = {};               // +0x3d8 each player number's id and group (0x601dca)
  void (*chatCallback)(FIDPMessage* message, void* data) = nullptr;  // +0x408 (0x7366ca)
  float nextMoverUpdate = 0.0f;                   // +0x414 (0x608575)
  float moverUpdateFrequency = 0.0f;              // +0x418
  uint16_t moverUpdateNumber = 0;                 // +0x41c (0x60787a, 0x6032bc)
  float nextTurretUpdate = 0.0f;                  // +0x420 (0x6085a8)
  float turretUpdateFrequency = 0.0f;             // +0x424
  uint16_t turretUpdateNumber = 0;                // +0x428 (0x607a6b, 0x60348c)
  uint32_t x42c = 0;                              // +0x42c
  float nextWorldStateUpdate = 0.0f;              // +0x430 (0x608527)
  float worldStateUpdateFrequency = 0.0f;         // +0x434
  int32_t numWeaponHitChunks = 0;                 // +0x438
  uint32_t weaponHitChunks[MAX_WEAPON_HIT_CHUNKS] = {};  // +0x43c
  int32_t numWorldStateChunks = 0;                // +0x143c
  uint32_t worldStateChunks[MAX_WORLD_STATE_CHUNKS] = {};  // +0x1440

  // MCX.EXE 2.99.7.2601 @ 0x00604ec0 ?init@MultiPlayer@@QAEXXZ
  void init();
  // MCX.EXE 2.99.7.2601 @ 0x00604f20 ?init@MultiPlayer@@QAEJJJJ@Z
  int32_t init(int32_t a, int32_t b, int32_t c);
  // MCX.EXE 2.99.7.2601 @ 0x00605110 ?initUpdateFrequencies@MultiPlayer@@QAEXXZ
  void initUpdateFrequencies();
  // MCX.EXE 2.99.7.2601 @ 0x006057d0 ?numPlayers@MultiPlayer@@QAEJXZ
  int32_t numPlayers();
  // MCX.EXE 2.99.7.2601 @ 0x00605810 ?setupLobbyGame@MultiPlayer@@QAEJXZ
  uint32_t setupLobbyGame();
  // +0xc4 + 4 * at (0x605a51, 0x6c5fd9), at 0 to NUM_NET_COMMANDERS * 12 - 1: from 72, turretRoster's places (+0x1e4)
  GameObject*& commanderSlot(int32_t at);
  // MCX.EXE 2.99.7.2601 @ 0x00605960 ?addToLocalMovers@MultiPlayer@@QAEXPAVMover@@@Z
  void addToLocalMovers(Mover* mover);
  // MCX.EXE 2.99.7.2601 @ 0x006059c0 ?addToMoverRoster@MultiPlayer@@QAEXPAVMover@@@Z
  void addToMoverRoster(Mover* mover);
  // MCX.EXE 2.99.7.2601 @ 0x00605a20 ?addToPlayerMoverRoster@MultiPlayer@@QAEXJPAVMover@@@Z
  void addToPlayerMoverRoster(int32_t player, Mover* mover);
  // MCX.EXE 2.99.7.2601 @ 0x00605aa0 ?addToTurretRoster@MultiPlayer@@QAEXPAVTurret@@@Z
  void addToTurretRoster(Turret* turret);
  // MCX.EXE 2.99.7.2601 @ 0x006065e0 ?processReceiveList@MultiPlayer@@QAEJXZ
  int32_t processReceiveList();
  // MCX.EXE 2.99.7.2601 @ 0x00607220 ?sendPlayerOrder@MultiPlayer@@QAEJKPAVTacticalOrder@@HJPAJJPAPAVMoverGroup@@H@Z
  int32_t sendPlayerOrder(uint32_t from, TacticalOrder* order, int32_t sort, int32_t numParts, int32_t* parts,
                          int32_t numGroups, MoverGroup** groups, int32_t jump);
  // MCX.EXE 2.99.7.2601 @ 0x00607550 ?sendPlayerMoverGroup@MultiPlayer@@QAEJKJJPAPAVMover@@J@Z
  int32_t sendPlayerMoverGroup(uint32_t to, int32_t group, int32_t count, GameObject** movers, int32_t point);
  // MCX.EXE 2.99.7.2601 @ 0x006076b0 ?sendPlayerArtillery@MultiPlayer@@QAEJKJVvector_3d@@J@Z
  int32_t sendPlayerArtillery(uint32_t to, int32_t kind, vector_3d position, int32_t seconds);
  // MCX.EXE 2.99.7.2601 @ 0x00607840 ?sendMoverUpdate@MultiPlayer@@QAEJK@Z
  int32_t sendMoverUpdate(uint32_t to);
  // MCX.EXE 2.99.7.2601 @ 0x00607a30 ?sendTurretUpdate@MultiPlayer@@QAEJK@Z
  int32_t sendTurretUpdate(uint32_t to);
  // MCX.EXE 2.99.7.2601 @ 0x00607c00 ?sendMoverWeaponFireUpdate@MultiPlayer@@QAEJK@Z
  int32_t sendMoverWeaponFireUpdate(uint32_t to);
  // MCX.EXE 2.99.7.2601 @ 0x00607d90 ?sendTurretWeaponFireUpdate@MultiPlayer@@QAEJK@Z
  int32_t sendTurretWeaponFireUpdate(uint32_t to);
  // MCX.EXE 2.99.7.2601 @ 0x00607f70 ?sendMoverCriticalHitUpdate@MultiPlayer@@QAEJK@Z
  int32_t sendMoverCriticalHitUpdate(uint32_t to);
  // MCX.EXE 2.99.7.2601 @ 0x00608510 ?updateClients@MultiPlayer@@QAEJXZ
  int32_t updateClients();
  // MCX.EXE 2.99.7.2601 @ 0x00605f50 ?addWeaponHitChunk@MultiPlayer@@QAEJPAVWeaponHitChunk@@@Z
  int32_t addWeaponHitChunk(WeaponHitChunk* chunk);
  // MCX.EXE 2.99.7.2601 @ 0x00606040 ?addWeaponHitChunk@MultiPlayer@@QAEJPAVGameObject@@PAU_WeaponShotInfo@@H@Z
  int32_t addWeaponHitChunk(GameObject* target, _WeaponShotInfo* shot, int32_t refit);
  // MCX.EXE 2.99.7.2601 @ 0x00605b00 ?addWorldStateChunk@MultiPlayer@@QAEJPAVWorldStateChunk@@@Z
  int32_t addWorldStateChunk(WorldStateChunk* chunk);
  // MCX.EXE 2.99.7.2601 @ 0x00605c10 ?addMissionScriptMessageChunk@MultiPlayer@@QAEJJJ@Z
  int32_t addMissionScriptMessageChunk(int32_t code, int32_t param);
  // MCX.EXE 2.99.7.2601 @ 0x00605c80 ?addArtilleryChunk@MultiPlayer@@QAEJJJVvector_3d@@J@Z
  int32_t addArtilleryChunk(int32_t commanderId, int32_t strikeType, vector_3d position, int32_t seconds);
  // MCX.EXE 2.99.7.2601 @ 0x00605d10 ?addMineChunk@MultiPlayer@@QAEJJJJJJ@Z
  int32_t addMineChunk(int32_t mineRow, int32_t mineCol, int32_t state, int32_t size, int32_t kind);
  // MCX.EXE 2.99.7.2601 @ 0x00605d90 ?addLightOnFireChunk@MultiPlayer@@QAEJPAVGameObject@@J@Z
  int32_t addLightOnFireChunk(GameObject* object, int32_t seconds);
  // MCX.EXE 2.99.7.2601 @ 0x00605e70 ?addPilotKillStat@MultiPlayer@@QAEJPAVMover@@J@Z
  int32_t addPilotKillStat(Mover* vehicle, int32_t vehicleClass);
  // MCX.EXE 2.99.7.2601 @ 0x00605ef0 ?grabWorldStateChunks@MultiPlayer@@QAEJPAK@Z
  int32_t grabWorldStateChunks(uint32_t* chunks);
  // MCX.EXE 2.99.7.2601 @ 0x00606100 ?grabWeaponHitChunks@MultiPlayer@@QAEXPAKJ@Z
  void grabWeaponHitChunks(uint32_t* chunks, int32_t count);
  // MCX.EXE 2.99.7.2601 @ 0x00608160 ?sendWeaponHitUpdate@MultiPlayer@@QAEJK@Z
  int32_t sendWeaponHitUpdate(uint32_t to);
  // MCX.EXE 2.99.7.2601 @ 0x00608270 ?sendWorldStateUpdate@MultiPlayer@@QAEJK@Z
  int32_t sendWorldStateUpdate(uint32_t to);
  // MCX.EXE 2.99.7.2601 @ 0x006061d0 ?connectIPX@MultiPlayer@@QAEJXZ
  int32_t connectIPX();
  // MCX.EXE 2.99.7.2601 @ 0x00606200 ?connectInternet@MultiPlayer@@QAEJPAD@Z
  int32_t connectInternet(const char* address);
  // MCX.EXE 2.99.7.2601 @ 0x00606230 ?createSession@MultiPlayer@@QAEJPAD0J@Z
  int32_t createSession(const char* name, const char* player, int32_t maxPlayers);
  // MCX.EXE 2.99.7.2601 @ 0x006064a0 ?joinSession@MultiPlayer@@QAEJPAD0@Z
  int32_t joinSession(const char* name, const char* player);
  // MCX.EXE 2.99.7.2601 @ 0x00606620 ?sendToHost@MultiPlayer@@QAEJPAVFIMessageHeader@@JH@Z
  int32_t sendToHost(uint8_t* message, int32_t size, int32_t guaranteed);
  // MCX.EXE 2.99.7.2601 @ 0x00606690 ?sendChat@MultiPlayer@@QAEJKPAD@Z
  int32_t sendChat(uint32_t to, const char* text);
  // MCX.EXE 2.99.7.2601 @ 0x006067d0 ?sendPlayerCheckIn@MultiPlayer@@QAEJXZ
  int32_t sendPlayerCheckIn();
  // MCX.EXE 2.99.7.2601 @ 0x006068b0 ?sendPlayerSetup@MultiPlayer@@QAEJKKKKKK@Z
  int32_t sendPlayerSetup(uint32_t to, uint32_t server, uint32_t innerSphere, uint32_t clan, uint32_t a, uint32_t b);
  // MCX.EXE 2.99.7.2601 @ 0x006069c0 ?sendPlayerCheckInReceipt@MultiPlayer@@QAEJJ@Z: never called; preserved.
  int32_t sendPlayerCheckInReceipt(int32_t number);
  // MCX.EXE 2.99.7.2601 @ 0x00606a70 ?sendStartPlanning@MultiPlayer@@QAEJXZ
  int32_t sendStartPlanning();
  // MCX.EXE 2.99.7.2601 @ 0x00606b60 ?sendReadyForBattle@MultiPlayer@@QAEJXZ
  int32_t sendReadyForBattle();
  // MCX.EXE 2.99.7.2601 @ 0x00606c50 ?sendPrepareScenario@MultiPlayer@@QAEJXZ
  int32_t sendPrepareScenario();
  // MCX.EXE 2.99.7.2601 @ 0x00606f70 ?sendStartScenario@MultiPlayer@@QAEJPAKPAD@Z
  int32_t sendStartScenario(const uint32_t* ids, const char* text);
  // MCX.EXE 2.99.7.2601 @ 0x00607150 ?sendEndScenario@MultiPlayer@@QAEJKJ@Z
  int32_t sendEndScenario(uint32_t to, int32_t result);
  // MCX.EXE 2.99.7.2601 @ 0x00608420 ?sendFile@MultiPlayer@@QAEJPAD0@Z: never called; preserved.
  int32_t sendFile(const char* folder, const char* fileName);
  // MCX.EXE 2.99.7.2601 @ 0x00608450 ?sendFileInquiry@MultiPlayer@@QAEJPAD@Z
  int32_t sendFileInquiry(const char* name);
  // MCX.EXE 2.99.7.2601 @ 0x00608610 ?updateServer@MultiPlayer@@QAEJXZ: never called; preserved.
  int32_t updateServer();
  // MCX.EXE 2.99.7.2601 @ 0x00606d30 ?setServer@MultiPlayer@@QAEXK@Z
  void setServer(uint32_t id);
  // MCX.EXE 2.99.7.2601 @ 0x00608690 ?playersInSession@MultiPlayer@@QAEHXZ
  int32_t playersInSession();
  // MCX.EXE 2.99.7.2601 @ 0x006086c0 ?playersOnHomeTeam@MultiPlayer@@QAEPAV?$FLinkedList@K@@XZ
  FLinkedList<uint32_t>* playersOnHomeTeam();
  // MCX.EXE 2.99.7.2601 @ 0x00608700 ?playersOnEnemyTeam@MultiPlayer@@QAEPAV?$FLinkedList@K@@XZ
  FLinkedList<uint32_t>* playersOnEnemyTeam();
  // MCX.EXE 2.99.7.2601 @ 0x00608740 ?isMyTeammate@MultiPlayer@@QAEHK@Z
  int32_t isMyTeammate(uint32_t id);
  // MCX.EXE 2.99.7.2601 @ 0x006087f0 ?allPlayersCheckedIn@MultiPlayer@@QAEHXZ
  int32_t allPlayersCheckedIn();
  // MCX.EXE 2.99.7.2601 @ 0x006088f0 ?switchServers@MultiPlayer@@QAEXXZ
  void switchServers();
  // MCX.EXE 2.99.7.2601 @ 0x00608960 ?playerLeftGame@MultiPlayer@@QAEXK@Z
  void playerLeftGame(uint32_t id);
  // MCX.EXE 2.99.7.2601 @ 0x00608fc0 ?leaveSession@MultiPlayer@@QAEXXZ
  void leaveSession();
  // MCX.EXE 2.99.7.2601 @ 0x00608fe0 ?resetForNewGame@MultiPlayer@@QAEXXZ: never called; preserved.
  void resetForNewGame();
  // MCX.EXE 2.99.7.2601 @ 0x006091c0 ?initStartupParameters@MultiPlayer@@QAEXXZ
  void initStartupParameters();
  // MCX.EXE 2.99.7.2601 @ 0x00609400 ?destroy@MultiPlayer@@QAEXXZ
  void destroy();
  // MCX.EXE 2.99.7.2601 @ 0x00606e97 (setServer) and 0x00608bee (playerLeftGame)
  void takeOverMovers();
};

// The original's delete of MPlayer at each of its callers (0x6042bf, 0x613bf9, 0x6f1afe, 0x72c099, 0x758d63, 0x75a0e4,
// 0x75a7cc): the vtable set, destroy, operator delete.
void deleteMultiPlayer(MultiPlayer* player);

extern int32_t BadSessionCounter;  // 0x007a9e10
extern int32_t NumLANPlayers;      // 0x007a9e14
extern int32_t scenarioPrepared;   // 0x007a9e28
extern uint32_t LastConnectionType;  // 0x007a9dd0
extern int32_t whackTimer;           // 0x00808664

// MCX.EXE 2.99.7.2601 @ 0x00601070 ?ShowConnectStatus@@YAXXZ (ShowConnectStatus)
void ShowConnectStatus();
// MCX.EXE 2.99.7.2601 @ 0x00601190 ?DestroyConnectStatusWindow@@YAXXZ (DestroyConnectStatusWindow)
void DestroyConnectStatusWindow();
// MCX.EXE 2.99.7.2601 @ 0x00601cf0 ?handleSysCreatePlayer@@YAXPAX@Z (handleSysCreatePlayer)
void handleSysCreatePlayer(const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00601d70 ?handleSysAddPlayerToGroup@@YAXPAX@Z (handleSysAddPlayerToGroup)
void handleSysAddPlayerToGroup(const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00601e80 ?handleAppNewServer@@YAXKPBX@Z (handleAppNewServer)
void handleAppNewServer(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00604280 ?LostConnectionDialogExit@@YAXXZ (LostConnectionDialogExit)
void LostConnectionDialogExit();
// MCX.EXE 2.99.7.2601 @ 0x00604300 ?handleLocalPlayerRemoved@@YAXKPBX@Z (handleLocalPlayerRemoved)
void handleLocalPlayerRemoved(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00604560 ?MultiPlayerSystemCallback@@YAXPAVFIDPMessage@@PAX@Z (MultiPlayerSystemCallback)
void MultiPlayerSystemCallback(FIDPMessage* message, uintptr_t data);
// MCX.EXE 2.99.7.2601 @ 0x006046a0 ?MultiPlayerApplicationCallback@@YAXPAVFIDPMessage@@PAX@Z (MultiPlayerApplicationCallback)
void MultiPlayerApplicationCallback(FIDPMessage* message, uintptr_t data);
// MCX.EXE 2.99.7.2601 @ 0x00604e20 ?MultiPlayerFileSentCallback@@YAXPADPAX@Z (MultiPlayerFileSentCallback)
void MultiPlayerFileSentCallback(const char* fileName, uintptr_t data);
// MCX.EXE 2.99.7.2601 @ 0x00604e30 ?MultiPlayerFileReceivedCallback@@YAXPADPAX@Z (MultiPlayerFileReceivedCallback)
void MultiPlayerFileReceivedCallback(const char* fileName, uintptr_t data);

using NetHandler = void (*)(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00601df0 ?handleAppChat@@YAXPAVFIDPMessage@@PAX@Z (handleAppChat)
void handleAppChat(FIDPMessage* message, void* data);
// MCX.EXE 2.99.7.2601 @ 0x00601ea0 ?handleAppPlayerCheckIn@@YAXKPBX@Z (handleAppPlayerCheckIn)
void handleAppPlayerCheckIn(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00601f90 ?handleAppPlayerSetup@@YAXKPBX@Z (handleAppPlayerSetup)
void handleAppPlayerSetup(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x006020f0 ?handleAppPlayerCheckInReceipt@@YAXKPBX@Z (handleAppPlayerCheckInReceipt)
void handleAppPlayerCheckInReceipt(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00602190 ?handleAppStartPlanning@@YAXKPBX@Z (handleAppStartPlanning)
void handleAppStartPlanning(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x006021b0 ?handleAppReadyForBattle@@YAXKPBX@Z (handleAppReadyForBattle)
void handleAppReadyForBattle(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00602260 ?handleAppJoinTeam@@YAXKPBX@Z (handleAppJoinTeam)
void handleAppJoinTeam(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x006022b0 ?handleAppRPUpdate@@YAXKPBX@Z (handleAppRPUpdate)
void handleAppRPUpdate(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00602330 ?handleAppTechbaseChange@@YAXKPBX@Z (handleAppTechbaseChange)
void handleAppTechbaseChange(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00602380 ?handleAppSwitchScreen@@YAXKPBX@Z (handleAppSwitchScreen)
void handleAppSwitchScreen(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x006023b0 ?handleAppStartScenario@@YAXKPBX@Z (handleAppStartScenario)
void handleAppStartScenario(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00602590 ?handleAppEndScenario@@YAXKPBX@Z (handleAppEndScenario)
void handleAppEndScenario(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x006025b0 ?handleAppPlayerOrder@@YAXKPBX@Z (handleAppPlayerOrder)
void handleAppPlayerOrder(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00603040 ?handleAppPlayerMoverGroup@@YAXKPBX@Z (handleAppPlayerMoverGroup)
void handleAppPlayerMoverGroup(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x006031a0 ?handleAppPlayerArtillery@@YAXKPBX@Z (handleAppPlayerArtillery)
void handleAppPlayerArtillery(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00603270 ?handleAppMoverUpdate@@YAXKPBX@Z (handleAppMoverUpdate)
void handleAppMoverUpdate(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00603440 ?handleAppTurretUpdate@@YAXKPBX@Z (handleAppTurretUpdate)
void handleAppTurretUpdate(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00603590 ?handleAppMoverWeaponFireUpdate@@YAXKPBX@Z (handleAppMoverWeaponFireUpdate)
void handleAppMoverWeaponFireUpdate(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00603650 ?handleAppTurretWeaponFireUpdate@@YAXKPBX@Z (handleAppTurretWeaponFireUpdate)
void handleAppTurretWeaponFireUpdate(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00603730 ?handleAppMoverCriticalHitUpdate@@YAXKPBX@Z (handleAppMoverCriticalHitUpdate)
void handleAppMoverCriticalHitUpdate(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x006038a0 ?handleAppWeaponHitUpdate@@YAXKPBX@Z (handleAppWeaponHitUpdate)
void handleAppWeaponHitUpdate(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00603b20 ?handleAppWorldStateUpdate@@YAXKPBX@Z (handleAppWorldStateUpdate)
void handleAppWorldStateUpdate(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00603f80 ?handleAppPlayerUpdate@@YAXKPBX@Z (handleAppPlayerUpdate)
void handleAppPlayerUpdate(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00603fb0 ?getCheckSum@@YAKPAD@Z (getCheckSum)
uint32_t getCheckSum(const char* fileName);
// MCX.EXE 2.99.7.2601 @ 0x00604070 ?handleAppFileInquiry@@YAXKPBX@Z (handleAppFileInquiry)
void handleAppFileInquiry(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00604160 ?handleAppFileReport@@YAXKPBX@Z (handleAppFileReport)
void handleAppFileReport(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x006041c0 ?handleAppLoadMission@@YAXKPBX@Z (handleAppLoadMission)
void handleAppLoadMission(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x00604200 ?handleAppStart@@YAXKPBX@Z (handleAppStart)
void handleAppStart(uint32_t from, const void* message);
// MCX.EXE 2.99.7.2601 @ 0x006105d0 ?TestMsgCallback@@YAXPAVFIDPMessage@@PAX@Z (TestMsgCallback)
void TestMsgCallback(FIDPMessage* message, uintptr_t data);
// MCX.EXE 2.99.7.2601 @ 0x006105f0 ?SendAndReceiveTestMessages@@YAXXZ (SendAndReceiveTestMessages)
void SendAndReceiveTestMessages();
extern uint32_t Networkframe;     // 0x007ab214
extern uint32_t MP_Start_Time;    // 0x007ab218
extern float nextPlayerUpdate;    // 0x007a9e5c
void networkSendChat(uint32_t to, const char* text);
void networkSendReadyForBattle();
void networkSendEndScenario(uint32_t to, int32_t result);
class aObject;
void mpRemoveTimer(aObject* object, int16_t id);
int32_t mpPlayBettySample(uint32_t sample);
int32_t mpSetUpSessionScreen();
int32_t mpLoadCampaign(const char* name, const char* ext, int32_t fromStart, int32_t keepPilots);
int32_t mpSetUpBriefingScreen(int32_t slide);
void mpSendChat(MultiPlayer* player, uint32_t to, const char* text);
void mpSendPlayerSetup(MultiPlayer* player, uint32_t to, uint32_t server, uint32_t innerSphere, uint32_t clan, int32_t a,
                       int32_t b);
void mpSendStartScenario(MultiPlayer* player, uint32_t* ids, const char* text);
void networkSendPlayerArtillery(uint32_t to, int32_t kind, vector_3d position, int32_t seconds);
class BaseObject;
class Commander;
float mpTerrainElevation(vector_3d& position);
int32_t mpCalcJumpGoals(vector_3d goal, int32_t count, vector_3d* goals, GameObject* ignore);
int32_t mpGroupHandleTacticalOrder(MoverGroup* group, TacticalOrder order, int32_t priority, vector_3d* goals,
                                   int32_t pack);
void mpCallArtillery(int32_t commanderId, int32_t strikeType, vector_3d position, int32_t time, int32_t commanderLast);
int32_t mpSetGroup(Commander* commander, int32_t groupId, int32_t numMovers, GameObject** movers, int32_t pointIndex);
BaseObject* mpFindObjectFromPart(int32_t partId);
int32_t mpSendWorldStateUpdate(MultiPlayer* player, uint32_t to);
class MechWarrior;
void mpCreateExplosion(int32_t kind, vector_3d& position, float damage, float radius);
void mpLightOnFire(GameObject* object, float seconds);
void mpHandleMultiplayMessage(int32_t code, int32_t param);
void mpRadioMessage(MechWarrior* pilot, int32_t message, int32_t send);
int32_t mpDoRefit(Mover* mover, float points, float& used, int32_t ammoOnly);
int32_t mpSendWeaponHitUpdate(MultiPlayer* player, uint32_t to);
void logInitializeMultiplayer();  // Logistics::initializeMultiplayer 0x006f05a0 on globalLogPtr (logistics/logmulti.cpp)
// Logistics::HandleDeployForceMessage 0x006fdbd0, HandleRemoveForceMessage 0x006fde30, handlePrepareScenarioMessage
// 0x006fe670 and handleLostPlayer 0x006fe570 on globalLogPtr, MPPlayerLights::setPlayerStatus 0x00700330 (logistics/logmulti.cpp)
void logHandleDeployForceMessage(uint32_t from, const void* message);
void logHandleRemoveForceMessage(uint32_t from, const void* message);
void logHandlePrepareScenarioMessage();
void logHandleLostPlayer(uint32_t id, int32_t teammate);
void logSetPlayerStatus(class aObject* lights, uint32_t id, int32_t status);
void CancelBool(int32_t result);  // logmulti.cpp: CancelBool 0x006fe430
void logAssignPlayer(class aObject* screen, uint32_t id, int32_t team, int32_t slot, int32_t flag);  // logsession.cpp
void logSetTeam1RP(class aObject* screen, int32_t points);
void logSetTeam2RP(class aObject* screen, int32_t points);
void logSetTeamTechBase(class aObject* screen, int32_t team, int32_t techBase);
void logFileReport(class aObject* screen, uint32_t id, int32_t haveIt);
void logLoadMission(class aObject* screen, const char* name);
void logSomeoneCheckedIn();
void logSessionScreenDraw(class aObject* screen);  // logsession.cpp: the screen's vtable slot 0x40 (SessionScreen::draw 0x0070dbe0)
struct MultiPlayerHooks {
  NetHandler handleAppPlayerCheckIn = ::handleAppPlayerCheckIn;  // test seam: 0x00601ea0 (MC1-276)
  // test seam: MultiPlayer::sendPlayerArtillery 0x006076b0 (MC1-277)
  void (*sendPlayerArtillery)(uint32_t player, int32_t kind, vector_3d position, int32_t seconds) =
      networkSendPlayerArtillery;
  // test seams: MultiPlayer::sendWorldStateUpdate 0x00608270 and sendWeaponHitUpdate 0x00608160 (MC1-278)
  int32_t (*sendWorldStateUpdate)(MultiPlayer* player, uint32_t to) = mpSendWorldStateUpdate;
  int32_t (*sendWeaponHitUpdate)(MultiPlayer* player, uint32_t to) = mpSendWeaponHitUpdate;
  void (*handleAppChat)(FIDPMessage* message, void* data) = ::handleAppChat;  // test seam: 0x00601df0 (MC1-276)
  // test seam: MultiPlayer::sendChat 0x00606690 (MC1-276)
  void (*sendChat)(MultiPlayer* player, uint32_t to, const char* text) = mpSendChat;
  // test seam: MultiPlayer::sendPlayerSetup 0x006068b0 (MC1-276)
  void (*sendPlayerSetup)(MultiPlayer* player, uint32_t to, uint32_t server, uint32_t innerSphere, uint32_t clan,
                          int32_t a, int32_t b) = mpSendPlayerSetup;
  // test seam: MultiPlayer::sendStartScenario 0x00606f70 (MC1-276)
  void (*sendStartScenario)(MultiPlayer* player, uint32_t* ids, const char* text) = mpSendStartScenario;
  NetHandler handleAppPlayerSetup = ::handleAppPlayerSetup;  // test seam: 0x00601f90 (MC1-276)
  NetHandler handleAppPlayerCheckInReceipt = ::handleAppPlayerCheckInReceipt;  // test seam: 0x006020f0 (MC1-276)
  NetHandler handleAppStartPlanning = ::handleAppStartPlanning;  // test seam: 0x00602190 (MC1-276)
  NetHandler handleAppStartScenario = ::handleAppStartScenario;  // test seam: 0x006023b0 (MC1-276)
  NetHandler handleAppEndScenario = ::handleAppEndScenario;  // test seam: 0x00602590 (MC1-276)
  NetHandler handleAppPlayerOrder = ::handleAppPlayerOrder;  // test seam: 0x006025b0 (MC1-277)
  NetHandler handleAppPlayerMoverGroup = ::handleAppPlayerMoverGroup;  // test seam: 0x00603040 (MC1-277)
  NetHandler handleAppPlayerArtillery = ::handleAppPlayerArtillery;  // test seam: 0x006031a0 (MC1-277)
  NetHandler handleAppMoverUpdate = ::handleAppMoverUpdate;  // test seam: 0x00603270 (MC1-277)
  NetHandler handleAppTurretUpdate = ::handleAppTurretUpdate;  // test seam: 0x00603440 (MC1-277)
  NetHandler handleAppMoverWeaponFireUpdate = ::handleAppMoverWeaponFireUpdate;  // test seam: 0x00603590 (MC1-277)
  NetHandler handleAppTurretWeaponFireUpdate = ::handleAppTurretWeaponFireUpdate;  // test seam: 0x00603650 (MC1-277)
  NetHandler handleAppMoverCriticalHitUpdate = ::handleAppMoverCriticalHitUpdate;  // test seam: 0x00603730 (MC1-277)
  NetHandler handleAppWeaponHitUpdate = ::handleAppWeaponHitUpdate;  // test seam: 0x006038a0 (MC1-278)
  NetHandler handleAppWorldStateUpdate = ::handleAppWorldStateUpdate;  // test seam: 0x00603b20 (MC1-278)
  NetHandler handleAppPlayerUpdate = ::handleAppPlayerUpdate;  // test seam: 0x00603f80 (MC1-276)
  NetHandler handleAppReadyForBattle = ::handleAppReadyForBattle;  // test seam: 0x006021b0 (MC1-276)
  NetHandler handleAppFileInquiry = ::handleAppFileInquiry;  // test seam: 0x00604070 (MC1-276)
  NetHandler handleAppFileReport = ::handleAppFileReport;  // test seam: 0x00604160 (MC1-276)
  NetHandler handleAppLoadMission = ::handleAppLoadMission;  // test seam: 0x006041c0 (MC1-276)
  NetHandler handleAppStart = ::handleAppStart;  // test seam: 0x00604200 (MC1-276)
  NetHandler handleAppJoinTeam = ::handleAppJoinTeam;  // test seam: 0x00602260 (MC1-276)
  NetHandler handleAppSwitchScreen = ::handleAppSwitchScreen;  // test seam: 0x00602380 (MC1-276)
  NetHandler handleAppRPUpdate = ::handleAppRPUpdate;  // test seam: 0x006022b0 (MC1-276)
  NetHandler handleAppTechbaseChange = ::handleAppTechbaseChange;  // test seam: 0x00602330 (MC1-276)
  NetHandler handleDeployForceMessage = logHandleDeployForceMessage;  // test seam: 0x006fdbd0 (MC1-285)
  NetHandler handleRemoveForceMessage = logHandleRemoveForceMessage;  // test seam: 0x006fde30 (MC1-285)
  void (*handlePrepareScenarioMessage)() = logHandlePrepareScenarioMessage;  // test seam: 0x006fe670 (MC1-285)
  void (*handleLostPlayer)(uint32_t id, int32_t teammate) = logHandleLostPlayer;  // test seam: 0x006fe570 (MC1-285)
  void (*someoneCheckedIn)() = logSomeoneCheckedIn;  // SessionScreen::someoneCheckedIn 0x0070ef90 on Logistics +0x4b8
  void (*cancelBool)(int32_t) = CancelBool;  // CancelBool 0x006fe430
  // test seam: MPPlayerLights::setPlayerStatus 0x00700330 (MC1-285)
  void (*setPlayerStatus)(aObject* lights, uint32_t id, int32_t status) = logSetPlayerStatus;
  // SessionScreen::assignPlayer 0x0070e6b0, setTeam1RP 0x0070ec40 and setTeam2RP 0x0070ec80
  void (*assignPlayer)(aObject* screen, uint32_t id, int32_t team, int32_t slot, int32_t local) = logAssignPlayer;
  void (*setTeam1RP)(aObject* screen, int32_t points) = logSetTeam1RP;
  void (*setTeam2RP)(aObject* screen, int32_t points) = logSetTeam2RP;
  void (*sessionScreenSlot40)(aObject* screen) = logSessionScreenDraw;  // test seam: SessionScreen vtable +0x40 (MC1-286)
  // SessionScreen::setTeamTechBase 0x0070fec0, fileReport 0x0070f040 and loadMission 0x0070f290
  void (*setTeamTechBase)(aObject* screen, int32_t team, int32_t techBase) = logSetTeamTechBase;
  void (*fileReport)(aObject* screen, uint32_t id, int32_t haveIt) = logFileReport;
  void (*loadMission)(aObject* screen, const char* name) = logLoadMission;
  void (*initializeMultiplayer)() = logInitializeMultiplayer;  // test seam: Logistics::initializeMultiplayer 0x006f05a0
  // test seams, defaulting to the ported aSystem::RemoveTimer 0x006155f0, SoundSystem::playBettySample 0x0073a5d0,
  // Logistics::setUpSessionScreen 0x006f4390, loadCampaign 0x006f4de0 and setUpBriefingScreen 0x006f3dc0
  void (*removeTimer)(aObject* object, int16_t id) = mpRemoveTimer;
  int32_t (*playBettySample)(uint32_t sample) = mpPlayBettySample;
  int32_t (*setUpSessionScreen)() = mpSetUpSessionScreen;
  int32_t (*loadCampaign)(const char* name, const char* ext, int32_t fromStart, int32_t keepPilots) = mpLoadCampaign;
  int32_t (*setUpBriefingScreen)(int32_t slide) = mpSetUpBriefingScreen;
  int16_t (*asyncKeyState)(int32_t key) = nullptr;  // FIX (A): stands for GetAsyncKeyState 0x0077a21c (import)
  float (*terrainElevation)(vector_3d& position) = mpTerrainElevation;  // test seam: 0x0073c340 (MC1-277)
  // test seam: MoverGroup::calcJumpGoals 0x00667a60 (MC1-277)
  int32_t (*calcJumpGoals)(vector_3d goal, int32_t count, vector_3d* goals, GameObject* ignore) = mpCalcJumpGoals;
  // test seam: MoverGroup::handleTacticalOrder 0x00667f40 (MC1-277)
  int32_t (*groupHandleTacticalOrder)(MoverGroup* group, TacticalOrder order, int32_t priority, vector_3d* goals,
                                      int32_t pack) = mpGroupHandleTacticalOrder;
  // test seam: CallArtillery 0x0064dda0 (MC1-277)
  void (*callArtillery)(int32_t commanderId, int32_t strikeType, vector_3d position, int32_t time,
                        int32_t commanderLast) = mpCallArtillery;
  // test seam: Commander::setGroup 0x00658470 (MC1-277)
  int32_t (*setGroup)(Commander* commander, int32_t groupId, int32_t numMovers, GameObject** movers,
                      int32_t pointIndex) = mpSetGroup;
  BaseObject* (*findObjectFromPart)(int32_t partId) = mpFindObjectFromPart;  // test seam: 0x0068e720 (MC1-277)
  // test seams (MC1-278): CreateExplosion 0x00660430; Building 0x00652500, Tree 0x0069d1a0, MiscTerrainObject
  // 0x00654d30 and TreeBuilding 0x00695d20 lightOnFire by the object's class; Scenario::handleMultiplayMessage
  // 0x00738100; MechWarrior::radioMessage 0x006a2280; DoRefit 0x006c7a40
  void (*createExplosion)(int32_t kind, vector_3d& position, float damage, float radius) = mpCreateExplosion;
  void (*lightOnFire)(GameObject* object, float seconds) = mpLightOnFire;
  void (*handleMultiplayMessage)(int32_t code, int32_t param) = mpHandleMultiplayMessage;
  void (*radioMessage)(MechWarrior* pilot, int32_t message, int32_t send) = mpRadioMessage;
  int32_t (*doRefit)(Mover* mover, float points, float& used, int32_t ammoOnly) = mpDoRefit;
  void (*deleteMultiPlayer)(MultiPlayer*) = nullptr;  // test seam: null runs destroy 0x00609400 and delete 0x00604e80
};
extern MultiPlayerHooks multiPlayerHooks;

// MPlayer (0x007a9e2c) and what the units read of it: a network game when it is set, the server when its +0x2e8 is.
// FIX (A): a roster index past the 24 entries answers none (the original reads the commanders' table from +0xc4).
bool inNetworkGame();
bool isNetworkServer();
GameObject* networkRosterMover(int32_t index);
// What the units read of MPlayer's other fields. FIX (A): none outside a network game (the original reads them through
// address 0); a commander or index outside the 11 rows of 12 names none.
int32_t networkRosterCount();
int32_t networkTeamTarget();
int32_t networkLocalPlayer();
int32_t networkMissionHeld();
uint32_t networkResult();
GameObject* networkCommanderMover(int32_t commander, int32_t index);
// MPlayer's +0x2f8, playersOnHomeTeam's count (+8) and its manager's local player's name ([[+4] +0xc8] +4).
// FIX (A): docs/fixes.md (networkSessionManager): none outside a network game, and no home team counts 0.
int32_t networkTeam();
int32_t networkHomeTeamCount();
const char* networkLocalPlayerName();

// The call each handleWeaponHit (and the mine's hit) makes through MPlayer (0x007a9e2c) to 0x00606040.
// FIX (A): no MPlayer, nothing is sent (the original calls through address 0).
void sendWeaponHitChunk(GameObject* target, _WeaponShotInfo* shot, int32_t refit);
// MPlayer's addArtilleryChunk 0x00605c80, addMineChunk 0x00605d10, addLightOnFireChunk 0x00605d90,
// addMissionScriptMessageChunk 0x00605c10 and addPilotKillStat 0x00605e70, the Object hooks' defaults.
// FIX (A): docs/fixes.md (sendWeaponHitChunk): no MPlayer, nothing is sent.
void networkAddArtilleryChunk(int32_t commanderId, int32_t strikeType, vector_3d position, int32_t seconds);
void networkAddMineChunk(int32_t mineRow, int32_t mineCol, int32_t team, int32_t state, int32_t kind);
void networkAddLightOnFireChunk(GameObject* object, int32_t seconds);
void networkAddMissionScriptMessageChunk(int32_t code, int32_t param);
void networkAddPilotKillStat(Mover* vehicle, int32_t vehicleClass);

// MPlayer's SessionManager (+0x4) and what is read of it: its local player's id (+0xc8, then +0x184), GetPlayer
// 0x0074f2c0 and GetPlayerNumber 0x00754f20. FIX (A): docs/fixes.md (networkSessionManager).
class SessionManager;
class FIDPPlayer;
SessionManager* networkSessionManager();
uint32_t sessionLocalPlayerId(void* sessionManager);
uint32_t networkLocalPlayerId();
FIDPPlayer* networkPlayer(uint32_t id);
FIDPPlayer* networkPlayerNumber(int32_t number);
