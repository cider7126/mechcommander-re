// The original's L:\mcx\Object\Cmponent.cpp. docs/objects.md, "The parts table".
#include "Object/cmponent.h"
#include "crt/atol.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/aError.h"
#include "crt/ftol.h"

MasterComponent* MasterComponentList = nullptr;
int32_t NumMasterComponents = 0;
int32_t MasterArmActuatorID = -1;
int32_t MasterLegActuatorID = -1;
int32_t MasterClanAntiMissileSystemID = -1;
int32_t MasterInnerSphereAntiMissileSystemID = -1;
const char* ComponentFormString[21] = {
    "Simple",   "Cockpit", "Sensors", "Actuator",       "Engine", "HeatSink", "Weapon",
    "EnergyWeapon", "BallisticWeapon", "MissileWeapon", "Ammo", "JumpJet", "Case", "LifeSupport",
    "Gyroscope", "PowerAmplifier", "ECM", "Probe", "Jammer", "Bulk", nullptr};

namespace {

// The table's next column. strtok skips empty columns: a blank one takes the next column's value (as the
// original). FIX (A): past the line's last column the original reads through address 0 (a crash); here that
// column reads as "" (0 to atoi and atof, a match for nothing). No line on the disc runs short.
char* column(char* line) {
  char* token = std::strtok(line, ",");
  return token != nullptr ? token : const_cast<char*>("");
}

bool is(const char* token, const char* word) { return std::strcmp(token, word) == 0; }

}  // namespace

// MCX.EXE 2.99.7.2601 @ 0x00655d80 ??2MasterComponent@@SAPAXI@Z (MasterComponent::operator new)
void* MasterComponent::operator new(size_t size) { return systemHeap->malloc(uint32_t(size)); }

// MCX.EXE 2.99.7.2601 @ 0x00655da0 ??3MasterComponent@@SAXPAX@Z (MasterComponent::operator delete)
void MasterComponent::operator delete(void* p) { systemHeap->free(p); }

// MCX.EXE 2.99.7.2601 @ 0x00655dc0 ?destroy@MasterComponent@@QAEXXZ (MasterComponent::destroy)
void MasterComponent::destroy() {}

// MCX.EXE 2.99.7.2601 @ 0x00655dd0 ?initEXCEL@MasterComponent@@QAEJPADEMM@Z (MasterComponent::initEXCEL)
// One line of the table: the part's columns, then its form's own. 0; 0 with masterID -1 for "undefined"; -1 for a
// form not in ComponentFormString; -2 for the form "Weapon", which has no figures of its own. masterId goes unused.
// docs/objects.md, "The parts table".
int32_t MasterComponent::initEXCEL(char* line, uint8_t, float rangeFactor, float sensorFactor) {
  masterID = crtAtol(column(line));
  char* token = column(nullptr);
  if (is(token, "undefined")) {
    masterID = -1;
    return 0;
  }
  std::strncpy(name, token, 30);
  abbreviation[0] = 0;
  std::strncpy(abbreviation, column(nullptr), 15);
  abbreviationEnd = 0;
  token = column(nullptr);
  int32_t found = 0;
  while (ComponentFormString[found] != nullptr && !is(token, ComponentFormString[found])) found++;
  if (ComponentFormString[found] == nullptr) return -1;
  form = found;
  size = int8_t(crtAtol(column(nullptr)));
  health = int8_t(crtAtol(column(nullptr)));
  tonnage = float(crtAtof(column(nullptr)));
  resourcePoints = crtAtol(column(nullptr));
  token = column(nullptr);
  for (int8_t& spaces : criticalSpacesReq) {
    if (is(token, "No"))
      spaces = -1;
    else if (is(token, "Yes"))
      spaces = 0;
    else
      spaces = int8_t(crtAtol(token));
    token = column(nullptr);
  }
  uses = 0;
  if (is(token, "Yes")) uses = 2;
  if (is(column(nullptr), "Yes")) uses |= 1;
  token = column(nullptr);
  if (is(token, "Both"))
    techBase = 3;
  else if (is(token, "Clan"))
    techBase = 1;
  else if (is(token, "IS"))
    techBase = 2;
  if (is(column(nullptr), "Yes"))
    uses |= 0x30;
  else if (techBase & 1)
    uses |= 0x10;
  else
    uses |= 0x20;
  art = uint32_t(crtAtol(column(nullptr)));
  disableLevel = int8_t(crtAtol(column(nullptr)));
  CV = float(crtAtof(column(nullptr)));
  token = column(nullptr);
  switch (form) {
    case COMPONENT_FORM_SIMPLE:
    case COMPONENT_FORM_COCKPIT:
    case COMPONENT_FORM_ACTUATOR:
    case COMPONENT_FORM_CASE:
    case COMPONENT_FORM_LIFESUPPORT:
    case COMPONENT_FORM_GYROSCOPE:
    case COMPONENT_FORM_POWER_AMPLIFIER:
    case COMPONENT_FORM_BULK:
      return 0;
    case COMPONENT_FORM_SENSOR:
      sensor.range = float(crtAtof(token) * double(sensorFactor));
      return 0;
    case COMPONENT_FORM_ENGINE:
    case COMPONENT_FORM_HEATSINK:
      shortValue = int16_t(crtAtol(token));
      return 0;
    case COMPONENT_FORM_AMMO:
      count.amount = crtAtol(token);
      count.value = float(crtAtof(column(nullptr)));
      return 0;
    case COMPONENT_FORM_JUMPJET:
      count.amount = crtAtol(token);
      return 0;
    case COMPONENT_FORM_ECM:
      sensor.effect = float(crtAtof(token));
      sensor.range = float(crtAtof(column(nullptr)));
      return 0;
    case COMPONENT_FORM_PROBE:
    case COMPONENT_FORM_JAMMER:
      sensor.range = float(crtAtof(token));
      return 0;
    case COMPONENT_FORM_WEAPON_ENERGY:
    case COMPONENT_FORM_WEAPON_BALLISTIC:
    case COMPONENT_FORM_WEAPON_MISSILE: {
      weapon.damage = float(crtAtof(token));
      weapon.recycleTime = float(crtAtof(column(nullptr)));
      weapon.heat = float(uint32_t(crt_ftol(crtAtof(column(nullptr)))));
      weapon.numMissiles = crtAtol(column(nullptr));
      token = column(nullptr);
      weapon.missileType = 0;
      if (form == COMPONENT_FORM_WEAPON_BALLISTIC && is(token, "1"))
        weapon.missileType = 4;
      else if (is(token, "SRM"))
        weapon.missileType = 1;
      else if (is(token, "LRM"))
        weapon.missileType = 2;
      else if (is(token, "ST"))
        weapon.missileType = 3;
      for (float& range : weapon.range) range = float(crtAtof(column(nullptr)) * double(rangeFactor));
      weapon.type = int16_t(crtAtol(column(nullptr)));
      weapon.field = uint8_t(crtAtol(column(nullptr)));
      weapon.ammoMasterId = uint8_t(crtAtol(column(nullptr)));
      weapon.flags = uint8_t(crtAtol(column(nullptr)));
      return 0;
    }
    default:
      return -2;
  }
}

