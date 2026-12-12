// FIX (A): docs/fixes.md (FLinkedList::Del).
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "Lib/Heap.h"
#include "LinkUp/dpmessage.h"
#include "LinkUp/filetransfer.h"
#include "LinkUp/linkedlist.h"
#include "LinkUp/linkup.h"
#include "LinkUp/session.h"
#include "LinkUp/dpgroup.h"
#include "check.h"
#include "main.h"
#include "mission/mission.h"
#include "netplayer.h"
#include "netsession.h"

TEST(linkup_del_on_an_empty_list) {
  FLinkedList<char> empty;
  char item = 0;
  empty.Del(&item);
  EXPECT(empty.head == nullptr && empty.tail == nullptr && empty.current == nullptr && empty.count == 0);
  FLinkedList<char> one;
  one.Add(&item);
  one.Del(&item);
  one.Del(&item);
  EXPECT(one.head == nullptr && one.tail == nullptr && one.count == 0);
}

// 0x0074d810, 0x0074d8c0
TEST(linkup_heap_made_once) {
  UserHeap* before = linkUpHeap;
  linkUpHeap = nullptr;
  InitLinkUpHeap();
  UserHeap* made = linkUpHeap;
  EXPECT(made != nullptr && made->mallocFatals == 1 && std::string(made->heapName) == "LinkUP");
  InitLinkUpHeap();
  EXPECT(linkUpHeap == made);
  DestroyLinkUpHeap();
  EXPECT(linkUpHeap == nullptr);
  DestroyLinkUpHeap();
  linkUpHeap = before;
}

// FIX (A): docs/fixes.md (FileTransferInfo).
TEST(linkup_transfer_without_folder_or_file) {
  UserHeap* before = linkUpHeap;
  linkUpHeap = nullptr;
  InitLinkUpHeap();
  const uint32_t left = linkUpHeap->totalCoreLeft();
  std::string home = "/nonexistent-mcg-home/";
  home.append(0x1f0, 'a');
  std::strncpy(HomeDirectory, home.c_str(), sizeof HomeDirectory - 1);
  auto* receive = new FileTransferInfo(1, 2, "x.dat", nullptr, 5, FileTransferInfo::RECEIVE);
  EXPECT(std::string(receive->directory) == "\\" && receive->file == nullptr);
  const char bytes[] = {1, 2, 0};
  EXPECT(receive->AddBytes(bytes, 3) == 1);
  delete receive;
  auto* send = new FileTransferInfo(1, 2, "missing.dat", "sub", 0, FileTransferInfo::SEND);
  EXPECT(send->file == nullptr && send->fileSize == 0xffffffffu);
  EXPECT(send->PrepareNextMessage() == 1 && send->message->dataSize == 9);
  delete send;
  EXPECT(linkUpHeap->totalCoreLeft() == left);
  DestroyLinkUpHeap();
  linkUpHeap = before;
  HomeDirectory[0] = 0;
}

// FIX (A): docs/fixes.md (DPSESSIONDESC2).
TEST(linkup_session_size_past_the_object) {
  DPSESSIONDESC2 d;
  d.dwSize = 0x1000;
  d.lpszSessionNameA = "game";
  FIDPSession session(d);
  EXPECT(session.desc.dwSize == 0x1000 && std::string(session.name) == "game" &&
         session.desc.lpszSessionNameA == session.name);
}

// MC1-273's guards (docs/fixes.md, SessionManager): a manager of its own on a DirectPlay that answers nothing, the
// asserts' texts kept, the sends recorded.
namespace {
std::string spAsserts;
std::vector<std::vector<uint8_t>> spSent;
struct OwnManager {
  UserHeap* before = linkUpHeap;
  SessionManagerHooks saved = sessionManagerHooks;
  AssertHooks savedAsserts = assertHooks;
  SessionManager* m = nullptr;
  FIDPSession session;
  OwnManager() {
    linkUpHeap = nullptr;
    InitLinkUpHeap();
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
      spAsserts += std::string(assertState.exceptionText ? assertState.exceptionText : "") + "\n";
      assertState.errorReturn = ERROR_RETURN_IGNORE;
    };
    sessionManagerHooks.createDirectPlay = []() -> IDirectPlay3* { return new TestDirectPlay; };
    auto send = [](SessionManager*, uint32_t, void* message, uint32_t size, int32_t) {
      const auto* b = static_cast<const uint8_t*>(message);
      spSent.emplace_back(b, b + size);
    };
    sessionManagerHooks.sendMessageToPlayerGuaranteed = send;
    spAsserts.clear();
    spSent.clear();
    m = new SessionManager(LinkUpGuid{});
    m->connectionType = 1;
    m->currentSession = &session;
  }
  ~OwnManager() {
    m->currentSession = nullptr;
    delete m;
    sessionManagerHooks = saved;
    assertHooks = savedAsserts;
    DestroyLinkUpHeap();
    linkUpHeap = before;
  }
  FIDPPlayer* add(uint32_t id, int32_t number, uint32_t active = 1) {
    DPNAME name;
    name.lpszShortNameA = "p";
    auto* p = new FIDPPlayer(id, &name, 0);
    p->playerNumber = number;
    p->x5e4 = active;
    m->players.Add(p);
    return p;
  }
};
}  // namespace

