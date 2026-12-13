#pragma once
// logistics\misslog: the original's G:\mcx\logistics\misslog.cpp, the files a mission's result is carried to the next
// in. docs/logistics.md.
#include <cstdint>

class BattleMech;
class GroundVehicle;
class MechWarrior;
struct LogMech;
struct LogVehicle;
struct LogWarrior;

// MCX.EXE 2.99.7.2601 @ 0x00711140 ?destroyAllFITFiles@@YAXPAD@Z (destroyAllFITFiles)
// FIX (A): docs/fixes.md (destroyAllFITFiles).
void destroyAllFITFiles(const char* path);

// sizeof 1: no fields (Mission::EndScenario makes one on its stack, 0x0072bcd2)
class MissionLogisticsBridge {
 public:
  // MCX.EXE 2.99.7.2601 @ 0x007111e0 ?missionResultsStartingFitWriter@MissionLogisticsBridge@@QAEJPAD@Z
  int32_t missionResultsStartingFitWriter(const char* name);
  // MCX.EXE 2.99.7.2601 @ 0x00711cd0 ?missionResultsMechProfileWriter@MissionLogisticsBridge@@QAEJPADPAVBattleMech@@H@Z
  int32_t missionResultsMechProfileWriter(const char* name, BattleMech* mech, int32_t salvaged);
  // MCX.EXE 2.99.7.2601 @ 0x00712380 ?missionResultsVehicleProfileWriter@MissionLogisticsBridge@@QAEJPADPAVGroundVehicle@@@Z
  // (never called; preserved)
  int32_t missionResultsVehicleProfileWriter(const char* name, GroundVehicle* vehicle);
  // MCX.EXE 2.99.7.2601 @ 0x007127b0 ?missionResultsWarriorProfileWriter@MissionLogisticsBridge@@QAEJPADPAVMechWarrior@@@Z
  int32_t missionResultsWarriorProfileWriter(const char* name, MechWarrior* warrior);
  // MCX.EXE 2.99.7.2601 @ 0x00712b30 ?logisticsStartingFitWriter@MissionLogisticsBridge@@QAEJPADH@Z
  int32_t logisticsStartingFitWriter(const char* name, int32_t skipDeployed);
  // MCX.EXE 2.99.7.2601 @ 0x00714cf0 ?logisticsSaveGame@MissionLogisticsBridge@@QAEJPAD@Z
  int32_t logisticsSaveGame(const char* name);
  // MCX.EXE 2.99.7.2601 @ 0x00713ca0 ?logisticsMechProfileWriter@MissionLogisticsBridge@@QAEJPADPAVLogMech@@H@Z
  int32_t logisticsMechProfileWriter(const char* name, LogMech* mech, int32_t required);
  // MCX.EXE 2.99.7.2601 @ 0x007144c0 ?logisticsVehicleProfileWriter@MissionLogisticsBridge@@QAEJPADPAVLogVehicle@@H@Z
  int32_t logisticsVehicleProfileWriter(const char* name, LogVehicle* vehicle, int32_t required);
  // MCX.EXE 2.99.7.2601 @ 0x00714990 ?logisticsWarriorProfileWriter@MissionLogisticsBridge@@QAEJPADPAVLogWarrior@@@Z
  int32_t logisticsWarriorProfileWriter(const char* name, LogWarrior* warrior);
  // MCX.EXE 2.99.7.2601 @ 0x00714cb0 ?logisticsStartingFitReader@MissionLogisticsBridge@@QAEJPAD@Z (never called; preserved)
  int32_t logisticsStartingFitReader(const char* name);
  // MCX.EXE 2.99.7.2601 @ 0x00714cc0 ?logisticsMechProfileReader@MissionLogisticsBridge@@QAEJPAD@Z (never called; preserved)
  int32_t logisticsMechProfileReader(const char* name);
  // MCX.EXE 2.99.7.2601 @ 0x00714cd0 ?logisticsVehicleProfileReader@MissionLogisticsBridge@@QAEJPAD@Z (never called; preserved)
  int32_t logisticsVehicleProfileReader(const char* name);
  // MCX.EXE 2.99.7.2601 @ 0x00714ce0 ?logisticsWarriorProfileReader@MissionLogisticsBridge@@QAEJPAD@Z (never called; preserved)
  int32_t logisticsWarriorProfileReader(const char* name);
  // MCX.EXE 2.99.7.2601 @ 0x00715d60 ?logisticsLoadGame@MissionLogisticsBridge@@QAEJPAD@Z (never called; preserved)
  int32_t logisticsLoadGame(const char* name);
  // MCX.EXE 2.99.7.2601 @ 0x00715d70 ?missionToLogisticsBridgeSave@MissionLogisticsBridge@@QAEJPAD@Z (never called; preserved)
  int32_t missionToLogisticsBridgeSave(const char* name);
};

// What logisticsStartingFitWriter reads of the purchase lists (PurMechList, PurVehicleList, PurPilotList: L23, L24, L24b).
// FIX (A): docs/fixes.md (LogBridgeHooks).
struct PurMechRow {
  const char* file[3];     // the three components' names (+0x0 of each)
  int32_t available[3];    // +0x130 of each
};
struct PurVehicleRow {
  const char* file;        // +0x0 of the vehicle's record
  int32_t available;       // +0x34 of it
};
struct PurPilotRow {
  const char* profile;     // +0x0
  int32_t descIndex;       // +0x134
  int32_t status;          // +0x13c
};
int32_t bridgeMechCount();                                  // 0x00720c80
void bridgeMechInfo(int32_t index, PurMechRow* row);
int32_t bridgeVehicleCount();                               // 0x007237e0
void bridgeVehicleInfo(int32_t index, PurVehicleRow* row);
struct LogBridgeHooks {
  int32_t (*mechCount)() = bridgeMechCount;                          // PurMechList +0x4 (the list at *globalLogPtr +0x208)
  void (*mechInfo)(int32_t index, PurMechRow* row) = bridgeMechInfo;  // PurMechList::getMechInfo 0x00720c50
  int32_t (*vehicleCount)() = bridgeVehicleCount;                           // PurVehicleList +0x4 (+0x20c)
  void (*vehicleInfo)(int32_t index, PurVehicleRow* row) = bridgeVehicleInfo;  // PurVehicleList::getVehicleInfo 0x007237b0
  int32_t (*pilotCount)() = nullptr;                                 // PurPilotList +0x4 (+0x210)
  void (*pilotInfo)(int32_t index, PurPilotRow* row) = nullptr;      // PurPilotList::getPilotInfo 0x00726f40
};
extern LogBridgeHooks logBridgeHooks;

// Mission::EndScenario's call of missionResultsStartingFitWriter on a bridge of its own (0x0072bcd2): the hook's default.
int32_t missionWriteBridge(char* name);
