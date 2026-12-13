#include "logistics/misslog.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Inifile.h"
#include "Lib/Packet.h"
#include "Lib/win32file.h"
#include "Object/gvehicl.h"
#include "Object/mech.h"
#include "Object/mover.h"
#include "Object/objque.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Terrain/terrain.h"
#include "Terrain/terrmap.h"
#include "crt/ftol.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "logistics/loggen.h"
#include "logistics/logistics.h"
#include "mission/mission.h"
#include "mission/scenario.h"

// MCX.EXE 2.99.7.2601 @ 0x0079f90c componentComment (the lines the starting FIT writes before each component), 0x0079f9d4 componentId
namespace {
struct ComponentRow {
  const char* comment;
  uint8_t id;
};
constexpr ComponentRow kComponents[50] = {
    {"// Medium Pulse Laser (IS) ", 144},
    {"// Medium Pulse Laser (Clan)", 153},
    {"// Short-Range Missile/2 (IS) ", 123},
    {"// Short-Range Missile/2 (CLAN)", 133},
    {"// Medium Laser (IS)", 143},
    {"// Streak Short-Range Missile/2 (IS) ", 125},
    {"// Streak Short-Range Missile/2 (Clan)", 135},
    {"// Flamer (IS) ", 147},
    {"// Flamer (Clan)", 155},
    {"// Heavy Autocannon (IS) ", 102},
    {"// Heavy Ultra AC (Clan)", 112},
    {"// Large Pulse Laser (IS) ", 142},
    {"// Medium ER Laser (Clan)", 152},
    {"// Large Pulse Laser (Clan)", 151},
    {"// Large Laser (IS)", 140},
    {"// Medium Autocannon (IS) ", 101},
    {"// Medium Ultra AC (Clan)", 111},
    {"// Particle Projector Cannon (IS) ", 145},
    {"// Long-Range Missile/5 (IS) ", 120},
    {"// Long-Range Missile/5 (CLAN)", 130},
    {"// Light Autocannon (IS) ", 100},
    {"// Light Ultra Autocannon (IS) ", 103},
    {"// Light Ultra AC (Clan)", 110},
    {"// Large ER Laser (IS) ", 141},
    {"// Large ER Laser (Clan)", 150},
    {"// ER Particle Projector Cannon (IS) ", 146},
    {"// Gauss Rifle (IS) ", 104},
    {"// Gauss Rifle (Clan)", 113},
    {"// ER Particle Projector (Clan)", 154},
    {"// Sensor (Basic) (IS) ", 13},
    {"// Sensor (Basic) (Clan)", 16},
    {"// Sensor (Intermediate) (IS) ", 14},
    {"// Sensor (Advanced) (IS) ", 15},
    {"// Sensor (Advanced) (Clan)", 17},
    {"// Beagle Probe (IS) ", 37},
    {"// Guardian ECM (IS) ", 38},
    {"// ECM Suite (Clan) ", 42},
    {"// Active Probe (Clan) ", 43},
    {"// Heavy Gauss Cannon (IS) ", 98},
    {"// Light Gauss Cannon (IS) ", 99},
    {"// Light LBX AutoCannon (IS) ", 107},
    {"// Medium LBX AutoCannon (IS) ", 108},
    {"// Heavy LBX AutoCannon (IS) ", 109},
    {"// Light LBX AutoCannon (Clan) ", 116},
    {"// Medium LBX AutoCannon (Clan) ", 117},
    {"// Heavy LBX AutoCannon (Clan) ", 118},
    {"// Heavy Thunderbolt ", 126},
    {"// Large X Pulse Laser ", 139},
    {"// Long Tom ", 160},
    {"// Sniper Cannon ", 161},
};
}

