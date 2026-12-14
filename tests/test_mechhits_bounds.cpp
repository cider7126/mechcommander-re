// The BattleMechs' damage (docs/mechs.md "Damage, criticals and ejection"): where the original reads or writes
// through address 0 or past its memory, the port's guards (FIX (A), docs/fixes.md), which the differential test
// keeps clear of. Each runs a case the original would take out of bounds; under the address sanitizer, a read or
// write past our memory fails the run.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "Lib/Heap.h"
#include "Lib/aError.h"
#include "Lib/writefolder.h"
#include "Object/artlry.h"  // (BadGuy)
#include "Object/cmponent.h"
#include "Object/mech.h"
#include "Object/mover.h"
#include "Object/objtype.h"
#include "Object/team.h"
#include "Object/warrior.h"
#include "Sound/soundsys.h"
#include "abl/abldbug.h"
#include "abl/ablgame.h"
#include "check.h"
#include "gui/afont.h"
#include "gui/aobject.h"
#include "gui/aport.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "iface/iface.h"
#include "mission/scenario.h"
#include "Object/objque.h"
#include "main.h"

namespace {

std::string asserts;  // the Asserts' and Fatals' texts (each answered "ignore")
int32_t destroyed = 0;  // the type's handleDestruction's calls

// The heaps, a parts table of 0x40 parts, a home team, and every other global the hits reach set to none.
struct World {
  UserHeap cache, sys;
  UserHeap* savedCache = objectCache;
  UserHeap* savedSystem = systemHeap;
  MasterComponent* savedComponents = MasterComponentList;
  int32_t savedNumComponents = NumMasterComponents;
  int32_t savedNumMovers = Mover::numMovers;
  Team* savedHome = homeTeam;
  Team* home = ::new Team;
  ObjectTypeManager* savedTypes = objectTypeManager;
  int32_t (*savedDestruction)(ObjectType*, GameObject*, GameObject*) = objectTypeHooks.handleDestruction;
  int32_t (*savedAddSalvage)(GameObject*) = ablGameHooks.addSalvage;
  float savedTime = events.scenarioTime;
  int32_t savedCant = events.CantTouchThis;
  GameObject* savedBadGuy = BadGuy;
  ScrollingTextWindow* savedWindow = GameSystemWindow;
  SoundSystem* savedSound = soundSystem;
  AssertHooks savedAsserts = assertHooks;

