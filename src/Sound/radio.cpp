// The original's L:\mcx\Sound\radio.cpp.
#include "Sound/radio.h"
#include "crt/atol.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Packet.h"
#include "Lib/aError.h"
#include "Lib/cvmath.h"
#include "Sound/soundsys.h"
#include "gui/asystem.h"
#include "gui/events.h"

static_assert(sizeof(RadioMessageInfo) == 0x1c, "RadioMessageInfo is 0x1c bytes, as the original's");

RadioMessageInfo messageInfo[40];
Radio* Radio::radioList[256];
PacketFile* Radio::noiseFile = nullptr;
int32_t Radio::radioListGo = 0;
int32_t Radio::messageInfoLoaded = 0;
int32_t Radio::currentRadio = 0;
UserHeap* Radio::radioHeap = nullptr;
RadioGame radioGame;

namespace {
constexpr int32_t NO_MESSAGE = int32_t(0xfead0003);  // -0x152fffd

// vtable +0x134, then the deleting destructor.
void endMovie(void* movie) {
  if (movie && soundGame.stopMessageMovie) soundGame.stopMessageMovie(movie);
  if (movie && soundGame.deleteMessageMovie) soundGame.deleteMessageMovie(movie);
}
}

int32_t Radio::init(const char* pakName, uint32_t, const char* movie) {
  if (radioListGo == 0) {
    for (Radio*& r : radioList) r = nullptr;
    radioListGo = 1;
    currentRadio = 0;
    radioHeap = new UserHeap;
    radioHeap->init(0x31fff, nullptr);
    radioHeap->mallocFatals = 0;
  }
  FullPathFileName pak;
  pak.init(CDsoundPath, pakName, ".pak");
  FullPathFileName noise;
  noise.init(CDsoundPath, "noise", ".pak");
  radioMessages = new PacketFile;
  int32_t error = radioMessages->open(pak, READ, 50);
  if (error != 0) return error;
  if (*movie != '\0') {
    const uint32_t n = uint32_t(std::strlen(movie)) + 1;
    movieName = static_cast<char*>(radioHeap->malloc(n));
    if (!movieName) return 0;
    std::strncpy(movieName, movie, n - 1);
    movieName[n - 1] = '\0';
  }
  if (!noiseFile) {
    noiseFile = new PacketFile;
    error = noiseFile->open(noise, READ, 50);
    if (error != 0) return error;
  }
  if (messageInfoLoaded == 0) {
    if (loadMessageInfo() == 0)
      messageInfoLoaded = 1;
    else
      Fatal(0, "Unable to load message info.");
  }
  // FIX (A): docs/fixes.md (Radio::init).
  if (currentRadio < 256) radioList[currentRadio] = this;
  ++currentRadio;
  return 0;
}

