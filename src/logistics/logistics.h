#pragma once
// G:\mcx\logistics.cpp (docs/logistics.md, L8)
#include <cstddef>
#include <cstdint>

#include "Object/cmponent.h"
#include "gui/aobject.h"
#include "logistics/lport.h"

class ScrollPane;

class FitIniFile;
struct ScenarioPrep;
struct InitPrep;
// Logistics::destroyMultiplayer 0x006f0b60, initializeMultiplayer 0x006f05a0, setUpMPPurchasing 0x006f2080 and
// prepareMultiplayerScenario 0x006fe6a0 on globalLogPtr (logmulti.cpp)
void logDestroyMultiplayer();
void logInitializeMultiplayer();
void logSetUpMPPurchasing(const char* file);
int32_t logPrepareMultiplayerScenario(char* name, const char* bridge);
// Logistics::SendAddMechMessage 0x006fe1c0, SendAddVehicleMessage 0x006fe330 and SendRemoveForceMessage 0x006fe160 on
// globalLogPtr (logmulti.cpp)
void logSendAddMech(struct LogMech* mech, int32_t row, int32_t column);
void logSendAddVehicle(struct LogVehicle* vehicle, int32_t row, int32_t column);
void logSendRemoveForce(int32_t row, int32_t column);

// _LogInventoryStat (0x1c bytes in the original): one of a component's copies. FIX (A): docs/fixes.md (LogInventoryStat).
struct LogInventoryStat {
  uint8_t id;               // +0x00 InventoryList::createStat's counter
  uint8_t hit;              // +0x01
  uint8_t pad02[2];
  int32_t field04;          // +0x04
  uint8_t pad08[4];
  uint8_t field0c;          // +0x0c
  uint8_t pad0d;
  int16_t field0e;          // +0x0e (the amount: getAmount)
  int16_t field10;          // +0x10 (what addItem counts the item with)
  uint8_t location;         // +0x12 (setStatLoc)
  uint8_t pad13;
  uint32_t field14;         // +0x14 (the order addItem keeps the copies in)
  LogInventoryStat* next;   // +0x18
};

class CompPurchaseBlock;
class CompInventoryBlock;

// _LogInventoryItem (0x48 bytes in the original)
struct LogInventoryItem {
  uint8_t masterId;                // +0x00
  uint8_t pad01[3];
  int32_t field04;                 // +0x04 MasterComponent +0x0
  int32_t field08;                 // +0x08 *globalLogPtr +0x149c + masterId * 4
  char name[0x1d];                 // +0x0c .. +0x28 (its last byte is set to 0)
  uint8_t pad29[3];
  int32_t count;                   // +0x2c
  int32_t field30;                 // +0x30 the index in *globalLogPtr +0x220
  char* description;               // +0x34
  LogInventoryStat* stats;         // +0x38
  CompPurchaseBlock* purchase;     // +0x3c
  CompInventoryBlock* inventory;   // +0x40
  LogInventoryItem* next;          // +0x44
};

// The blocks addItem makes beside a component (L17, L24b): lObjects of their own sizes. FIX (A): docs/fixes.md (CompBlocks).
class CompPurchaseBlock : public lObject {
 public:
  // MCX.EXE 2.99.7.2601 @ 0x006e7ce0 (InventoryList::addItem): lObject::operator new(0x594)
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x594); }
  static void operator delete(void* p) { lObject::operator delete(p); }
  ~CompPurchaseBlock() override { CompPurchaseBlock::destroy(); }

  // MCX.EXE 2.99.7.2601 @ 0x00724bd0 ?init@CompPurchaseBlock@@QAEXPAU_LogInventoryItem@@@Z
  void init(LogInventoryItem* data);
  // MCX.EXE 2.99.7.2601 @ 0x00725040 ?destroy@CompPurchaseBlock@@UAEXXZ
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x00725050 ?handleEvent@CompPurchaseBlock@@UAEXPAVaEvent@@@Z
  void handleEvent(aEvent* event) override;
  // MCX.EXE 2.99.7.2601 @ 0x00725860 ?drawBackground@CompPurchaseBlock@@QAEXJJ@Z
  void drawBackground(int32_t atRow, int32_t unused);

  int32_t row = 0;    // +0x4bc (LogInvScreen::reIndexComponents)
  int32_t index = 0;  // +0x4c0
  char texts[0xcc] = {};  // +0x4c4 the size or range, +0x4f7 the tonnage, +0x52a the second text, +0x55d the third (0x33 bytes each)
  LogInventoryItem* item = nullptr;  // +0x590
};

// CompPurchaseBlock::init (L24b) and CompInventoryBlock::init (L17), called by InventoryList::addItem. FIX (A): docs/fixes.md (CompBlocks).
struct InventoryHooks {
  void (*initPurchaseBlock)(CompPurchaseBlock* block, LogInventoryItem* item) = nullptr;  // test seam: unset runs CompPurchaseBlock::init 0x00724bd0
  void (*initInventoryBlock)(CompInventoryBlock* block, LogInventoryItem* item) = nullptr;  // test seam: unset runs CompInventoryBlock::init 0x006d8920
};
extern InventoryHooks inventoryHooks;

extern char objectDesc[];  // 0x00797804 (logistics.obj): "desc.fit"
extern const uint8_t* logisticDialogFadeTable;  // 0x00794740 (g_logistic_dlgfade): 0x00800ad0, AlphaTable + 0x10100; nothing in the exe writes it
extern const uint8_t* logisticFadeTable;  // 0x00794738 (g_logistic_fadetable): starts as 0x008009d0; nothing in the exe writes it
extern char objectPakName[0x20];  // 0x007a54fc

// _LogInventoryList's InventoryList (12 bytes in the original)
class InventoryList {
 public:
  // MCX.EXE 2.99.7.2601 @ 0x006e7c00 ?operator new@InventoryList@@SAPAXI@Z (InventoryList::operator new): the logistics heap
  static void* operator new(size_t size) noexcept;
  // MCX.EXE 2.99.7.2601 @ 0x006e7c20 ?operator delete@InventoryList@@SAXPAX@Z (InventoryList::operator delete)
  static void operator delete(void* p);

  // MCX.EXE 2.99.7.2601 @ 0x006e7980 ?__0InventoryList@@QAE@XZ (InventoryList::InventoryList)
  InventoryList();
  // MCX.EXE 2.99.7.2601 @ 0x006e7990 ?loadDescription@InventoryList@@QAEXJPAU_LogInventoryItem@@@Z
  void loadDescription(int32_t index, LogInventoryItem* item);
  // MCX.EXE 2.99.7.2601 @ 0x006e7af0 ?createStat@InventoryList@@QAEPAU_LogInventoryStat@@EEHEFFE@Z
  LogInventoryStat* createStat(uint8_t a, uint8_t b, int32_t c, uint8_t d, int16_t e, int16_t f, uint8_t g);
  // MCX.EXE 2.99.7.2601 @ 0x006e7b80 ?getItemInfo@InventoryList@@QAEPAU_LogInventoryItem@@J@Z
  LogInventoryItem* getItemInfo(int32_t index);
  // MCX.EXE 2.99.7.2601 @ 0x006e7bb0 ?addCountToItem@InventoryList@@QAEXJJ@Z
  void addCountToItem(int32_t amount, int32_t masterId);
  // MCX.EXE 2.99.7.2601 @ 0x006e7c40 ?destroy@InventoryList@@QAEXXZ
  void destroy();
  // MCX.EXE 2.99.7.2601 @ 0x006e7ce0 ?addItem@InventoryList@@QAEJEPAU_LogInventoryStat@@J@Z
  int32_t addItem(uint8_t masterId, LogInventoryStat* stat, int32_t withBlocks);
  // MCX.EXE 2.99.7.2601 @ 0x006e80a0 ?removeItem@InventoryList@@QAEJEJ@Z
  int32_t removeItem(uint8_t masterId, int32_t statId);
  // MCX.EXE 2.99.7.2601 @ 0x006e81d0 ?getItemStatIndex@InventoryList@@QAEPAU_LogInventoryItem@@J@Z
  LogInventoryItem* getItemStatIndex(int32_t statId);
  // MCX.EXE 2.99.7.2601 @ 0x006e8210 ?getItemStatID@InventoryList@@QAEJEJ@Z (never called; preserved)
  int32_t getItemStatID(uint8_t masterId, int32_t index);
  // MCX.EXE 2.99.7.2601 @ 0x006e8260 ?getIndexFromMasterID@InventoryList@@QAEJE@Z
  int32_t getIndexFromMasterID(uint8_t masterId);
  // MCX.EXE 2.99.7.2601 @ 0x006e8290 ?getMasterIDFromIndex@InventoryList@@QAEJJ@Z
  int32_t getMasterIDFromIndex(int32_t index);
  // MCX.EXE 2.99.7.2601 @ 0x006e82c0 ?getMasterID@InventoryList@@QAEEE@Z (never called; preserved)
  uint8_t getMasterID(uint8_t statId);
  // MCX.EXE 2.99.7.2601 @ 0x006e8320 ?getFacing@InventoryList@@QAEEE@Z
  uint8_t getFacing(uint8_t statId);
  // MCX.EXE 2.99.7.2601 @ 0x006e8380 ?getAmount@InventoryList@@QAEJE@Z (never called; preserved)
  int32_t getAmount(uint8_t statId);
  // MCX.EXE 2.99.7.2601 @ 0x006e83f0 ?getItemName@InventoryList@@QAEPADE@Z (never called; preserved)
  char* getItemName(uint8_t index);
  // MCX.EXE 2.99.7.2601 @ 0x006e8420 ?getItemCount@InventoryList@@QAEJE@Z
  int32_t getItemCount(uint8_t masterId);
  // MCX.EXE 2.99.7.2601 @ 0x006e8450 ?hitItem@InventoryList@@QAEJEE@Z
  int32_t hitItem(uint8_t statId, uint8_t hit);
  // MCX.EXE 2.99.7.2601 @ 0x006e84c0 ?setStatLoc@InventoryList@@QAEJEJ@Z
  int32_t setStatLoc(uint8_t statId, int32_t location);
  // MCX.EXE 2.99.7.2601 @ 0x006e8530 ?getBinaryData@InventoryList@@QAEJPAX@Z. FIX (A): docs/fixes.md (InventoryList::getBinaryData).
  int32_t getBinaryData(void* buffer);
  // MCX.EXE 2.99.7.2601 @ 0x006e85e0 ?sortRange@InventoryList@@QAEPAJXZ (never called; preserved): a new array the caller frees
  int32_t* sortRange();
  // MCX.EXE 2.99.7.2601 @ 0x006e8a70 ?sortName@InventoryList@@QAEPAJXZ (never called; preserved): a new array the caller frees
  int32_t* sortName();

