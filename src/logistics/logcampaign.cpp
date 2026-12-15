#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "HonorB.h"
#include "crt/atol.h"
#include "Lib/Cident.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/Packet.h"
#include "Lib/aError.h"
#include "Object/objtype.h"
#include "crt/ftol.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "logistics/logbri.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "logistics/logsession.h"
#include "logistics/misslog.h"
#include "logistics/mrblock.h"
#include "main.h"
#include "mission/mission.h"
#include "mission/scenario.h"
#include "network/multplyr.h"

// [[Logistics +0x4b8 (the session screen) +0x4cc (team 0) or +0x4d0] +0x4c0] (0x006f5379 to 0x006f539b).
// FIX (A): docs/fixes.md (Logistics::loadCampaign): no session screen or text: "0" (the original reads through 0).
const char* logMpResourceText(int32_t team) {
  auto* screen = static_cast<SessionScreen*>(logFields.sessionScreen);
  lTextObject* text = screen == nullptr ? nullptr : team == 0 ? screen->team1Points : screen->team2Points;
  return text != nullptr && text->buffer != nullptr ? text->buffer : "0";
}

CampaignHooks campaignHooks;

// MCX.EXE 2.99.7.2601 @ 0x00709040 (LogInvScreen::createPurVehiclePane) and the five panes beside it, ported in L18
void campaignCreatePurVehiclePane(LogInvScreen* screen, int32_t arg) { screen->createPurVehiclePane(arg); }
void campaignCreateVehiclePane(LogInvScreen* screen) { screen->createVehiclePane(); }
void campaignCreateMechInvBlock(LogInvScreen* screen) { screen->createMechInvBlock(); }
void campaignCreatePilotInvBlock(LogInvScreen* screen) { screen->createPilotInvBlock(); }
void campaignCreateCompInvBlock(LogInvScreen* screen) { screen->createCompInvBlock(); }
void campaignCreateVhclInvBlock(LogInvScreen* screen) { screen->createVhclInvBlock(); }