  World() {
    asserts.clear();
    destroyed = 0;
    const std::string dir = std::string(MCG_TEST_TMP) + "/mechhits_bounds";
    std::filesystem::create_directories(dir);
    setWriteFolder(dir);
    assertHooks.stopMovies = [] {};
    assertHooks.symbolFromAddress = [](uint32_t) { return ""; };
    assertHooks.locationFromAddress = [](uint32_t) { return ""; };
    assertHooks.captureAddress = []() -> uint32_t { return 0; };
    assertHooks.initStackWalk = [] {};
    assertHooks.walkStack = []() -> uint32_t { return 0; };
    assertHooks.processorDetails = [](FixedLengthString&) {};
    assertHooks.machineDetails = [](FixedLengthString&) {};
    assertHooks.gameDetails = [](FixedLengthString&) {};
    assertHooks.hideCursor = [] {};
    assertHooks.showDialog = [](const char*, uint32_t) {
      asserts += std::string(assertState.exceptionText ? assertState.exceptionText : "") + "\n";
      assertState.errorReturn = ERROR_RETURN_IGNORE;
    };
    EXPECT(cache.init(0x40000, "mechhits objects") == 0);
    EXPECT(sys.init(0x40000, "mechhits system") == 0);
    objectCache = &cache;
    systemHeap = &sys;
    MasterComponentList = new MasterComponent[0x40]();
    NumMasterComponents = 0x40;
    Mover::numMovers = 1;
    home->alignment = 1;
    homeTeam = home;
    objectTypeManager = nullptr;
    objectTypeHooks.handleDestruction = [](ObjectType*, GameObject*, GameObject*) -> int32_t {
      return ++destroyed, 0;
    };
    ablGameHooks.addSalvage = nullptr;
    events.scenarioTime = 10.0f;
    events.CantTouchThis = 0;
    BadGuy = nullptr;
    GameSystemWindow = nullptr;
    soundSystem = nullptr;
  }
  ~World() {
    objectCache = savedCache, systemHeap = savedSystem;
    delete[] MasterComponentList;
    MasterComponentList = savedComponents, NumMasterComponents = savedNumComponents;
    Mover::numMovers = savedNumMovers;
    homeTeam = savedHome;
    delete home;
    objectTypeManager = savedTypes;
    objectTypeHooks.handleDestruction = savedDestruction;
    ablGameHooks.addSalvage = savedAddSalvage;
    events.scenarioTime = savedTime;
    events.CantTouchThis = savedCant;
    BadGuy = savedBadGuy;
    GameSystemWindow = savedWindow;
    soundSystem = savedSound;
    assertHooks = savedAsserts;
    cache.destroy();
    sys.destroy();
  }
};

// A mech of the given type in our own memory: eight body locations of 10 points, their critical spaces empty (ours),
// eleven plates of 10 points, the items given (ours), no pilot.
struct Mech {
  BattleMechType type;
  BattleMech* m = nullptr;
  std::vector<MechCriticalSpace> spaces[8];  // (each its location's count: a space past them is past our memory)
  std::vector<MoverInventoryItem> items;
  int32_t totals[3 * 2] = {};
  Mech(int32_t others, int32_t weapons, int32_t ammo, BattleMech* made = nullptr)
      : items(size_t(others + weapons + ammo)) {
    m = made != nullptr ? made : ::new BattleMech;
    m->objectType = &type;
    m->BattleMech::init();
    for (int32_t i = 0; i < 8; ++i) {
      spaces[i].assign(size_t(NumLocationCriticalSpaces[i]), MechCriticalSpace{0xff, {}, 0});
      m->body[i].data = spaces[i].data();
      m->body[i].curStructure = 10.0f;
      m->body[i].maxStructure = 10;
    }
    auto* plates = static_cast<MoverArmorLocation*>(m->armor);
    for (int32_t k = 0; k < 11; ++k) plates[k].cur = 10.0f, plates[k].max = 10;
    m->inventory = items.empty() ? nullptr : items.data();
    m->numOther = uint8_t(others), m->numWeapons = uint8_t(weapons), m->numAmmos = uint8_t(ammo);
    m->ammoTypeTotals = totals;
    m->numAmmoTypes = 2;
    for (MoverInventoryItem& item : items) item.field14 = 2;
  }
  ~Mech() {
    Mover::numMovers = 1;
    if (m->pilot != nullptr) {
      m->pilot->~MechWarrior();
      ::operator delete(static_cast<void*>(m->pilot));
    }
    m->pilot = nullptr;
    m->inventory = nullptr, m->ammoTypeTotals = nullptr;
    for (int32_t i = 0; i < 8; ++i) m->body[i].data = nullptr;
    m->~BattleMech();
    ::operator delete(static_cast<void*>(m));
  }
  MoverArmorLocation& plate(int32_t k) { return static_cast<MoverArmorLocation*>(m->armor)[k]; }
  int32_t& spacesUsed(int32_t i) { return *reinterpret_cast<int32_t*>(m->body[i].field00 + 4); }
  int32_t& caseWord(int32_t i) { return *reinterpret_cast<int32_t*>(m->body[i].field00); }
  MechWarrior* givePilot() {
    auto* pilot = ::new MechWarrior;
    pilot->init();
    pilot->vehicle = m;
    m->pilot = pilot;
    return pilot;
  }
};

// A mech whose weapons all work, reach 1000 and hit half the time (calcExpectedTargetDamage's sums alone).
struct SureMech : BattleMech {
  float getFireRange(int32_t) override { return 1000.0f; }
  int32_t isWeaponWorking(int32_t) override { return 1; }
  float calcAttackChance(GameObject*, int32_t, float, int32_t, float, int32_t*, vector_3d*) override { return 0.5f; }
};

// The screen ScrollingTextWindow::print draws on (64 by 48, a font of 128 three-pixel letters).
struct Screen {
  std::vector<uint8_t> pixels = std::vector<uint8_t>(64 * 48, 0);
  std::vector<uint8_t> fontData;
  aFont font;
  aFont* savedFont = guiFonts.systemFont;
  aSystem* madeApp = nullptr;
  Screen() {
    guiHeap = new UserHeap;
    guiHeap->init(0x100000, "GuiHeap");
    if (!application) application = madeApp = new aSystem;
    application->screenWidth = 64;
    application->screenHeight = 48;
    screenPort = new aPort;
    screenPort->init(64, 48);
    screenPort->bitmap()->buffer = pixels.data();
    constexpr uint32_t kCount = 128, kTable = 0x10 + kCount * 4, kGlyph = 4 + 3 * 4;
    fontData.assign(kTable + kCount * kGlyph, 0);
    auto put = [&](uint32_t at, uint32_t v) { std::memcpy(&fontData[at], &v, 4); };
    put(0, 0x2e31);
    put(4, kCount);
    put(8, 4);
    for (uint32_t k = 0; k < kCount; ++k) {
      put(0x10 + 4 * k, kTable + k * kGlyph);
      put(kTable + k * kGlyph, 3);
      std::memset(&fontData[kTable + k * kGlyph + 4], int(k + 1), 12);
    }
    font.data = fontData.data();
    for (int i = 0; i < 256; ++i) font.colors[i] = uint8_t(i);
    guiFonts.systemFont = &font;
  }
  ~Screen() {
    guiFonts.systemFont = savedFont;
    screenPort->bitmap()->buffer = nullptr;
    screenPort->destroy();
    delete screenPort;
    screenPort = nullptr;
    if (madeApp) {
      delete madeApp;
      application = nullptr;
    }
    guiHeap->destroy();
    delete guiHeap;
    guiHeap = nullptr;
  }
};

}  // namespace