  LogInventoryItem* head = nullptr;  // +0x0
  int32_t count = 0;                 // +0x4
  uint8_t statCounter = 0;           // +0x8
};

// MCX.EXE 2.99.7.2601 @ 0x006e7910 ?logisticsCallback@@YAXXZ (an empty routine)
void logisticsCallback();  // never called; preserved

// FIX (A): docs/fixes.md (LogMech and the lists).
class InventoryBlock;
using LogInvBlock = InventoryBlock;  // +0x248 of a mech, +0x128 of a pilot
struct LogWarrior;
struct LogMech {
  int32_t one;                // +0x00
  char fileName[12];          // +0x04
  char* weightClass;          // +0x10
  char* armorClass;           // +0x14
  char* name;                 // +0x18
  int32_t nameIndex;          // +0x1c
  int32_t size;               // +0x20
  float curTonnage;           // +0x24
  char* icon;                 // +0x28
  char status;                // +0x2c
  uint32_t chassis;           // +0x30
  int32_t cost;               // +0x34
  int32_t baseCost;           // +0x38
  int32_t descIndex;          // +0x40
  char* description;          // +0x44
  float engineTonnage;        // +0x48
  uint32_t engineRating;      // +0x4c
  uint8_t armorType;          // +0x50
  float armorTonnage;         // +0x54
  uint8_t numOther;           // +0x58
  uint8_t numWeapons;         // +0x59
  uint8_t numAmmo;            // +0x5a
  uint8_t field68;            // +0x68
  int32_t br;                 // +0x6c
  int32_t assigned;           // +0x74
  int32_t deployed;           // +0x78
  int32_t required;           // +0x7c
  int32_t notMineYet;         // +0x80
  int32_t field84;            // +0x84
  int32_t commanderId;        // +0x88
  InventoryList* inventory;   // +0x8c
  void* briefingBox;          // +0x90
  int32_t dropRow;            // +0x94
  int32_t dropColumn;         // +0x98
  char* armorText;            // +0x9c
  char* ammoText;             // +0xa0
  char* nameCopy;             // +0xa4
  float weight;               // +0xa8
  float freeTonnage;          // +0xac
  float weaponTonnage;        // +0xb0
  int32_t pilot;              // +0xb4 the pilot's index in the warriors' list (-1 none)
  int32_t fieldB8;            // +0xb8
  int32_t nameVariant;        // +0xbc
  int32_t sellValue;          // +0xc0
  int32_t sortKey;            // +0xc4
  uint8_t part[0x170];        // +0xc8..+0x237
  int32_t chassisBR;          // +0x238
  int32_t pilotModifier;      // +0x23c
  float condition;            // +0x240
  void* repairBlock;          // +0x244
  LogInvBlock* block;         // +0x248
  void* field24c;             // +0x24c
  LogWarrior* warrior;        // +0x250
  LogMech* next;              // +0x254
  int32_t partNumber;         // +0x3c

  // MCX.EXE 2.99.7.2601 @ 0x006eaee0 ?calcPilotModifier@LogMech@@QAEJXZ
  int32_t calcPilotModifier();
  // MCX.EXE 2.99.7.2601 @ 0x006eafe0 ?calcMechCost@LogMech@@QAEXH@Z
  void calcMechCost(int32_t all);
  // MCX.EXE 2.99.7.2601 @ 0x006eb140 ?calcBR@LogMech@@QAEJXZ
  int32_t calcBR();
  // MCX.EXE 2.99.7.2601 @ 0x006eb1a0 ?placeItem@LogMech@@QAEXEJJ@Z
  void placeItem(uint8_t item, int32_t a, int32_t b);
  // MCX.EXE 2.99.7.2601 @ 0x006eb5b0 ?getWeaponLarge@LogMech@@QAEJE@Z
  int32_t getWeaponLarge(uint8_t item);
  // MCX.EXE 2.99.7.2601 @ 0x006eb610 ?getLargeWeaponCount@LogMech@@QAEJJ@Z
  int32_t getLargeWeaponCount(int32_t location);
  // MCX.EXE 2.99.7.2601 @ 0x006eb650 ?getSmallWeaponCount@LogMech@@QAEJJ@Z
  int32_t getSmallWeaponCount(int32_t location);
  // MCX.EXE 2.99.7.2601 @ 0x006ed790 ?loadDescription@LogMech@@QAEXJ@Z
  void loadDescription(int32_t index);
  // MCX.EXE 2.99.7.2601 @ 0x0071aa20 ?calcStatus@LogMech@@QAEMXZ
  float calcStatus();
};
struct LogVehicle {
  int32_t two;                // +0x00
  char fileName[12];          // +0x04
  char* name;                 // +0x18
  int32_t nameIndex;          // +0x1c
  int32_t size;               // +0x20
  float curTonnage;           // +0x24
  char* icon;                 // +0x28
  char status;                // +0x2c
  uint32_t chassis;           // +0x30
  int32_t descIndex;          // +0x40
  char* description;          // +0x44
  float engineTonnage;        // +0x48
  uint32_t engineRating;      // +0x4c
  uint8_t armorType;          // +0x50
  float armorTonnage;         // +0x54
  uint8_t numOther;           // +0x58
  uint8_t numWeapons;         // +0x59
  uint8_t numAmmo;            // +0x5a
  uint8_t field68;            // +0x68
  int32_t assigned;           // +0x74
  int32_t deployed;           // +0x78
  int32_t required;           // +0x7c
  int32_t field80;            // +0x80
  int32_t field84;            // +0x84
  int32_t commanderId;        // +0x88
  InventoryList* inventory;   // +0x8c
  void* briefingBox;          // +0x90
  int32_t dropRow;            // +0x94
  int32_t dropColumn;         // +0x98
  union {
    uint8_t part[0x24];       // +0x9c..+0xbf
    struct {
      char crew[9];           // +0x9c
      uint8_t maxMoveSpeed;   // +0xa5
      uint8_t internalStructure[5];  // +0xa6
      uint8_t maxArmor[5];    // +0xab
      uint8_t curArmor[5];    // +0xb0
      uint8_t pad[3];         // +0xb5
      int32_t cost;           // +0xb8
      int32_t baseCost;       // +0xbc
    };
  };
  void* repairBlock;          // +0xc0
  LogInvBlock* block;         // +0xc4
  void* field0c8;             // +0xc8
  LogVehicle* next;           // +0xcc
  int32_t partNumber;         // +0x3c

  // MCX.EXE 2.99.7.2601 @ 0x006eaf90 ?calcVehicleCost@LogVehicle@@QAEXXZ
  void calcVehicleCost();
  // MCX.EXE 2.99.7.2601 @ 0x006fd470 ?loadDescription@LogVehicle@@QAEXJ@Z
  void loadDescription(int32_t index);
};
struct LogWarrior {
  char fileName[12];          // +0x00
  LogWarrior* next;           // +0x0c
  int32_t size;               // +0x10
  char* name;                 // +0x14
  int32_t id;                 // +0x18
  char* callsign;             // +0x1c
  char* picture;              // +0x20
  char* video;                // +0x24
  char* audio;                // +0x28
  char* brain;                // +0x2c
  int32_t paintScheme;        // +0x30
  int32_t rank;               // +0x34
  int32_t nameIndex;          // +0x38
  int32_t descIndex;          // +0x3c
  char* description;          // +0x40
  int32_t field44;            // +0x44
  int8_t personality[4];      // +0x48
  int8_t skills[12];          // +0x4c: skills, original skills, starting skills
  float skillPoints[4];       // +0x58
  int8_t mechClass;           // +0x68
  int8_t mechType;            // +0x69
  int8_t weaponClass;         // +0x6a
  uint8_t weaponTypes[2];     // +0x6b
  float wounds;               // +0x70
  float health;               // +0x74
  int32_t status;             // +0x78
  int32_t field7c;            // +0x7c
  int32_t field80;            // +0x80
  int32_t field84;            // +0x84
  uint8_t field88;            // +0x88
  int32_t assigned;           // +0x8c
  int32_t deployed;           // +0x90
  int32_t sold;               // +0x94
  int32_t notMineYet;         // +0x98
  int32_t ejected;            // +0x9c
  LogInvBlock* block;         // +0x128

  // MCX.EXE 2.99.7.2601 @ 0x006fd290 ?calcRank@LogWarrior@@QAEXXZ
  void calcRank();
  // MCX.EXE 2.99.7.2601 @ 0x006fd300 ?loadDescription@LogWarrior@@QAEXJ@Z
  void loadDescription(int32_t index);
};
class PacketFile;
class LogMechList {
 public:
  static void* operator new(size_t size) noexcept;
  static void operator delete(void* p);

