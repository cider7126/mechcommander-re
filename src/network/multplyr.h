#pragma once
// network\multplyr: the original's L:\mcx\network\multplyr.cpp.
#include <cstddef>
#include <cstdint>

#include "LinkUp/linkedlist.h"

#include "Lib/cvmath.h"

class FIDPMessage;
class GameObject;
class WeaponHitChunk;
struct _WeaponShotInfo;

constexpr int32_t MAX_WEAPON_HIT_CHUNKS = 0x400;

constexpr int32_t NUM_NET_COMMANDERS = 11;  // 11 is an upper bound: the rows of 12 that fit from +0xc4 to +0x2e8 (0x6c5fd9); the asm has no count

class Turret;
class FitIniFile;
// MCX.EXE 2.99.7.2601 @ 0x00601230 ?loadMultiplayerGameSystem@@YAJPAVFitIniFile@@@Z (loadMultiplayerGameSystem)
int32_t loadMultiplayerGameSystem(FitIniFile* gameSystemFile);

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
  uint32_t x28 = 0;                               // +0x28
  int32_t numMovers = 0;                          // +0x2c the movers on the roster (0x662d55, 0x6643ec, 0x685584)
  int32_t numTurrets = 0;                         // +0x30 the turrets on the roster (0x605aa0)
  void* cameraTarget = nullptr;                   // +0x34 (0x73651b)
  GameObject* roster[24] = {};                    // +0x64 the movers by roster index (0x609101, 0x6059cc)
  GameObject* commanders[NUM_NET_COMMANDERS][12] = {};  // +0xc4 each commander's movers (0x6c5fd9, 0x6c6014)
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
  uint32_t x414 = 0;                              // +0x414
  float moverUpdateFrequency = 0.0f;              // +0x418
  int16_t x41c = 0;                               // +0x41c
  uint32_t x420 = 0;                              // +0x420
  float turretUpdateFrequency = 0.0f;             // +0x424
  int16_t x428 = 0;                               // +0x428
  uint32_t x42c = 0;                              // +0x42c
  uint32_t x430 = 0;                              // +0x430
  float worldStateUpdateFrequency = 0.0f;         // +0x434
  int32_t numWeaponHitChunks = 0;                 // +0x438
  uint32_t weaponHitChunks[MAX_WEAPON_HIT_CHUNKS] = {};  // +0x43c
  uint32_t x143c = 0;                             // +0x143c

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
  // MCX.EXE 2.99.7.2601 @ 0x00605aa0 ?addToTurretRoster@MultiPlayer@@QAEXPAVTurret@@@Z
  void addToTurretRoster(Turret* turret);
  // MCX.EXE 2.99.7.2601 @ 0x00605f50 ?addWeaponHitChunk@MultiPlayer@@QAEJPAVWeaponHitChunk@@@Z
  int32_t addWeaponHitChunk(WeaponHitChunk* chunk);
  // MCX.EXE 2.99.7.2601 @ 0x00606040 ?addWeaponHitChunk@MultiPlayer@@QAEJPAVGameObject@@PAU_WeaponShotInfo@@H@Z
  int32_t addWeaponHitChunk(GameObject* target, _WeaponShotInfo* shot, int32_t refit);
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
  // MCX.EXE 2.99.7.2601 @ 0x006067d0 ?sendPlayerCheckIn@MultiPlayer@@QAEJXZ
  int32_t sendPlayerCheckIn();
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
struct MultiPlayerHooks {
  NetHandler handleAppPlayerCheckIn = nullptr;  // stands for handleAppPlayerCheckIn 0x00601ea0 (N9)
  // stands for MultiPlayer::sendPlayerArtillery 0x006076b0 (N10)
  void (*sendPlayerArtillery)(uint32_t player, int32_t kind, vector_3d position, int32_t seconds) = nullptr;
  void (*handleAppChat)(FIDPMessage* message, void* data) = nullptr;  // stands for handleAppChat 0x00601df0 (N9)
  // stands for MultiPlayer::sendChat 0x00606690 (N9)
  void (*sendChat)(MultiPlayer* player, uint32_t to, const char* text) = nullptr;
  // stands for MultiPlayer::sendPlayerSetup 0x006068b0 (N9)
  void (*sendPlayerSetup)(MultiPlayer* player, uint32_t to, uint32_t server, uint32_t innerSphere, uint32_t clan,
                          int32_t a, int32_t b) = nullptr;
  // stands for MultiPlayer::sendStartScenario 0x00606f70 (N9)
  void (*sendStartScenario)(MultiPlayer* player, uint32_t* ids, const char* text) = nullptr;
  NetHandler handleAppPlayerSetup = nullptr;           // stands for 0x00601f90 (N9)
  NetHandler handleAppPlayerCheckInReceipt = nullptr;  // stands for 0x006020f0 (N9)
  NetHandler handleAppStartPlanning = nullptr;         // stands for 0x00602190 (N9)
  NetHandler handleAppStartScenario = nullptr;         // stands for 0x006023b0 (N9)
  NetHandler handleAppEndScenario = nullptr;           // stands for 0x00602590 (N9)
  NetHandler handleAppPlayerOrder = nullptr;           // stands for 0x006025b0 (N10)
  NetHandler handleAppPlayerMoverGroup = nullptr;      // stands for 0x00603040 (N10)
  NetHandler handleAppPlayerArtillery = nullptr;       // stands for 0x006031a0 (N10)
  NetHandler handleAppMoverUpdate = nullptr;           // stands for 0x00603270 (N10)
  NetHandler handleAppTurretUpdate = nullptr;          // stands for 0x00603440 (N10)
  NetHandler handleAppMoverWeaponFireUpdate = nullptr;   // stands for 0x00603590 (N10)
  NetHandler handleAppTurretWeaponFireUpdate = nullptr;  // stands for 0x00603650 (N10)
  NetHandler handleAppMoverCriticalHitUpdate = nullptr;  // stands for 0x00603730 (N10)
  NetHandler handleAppWeaponHitUpdate = nullptr;       // stands for 0x006038a0 (N11)
  NetHandler handleAppWorldStateUpdate = nullptr;      // stands for 0x00603b20 (N11)
  NetHandler handleAppPlayerUpdate = nullptr;          // stands for 0x00603f80 (N9)
  NetHandler handleAppReadyForBattle = nullptr;        // stands for 0x006021b0 (N9)
  NetHandler handleAppFileInquiry = nullptr;           // stands for 0x00604070 (N9)
  NetHandler handleAppFileReport = nullptr;            // stands for 0x00604160 (N9)
  NetHandler handleAppLoadMission = nullptr;           // stands for 0x006041c0 (N9)
  NetHandler handleAppStart = nullptr;                 // stands for 0x00604200 (N9)
  NetHandler handleAppJoinTeam = nullptr;              // stands for 0x00602260 (N9)
  NetHandler handleAppSwitchScreen = nullptr;          // stands for 0x00602380 (N9)
  NetHandler handleAppRPUpdate = nullptr;              // stands for 0x006022b0 (N9)
  NetHandler handleAppTechbaseChange = nullptr;        // stands for 0x00602330 (N9)
  NetHandler handleDeployForceMessage = nullptr;       // stands for Logistics::HandleDeployForceMessage 0x006fdbd0 (M2b)
  NetHandler handleRemoveForceMessage = nullptr;       // stands for Logistics::HandleRemoveForceMessage 0x006fde30 (M2b)
  void (*handlePrepareScenarioMessage)() = nullptr;    // stands for Logistics::handlePrepareScenarioMessage 0x006fe670 (M2b)
  void (*handleLostPlayer)(uint32_t id, int32_t teammate) = nullptr;  // stands for Logistics::handleLostPlayer 0x006fe570 (M2b)
  void (*someoneCheckedIn)() = nullptr;  // stands for SessionScreen::someoneCheckedIn on Logistics +0x4b8 (M2b)
  void (*cancelBool)(int32_t) = nullptr;  // stands for CancelBool 0x006fe430 (M3)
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

// MPlayer's SessionManager (+0x4) and what is read of it: its local player's id (+0xc8, then +0x184), GetPlayer
// 0x0074f2c0 and GetPlayerNumber 0x00754f20. FIX (A): docs/fixes.md (networkSessionManager).
class SessionManager;
class FIDPPlayer;
SessionManager* networkSessionManager();
uint32_t sessionLocalPlayerId(void* sessionManager);
uint32_t networkLocalPlayerId();
FIDPPlayer* networkPlayer(uint32_t id);
FIDPPlayer* networkPlayerNumber(int32_t number);