// transferHitLocation outside the eight: the original asserts, then reads the bytes before or after its table
// (0x67e5a7). The port's asserts and answers -1. Inside, the table.
TEST(mechhits_transfer_location_outside_the_table) {
  World world;
  Mech mech(0, 0, 0);
  for (int32_t at : {-1, 8, 11, 100}) EXPECT(mech.m->transferHitLocation(at) == -1);
  const int32_t table[8] = {1, -1, 1, 1, 2, 3, 2, 3};
  for (int32_t at = 0; at < 8; ++at) EXPECT(mech.m->transferHitLocation(at) == table[at]);
}

// A hit with no pilot: the original injures the head's pilot and tells it of the hit through address 0 (0x67fa9b,
// 0x67fdfc). The port's takes the damage and tells no one. With CantTouchThis set, no pilot is not the player's.
TEST(mechhits_weapon_hit_with_no_pilot) {
  World world;
  Mech mech(0, 0, 0);
  events.CantTouchThis = 1;
  _WeaponShotInfo shot;
  shot.init(nullptr, -1, 3.0f, 0, 0.0f);
  EXPECT(mech.m->BattleMech::handleWeaponHit(&shot, 0) == 0);
  EXPECT(mech.plate(0).cur == 7.0f && mech.m->damageRateTally == 3.0f);
  shot.init(nullptr, -1, 20.0f, 4, 0.0f);  // (through the arm's plate and structure: on to the torso)
  EXPECT(mech.m->BattleMech::handleWeaponHit(&shot, 0) == 0);
  EXPECT(mech.plate(4).cur == 0.0f && mech.m->body[4].state == 2 && mech.plate(2).cur == 10.0f);
  EXPECT(mech.m->body[2].curStructure == 10.0f);
}

