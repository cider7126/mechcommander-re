#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "Lib/Heap.h"
#include "Lib/writefolder.h"
#include "LinkUp/dpgroup.h"
#include "LinkUp/dpmessage.h"
#include "LinkUp/filetransfer.h"
#include "LinkUp/dpplayer.h"
#include "LinkUp/linkedlist.h"
#include "LinkUp/linkup.h"
#include "LinkUp/session.h"
#include "main.h"

#if defined(_WIN32)
#define PROBE extern "C" __declspec(dllexport)
#else
#define PROBE extern "C" __attribute__((visibility("default")))
#endif

namespace {
std::string luAsserts;
std::vector<int32_t> luDeleted;
uint32_t luCounter = 0;

class ProbeMessage : public FIDPMessage {
 public:
  using FIDPMessage::FIDPMessage;
  ~ProbeMessage() override { luDeleted.push_back(int32_t(playerId)); }
};
class ProbePlayer : public FIDPPlayer {
 public:
  using FIDPPlayer::FIDPPlayer;
  ~ProbePlayer() override { luDeleted.push_back(int32_t(0x10000 + id)); }
};
class ProbeLink : public FLink<char> {
 public:
  using FLink<char>::FLink;
  ~ProbeLink() override { luDeleted.push_back(int32_t(reinterpret_cast<intptr_t>(data))); }
};
struct ProbeDirectPlay : IDirectPlay3 {
  int32_t result = 0;
  uint32_t from = 0;
  std::vector<uint8_t> bytes;
  int32_t Receive(uint32_t* idFrom, uint32_t* idTo, uint32_t flags, void* data, uint32_t* dataSize) override {
    (void)idTo;
    (void)flags;
    *idFrom = from;
    const uint32_t room = *dataSize;
    *dataSize = uint32_t(bytes.size());
    if (result == 0) std::memcpy(data, bytes.data(), bytes.size() < room ? bytes.size() : room);
    return result;
  }
};
ProbeDirectPlay luDirectPlay;
}  // namespace

PROBE void probe_lu_setup(uint32_t ticksPerMs, const char* writeFolder) {
  setWriteFolder(writeFolder);
  static UserHeap* heap = nullptr;
  if (!heap) {
    heap = new UserHeap;
    heap->init(0x400000, "LinkUp");
  }
  linkUpHeap = heap;
  TicksPerMS = ticksPerMs;
  linkUpHooks.counter = [] { return luCounter; };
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
    luAsserts += std::string(assertState.exceptionText ? assertState.exceptionText : "") + "\n";
    assertState.errorReturn = ERROR_RETURN_IGNORE;
  };
}
PROBE void probe_lu_counter(uint32_t value) { luCounter = value; }
PROBE uint32_t probe_lu_core_left() { return linkUpHeap->totalCoreLeft(); }
PROBE const char* probe_lu_asserts() { return luAsserts.c_str(); }
PROBE void probe_lu_asserts_clear() { luAsserts.clear(); }
PROBE int32_t probe_lu_deleted(int32_t* out, int32_t cap) {
  const int32_t n = int32_t(luDeleted.size());
  for (int32_t i = 0; i < n && i < cap; ++i) out[i] = luDeleted[i];
  luDeleted.clear();
  return n;
}

