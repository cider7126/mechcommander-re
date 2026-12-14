// The network game's MultiPlayer for the differential tests (tests/differential/netchunks.py): MPlayer (events.MPlayer)
// a block of this file's, so a hit sent through the real MultiPlayer::addWeaponHitChunk lands in its chunk list,
// which the test reads against the original's.
#include <cstdint>

#include "Object/artlry.h"
#include "Object/fire.h"
#include "Object/train.h"
#include "Object/warrior.h"
#include "abl/ablgen.h"
#include "gui/events.h"
#include "netplayer.h"
#include "network/multplyr.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

#define ncPlayer testMultiPlayer()

// MPlayer set (on) or none; the chunk list emptied. The world state's adders left at their defaults are unset (the
// hits are these tests'; the world's chunks test_multiplayer_world.py's), as before MC1-278.
PROBE void probe_nc_player(int32_t on) {
  ncPlayer.numWeaponHitChunks = 0;
  if (artilleryHooks.addArtilleryChunk == networkAddArtilleryChunk) artilleryHooks.addArtilleryChunk = nullptr;
  if (artilleryHooks.addMineChunk == networkAddMineChunk) artilleryHooks.addMineChunk = nullptr;
  if (trainHooks.addMineChunk == networkAddMineChunk) trainHooks.addMineChunk = nullptr;
  if (fireHooks.addLightOnFireChunk == networkAddLightOnFireChunk) fireHooks.addLightOnFireChunk = nullptr;
  if (warriorHooks.addPilotKillStat == networkAddPilotKillStat) warriorHooks.addPilotKillStat = nullptr;
  if (ablGameState.addMissionScriptMessageChunk == networkAddMissionScriptMessageChunk)
    ablGameState.addMissionScriptMessageChunk = nullptr;
  events.MPlayer = on != 0 ? static_cast<void*>(&ncPlayer) : nullptr;
}
// This machine the server (MPlayer's +0x2e8) or not.
PROBE void probe_nc_server(int32_t on) { ncPlayer.isServer = on; }
// The chunks sent since the last call: how many, and the first `cap` words; the list emptied.
PROBE int32_t probe_nc_words(uint32_t* out, int32_t cap) {
  const int32_t n = ncPlayer.numWeaponHitChunks;
  for (int32_t i = 0; i < n && i < cap; ++i) out[i] = ncPlayer.weaponHitChunks[i];
  ncPlayer.numWeaponHitChunks = 0;
  return n;
}