// A hit outside the eleven plates, or with a part past the master list: the original reads the armor-to-body table
// and the plates past their ends (0x67fa80), or the part's form past the list (0x67f9cc). The port's counts the
// damage of the first, then stops; the second it stops at once.
TEST(mechhits_weapon_hit_outside_the_armor) {
  World world;
  Mech mech(0, 0, 0);
  _WeaponShotInfo shot;
  for (int32_t at : {11, 12, -2, 0x7fffffff}) {
    shot.init(nullptr, -1, 2.0f, at, 0.0f);
    EXPECT(mech.m->BattleMech::handleWeaponHit(&shot, 0) == 0);
  }
  EXPECT(mech.m->damageRateTally == 8.0f);
  shot.init(nullptr, 0x40, 2.0f, 0, 0.0f);
  EXPECT(mech.m->BattleMech::handleWeaponHit(&shot, 0) == 0);
  shot.init(nullptr, 0xff, 2.0f, 0, 0.0f);
  EXPECT(mech.m->BattleMech::handleWeaponHit(&shot, 0) == 0);
  EXPECT(mech.m->damageRateTally == 8.0f);
  for (int32_t k = 0; k < 11; ++k) EXPECT(mech.plate(k).cur == 10.0f);
}

// An item outside the inventory (a critical space's empty 0xff, a network chunk's): the original takes a point
// from the byte past the inventory (0x67e80c). The port's hits nothing. A CASE part placed nowhere (0xff) broken:
// the original clears the CASE word 0xff locations on (0x67eb3b); the port's clears none.
TEST(mechhits_inventory_item_outside) {
  World world;
  Mech mech(1, 0, 0);
  mech.items[0].masterId = 5, mech.items[0].health = 1;
  for (int32_t at : {-1, 1, 0xff}) EXPECT(mech.m->BattleMech::hitInventoryItem(at, 1) == 0);
  EXPECT(mech.items[0].health == 1);
  MasterComponentList[5].form = COMPONENT_FORM_CASE, MasterComponentList[5].health = 1;
  MasterComponentList[5].disableLevel = 1;
  mech.items[0].field14 = 0xff;
  for (int32_t i = 0; i < 8; ++i) mech.caseWord(i) = 1;
  EXPECT(mech.m->BattleMech::hitInventoryItem(0, 1) == 0);
  EXPECT(mech.items[0].health == 0 && mech.items[0].broken == 1);
  for (int32_t i = 0; i < 8; ++i) EXPECT(mech.caseWord(i) == 1);
  mech.items[0] = {}, mech.items[0].masterId = 5, mech.items[0].health = 1, mech.items[0].field14 = 3;
  EXPECT(mech.m->BattleMech::hitInventoryItem(0, 1) == 0);
  EXPECT(mech.caseWord(3) == 0 && mech.caseWord(2) == 1);
}

// The Game System window's lines (a debug window) with no pilot, no interface name, and the last attacker not a
// mover: the original reads the pilot's name through address 0 (0x67e951) and the attacker's name past a smaller
// object (0x67e997). The port's print "(null)" and "???". With no attacker, "???" on both.
TEST(mechhits_inventory_lines_with_no_pilot) {
  World world;
  Screen screen;
  ScrollingTextWindow window;
  window.init();
  EXPECT(window.init(0, 0, 60, 40, "Game System") == 0);
  GameSystemWindow = &window;
  Mech mech(1, 0, 0);
  mech.items[0].masterId = 5, mech.items[0].health = 3, mech.items[0].field14 = 1;
  MasterComponentList[5].health = 3, MasterComponentList[5].disableLevel = 3;
  std::strcpy(MasterComponentList[5].name, "Part");
  WINDOW* b = window.port()->bitmap();
  const size_t count = size_t(b->x_max + 1) * size_t(b->y_max + 1);
  auto* strike = ::new GameObject;  // (class 0x15, not a mover: smaller than one)
  strike->objectClass = 0x15;
  for (GameObject* by : {static_cast<GameObject*>(nullptr), strike}) {
    BadGuy = by;
    std::fill(b->buffer, b->buffer + count, uint8_t(0));
    EXPECT(mech.m->BattleMech::hitInventoryItem(0, 0) == 0);
    EXPECT(std::any_of(b->buffer, b->buffer + count, [](uint8_t c) { return c > 1; }));  // (lines written)
  }
  EXPECT(mech.items[0].health == 1);
  BadGuy = nullptr;
  strike->~GameObject();
  ::operator delete(static_cast<void*>(strike));
  GameSystemWindow = nullptr;
}