// ---- FIDPMessage
PROBE FIDPMessage* probe_lu_msg_new(uint32_t id, uint32_t size) { return new ProbeMessage(id, size); }
PROBE void probe_lu_msg_delete(FIDPMessage* m) { delete m; }
PROBE uint8_t* probe_lu_msg_buffer(FIDPMessage* m) { return m->buffer; }
PROBE uint32_t probe_lu_msg_set_buffer(FIDPMessage* m, const uint8_t* data, uint32_t size) {
  return m->SetMessageBuffer(data, size);
}
PROBE void probe_lu_msg_clear(FIDPMessage* m) { m->Clear(); }
PROBE void probe_lu_msg_fields(FIDPMessage* m, uint32_t* out) {
  const uint32_t f[] = {m->dataSize,  m->playerId,      m->fromId,      m->sendTime,    m->bufferSize,
                        m->firstSendTime, m->resendCount, m->inVerifyList};
  std::memcpy(out, f, sizeof f);
}
PROBE void probe_lu_msg_set_resend(FIDPMessage* m, uint32_t n) { m->resendCount = n; }
PROBE int32_t probe_lu_msg_receive(FIDPMessage* m, int32_t result, uint32_t from, const uint8_t* data, uint32_t size) {
  luDirectPlay.result = result;
  luDirectPlay.from = from;
  luDirectPlay.bytes.assign(data, data + size);
  return m->ReceiveMessage(&luDirectPlay);
}

// ---- FIDPPlayer
PROBE FIDPPlayer* probe_lu_player_new() { return new ProbePlayer(); }
PROBE FIDPPlayer* probe_lu_player_named(uint32_t id, const char* shortName, const char* longName, uint32_t flags) {
  DPNAME name;
  name.lpszShortNameA = shortName;
  name.lpszLongNameA = longName;
  return new ProbePlayer(id, &name, flags);
}
PROBE void probe_lu_player_delete(FIDPPlayer* p) { delete p; }
PROBE void probe_lu_player_poke(FIDPPlayer* p, int32_t playerNumber, int32_t sendCount) {
  p->playerNumber = playerNumber;
  p->sendCount = uint8_t(sendCount);
}
PROBE void probe_lu_player_latency(FIDPPlayer* p, int32_t k, int32_t v) { p->latencies[k] = v; }
PROBE const char* probe_lu_player_name(FIDPPlayer* p, int32_t which) { return which ? p->longName : p->shortName; }
static int32_t msgId(FIDPMessage* m) { return m ? int32_t(m->playerId) : 0; }
static int32_t walk(FLink<FIDPMessage>* at, int32_t* out, int32_t cap) {
  int32_t n = 0;
  for (; at && n < cap; at = at->next) out[n++] = msgId(at->data);
  return n;
}
// id, flags, latencyIndex, latencies[5], averageLatency, sendCount, nextToProcess, nextIncoming, incomingCount,
// playerNumber, lastLatency, x5e0, x5e4, x5e8, x5ec, verify count, tail, current, then groups count, tail, current,
// incoming[256], the verify list's ids (count + 2 at most), the groups' values (count + 2 at most).
PROBE int32_t probe_lu_player_state(FIDPPlayer* p, int32_t* out) {
  int32_t n = 0;
  auto put = [&](int64_t v) { out[n++] = int32_t(v); };
  put(p->id), put(p->flags), put(p->latencyIndex);
  for (int32_t v : p->latencies) put(v);
  put(p->averageLatency), put(p->sendCount), put(p->nextToProcess), put(p->nextIncoming), put(p->incomingCount);
  put(p->playerNumber), put(p->lastLatency), put(p->x5e0), put(p->x5e4), put(p->x5e8), put(p->x5ec);
  put(p->verifyList.count), put(p->verifyList.tail ? msgId(p->verifyList.tail->data) : -1);
  put(p->verifyList.current ? msgId(p->verifyList.current->data) : -1);
  put(p->groups.count), put(p->groups.tail ? int32_t(*p->groups.tail->data) : -1);
  put(p->groups.current ? int32_t(*p->groups.current->data) : -1);
  for (FIDPMessage* m : p->incoming) put(msgId(m));
  n += walk(p->verifyList.head, out + n, p->verifyList.count + 2);
  for (FLink<uint32_t>* at = p->groups.head; at && n < 2000; at = at->next) put(*at->data);
  return n;
}
PROBE void probe_lu_add_verify(FIDPPlayer* p, FIDPMessage* m) { p->AddToVerifyList(m); }
PROBE int32_t probe_lu_remove_verify(FIDPPlayer* p, int32_t count) { return msgId(p->RemoveFromVerifyList(count)); }
PROBE int32_t probe_lu_full(FIDPPlayer* p) { return p->IsVerifyListFull(); }
PROBE int32_t probe_lu_difference(FIDPPlayer* p) { return p->VerifyCountDifference(); }
PROBE int32_t probe_lu_average(FIDPPlayer* p) { return p->AverageLatency(); }
PROBE int32_t probe_lu_incoming(FIDPPlayer* p, FIDPMessage* m, int32_t count) { return p->HandleIncomingMessage(m, count); }
PROBE int32_t probe_lu_next(FIDPPlayer* p) { return msgId(p->NextMessageToProcess()); }
PROBE void probe_lu_join(FIDPPlayer* p, uint32_t g) { p->JoinGroup(g); }
PROBE void probe_lu_leave(FIDPPlayer* p, uint32_t g) { p->LeaveGroup(g); }
PROBE int32_t probe_lu_in_group(FIDPPlayer* p, uint32_t g) { return p->IsInGroup(g); }