  // MCX.EXE 2.99.7.2601 @ 0x006eae30 ??0LogMechList@@QAE@XZ
  LogMechList() = default;
  // MCX.EXE 2.99.7.2601 @ 0x006eae80 ?destroy@LogMechList@@QAEXXZ
  void destroy();
  // MCX.EXE 2.99.7.2601 @ 0x006eaeb0 ?getMechIndex@LogMechList@@QAEJPAVLogMech@@@Z
  int32_t getMechIndex(LogMech* mech);
  // MCX.EXE 2.99.7.2601 @ 0x006eb6c0 ?addMech@LogMechList@@QAEPAVLogMech@@PADHHH@Z
  LogMech* addMech(const char* name, int32_t required, int32_t sorted, int32_t blocks);
  // MCX.EXE 2.99.7.2601 @ 0x006eb760 ?replaceMech@LogMechList@@QAEJPAVPacketFile@@J@Z
  int32_t replaceMech(PacketFile* file, int32_t packet);
  // MCX.EXE 2.99.7.2601 @ 0x006eb920 ?addMech@LogMechList@@QAEPAVLogMech@@PAVPacketFile@@J@Z
  LogMech* addMech(PacketFile* file, int32_t packet);
  // MCX.EXE 2.99.7.2601 @ 0x006eb9b0 ?addMech@LogMechList@@QAEPAVLogMech@@PAVFitIniFile@@HHH@Z. FIX (A): docs/fixes.md (LogMechList::addMech).
  LogMech* addMech(FitIniFile* file, int32_t required, int32_t sorted, int32_t blocks);
  // MCX.EXE 2.99.7.2601 @ 0x006ed460 ?addMech@LogMechList@@QAEJPAVLogMech@@H@Z
  int32_t addMech(LogMech* mech, int32_t sorted);
  // MCX.EXE 2.99.7.2601 @ 0x006ed4c0 ?extractMech@LogMechList@@QAEJJPAPAVLogMech@@@Z
  int32_t extractMech(int32_t index, LogMech** out);
  // MCX.EXE 2.99.7.2601 @ 0x006ed530 ?removeMech@LogMechList@@QAEJE@Z
  int32_t removeMech(uint8_t index);
  // MCX.EXE 2.99.7.2601 @ 0x006ed570 ?removeMech@LogMechList@@QAEJPAVLogMech@@@Z
  int32_t removeMech(LogMech* mech);
  // MCX.EXE 2.99.7.2601 @ 0x006ed5b0 ?deleteMech@LogMechList@@QAEJPAVLogMech@@0@Z
  int32_t deleteMech(LogMech* mech, LogMech* previous);
  // MCX.EXE 2.99.7.2601 @ 0x006ed900 ?getMechCount@LogMechList@@QAEJXZ
  int32_t getMechCount();
  // MCX.EXE 2.99.7.2601 @ 0x006ed910 ?getMechSize@LogMechList@@QAEJK@Z (never called; preserved)
  int32_t getMechSize(uint32_t index);
  // MCX.EXE 2.99.7.2601 @ 0x006ed950 ?getMechPilotIndex@LogMechList@@QAEJJ@Z
  int32_t getMechPilotIndex(int32_t index);
  // MCX.EXE 2.99.7.2601 @ 0x006ed990 ?getMechInfo@LogMechList@@QAEJJPAPAVLogMech@@@Z
  int32_t getMechInfo(int32_t index, LogMech** out);
  // MCX.EXE 2.99.7.2601 @ 0x006ed9d0 ?getBinaryData@LogMechList@@QAEJKPAX@Z (never called; preserved)
  int32_t getBinaryData(uint32_t index, void* buffer);
  // MCX.EXE 2.99.7.2601 @ 0x006eda80 ?saveMechText@LogMechList@@QAEJPADJ@Z
  int32_t saveMechText(const char* name, int32_t index);
  // MCX.EXE 2.99.7.2601 @ 0x006edac0 ?saveMechBinary@LogMechList@@QAEJPADJ@Z (never called; preserved)
  int32_t saveMechBinary(const char* name, int32_t index);

  LogMech* head = nullptr;  // +0x0
  int32_t count = 0;        // +0x4
  uint32_t owner = 0;       // +0x8 (0x006f0617)
};
class LogVehicleList {
 public:
  static void* operator new(size_t size) noexcept;
  static void operator delete(void* p);

  // MCX.EXE 2.99.7.2601 @ 0x006fb520 ??0LogVehicleList@@QAE@XZ
  LogVehicleList() = default;
  // MCX.EXE 2.99.7.2601 @ 0x006fb570 ?destroy@LogVehicleList@@QAEXXZ
  void destroy();
  // MCX.EXE 2.99.7.2601 @ 0x006fb5a0 ?getVehicleIndex@LogVehicleList@@QAEJPAVLogVehicle@@@Z
  int32_t getVehicleIndex(LogVehicle* vehicle);
  // MCX.EXE 2.99.7.2601 @ 0x006fb5d0 ?addVehicle@LogVehicleList@@QAEPAVLogVehicle@@PADHHH@Z
  LogVehicle* addVehicle(const char* name, int32_t required, int32_t sorted, int32_t blocks);
  // MCX.EXE 2.99.7.2601 @ 0x006fb670 ?replaceVehicle@LogVehicleList@@QAEJPAVPacketFile@@J@Z (never called; preserved)
  int32_t replaceVehicle(PacketFile* file, int32_t packet);
  // MCX.EXE 2.99.7.2601 @ 0x006fb680 ?addVehicle@LogVehicleList@@QAEPAVLogVehicle@@PAVPacketFile@@J@Z
  LogVehicle* addVehicle(PacketFile* file, int32_t packet);
  // MCX.EXE 2.99.7.2601 @ 0x006fb710 ?addVehicle@LogVehicleList@@QAEPAVLogVehicle@@PAVFitIniFile@@HHH@Z. FIX (A): docs/fixes.md (LogVehicleList::addVehicle).
  LogVehicle* addVehicle(FitIniFile* file, int32_t required, int32_t sorted, int32_t blocks);
  // MCX.EXE 2.99.7.2601 @ 0x006fc380 ?removeVehicle@LogVehicleList@@QAEJE@Z
  int32_t removeVehicle(uint8_t index);
  // MCX.EXE 2.99.7.2601 @ 0x006fc3c0 ?removeVehicle@LogVehicleList@@QAEJPAVLogVehicle@@@Z
  int32_t removeVehicle(LogVehicle* vehicle);
  // MCX.EXE 2.99.7.2601 @ 0x006fc400 ?deleteVehicle@LogVehicleList@@QAEJPAVLogVehicle@@0@Z
  int32_t deleteVehicle(LogVehicle* vehicle, LogVehicle* previous);
  // MCX.EXE 2.99.7.2601 @ 0x006fc520 ?getVehicleInfo@LogVehicleList@@QAEJJAAPAVLogVehicle@@@Z
  int32_t getVehicleInfo(int32_t index, LogVehicle*& out);
  // MCX.EXE 2.99.7.2601 @ 0x006fc560 ?getVehicleCount@LogVehicleList@@QAEJXZ
  int32_t getVehicleCount();
  // MCX.EXE 2.99.7.2601 @ 0x006fc570 ?getVehicleSize@LogVehicleList@@QAEJK@Z (never called; preserved)
  int32_t getVehicleSize(uint32_t index);
  // MCX.EXE 2.99.7.2601 @ 0x006fc5b0 ?getBinaryData@LogVehicleList@@QAEJKPAX@Z (never called; preserved)
  int32_t getBinaryData(uint32_t index, void* buffer);
  // MCX.EXE 2.99.7.2601 @ 0x006fc660 ?saveVehicleText@LogVehicleList@@QAEJPADJ@Z
  int32_t saveVehicleText(const char* name, int32_t index);
  // MCX.EXE 2.99.7.2601 @ 0x006fc6a0 ?saveVehicleBinary@LogVehicleList@@QAEJPADJ@Z (never called; preserved)
  int32_t saveVehicleBinary(const char* name, int32_t index);

  LogVehicle* head = nullptr;  // +0x0
  int32_t count = 0;           // +0x4
  uint32_t owner = 0;          // +0x8 (0x006f064a)
};
class LogWarriorList {
 public:
  // MCX.EXE 2.99.7.2601 @ 0x006e8fc0 ??0LogWarriorList@@QAE@XZ
  LogWarriorList() = default;
  // MCX.EXE 2.99.7.2601 @ 0x006e8fd0 ?destroy@LogWarriorList@@QAEXXZ
  void destroy();
  // MCX.EXE 2.99.7.2601 @ 0x006e9000 ?addWarrior@LogWarriorList@@QAEJPADH@Z
  int32_t addWarrior(const char* name, int32_t sorted);
  // MCX.EXE 2.99.7.2601 @ 0x006e9080 ?replaceWarrior@LogWarriorList@@QAEJPAVPacketFile@@J@Z
  int32_t replaceWarrior(PacketFile* file, int32_t packet);
  // MCX.EXE 2.99.7.2601 @ 0x006e9620 ?addWarrior@LogWarriorList@@QAEJPAVPacketFile@@JH@Z
  int32_t addWarrior(PacketFile* file, int32_t packet, int32_t sorted);
  // MCX.EXE 2.99.7.2601 @ 0x006e96b0 ?addWarrior@LogWarriorList@@QAEJPAVFitIniFile@@H@Z. FIX (A): docs/fixes.md (LogWarriorList::addWarrior).
  int32_t addWarrior(FitIniFile* file, int32_t sorted);
  // MCX.EXE 2.99.7.2601 @ 0x006ea4a0 ?addWarrior@LogWarriorList@@QAEJPAVLogWarrior@@H@Z
  int32_t addWarrior(LogWarrior* warrior, int32_t sorted);
  // MCX.EXE 2.99.7.2601 @ 0x006ea570 ?extractWarrior@LogWarriorList@@QAEJJAAPAVLogWarrior@@@Z
  int32_t extractWarrior(int32_t index, LogWarrior*& out);
  // MCX.EXE 2.99.7.2601 @ 0x006ea5d0 ?heal@LogWarriorList@@QAEXJ@Z
  void heal(int32_t amount);
  // MCX.EXE 2.99.7.2601 @ 0x006ea630 ?removeWarriorAtIndex@LogWarriorList@@QAEJJ@Z
  int32_t removeWarriorAtIndex(int32_t index);
  // MCX.EXE 2.99.7.2601 @ 0x006ea660 ?removeWarrior@LogWarriorList@@QAEJE@Z
  int32_t removeWarrior(uint8_t id);
  // MCX.EXE 2.99.7.2601 @ 0x006ea690 ?deleteWarrior@LogWarriorList@@QAEJPAVLogWarrior@@0@Z
  int32_t deleteWarrior(LogWarrior* warrior, LogWarrior* previous);
  // MCX.EXE 2.99.7.2601 @ 0x006ea7c0 ?getWarriorCount@LogWarriorList@@QAEJXZ
  int32_t getWarriorCount();
  // MCX.EXE 2.99.7.2601 @ 0x006ea7d0 ?getWarriorSize@LogWarriorList@@QAEJK@Z (never called; preserved)
  int32_t getWarriorSize(uint32_t id);
  // MCX.EXE 2.99.7.2601 @ 0x006ea800 ?getWarriorProfile@LogWarriorList@@QAEJKPAD@Z
  int32_t getWarriorProfile(uint32_t id, char* out);
  // MCX.EXE 2.99.7.2601 @ 0x006ea850 ?getWarriorBrain@LogWarriorList@@QAEJKPAD@Z
  int32_t getWarriorBrain(uint32_t id, char* out);
  // MCX.EXE 2.99.7.2601 @ 0x006ea8a0 ?getID@LogWarriorList@@QAEJJ@Z
  int32_t getID(int32_t index);
  // MCX.EXE 2.99.7.2601 @ 0x006ea8d0 ?getBinaryData@LogWarriorList@@QAEJKPAX@Z (never called; preserved)
  int32_t getBinaryData(uint32_t id, void* buffer);
  // MCX.EXE 2.99.7.2601 @ 0x006ea9f0 ?saveWarriorText@LogWarriorList@@QAEJPADJ@Z
  int32_t saveWarriorText(const char* name, int32_t index);
  // MCX.EXE 2.99.7.2601 @ 0x006eaa30 ?getWarriorInfo@LogWarriorList@@QAEJJAAPAVLogWarrior@@@Z
  int32_t getWarriorInfo(int32_t index, LogWarrior*& out);
  // MCX.EXE 2.99.7.2601 @ 0x006eaa70 ?getWarriorIndex@LogWarriorList@@QAEJPAVLogWarrior@@@Z
  int32_t getWarriorIndex(LogWarrior* warrior);
  // MCX.EXE 2.99.7.2601 @ 0x006eaaa0 ?exists@LogWarriorList@@QAEHPAD@Z
  int32_t exists(const char* callsign);
  // MCX.EXE 2.99.7.2601 @ 0x006eab00 ?saveWarriorBinary@LogWarriorList@@QAEJPADJ@Z (never called; preserved)
  int32_t saveWarriorBinary(const char* name, int32_t index);
  // MCX.EXE 2.99.7.2601 @ 0x006eac50 ?setDeployed@LogWarriorList@@QAEXJH@Z
  void setDeployed(int32_t index, int32_t deployed);
  // MCX.EXE 2.99.7.2601 @ 0x006eac90 ?reorder@LogWarriorList@@QAEXXZ
  void reorder();

