#include <cstdint>
#include <cstdio>
#include <cstring>

#include "HonorB.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Sound/soundsys.h"
#include "crt/ftol.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "logistics/logbri.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "logistics/lport.h"
#include "logistics/mrblock.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "Object/mover.h"

LogCheatHooks logCheatHooks;

int32_t LogCurCheatChar = 0;
int32_t LogCheatActive[7] = {};
int32_t LogCheatMission = 0;
int8_t LogCheatNumber = -1;

// MCX.EXE 2.99.7.2601 @ 0x0071c0f0 ?repairArmor@MechRepairBlock@@QAEXJ@Z; a test seam.
void logCheatRepairArmor(MechRepairBlock* block, int32_t points) { block->repairArmor(points); }
// MCX.EXE 2.99.7.2601 @ 0x0071c510 ?repairInternal@MechRepairBlock@@QAEXJ@Z; a test seam.
void logCheatRepairInternal(MechRepairBlock* block, int32_t points) { block->repairInternal(points); }
// MCX.EXE 2.99.7.2601 @ 0x0070a230 ?setUpCompInv@LogInvScreen@@QAEXHH@Z; a test seam.
void logCheatSetUpCompInv(LogInvScreen* screen, int32_t scroll, int32_t background) { screen->setUpCompInv(scroll, background); }
// MCX.EXE 2.99.7.2601 @ 0x006dbb10 ?calcTonnages@BriefingScreen@@QAEXXZ; a test seam.
void logCheatCalcTonnages(BriefingScreen* screen) { screen->calcTonnages(); }
// MCX.EXE 2.99.7.2601 @ 0x0073a5d0 ?playBettySample@SoundSystem@@QAEJK@Z; a test seam.
void logCheatBetty(uint32_t sample) { soundSystem->playBettySample(sample); }
// MCX.EXE 2.99.7.2601 @ 0x00700037 SetWindowTextA on aSystem::window (0x006147c0); FIX (A): docs/fixes.md (LogCheatHooks).
void logCheatWindowText(const char*) {}
// MCX.EXE 2.99.7.2601 @ 0x00647f70 ?totalCoreLeft@UserHeap@@QAEKXZ on the heap at Logistics +0x23c; a test seam.
uint32_t logCheatFreeMemory() { return logisticsHeap->totalCoreLeft(); }