namespace {
void setPurPilotStatus(PurPilotList* list, int32_t descIndex, int32_t status) {
  if (campaignHooks.setPilotStatus != nullptr)
    campaignHooks.setPilotStatus(list, descIndex, status);
  else
    list->setPilotStatus(descIndex, status);
}

// The index a mech's or vehicle's repair block keeps at +0x4bc. FIX (A): docs/fixes.md (Logistics::loadQuickStart)
void setRepairIndex(void* repairBlock, int32_t index) {
  if (repairBlock == nullptr) return;
  std::memcpy(static_cast<uint8_t*>(repairBlock) + 0x4bc, &index, sizeof index);
}

void freePort(lPort* port) {
  if (port != nullptr) {
    port->destroy();
    delete port;
  }
}

LogInvScreen* labScreen() { return static_cast<LogInvScreen*>(logFields.labScreen); }
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006f1bc0 ?setUpCampaignPurchasing@Logistics@@QAEPADPADPAVPacketFile@@@Z (Logistics::setUpCampaignPurchasing)
char* Logistics::setUpCampaignPurchasing(const char* purchaseFile, PacketFile* packets) {
  auto* file = new FitIniFile;
  Assert(file != nullptr, 0, " no RAM for scenario file ", nullptr);
  char text[256];
  std::snprintf(text, sizeof text, "%s%s.fit", missionPath, purchaseFile);
  int32_t opened = file->open(text, READ, 0x32);
  Assert(opened == 0, 0, " could not open purchasing file ", nullptr);
  uint32_t result = uint32_t(file->seekBlock("PurchaseCosts"));
  Assert(result == 0, result, "Could not find PurchaseCosts block in purchasing file", nullptr);
  result = uint32_t(file->readIdLong("Armor", logFields.armorCost));
  Assert(result == 0, result, "Could not read Armor in purchasing file", nullptr);
  result = uint32_t(file->readIdLong("Internal", logFields.internalCost));
  Assert(result == 0, result, "Could not read Internal in purchasing file", nullptr);
  result = uint32_t(file->readIdLong("Engine", logFields.engineCost));
  Assert(result == 0, result, "Could not read Engine in purchasing file", nullptr);
  result = uint32_t(file->readIdFloat("clan", logFields.clanCost));
  Assert(result == 0, result, "Could not read clan in purchasing file.", nullptr);
  result = uint32_t(file->seekBlock("PilotCosts"));
  Assert(result == 0, result, "Could not find PilotCosts block in purchasing file", nullptr);
  result = uint32_t(file->readIdLong("Green", logFields.pilotCost[0]));
  Assert(result == 0, result, "Could not read Green pilot in purchasing file", nullptr);
  result = uint32_t(file->readIdLong("Regular", logFields.pilotCost[1]));
  Assert(result == 0, result, "Could not read Regular pilot in purchasing file", nullptr);
  result = uint32_t(file->readIdLong("Veteran", logFields.pilotCost[2]));
  Assert(result == 0, result, "Could not read Veteran pilot in purchasing file", nullptr);
  result = uint32_t(file->readIdLong("Elite", logFields.pilotCost[3]));
  Assert(result == 0, result, "Could not read Elite pilot in purchasing file.", nullptr);
  if (logFields.campaignBriefing != nullptr) {
    logisticsHeap->free(logFields.campaignBriefing);
    logFields.campaignBriefing = nullptr;
  }
  int32_t found = file->seekBlock("CampaignBriefing");
  if (found == 0) {
    logFields.campaignBriefing = static_cast<char*>(logisticsHeap->malloc(0x29));
    result = uint32_t(file->readIdString("Filename", logFields.campaignBriefing, 0x29));
    Assert(result == 0, result, "Could not read Campaign Briefing cinema name", nullptr);
  }
  std::snprintf(text, sizeof text, "Mission%d", logFields.missionNumber);
  file->seekBlock(text);
  char* purchase = static_cast<char*>(logisticsHeap->malloc(0xfa));
  found = file->readIdString("PurchaseFile", purchase, 0xf9);
  Assert(found == 0, 0, " could not read PurchaseFile in purchasing file", nullptr);
  if (logFields.movieName != nullptr) {
    logisticsHeap->free(const_cast<char*>(logFields.movieName));
    logFields.movieName = nullptr;
  }
  char* movie = static_cast<char*>(logisticsHeap->malloc(0x29));
  logFields.movieName = movie;
  found = file->readIdString("OperationCinema", movie, 0x29);
  if (found != 0) {
    logisticsHeap->free(movie);
    logFields.movieName = nullptr;
  }
  logFields.movieRequested = 0;
  int32_t autoPlay;
  found = file->readIdLong("AutoPlay", autoPlay);
  if (found == 0 && autoPlay != 0) logFields.movieRequested = 1;
  found = file->readIdLong("Operation", logFields.operation);
  if (found == 0) {
    freePort(logFields.briefingScreen->movieEndPort);
    auto* opPort = new lPort;
    logFields.briefingScreen->movieEndPort = opPort;
    Assert(opPort != nullptr, 0, " Not enough memory for opPort ", nullptr);
    std::snprintf(text, sizeof text, events.CurPlanet == 0 ? "%slogart\\lsb_op%d.tga" : "%slogart\\mcxcard%d.tga", artPath,
                  logFields.operation);
    opPort->init(text);
  } else {
    logFields.operation = 0;
  }
  file->close();
  delete file;
  setUpPurchasing(packets);
  return purchase;
}

// MCX.EXE 2.99.7.2601 @ 0x006f28a0 ?setUpPurchasing@Logistics@@QAEXPAVPacketFile@@@Z (Logistics::setUpPurchasing)
void Logistics::setUpPurchasing(PacketFile* packets) {
  auto* file = new FitIniFile;
  if (logFields.purchaseMechs != nullptr) campaignHooks.deleteMechList(logFields.purchaseMechs);
  PurMechList* mechList = campaignHooks.newMechList();
  logFields.purchaseMechs = mechList;
  if (logFields.purchaseVehicles != nullptr) campaignHooks.deleteVehicleList(logFields.purchaseVehicles);
  PurVehicleList* vehicleList = campaignHooks.newVehicleList();
  logFields.purchaseVehicles = vehicleList;
  if (logFields.purchasePilots != nullptr) {
    if (campaignHooks.destroyPilotList != nullptr)
      campaignHooks.destroyPilotList(logFields.purchasePilots);
    else
      logFields.purchasePilots->destroy();
    delete logFields.purchasePilots;
  }
  PurPilotList* pilotList = new PurPilotList{};
  logFields.purchasePilots = pilotList;
  if (logFields.purchaseComponents != nullptr) {
    logFields.purchaseComponents->destroy();
    delete logFields.purchaseComponents;
  }
  InventoryList* components = new InventoryList;
  logFields.purchaseComponents = components;
  campaignHooks.initMechList(mechList);
  campaignHooks.initVehicleList(vehicleList);
  pilotList->head = nullptr;
  pilotList->count = 0;
  const int32_t numPackets = packets->getNumPackets();
  packets->seekPacket(numPackets - 1);
  const int32_t size = packets->getPacketSize();
  Assert(0 < size, uint32_t(size), " Bad Purchase Data in Campaign File ", nullptr);
  int32_t result = file->open(packets, uint32_t(size), 0x32);
  Assert(result == 0, 0, " could not open mission purchasing file ", nullptr);
  int32_t found = file->seekBlock("Header");
  Assert(found == 0, 0, " could not find header block in purchasing file ", nullptr);
  int32_t numMechs, numVehicles, numComponents, numWarriors, numGifts;
  found = file->readIdLong("NumMechs", numMechs);
  Assert(found == 0, 0, " could not read NumMechs in purchasing file ", nullptr);
  found = file->readIdLong("NumVehicles", numVehicles);
  Assert(found == 0, 0, " could not read NumVehicles in purchasing file ", nullptr);
  found = file->readIdLong("NumComponants", numComponents);
  Assert(found == 0, 0, " could not read NumComponants in purchasing file ", nullptr);
  found = file->readIdLong("NumWarriors", numWarriors);
  Assert(found == 0, 0, " could not read NumWarriors in purchasing file ", nullptr);
  found = file->readIdLong("NumGifts", numGifts);
  if (found != 0) numGifts = 0;
  char text[256];
  char name[12] = {};
  char nameJ[12] = {};
  char nameW[12] = {};
  int32_t available = 0;
  int32_t availableJ = 0;
  int32_t availableW = 0;
  for (int32_t gift = 0; gift < numGifts; ++gift) {
    std::snprintf(text, sizeof text, "Gift%d", gift);
    found = file->seekBlock(text);
    Assert(found == 0, 0, " could not find Gift block in purchasing file ", nullptr);
    char type[4] = {};
    uint32_t read = uint32_t(file->readIdString("GiftType", type, 2));
    Assert(read == 0, read, " No gift type ", nullptr);
    int32_t status = file->readIdLong("NumAvailable", available);
    if (status == 0) status = file->readIdString("Filename", name, 9);
    Assert(status == 0, 0, "Error reading Gift data ", nullptr);
    std::snprintf(text, sizeof text, "pv%s", name);
    int32_t required = 0;
    found = file->readIdBoolean("Required", required);
    if (found != 0) required = 0;
    if (type[0] == 'V') {
      for (int32_t i = 0; i < available; ++i) logFields.vehiclesA->addVehicle(text, required, 0, 1);
    } else if (type[0] == 'M') {
      for (int32_t i = 0; i < available; ++i) logFields.mechsA->addMech(text, required, 1, 1);
    }
  }
  for (int32_t index = numMechs - 1; index >= 0; --index) {
    std::snprintf(text, sizeof text, "Mech%d", index);
    found = file->seekBlock(text);
    Assert(found == 0, 0, " could not find mech block in purchasing file ", nullptr);
    found = file->readIdLong("TypeAAvailable", available);
    if (found == 0) file->readIdString("TypeAFile", name, 9);
    found = file->readIdLong("TypeJAvailable", availableJ);
    if (found == 0) file->readIdString("TypeJFile", nameJ, 9);
    found = file->readIdLong("TypeWAvailable", availableW);
    if (found == 0) file->readIdString("TypeWFile", nameW, 9);
    campaignHooks.addPurMech(mechList, name, available, nameJ, availableJ, nameW, availableW);
  }
  for (int32_t index = numVehicles - 1; index >= 0; --index) {
    std::snprintf(text, sizeof text, "Vehicle%d", index);
    found = file->seekBlock(text);
    Assert(found == 0, 0, " could not find vehicle block in purchasing file ", nullptr);
    int32_t status = file->readIdLong("NumAvailable", available);
    if (status == 0) status = file->readIdString("Filename", name, 9);
    Assert(status == 0, 0, "Error reading Purchasing vehicle data ", nullptr);
    campaignHooks.addPurVehicle(vehicleList, name, available);
  }
  for (int32_t index = 0; index < numComponents; ++index) {
    std::snprintf(text, sizeof text, "Componant%d", index);
    uint32_t read = uint32_t(file->seekBlock(text));
    Assert(read == 0, read, " Could not find Purchasing omponent block", nullptr);
    uint8_t masterId;
    read = uint32_t(file->readIdUChar("ComponantID", masterId));
    Assert(read == 0, read, " Could not find Purchasing Component masterID", nullptr);
    int32_t count = 0;
    read = uint32_t(file->readIdLong("NumAvailable", count));
    Assert(read == 0, read, " Could not find Purchasing Component Num Available", nullptr);
    LogInventoryStat* stat = components->createStat(uint8_t(index), 0, 0, 0, int16_t(count), int16_t(count), 0xff);
    components->addItem(masterId, stat, index);
    components->loadDescription(components->getIndexFromMasterID(masterId), nullptr);
  }
  for (int32_t index = 0; index < numWarriors; ++index) {
    char profile[128];
    std::snprintf(profile, sizeof profile, "Warrior%d", index);
    uint32_t read = uint32_t(file->seekBlock(profile));
    Assert(read == 0, read, " Could not find Purchasing Warrior block", nullptr);
    read = uint32_t(file->readIdString("Profile", profile, 0x7f));
    Assert(read == 0, read, " Could not find Purchasing Warrior profile", nullptr);
    int32_t status;
    read = uint32_t(file->readIdLong("Status", status));
    Assert(read == 0, read, " Could not find Purchasing Warrior Status", nullptr);
    FitIniFile pilot;
    FullPathFileName path;
    path.init(warriorPath, profile, ".fit");
    read = uint32_t(pilot.open(path.fullName, READ, 0x32));
    Assert(read == 0, read, " could not open Purchasing Pilot profile file ", nullptr);
    read = uint32_t(pilot.seekBlock("General"));
    Assert(read == 0, read, " Could find General Block in PIlot file ", nullptr);
    int32_t descIndex;
    read = uint32_t(pilot.readIdLong("DescIndex", descIndex));
    Assert(read == 0, read, " Could not find DescIndex in General Block ", nullptr);
    pilot.close();
    int32_t found = -1;
    const int32_t countA = logFields.warriorsA->count;
    for (int32_t i = 0; i < countA; ++i) {
      LogWarrior* warrior = nullptr;
      logFields.warriorsA->getWarriorInfo(i, warrior);
      if (warrior->descIndex == descIndex) {
        if (warrior->sold == 0) {
          found = 2;
          if (0.0f < warrior->health) found = 1;
        } else {
          found = 3;
        }
      }
    }
    if (found == -1) {
      const int32_t countB = logFields.warriorsB->count;
      int32_t foundB = -1;
      for (int32_t i = 0; i < countB; ++i) {
        LogWarrior* warrior = nullptr;
        logFields.warriorsB->getWarriorInfo(i, warrior);
        if (warrior->descIndex == descIndex) {
          if (warrior->sold == 0) {
            foundB = 2;
            if (0.0f < warrior->health) foundB = 1;
          } else {
            foundB = 3;
          }
        }
      }
      found = foundB != -1 ? foundB : status;
    }
    if (campaignHooks.addPilot != nullptr)
      campaignHooks.addPilot(pilotList, profile, found);
    else
      pilotList->addPilot(profile, found);
  }
  file->close();
  delete file;
}

// MCX.EXE 2.99.7.2601 @ 0x006f31c0 ?setUpOldPurchasing@Logistics@@QAEXPAD@Z (Logistics::setUpOldPurchasing)
void Logistics::setUpOldPurchasing(const char* purchaseFile) {
  auto* file = new FitIniFile;
  char text[256];
  std::snprintf(text, sizeof text, "%s%s.fit", missionPath, purchaseFile);
  int32_t result = file->open(text, READ, 0x32);
  Assert(result == 0, 0, " could not open mission purchasing file ", nullptr);
  int32_t found = file->seekBlock("Header");
  Assert(found == 0, 0, " could not find header block in purchasing file ", nullptr);
  int32_t numMechs, numVehicles, numComponents, numWarriors;
  found = file->readIdLong("NumMechs", numMechs);
  Assert(found == 0, 0, " could not read NumMechs in purchasing file ", nullptr);
  found = file->readIdLong("NumVehicles", numVehicles);
  Assert(found == 0, 0, " could not read NumVehicles in purchasing file ", nullptr);
  found = file->readIdLong("NumComponants", numComponents);
  Assert(found == 0, 0, " could not read NumComponants in purchasing file ", nullptr);
  found = file->readIdLong("NumWarriors", numWarriors);
  Assert(found == 0, 0, " could not read NumWarriors in purchasing file ", nullptr);
  char name[12] = {};
  char nameJ[12] = {};
  char nameW[12] = {};
  int32_t available = 0;
  int32_t availableJ = 0;
  int32_t availableW = 0;
  int32_t index = numMechs;
  while (--index, -1 < index) {
    std::snprintf(text, sizeof text, "Mech%d", index);
    found = file->seekBlock(text);
    Assert(found == 0, 0, " could not find mech block in purchasing file ", nullptr);
    found = file->readIdLong("TypeAAvailable", available);
    if (found == 0) file->readIdString("TypeAFile", name, 9);
    found = file->readIdLong("TypeJAvailable", availableJ);
    if (found == 0) file->readIdString("TypeJFile", nameJ, 9);
    found = file->readIdLong("TypeWAvailable", availableW);
    if (found == 0) file->readIdString("TypeWFile", nameW, 9);
    campaignHooks.modPurMech(logFields.purchaseMechs, name, available, availableJ, availableW);
  }
  index = numVehicles - 1;
  if (-1 < index) {
    PurVehicleList* list = logFields.purchaseVehicles;
    do {
      std::snprintf(text, sizeof text, "Vehicle%d", index);
      found = file->seekBlock(text);
      Assert(found == 0, 0, " could not find vehicle block in purchasing file ", nullptr);
      int32_t status = file->readIdLong("NumAvailable", available);
      if (status == 0) status = file->readIdString("Filename", name, 9);
      Assert(status == 0, 0, "Error reading Purchasing vehicle data ", nullptr);
      std::snprintf(text, sizeof text, "pv%s", name);
      campaignHooks.modPurVehicle(list, text, available);
      --index;
    } while (-1 < index);
  }
  index = 0;
  if (0 < numComponents) {
    InventoryList* components = logFields.purchaseComponents;
    do {
      char label[256];
      std::snprintf(label, sizeof label, "Componant%d", index);
      uint32_t read = uint32_t(file->seekBlock(label));
      Assert(read == 0, read, " Could not find Purchasing omponent block", nullptr);
      uint8_t masterId;
      read = uint32_t(file->readIdUChar("ComponantID", masterId));
      Assert(read == 0, read, " Could not find Purchasing Component masterID", nullptr);
      int32_t count = 0;
      read = uint32_t(file->readIdLong("NumAvailable", count));
      Assert(read == 0, read, " Could not find Purchasing Component Num Available", nullptr);
      components->addCountToItem(count, masterId);
      ++index;
    } while (index < numComponents);
  }
  PurPilotList* pilots = logFields.purchasePilots;
  for (int32_t warriorIndex = 0; warriorIndex < numWarriors; ++warriorIndex) {
    char profile[128];
    std::snprintf(profile, sizeof profile, "Warrior%d", warriorIndex);
    uint32_t read = uint32_t(file->seekBlock(profile));
    Assert(read == 0, read, " Could not find Purchasing Warrior block", nullptr);
    read = uint32_t(file->readIdString("Profile", profile, 0x7f));
    Assert(read == 0, read, " Could not find Purchasing Warrior profile", nullptr);
    int32_t status = -1;
    read = uint32_t(file->readIdLong("Status", status));
    Assert(read == 0, read, " Could not find Purchasing Warrior Status", nullptr);
    FitIniFile pilot;
    FullPathFileName path;
    path.init(warriorPath, profile, ".fit");
    read = uint32_t(pilot.open(path.fullName, READ, 0x32));
    Assert(read == 0, read, " could not open Purchasing Pilot profile file ", nullptr);
    read = uint32_t(pilot.seekBlock("General"));
    Assert(read == 0, read, " Could find General Block in PIlot file ", nullptr);
    uint32_t descIndex;
    read = uint32_t(pilot.readIdLong("DescIndex", reinterpret_cast<int32_t&>(descIndex)));
    Assert(read == 0, read, " Could not find DescIndex in General Block ", nullptr);
    pilot.close();
    int32_t at = 0;
    if (0 < pilots->count) {
      do {
        PurPilotData* data = nullptr;
        if (campaignHooks.getPilotInfo != nullptr)
          campaignHooks.getPilotInfo(pilots, at, &data);
        else
          pilots->getPilotInfo(at, data);
        if (data->descIndex == descIndex) {
          if (data->status == 0 && status == 4) setPurPilotStatus(pilots, int32_t(descIndex), 4);
          if (data->status == 4 && status == 0) setPurPilotStatus(pilots, int32_t(descIndex), 0);
        }
        ++at;
      } while (at < pilots->count);
    }
  }
  file->close();
  delete file;
}

// MCX.EXE 2.99.7.2601 @ 0x006f48c0 ?loadQuickStart@Logistics@@QAEXPAVFitIniFile@@@Z (Logistics::loadQuickStart)
void Logistics::loadQuickStart(FitIniFile* file) {
  const int32_t team = networkTeam();  // MPlayer +0x2f8
  curDeployTonnage = 0;
  if (file->seekBlock("HammerDown1") == 0) logFields.noTonnageLimit = 1;
  char text[256];
  char profile[256];
  std::snprintf(text, sizeof text, "Side%dUnits", uint32_t(team != 1));
  uint32_t read = uint32_t(file->seekBlock(text));
  Assert(read == 0, read, "Could not find SideUnit block in quickstart", nullptr);
  uint32_t unit = 0;
  for (int32_t slot = 0; slot < 12; ++slot) {
    const int32_t row = slot / 4;
    const int32_t column = slot % 4;
    if (logFields.deploySlot[slot] == 0) continue;
    std::snprintf(text, sizeof text, "Slot%dUnitData", slot);
    read = uint32_t(file->readIdULong(text, unit));
    Assert(read == 0, read, "could not read unitData in quickstart", nullptr);
    if (unit == 0) continue;
    std::snprintf(text, sizeof text, "Slot%dType", slot);
    read = uint32_t(file->readIdULong(text, unit));
    Assert(read == 0, read, "could not read unitType in quickstart", nullptr);
    std::snprintf(text, sizeof text, "Slot%dUnitProfile", slot);
    if (unit < 3) {
      LogMechList* mechs = logFields.mechsB;
      for (LogMech* walk = mechs->head; walk != nullptr; walk = walk->next) ++walk->pilot;
      read = uint32_t(file->readIdString(text, profile, 0xfe));
      Assert(read == 0, read, "could not read mech profile string in quickstart", nullptr);
      LogMech* mech = mechs->addMech(profile, 0, 0, 1);
      mech->assigned = 1;
      for (int32_t i = 0; i < 12; ++i)
        if (-1 < logFields.deployedMech[i][0]) ++logFields.deployedMech[i][0];
      std::snprintf(text, sizeof text, "Slot%dPilotProfile", slot);
      read = uint32_t(file->readIdString(text, profile, 0xfe));
      Assert(read == 0, read, "could not read pilot profile string in quickstart", nullptr);
      LogWarriorList* warriors = logFields.warriorsB;
      warriors->addWarrior(profile, 0);
      LogWarrior* warrior = warriors->head;
      warrior->assigned = 1;
      setPilot(0, 0);
      const double sum = double(curDeployTonnage) + double(mech->curTonnage);
      if (logFields.noTonnageLimit != 0 || sum <= double(float(maxDeployTonnage))) {
        curDeployTonnage = crt_ftol(sum);
        briefingHooks.sendAddMech(mech, row, column);
        warrior->field80 = row;
        warrior->field84 = column;
        logFields.deployedMech[slot][0] = 0;
        mech->deployed = 1;
        warrior->deployed = 1;
        auto* block = new MechBriefBlock;
        mech->field24c = block;
        block->init(mech, logFields.briefingScreen, logFields.briefingScreen->slots[slot].left,
                    logFields.briefingScreen->slots[slot].top);
      }
    } else {
      read = uint32_t(file->readIdString(text, profile, 0xfe));
      Assert(read == 0, read, "could not read vehicle profile string in quickstart", nullptr);
      LogVehicle* vehicle = logFields.vehiclesB->addVehicle(profile, 0, 0, 1);
      vehicle->assigned = 1;
      for (int32_t i = 0; i < 12; ++i)
        if (-1 < logFields.deployedMech[i][1]) ++logFields.deployedMech[i][1];
      const double sum = double(curDeployTonnage) + double(vehicle->curTonnage);
      if (logFields.noTonnageLimit != 0 || sum <= double(float(maxDeployTonnage))) {
        curDeployTonnage = crt_ftol(sum);
        briefingHooks.sendAddVehicle(vehicle, row, column);
        vehicle->deployed = 1;
        logFields.deployedMech[slot][1] = 0;
        auto* block = new MechBriefBlock;
        vehicle->field0c8 = block;
        block->init(vehicle, logFields.briefingScreen, logFields.briefingScreen->slots[slot].left,
                    logFields.briefingScreen->slots[slot].top);
      }
    }
  }
  int32_t index = 0;
  for (LogMech* walk = logFields.mechsB->head; walk != nullptr;) {
    void* repair = walk->repairBlock;
    walk = walk->next;
    setRepairIndex(repair, index);
    ++index;
  }
  for (LogVehicle* walk = logFields.vehiclesB->head; walk != nullptr;) {
    void* repair = walk->repairBlock;
    walk = walk->next;
    setRepairIndex(repair, index);
    ++index;
  }
}

namespace {
// readIdULong 0x0064a640 (the counts of loadCampaign 0x006f4de0)
int32_t readCount(FitIniFile& file, const char* key, int32_t& out) {
  uint32_t value = uint32_t(out);
  const int32_t result = file.readIdULong(key, value);
  out = int32_t(value);
  return result;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x006f4dc0 ?saveCampaign@Logistics@@QAEJPAD@Z (Logistics::saveCampaign)
int32_t Logistics::saveCampaign(const char* name) {
  MissionLogisticsBridge bridge;
  return bridge.logisticsSaveGame(name);
}

// MCX.EXE 2.99.7.2601 @ 0x006f4de0 ?loadCampaign@Logistics@@QAEJPAD0HH@Z (Logistics::loadCampaign)
int32_t Logistics::loadCampaign(const char* name, const char* ext, int32_t fromStart, int32_t keepPilots) {
  alignas(PacketFile) unsigned char resultsFrame[sizeof(PacketFile)];  // FIX (A): docs/fixes.md (Logistics::loadCampaign): local_230's frame slot
  PacketFile campaign;
  FitIniFile file;
  bool quickStart = false;
  logFields.briefingScreen->field4c8 = 0;
  char text[256];
  std::snprintf(text, sizeof text, "%slogart\\lsrupm05.tga", artPath);
  logScreenHooks.activateTgaPalette(text);
  logFields.mechsA->destroy();
  logFields.mechsB->destroy();
  logFields.warriorsA->destroy();
  logFields.warriorsB->destroy();
  logFields.vehiclesA->destroy();
  logFields.vehiclesB->destroy();
  if (logFields.inventory != nullptr) {
    logFields.inventory->destroy();
    delete logFields.inventory;
  }
  logFields.inventory = new InventoryList;
  if (logFields.purchaseComponents != nullptr) {
    logFields.purchaseComponents->destroy();
    delete logFields.purchaseComponents;
  }
  logFields.purchaseComponents = new InventoryList;
  if (logFields.purchaseMechs != nullptr) campaignHooks.destroyMechList(logFields.purchaseMechs);
  if (logFields.purchaseVehicles != nullptr) campaignHooks.destroyVehicleList(logFields.purchaseVehicles);
  if (logFields.purchasePilots != nullptr) {
    if (campaignHooks.destroyPilotList != nullptr)
      campaignHooks.destroyPilotList(logFields.purchasePilots);
    else
      logFields.purchasePilots->destroy();
  }
  for (auto& slot : logFields.deployedMech) slot[0] = slot[1] = -1;
  FullPathFileName campaignPath;
  campaignPath.init(savePath, name, ext);
  campaign.usesCheckSum = 1;
  int32_t result = campaign.open(campaignPath.fullName, READ, 0x32);
  Assert(result == 0, 0, " campaign file NOT Valid! ", nullptr);
  result = campaign.seekPacket(0);
  Assert(result == 0, 0, " could not find initial campaign file ", nullptr);
  uint32_t size = uint32_t(campaign.getPacketSize());
  result = file.open(&campaign, size, 0x32);
  Assert(result == 0, 0, " could not open initial campaign file ", nullptr);
  if (fromStart == 0) {
    result = file.seekBlock("Planet");
    if (result == 0) {
      uint32_t read = uint32_t(file.readIdLong("Setting", events.CurPlanet));
      Assert(read == 0, read, " could not find Setting in Planet Block ", nullptr);
    } else {
      events.CurPlanet = 0;
    }
    if (Solo == 0) {
      std::strcpy(missionName, events.CurPlanet == 0 ? "mechcmdr1" : "xmechcmdr1");
    } else {
      std::snprintf(missionName, sizeof missionName, "campaign%s", name);
    }
    if (campaignHooks.initAgain != nullptr)
      campaignHooks.initAgain(missionName);
    else
      events.mission->initAgain(missionName);
  }
  result = file.seekBlock("General");
  Assert(result == 0, 0, " could not find General Block in campaign file ", nullptr);
  if (events.MPlayer == nullptr) {
    result = file.readIdString("purchaseFile", logFields.purchaseFile, 0x7f);
    Assert(result == 0, 0, " cound not read purchasing file in campain file ", nullptr);
    if (logFields.networkWindow != nullptr) {
      delete logFields.networkWindow;
      logFields.networkWindow = nullptr;
    }
  } else {
    auto* purchase = new FitIniFile;
    Assert(purchase != nullptr, 0, " no RAM for scenario file ", nullptr);
    char mainPurchase[12];
    std::strcpy(mainPurchase, "purchase");
    result = file.seekBlock("PurchaseInfo");
    if (result != 0) file.readIdString("MainPurchaseFile", mainPurchase, 9);
    char path[256];
    std::snprintf(path, sizeof path, "%s%s.fit", missionPath, mainPurchase);
    int32_t opened = purchase->open(path, READ, 0x32);
    Assert(opened == 0, 0, " could not open purchasing file ", nullptr);
    uint32_t read = uint32_t(purchase->seekBlock("PilotCosts"));
    Assert(read == 0, read, "Could not find PilotCosts block in purchasing file", nullptr);
    read = uint32_t(purchase->readIdLong("Green", logFields.pilotCost[0]));
    Assert(read == 0, read, "Could not read Green pilot in purchasing file", nullptr);
    read = uint32_t(purchase->readIdLong("Regular", logFields.pilotCost[1]));
    Assert(read == 0, read, "Could not read Regular pilot in purchasing file", nullptr);
    read = uint32_t(purchase->readIdLong("Veteran", logFields.pilotCost[2]));
    Assert(read == 0, read, "Could not read Veteran pilot in purchasing file", nullptr);
    read = uint32_t(purchase->readIdLong("Elite", logFields.pilotCost[3]));
    Assert(read == 0, read, "Could not read Elite pilot in purchasing file.", nullptr);
    delete purchase;
  }
  LogInvScreen* lab = labScreen();
  lab->selectedMech = nullptr;
  lab->selectedVehicle = nullptr;
  int32_t fileMission = 0;
  int32_t scratch = 0;
  if (events.MPlayer == nullptr) {
    result = file.readIdLong("MissionNumber", fileMission);
    if (result == 0)
      logFields.missionNumber = fileMission;
    else
      fileMission = -1;
    result = file.seekBlock("ResourcePoints");
    Assert(result == 0, 0, " could not find Resource Points ", nullptr);
    uint32_t points = 0;
    result = file.readIdULong("numPoints", points);
    Assert(result == 0, 0, " Could not find resource points in campaign file ", nullptr);
    ResourcePoints = int32_t(points);
    scratch = int32_t(points);
  } else {
    result = file.seekBlock("Multiplayer");
    Assert(result == 0, 0, "This is not a multiplayer file!", nullptr);
    result = file.readIdString("MissionName", logFields.networkMission, 0x7f);
    Assert(result == 0, 0, "No mission file in save game file!", nullptr);
    result = file.readIdULong("PlanningTime", logFields.planningTime);
    if (result != 0) logFields.planningTime = logFields.defaultPlanningTime;
    const int32_t team = networkTeam();  // MPlayer +0x2f8
    const int32_t homeTeam = networkHomeTeamCount();  // 0x006f5371
    const int32_t points = int32_t(crtAtol(campaignHooks.mpResourceText(team)));
    // FIX (A): docs/fixes.md (Logistics::loadCampaign): no player on the home team (the original divides by zero)
    ResourcePoints = homeTeam != 0 ? points / homeTeam : points;
    result = file.seekBlock("MPQuickStart");
    if (result == 0) {
      events.mission->scenarioId = -1;
      events.mission->movieId = 0;
      getCurrentMission();
      loadQuickStart(&file);
      quickStart = true;
    }
  }
  if (events.MPlayer == nullptr && !quickStart) {
    int32_t count = 0;
    int32_t index = 0;
    char profile[0x50];
    result = file.seekBlock("Warriors");
    if (result == 0) {
      result = readCount(file, "NumWarriors", count);
      Assert(result == 0, 0, " could not read warrior count ", nullptr);
      scratch = count;
      for (index = 0; index < count; ++index) {
        std::snprintf(profile, sizeof profile, "Warrior%d", index);
        result = file.seekBlock(profile);
        Assert(result == 0, 0, " could not find warrior block ", nullptr);
        result = file.readIdString("Profile", profile, 0x4f);
        if (result == 0) {
          logFields.warriorsA->addWarrior(profile, 1);
        } else {
          uint32_t packet = 0;
          result = file.readIdULong("PacketNum", packet);
          Assert(result == 0, 0, " could not find warrior Data ", nullptr);
          logFields.warriorsA->addWarrior(&campaign, int32_t(packet) + 1, 1);
        }
      }
    }
    result = file.seekBlock("AssWarriors");
    if (result == 0) {
      int32_t assigned = 0;
      result = readCount(file, "NumAssWarriors", assigned);
      Assert(result == 0, 0, " could not read Assigned warrior count ", nullptr);
      for (index = scratch; index < scratch + assigned; ++index) {
        std::snprintf(profile, sizeof profile, "Warrior%d", index);
        result = file.seekBlock(profile);
        Assert(result == 0, 0, " could not find warrior block ", nullptr);
        result = file.readIdString("Profile", profile, 0x4f);
        if (result == 0) {
          logFields.warriorsA->addWarrior(profile, 1);
        } else {
          uint32_t packet = 0;
          result = file.readIdULong("PacketNum", packet);
          Assert(result == 0, 0, " could not find warrior Data ", nullptr);
          logFields.warriorsB->addWarrior(&campaign, int32_t(packet) + 1, 0);
        }
      }
    }
    int32_t mechBase = 0;
    int32_t vehicleStale = 0;
    result = file.seekBlock("Mechs");
    if (result == 0) {
      result = readCount(file, "NumMechs", count);
      Assert(result == 0, 0, " could not read mech count ", nullptr);
      mechBase = count;
      for (index = 0; index < count; ++index) {
        std::snprintf(profile, sizeof profile, "Mech%d", index);
        result = file.seekBlock(profile);
        Assert(result == 0, 0, " could not find mech block ", nullptr);
        result = file.readIdString("Profile", profile, 0x4f);
        if (result == 0) {
          int32_t available = 0;
          if (file.readIdLong("NumAvailable", available) != 0) available = 1;
          for (int32_t i = 0; i < available; ++i) logFields.mechsA->addMech(profile, 0, 1, 1);
        } else {
          uint32_t packet = 0;
          result = file.readIdULong("PacketNum", packet);
          Assert(result == 0, 0, " could not find Mech Data ", nullptr);
          int32_t available = 0;
          if (file.readIdLong("NumAvailable", available) != 0) available = 1;
          for (int32_t i = 0; i < available; ++i) logFields.mechsA->addMech(&campaign, int32_t(packet) + 1);
        }
      }
    }
    result = file.seekBlock("AssMechs");
    if (result == 0) {
      int32_t assigned = 0;
      result = readCount(file, "NumAssMechs", assigned);
      Assert(result == 0, 0, " could not read assigned mech count ", nullptr);
      for (index = mechBase; index < mechBase + assigned; ++index) {
        std::snprintf(profile, sizeof profile, "Mech%d", index);
        result = file.seekBlock(profile);
        Assert(result == 0, 0, " could not find mech block ", nullptr);
        result = file.readIdString("Profile", profile, 0x4f);
        if (result == 0) {
          logFields.mechsA->addMech(profile, 0, 1, 1);
        } else {
          uint32_t packet = 0;
          result = file.readIdULong("PacketNum", packet);
          Assert(result == 0, 0, " could not find Mech Data ", nullptr);
          logFields.mechsB->addMech(&campaign, int32_t(packet) + 1);
        }
      }
    }
    result = file.seekBlock("Vehicles");
    if (result == 0) {
      result = readCount(file, "NumVehicles", count);
      Assert(result == 0, 0, " could not read vehicle count ", nullptr);
      vehicleStale = count;
      for (index = 0; index < count; ++index) {
        std::snprintf(profile, sizeof profile, "Vehicle%d", index);
        result = file.seekBlock(profile);
        Assert(result == 0, 0, " could not find Vehicle block ", nullptr);
        result = file.readIdString("Profile", profile, 0x4f);
        if (result == 0) {
          int32_t available = 0;
          if (file.readIdLong("NumAvailable", available) != 0) available = 1;
          for (int32_t i = 0; i < available; ++i) logFields.vehiclesA->addVehicle(profile, 0, 0, 1);
        } else {
          uint32_t packet = 0;
          result = file.readIdULong("PacketNum", packet);
          Assert(result == 0, 0, " could not find vehicle Data ", nullptr);
          int32_t available = 0;
          if (file.readIdLong("NumAvailable", available) != 0) available = 1;
          int32_t assigned = 0;
          FitIniFile vehicle;
          result = campaign.seekPacket(int32_t(packet) + 1);
          Assert(result == 0, 0, " Vehicle Packet Not Found ", nullptr);
          size = uint32_t(campaign.getPacketSize());
          result = vehicle.open(&campaign, size, 0x32);
          Assert(result == 0, 0, " Vehicle file could not open ", nullptr);
          uint32_t read = uint32_t(vehicle.seekBlock("General"));
          Assert(read == 0, read, "Failed General Block in Vehicle", nullptr);
          if (vehicle.readIdBoolean("Assigned", assigned) != 0) assigned = 0;
          for (int32_t i = 0; i < available; ++i) {
            result = campaign.seekPacket(int32_t(packet) + 1);
            Assert(result == 0, 0, " Vehicle Packet Not Found ", nullptr);
            LogVehicleList* list = assigned == 0 ? logFields.vehiclesA : logFields.vehiclesB;
            list->addVehicle(&campaign, int32_t(packet) + 1);
          }
        }
      }
    }
    result = file.seekBlock("AssVehicles");
    if (result == 0) {
      int32_t assigned = 0;
      result = readCount(file, "NumAssVehicles", assigned);
      Assert(result == 0, 0, " could not read vehicle count ", nullptr);
      const int32_t first = vehicleStale;
      for (index = first; index < first + assigned; ++index) {
        std::snprintf(profile, sizeof profile, "Vehicle%d", index);
        result = file.seekBlock(profile);
        Assert(result == 0, 0, " could not find Vehicle block ", nullptr);
        result = file.readIdString("Profile", profile, 0x4f);
        if (result == 0) {
          logFields.vehiclesA->addVehicle(profile, 0, 0, 1);
        } else {
          uint32_t packet = 0;
          result = file.readIdULong("PacketNum", packet);
          Assert(result == 0, 0, " could not find vehicle Data ", nullptr);
          LogVehicle* vehicle = logFields.vehiclesB->addVehicle(&campaign, int32_t(packet) + 1);
          if (keepPilots != 0 || fromStart != 0) vehicle->deployed = 0;
        }
      }
    }
  }
  {
    FitIniFile components;
    FullPathFileName componentPath;
    componentPath.init(objectPath, "allcomp", ".fit");
    uint32_t read = uint32_t(components.open(componentPath.fullName, READ, 0x32));
    Assert(read == 0, read, " Couldn't find allcomp.fit ", nullptr);
    result = components.seekBlock("Components");
    Assert(result == 0, 0, " could not read component block ", nullptr);
    int32_t count = 0;
    result = readCount(components, "NumComponents", count);
    Assert(result == 0, 0, " could not read component count ", nullptr);
    for (int32_t index = 0; index < count; ++index) {
      char label[20];
      std::snprintf(label, sizeof label, "Componant%d", index);
      result = components.seekBlock(label);
      Assert(result == 0, 0, " could not read component entry in allcomp ", nullptr);
      uint8_t masterId;
      result = components.readIdUChar("ComponantID", masterId);
      Assert(result == 0, 0, " could not read component entry in allcomp ", nullptr);
      LogInventoryStat* stat = logFields.inventory->createStat(uint8_t(index), 0, 0, 0, 0, 0, 0xff);
      logFields.inventory->addItem(masterId, stat, index);
      logFields.inventory->loadDescription(logFields.inventory->getIndexFromMasterID(masterId), nullptr);
    }
  }
  result = file.seekBlock("Components");
  if (result == 0) {
    int32_t count = 0;
    result = readCount(file, "NumComponents", count);
    Assert(result == 0, 0, " could not read component count ", nullptr);
    for (int32_t index = 0; index < count; ++index) {
      char label[20];
      std::snprintf(label, sizeof label, "Componant%d", index);
      result = file.seekBlock(label);
      if (result != 0) return result;
      uint8_t masterId;
      result = file.readIdUChar("ComponantID", masterId);
      if (result != 0) return result;
      int32_t available = 0;
      result = file.readIdLong("NumAvailable", available);
      if (result != 0) return result;
      InventoryList* inventory = logFields.inventory;
      if (inventory->getIndexFromMasterID(masterId) == -1) {
        LogInventoryStat* stat = inventory->createStat(uint8_t(index), 0, 0, 0, int16_t(available), int16_t(available), 0xff);
        inventory->addItem(masterId, stat, index);
        inventory->loadDescription(inventory->getIndexFromMasterID(masterId), nullptr);
      } else {
        inventory->addCountToItem(available, masterId);
      }
    }
  }
  if (fromStart == 0 && keepPilots == 0) {
    logFields.warriorsB->heal(1);
    logFields.warriorsA->heal(2);
  }
  Mission* current = events.mission;
  const int32_t missionNumber = logFields.missionNumber;
  if (missionNumber == fileMission || fromStart != 0 || events.MPlayer != nullptr) {
    current->scenarioId = missionNumber;
    current->movieId = missionNumber + 1;
    getCurrentMission();
  } else {
    const char* previous = missionNumber - 1 == -1 ? current->scenarios[current->scenarioId] : current->scenarios[missionNumber - 1];
    FullPathFileName resultPath;
    resultPath.init(savePath, previous, ".pkk");
    PacketFile& results = *::new (resultsFrame) PacketFile;
    results.usesCheckSum = 1;
    result = results.open(resultPath.fullName, READ, 0x32);
    if (result != 0) {
      results.~PacketFile();
      return result;
    }
    result = results.seekPacket(0);
    Assert(result == 0, 0, " could not find mission result file ", nullptr);
    size = uint32_t(results.getPacketSize());
    result = file.open(&results, size, 0x32);
    Assert(result == 0, 0, " could not open mission result file ", nullptr);
    result = file.seekBlock("General");
    Assert(result == 0, 0, " could not find General Block in mission file ", nullptr);
    result = file.readIdString("purchaseFile", logFields.purchaseFile, 0x7f);
    Assert(result == 0, 0, " cound not read purchasing file in campain file ", nullptr);
    result = file.seekBlock("ResourcePoints");
    Assert(result == 0, 0, " could not find Resource Points ", nullptr);
    uint32_t points = 0;
    result = file.readIdULong("numPoints", points);
    Assert(result == 0, 0, " Could not find resource points in mission file ", nullptr);
    ResourcePoints = int32_t(points) + ResourcePoints;
    int32_t count = 0;
    result = file.seekBlock("Warriors");
    if (result == 0) {
      result = readCount(file, "NumWarriors", count);
      Assert(result == 0, 0, " could not read warrior count ", nullptr);
      for (int32_t index = 0; index < count; ++index) {
        char profile[0x50];
        std::snprintf(profile, sizeof profile, "Warrior%d", index);
        result = file.seekBlock(profile);
        Assert(result == 0, 0, " could not find warrior block ", nullptr);
        result = file.readIdString("Profile", profile, 0x4f);
        if (result == 0) {
          Assert(false, 0, " Somehow game write out a profile instead of a packet ! ", nullptr);
        } else {
          uint32_t packet = 0;
          result = file.readIdULong("PacketNum", packet);
          Assert(result == 0, 0, " could not find warrior Data ", nullptr);
          LogWarriorList* list = logFields.warriorsB;
          if (list->replaceWarrior(&results, int32_t(packet) + 1) == 5) list->addWarrior(&results, int32_t(packet) + 1, 0);
        }
      }
    }
    result = file.seekBlock("Mechs");
    if (result == 0) {
      result = readCount(file, "NumMechs", count);
      Assert(result == 0, 0, " could not read mech count ", nullptr);
      for (int32_t index = 0; index < count; ++index) {
        char profile[0x50];
        std::snprintf(profile, sizeof profile, "Mech%d", index);
        result = file.seekBlock(profile);
        Assert(result == 0, 0, " could not find mech block ", nullptr);
        result = file.readIdString("Profile", profile, 0x4f);
        if (result == 0) {
          logFields.mechsB->addMech(profile, 0, 1, 1);
        } else {
          int32_t assigned = 1;
          uint32_t packet = 0;
          result = file.readIdULong("PacketNum", packet);
          Assert(result == 0, 0, " could not find Mech Data ", nullptr);
          FitIniFile mechFile;
          uint32_t read = uint32_t(results.seekPacket(int32_t(packet) + 1));
          Assert(read == 0, read, "could not find mech packet in save file", nullptr);
          size = uint32_t(results.getPacketSize());
          read = uint32_t(mechFile.open(&results, size, 0x32));
          Assert(read == 0, read, "could not open mech packet in save file", nullptr);
          read = uint32_t(mechFile.seekBlock("General"));
          Assert(read == 0, read, "could not find [General] block in mech packet in save file", nullptr);
          read = uint32_t(mechFile.readIdBoolean("Assigned", assigned));
          Assert(read == 0, read, "could not find Assigned variable in [General] block in mech packet in save file", nullptr);
          mechFile.close();
          LogMechList* list;
          if (assigned == 0) {
            list = logFields.mechsA;
          } else {
            list = logFields.mechsB;
            if (list->replaceMech(&results, int32_t(packet) + 1) != 5) continue;
          }
          list->addMech(&results, int32_t(packet) + 1);
        }
      }
    }
    LogVehicleList* vehicles = logFields.vehiclesB;
    LogVehicle* vehicle = vehicles->head;
    while (vehicle != nullptr && vehicle->deployed != 0) {
      vehicles->removeVehicle(vehicle);
      vehicle = vehicles->head;
    }
    LogMechList* mechs = logFields.mechsB;
    int32_t shifted = 0;
    for (int32_t index = 0; index < mechs->count; ++index) {
      LogMech* mech = nullptr;
      mechs->getMechInfo(index, &mech);
      if (mech->notMineYet != 0) ++shifted;
    }
    shiftPilots(0, shifted);
    mechs = logFields.mechsB;
    int32_t pilotIndex = 0;
    for (int32_t index = 0; index < mechs->count; ++index) {
      LogMech* mech = nullptr;
      mechs->getMechInfo(index, &mech);
      if (mech->notMineYet != 0) {
        mech->notMineYet = 0;
        mech->pilot = pilotIndex;
        ++pilotIndex;
      }
    }
    int32_t at = 0;
    if (0 < mechs->count) {
      do {
        LogMech* mech = nullptr;
        mechs->getMechInfo(at, &mech);
        LogWarrior* warrior = nullptr;
        logFields.warriorsB->getWarriorInfo(mech->pilot, warrior);
        Assert(warrior != nullptr, 0, " Warrior in an assigned mech is NULL ", nullptr);
        if (warrior->ejected == 0 || !(warrior->health > 0.0f)) {
          ++at;
        } else {
          mechs->extractMech(at, &mech);
          logFields.warriorsB->extractWarrior(mech->pilot, warrior);
          shiftPilots(mech->pilot, -1);
          mech->pilot = -1;
          mech->deployed = 0;
          mech->assigned = 0;
          warrior->ejected = 0;
          warrior->assigned = 0;
          logFields.mechsA->addMech(mech, 1);
          mech->calcPilotModifier();
          logFields.warriorsA->addWarrior(warrior, 1);
          at = 0;
        }
        mechs = logFields.mechsB;
      } while (at < mechs->count);
    }
    at = 0;
    if (0 < logFields.mechsB->count) {
      do {
        LogMech* mech = nullptr;
        logFields.mechsB->getMechInfo(at, &mech);
        LogWarrior* warrior = nullptr;
        logFields.warriorsB->getWarriorInfo(mech->pilot, warrior);
        Assert(warrior != nullptr, 0, " Warrior in an assigned mech is NULL ", nullptr);
        if (!(warrior->health > 0.0f || warrior->health < 0.0f)) {
          logFields.mechsB->extractMech(at, &mech);
          logFields.warriorsB->extractWarrior(mech->pilot, warrior);
          shiftPilots(mech->pilot, -1);
          mech->pilot = -1;
          mech->deployed = 0;
          mech->assigned = 0;
          warrior->ejected = 0;
          warrior->assigned = 0;
          logFields.mechsA->addMech(mech, 1);
          logFields.warriorsA->addWarrior(warrior, 1);
          mech->calcPilotModifier();
          at = 0;
        } else {
          ++at;
        }
      } while (at < logFields.mechsB->count);
    }
    result = file.seekBlock("Components");
    if (result == 0) {
      result = readCount(file, "NumComponents", count);
      Assert(result == 0, 0, " could not read component count ", nullptr);
      for (int32_t index = 0; index < count; ++index) {
        char label[32];
        std::snprintf(label, sizeof label, "Componant%d", index);
        uint32_t read = uint32_t(file.seekBlock(label));
        Assert(read == 0, read, "Could not find Component Block", nullptr);
        uint8_t masterId;
        read = uint32_t(file.readIdUChar("ComponantID", masterId));
        Assert(read == 0, read, "Could not find Component Master ID", nullptr);
        int32_t available = 0;
        read = uint32_t(file.readIdLong("NumAvailable", available));
        Assert(read == 0, read, "Could not find Component numAvailable", nullptr);
        logFields.inventory->addCountToItem(available, masterId);
      }
    }
    if (keepPilots == 0) logFields.warriorsB->heal(1);
    results.close();
    results.~PacketFile();
  }
  if (events.MPlayer == nullptr) {
    FitIniFile master;
    FullPathFileName masterPath;
    masterPath.init(missionPath, missionName, ".fit");
    result = master.open(masterPath.fullName, READ, 0x32);
    Assert(result == 0, 0, " could not open master mission file ", nullptr);
    result = master.seekBlock("OpInfo");
    Assert(result == 0, 0, " could not find operation information in master mission file ", nullptr);
    int32_t operationNumber = 0;
    int32_t missionInFile = 0;
    std::snprintf(text, sizeof text, "Scenario%iOperation", LastLogisticsMissionState);
    result = master.readIdLong(text, operationNumber);
    Assert(result == 0, 0, " could not find operation number in master mission file ", nullptr);
    std::snprintf(text, sizeof text, "Scenario%iMission", LastLogisticsMissionState);
    result = master.readIdLong(text, missionInFile);
    Assert(result == 0, 0, " could not find mission number in master mission file ", nullptr);
    char* purchase = setUpCampaignPurchasing(logFields.purchaseFile, &campaign);
    if (LastLogisticsMissionState < logFields.missionNumber && keepPilots == 0) {
      setUpOldPurchasing(purchase);
      // FIX (A): docs/fixes.md (Logistics::loadCampaign): the string's buffer is 72 bytes in the original, its size 199
      char format[200];
      cLoadString(thisInstance, events.CurPlanet == 0 ? 0x37a : 0x386, format, 199);
      std::snprintf(text, sizeof text, format, operationNumber, missionInFile);
      if (campaignHooks.saveCampaign != nullptr)
        campaignHooks.saveCampaign(text);
      else
        saveCampaign(text);
    }
    logisticsHeap->free(purchase);
    LogWarriorList* warriors = logFields.warriorsA;
    int32_t at = 0;
    if (0 < warriors->count) {
      do {
        LogWarrior* warrior = nullptr;
        warriors->getWarriorInfo(at, warrior);
        if (warrior == nullptr || warrior->status != 4) {
          ++at;
        } else {
          // FIX (A): docs/fixes.md (Logistics::loadCampaign): the original reads the removed warrior's descIndex from its freed block
          const int32_t descIndex = warrior->descIndex;
          warriors->removeWarrior(uint8_t(warrior->id));
          setPurPilotStatus(logFields.purchasePilots, descIndex, 2);
          at = 0;
        }
      } while (at < warriors->count);
    }
    campaignHooks.createPurVehiclePane(logFields.purchaseScreen, 0);
  } else {
    campaignHooks.setUpMPPurchasing(logFields.purchaseFile);
    campaignHooks.createPurVehiclePane(logFields.purchaseScreen, 0);
  }
  campaign.close();
  lab = labScreen();
  campaignHooks.createMechInvBlock(lab);
  campaignHooks.createPilotInvBlock(lab);
  campaignHooks.createCompInvBlock(lab);
  campaignHooks.createVhclInvBlock(lab);
  logScreenHooks.setUpInventory(lab, 0);
  campaignHooks.createVehiclePane(lab);
  return 0;
}