  LogWarrior* head = nullptr;  // +0x0
  int32_t count = 0;           // +0x4
};
// FIX (A): docs/fixes.md (LogWarriorHooks)
struct LogWarriorHooks {
  LogInvBlock* (*newPilotBlock)(LogWarrior* warrior) = nullptr;  // lObject::operator new(0x4d8), PilotInventoryBlock::init 0x006d5f60
  void (*destroyBlock)(void* block) = nullptr;                   // the block's destructor (vtable slot 0, 1)
};
extern LogWarriorHooks logWarriorHooks;
// FIX (A): docs/fixes.md (LogVehicleHooks)
struct LogVehicleHooks {
  LogInvBlock* (*newInventoryBlock)(LogVehicle* vehicle) = nullptr;  // lObject::operator new(0x4d4), VehicleInventoryBlock::init 0x006d7410
  void* (*newRepairBlock)(LogVehicle* vehicle) = nullptr;            // test seam: unset runs lObject::operator new(0x4e0) and VehicleRepairBlock::init 0x0071d4d0
  void (*destroyBlock)(void* block) = nullptr;                       // the block's destructor (vtable slot 0, 1)
};
extern LogVehicleHooks logVehicleHooks;
struct LogisticsHooks {
  void (*setPilotStats)(void* repairBlock, lPort* port) = nullptr;              // test seam: unset runs MechRepairBlock::setPilotStats 0x0071b3e0
  void (*setPilotHealth)(void* repairBlock, lPort* port) = nullptr;             // test seam: unset runs MechRepairBlock::setPilotHealth 0x0071b940
  void (*clearPilot)(void* repairBlock) = nullptr;                              // test seam: unset runs MechRepairBlock::clearPilot 0x0071b300
};
extern LogisticsHooks logisticsHooks;

// FIX (A): docs/fixes.md (LogMechHooks)
void logMechDestroyBlock(void* block);  // the block's scalar deleting destructor (vtable slot 0, 1)
struct LogMechHooks {
  void* (*newRepairBlock)(LogMech* mech) = nullptr;                    // test seam: unset runs lObject::operator new(0x584) and MechRepairBlock::init 0x00715f20
  LogInvBlock* (*newInventoryBlock)(LogMech* mech) = nullptr;          // lObject::operator new(0x4cc), MechInventoryBlock::init 0x006d4720
  void (*destroyBlock)(void* block) = logMechDestroyBlock;             // the block's destructor (vtable slot 0, 1)
  void (*removeFromInventoryPane)(void* repairBlock) = nullptr;        // 0x006ed5b0: slot 0x2c of the pane at globalLogPtr +0x4e8 +0x4c8
};
extern LogMechHooks logMechHooks;

// MCX.EXE 2.99.7.2601 @ 0x006e7920 ?CompareLogMechIDs@@YAHPBX0@Z (CompareLogMechIDs, never called; preserved)
int32_t CompareLogMechIDs(const void* a, const void* b);
// MCX.EXE 2.99.7.2601 @ 0x006e7950 ?CompareLogVehicleIDs@@YAHPBX0@Z (CompareLogVehicleIDs, never called; preserved)
int32_t CompareLogVehicleIDs(const void* a, const void* b);

// DragIcon (0x4bc bytes, vtable 0x007811cc)
class DragIcon : public lObject {
 public:
  // MCX.EXE 2.99.7.2601 @ 0x006fc7d0 ?display@DragIcon@@UAEXXZ (DragIcon::display)
  void display() override;
};

// DropSlot: one of a team's 12 multiplayer drop slots (Logistics +0x420, +0x450). 0xc bytes (0x006f09f4)
class DropSlot {
 public:
  int32_t zone = 0;      // +0x0
  int32_t slot = 0;      // +0x4
  void* unit = nullptr;  // +0x8 a LogMech or a LogVehicle (its +0x0: 1 a mech)

  // MCX.EXE 2.99.7.2601 @ 0x006ffa10 ??2DropSlot@@SAPAXI@Z (DropSlot::operator new): the logistics heap
  static void* operator new(size_t size) noexcept;
  // MCX.EXE 2.99.7.2601 @ 0x006ffa30 ??3DropSlot@@SAXPAX@Z (DropSlot::operator delete)
  static void operator delete(void* p);
};

// The blocks the mech lab's panes hold (L16, L17, L19, L22, L23, L24, L24b), as far as LogInvScreen reaches into them: the
// pane children's lObject part and the numbers it writes. FIX (A): docs/fixes.md (LogInvScreen).
class LogPaneBlock : public lObject {
 public:
  int32_t row = 0;    // +0x4bc (a repair or purchase block's place in its pane)
  int32_t index = 0;  // +0x4c0 (an inventory block's place in its pane)
  int32_t state = 0;  // +0x4c8 (a mech purchase block's picture)
};
// The purchase lists' nodes, as far as LogInvScreen walks them (L23, L24, L24b). FIX (A): docs/fixes.md (LogInvScreen).
// 0x148 bytes (docs/logistics.md, L23)
struct PurMechData {
  char file[0xc];             // +0x00 the profile's name (strncpy 0xb)
  char name[0x2c];            // +0x0c the localized name (+0x34 is its end)
  float tonnage;              // +0x38
  int32_t nameIndex;          // +0x3c
  int32_t cost;               // +0x40
  uint8_t maxRunSpeed;        // +0x44
  float armorTonnage;         // +0x48
  uint8_t armor[22];          // +0x4c maximum and current points of each of the eleven plates, in pairs
  uint8_t numOther;           // +0x62
  uint8_t numWeapons;         // +0x63
  uint8_t numAmmo;            // +0x64
  uint8_t internal[8];        // +0x65 each location's current internal structure
  uint8_t slots[8][12][2];    // +0x6d each location's critical slots: the item and its hit
  int32_t stock;              // +0x130 how many the player may buy
  int32_t battleValue;        // +0x134
  int32_t chassisBR;          // +0x138
  InventoryList* inventory;   // +0x13c
  char* description;          // +0x140
  int32_t descIndex;          // +0x144
  // MCX.EXE 2.99.7.2601 @ 0x00726f90 ?loadDescription@PurMechData@@QAEXJ@Z
  void loadDescription(int32_t index);
  // MCX.EXE 2.99.7.2601 @ 0x00727140 ?calcBR@PurMechData@@QAEJXZ
  int32_t calcBR();
};
struct PurMechNode {
  PurMechData* variant[3];  // +0x0, +0x4, +0x8
  LogPaneBlock* block;      // +0xc
  PurMechNode* next;        // +0x10
};
struct PurMechList {
  PurMechNode* head;  // +0x0
  int32_t count;      // +0x4 (PurMechList::getMechCount 0x00720c80)
  // MCX.EXE 2.99.7.2601 @ 0x0071faf0 ?0PurMechList@@QAE@XZ
  PurMechList() { init(); }
  // MCX.EXE 2.99.7.2601 @ 0x0071fb00 ?init@PurMechList@@QAEXXZ
  void init();
  // MCX.EXE 2.99.7.2601 @ 0x0071fb10 ?destroy@PurMechList@@QAEXXZ
  void destroy();
  // MCX.EXE 2.99.7.2601 @ 0x0071fc10 ?addMech@PurMechList@@QAEJPAVPurMech@@PADJ@Z
  int32_t addMech(PurMechNode* node, const char* name, int32_t slot);
  // MCX.EXE 2.99.7.2601 @ 0x007209e0 ?addMech@PurMechList@@QAEJPADJ0J0J@Z
  int32_t addMech(const char* a, int32_t aCount, const char* j, int32_t jCount, const char* w, int32_t wCount);
  // MCX.EXE 2.99.7.2601 @ 0x00720b40 ?modMech@PurMechList@@QAEJPADJJJ@Z
  int32_t modMech(const char* a, int32_t aCount, int32_t jCount, int32_t wCount);
  // MCX.EXE 2.99.7.2601 @ 0x00720c40 ?removeMech@PurMechList@@QAEJE@Z (returns 0; never called; preserved)
  int32_t removeMech(uint8_t index);
  // MCX.EXE 2.99.7.2601 @ 0x00720c50 ?getMechInfo@PurMechList@@QAEJJAAPAVPurMech@@@Z
  int32_t getMechInfo(int32_t index, PurMechNode*& out);
  // MCX.EXE 2.99.7.2601 @ 0x00720c80 ?getMechCount@PurMechList@@QAEJXZ
  int32_t getMechCount() const { return count; }
};
// 0x3c bytes (docs/logistics.md, L24)
struct PurVehicleData {
  char file[0xc];             // +0x00 the profile's name (strncpy 9)
  char* name;                 // +0x0c the localized name (the logistics heap)
  float tonnage;              // +0x10
  int32_t nameIndex;          // +0x14
  int32_t points;             // +0x18 ResourcePoints
  int32_t cost;               // +0x1c PurVehicle::calcVehicleCost
  int32_t descIndex;          // +0x20
  char* description;          // +0x24 (the logistics heap)
  uint8_t maxMoveSpeed;       // +0x28
  float armorTonnage;         // +0x2c
  uint8_t numOther;           // +0x30
  uint8_t numWeapons;         // +0x31
  uint8_t numAmmo;            // +0x32
  int32_t stock;              // +0x34 how many the player may buy
  InventoryList* inventory;   // +0x38
  // MCX.EXE 2.99.7.2601 @ 0x00727410 ?loadDescription@PurVehicleData@@QAEXJ@Z
  void loadDescription(int32_t index);
};
struct PurVehicleNode {
  PurVehicleData* data;   // +0x0
  LogPaneBlock* block;    // +0x4
  PurVehicleNode* next;   // +0x8
  // MCX.EXE 2.99.7.2601 @ 0x007273d0 ?calcVehicleCost@PurVehicle@@QAEXXZ
  void calcVehicleCost();
};
struct PurVehicleList {
  PurVehicleNode* head;  // +0x0
  int32_t count;         // +0x4 (PurVehicleList::getVehicleCount 0x007237e0)
  // MCX.EXE 2.99.7.2601 @ 0x00722d60 ??0PurVehicleList@@QAE@XZ
  PurVehicleList() { init(); }
  // MCX.EXE 2.99.7.2601 @ 0x00722d70 ?init@PurVehicleList@@QAEXXZ
  void init();
  // MCX.EXE 2.99.7.2601 @ 0x00722d80 ?destroy@PurVehicleList@@QAEXXZ
  void destroy();
  // MCX.EXE 2.99.7.2601 @ 0x00722e60 ?modVehicle@PurVehicleList@@QAEJPADJ@Z
  int32_t modVehicle(const char* name, int32_t delta);
  // MCX.EXE 2.99.7.2601 @ 0x00722f00 ?addVehicle@PurVehicleList@@QAEJPADJ@Z
  int32_t addVehicle(const char* name, int32_t stock);
  // MCX.EXE 2.99.7.2601 @ 0x007237a0 ?removeVehicle@PurVehicleList@@QAEJE@Z (returns 0; never called; preserved)
  int32_t removeVehicle(uint8_t index);
  // MCX.EXE 2.99.7.2601 @ 0x007237b0 ?getVehicleInfo@PurVehicleList@@QAEJJAAPAVPurVehicle@@@Z
  int32_t getVehicleInfo(int32_t index, PurVehicleNode*& out);
  // MCX.EXE 2.99.7.2601 @ 0x007237e0 ?getVehicleCount@PurVehicleList@@QAEJXZ
  int32_t getVehicleCount() const { return count; }
};
// A PurPilotList record (new 0x148 bytes, PurPilotList::addPilot 0x007269d0) and the list of them (docs/logistics.md, L24b).
class PilotPurchaseBlock;
struct PurPilotData {
  char profile[0xc];     // +0x0 (strncpy 0xd: the 13th byte is the callsign's first)
  char callsign[0x15];   // +0xc
  char audio[0xff];      // +0x21
  int32_t nameIndex;     // +0x120
  char piloting;         // +0x124
  char gunnery;          // +0x125
  char jumping;          // +0x126
  char sensors;          // +0x127
  char wounds;           // +0x128
  int32_t rank;          // +0x12c
  int32_t cost;          // +0x130
  int32_t descIndex;     // +0x134
  char* description;     // +0x138
  int32_t status;        // +0x13c
  LogPaneBlock* block;   // +0x140 (a PilotPurchaseBlock)
  PurPilotData* next;    // +0x144