// The center torso destroyed with no pilot: the original raises the pilot's alarm through address 0 (0x67ee0f).
// The port's has the type destroy the mech all the same.
TEST(mechhits_center_torso_with_no_pilot) {
  World world;
  Mech mech(0, 0, 0);
  mech.m->field8c4 = 20.0f;  // (hit after the clock: destroyed outright)
  mech.m->BattleMech::destroyBodyLocation(1);
  EXPECT(mech.m->body[1].state == 2 && mech.m->body[1].curStructure == 0.0f && destroyed == 1);
}

// A critical roll past the location's spaces (its count larger than its parts'): the original asserts and marks the
// space past the last hit, then hits the item its byte names (0x67effd). The port's asserts and hits nothing.
TEST(mechhits_critical_roll_past_the_spaces) {
  World world;
  Mech mech(1, 0, 0);
  MasterComponentList[5].size = 1, MasterComponentList[5].health = 9;
  mech.items[0].masterId = 5, mech.items[0].health = 9;
  mech.spaces[2][11].item = 0;
  mech.spacesUsed(2) = 50;  // (the one part fills one space of 50)
  for (int32_t k = 0; k < 40; ++k) mech.m->BattleMech::calcCriticalHit(2);
  EXPECT(asserts.find(" Bad Critical Hit Space ") != std::string::npos);
  for (const MechCriticalSpace& s : mech.spaces[2]) EXPECT(s.field04 == 0 || &s == &mech.spaces[2][11]);
}

// A critical hit outside the mech (a network chunk's location or space): the original reads the location's spaces
// past the body and the space past its spaces (0x67f0b0). The port's does nothing; an empty space hits nothing.
TEST(mechhits_critical_hit_outside_the_mech) {
  World world;
  Mech mech(1, 0, 0);
  mech.items[0].masterId = 5, mech.items[0].health = 4;
  for (const auto& at : {std::pair{-1, 0}, {8, 0}, {100, 0xf}, {2, -1}, {2, 12}, {0, 6}, {6, 6}, {2, 0}})
    mech.m->BattleMech::handleCriticalHit(at.first, at.second);
  EXPECT(mech.items[0].health == 4);
  for (int32_t i = 0; i < 8; ++i) EXPECT(mech.m->body[i].state == 0);
}

// An ammunition explosion with no pilot, outside the ammunition, or of an ammunition type outside the totals: the
// original injures the pilot through address 0 (0x68cac8), reads the item past the inventory (0x68cb35) and takes
// from the totals before or past them (0x68cbf5). The port's explodes the ammunition it holds and takes from the
// totals it has.
TEST(mechhits_ammo_explosion_outside) {
  World world;
  Mech mech(0, 0, 1);
  MasterComponentList[6].form = COMPONENT_FORM_AMMO, MasterComponentList[6].count.value = 2.0f;
  mech.items[0].masterId = 6, mech.items[0].amount = 3, mech.items[0].ammoType = 1, mech.items[0].field14 = 2;
  mech.totals[4] = 10;
  for (int32_t at : {-1, 1, 0xff}) mech.m->Mover::ammoExplosion(at);
  EXPECT(asserts.find(" Ammo Index out of range ") != std::string::npos);
  EXPECT(asserts.find(" Ammo Index too low ") != std::string::npos);
  EXPECT(mech.items[0].amount == 3);
  mech.m->Mover::ammoExplosion(0);  // (no pilot: 6 points inside the left torso)
  EXPECT(mech.items[0].amount == 0 && mech.totals[4] == 7 && mech.m->body[2].curStructure == 4.0f);
  for (int16_t type : {int16_t(-1), int16_t(2), int16_t(0x7fff)}) {
    mech.items[0].amount = 3, mech.items[0].ammoType = type;
    asserts.clear();
    mech.m->Mover::ammoExplosion(0);
    EXPECT(!asserts.empty());
  }
  EXPECT(mech.totals[0] == 0 && mech.totals[1] == 0 && mech.totals[3] == 0 && mech.totals[4] == 7);
}