namespace {
uint8_t ftolByte(double v) { return uint8_t(crt_ftol(v)); }
char ftolChar(double v) { return char(crt_ftol(v)); }

const char* const kBodyBlocks[8] = {"Head",    "CenterTorso", "LeftTorso", "RightTorso",
                                    "LeftArm", "RightArm",    "LeftLeg",   "RightLeg"};
const char* const kVehicleBlocks[5] = {"Front", "Left", "Right", "Rear", "Turret"};

// 0x00711cd0, 0x00712380: the item loops
void writeItems(FitIniFile& fit, Mover* m) {
  char block[128];
  const MoverInventoryItem* items = m->inventory;
  int32_t i = 0;
  const int32_t numOther = m->numOther;
  for (; i < numOther; ++i) {
    std::sprintf(block, "Item:%d", i);
    fit.writeBlock(block);
    fit.writeIdUChar("MasterID", items[i].masterId);
  }
  const int32_t weaponsEnd = numOther + m->numWeapons;
  for (; i < weaponsEnd; ++i) {
    std::sprintf(block, "Item:%d", i);
    fit.writeBlock(block);
    fit.writeIdUChar("MasterID", items[i].masterId);
    fit.writeIdUChar("FacesForward", items[i].facesForward);
  }
  const int32_t ammoEnd = numOther + m->numAmmos + m->numWeapons;
  for (; i < ammoEnd; ++i) {
    std::sprintf(block, "Item:%d", i);
    fit.writeBlock(block);
    fit.writeIdUChar("MasterID", items[i].masterId);
    fit.writeIdLong("Amount", int32_t(items[i].amount));
  }
}

float engineTonnageOf(const Mover* m) {
  float v;
  std::memcpy(&v, m->field150 + 0x18, 4);
  return v;
}
uint32_t engineRatingOf(const Mover* m) {
  uint32_t v;
  std::memcpy(&v, m->field150 + 0x1c, 4);
  return v;
}
float armorTonnageOf(const Mover* m) {
  float v;
  std::memcpy(&v, m->field104 + 4, 4);
  return v;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00711140 ?destroyAllFITFiles@@YAXPAD@Z (destroyAllFITFiles)
// FIX (A): docs/fixes.md (destroyAllFITFiles): _findfirst and _findnext are the folder's entries ending ".fit".
void destroyAllFITFiles(const char* path) {
  std::vector<std::string> names;
  for (const std::string& name : win32::listDirectory(path)) {
    if (name.size() < 4) continue;
    std::string ext = name.substr(name.size() - 4);
    for (char& c : ext)
      if (c >= 'A' && c <= 'Z') c = char(c + 0x20);
    if (ext == ".fit") names.push_back(name);
  }
  for (const std::string& name : names) {
    char full[0x1000];
    std::snprintf(full, sizeof full, "%s%s", path, name.c_str());
    win32::DeleteFileA(full);
  }
}

// MCX.EXE 2.99.7.2601 @ 0x007111e0 ?missionResultsStartingFitWriter@MissionLogisticsBridge@@QAEJPAD@Z
int32_t MissionLogisticsBridge::missionResultsStartingFitWriter(const char* param_1) {
  Scenario* scenario = events.scenario;
  FullPathFileName fitPath;
  fitPath.init(saveTempPath, param_1, ".fit");
  FitIniFile fit;
  int32_t lVar1 = fit.create(fitPath.fullName);
  if (lVar1 != 0) return lVar1;
  fit.writeBlock("Planet");
  fit.writeIdLong("Setting", events.CurPlanet);
  fit.writeBlock("General");
  fit.writeIdString("PurchaseFile", events.CurPlanet == 0 ? "purchase" : "xpur");
  fit.writeBlock("ResourcePoints");
  fit.writeIdULong("numPoints", uint32_t(scenario->getResourcePoints()));
  fit.writeBlock("Warriors");
  const uint32_t result = events.scenarioResult;
  const int32_t homeAlignment = homeTeam->alignment;
  // 0x007111e0: the pilot loops' test
  auto pilotWrites = [&](MechWarrior* w) {
    Mover* v = w->vehicle;
    if (v->objectClass != 2) return false;
    if (int32_t(w->alignment) != homeAlignment) return false;
    if (v->localMoverId == -1) return false;
    return w->notMineYet == 0 || result >= 4;
  };
  uint32_t count = 0;
  for (int32_t i = 1; i <= scenario->numWarriors; ++i)
    if (pilotWrites(scenario->warriors[i])) ++count;
  fit.writeIdULong("NumWarriors", count);
  const uint32_t warriorCount = count;
  uint32_t packet = 0;
  char block[12], tpak[80];
  for (int32_t i = 1; i <= scenario->numWarriors; ++i) {
    MechWarrior* w = scenario->warriors[i];
    if (!pilotWrites(w)) continue;
    std::sprintf(block, "Warrior%d", packet);
    fit.writeBlock(block);
    fit.writeIdULong("PacketNum", packet);
    std::sprintf(tpak, "tpak%d", packet);
    const int32_t rc = missionResultsWarriorProfileWriter(tpak, w);
    if (rc != 0) return rc;
    ++packet;
  }
  fit.writeBlock("Mechs");
  auto mechWrites = [&](BaseObject* o) {
    auto* m = static_cast<BattleMech*>(o);
    if (m->objectClass != 2) return false;
    if (m->getAlignment() != homeAlignment) return false;
    if (m->localMoverId == -1) return false;
    return m->notMineYet == 0 || result > 3;
  };
  uint32_t mechs = 0;
  for (BaseObject* o = innerSphereMechList->head; o != nullptr; o = o->queueNext)
    if (mechWrites(o)) ++mechs;
  TacticalMap* map = Terrain::terrainTacticalMap;
  for (int32_t i = 0; i < map->numSalvage; ++i)
    if (map->salvage[i] != nullptr && map->salvage[i]->objectClass == 2) ++mechs;
  fit.writeIdULong("NumMechs", mechs);
  int32_t mechIndex = 0;
  packet = warriorCount;
  for (BaseObject* o = innerSphereMechList->head; o != nullptr; o = o->queueNext) {
    if (!mechWrites(o)) continue;
    std::sprintf(block, "Mech%d", mechIndex);
    fit.writeBlock(block);
    fit.writeIdULong("PacketNum", packet);
    std::sprintf(tpak, "tpak%d", packet);
    const int32_t rc = missionResultsMechProfileWriter(tpak, static_cast<BattleMech*>(o), 0);
    if (rc != 0) return rc;
    ++mechIndex;
    ++packet;
  }
  for (int32_t i = 0; i < map->numSalvage; ++i) {
    auto* m = static_cast<BattleMech*>(map->salvage[i]);
    if (m == nullptr || m->objectClass != 2) continue;
    std::sprintf(block, "Mech%d", mechIndex);
    fit.writeBlock(block);
    fit.writeIdULong("PacketNum", packet);
    m->notMineYet = 0;
    std::sprintf(tpak, "tpak%d", packet);
    lVar1 = missionResultsMechProfileWriter(tpak, m, 1);
    if (lVar1 != 0) return lVar1;
    ++mechIndex;
    ++packet;
  }
  fit.writeIdULong("NumVehicles", 0);
  fit.writeBlock("Components");
  fit.writeIdULong("NumComponents", 0x32);
  for (int32_t c = 0; c < 50; ++c) {
    std::sprintf(tpak, "Componant%d", c);
    fit.writeBlock(tpak);
    fit.writeLine(kComponents[c].comment);
    fit.writeIdUChar("ComponantId", kComponents[c].id);
    int32_t total = 0;
    for (int32_t i = 0; i < map->numSalvage; ++i) {
      if (map->salvage[i] == nullptr) continue;
      for (SalvageItem* s = map->salvage[i]->getSalvage(); s != nullptr; s = s->next)
        if (s->field00 == kComponents[c].id) total += s->field01;
    }
    fit.writeIdLong("NumAvailable", total);
  }
  fit.close();
  FullPathFileName pkkPath;
  pkkPath.init(savePath, param_1, ".pkk");
  PacketFile pkk;
  pkk.create(pkkPath.fullName);
  const int32_t packets = int32_t(uint32_t(mechs) + warriorCount);
  pkk.reserve(packets + 1, 1);
  File in;
  lVar1 = in.open(fitPath.fullName, READ, 0x32);
  if (lVar1 != 0) return lVar1;
  uint32_t size = in.fileSize();
  uint8_t* buffer = static_cast<uint8_t*>(std::malloc(size));
  in.read(buffer, int32_t(size));
  pkk.writePacket(0, buffer, int32_t(size), 2);
  std::free(buffer);
  in.close();
  for (int32_t i = 0; i < packets;) {
    std::sprintf(block, "tpak%d", i);
    FullPathFileName part;
    part.init(saveTempPath, block, ".fit");
    const int32_t rc = in.open(part.fullName, READ, 0x32);
    if (rc != 0) return rc;
    size = in.fileSize();
    buffer = static_cast<uint8_t*>(std::malloc(size));
    in.read(buffer, int32_t(size));
    ++i;
    pkk.writePacket(i, buffer, int32_t(size), 2);
    in.close();
    std::free(buffer);
  }
  pkk.close();
  win32::DeleteFileA(fitPath.fullName);
  for (int32_t i = 0; i < packets; ++i) {
    std::sprintf(block, "tpak%d", i);
    FullPathFileName part;
    part.init(saveTempPath, block, ".fit");
    win32::DeleteFileA(part.fullName);
  }
  FullPathFileName bridge;
  bridge.init(saveTempPath, "bridge", ".fit");
  win32::DeleteFileA(bridge.fullName);
  for (int32_t i = 0; i < 12; ++i) {
    std::sprintf(block, "mech%04d", i);
    FullPathFileName mech;
    mech.init(saveTempPath, block, ".fit");
    win32::DeleteFileA(mech.fullName);
    std::sprintf(block, "warr%04d", i);
    FullPathFileName warrior;
    warrior.init(saveTempPath, block, ".fit");
    win32::DeleteFileA(warrior.fullName);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00711cd0 ?missionResultsMechProfileWriter@MissionLogisticsBridge@@QAEJPADPAVBattleMech@@H@Z
int32_t MissionLogisticsBridge::missionResultsMechProfileWriter(const char* name, BattleMech* mech, int32_t salvaged) {
  FullPathFileName path;
  path.init(saveTempPath, name, ".fit");
  FitIniFile fit;
  const int32_t rc = fit.create(path.fullName);
  if (rc != 0) return rc;
  fit.writeBlock("Header");
  fit.writeIdString("FileType", "MechProfile");
  fit.writeBlock("General");
  fit.writeIdString("MechType", mech->ifaceString);
  fit.writeIdString("Name", mech->ifaceName);
  fit.writeIdFloat("CurTonnage", mech->getTonnage());
  fit.writeIdString("icon", mech->name);
  fit.writeIdChar("Status", char(mech->status));
  fit.writeIdULong("Chassis", uint32_t(mech->getObjectType()->objTypeNum));
  fit.writeIdLong("Pilot", mech->pilotId == -1 ? -8 : mech->pilotId);
  fit.writeIdBoolean("Assigned", salvaged == 0);
  fit.writeIdBoolean("NotMineYet", mech->notMineYet);
  fit.writeIdLong("DescIndex", mech->descIndex);
  fit.writeIdLong("NameIndex", mech->nameIndex);
  fit.writeIdLong("NameVariant", mech->nameVariant);
  fit.writeBlock("Engine");
  fit.writeIdFloat("Tonnage", engineTonnageOf(mech));
  fit.writeIdULong("Rating", engineRatingOf(mech));
  fit.writeIdUChar("MaxRunSpeed", ftolByte(mech->maxMoveSpeed));
  fit.writeBlock("Armor");
  fit.writeIdUChar("Type", mech->field104[0]);
  fit.writeIdFloat("Tonnage", armorTonnageOf(mech));
  static const char* const kPlates[11] = {"Head",      "CenterTorso", "LeftTorso", "RightTorso",
                                          "LeftArm",   "RightArm",    "LeftLeg",   "RightLeg",
                                          "RearCenterTorso", "RearLeftTorso", "RearRightTorso"};
  auto* plates = static_cast<MoverArmorLocation*>(mech->armor);
  fit.writeBlock("MaxArmorPoints");
  for (int32_t k = 0; k < 11; ++k) fit.writeIdUChar(kPlates[k], plates[k].max);
  fit.writeBlock("CurArmorPoints");
  for (int32_t k = 0; k < 11; ++k) fit.writeIdUChar(kPlates[k], ftolByte(plates[k].cur));
  fit.writeBlock("InventoryInfo");
  fit.writeIdUChar("NumOther", mech->numOther);
  fit.writeIdUChar("NumWeapons", mech->numWeapons);
  fit.writeIdUChar("NumAmmo", mech->numAmmos);
  char key[128];
  for (int32_t k = 0; k < 8; ++k) {
    MoverBodyLocation& body = mech->body[k];
    fit.writeBlock(kBodyBlocks[k]);
    fit.writeIdUChar("CASE", body.field00[0]);
    fit.writeIdUChar("CurInternalStructure", ftolByte(body.curStructure));
    fit.writeIdUChar("HotSpotNumber", body.field10);
    const int32_t spaces = NumLocationCriticalSpaces[k];
    for (int32_t j = 0; j < spaces; ++j) {
      std::sprintf(key, "Component:%d", j);
      const MechCriticalSpace* space = static_cast<const MechCriticalSpace*>(body.data);
      uint8_t pair[2] = {space[j].item, uint8_t(space[j].field04)};
      // FIX (A): docs/fixes.md (the mech profile writer): _printf("hit a component") 0x007121c8 goes nowhere in a GUI program.
      fit.writeIdUCharArray(key, pair, 2);
    }
  }
  writeItems(fit, mech);
  fit.close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00712380 ?missionResultsVehicleProfileWriter@MissionLogisticsBridge@@QAEJPADPAVGroundVehicle@@@Z
// (never called; preserved)
int32_t MissionLogisticsBridge::missionResultsVehicleProfileWriter(const char* name, GroundVehicle* vehicle) {
  FullPathFileName path;
  path.init(saveTempPath, name, ".fit");
  FitIniFile fit;
  const int32_t rc = fit.create(path.fullName);
  if (rc != 0) return rc;
  fit.writeBlock("Header");
  fit.writeIdString("FileType", "GroundVehicleProfile");
  fit.writeBlock("General");
  fit.writeIdString("Name", vehicle->ifaceName);
  fit.writeIdFloat("CurTonnage", vehicle->getTonnage());
  fit.writeIdString("icon", vehicle->name);
  fit.writeIdChar("Status", char(vehicle->status));
  fit.writeIdString("Crew", vehicle->crew);
  fit.writeIdULong("Chassis", uint32_t(vehicle->getObjectType()->objTypeNum));
  fit.writeIdBoolean("Assigned", 1);
  fit.writeIdBoolean("NotMineYet", vehicle->notMineYet);
  fit.writeIdLong("DescIndex", vehicle->descIndex);
  fit.writeIdLong("NameIndex", vehicle->nameIndex);
  fit.writeBlock("Engine");
  fit.writeIdFloat("Tonnage", engineTonnageOf(vehicle));
  fit.writeIdULong("Rating", engineRatingOf(vehicle));
  fit.writeIdUChar("MaxMoveSpeed", ftolByte(vehicle->maxMoveSpeed));
  fit.writeBlock("Armor");
  fit.writeIdUChar("Type", vehicle->field104[0]);
  fit.writeIdFloat("Tonnage", armorTonnageOf(vehicle));
  auto* plates = static_cast<MoverArmorLocation*>(vehicle->armor);
  for (int32_t k = 0; k < 5; ++k) {
    fit.writeBlock(kVehicleBlocks[k]);
    fit.writeIdUChar("CurInternalStructure", ftolByte(vehicle->body[k].curStructure));
    fit.writeIdUChar("MaxArmorPoints", plates[k].max);
    fit.writeIdUChar("CurArmorPoints", ftolByte(plates[k].cur));
  }
  fit.writeBlock("InventoryInfo");
  fit.writeIdUChar("NumOther", vehicle->numOther);
  fit.writeIdUChar("NumWeapons", vehicle->numWeapons);
  fit.writeIdUChar("NumAmmo", vehicle->numAmmos);
  writeItems(fit, vehicle);
  fit.close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x007127b0 ?missionResultsWarriorProfileWriter@MissionLogisticsBridge@@QAEJPADPAVMechWarrior@@@Z
int32_t MissionLogisticsBridge::missionResultsWarriorProfileWriter(const char* name, MechWarrior* w) {
  FullPathFileName path;
  path.init(saveTempPath, name, ".fit");
  FitIniFile fit;
  const int32_t rc = fit.create(path.fullName);
  if (rc != 0) return rc;
  fit.writeBlock("General");
  fit.writeIdString("Name", w->name);
  fit.writeIdString("Callsign", w->callsign);
  fit.writeIdLong("paintScheme", w->paintScheme);
  fit.writeIdString("pilotAudio", w->pilotAudio);
  fit.writeIdString("pilotVideo", w->pilotVideo);
  fit.writeIdString("Picture", w->picture);
  fit.writeIdString("Brain", w->brainName);
  fit.writeIdBoolean("Assigned", 1);
  const int32_t state = w->field34;
  if (state == 3 || state == 5 || state == 6) fit.writeIdBoolean("Ejected", 1);
  fit.writeIdBoolean("NotMineYet", w->notMineYet);
  fit.writeIdLong("DescIndex", w->descIndex);
  fit.writeIdLong("NameIndex", w->nameIndex);
  fit.writeBlock("PersonalityTraits");
  fit.writeIdChar("Professionalism", w->professionalism);
  fit.writeIdChar("Decorum", w->decorum);
  fit.writeIdChar("Aggressiveness", char(w->getAggressiveness(1)));
  fit.writeIdChar("Courage", w->courage);
  fit.writeBlock("Skills");
  fit.writeIdChar("Piloting", ftolChar(w->skillLevel[0]));
  fit.writeIdChar("Jumping", ftolChar(w->skillLevel[1]));
  fit.writeIdChar("Sensors", ftolChar(w->skillLevel[2]));
  fit.writeIdChar("Gunnery", ftolChar(w->skillLevel[3]));
  fit.writeBlock("OriginalSkills");
  fit.writeIdChar("Piloting", w->originalSkills[0]);
  fit.writeIdChar("Jumping", w->originalSkills[1]);
  fit.writeIdChar("Sensors", w->originalSkills[2]);
  fit.writeIdChar("Gunnery", w->originalSkills[3]);
  fit.writeBlock("LatestSkills");
  fit.writeIdChar("Piloting", w->latestSkills[0]);
  fit.writeIdChar("Jumping", w->latestSkills[1]);
  fit.writeIdChar("Sensors", w->latestSkills[2]);
  fit.writeIdChar("Gunnery", w->latestSkills[3]);
  fit.writeBlock("SkillPoints");
  fit.writeIdFloat("Piloting", w->skillPoints[0]);
  fit.writeIdFloat("Jumping", w->skillPoints[1]);
  fit.writeIdFloat("Sensors", w->skillPoints[2]);
  fit.writeIdFloat("Gunnery", w->skillPoints[3]);
  fit.writeBlock("Status");
  fit.writeIdChar("Wounds", ftolChar(w->wounds));
  fit.close();
  return 0;
}

LogBridgeHooks logBridgeHooks;

namespace {
inline uint8_t& mechByte(LogMech* m, int32_t offset) { return m->part[offset - 0xc8]; }

inline bool isWeaponForm(int32_t form) { return form == 6 || form == 7 || form == 8 || form == 9; }
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00713ca0 ?logisticsMechProfileWriter@MissionLogisticsBridge@@QAEJPADPAVLogMech@@H@Z
int32_t MissionLogisticsBridge::logisticsMechProfileWriter(const char* name, LogMech* mech, int32_t required) {
  FullPathFileName path;
  path.init(saveTempPath, name, ".fit");
  FitIniFile fit;
  const int32_t rc = fit.create(path.fullName);
  if (rc != 0) return rc;
  fit.writeBlock("Header");
  fit.writeIdString("FileType", "MechProfile");
  fit.writeBlock("General");
  fit.writeIdString("MechType", mech->name);
  fit.writeIdString("Name", mech->nameCopy);
  fit.writeIdFloat("CurTonnage", mech->curTonnage);
  fit.writeIdString("icon", mech->icon);
  fit.writeIdChar("Status", mech->status);
  fit.writeIdULong("Chassis", mech->chassis);
  fit.writeIdLong("NameIndex", mech->nameIndex);
  fit.writeIdLong("NameVariant", mech->nameVariant);
  fit.writeIdBoolean("Assigned", mech->assigned);
  fit.writeIdBoolean("NotMineYet", mech->notMineYet);
  int32_t pilot = mech->pilot;
  if (pilot == -8 && mech->notMineYet == 0) pilot = -1;
  fit.writeIdLong("Pilot", pilot);
  if (required != 0) fit.writeIdBoolean("Required", mech->required);
  fit.writeIdLong("DescIndex", mech->descIndex);
  fit.writeBlock("Engine");
  fit.writeIdFloat("Tonnage", mech->engineTonnage);
  fit.writeIdULong("Rating", mech->engineRating);
  fit.writeIdUChar("MaxRunSpeed", mechByte(mech, 0xc8));
  fit.writeBlock("Armor");
  fit.writeIdUChar("Type", mech->armorType);
  fit.writeIdFloat("Tonnage", mech->armorTonnage);
  static const char* const kPlates[11] = {"Head",      "CenterTorso", "LeftTorso", "RightTorso",
                                          "LeftArm",   "RightArm",    "LeftLeg",   "RightLeg",
                                          "RearCenterTorso", "RearLeftTorso", "RearRightTorso"};
  fit.writeBlock("MaxArmorPoints");
  for (int32_t k = 0; k < 11; ++k) fit.writeIdUChar(kPlates[k], mechByte(mech, 0xc9 + 2 * k));
  fit.writeBlock("CurArmorPoints");
  for (int32_t k = 0; k < 11; ++k) fit.writeIdUChar(kPlates[k], mechByte(mech, 0xca + 2 * k));
  mech->numOther = 0;
  mech->numWeapons = 0;
  mech->numAmmo = 0;
  for (int32_t j = 0; j < 96; ++j) {
    mechByte(mech, 0x110 + 3 * j) = 0xff;
    mechByte(mech, 0x111 + 3 * j) = 0;
    mechByte(mech, 0x112 + 3 * j) = 0xff;
  }
  char block[128];
  int32_t index = 0;
  for (LogInventoryItem* item = mech->inventory->getItemInfo(0); item != nullptr; item = item->next) {
    const uint8_t id = item->masterId;
    const int32_t form = MasterComponentList[id].form;
    if (isWeaponForm(form) || form == 10) continue;
    for (LogInventoryStat* stat = item->stats; stat != nullptr; stat = stat->next) {
      mech->placeItem(id, index, stat->hit);
      std::sprintf(block, "Item:%d", index);
      fit.writeBlock(block);
      fit.writeIdUChar("MasterID", id);
      stat->field14 = uint32_t(index);
      ++index;
      ++mech->numOther;
    }
  }
  for (LogInventoryItem* item = mech->inventory->getItemInfo(0); item != nullptr; item = item->next) {
    const uint8_t id = item->masterId;
    if (!isWeaponForm(MasterComponentList[id].form)) continue;
    for (LogInventoryStat* stat = item->stats; stat != nullptr; stat = stat->next) {
      mech->placeItem(id, index, stat->hit);
      std::sprintf(block, "Item:%d", index);
      fit.writeBlock(block);
      fit.writeIdUChar("MasterID", id);
      stat->field14 = uint32_t(index);
      fit.writeIdUChar("FacesForward", mech->inventory->getFacing(uint8_t(index)));
      ++index;
      ++mech->numWeapons;
    }
  }
  for (LogInventoryItem* item = mech->inventory->getItemInfo(0); item != nullptr; item = item->next) {
    const uint8_t id = item->masterId;
    if (MasterComponentList[id].form != 10) continue;
    for (LogInventoryStat* stat = item->stats; stat != nullptr; stat = stat->next) {
      mech->placeItem(id, index, stat->hit);
      std::sprintf(block, "Item:%d", index);
      fit.writeBlock(block);
      fit.writeIdUChar("MasterID", id);
      fit.writeIdLong("Amount", -1);
      stat->field14 = uint32_t(index);
      ++index;
      ++mech->numAmmo;
    }
  }
  fit.writeBlock("InventoryInfo");
  fit.writeIdUChar("NumOther", mech->numOther);
  fit.writeIdUChar("NumWeapons", mech->numWeapons);
  fit.writeIdUChar("NumAmmo", mech->numAmmo);
  for (int32_t k = 0; k < 8; ++k) {
    fit.writeBlock(kBodyBlocks[k]);
    fit.writeIdUChar("CASE", mechByte(mech, 0xe0 + 4 * k));
    fit.writeIdUChar("CurInternalStructure", mechByte(mech, 0x101 + 2 * k));
    fit.writeIdUChar("HotSpotNumber", mechByte(mech, 0x230 + k));
    for (int32_t j = 0; j < NumLocationCriticalSpaces[k]; ++j) {
      std::sprintf(block, "Component:%d", j);
      const uint8_t pair[2] = {mechByte(mech, 0x110 + 0x24 * k + 3 * j), mechByte(mech, 0x111 + 0x24 * k + 3 * j)};
      fit.writeIdUCharArray(block, pair, 2);
    }
  }
  std::strncpy(mech->fileName, name, 9);
  fit.close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x007144c0 ?logisticsVehicleProfileWriter@MissionLogisticsBridge@@QAEJPADPAVLogVehicle@@H@Z
int32_t MissionLogisticsBridge::logisticsVehicleProfileWriter(const char* name, LogVehicle* vehicle, int32_t required) {
  FullPathFileName path;
  path.init(saveTempPath, name, ".fit");
  FitIniFile fit;
  const int32_t rc = fit.create(path.fullName);
  if (rc != 0) return rc;
  fit.writeBlock("Header");
  fit.writeIdString("FileType", "GroundVehicleProfile");
  fit.writeBlock("General");
  fit.writeIdString("Name", vehicle->name);
  fit.writeIdFloat("CurTonnage", vehicle->curTonnage);
  fit.writeIdLong("NameIndex", vehicle->nameIndex);
  fit.writeIdString("icon", vehicle->icon);
  fit.writeIdChar("Status", vehicle->status);
  fit.writeIdString("Crew", vehicle->crew);
  fit.writeIdULong("Chassis", vehicle->chassis);
  fit.writeIdBoolean("Assigned", vehicle->assigned);
  fit.writeIdBoolean("NotMineYet", vehicle->field80);
  fit.writeIdBoolean("Deployed", vehicle->deployed);
  if (required != 0) fit.writeIdBoolean("Required", vehicle->required);
  fit.writeIdLong("DescIndex", vehicle->descIndex);
  fit.writeBlock("Engine");
  fit.writeIdFloat("Tonnage", vehicle->engineTonnage);
  fit.writeIdULong("Rating", vehicle->engineRating);
  fit.writeIdUChar("MaxMoveSpeed", vehicle->maxMoveSpeed);
  fit.writeBlock("Armor");
  fit.writeIdUChar("Type", vehicle->armorType);
  fit.writeIdFloat("Tonnage", vehicle->armorTonnage);
  for (int32_t k = 0; k < 5; ++k) {
    fit.writeBlock(kVehicleBlocks[k]);
    fit.writeIdUChar("CurInternalStructure", vehicle->internalStructure[k]);
    fit.writeIdUChar("MaxArmorPoints", vehicle->maxArmor[k]);
    fit.writeIdUChar("CurArmorPoints", vehicle->curArmor[k]);
  }
  fit.writeBlock("InventoryInfo");
  fit.writeIdUChar("NumOther", vehicle->numOther);
  fit.writeIdUChar("NumWeapons", vehicle->numWeapons);
  fit.writeIdUChar("NumAmmo", vehicle->numAmmo);
  char block[128];
  int32_t index = 0;
  for (LogInventoryItem* item = vehicle->inventory->getItemInfo(0); item != nullptr; item = item->next) {
    const uint8_t id = item->masterId;
    const int32_t form = MasterComponentList[id].form;
    if (isWeaponForm(form) || form == 10) continue;
    for (LogInventoryStat* stat = item->stats; stat != nullptr; stat = stat->next) {
      std::sprintf(block, "Item:%d", index);
      fit.writeBlock(block);
      fit.writeIdUChar("MasterID", id);
      ++index;
    }
  }
  for (LogInventoryItem* item = vehicle->inventory->getItemInfo(0); item != nullptr; item = item->next) {
    const uint8_t id = item->masterId;
    if (!isWeaponForm(MasterComponentList[id].form)) continue;
    for (LogInventoryStat* stat = item->stats; stat != nullptr; stat = stat->next) {
      std::sprintf(block, "Item:%d", index);
      fit.writeBlock(block);
      fit.writeIdUChar("MasterID", id);
      fit.writeIdUChar("FacesForward", stat->field0c);
      ++index;
    }
  }
  for (LogInventoryItem* item = vehicle->inventory->getItemInfo(0); item != nullptr; item = item->next) {
    const uint8_t id = item->masterId;
    if (MasterComponentList[id].form != 10) continue;
    for (LogInventoryStat* stat = item->stats; stat != nullptr; stat = stat->next) {
      std::sprintf(block, "Item:%d", index);
      fit.writeBlock(block);
      fit.writeIdUChar("MasterID", id);
      fit.writeIdLong("Amount", -1);
      ++index;
    }
  }
  std::strncpy(vehicle->fileName, name, 9);
  fit.close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00714990 ?logisticsWarriorProfileWriter@MissionLogisticsBridge@@QAEJPADPAVLogWarrior@@@Z
int32_t MissionLogisticsBridge::logisticsWarriorProfileWriter(const char* name, LogWarrior* warrior) {
  FullPathFileName path;
  path.init(saveTempPath, name, ".fit");
  FitIniFile fit;
  const int32_t rc = fit.create(path.fullName);
  if (rc != 0) return rc;
  fit.writeBlock("General");
  fit.writeIdString("Name", warrior->name);
  fit.writeIdString("Callsign", warrior->callsign);
  fit.writeIdLong("paintScheme", warrior->paintScheme);
  fit.writeIdString("pilotAudio", warrior->audio);
  fit.writeIdString("pilotVideo", warrior->video);
  fit.writeIdString("Picture", warrior->picture);
  fit.writeIdString("Brain", warrior->brain);
  fit.writeIdBoolean("Assigned", warrior->assigned);
  fit.writeIdBoolean("NotMineYet", warrior->notMineYet);
  fit.writeIdLong("NameIndex", warrior->nameIndex);
  fit.writeIdLong("DescIndex", warrior->descIndex);
  static const char* const kTraits[4] = {"Professionalism", "Decorum", "Aggressiveness", "Courage"};
  static const char* const kSkills[4] = {"Piloting", "Jumping", "Sensors", "Gunnery"};
  fit.writeBlock("PersonalityTraits");
  for (int32_t k = 0; k < 4; ++k) fit.writeIdChar(kTraits[k], char(warrior->personality[k]));
  static const char* const kSkillBlocks[3] = {"Skills", "OriginalSkills", "LatestSkills"};
  for (int32_t b = 0; b < 3; ++b) {
    fit.writeBlock(kSkillBlocks[b]);
    for (int32_t k = 0; k < 4; ++k) fit.writeIdChar(kSkills[k], char(warrior->skills[4 * b + k]));
  }
  fit.writeBlock("SkillPoints");
  for (int32_t k = 0; k < 4; ++k) fit.writeIdFloat(kSkills[k], warrior->skillPoints[k]);
  fit.writeBlock("Status");
  fit.writeIdChar("Wounds", ftolChar(warrior->wounds));
  std::strncpy(warrior->fileName, name, 9);
  fit.close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00714cb0 ?logisticsStartingFitReader@MissionLogisticsBridge@@QAEJPAD@Z (never called; preserved)
int32_t MissionLogisticsBridge::logisticsStartingFitReader(const char*) { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x00714cc0 ?logisticsMechProfileReader@MissionLogisticsBridge@@QAEJPAD@Z (never called; preserved)
int32_t MissionLogisticsBridge::logisticsMechProfileReader(const char*) { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x00714cd0 ?logisticsVehicleProfileReader@MissionLogisticsBridge@@QAEJPAD@Z (never called; preserved)
int32_t MissionLogisticsBridge::logisticsVehicleProfileReader(const char*) { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x00714ce0 ?logisticsWarriorProfileReader@MissionLogisticsBridge@@QAEJPAD@Z (never called; preserved)
int32_t MissionLogisticsBridge::logisticsWarriorProfileReader(const char*) { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x00715d60 ?logisticsLoadGame@MissionLogisticsBridge@@QAEJPAD@Z (never called; preserved)
int32_t MissionLogisticsBridge::logisticsLoadGame(const char*) { return 0; }
// MCX.EXE 2.99.7.2601 @ 0x00715d70 ?missionToLogisticsBridgeSave@MissionLogisticsBridge@@QAEJPAD@Z (never called; preserved)
int32_t MissionLogisticsBridge::missionToLogisticsBridgeSave(const char*) { return 0; }

namespace {
template <typename Node>
Node* nodeAt(Node* head, int32_t index) {
  for (; 0 < index; --index) head = head->next;
  return head;
}
}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00712b30 ?logisticsStartingFitWriter@MissionLogisticsBridge@@QAEJPADH@Z
int32_t MissionLogisticsBridge::logisticsStartingFitWriter(const char* name, int32_t skipDeployed) {
  FullPathFileName fitPath;
  fitPath.init(saveTempPath, name, ".fit");
  FitIniFile fit;
  int32_t rc = fit.create(fitPath.fullName);
  if (rc != 0) return rc;
  fit.writeBlock("Planet");
  fit.writeIdLong("Setting", events.CurPlanet);
  fit.writeBlock("General");
  fit.writeIdString("PurchaseFile", logFields.purchaseFile);
  fit.writeBlock("ResourcePoints");
  fit.writeIdULong("numPoints", uint32_t(ResourcePoints));
  char block[12], tpak[80];
  LogWarriorList* warriorsA = logFields.warriorsA;
  LogWarriorList* warriorsB = logFields.warriorsB;
  LogMechList* mechsA = logFields.mechsA;
  LogMechList* mechsB = logFields.mechsB;
  LogVehicleList* vehiclesA = logFields.vehiclesA;
  LogVehicleList* vehiclesB = logFields.vehiclesB;

  fit.writeBlock("Warriors");
  uint32_t warriors = 0;
  {
    LogWarrior* w = warriorsA->head;
    for (int32_t n = warriorsA->count; 1 <= n; --n, w = w->next)
      if (w->assigned == 0) ++warriors;
  }
  fit.writeIdULong("NumWarriors", warriors);
  uint32_t packet = 0;
  for (int32_t i = warriorsA->count - 1; 0 <= i; --i) {
    LogWarrior* w = nodeAt(warriorsA->head, i);
    if (w->assigned != 0) continue;
    std::sprintf(block, "Warrior%d", packet);
    fit.writeBlock(block);
    fit.writeIdULong("PacketNum", packet);
    std::sprintf(tpak, "tpak%d", packet);
    rc = logisticsWarriorProfileWriter(tpak, w);
    if (rc != 0) return rc;
    ++packet;
  }

  fit.writeBlock("AssWarriors");
  uint32_t assWarriors = 0;
  {
    LogWarrior* w = warriorsB->head;
    for (int32_t n = warriorsB->count; 1 <= n; --n, w = w->next)
      if (w->assigned != 0) ++assWarriors;
  }
  fit.writeIdULong("NumAssWarriors", assWarriors);
  packet = warriors;
  for (int32_t i = warriorsB->count - 1; 0 <= i; --i) {
    LogWarrior* w = nodeAt(warriorsB->head, i);
    if (w->assigned == 0) continue;
    std::sprintf(block, "Warrior%d", packet);
    fit.writeBlock(block);
    fit.writeIdULong("PacketNum", packet);
    std::sprintf(tpak, "tpak%d", packet);
    rc = logisticsWarriorProfileWriter(tpak, w);
    if (rc != 0) return rc;
    ++packet;
  }

  fit.writeBlock("Mechs");
  uint32_t mechs = 0;
  {
    LogMech* m = mechsA->head;
    for (int32_t n = mechsA->count; 0 < n; --n, m = m->next)
      if (m->assigned == 0) ++mechs;
  }
  fit.writeIdULong("NumMechs", mechs);
  int32_t index = 0;
  {
    LogMech* m = mechsA->head;
    for (int32_t n = 0; n < mechsA->count; ++n, m = m->next) {
      if (m->assigned != 0) continue;
      std::sprintf(block, "Mech%d", index);
      fit.writeBlock(block);
      const uint32_t at = uint32_t(index) + assWarriors + warriors;
      fit.writeIdULong("PacketNum", at);
      std::sprintf(tpak, "tpak%d", at);
      rc = logisticsMechProfileWriter(tpak, m, 0);
      if (rc != 0) return rc;
      ++index;
    }
  }

  fit.writeBlock("AssMechs");
  auto assMechCounts = [&](LogMech* m) {
    return m->assigned != 0 && (m->deployed == 0 || skipDeployed == 0) && m->notMineYet == 0;
  };
  uint32_t assMechs = 0;
  {
    LogMech* m = mechsB->head;
    for (int32_t n = mechsB->count; 0 < n; --n, m = m->next)
      if (assMechCounts(m)) ++assMechs;
  }
  fit.writeIdULong("NumAssMechs", assMechs);
  index = 0;
  {
    LogMech* m = mechsB->head;
    for (int32_t n = 0; n < mechsB->count; ++n, m = m->next) {
      if (!assMechCounts(m)) continue;
      std::sprintf(block, "Mech%d", uint32_t(index) + mechs);
      fit.writeBlock(block);
      const uint32_t at = uint32_t(index) + mechs + assWarriors + warriors;
      fit.writeIdULong("PacketNum", at);
      std::sprintf(tpak, "tpak%d", at);
      rc = logisticsMechProfileWriter(tpak, m, 0);
      if (rc != 0) return rc;
      ++index;
    }
  }

  fit.writeBlock("Vehicles");
  uint32_t vehicles = 0;
  {
    LogVehicle* v = vehiclesA->head;
    for (int32_t n = vehiclesA->count; 0 < n; --n, v = v->next)
      if (v->assigned == 0 && v->deployed == 0) ++vehicles;
    v = vehiclesB->head;
    for (int32_t n = vehiclesB->count; 0 < n; --n, v = v->next)
      if (v->assigned != 0 && v->deployed == 0) ++vehicles;
  }
  fit.writeIdULong("NumVehicles", vehicles);
  index = 0;
  {
    LogVehicle* v = vehiclesA->head;
    for (int32_t n = 0; n < vehiclesA->count; ++n, v = v->next) {
      if (!(v->assigned == 0 && v->deployed == 0)) continue;
      std::sprintf(block, "Vehicle%d", index);
      fit.writeBlock(block);
      const uint32_t at = uint32_t(index) + assMechs + mechs + assWarriors + warriors;
      fit.writeIdULong("PacketNum", at);
      std::sprintf(tpak, "tpak%d", at);
      rc = logisticsVehicleProfileWriter(tpak, v, 0);
      if (rc != 0) return rc;
      ++index;
    }
    v = vehiclesB->head;
    for (int32_t n = 0; n < vehiclesB->count; ++n, v = v->next) {
      if (!(v->assigned != 0 && v->deployed == 0)) continue;
      std::sprintf(block, "Vehicle%d", index);
      fit.writeBlock(block);
      const uint32_t at = uint32_t(index) + assMechs + mechs + assWarriors + warriors;
      fit.writeIdULong("PacketNum", at);
      std::sprintf(tpak, "tpak%d", at);
      rc = logisticsVehicleProfileWriter(tpak, v, 0);
      if (rc != 0) return rc;
      ++index;
    }
  }

  fit.writeBlock("AssVehicles");
  auto assVehicleCounts = [](LogVehicle* v) { return v->assigned != 0 && v->deployed != 0 && v->field80 == 0; };
  uint32_t assVehicles = 0;
  {
    LogVehicle* v = vehiclesB->head;
    for (int32_t n = vehiclesB->count; 0 < n; --n, v = v->next)
      if (assVehicleCounts(v)) ++assVehicles;
  }
  fit.writeIdULong("NumAssVehicles", assVehicles);
  index = 0;
  {
    LogVehicle* v = vehiclesB->head;
    for (int32_t n = 0; n < vehiclesB->count; ++n, v = v->next) {
      if (!assVehicleCounts(v)) continue;
      std::sprintf(block, "Vehicle%d", uint32_t(index) + vehicles);
      fit.writeBlock(block);
      const uint32_t at = uint32_t(index) + vehicles + assMechs + mechs + assWarriors + warriors;
      fit.writeIdULong("PacketNum", at);
      std::sprintf(tpak, "tpak%d", at);
      rc = logisticsVehicleProfileWriter(tpak, v, 0);
      if (rc != 0) return rc;
      ++index;
    }
  }

  fit.writeBlock("Components");
  fit.writeIdULong("NumComponents", 0x32);
  for (int32_t c = 0; c < 50; ++c) {
    std::sprintf(tpak, "Componant%d", c);
    fit.writeBlock(tpak);
    fit.writeLine(kComponents[c].comment);
    fit.writeIdUChar("ComponantId", kComponents[c].id);
    fit.writeIdLong("NumAvailable", logFields.inventory->getItemCount(kComponents[c].id));
  }
  fit.close();

  FullPathFileName purPath;
  purPath.init(savePath, name, ".pur");
  FitIniFile pur;
  rc = pur.create(purPath.fullName);
  if (rc != 0) return rc;
  pur.writeBlock("Header");
  pur.writeIdLong("NumGifts", 0);
  const int32_t purMechs = logBridgeHooks.mechCount();
  const int32_t purVehicles = logBridgeHooks.vehicleCount();
  const int32_t purComponents = logFields.purchaseComponents->count;
  const int32_t purWarriors = logBridgeHooks.pilotCount != nullptr ? logBridgeHooks.pilotCount() : logFields.purchasePilots->count;
  pur.writeIdLong("NumMechs", purMechs);
  pur.writeIdLong("NumVehicles", purVehicles);
  pur.writeIdLong("NumComponants", purComponents);
  pur.writeIdLong("NumWarriors", purWarriors);
  char key[200];
  for (int32_t i = 0; i < purMechs; ++i) {
    std::sprintf(key, "Mech%d", i);
    pur.writeBlock(key);
    PurMechRow row = {};
    logBridgeHooks.mechInfo(i, &row);
    pur.writeIdLong("TypeAAvailable", row.available[0]);
    pur.writeIdLong("TypeWAvailable", row.available[1]);
    pur.writeIdLong("TypeJAvailable", row.available[2]);
    pur.writeIdString("TypeAFile", row.file[0]);
    pur.writeIdString("TypeWFile", row.file[1]);
    pur.writeIdString("TypeJFile", row.file[2]);
  }
  for (int32_t i = 0; i < purVehicles; ++i) {
    std::sprintf(key, "Vehicle%d", i);
    pur.writeBlock(key);
    PurVehicleRow row = {};
    logBridgeHooks.vehicleInfo(i, &row);
    pur.writeIdLong("NumAvailable", row.available);
    pur.writeIdString("Filename", row.file);
  }
  for (int32_t i = 0; i < purComponents; ++i) {
    std::sprintf(key, "Componant%d", i);
    pur.writeBlock(key);
    LogInventoryItem* item = logFields.purchaseComponents->getItemInfo(i);
    pur.writeIdUChar("ComponantID", item->masterId);
    pur.writeIdLong("NumAvailable", item->count);
  }
  for (int32_t i = 0; i < purWarriors; ++i) {
    std::sprintf(key, "Warrior%d", i);
    pur.writeBlock(key);
    PurPilotRow row = {};
    if (logBridgeHooks.pilotInfo != nullptr) {
      logBridgeHooks.pilotInfo(i, &row);
    } else {
      PurPilotData* data = nullptr;
      logFields.purchasePilots->getPilotInfo(i, data);
      row.profile = data->profile;
      row.descIndex = data->descIndex;
      row.status = data->status;
    }
    pur.writeIdString("Profile", row.profile);
    int32_t status = -1;
    for (LogWarriorList* list : {warriorsA, warriorsB}) {
      for (int32_t k = 0; k < list->count; ++k) {
        LogWarrior* w = nullptr;
        list->getWarriorInfo(k, w);
        if (w->descIndex != row.descIndex) continue;
        if (w->sold == 0)
          status = 0.0f < w->health ? 1 : 2;
        else
          status = 3;
      }
      if (status != -1) break;
    }
    if (status == -1) status = row.status;
    pur.writeIdLong("Status", status);
  }
  pur.close();

  FullPathFileName pkkPath;
  pkkPath.init(savePath, name, ".pkk");
  PacketFile pkk;
  pkk.create(pkkPath.fullName);
  const int32_t packets = int32_t(assVehicles + vehicles + assMechs + mechs + assWarriors + warriors);
  pkk.reserve(packets + 2, 1);
  File in;
  rc = in.open(fitPath.fullName, READ, 0x32);
  if (rc != 0) return rc;
  uint32_t size = in.fileSize();
  uint8_t* buffer = static_cast<uint8_t*>(std::malloc(size));
  in.read(buffer, int32_t(size));
  pkk.writePacket(0, buffer, int32_t(size), 2);
  std::free(buffer);
  in.close();
  int32_t i = 0;
  while (i < packets) {
    std::sprintf(block, "tpak%d", i);
    FullPathFileName part;
    part.init(saveTempPath, block, ".fit");
    rc = in.open(part.fullName, READ, 0x32);
    if (rc != 0) return rc;
    size = in.fileSize();
    buffer = static_cast<uint8_t*>(std::malloc(size));
    in.read(buffer, int32_t(size));
    ++i;
    pkk.writePacket(i, buffer, int32_t(size), 2);
    in.close();
    std::free(buffer);
  }
  rc = in.open(purPath.fullName, READ, 0x32);
  if (rc != 0) return rc;
  size = in.fileSize();
  buffer = static_cast<uint8_t*>(std::malloc(size));
  in.read(buffer, int32_t(size));
  pkk.writePacket(i + 1, buffer, int32_t(size), 2);
  std::free(buffer);
  in.close();
  pkk.close();
  win32::DeleteFileA(fitPath.fullName);
  win32::DeleteFileA(purPath.fullName);
  const int32_t deleted = int32_t(vehicles + mechs + warriors);
  for (int32_t k = 0; k < deleted; ++k) {
    std::sprintf(block, "tpak%d", k);
    FullPathFileName part;
    part.init(saveTempPath, block, ".fit");
    win32::DeleteFileA(part.fullName);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00714cf0 ?logisticsSaveGame@MissionLogisticsBridge@@QAEJPAD@Z
// Mission +0x40 (docs/logistics.md, L10)
int32_t MissionLogisticsBridge::logisticsSaveGame(const char* name) {
  FullPathFileName fitPath;
  fitPath.init(saveTempPath, name, ".fit");
  FitIniFile fit;
  int32_t rc = fit.create(fitPath.fullName);
  if (rc != 0) return rc;
  fit.writeBlock("Planet");
  fit.writeIdLong("Setting", events.CurPlanet);
  fit.writeBlock("General");
  fit.writeIdString("PurchaseFile", events.CurPlanet == 0 ? "purchase" : "xpur");
  fit.writeIdLong("MissionNumber", logFields.missionNumber);
  fit.writeIdFloat("LastScenarioTime", totalScenarioTime);
  fit.writeIdFloat("LastLogisticsTime", totalLogisticsTime);
  fit.writeBlock("ResourcePoints");
  fit.writeIdULong("numPoints", uint32_t(ResourcePoints));
  char block[12], tpak[80];
  LogWarriorList* warriorsA = logFields.warriorsA;
  LogWarriorList* warriorsB = logFields.warriorsB;
  LogMechList* mechsA = logFields.mechsA;
  LogMechList* mechsB = logFields.mechsB;
  LogVehicleList* vehiclesA = logFields.vehiclesA;
  LogVehicleList* vehiclesB = logFields.vehiclesB;

  fit.writeBlock("Warriors");
  uint32_t warriors = 0;
  {
    LogWarrior* w = warriorsA->head;
    for (int32_t n = warriorsA->count; 0 <= n - 1; --n, w = w->next)
      if (w->assigned == 0) ++warriors;
  }
  fit.writeIdULong("NumWarriors", warriors);
  uint32_t packet = 0;
  for (int32_t i = warriorsA->count - 1; 0 <= i; --i) {
    LogWarrior* w = nodeAt(warriorsA->head, i);
    if (w->assigned != 0) continue;
    std::sprintf(block, "Warrior%d", packet);
    fit.writeBlock(block);
    fit.writeIdULong("PacketNum", packet);
    std::sprintf(tpak, "tpak%d", packet);
    rc = logisticsWarriorProfileWriter(tpak, w);
    if (rc != 0) return rc;
    ++packet;
  }

  fit.writeBlock("AssWarriors");
  uint32_t assWarriors = 0;
  {
    LogWarrior* w = warriorsB->head;
    for (int32_t n = warriorsB->count; 0 <= n - 1; --n, w = w->next)
      if (w->assigned != 0) ++assWarriors;
  }
  fit.writeIdULong("NumAssWarriors", assWarriors);
  packet = warriors;
  for (int32_t i = warriorsB->count - 1; 0 <= i; --i) {
    LogWarrior* w = nodeAt(warriorsB->head, i);
    if (w->assigned == 0) continue;
    std::sprintf(block, "Warrior%d", packet);
    fit.writeBlock(block);
    fit.writeIdULong("PacketNum", packet);
    std::sprintf(tpak, "tpak%d", packet);
    rc = logisticsWarriorProfileWriter(tpak, w);
    if (rc != 0) return rc;
    ++packet;
  }

  fit.writeBlock("Mechs");
  uint32_t mechs = 0;
  {
    LogMech* m = mechsA->head;
    for (int32_t n = mechsA->count; 0 < n; --n, m = m->next)
      if (m->assigned == 0) ++mechs;
  }
  fit.writeIdULong("NumMechs", mechs);
  int32_t index = 0;
  {
    LogMech* m = mechsA->head;
    for (int32_t n = 0; n < mechsA->count; ++n, m = m->next) {
      if (m->assigned != 0) continue;
      std::sprintf(block, "Mech%d", index);
      fit.writeBlock(block);
      const uint32_t at = uint32_t(index) + assWarriors + warriors;
      fit.writeIdULong("PacketNum", at);
      std::sprintf(tpak, "tpak%d", at);
      rc = logisticsMechProfileWriter(tpak, m, 1);
      if (rc != 0) return rc;
      ++index;
    }
  }

  fit.writeBlock("AssMechs");
  uint32_t assMechs = 0;
  {
    LogMech* m = mechsB->head;
    for (int32_t n = mechsB->count; 0 < n; --n, m = m->next)
      if (m->assigned != 0) ++assMechs;
  }
  fit.writeIdULong("NumAssMechs", assMechs);
  index = 0;
  {
    LogMech* m = mechsB->head;
    for (int32_t n = 0; n < mechsB->count; ++n, m = m->next) {
      if (m->assigned == 0) continue;
      std::sprintf(block, "Mech%d", uint32_t(index) + mechs);
      fit.writeBlock(block);
      const uint32_t at = uint32_t(index) + mechs + assWarriors + warriors;
      fit.writeIdULong("PacketNum", at);
      std::sprintf(tpak, "tpak%d", at);
      rc = logisticsMechProfileWriter(tpak, m, 1);
      if (rc != 0) return rc;
      ++index;
    }
  }

  fit.writeBlock("Vehicles");
  uint32_t vehicles = 0;
  {
    LogVehicle* v = vehiclesA->head;
    for (int32_t n = vehiclesA->count; 0 < n; --n, v = v->next)
      if (v->assigned == 0) ++vehicles;
  }
  fit.writeIdULong("NumVehicles", vehicles);
  index = 0;
  {
    LogVehicle* v = vehiclesA->head;
    for (int32_t n = 0; n < vehiclesA->count; ++n, v = v->next) {
      if (v->assigned != 0) continue;
      std::sprintf(block, "Vehicle%d", index);
      fit.writeBlock(block);
      const uint32_t at = uint32_t(index) + assMechs + mechs + assWarriors + warriors;
      fit.writeIdULong("PacketNum", at);
      std::sprintf(tpak, "tpak%d", at);
      rc = logisticsVehicleProfileWriter(tpak, v, 1);
      if (rc != 0) return rc;
      ++index;
    }
  }

  fit.writeBlock("AssVehicles");
  uint32_t assVehicles = 0;
  {
    LogVehicle* v = vehiclesB->head;
    for (int32_t n = vehiclesB->count; 0 < n; --n, v = v->next)
      if (v->assigned != 0) ++assVehicles;
  }
  fit.writeIdULong("NumAssVehicles", assVehicles);
  index = 0;
  {
    LogVehicle* v = vehiclesB->head;
    for (int32_t n = 0; n < vehiclesB->count; ++n, v = v->next) {
      if (v->assigned == 0) continue;
      std::sprintf(block, "Vehicle%d", vehicles + uint32_t(index));
      fit.writeBlock(block);
      const uint32_t at = warriors + assWarriors + mechs + assMechs + uint32_t(index) + vehicles;
      fit.writeIdULong("PacketNum", at);
      std::sprintf(tpak, "tpak%d", at);
      rc = logisticsVehicleProfileWriter(tpak, v, 1);
      if (rc != 0) return rc;
      ++index;
    }
  }

  fit.writeBlock("Components");
  fit.writeIdULong("NumComponents", 0x32);
  for (int32_t c = 0; c < 50; ++c) {
    std::sprintf(tpak, "Componant%d", c);
    fit.writeBlock(tpak);
    fit.writeLine(kComponents[c].comment);
    fit.writeIdUChar("ComponantId", kComponents[c].id);
    fit.writeIdLong("NumAvailable", logFields.inventory->getItemCount(kComponents[c].id));
  }
  fit.close();

  FullPathFileName purPath;
  purPath.init(savePath, name, ".pur");
  FitIniFile pur;
  rc = pur.create(purPath.fullName);
  if (rc != 0) return rc;
  pur.writeBlock("Header");
  pur.writeIdLong("NumGifts", 0);
  const int32_t purMechs = logBridgeHooks.mechCount();
  const int32_t purVehicles = logBridgeHooks.vehicleCount();
  const int32_t purComponents = logFields.purchaseComponents->count;
  const int32_t purWarriors = logBridgeHooks.pilotCount != nullptr ? logBridgeHooks.pilotCount() : logFields.purchasePilots->count;
  pur.writeIdLong("NumMechs", purMechs);
  pur.writeIdLong("NumVehicles", purVehicles);
  pur.writeIdLong("NumComponants", purComponents);
  pur.writeIdLong("NumWarriors", purWarriors);
  char key[200];
  for (int32_t i = 0; i < purMechs; ++i) {
    std::sprintf(key, "Mech%d", i);
    pur.writeBlock(key);
    PurMechRow row = {};
    logBridgeHooks.mechInfo(i, &row);
    pur.writeIdLong("TypeAAvailable", row.available[0]);
    pur.writeIdLong("TypeWAvailable", row.available[1]);
    pur.writeIdLong("TypeJAvailable", row.available[2]);
    pur.writeIdString("TypeAFile", row.file[0]);
    pur.writeIdString("TypeWFile", row.file[1]);
    pur.writeIdString("TypeJFile", row.file[2]);
  }
  for (int32_t i = 0; i < purVehicles; ++i) {
    std::sprintf(key, "Vehicle%d", i);
    pur.writeBlock(key);
    PurVehicleRow row = {};
    logBridgeHooks.vehicleInfo(i, &row);
    pur.writeIdLong("NumAvailable", row.available);
    pur.writeIdString("Filename", row.file);
  }
  for (int32_t i = 0; i < purComponents; ++i) {
    std::sprintf(key, "Componant%d", i);
    pur.writeBlock(key);
    LogInventoryItem* item = logFields.purchaseComponents->getItemInfo(i);
    pur.writeIdUChar("ComponantID", item->masterId);
    pur.writeIdLong("NumAvailable", item->count);
  }
  for (int32_t i = 0; i < purWarriors; ++i) {
    std::sprintf(key, "Warrior%d", i);
    pur.writeBlock(key);
    PurPilotRow row = {};
    if (logBridgeHooks.pilotInfo != nullptr) {
      logBridgeHooks.pilotInfo(i, &row);
    } else {
      PurPilotData* data = nullptr;
      logFields.purchasePilots->getPilotInfo(i, data);
      row.profile = data->profile;
      row.descIndex = data->descIndex;
      row.status = data->status;
    }
    pur.writeIdString("Profile", row.profile);
    int32_t status = -1;
    for (LogWarriorList* list : {warriorsA, warriorsB}) {
      for (int32_t k = 0; k < list->count; ++k) {
        LogWarrior* w = nullptr;
        list->getWarriorInfo(k, w);
        if (w->descIndex != row.descIndex) continue;
        if (w->sold == 0)
          status = 0.0f < w->health ? 1 : 2;
        else
          status = 3;
      }
      if (status != -1) break;
    }
    if (status == -1) status = row.status;
    pur.writeIdLong("Status", status);
  }
  pur.close();

  FullPathFileName savPath;
  savPath.init(savePath, name, ".sav");
  PacketFile sav;
  rc = sav.create(savPath.fullName);
  if (rc != 0) return rc;
  const int32_t packets = int32_t(vehicles + warriors + assWarriors + mechs + assMechs + assVehicles);
  sav.reserve(packets + 2, 1);
  File in;
  rc = in.open(fitPath.fullName, READ, 0x32);
  if (rc != 0) return rc;
  uint32_t size = in.fileSize();
  uint8_t* buffer = static_cast<uint8_t*>(std::malloc(size));
  in.read(buffer, int32_t(size));
  sav.writePacket(0, buffer, int32_t(size), 2);
  std::free(buffer);
  in.close();
  int32_t i = 0;
  if (0 < packets) {
    do {
      std::sprintf(block, "tpak%d", i);
      FullPathFileName part;
      part.init(saveTempPath, block, ".fit");
      rc = in.open(part.fullName, READ, 0x32);
      if (rc != 0) return rc;
      size = in.fileSize();
      buffer = static_cast<uint8_t*>(std::malloc(size));
      in.read(buffer, int32_t(size));
      ++i;
      sav.writePacket(i, buffer, int32_t(size), 2);
      in.close();
      std::free(buffer);
    } while (i < packets);
  }
  rc = in.open(purPath.fullName, READ, 0x32);
  if (rc != 0) return rc;
  size = in.fileSize();
  buffer = static_cast<uint8_t*>(std::malloc(size));
  in.read(buffer, int32_t(size));
  sav.writePacket(i + 1, buffer, int32_t(size), 2);
  std::free(buffer);
  in.close();
  sav.close();
  win32::DeleteFileA(fitPath.fullName);
  win32::DeleteFileA(purPath.fullName);
  for (int32_t k = 0; k < packets; ++k) {
    std::sprintf(block, "tpak%d", k);
    FullPathFileName part;
    part.init(saveTempPath, block, ".fit");
    win32::DeleteFileA(part.fullName);
  }
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x0072bcd2 (Mission::EndScenario's call)
int32_t missionWriteBridge(char* name) {
  MissionLogisticsBridge bridge;
  return bridge.missionResultsStartingFitWriter(name);
}