  // MCX.EXE 2.99.7.2601 @ 0x007271a0 ?calcRank@PurPilotData@@QAEXXZ
  void calcRank();
  // MCX.EXE 2.99.7.2601 @ 0x00727250 ?loadDescription@PurPilotData@@QAEXJ@Z
  void loadDescription(int32_t index);
};
using PurPilotNode = PurPilotData;
struct PurPilotList {
  PurPilotData* head;  // +0x0
  int32_t count;       // +0x4
  // MCX.EXE 2.99.7.2601 @ 0x00726960 ?destroy@PurPilotList@@QAEXXZ
  void destroy();
  // MCX.EXE 2.99.7.2601 @ 0x007269d0 ?addPilot@PurPilotList@@QAEJPADJ@Z
  int32_t addPilot(const char* profile, int32_t status);
  // MCX.EXE 2.99.7.2601 @ 0x00726ea0 ?removePilot@PurPilotList@@QAEJJ@Z
  int32_t removePilot(int32_t index);
  // MCX.EXE 2.99.7.2601 @ 0x00726f00 ?setPilotStatus@PurPilotList@@QAEXJJ@Z
  void setPilotStatus(int32_t descIndex, int32_t status);
  // MCX.EXE 2.99.7.2601 @ 0x00726f40 ?getPilotInfo@PurPilotList@@QAEJJAAPAVPurPilotData@@@Z
  int32_t getPilotInfo(int32_t index, PurPilotData*& out);
  // MCX.EXE 2.99.7.2601 @ 0x00726f70 ?getVisiblePilotCount@PurPilotList@@QAEJXZ
  int32_t getVisiblePilotCount() const {
    int32_t visible = 0;
    for (const PurPilotData* node = head; node != nullptr; node = node->next)
      if (node->status == 0) ++visible;
    return visible;
  }
};