// A pilot with no vehicle badly hurt: the original asserts, then ejects through address 0 and disables it
// (0x6a2c98, 0x6a2d03). The port's asserts, wounds the pilot and stops there.
TEST(mechhits_injure_with_no_vehicle) {
  World world;
  auto* pilot = ::new MechWarrior;
  pilot->init();
  pilot->wounds = 5.0f;
  pilot->ejects = 1;
  EXPECT(pilot->injure(2.0f, 1) == 1);
  EXPECT(asserts.find(" Pilot has no vehicle ") != std::string::npos);
  EXPECT(pilot->wounds == 5.0f && pilot->field34 == 0);
  pilot->wounds = 5.0f, pilot->ejects = 0;
  EXPECT(pilot->injure(2.0f, 1) == 1 && pilot->field34 == 4);
  pilot->~MechWarrior();
  ::operator delete(static_cast<void*>(pilot));
}

// No pilot: getTotalEffectiveness reads its wounds through address 0 (0x682fb9), pilotingCheck its skills
// (0x67876c). The port's reads an unwounded pilot and makes no check.
TEST(mechhits_no_pilot_effectiveness_and_piloting) {
  World world;
  Mech mech(1, 0, 0);  // (its gyroscope and leg actuators item 0)
  mech.items[0].health = 1;
  mech.m->maxWeaponEffectiveness = 1.0f, mech.m->weaponEffectiveness = 1.0f;
  EXPECT(mech.m->BattleMech::getTotalEffectiveness() == 1.0f);
  mech.m->field1a8 = 0;
  mech.m->BattleMech::pilotingCheck(1, 0.0f);
  mech.m->BattleMech::pilotingCheck(0, 100.0f);
  EXPECT(mech.m->field1a8 == 0);
}

// An ejection with no home team: the original reads its alignment through address 0 (0x67e7c4). The port's
// counts the mech an enemy's.
TEST(mechhits_ejection_with_no_home_team) {
  World world;
  homeTeam = nullptr;
  enemyDestroyed = 0, friendlyDestroyed = 0;
  Mech mech(0, 0, 0);
  MechWarrior* pilot = mech.givePilot();
  EXPECT(mech.m->BattleMech::handleEjection() == 1);
  EXPECT(pilot->field34 == 3 && mech.m->field790 == 1 && mech.m->body[0].state == 2);
  EXPECT(enemyDestroyed == 1 && friendlyDestroyed == 0 && mech.m->status != 0);
}

