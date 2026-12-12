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
    struct Recording : TestDirectPlay {
      int32_t Send(uint32_t, uint32_t, uint32_t, const void* data, uint32_t size) override {
        const auto* b = static_cast<const uint8_t*>(data);
        spSent.emplace_back(b, b + size);
        return DP_OK;
      }
    };
    sessionManagerHooks.createDirectPlay = []() -> IDirectPlay3* { return new Recording; };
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

// MC1-274's guards (docs/fixes.md, SessionManager): the guaranteed layer past its messages and objects.
namespace {
FIDPMessage* messageOf(uint32_t from, const std::vector<uint8_t>& bytes, uint32_t room) {
  auto* message = new FIDPMessage(from, room);
  message->SetMessageBuffer(bytes.data(), uint32_t(bytes.size()));
  message->fromId = from;
  return message;
}
}  // namespace

// 0x007521b0: an acknowledgement counting more entries than its message holds (the original reads on past it).
TEST(linkup_acknowledgement_past_the_message) {
  OwnManager own;
  own.m->x138 = 1;
  own.m->localPlayer = own.add(1, 0);
  FIDPPlayer* from = own.add(2, 1);
  auto* sent = new FIDPMessage(2, 0x10);
  const uint8_t bytes[8] = {0x20, 0x10, 0, 7, 0, 0, 0, 0};
  sent->SetMessageBuffer(bytes, sizeof bytes);
  from->AddToVerifyList(sent);
  // (its bytes in a buffer of their own, so ASan sees a read past them; LinkUp's heap is one block to it)
  FIDPMessage* ack = messageOf(2, {1, 0, 0xff, 7, 0, 0, 0, 0, 0}, 0x10);
  uint8_t* const heapBytes = ack->buffer;
  std::vector<uint8_t> tight(ack->buffer, ack->buffer + 9);
  ack->buffer = tight.data(), ack->bufferSize = 9;
  own.m->RTProcessApplicationMessage(ack);
  ack->buffer = heapBytes, ack->bufferSize = 0x10;
  EXPECT(from->verifyList.count == 0);
}

// 0x007521b0: the id message naming a server number past it, and (from a lobby) a sender numbered past six: the
// original reads past the message and writes past the verify buffers.
TEST(linkup_id_message_past_the_message_and_buffers) {
  for (int32_t lobby : {0, 1}) {
    OwnManager own;
    launchedFromLobby = lobby;
    own.m->localPlayer = own.add(1, -1);
    FIDPPlayer* from = own.add(2, 9);
    own.m->serverId = 77;
    std::vector<uint8_t> id(0x21);
    id[0] = 2, id[1] = 0x10, id[2] = 1, id[8] = 1, id[0x20] = 0xff;
    if (lobby == 0) id[12] = 2;
    const std::vector<uint8_t> verify(own.m->verifyBuffer, own.m->verifyBuffer + 0xd800);
    own.m->RTProcessApplicationMessage(messageOf(2, id, 0x21));
    EXPECT(own.m->serverId == 77 && own.m->x138 == 1 && own.m->localPlayer->playerNumber == 0);
    EXPECT(lobby ? from->playerNumber == 9 && std::memcmp(verify.data(), own.m->verifyBuffer, 0xd800) == 0
                 : from->playerNumber == 1 && own.m->verifyBuffers[1][2] == uint8_t(verify[0x2400 + 2] + 1));
    launchedFromLobby = 0;
  }
}

// 0x00752f80, 0x00753140: the ping with more than six other players (the original's message holds them on past its
// numbers) and a number no player has (the original's sort reads through 0).
TEST(linkup_ping_past_six_players) {
  OwnManager own;
  own.m->x138 = 1;
  own.m->isServer = 1;
  own.m->localPlayer = own.add(1, 0);
  for (uint32_t i = 0; i < 8; ++i) own.add(10 + i, i < 5 ? int32_t(i + 1) : 40 + int32_t(i));
  EXPECT(own.m->SendPing() == 0 && spAsserts.find("nPlayers is incorrect") != std::string::npos);
  EXPECT(spSent.size() == 8);
  for (const auto& m : spSent) EXPECT(m.size() == 15 && m[8] == 6);
}