// The mech lab's two screens, as far as Logistics reaches into them (L22 and L25 give the rest). FIX (A): docs/fixes.md (LogInvScreen).
class LogInvScreen : public lObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x4ec); }
  static void operator delete(void* p) { lObject::operator delete(p); }
  int32_t field4bc = 0;      // +0x4bc
  int32_t timerOn = 0;       // +0x4c0 (the lobby timer is set)
  ScrollPane* inventoryPane = nullptr;  // +0x4c4
  ScrollPane* pane = nullptr;  // +0x4c8
  LogMech* selectedMech = nullptr;        // +0x4cc (the mech lab's selected mech: RepairScreen::selectMech)
  LogVehicle* selectedVehicle = nullptr;  // +0x4d0 (the mech lab's selected vehicle)
  lPort* mechPort = nullptr;       // +0x4cc of the purchase screen (the mechs' pictures)
  lPort* pilotPort = nullptr;      // +0x4d0 of the purchase screen
  lPort* componentPort = nullptr;  // +0x4d4 of the purchase screen
  lPort* vehiclePort = nullptr;    // +0x4d8 of the purchase screen
  lPort* infoPort[4] = {};   // +0x4dc to +0x4e8 (the purchase screen's info pictures: lspbim00, lspbip00, lspbic00, lspbiv00)

  // MCX.EXE 2.99.7.2601 @ 0x00708e40 ?createVehiclePane@LogInvScreen@@QAEXXZ
  void createVehiclePane();
  // MCX.EXE 2.99.7.2601 @ 0x00709040 ?createPurVehiclePane@LogInvScreen@@QAEXH@Z
  void createPurVehiclePane(int32_t rebuild);
  // MCX.EXE 2.99.7.2601 @ 0x00709660 ?createMechInvBlock@LogInvScreen@@QAEXXZ
  void createMechInvBlock();
  // MCX.EXE 2.99.7.2601 @ 0x00709750 ?createVhclInvBlock@LogInvScreen@@QAEXXZ
  void createVhclInvBlock();
  // MCX.EXE 2.99.7.2601 @ 0x00709840 ?createPilotInvBlock@LogInvScreen@@QAEXXZ
  void createPilotInvBlock();
  // MCX.EXE 2.99.7.2601 @ 0x00709950 ?drawBlankInvInfoBlock@LogInvScreen@@QAEXJ@Z
  void drawBlankInvInfoBlock(int32_t mode);
  // MCX.EXE 2.99.7.2601 @ 0x00709a50 ?createCompInvBlock@LogInvScreen@@QAEXXZ
  void createCompInvBlock();
  // MCX.EXE 2.99.7.2601 @ 0x00709b20 ?setUpMechInv@LogInvScreen@@QAEXHH@Z
  void setUpMechInv(int32_t scroll, int32_t background);
  // MCX.EXE 2.99.7.2601 @ 0x00709de0 ?setUpMechPurchase@LogInvScreen@@QAEXXZ
  void setUpMechPurchase();
  // MCX.EXE 2.99.7.2601 @ 0x00709f60 ?setUpPilotInv@LogInvScreen@@QAEXHH@Z
  void setUpPilotInv(int32_t scroll, int32_t background);
  // MCX.EXE 2.99.7.2601 @ 0x0070a230 ?setUpCompInv@LogInvScreen@@QAEXHH@Z
  void setUpCompInv(int32_t scroll, int32_t background);
  // MCX.EXE 2.99.7.2601 @ 0x0070a500 ?setUpVhclInv@LogInvScreen@@QAEXHH@Z
  void setUpVhclInv(int32_t scroll, int32_t background);
  // MCX.EXE 2.99.7.2601 @ 0x0070a7c0 ?setUpVehiclePurchase@LogInvScreen@@QAEXXZ
  void setUpVehiclePurchase();
  // MCX.EXE 2.99.7.2601 @ 0x0070a8f0 ?setUpPilotPurchase@LogInvScreen@@QAEXXZ
  void setUpPilotPurchase();
  // MCX.EXE 2.99.7.2601 @ 0x0070aa20 ?reIndexComponents@LogInvScreen@@QAEXXZ
  void reIndexComponents();
  // MCX.EXE 2.99.7.2601 @ 0x0070aaa0 ?setUpCompPurchase@LogInvScreen@@QAEXXZ
  void setUpCompPurchase();
  // MCX.EXE 2.99.7.2601 @ 0x0070abc0 ?removePilot@LogInvScreen@@QAEXJ@Z
  void removePilot(int32_t index);
};
// The drawing of the blocks LogInvScreen makes, which belongs to later stories. FIX (A): docs/fixes.md (LogInvScreenHooks).
struct LogInvScreenHooks {
  void (*mechRepairDraw)(LogPaneBlock* block, int32_t row, lPort* port) = nullptr;      // test seam: unset runs MechRepairBlock::drawBackground 0x007191b0
  void (*vehicleRepairDraw)(LogPaneBlock* block, int32_t row, lPort* port) = nullptr;   // test seam: unset runs VehicleRepairBlock::drawBackground 0x0071df00
  void (*mechPurchaseDraw)(LogPaneBlock* block, int32_t row) = nullptr;                 // test seam: unset runs MechPurchaseBlock::drawBackground 0x00721810
  void (*mechInventoryDraw)(LogPaneBlock* block) = nullptr;                             // test seam: unset runs MechInventoryBlock::drawBackground 0x006d47d0 (L16)
  void (*vehiclePurchaseDraw)(LogPaneBlock* block, int32_t row) = nullptr;              // test seam: unset runs VehiclePurchaseBlock::drawBackground 0x00724270
  void (*componentPurchaseDraw)(CompPurchaseBlock* block, int32_t row, int32_t masterId) = nullptr;  // test seam: unset runs CompPurchaseBlock::drawBackground 0x00725860
  void (*pilotPurchaseDraw)(LogPaneBlock* block, int32_t row) = nullptr;                // test seam: unset runs PilotPurchaseBlock::drawBackground 0x00726510
  void (*pilotInventoryDraw)(LogPaneBlock* block) = nullptr;                            // test seam: unset runs PilotInventoryBlock::drawBackground 0x006d6080 (L16)
  void (*vehicleInventoryDraw)(LogPaneBlock* block) = nullptr;                          // VehicleInventoryBlock::drawBackground 0x006d85b0 (L17)
  void (*componentInventoryDraw)(CompInventoryBlock* block) = nullptr;                  // CompInventoryBlock::drawBackground 0x006da2c0 (L17)
};
extern LogInvScreenHooks logInvScreenHooks;
// The routines Logistics' screen switching calls that belong to later stories, and the Win32 calls it makes.
// FIX (A): docs/fixes.md (LogScreenHooks).
void logActivateTgaPalette(const char* name);  // aSystem::activatePaletteFromTGA 0x00615240
uint32_t logCounter();                         // QueryPerformanceCounter 0x0077a0ac (import), its low part
uint32_t logFrequency();                       // QueryPerformanceFrequency 0x0077a0a0 (import), its low part
void logSetUpInventory(LogInvScreen* screen, int32_t mode);  // 0x00709b20, 0x00709f60, 0x0070a230, 0x0070a500 by mode
void logSetUpPurchase(LogInvScreen* screen, int32_t mode);   // 0x00709de0, 0x0070a8f0, 0x0070aaa0, 0x0070a7c0 by mode
void logDrawPurchaseBackground(LogInvScreen* screen);  // PurchaseScreen::drawBackground 0x00706a90
void logDrawRepairBackground(LogInvScreen* screen);    // RepairScreen::drawBackground 0x007082d0
void logSelectMech(LogInvScreen* screen, LogMech* mech);  // RepairScreen::selectMech 0x00707650
void logSelectVehicle(LogInvScreen* screen, LogVehicle* vehicle);  // RepairScreen::selectVehicle 0x00707710
void logActivateSession(aObject* screen, int32_t joined);
struct LogScreenHooks {
  void (*activateTgaPalette)(const char* name) = logActivateTgaPalette;  // stands for aSystem::activatePaletteFromTGA 0x00615240
  uint32_t (*counter)() = logCounter;      // stands for QueryPerformanceCounter 0x0077a0ac (import)
  uint32_t (*frequency)() = logFrequency;  // stands for QueryPerformanceFrequency 0x0077a0a0 (import)
  void (*destroyMultiplayer)() = logDestroyMultiplayer;  // test seam: Logistics::destroyMultiplayer 0x006f0b60
  void (*deleteHeap)(UserHeap* heap) = nullptr;  // test seam: null runs UserHeap::~UserHeap 0x00647ed0 and operator delete
  void (*activateSession)(aObject* screen, int32_t arg) = logActivateSession;  // SessionScreen::activate 0x0070e120; a test seam
  void (*drawPurchaseBackground)(LogInvScreen* screen) = logDrawPurchaseBackground;  // stands for PurchaseScreen::drawBackground 0x00706a90
  void (*drawRepairBackground)(LogInvScreen* screen) = logDrawRepairBackground;  // stands for RepairScreen::drawBackground 0x007082d0
  // LogInvScreen::setUpMechInv 0x00709b20, setUpPilotInv 0x00709f60, setUpCompInv 0x0070a230 and setUpVhclInv 0x0070a500
  // by mode 0 to 3, each called with (1, 1); the tests replace it
  void (*setUpInventory)(LogInvScreen* screen, int32_t mode) = logSetUpInventory;
  // LogInvScreen::setUpMechPurchase 0x00709de0, setUpPilotPurchase 0x0070a8f0, setUpCompPurchase 0x0070aaa0
  // and setUpVehiclePurchase 0x0070a7c0 by mode 0 to 3; the tests replace it
  void (*setUpPurchase)(LogInvScreen* screen, int32_t mode) = logSetUpPurchase;
  void (*selectMech)(LogInvScreen* screen, LogMech* mech) = logSelectMech;  // stands for RepairScreen::selectMech 0x00707650
  void (*selectVehicle)(LogInvScreen* screen, LogVehicle* vehicle) = logSelectVehicle;  // stands for RepairScreen::selectVehicle 0x00707710
};
extern LogScreenHooks logScreenHooks;

// The purchase lists of L23, L24 and L24b, as far as Logistics reaches into them. FIX (A): docs/fixes.md (CampaignHooks).
// LogInvScreen::createPurVehiclePane 0x00709040 and the five panes beside it (ported in L18): the CampaignHooks defaults
void campaignCreatePurVehiclePane(LogInvScreen* screen, int32_t arg);
void campaignCreateVehiclePane(LogInvScreen* screen);
void campaignCreateMechInvBlock(LogInvScreen* screen);
void campaignCreatePilotInvBlock(LogInvScreen* screen);
void campaignCreateCompInvBlock(LogInvScreen* screen);
void campaignCreateVhclInvBlock(LogInvScreen* screen);
PurMechList* campaignNewMechList();
void campaignDestroyMechList(PurMechList* list);
void campaignDeleteMechList(PurMechList* list);
void campaignInitMechList(PurMechList* list);
void campaignAddPurMech(PurMechList* list, const char* a, int32_t aCount, const char* j, int32_t jCount, const char* w, int32_t wCount);
void campaignModPurMech(PurMechList* list, const char* a, int32_t aCount, int32_t jCount, int32_t wCount);
PurVehicleList* campaignNewVehicleList();
void campaignDestroyVehicleList(PurVehicleList* list);
void campaignDeleteVehicleList(PurVehicleList* list);
void campaignInitVehicleList(PurVehicleList* list);
void campaignAddPurVehicle(PurVehicleList* list, const char* name, int32_t count);
void campaignModPurVehicle(PurVehicleList* list, const char* name, int32_t count);
// The routines Logistics::loadCampaign and the purchasing set-ups call that belong to later stories.
// FIX (A): docs/fixes.md (CampaignHooks).
const char* logMpResourceText(int32_t team);
struct CampaignHooks {
  PurMechList* (*newMechList)() = campaignNewMechList;                      // PurMechList::PurMechList 0x0071faf0 (L23)
  void (*destroyMechList)(PurMechList* list) = campaignDestroyMechList;     // PurMechList::destroy 0x0071fb10
  void (*deleteMechList)(PurMechList* list) = campaignDeleteMechList;       // PurMechList::destroy 0x0071fb10 and operator delete
  void (*initMechList)(PurMechList* list) = campaignInitMechList;           // PurMechList::init 0x0071fb00
  // PurMechList::addMech 0x007209e0
  void (*addPurMech)(PurMechList* list, const char* a, int32_t aCount, const char* j, int32_t jCount, const char* w,
                     int32_t wCount) = campaignAddPurMech;
  // PurMechList::modMech 0x00720b40
  void (*modPurMech)(PurMechList* list, const char* a, int32_t aCount, int32_t jCount, int32_t wCount) = campaignModPurMech;
  PurVehicleList* (*newVehicleList)() = campaignNewVehicleList;             // PurVehicleList::PurVehicleList 0x00722d60 (L24)
  void (*destroyVehicleList)(PurVehicleList* list) = campaignDestroyVehicleList;  // PurVehicleList::destroy 0x00722d80
  void (*deleteVehicleList)(PurVehicleList* list) = campaignDeleteVehicleList;    // PurVehicleList::destroy 0x00722d80 and operator delete
  void (*initVehicleList)(PurVehicleList* list) = campaignInitVehicleList;        // PurVehicleList::init 0x00722d70
  void (*addPurVehicle)(PurVehicleList* list, const char* name, int32_t count) = campaignAddPurVehicle;  // PurVehicleList::addVehicle 0x00722f00
  void (*modPurVehicle)(PurVehicleList* list, const char* name, int32_t count) = campaignModPurVehicle;  // PurVehicleList::modVehicle 0x00722e60
  void (*destroyPilotList)(PurPilotList* list) = nullptr;  // test seam: unset runs PurPilotList::destroy 0x00726960
  void (*addPilot)(PurPilotList* list, const char* profile, int32_t status) = nullptr;  // test seam: unset runs PurPilotList::addPilot 0x007269d0
  void (*setPilotStatus)(PurPilotList* list, int32_t descIndex, int32_t status) = nullptr;  // test seam: unset runs PurPilotList::setPilotStatus 0x00726f00
  void (*getPilotInfo)(PurPilotList* list, int32_t index, PurPilotData** out) = nullptr;  // test seam: unset runs PurPilotList::getPilotInfo 0x00726f40
  void (*createPurVehiclePane)(LogInvScreen* screen, int32_t arg) = campaignCreatePurVehiclePane;  // stands for LogInvScreen::createPurVehiclePane 0x00709040 (L18)
  void (*createVehiclePane)(LogInvScreen* screen) = campaignCreateVehiclePane;   // stands for LogInvScreen::createVehiclePane 0x00708e40
  void (*createMechInvBlock)(LogInvScreen* screen) = campaignCreateMechInvBlock;  // stands for LogInvScreen::createMechInvBlock 0x00709660
  void (*createPilotInvBlock)(LogInvScreen* screen) = campaignCreatePilotInvBlock; // stands for LogInvScreen::createPilotInvBlock 0x00709840
  void (*createCompInvBlock)(LogInvScreen* screen) = campaignCreateCompInvBlock;  // stands for LogInvScreen::createCompInvBlock 0x00709a50
  void (*createVhclInvBlock)(LogInvScreen* screen) = campaignCreateVhclInvBlock;  // stands for LogInvScreen::createVhclInvBlock 0x00709750
  void (*setUpMPPurchasing)(const char* file) = logSetUpMPPurchasing;  // test seam: Logistics::setUpMPPurchasing 0x006f2080
  // test seam: Logistics::prepareMultiplayerScenario 0x006fe6a0; its answer is prepareScenario's
  int32_t (*prepareMultiplayerScenario)(char* name, const char* bridge) = logPrepareMultiplayerScenario;
  void (*saveCampaign)(const char* text) = nullptr;            // test seam: unset runs Logistics::saveCampaign 0x006f4dc0
  // test seam: the session screen's resource points text (0x006f5379 to 0x006f539b)
  const char* (*mpResourceText)(int32_t team) = logMpResourceText;
  // test seam: null runs the real Mission::initAgain 0x0072a7a0
  void (*initAgain)(char* name) = nullptr;
};
extern CampaignHooks campaignHooks;