// calcExpectedTargetDamage with no pilot, or with a pilot and neither a target nor a last target: 0, and the most
// damage (+0x934) as it was (0x682bee, 0x682c1a). An SRM with a cluster size of 0: the original divides by it
// (0x682d36). The port's counts it no damage; the other weapon (2 points every 4) counts 10 * 2 / 4 * 0.5.
TEST(mechhits_expected_damage_with_no_pilot_target_or_cluster) {
  World world;
  Mech mech(0, 2, 0, ::new SureMech);
  Mech target(0, 0, 0);
  mech.m->maxTargetDamage = 7.0f;
  EXPECT(mech.m->BattleMech::calcExpectedTargetDamage(target.m) == 0.0f && mech.m->maxTargetDamage == 7.0f);
  EXPECT(mech.m->BattleMech::calcExpectedTargetDamage(nullptr) == 0.0f && mech.m->maxTargetDamage == 7.0f);
  mech.givePilot();
  EXPECT(mech.m->pilot->getLastTarget() == nullptr);
  EXPECT(mech.m->BattleMech::calcExpectedTargetDamage(nullptr) == 0.0f && mech.m->maxTargetDamage == 7.0f);
  MasterComponent& srm = MasterComponentList[1];
  srm.form = COMPONENT_FORM_WEAPON_MISSILE;
  srm.weapon.missileType = 1, srm.weapon.numMissiles = 12, srm.weapon.damage = 2.0f, srm.weapon.recycleTime = 4.0f;
  MasterComponent& laser = MasterComponentList[2];
  laser.weapon.damage = 2.0f, laser.weapon.recycleTime = 4.0f;
  mech.items[0].masterId = 1, mech.items[1].masterId = 2;
  const int32_t savedSrm = ClusterSizeSRM;
  ClusterSizeSRM = 0;
  EXPECT(mech.m->BattleMech::calcExpectedTargetDamage(target.m) == 2.5f && mech.m->maxTargetDamage == 2.5f);
  ClusterSizeSRM = 2;  // (half its 12 missiles, three clusters of two: 6 * 2 * 10 / 4 * 0.5 more)
  EXPECT(mech.m->BattleMech::calcExpectedTargetDamage(target.m) == 17.5f && mech.m->maxTargetDamage == 17.5f);
  ClusterSizeSRM = savedSrm;
}

// MC1-351. BattleMechType::handleCollision with a mech or vehicle that has no pilot: the original reads both pilots'
// sides (+0x68) through address 0 (0x675560, 0x675681). The port's answers 0 and changes nothing. A tree with no
// sound system: the original plays the sample through address 0 (0x675f2e); the port's sets the collision-free
// object and time and plays nothing.
TEST(mechhits_collision_with_no_pilot_or_sound) {
  World world;
  Mech a(0, 0, 0), b(0, 0, 0);
  a.givePilot();
  b.m->objectClass = 2;
  EXPECT(a.type.handleCollision(a.m, b.m) == 0);
  EXPECT(a.m->getCollisionFreeFrom() == nullptr);
  b.m->objectClass = 3;
  EXPECT(b.type.handleCollision(b.m, a.m) == 0 && b.m->getCollisionFreeFrom() == nullptr);
  b.m->objectClass = 0x15;
  tonnageCollisionThreshold = 0.0f;
  EXPECT(a.type.handleCollision(a.m, b.m) == 0);
  EXPECT(a.m->getCollisionFreeFrom() == b.m && a.m->getCollisionFreeTime() == 12.0f);
}

// BattleMechType::handleDestruction with no pilot: after its Fatal the original tells address 0 of the death
// (0x675fef, 0x67602b) and its legs' piloting checks read through it; the port's stops after the Fatal. With no
// home team: the original reads its side through address 0 (0x67606e); the port's counts an enemy's.
TEST(mechhits_destruction_with_no_pilot_or_home_team) {
  World world;
  objectTypeHooks.handleDestruction = nullptr;
  homeTeam = nullptr;
  enemyDestroyed = 0, friendlyDestroyed = 0;
  Mech mech(0, 0, 0);
  EXPECT(mech.type.handleDestruction(mech.m, nullptr) == 1);
  EXPECT(asserts.find("No Pilot") != std::string::npos);
  EXPECT(mech.m->status != 2 && enemyDestroyed == 0);
  mech.givePilot();
  mech.m->field1a8 = 1;  // (no piloting checks: the legs' would roll on a gyroscope this mech hasn't)
  EXPECT(mech.type.handleDestruction(mech.m, nullptr) == 1);
  EXPECT(mech.m->status == 2 && mech.m->field794 == 0.8f && mech.m->body[0].state == 2);
  EXPECT(enemyDestroyed == 1 && friendlyDestroyed == 0);
}

namespace {
int32_t removedPart = -99;  // InterfaceObject::RemoveMech's part (0x6d05f0), -99 for none
}  // namespace

