// MC1-219: the script debugger's event routine's guards (HonorB.cpp ABLDebuggerEventRoutine, docs/fixes.md): where the
// original reads or writes through address 0 (the f command's pilot, the pending flag's scenario, the j command's first
// session, no pilot for p o). Under the address sanitizer, a read or write past our memory fails the run. The differential
// test (tests/differential/test_abl_debug_callback.py) has the routine against the original.
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "HonorB.h"
#include "LinkUp/session.h"
#include "LinkUp/sessionmanager.h"
#include "Lib/Heap.h"
#include "Object/gameobj.h"
#include "Object/warrior.h"
#include "abl/abldbug.h"
#include "abl/ablgen.h"
#include "check.h"
#include "gui/asystem.h"
#include "gui/atextbox.h"
#include "gui/events.h"
#include "main.h"
#include "mission/scenario.h"
#include "network/multplyr.h"

namespace {
std::vector<std::string> shown;
void collect(char* s) { shown.emplace_back(s); }

struct World {
  UserHeap system;
  UserHeap* savedSystem = systemHeap;
  std::filesystem::path saved = std::filesystem::current_path();
  AblDebuggerHooks hooks = ablDebuggerHooks;
  Scenario* const savedScenario = events.scenario;
  AblAddr module = 0;
  Scenario scenario{};
  std::vector<MechWarrior*> table;
  std::vector<std::string> commands;

  explicit World(const char* name) {
    const std::filesystem::path folder = std::filesystem::path(MCG_TEST_TMP) / name;
    std::filesystem::create_directories(folder);
    std::filesystem::current_path(folder);
    EXPECT(system.init(0x100000, nullptr) == 0);
    systemHeap = &system;
    shown.clear();
    ABLi_init(1023999, 511999, 307199, 20479, 51199, 200, 1000, collect, 0, 1, 0);
    EXPECT(debugger != nullptr);
    module = ABLModule::operator_new(sizeof(ABLModule));
    *ABLModule::at(module) = ABLModule{};
    ABLModule::at(module)->id = 1;
    debugger->debugModule = module;
    ablDebuggerHooks.processCommand = [](int32_t, char*, int32_t, AblAddr) {};
    ablDebuggerHooks.debugMode = []() {};
    events.scenario = &scenario;
  }
  ~World() {
    ABLModule::operator_delete(module);
    for (MechWarrior* p : table) std::free(p);
    ABLi_close();
    ablDebuggerHooks = hooks;
    events.scenario = savedScenario;
    ABLDebuggerPending = 0;
    std::filesystem::current_path(saved);
    systemHeap = savedSystem;
  }
  MechWarrior* pilot() { return static_cast<MechWarrior*>(std::calloc(1, sizeof(MechWarrior))); }
  void pilots(int32_t count) {
    table.assign(size_t(count) + 1, nullptr);
    for (int32_t k = 1; k <= count; ++k) table[size_t(k)] = pilot();
    scenario.numWarriors = count;
    scenario.warriors = table.data();
  }
  void id(int32_t value) { ABLModule::at(module)->id = value; }
  void type(const char* text) {
    auto* input = static_cast<aTextObject*>(std::calloc(1, sizeof(aTextObject)));
    std::strncpy(input->text, text, 0xfe);
    aEvent event{};
    event.type = EVENT_CHAR;
    event.key = 0xd;
    ABLDebuggerEventRoutine(input, &event);
    EXPECT(input->text[0] == 0);
    std::free(input);
  }
};
}  // namespace

// 0x00759f6c: the f command's pilot is the debugger's module's id in the scenario's table, from 1.
TEST(ablcb_bounds_f_without_a_pilot) {
  World world("ablcb_f");
  world.pilots(2);
  world.id(2);
  world.type("f 7");
  EXPECT(world.table[2]->debugFlag == 7);
  EXPECT(world.table[1]->debugFlag == 0);
  for (int32_t id : {0, -1, 3, 1000, int32_t(0x7fffffff)}) {
    world.id(id);
    world.type("f 9");
  }
  EXPECT(world.table[1]->debugFlag == 0 && world.table[2]->debugFlag == 7);
  world.id(1);
  std::free(world.table[1]);
  world.table[1] = nullptr;
  world.type("f 4");
  world.scenario.warriors = nullptr;
  world.type("f 4");
  world.type("po");
  world.scenario.warriors = world.table.data();
}