// What Logistics' network set-up (M2) calls of the session screen (M3), and the M2 routines' defaults.
// FIX (A): docs/fixes.md (LogMultiHooks).
void logFillDPIDArray(aObject* screen, uint32_t* out, int32_t* count, int32_t team);
char logSessionTechbase(aObject* screen, int32_t team);
void DoExit();  // 0x00706290
void logSendToGroup(void* manager, uint32_t group, void* message, uint32_t size);
struct LogMultiHooks {
  // test seam: SessionScreen::fillDPIDArray 0x0070fac0: a team's players' ids, 1 this machine's team
  void (*fillDPIDArray)(aObject* screen, uint32_t* out, int32_t* count, int32_t team) = logFillDPIDArray;
  // test seam: the session screen's +0x504 (team 0) or +0x505 byte: 1 the Inner Sphere's techbase
  char (*sessionTechbase)(aObject* screen, int32_t team) = logSessionTechbase;
  void (*doExit)() = DoExit;  // test seam: DoExit 0x00706290
  // test seam: SessionManager::SendMessageToGroupGuaranteed 0x00753470
  void (*sendToGroup)(void* manager, uint32_t group, void* message, uint32_t size) = logSendToGroup;
};
extern LogMultiHooks logMultiHooks;

// MCX.EXE 2.99.7.2601 @ 0x008084fc ?holdString@@3PADA
extern char holdString[0x100];
// MCX.EXE 2.99.7.2601 @ 0x006fe430 ?CancelBool@@YAXJ@Z (CancelBool)
void CancelBool(int32_t result);
// MCX.EXE 2.99.7.2601 @ 0x006fe450 ?BackToSession@@YAXXZ (BackToSession): never called; preserved.
void BackToSession();
// MCX.EXE 2.99.7.2601 @ 0x006fe460 ?BackToSessionBool@@YAXJ@Z (BackToSessionBool): never called; preserved.
void BackToSessionBool(int32_t result);
// MCX.EXE 2.99.7.2601 @ 0x006fe470 ?LostPlayerHandler@@YAXJ@Z (LostPlayerHandler)
void LostPlayerHandler(int32_t result);
// MCX.EXE 2.99.7.2601 @ 0x006fe650 ?LogisticsChatCallback@@YAXPAVFIDPMessage@@PAX@Z (LogisticsChatCallback)
void LogisticsChatCallback(class FIDPMessage* message, void* data);

// vtable 0x00783b40 (0x50c bytes), made by SessionScreen::activate 0x0070e374 into Logistics +0x04
class MPPlayerLights : public lObject {
 public:
  static void* operator new(size_t size) noexcept { return newBlock(size, 0x50c); }
  static void operator delete(void* p) { lObject::operator delete(p); }

  MPPlayerLights() = default;
  // MCX.EXE 2.99.7.2601 @ 0x0070e670 ??_GMPPlayerLights@@UAEPAXI@Z (MPPlayerLights::`scalar deleting destructor')
  ~MPPlayerLights() override { MPPlayerLights::destroy(); }

  // MCX.EXE 2.99.7.2601 @ 0x00700070 ?init@MPPlayerLights@@QAEXXZ (MPPlayerLights::init)
  void init();
  using lObject::init;
  // MCX.EXE 2.99.7.2601 @ 0x00700220 ?destroy@MPPlayerLights@@UAEXXZ (MPPlayerLights::destroy)
  void destroy() override;
  // MCX.EXE 2.99.7.2601 @ 0x007002e0 ?setNumPlayers@MPPlayerLights@@QAEXJ@Z (MPPlayerLights::setNumPlayers)
  void setNumPlayers(int32_t count);
  // MCX.EXE 2.99.7.2601 @ 0x00700310 ?setPlayerID@MPPlayerLights@@QAEXJK@Z (MPPlayerLights::setPlayerID)
  void setPlayerID(int32_t index, uint32_t id);
  // MCX.EXE 2.99.7.2601 @ 0x00700330 ?setPlayerStatus@MPPlayerLights@@QAEXKJ@Z (MPPlayerLights::setPlayerStatus)
  void setPlayerStatus(uint32_t id, int32_t status);
  // MCX.EXE 2.99.7.2601 @ 0x007003b0 ?draw@MPPlayerLights@@UAEXXZ (MPPlayerLights::draw)
  void draw() override;
  // MCX.EXE 2.99.7.2601 @ 0x00700620 ?handleEvent@MPPlayerLights@@UAEXPAVaEvent@@@Z (MPPlayerLights::handleEvent)
  void handleEvent(aEvent* event) override;

  int32_t numPlayers = 0;      // +0x4bc
  uint32_t ids[6] = {};        // +0x4c0
  int32_t status[6] = {};      // +0x4d8
  int32_t lightWidth = 0;      // +0x4f0
  aObject* drawnOn = nullptr;  // +0x4f4
  int32_t timerOn = 0;         // +0x4f8
  int32_t blink = 0;           // +0x4fc
  lPort* light = nullptr;      // +0x500 lsc_pn.tga
  lPort* green = nullptr;      // +0x504 lsc_pg.tga
  lPort* greenDim = nullptr;   // +0x508 lsc_pg1.tga
};