// 0x007531c0: a group of more players than the 300-byte message holds (the original writes on past it).
TEST(linkup_players_in_group_past_the_message) {
  OwnManager own;
  own.m->x138 = 1;
  own.m->localPlayer = own.add(1, 0);
  own.add(5, 1);
  DPNAME name;
  name.lpszShortNameA = "g";
  auto* group = new FIDPGroup(100, 0, &name, 0);
  for (uint32_t id = 1000; id < 1080; ++id) group->AddPlayer(id);
  own.m->groups.Add(group);
  own.m->SendPlayersInGroupMessages(5);
  EXPECT(spSent.size() == 1 && spSent[0].size() == 0x24);
  uint32_t first;
  std::memcpy(&first, spSent[0].data() + 0xc, 4);
  EXPECT(first == 1000);
}

// 0x0074ea40's callers: the empty queue run out (the original takes a message from nothing and writes through 0).
TEST(linkup_sends_with_the_empty_queue_out) {
  OwnManager own;
  own.m->localPlayer = own.add(1, 0);
  EXPECT(own.m->emptyQueue->count == 0);
  uint8_t message[0xc] = {0x10};
  own.m->SendMessageToServerGuaranteed(message, 0xc);
  own.m->SendMessageToPlayerGuaranteed(2, message, 0xc, 1);
  own.m->SendMessageToServer(message, 0xc);
  own.m->SendMessageToGroupGuaranteed(0, message, 0xc);
  EXPECT(own.m->x54->count == 0 && own.m->x58->count == 0 && own.m->ReceiveThread() == 0);
  own.m->x138 = 1;
  FIDPPlayer* to = own.add(2, 1);
  own.m->SendMessageToPlayerGuaranteed(2, message, 0xc, 1);
  EXPECT(spSent.size() == 1 && to->verifyList.count == 0);
}

// 0x007539d0, 0x00753c10: a group that isn't there, a latency from no player (the original reads through 0).
TEST(linkup_group_list_and_latency_from_no_one) {
  OwnManager own;
  FLinkedList<FIDPPlayer> list;
  own.m->GetPlayerListForGroup(404, &list);
  EXPECT(list.count == 0);
  const uint8_t latency[12] = {0x0c, 0x10, 0, 0, 0, 0, 0, 0, 40};
  own.m->ProcessLatencyMessage(latency, 77);
  EXPECT(spSent.empty());
}

// 0x007558d0, 0x00756030: a file's begin with no end to its text or no name, a piece under 9 bytes, a ping of 200
// numbers (the original reads past the message, through 0, before it, and writes past playerOrder).
TEST(linkup_application_messages_past_their_bytes) {
  OwnManager own;
  own.m->localPlayer = own.add(1, 0);
  own.add(2, 1);
  std::vector<uint8_t> unended(0x10, 0x41);
  unended[0] = 7, unended[1] = 0;
  own.m->HandleApplicationMessage(messageOf(2, unended, 0x10));
  std::vector<uint8_t> begin(0x10, 0);
  begin[0] = 7, begin[7] = '\\', begin[8] = '\\';
  own.m->HandleApplicationMessage(messageOf(2, begin, 0x10));
  own.m->HandleApplicationMessage(messageOf(2, {8, 0, 0, 0, 0}, 0x10));
  EXPECT(own.m->filesToReceive.count == 0);
  own.m->serverId = 2;
  own.m->lastCounter = 0x1234;
  std::vector<uint8_t> ping(9 + 200, 3);
  ping[0] = 10, ping[1] = 0, ping[8] = 200;
  own.m->HandleApplicationMessage(messageOf(2, ping, uint32_t(ping.size())));
  EXPECT(own.m->playerOrder[5] == 3 && own.m->lastCounter == 0x1234);
}