// ---- FIDPPlayer::ClearList on a list of players
PROBE FLinkedList<FIDPPlayer>* probe_lu_plist_new() { return new FLinkedList<FIDPPlayer>; }
PROBE void probe_lu_plist_add(FLinkedList<FIDPPlayer>* l, FIDPPlayer* p) { l->Add(p); }
PROBE void probe_lu_plist_current(FLinkedList<FIDPPlayer>* l, int32_t index) {
  l->current = l->head;
  for (int32_t i = 0; i < index && l->current; ++i) l->current = l->current->next;
}
PROBE int32_t probe_lu_plist_clear(FLinkedList<FIDPPlayer>* l) {
  FIDPPlayer::ClearList(*l);
  const int32_t n = l->count;
  delete l;
  return n;
}

// ---- FLinkedList<T>: links whose data are the ids
PROBE FLinkedList<char>* probe_lu_list_new() { return new FLinkedList<char>; }
PROBE void probe_lu_list_append(FLinkedList<char>* l, int32_t id) {
  auto* link = new ProbeLink(reinterpret_cast<char*>(intptr_t(id)));
  if (!l->head) l->head = link;
  else l->tail->next = link;
  l->tail = link;
  ++l->count;
}
PROBE void probe_lu_list_current(FLinkedList<char>* l, int32_t index) {
  l->current = l->head;
  for (int32_t i = 0; i < index && l->current; ++i) l->current = l->current->next;
}
PROBE void probe_lu_list_del(FLinkedList<char>* l, int32_t id) { l->Del(reinterpret_cast<char*>(intptr_t(id))); }
PROBE int32_t probe_lu_list_head(FLinkedList<char>* l) { return int32_t(reinterpret_cast<intptr_t>(l->Head())); }
PROBE int32_t probe_lu_list_read(FLinkedList<char>* l) { return int32_t(reinterpret_cast<intptr_t>(l->ReadAndNext())); }
PROBE int32_t probe_lu_list_size(FLinkedList<char>* l) { return l->Size(); }
// count, tail, current, then the ids from the head (count + 2 at most).
PROBE int32_t probe_lu_list_state(FLinkedList<char>* l, int32_t* out) {
  int32_t n = 0;
  auto id = [](FLink<char>* at) { return at ? int32_t(reinterpret_cast<intptr_t>(at->data)) : -1; };
  out[n++] = l->count, out[n++] = id(l->tail), out[n++] = id(l->current);
  for (FLink<char>* at = l->head; at && n < 3 + l->count + 2; at = at->next) out[n++] = id(at);
  return n;
}