class Logistics {
 public:
  // MCX.EXE 2.99.7.2601 @ 0x006f0d90 ?destroy@Logistics@@QAEXXZ
  void destroy();
  // MCX.EXE 2.99.7.2601 @ 0x006f1a20 ?showLogScreen@Logistics@@QAEXHH@Z
  void showLogScreen(int32_t show, int32_t palette);
  // MCX.EXE 2.99.7.2601 @ 0x006f1a80 ?setUpMainScreen@Logistics@@QAEJH@Z
  int32_t setUpMainScreen(int32_t keepPrevious);
  // MCX.EXE 2.99.7.2601 @ 0x006f3780 ?setUpPurchaseScreen@Logistics@@QAEJH@Z
  int32_t setUpPurchaseScreen(int32_t slide);
  // MCX.EXE 2.99.7.2601 @ 0x006f3c30 ?drawScreenButtons@Logistics@@QAEXXZ
  void drawScreenButtons();
  // MCX.EXE 2.99.7.2601 @ 0x006f3dc0 ?setUpBriefingScreen@Logistics@@QAEJH@Z
  int32_t setUpBriefingScreen(int32_t slide);
  // MCX.EXE 2.99.7.2601 @ 0x006f4390 ?setUpSessionScreen@Logistics@@QAEJXZ
  int32_t setUpSessionScreen();
  // MCX.EXE 2.99.7.2601 @ 0x006f43f0 ?setUpRepairScreen@Logistics@@QAEJH@Z
  int32_t setUpRepairScreen(int32_t slide);
  // MCX.EXE 2.99.7.2601 @ 0x006fc810 ?getCurrentMission@Logistics@@QAEXXZ
  void getCurrentMission();
  // MCX.EXE 2.99.7.2601 @ 0x006f1bc0 ?setUpCampaignPurchasing@Logistics@@QAEPADPADPAVPacketFile@@@Z
  char* setUpCampaignPurchasing(const char* purchaseFile, PacketFile* packets);
  // MCX.EXE 2.99.7.2601 @ 0x006f28a0 ?setUpPurchasing@Logistics@@QAEXPAVPacketFile@@@Z
  void setUpPurchasing(PacketFile* packets);
  // MCX.EXE 2.99.7.2601 @ 0x006f31c0 ?setUpOldPurchasing@Logistics@@QAEXPAD@Z
  void setUpOldPurchasing(const char* purchaseFile);
  // MCX.EXE 2.99.7.2601 @ 0x006f48c0 ?loadQuickStart@Logistics@@QAEXPAVFitIniFile@@@Z
  void loadQuickStart(FitIniFile* file);
  // MCX.EXE 2.99.7.2601 @ 0x006f4dc0 ?saveCampaign@Logistics@@QAEJPAD@Z
  int32_t saveCampaign(const char* name);
  // MCX.EXE 2.99.7.2601 @ 0x006ffa50 ?processCheatCode@Logistics@@QAEXF@Z
  void processCheatCode(int16_t key);
  // MCX.EXE 2.99.7.2601 @ 0x006f05a0 ?initializeMultiplayer@Logistics@@QAEXXZ
  void initializeMultiplayer();
  // MCX.EXE 2.99.7.2601 @ 0x006f0b10 ?SetupSlotsForMultiplayer@Logistics@@IAEXHH@Z
  void SetupSlotsForMultiplayer(int32_t local, int32_t players);
  // MCX.EXE 2.99.7.2601 @ 0x006f0b60 ?destroyMultiplayer@Logistics@@QAEXXZ
  void destroyMultiplayer();
  // MCX.EXE 2.99.7.2601 @ 0x006f2080 ?setUpMPPurchasing@Logistics@@QAEXPAD@Z
  void setUpMPPurchasing(const char* purchaseFile);
  // MCX.EXE 2.99.7.2601 @ 0x006fe6a0 ?prepareMultiplayerScenario@Logistics@@QAEJPAD0@Z
  int32_t prepareMultiplayerScenario(char* name, const char* bridge);
  // MCX.EXE 2.99.7.2601 @ 0x006fd5e0 ?FindMPMechList@Logistics@@IAEPAVLogMechList@@KHPAH@Z
  LogMechList* FindMPMechList(uint32_t id, int32_t teammate, int32_t* index);
  // MCX.EXE 2.99.7.2601 @ 0x006fd870 ?FindMPVehicleList@Logistics@@IAEPAVLogVehicleList@@KH@Z
  LogVehicleList* FindMPVehicleList(uint32_t id, int32_t teammate);
  // MCX.EXE 2.99.7.2601 @ 0x006fd950 ?AddMechFromNetworkMessage@Logistics@@IAEPAVLogPart@@PAVLogMechList@@PAVFIMessageHeader@@@Z
  LogMech* AddMechFromNetworkMessage(LogMechList* list, const uint8_t* message);
  // MCX.EXE 2.99.7.2601 @ 0x006fdac0 ?AddVehicleFromNetworkMessage@Logistics@@IAEPAVLogPart@@PAVLogVehicleList@@PAVFIMessageHeader@@@Z
  LogVehicle* AddVehicleFromNetworkMessage(LogVehicleList* list, const uint8_t* message);
  // MCX.EXE 2.99.7.2601 @ 0x006fdbd0 ?HandleDeployForceMessage@Logistics@@QAEXKPBX@Z
  void HandleDeployForceMessage(uint32_t from, const void* message);
  // MCX.EXE 2.99.7.2601 @ 0x006fde30 ?HandleRemoveForceMessage@Logistics@@QAEXKPBX@Z
  void HandleRemoveForceMessage(uint32_t from, const void* message);
  // MCX.EXE 2.99.7.2601 @ 0x006fde70 ?RemoveForceAtDropSlot@Logistics@@IAEHJKH@Z
  int32_t RemoveForceAtDropSlot(int32_t slot, uint32_t id, int32_t teammate);
  // MCX.EXE 2.99.7.2601 @ 0x006fe070 ?HandleChatMessage@Logistics@@QAEXKPBX@Z
  void HandleChatMessage(uint32_t from, const void* message);
  // MCX.EXE 2.99.7.2601 @ 0x006fe160 ?SendRemoveForceMessage@Logistics@@QAEXHH@Z
  void SendRemoveForceMessage(int32_t row, int32_t column);
  // MCX.EXE 2.99.7.2601 @ 0x006fe1c0 ?SendAddMechMessage@Logistics@@QAEXPAVLogMech@@HH@Z
  void SendAddMechMessage(LogMech* mech, int32_t row, int32_t column);
  // MCX.EXE 2.99.7.2601 @ 0x006fe330 ?SendAddVehicleMessage@Logistics@@QAEXPAVLogVehicle@@HH@Z
  void SendAddVehicleMessage(LogVehicle* vehicle, int32_t row, int32_t column);
  // MCX.EXE 2.99.7.2601 @ 0x006fe570 ?handleLostPlayer@Logistics@@QAEXKH@Z
  void handleLostPlayer(uint32_t id, int32_t teammate);
  // MCX.EXE 2.99.7.2601 @ 0x006fe670 ?handlePrepareScenarioMessage@Logistics@@QAEXXZ
  void handlePrepareScenarioMessage();
  // MCX.EXE 2.99.7.2601 @ 0x006f4de0 ?loadCampaign@Logistics@@QAEJPAD0HH@Z
  int32_t loadCampaign(const char* name, const char* ext, int32_t fromStart, int32_t keepPilots);
  // MCX.EXE 2.99.7.2601 @ 0x006fce70 ?transition@Logistics@@QAEXPAVlPort@@0H@Z
  void transition(lPort* from, lPort* to, int32_t direction);
  // MCX.EXE 2.99.7.2601 @ 0x006fae20 ?setPilot@Logistics@@QAEXJJ@Z
  void setPilot(int32_t mech, int32_t pilot);
  // MCX.EXE 2.99.7.2601 @ 0x006faf10 ?reorderMechs@Logistics@@QAEXXZ
  void reorderMechs();
  // MCX.EXE 2.99.7.2601 @ 0x006fb080 ?reorderVehicles@Logistics@@QAEXXZ
  void reorderVehicles();
  // MCX.EXE 2.99.7.2601 @ 0x006fb1f0 ?reorderWarriors@Logistics@@QAEXXZ
  void reorderWarriors();
  // MCX.EXE 2.99.7.2601 @ 0x006fb3e0 ?shiftPilots@Logistics@@QAEXJJ@Z
  void shiftPilots(int32_t from, int32_t by);
  // MCX.EXE 2.99.7.2601 @ 0x006fb420 ?requiredAssigned@Logistics@@QAEHXZ
  int32_t requiredAssigned();
  // MCX.EXE 2.99.7.2601 @ 0x006fd090 ?darken@Logistics@@QAEXJPADPAVlPort@@@Z
  void darken(int32_t row, const uint8_t* table, lPort* port);
  // MCX.EXE 2.99.7.2601 @ 0x006fd200 ?reIndexInventory@Logistics@@QAEJXZ
  int32_t reIndexInventory();
  // MCX.EXE 2.99.7.2601 @ 0x006fd8d0 ?addReorderPilotIndexes@Logistics@@QAEXPAVLogMech@@@Z (never called; preserved)
  void addReorderPilotIndexes(LogMech* first);
  // MCX.EXE 2.99.7.2601 @ 0x006fd900 ?removeReorderPilotIndexes@Logistics@@QAEXPAVLogMech@@J@Z (never called; preserved)
  void removeReorderPilotIndexes(LogMech* first, int32_t removed);
  // MCX.EXE 2.99.7.2601 @ 0x006fd930 ?addReorderPilotIndexes@Logistics@@QAEXPAVLogVehicle@@@Z (never called; preserved)
  void addReorderPilotIndexes(LogVehicle* first);
  // MCX.EXE 2.99.7.2601 @ 0x006fd940 ?removeReorderPilotIndexes@Logistics@@QAEXPAVLogVehicle@@0@Z (never called; preserved)
  void removeReorderPilotIndexes(LogVehicle* first, LogVehicle* removed);
  // MCX.EXE 2.99.7.2601 @ 0x0071b6d0 ?drawPilotSkillBar@Logistics@@QAEXPAVLogWarrior@@JJJJJJPAVlPort@@@Z
  void drawPilotSkillBar(LogWarrior* pilot, int32_t skill, int32_t x, int32_t y, int32_t row, int32_t length, int32_t rowHeight, lPort* port);
  // MCX.EXE 2.99.7.2601 @ 0x0071b700 ?drawPilotSkillBar@Logistics@@QAEXJJJJJJPAVlPort@@@Z
  void drawPilotSkillBar(int32_t value, int32_t x, int32_t y, int32_t row, int32_t length, int32_t rowHeight, lPort* port);
  // MCX.EXE 2.99.7.2601 @ 0x006d49e0 ?drawMechBodyLoc@Logistics@@QAEXPAVLogMech@@JPAVlPort@@JJ@Z
  void drawMechBodyLoc(LogMech* mech, int32_t location, lPort* port, int32_t x, int32_t y);
  // MCX.EXE 2.99.7.2601 @ 0x006d8780 ?drawVehicleBodyLoc@Logistics@@QAEXPAVLogVehicle@@JPAVlPort@@JJ@Z
  void drawVehicleBodyLoc(LogVehicle* vehicle, int32_t location, lPort* port, int32_t x, int32_t y);
  // Logistics::prepareScenario 0x006f6b60, its first half in sections (logscenario.cpp, docs/logistics.md, L27); L28 has the rest.
  // Returns 1 for a multiplayer game (the original calls prepareMultiplayerScenario 0x006fe6a0 there).
  int32_t prepareScenarioBegin(ScenarioPrep& p);
  void prepareScenarioForces(ScenarioPrep& p);
  void prepareScenarioFiles(ScenarioPrep& p, const char* scenarioName, const char* bridgeName);
  void prepareScenarioBlocks(ScenarioPrep& p);
  void prepareScenarioParts(ScenarioPrep& p);
  void prepareScenarioObjectives(ScenarioPrep& p);
  void prepareScenarioTeams(ScenarioPrep& p);
  // Logistics::prepareScenario 0x006f9858 on (docs/logistics.md, L28)
  void prepareScenarioInactive(ScenarioPrep& p);
  void prepareScenarioLance(ScenarioPrep& p);
  void prepareScenarioWarriors(ScenarioPrep& p);
  void prepareScenarioPartsOut(ScenarioPrep& p);
  void prepareScenarioHeads(ScenarioPrep& p);
  void prepareScenarioGroups(ScenarioPrep& p);
  void prepareScenarioTrains(ScenarioPrep& p);
  int32_t prepareScenarioEnd(ScenarioPrep& p);
  int32_t prepareScenario(char* name, const char* bridge);

  // Logistics::init 0x006edcc0 in sections (docs/logistics.md, L26); each starts at its address.
  // MCX.EXE 2.99.7.2601 @ 0x006edcc0 ?init@Logistics@@QAEXXZ (Logistics::init)
  void init();
  void initBegin(InitPrep& p);       // 0x006edcc0
  void initLists(InitPrep& p);       // 0x006ede2a
  void initArt(InitPrep& p);         // 0x006ee125
  void initScreens(InitPrep& p);     // 0x006ee281
  void initMainScreen(InitPrep& p);  // 0x006ee58a
  void initLan(InitPrep& p);         // 0x006ee611
  void initModem(InitPrep& p);       // 0x006ee86d
  void initSerial(InitPrep& p);      // 0x006ee9bf
  void initFileScreens(InitPrep& p); // 0x006eeb94
  void initFiles(InitPrep& p);       // 0x006eed69
  void initInventory(InitPrep& p);   // 0x006eef3b
  void initShapes(InitPrep& p);      // 0x006ef3b8
  void initTables(InitPrep& p);      // 0x006ef6ed
  void initPictures(InitPrep& p);    // 0x006ef7d5
  void initGameSys(InitPrep& p);     // 0x006f00cf
};