// MC1-351. A center torso destroyed on its first hit (+0x8c4, the time it was first hurt, is now) goes through the
// type's handleDestruction (0x67ee0f): the mech is destroyed (status 2), every body location with it, and counted a
// loss for its side. Hurt before (and no engine lost in the last 5 s), it is shut down instead (disable, status 1).
// Before the port the first case left the mech at status 0, neither disabled nor destroyed for the objectives.
TEST(mech_center_torso_loss_destroys_the_mech) {
  World world;
  objectTypeHooks.handleDestruction = nullptr;
  enemyDestroyed = 0, friendlyDestroyed = 0;
  Mech mech(0, 0, 0);
  mech.givePilot();
  mech.m->field1a8 = 1;  // (no piloting checks: the legs' would roll on a gyroscope this mech hasn't)
  mech.m->field8c4 = events.scenarioTime;
  mech.m->destroyBodyLocation(1);
  EXPECT(mech.m->status == 2 && mech.m->isDestroyed() != 0 && mech.m->body[7].state == 2);
  EXPECT(enemyDestroyed == 1 && friendlyDestroyed == 0);
  Mech ally(0, 0, 0);
  ally.givePilot();
  ally.m->alignment = 1;  // (the home team's side: a friendly loss)
  ally.m->field1a8 = 1;
  ally.m->field8c4 = events.scenarioTime;
  enemyDestroyed = 0;
  ally.m->destroyBodyLocation(1);
  EXPECT(ally.m->status == 2 && friendlyDestroyed == 1 && enemyDestroyed == 0);
  Mech hurt(0, 0, 0);
  hurt.givePilot();
  hurt.m->field1a8 = 1;
  hurt.m->field8c4 = events.scenarioTime - 1.0f;
  hurt.m->destroyBodyLocation(1);
  EXPECT(hurt.m->status == 1);
}

// A mech leaving by the map's edge (+0x79c) is withdrawn: its pilot's alarm 8 (the pilot's status 2, withdrawn) and
// InterfaceObject::RemoveMech with its part; not destroyed or counted.
TEST(mech_leaving_by_the_edge_is_withdrawn) {
  World world;
  objectTypeHooks.handleDestruction = nullptr;
  enemyDestroyed = 0, friendlyDestroyed = 0;
  removedPart = -99;
  interfaceHooks.called = [](uint32_t address, int32_t partId, int32_t, int32_t, int32_t) {
    if (address == 0x6d05f0) removedPart = partId;
  };
  Mech mech(0, 0, 0);
  MechWarrior* pilot = mech.givePilot();
  mech.m->flags |= 1;  // (awake: the pilot hears its alarms)
  mech.m->checkMapEdge = 1;
  mech.m->partId = 7;
  EXPECT(mech.type.handleDestruction(mech.m, nullptr) == 1);
  interfaceHooks.called = nullptr;
  EXPECT(removedPart == 7 && pilot->field34 == 2);
  EXPECT(mech.m->status == 0 && enemyDestroyed == 0 && friendlyDestroyed == 0);
}

// ABL's destroy (Scenario::destroyPartObject, 0x737c0e) destroys a mech part through its type: status 2, counted,
// and the part marked destroyed.
TEST(mech_destroyed_by_the_mission_script) {
  World world;
  objectTypeHooks.handleDestruction = nullptr;
  enemyDestroyed = 0, friendlyDestroyed = 0;
  ObjectQueue* const savedList = objectList;
  ObjectQueue queue;
  objectList = &queue;
  Mech mech(0, 0, 0);
  mech.givePilot();
  mech.m->field1a8 = 1;
  alignas(Scenario) unsigned char bytes[sizeof(Scenario)] = {};
  auto* scenario = reinterpret_cast<Scenario*>(bytes);
  ScenarioPart part{};
  part.object = mech.m;
  scenario->parts = &part;
  scenario->destroyPartObject(0);
  objectList = savedList;
  EXPECT(mech.m->status == 2 && enemyDestroyed == 1 && part.destroyed == 1);
}