// ---- FIDPMsgList
PROBE FIDPMsgList* probe_lu_mlist_new() { return new FIDPMsgList; }
PROBE void probe_lu_mlist_delete(FIDPMsgList* l) { delete l; }
PROBE void probe_lu_mlist_add(FIDPMsgList* l, FIDPMessage* m) { l->Add(m); }
PROBE void probe_lu_mlist_toss(FIDPMsgList* l) { l->TossHead(); }
PROBE int32_t probe_lu_mlist_head(FIDPMsgList* l) { return msgId(l->Head()); }
PROBE int32_t probe_lu_mlist_size(FIDPMsgList* l) { return l->Size(); }
PROBE void probe_lu_mlist_clear(FIDPMsgList* l) { l->Clear(); }
PROBE void probe_lu_mlist_clear_list(FIDPMsgList* l) { ClearList(l); }
PROBE void probe_lu_mlist_set_count(FIDPMsgList* l, int32_t n) { l->count = n; }
// count, then the ids from the head (count + 2 at most).
PROBE int32_t probe_lu_mlist_state(FIDPMsgList* l, int32_t* out) {
  int32_t n = 0;
  out[n++] = l->count;
  for (FIDPMsgLink* at = l->head; at && n < 64; at = at->next) out[n++] = msgId(at->message);
  return n;
}

// ---- MessageTagger, thisAppGUID
PROBE void probe_lu_tagger_clear(uint8_t* tags) {
  auto* t = reinterpret_cast<MessageTagger*>(tags);
  t->Clear();
}
PROBE void probe_lu_guid(uint8_t* io, int32_t clear) {
  if (clear) clearThisAppGuid();
  else std::memcpy(&thisAppGUID, io, 16);
  std::memcpy(io, &thisAppGUID, 16);
}

namespace {
class ProbeGroup : public FIDPGroup {
 public:
  using FIDPGroup::FIDPGroup;
  ~ProbeGroup() override { luDeleted.push_back(int32_t(0x20000 + id)); }
};
class ProbeSession : public FIDPSession {
 public:
  using FIDPSession::FIDPSession;
  ProbeSession(FIDPSession& other) : FIDPSession(other) {}
  ~ProbeSession() override { luDeleted.push_back(int32_t(0x30000 + desc.dwUser1)); }
};
class ProbeProtocol : public FIDPNetworkProtocol {
 public:
  ~ProbeProtocol() override { luDeleted.push_back(int32_t(0x40000 + protocolType)); }
};
class ProbeTransfer : public FileTransferInfo {
 public:
  using FileTransferInfo::FileTransferInfo;
  ~ProbeTransfer() override { luDeleted.push_back(int32_t(0x50000 + transferId)); }
};

template <class T>
FLinkedList<T>* listNew() {
  return new FLinkedList<T>;
}
template <class T>
int32_t listClear(FLinkedList<T>* l) {
  T::ClearList(*l);
  const int32_t n = l->count;
  delete l;
  return n;
}
}  // namespace

PROBE FIDPGroup* probe_lu_group_new(int32_t named, uint32_t id, const char* shortName, const char* longName,
                                    uint32_t flags) {
  if (!named) return new ProbeGroup();
  DPNAME name;
  name.lpszShortNameA = shortName;
  name.lpszLongNameA = longName;
  return new ProbeGroup(id, 0x1234, &name, flags);
}
PROBE void probe_lu_group_set_id(FIDPGroup* g, uint32_t id) { g->id = id; }
PROBE void probe_lu_session_set_user1(FIDPSession* s, uint32_t v) { s->desc.dwUser1 = v; }
PROBE void probe_lu_group_delete(FIDPGroup* g) { delete g; }
PROBE void probe_lu_group_free_data(void* data) { linkUpHeap->free(data); }
PROBE void* probe_lu_group_data(FIDPGroup* g) { return g->data; }
PROBE int32_t probe_lu_group_add(FIDPGroup* g, uint32_t id) { return g->AddPlayer(id); }
PROBE int32_t probe_lu_group_remove(FIDPGroup* g, uint32_t id) { return g->RemovePlayer(id); }
PROBE void probe_lu_group_set_data(FIDPGroup* g, const uint8_t* data, uint32_t size) { g->SetGroupData(data, size); }
PROBE const char* probe_lu_group_names(FIDPGroup* g) { return g->shortName; }
PROBE int32_t probe_lu_group_state(FIDPGroup* g, int32_t* out) {
  auto ident = [](FLink<uint32_t>* at) { return at ? int32_t(*at->data) : -1; };
  int32_t n = 0;
  out[n++] = int32_t(g->id);
  out[n++] = int32_t(g->x8);
  out[n++] = int32_t(g->flags);
  out[n++] = int32_t(g->dataSize);
  out[n++] = g->data ? 1 : 0;
  out[n++] = g->players.count;
  out[n++] = ident(g->players.tail);
  out[n++] = ident(g->players.current);
  for (FLink<uint32_t>* at = g->players.head; at && n < 200; at = at->next) out[n++] = ident(at);
  return n;
}
PROBE FLinkedList<FIDPGroup>* probe_lu_glist_new() { return listNew<FIDPGroup>(); }
PROBE void probe_lu_glist_add(FLinkedList<FIDPGroup>* l, FIDPGroup* g) { l->Add(g); }
PROBE int32_t probe_lu_glist_clear(FLinkedList<FIDPGroup>* l) { return listClear(l); }