// 0x00759fcc: the f command with the debugger's module none, and the scenario none.
TEST(ablcb_bounds_f_without_a_module_or_scenario) {
  World world("ablcb_f_none");
  world.pilots(1);
  debugger->debugModule = 0;
  world.type("f 3");
  world.type("po");
  debugger->debugModule = world.module;
  events.scenario = nullptr;
  world.type("f 3");
  world.type("po");
  EXPECT(world.table[1]->debugFlag == 0);
}

// 0x00759b58: the pending flag's command takes the scenario's module; with no scenario, none.
TEST(ablcb_bounds_pending_without_a_scenario) {
  World world("ablcb_pending");
  int32_t commands = 0;
  static int32_t* count;
  static AblAddr last;
  count = &commands;
  ablDebuggerHooks.processCommand = [](int32_t, char*, int32_t, AblAddr module) { ++*count, last = module; };
  world.scenario.module = 0x1234;
  ABLDebuggerPending = 1;
  world.type("");
  EXPECT(commands == 1 && last == 0x1234 && ABLDebuggerPending == 0);
  events.scenario = nullptr;
  ABLDebuggerPending = 1;
  world.type("");
  EXPECT(commands == 2 && last == 0 && ABLDebuggerPending == 0);
}

// 0x00759c6a: the j command's session list with a count and no first session joins none.
TEST(ablcb_bounds_join_with_no_first_session) {
  World world("ablcb_join");
  static SessionManager* manager;
  static FLinkedList<FIDPSession>* list;
  static int32_t joins;
  manager = static_cast<SessionManager*>(std::calloc(1, sizeof(SessionManager)));
  manager->connectionType = 1;
  list = new FLinkedList<FIDPSession>;
  list->count = 2;
  joins = 0;
  ablDebuggerHooks.globalManager = []() { return manager; };
  ablDebuggerHooks.getSessions = [](SessionManager*) { return list; };
  ablDebuggerHooks.joinSession = [](SessionManager*, const LinkUpGuid*, const char*) { ++joins; };
  world.type("nj");
  EXPECT(joins == 0 && list->current == nullptr);
  FIDPSession session;
  FLink<FIDPSession> link(&session);
  list->head = &link;
  world.type("nj");
  EXPECT(joins == 1 && list->current == &link);
  EXPECT(shown.size() == 2 && shown[0] == "Successfully joined." && shown[1] == "Successfully joined.");
  list->head = nullptr;
  delete list;
  std::free(manager);
}

// 0x006a8200: p o on a pilot with an order and a target prints the order and the last target.
TEST(ablcb_bounds_orders_print) {
  World world("ablcb_orders");
  world.pilots(1);
  MechWarrior* pilot = world.table[1];
  GameObject* target = static_cast<GameObject*>(std::calloc(1, sizeof(GameObject)));
  target->partId = 77;
  pilot->curTacOrder.code = 0x10;
  pilot->curTacOrder.target = target;
  world.type("po");
  EXPECT(shown.size() == 2 && shown[0] == "CURRENT ORDERS: Attack Object 77" && shown[1] == "     CURRENT TARGET: Object 0");
  shown.clear();
  pilot->curTacOrder.target = nullptr;
  pilot->curTacOrder.code = 0x11;
  world.type("po");
  EXPECT(shown.size() == 2 && shown[0] == "CURRENT ORDERS: Unknown Tac Order Type");
  shown.clear();
  for (int32_t code : {-1, 0x14, 0x7fffffff, int32_t(0x80000000)}) {
    pilot->curTacOrder.code = code;
    world.type("po");
  }
  EXPECT(shown.size() == 8);
  std::free(target);
}