int32_t Radio::playMessage(int32_t type) {
  if (useSound == 0 || enabled == 0 || !owner) return NO_MESSAGE;
  const RadioMessageInfo& info = messageInfo[type];
  if (soundSystem->checkMessage(owner, info.priority, uint32_t(type)) == 0) return NO_MESSAGE;
  const uint8_t* chances = &info.styles + 1;  // +0x0a styleChance
  uint32_t style = 0;
  if (info.styles >= 2) {
    const int32_t roll = RandomNumber(100);
    const uint32_t n = info.styles;
    int32_t sum = 0;
    uint32_t i = 0;
    for (; int32_t(i) < int32_t(n); ++i) {
      sum += chances[i];
      if (roll < sum) break;
    }
    style = i;
    if (i != 0 && i == n) return NO_MESSAGE;
    const int32_t last = radioGame.lastMessage ? radioGame.lastMessage(owner) : -1;
    if (info.messageMapping + int32_t(style) == last) ++style;
    if (int32_t(n) <= int32_t(style)) style = 0;
  }
  RadioData* rd = static_cast<RadioData*>(radioHeap->malloc(sizeof(RadioData)));
  if (!rd) return NO_MESSAGE;
  const float expires = float(double(events.scenarioTime) + double(info.shelfLife));
  new (rd) RadioData{};
  rd->expirationDate = expires;
  rd->msgType = uint32_t(type);
  rd->heap = radioHeap;
  rd->turn = events.turn;
  rd->msgId = uint32_t(info.messageMapping) + style;
  rd->priority = info.priority;
  rd->pilot = owner;
  if (info.movieCode != 'x' && movieName && radioGame.playersPilot && radioGame.playersPilot(owner) &&
      radioGame.videoShowing && radioGame.videoShowing()) {
    char name[64];
    std::snprintf(name, sizeof name, "%s%c", movieName, info.movieCode);
    if (radioGame.makeMessageMovie) rd->movie = radioGame.makeMessageMovie(name, &rd->smack);
  }
  int32_t fragment = 0;
  if (info.pilotIdentifiesSelf != 0) {
    const int32_t roll = RandomNumber(100);
    int32_t callSign = 0;
    if (roll < 45) callSign = 10;
    if (roll < 30) callSign = 9;
    if (callSign != 0 && radioMessages->seekPacket(callSign) == 0) {
      const uint32_t size = uint32_t(radioMessages->getPacketSize());
      uint8_t* p = static_cast<uint8_t*>(radioHeap->malloc(size));
      rd->data[0] = p;
      if (!p) {
        radioHeap->free(rd);
        endMovie(rd->movie);
        return NO_MESSAGE;
      }
      radioMessages->readPacket(callSign, p);
      fragment = 1;
    }
  }
  if (radioMessages->seekPacket(int32_t(rd->msgId)) == 0) {
    const uint32_t size = uint32_t(radioMessages->getPacketSize());
    uint8_t* p = static_cast<uint8_t*>(radioHeap->malloc(size));
    rd->data[fragment] = p;
    if (!p) {
      for (int32_t k = fragment; k >= 0; --k) radioHeap->free(rd->data[k]);
      radioHeap->free(rd);
      endMovie(rd->movie);
      return NO_MESSAGE;
    }
    radioMessages->readPacket(int32_t(rd->msgId), p);
    const int32_t noise = int32_t(rd->noiseId);
    if (noiseFile->seekPacket(noise) == 0) {
      const uint32_t noiseSize = uint32_t(noiseFile->getPacketSize());
      uint8_t* q = static_cast<uint8_t*>(radioHeap->malloc(noiseSize));
      rd->noise[0] = q;
      if (!q) {
        radioHeap->free(rd);
        if (fragment != 0) radioHeap->free(rd->data[0]);
        endMovie(rd->movie);
        return NO_MESSAGE;
      }
      noiseFile->readPacket(noise, q);
    }
  }
  if (soundSystem->queueRadioMessage(rd) == 0) return int32_t(rd->msgId);
  endMovie(rd->movie);
  for (int32_t k = 0; k < 16; ++k) {
    radioHeap->free(rd->data[k]);
    rd->data[k] = nullptr;
    radioHeap->free(rd->noise[k]);
    rd->noise[k] = nullptr;
  }
  radioHeap->free(rd);
  return NO_MESSAGE;
}

namespace {
int32_t number(const char* token) { return crtAtol(token); }
}

int32_t Radio::loadMessageInfo() {
  FullPathFileName name;
  name.init(soundPath, "radio", ".csv");
  File* f = new File;
  const int32_t error = f->open(name, READ, 50);
  if (error != 0) {
    f->File::~File();
    File::operator delete(f);
    return error;
  }
  uint8_t line[512];
  f->readLine(line, 0x1ff);
  for (RadioMessageInfo& m : messageInfo) {
    if (f->readLine(line, 0x1ff) == 0) Fatal(0, "Bad Message Info File");
    char* s = reinterpret_cast<char*>(line);
    std::strtok(s, ",");
    char* t = std::strtok(nullptr, ",");
    m.priority = t ? uint8_t(number(t)) : 4;
    t = std::strtok(nullptr, ",");
    m.shelfLife = t ? float(number(t)) : 0.0f;
    t = std::strtok(nullptr, ",");
    m.movieCode = t ? *t : 0;
    t = std::strtok(nullptr, ",");
    m.styles = t ? uint8_t(number(t)) : 1;
    t = std::strtok(nullptr, ",");
    m.styleChance[0] = t ? uint8_t(number(t)) : 0;
    t = std::strtok(nullptr, ",");
    m.styleChance[1] = t ? uint8_t(number(t)) : 0;
    t = std::strtok(nullptr, ",");
    m.styleChance[2] = t ? uint8_t(number(t)) : 0;
    t = std::strtok(nullptr, ",");
    m.pilotIdentifiesSelf = t ? int32_t(*t == 'y') : 0;
    t = std::strtok(nullptr, ",");
    m.messageMapping = t ? number(t) : 0;
    t = std::strtok(nullptr, ",");
    if (t) t = std::strtok(nullptr, ",");
    m.kludgeStyle = t ? int32_t(*t == 'x') : 0;
  }
  f->close();
  f->File::~File();
  File::operator delete(f);
  return 0;
}