PROBE FIDPSession* probe_lu_session_new(int32_t kind, const uint32_t* words, const char* name, const char* password,
                                        FIDPSession* from) {
  if (kind == 0) return new ProbeSession();
  if (kind == 2) return new ProbeSession(*from);
  DPSESSIONDESC2 d;
  d.dwSize = words[0];
  d.dwFlags = words[1];
  std::memcpy(&d.guidInstance, words + 2, 16);
  std::memcpy(&d.guidApplication, words + 6, 16);
  d.dwMaxPlayers = words[10];
  d.dwCurrentPlayers = words[11];
  d.lpszSessionNameA = name;
  d.lpszPasswordA = password;
  d.dwReserved1 = words[14];
  d.dwReserved2 = words[15];
  d.dwUser1 = words[16];
  d.dwUser2 = words[17];
  d.dwUser3 = words[18];
  d.dwUser4 = words[19];
  return new ProbeSession(d);
}
PROBE void probe_lu_session_set_name(FIDPSession* s, const char* name) { s->SetName(name); }
PROBE void probe_lu_session_set_password(FIDPSession* s, const char* password) { s->SetPassword(password); }
PROBE void probe_lu_session_state(FIDPSession* s, uint32_t* out) {
  const DPSESSIONDESC2& d = s->desc;
  out[0] = d.dwSize;
  out[1] = d.dwFlags;
  std::memcpy(out + 2, &d.guidInstance, 16);
  std::memcpy(out + 6, &d.guidApplication, 16);
  out[10] = d.dwMaxPlayers;
  out[11] = d.dwCurrentPlayers;
  out[12] = d.lpszSessionNameA == s->name ? 1 : d.lpszSessionNameA ? 2 : 0;
  out[13] = d.lpszPasswordA == s->password ? 1 : d.lpszPasswordA ? 2 : 0;
  out[14] = d.dwReserved1;
  out[15] = d.dwReserved2;
  out[16] = d.dwUser1;
  out[17] = d.dwUser2;
  out[18] = d.dwUser3;
  out[19] = d.dwUser4;
}
PROBE const char* probe_lu_session_text(FIDPSession* s) { return s->name; }
PROBE void probe_lu_session_delete(FIDPSession* s) { delete s; }
PROBE FLinkedList<FIDPSession>* probe_lu_slist_new() { return listNew<FIDPSession>(); }
PROBE void probe_lu_slist_add(FLinkedList<FIDPSession>* l, FIDPSession* s) { l->Add(s); }
PROBE int32_t probe_lu_slist_clear(FLinkedList<FIDPSession>* l) { return listClear(l); }