namespace {
// 0x00782210: seven cheats' scan codes, 18 shorts each, ended by 0xff.
const int16_t cheatKeys[7][18] = {
    {50, 23, 20, 46, 35, 38, 24, 47, 18, 31, 21, 24, 22, 255, 0, 0, 0, 0},
    {35, 18, 19, 18, 23, 20, 46, 24, 50, 18, 31, 255, 0, 0, 0, 0, 0, 0},
    {25, 24, 22, 49, 32, 24, 33, 33, 38, 18, 31, 35, 255, 0, 0, 0, 0, 0},
    {37, 18, 18, 25, 20, 35, 18, 35, 30, 50, 50, 18, 19, 32, 24, 17, 49, 255},
    {19, 24, 46, 37, 30, 49, 32, 19, 24, 38, 38, 25, 18, 24, 25, 38, 18, 255},
    {23, 49, 33, 24, 255, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {46, 24, 46, 37, 30, 32, 24, 24, 32, 38, 18, 32, 24, 24, 255, 0, 0, 0},
};

void lower(char* text) {
  for (; *text != 0; ++text)
    if (*text >= 'A' && *text <= 'Z') *text = char(*text + ('a' - 'A'));
}

// 0x006ffdc3 to 0x006fffb1: a pilot called rooster (or whose name is Scott) is made a Scott with the best skills.
// FIX (A): docs/fixes.md (LogCheatHooks): a pilot without a callsign or name is passed over, a callsign shorter than "Scott" is
// copied into by its own length, and a mech list with no mech for the pilot is left alone (the original read through 0).
bool isScott(LogWarrior* pilot) {
  if (pilot->callsign != nullptr) {
    lower(pilot->callsign);
    if (std::strcmp(pilot->callsign, "rooster") == 0) return true;
  }
  return pilot->name != nullptr && std::strcmp(pilot->name, "Scott") == 0;
}

void makeScott(LogWarrior* pilot) {
  const int8_t best = int8_t(crt_ftol(MaxPilotSkill));
  pilot->skills[0] = pilot->skills[1] = pilot->skills[2] = pilot->skills[3] = best;
  pilot->health = 6.0f;
  pilot->rank = 3;
  if (pilot->callsign != nullptr) std::strcpy(pilot->callsign, "Scott");
}
}

// MCX.EXE 2.99.7.2601 @ 0x006ffa50 ?processCheatCode@Logistics@@QAEXF@Z (Logistics::processCheatCode)
void Logistics::processCheatCode(int16_t key) {
  if (InDemo != 0) return;
  if (events.MPlayer != nullptr) return;
  if (events.cheatsOn == 0) return;
  int32_t which = -1;
  if (LogCheatMission != 0) {
    if (LogCheatNumber <= -1) {
      if (key > 10) {
        LogCheatNumber = 0;
        return;
      }
      LogCheatNumber = int8_t(key * 10 - 10);
      return;
    }
    if (key > 11) {
      LogCheatMission = 0;
      LogCheatNumber = -1;
      return;
    }
    LogCheatNumber = int8_t(LogCheatNumber + int8_t(key - 1));
    FitIniFile file;
    char text[256];
    std::snprintf(text, sizeof text, "%s%s.fit", missionPath, missionName);
    file.open(text, READ, 0x32);
    file.seekBlock("OpInfo");
    int32_t reads = 0;
    int32_t value = 0;
    int32_t found;
    do {
      std::snprintf(text, sizeof text, "Scenario%dMission", reads);
      ++reads;
      found = file.readIdLong(text, value);
    } while (found == 0);
    file.close();
    LogCheatMission = 0;
    if (LogCheatNumber >= reads) {
      LogCheatNumber = -1;
      return;
    }
    logCheatHooks.playBettySample(4);
    logFields.missionNumber = LogCheatNumber;
    std::snprintf(text, sizeof text, "start%d", int32_t(LogCheatNumber));
    logMainHooks.saveCampaign(text);
    logMainHooks.loadCampaign(text, ".sav", 0, 0);
    LogCheatNumber = -1;
    briefingScreenHooks.setUpBriefingScreen(1);
    return;
  }
  int32_t at = LogCurCheatChar;
  if (LogCurCheatChar == 0)
    for (int32_t& active : LogCheatActive) active = 1;
  for (int32_t row = 0; row < 7; ++row) {
    if (LogCheatActive[row] == 0) continue;
    if (key == cheatKeys[row][at]) {
      if (cheatKeys[row][at + 1] == 0xff) {
        at = 0;
        LogCurCheatChar = 0;
        LogCheatActive[row] = 0;
        which = row;
        break;
      }
    } else {
      LogCheatActive[row] = 0;
    }
  }
  int32_t row = 0;
  for (; row < 7; ++row) {
    if (LogCheatActive[row] != 0) {
      LogCurCheatChar = at + 1;
      break;
    }
  }
  if (row == 7) LogCurCheatChar = 0;
  switch (which) {
    case 0:
      logCheatHooks.playBettySample(4);
      for (LogMech* mech = logFields.mechsB->head; mech != nullptr; mech = mech->next) {
        MechRepairBlock* block = static_cast<MechRepairBlock*>(mech->repairBlock);
        logCheatHooks.repairArmor(block, -1);
        logCheatHooks.repairInternal(block, -1);
        for (LogInventoryItem* item = mech->inventory->head; item != nullptr; item = item->next)
          for (LogInventoryStat* stat = item->stats; stat != nullptr; stat = stat->next) stat->hit = 0;
        if (mechRepairHooks.setArmorSlider != nullptr) mechRepairHooks.setArmorSlider(block, -1); else block->setArmorSlider(-1);
        if (mechRepairHooks.setInternalSlider != nullptr) mechRepairHooks.setInternalSlider(block, -1); else block->setInternalSlider(-1);
        if (mechRepairHooks.setEngineSlider != nullptr) mechRepairHooks.setEngineSlider(block, -1); else block->setEngineSlider(-1);
        if (briefingBoxHooks.mechDrawBackground != nullptr) briefingBoxHooks.mechDrawBackground(block, block->row, nullptr);
        else block->drawBackground(block->row, nullptr);
      }
      break;
    case 1: {
      logCheatHooks.playBettySample(4);
      for (LogInventoryItem* item = logFields.inventory->head; item != nullptr; item = item->next) ++item->count;
      LogInvScreen* screen = static_cast<LogInvScreen*>(logFields.labScreen);
      if (logFields.currentScreen != screen) screen = logFields.purchaseScreen;
      campaignHooks.createCompInvBlock(screen);
      logCheatHooks.setUpCompInv(screen, 1, 1);
      break;
    }
    case 2:
      logCheatHooks.playBettySample(4);
      ResourcePoints += 1000000;
      break;
    case 4:
      logCheatHooks.playBettySample(4);
      logFields.noTonnageLimit = 1;
      logCheatHooks.calcTonnages(logFields.briefingScreen);
      break;
    case 5:
      LogCheatNumber = -1;
      break;
    case 6: {
      char text[256];
      std::snprintf(text, sizeof text, "FreeMemory: %d", logCheatHooks.freeMemory());
      logCheatHooks.setWindowText(text);
      break;
    }
    case 7: {
      int32_t index = 0;
      for (LogWarrior* pilot = logFields.warriorsA->head; pilot != nullptr; pilot = pilot->next) {
        if (isScott(pilot)) {
          makeScott(pilot);
          return;
        }
      }
      for (LogWarrior* pilot = logFields.warriorsB->head; pilot != nullptr; pilot = pilot->next, ++index) {
        if (isScott(pilot)) {
          makeScott(pilot);
          for (LogMech* mech = logFields.mechsB->head; mech != nullptr; mech = mech->next) {
            if (mech->pilot != index) continue;
            MechRepairBlock* block = static_cast<MechRepairBlock*>(mech->repairBlock);
            if (briefingBoxHooks.mechDrawBackground != nullptr) briefingBoxHooks.mechDrawBackground(block, block->row, nullptr);
            else block->drawBackground(block->row, nullptr);
            break;
          }
          return;
        }
      }
      break;
    }
    default:
      break;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x006ffa50 ?processCheatCode@Logistics@@QAEXF@Z on globalLogPtr; a test seam.
void logProcessCheatCode(int16_t key) { static_cast<Logistics*>(globalLogPtr)->processCheatCode(key); }