// MCX.EXE 2.99.7.2601 @ 0x00656760 ?isOffensiveWeapon@MasterComponent@@QAEHXZ (MasterComponent::isOffensiveWeapon)
int32_t MasterComponent::isOffensiveWeapon() {
  return masterID != MasterClanAntiMissileSystemID && masterID != MasterInnerSphereAntiMissileSystemID ? 1 : 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00656780 ?isDefensiveWeapon@MasterComponent@@QAEHXZ (MasterComponent::isDefensiveWeapon)
int32_t MasterComponent::isDefensiveWeapon() {
  return masterID != MasterClanAntiMissileSystemID && masterID != MasterInnerSphereAntiMissileSystemID ? 0 : 1;
}

// MCX.EXE 2.99.7.2601 @ 0x006567a0 ?multiplyWeaponRanges@MasterComponent@@QAEXM@Z (MasterComponent::multiplyWeaponRanges)
// Each range times factor, rounded toward 0 and cut to 16 bits.
void MasterComponent::multiplyWeaponRanges(float factor) {
  for (float& range : weapon.range) range = float(int16_t(crt_ftol(double(factor) * double(range))));
}

// MCX.EXE 2.99.7.2601 @ 0x00656810 ?initMasterComponentListEXCEL@@YAJPADJMM@Z (initMasterComponentListEXCEL)
// The table (data\objects\compbas.csv): count parts from systemHeap, the four special ids from the lines after the
// first, a line skipped and one more, then a part a line. 0; the open's error; -1 when the file runs out first (the
// file not closed, as the original).
int32_t initMasterComponentListEXCEL(const char* fileName, int32_t count, float rangeFactor, float sensorFactor) {
  MasterComponentList = static_cast<MasterComponent*>(systemHeap->malloc(uint32_t(count) * 0x84));
  NumMasterComponents = count;
  for (int32_t i = 0; i < count; ++i) {
    MasterComponentList[i].masterID = -1;
    MasterComponentList[i].name[0] = 0;
    MasterComponentList[i].abbreviation[0] = 0;
  }
  MasterArmActuatorID = -1;
  MasterLegActuatorID = -1;
  MasterClanAntiMissileSystemID = -1;
  MasterInnerSphereAntiMissileSystemID = -1;
  File file;
  int32_t result = file.open(fileName, READ, 50);
  if (result != 0) return result;
  char line[512];
  auto next = [&]() { return file.readLine(reinterpret_cast<uint8_t*>(line), 0x1ff); };
  if (next() == 0) Fatal(0, "Bad MasterComponent File");
  if (next() == 0) Fatal(0, "Bad MasterComponent File");
  std::sscanf(line, "MasterArmActuatorID = %d", &MasterArmActuatorID);
  if (next() == 0) Fatal(0, "Bad MasterComponent File");
  std::sscanf(line, "MasterLegActuatorID = %d", &MasterLegActuatorID);
  if (next() == 0) Fatal(0, "Bad MasterComponent File");
  std::sscanf(line, "MasterClanAntiMissileSystemID = %d", &MasterClanAntiMissileSystemID);
  if (next() == 0) Fatal(0, "Bad MasterComponent File");
  std::sscanf(line, "MasterInnerSphereAntiMissileSystemID = %d", &MasterInnerSphereAntiMissileSystemID);
  next();
  if (next() == 0) Fatal(0, "Bad MasterComponent File");
  for (int32_t i = 0; i < count; ++i) {
    if (next() == 0) return -1;
    MasterComponentList[i].initEXCEL(line, uint8_t(i), rangeFactor, sensorFactor);
  }
  file.close();
  return 0;
}

// MCX.EXE 2.99.7.2601 @ 0x00656a80 ?multiplyMasterWeaponRanges@@YAXM@Z (multiplyMasterWeaponRanges)
// Every weapon's ranges (forms 6 to 9) times factor.
void multiplyMasterWeaponRanges(float factor) {
  for (int32_t i = 0; i < NumMasterComponents; ++i) {
    MasterComponent& part = MasterComponentList[i];
    if (part.form >= COMPONENT_FORM_WEAPON && part.form <= COMPONENT_FORM_WEAPON_MISSILE)
      part.multiplyWeaponRanges(factor);
  }
}