PROBE FIDPNetworkProtocol* probe_lu_proto_new() { return new ProbeProtocol(); }
PROBE void probe_lu_proto_delete(FIDPNetworkProtocol* p) { delete p; }
PROBE void probe_lu_proto_set_short(FIDPNetworkProtocol* p, const char* text) { p->SetShortName(text); }
PROBE void probe_lu_proto_set_long(FIDPNetworkProtocol* p, const char* text) { p->SetLongName(text); }
PROBE int32_t probe_lu_proto_set_buffer(FIDPNetworkProtocol* p, const uint8_t* data, int32_t size) {
  return p->SetConnectionBuffer(data, size);
}
PROBE const uint8_t* probe_lu_proto_buffer(FIDPNetworkProtocol* p) {
  return static_cast<const uint8_t*>(p->connection);
}
PROBE int32_t probe_lu_proto_short_is_own(FIDPNetworkProtocol* p) { return p->GetShortName() == p->shortName; }
PROBE int32_t probe_lu_proto_type(FIDPNetworkProtocol* p) { return p->GetProtocolType(); }
PROBE void probe_lu_proto_set_type(FIDPNetworkProtocol* p, int32_t type) { p->protocolType = type; }
PROBE const char* probe_lu_proto_names(FIDPNetworkProtocol* p) { return p->shortName; }
PROBE FLinkedList<FIDPNetworkProtocol>* probe_lu_prlist_new() { return listNew<FIDPNetworkProtocol>(); }
PROBE void probe_lu_prlist_add(FLinkedList<FIDPNetworkProtocol>* l, FIDPNetworkProtocol* p) { l->Add(p); }
PROBE int32_t probe_lu_prlist_clear(FLinkedList<FIDPNetworkProtocol>* l) { return listClear(l); }

PROBE void probe_lu_home(const char* folder) {
  std::strncpy(HomeDirectory, folder, sizeof HomeDirectory - 1);
}
PROBE FileTransferInfo* probe_lu_ft_new(uint32_t messagePlayer, uint32_t toPlayer, const char* name,
                                        const char* folder, uint32_t size, int32_t type) {
  return new ProbeTransfer(messagePlayer, toPlayer, name, folder, size, FileTransferInfo::TransferType(type));
}
PROBE void probe_lu_ft_delete(FileTransferInfo* f) { delete f; }
PROBE void probe_lu_ft_set_id(FileTransferInfo* f, uint32_t id) { f->transferId = id; }
PROBE void probe_lu_ft_state(FileTransferInfo* f, uint32_t* out) {
  out[0] = f->message->playerId;
  out[1] = f->message->bufferSize;
  out[2] = f->transferId;
  out[3] = f->fileSize;
  out[4] = f->x20;
  out[5] = f->done ? 1 : 0;
  out[6] = f->file ? 1 : 0;
  out[7] = f->buffer ? 1 : 0;
}
PROBE const char* probe_lu_ft_name(FileTransferInfo* f) { return f->fileName; }
PROBE const char* probe_lu_ft_folder(FileTransferInfo* f) { return f->directory; }
PROBE int32_t probe_lu_ft_prepare(FileTransferInfo* f) { return f->PrepareNextMessage(); }
PROBE uint32_t probe_lu_ft_message(FileTransferInfo* f, uint8_t* out) {
  std::memcpy(out, f->message->buffer, f->message->dataSize);
  return f->message->dataSize;
}
PROBE int32_t probe_lu_ft_add(FileTransferInfo* f, const uint8_t* bytes, int32_t count) {
  return f->AddBytes(bytes, count);
}
PROBE int32_t probe_lu_ft_begin(FileTransferInfo* f, uint8_t* out) {
  int32_t size = 0;
  uint8_t* begin = f->CreateBeginTransferMessage(size);
  std::memcpy(out, begin, size_t(size));
  linkUpHeap->free(begin);
  return size;
}
PROBE FLinkedList<FileTransferInfo>* probe_lu_ftlist_new() { return listNew<FileTransferInfo>(); }
PROBE void probe_lu_ftlist_add(FLinkedList<FileTransferInfo>* l, FileTransferInfo* f) { l->Add(f); }
PROBE int32_t probe_lu_ftlist_clear(FLinkedList<FileTransferInfo>* l) { return listClear(l); }