// 0x00754700: past six players the original's sort runs past its seven numbers; the port numbers the first six.
TEST(linkup_give_id_past_six_players) {
  OwnManager own;
  for (int32_t i = 0; i < 9; ++i) own.add(uint32_t(10 + i), i);
  FIDPPlayer* p = own.add(99, -1, 0);
  own.m->GivePlayerAnID(p);
  EXPECT(p->playerNumber == 6 && p->x5e4 == 1);
}

// 0x00754880: a player's number outside 0 to 5 puts its id outside the 0x21-byte message (the original writes there).
TEST(linkup_add_player_number_outside_the_message) {
  OwnManager own;
  own.m->isServer = 1;
  own.m->x138 = 1;
  launchedFromLobby = 0;
  own.add(5, 0);
  own.add(6, 1);
  own.add(7, 40);
  own.add(9, 1000);
  DPNAME name;
  name.lpszShortNameA = "new";
  own.m->AddPlayerOrGroup(1, 8, 0, &name, 0);
  EXPECT(spSent.size() == 1 && spSent[0].size() == 0x21 && own.m->players.count == 5);
  uint32_t ids[6];
  std::memcpy(ids, spSent[0].data() + 8, 24);
  EXPECT(ids[0] == 5 && ids[1] == 6 && ids[2] == 8 && ids[3] == 0 && ids[4] == 0 && ids[5] == 0);
}

// 0x00754fc0: the server leaving with no active player in the order: the original reads on past the object.
TEST(linkup_server_leaves_with_no_one_left) {
  OwnManager own;
  own.add(5, 0);
  own.add(6, 1, 0);
  own.m->serverId = 5;
  own.m->PlayerOrGroupLeaving(1, 5);
  EXPECT(own.m->serverId == 5 && own.m->isServer == 0 && spAsserts.find("No more players") != std::string::npos);
  spAsserts.clear();
  own.add(7, 2);
  own.m->PlayerOrGroupLeaving(1, 5);
  EXPECT(own.m->serverId == 7 && spAsserts.empty());
}

// 0x007556d0, 0x00755820: a player added to or deleted from a group there is none of (the original reads through 0).
TEST(linkup_system_message_for_a_missing_group) {
  OwnManager own;
  own.add(5, 0);
  for (uint32_t type : {7u, 0x21u}) {
    FIDPMessage message(1, 0x40);
    const uint32_t words[3] = {type, 404, 5};
    message.SetMessageBuffer(words, sizeof words);
    own.m->HandlePreSystemMessage(&message);
    own.m->HandlePostSystemMessage(&message);
  }
  EXPECT(spAsserts.find("group is null") != std::string::npos && own.m->groups.count == 0);
}

// 0x007569f0: a player's number past its first verify message's buffer (the original reads there).
TEST(linkup_profile_data_number_past_the_buffer) {
  OwnManager own;
  FIDPPlayer* p = own.add(5, 0x40000000);
  auto* message = new FIDPMessage(5, 0x10);
  const uint8_t bytes[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  message->SetMessageBuffer(bytes, sizeof bytes);
  p->AddToVerifyList(message);
  p->sendCount = 3;
  char text[512] = {};
  own.m->GetProfileData(text);
  EXPECT(std::string(text) == "[1073741824]:  SC:03 (255) Rcv 00 |||  ");
  p->playerNumber = 1;
  text[0] = 0;
  own.m->GetProfileData(text);
  EXPECT(std::string(text) == "[01]:  SC:03 (04) Rcv 00 |||  ");
}

// multplyr.cpp's networkSessionManager and the reads through it: no MultiPlayer or no manager answers none.
TEST(linkup_network_session_manager_none) {
  void* const saved = events.MPlayer;
  events.MPlayer = nullptr;
  EXPECT(networkSessionManager() == nullptr && networkLocalPlayerId() == 0 && networkPlayer(1) == nullptr &&
         networkPlayerNumber(0) == nullptr);
  MultiPlayer mp;
  events.MPlayer = &mp;
  EXPECT(networkSessionManager() == nullptr && networkLocalPlayerId() == 0 && networkPlayer(1) == nullptr);
  mp.sessionManager = &testSessionPlayers({3, 4}, 4);
  EXPECT(networkLocalPlayerId() == 4 && networkPlayer(3) != nullptr && networkPlayerNumber(3)->id == 3);
  testSessionClear();
  EXPECT(networkLocalPlayerId() == 0);
  events.MPlayer = saved;
}
