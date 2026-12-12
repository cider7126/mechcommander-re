#pragma once
// network\multplyr: the original's L:\mcx\network\multplyr.cpp.
#include <cstdint>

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
  void* sessionManager = nullptr;                // +0x04 the SessionManager (0x72f7b0)
  uint8_t* messageBuffer = nullptr;               // +0x08 (0x6067dc)
  int32_t teamTarget = 0;                         // +0x18 where a team chat goes (0x618358)
  uint32_t field20 = 0;                           // +0x20 (CallStrike 0x6d2b05)
  int32_t numMovers = 0;                          // +0x2c the movers on the roster (0x662d55, 0x6643ec, 0x685584)
  GameObject* roster[24] = {};                    // +0x64 the movers by roster index (0x609101, 0x6059cc)
  GameObject* commanders[NUM_NET_COMMANDERS][12] = {};  // +0xc4 each commander's movers (0x6c5fd9, 0x6c6014)
  int32_t numTurrets = 0;                         // +0x30 the turrets on the roster (0x605aa0)
  void* cameraTarget = nullptr;                   // +0x34 (0x73651b)
  Turret* turretRoster[0x40] = {};                // +0x1e4 the turrets by roster index (0x605aa0)
  int32_t isServer = 0;                           // +0x2e8 this machine is the server
  int32_t localPlayer = 0;                        // +0x2f4 this machine's commander (0x7377e3)
  int32_t localTeam = 0;                          // +0x2f8 0 the Inner Sphere, 1 the Clans (0x731518)
  int32_t held = 0;                               // +0x3d0 the mission is held (0x7368b6)
  int32_t checkedIn[6] = {};                      // +0x39c (0x736711)
  uint32_t result = 0;                            // +0x3d4 the server's result (0x7369d8)
  void (*chatCallback)(FIDPMessage* message, void* data) = nullptr;  // +0x408 (0x7366ca)
  int32_t numWeaponHitChunks = 0;                 // +0x438
  uint32_t weaponHitChunks[MAX_WEAPON_HIT_CHUNKS] = {};  // +0x43c

  // MCX.EXE 2.99.7.2601 @ 0x00605aa0 ?addToTurretRoster@MultiPlayer@@QAEXPAVTurret@@@Z
  void addToTurretRoster(Turret* turret);
  // MCX.EXE 2.99.7.2601 @ 0x00605f50 ?addWeaponHitChunk@MultiPlayer@@QAEJPAVWeaponHitChunk@@@Z
  int32_t addWeaponHitChunk(WeaponHitChunk* chunk);
  // MCX.EXE 2.99.7.2601 @ 0x00606040 ?addWeaponHitChunk@MultiPlayer@@QAEJPAVGameObject@@PAU_WeaponShotInfo@@H@Z
  int32_t addWeaponHitChunk(GameObject* target, _WeaponShotInfo* shot, int32_t refit);
  // MCX.EXE 2.99.7.2601 @ 0x006067d0 ?sendPlayerCheckIn@MultiPlayer@@QAEJXZ
  int32_t sendPlayerCheckIn();
};

struct MultiPlayerHooks {
  void (*handleAppPlayerCheckIn)(uint32_t from, const void* message) = nullptr;  // stands for handleAppPlayerCheckIn 0x00601ea0 (MC1-171)
  // stands for SessionManager::SendMessageToServerGuaranteed 0x007541b0 (MC1-171)
  void (*sendMessageToServerGuaranteed)(void* sessionManager, void* message, uint32_t size) = nullptr;
  // stands for MultiPlayer::sendPlayerArtillery 0x006076b0 (MC1-171)
  void (*sendPlayerArtillery)(uint32_t player, int32_t kind, vector_3d position, int32_t seconds) = nullptr;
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
