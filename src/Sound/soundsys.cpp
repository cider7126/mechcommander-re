// The original's G:\mcx\Sound\Soundsys.cpp.
#include "Sound/soundsys.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <new>

#include "GameOS/soundrenderer.h"
#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/Inifile.h"
#include "Lib/Packet.h"
#include "Lib/aError.h"
#include "Smacker/smacker.h"
#include "Sound/radio.h"
#include "crt/x87cmp.h"
#include "crt/acos.h"
#include "crt/ftol.h"
#include "fixes/fixes.h"
#include "gui/asystem.h"
#include "gui/events.h"
#include "crt/x87trig.h"

SoundGame soundGame;
SoundSystem* soundSystem = nullptr;
int32_t useSound = 1;
int32_t useMusic = 1;
int32_t SFXVolume = 64;
int32_t RadioVolume = 64;
int32_t MusicVolume = 64;
uint32_t soundHeapSize = 0;
int32_t lastBettyId = 0;
uint8_t* noiseData = nullptr;
char CDsoundPath[80] = "data\\sound\\";
int32_t inCombat = 0;
int32_t inContact = 0;
int32_t friendlyDestroyed = 0;
int32_t enemyDestroyed = 0;
int32_t justInCombat = 0;
int32_t somethingOnFire = 0;
int32_t currentPilotSpeech = 0;
uint8_t* pilotLogisticsSpeechPtr = nullptr;
int32_t startMusic = 0;
int32_t InDemo = 0;

namespace {
constexpr uint32_t NO_RAM = 0xabba000c;
constexpr int32_t MUSIC_REFUSED = int32_t(0xabba000e);  // -0x5445fff2
constexpr int32_t QUEUE_FULL = int32_t(0xabba0010);     // -0x5445fff0
constexpr float VOLUME_STEP = 0.0078125f;

void freeFile(File* f) {
  f->File::~File();
  File::operator delete(f);
}
void freePacketFile(PacketFile* f) {
  f->PacketFile::~PacketFile();
  File::operator delete(f);
}

void stopMovie(void* movie) {
  if (soundGame.stopMessageMovie) soundGame.stopMessageMovie(movie);
}
void deleteMovie(void* movie) {
  if (soundGame.deleteMessageMovie) soundGame.deleteMessageMovie(movie);
}
}

int32_t WaveDataOK(const uint8_t* data) {
  uint32_t riff, wave;
  std::memcpy(&riff, data, 4);
  std::memcpy(&wave, data + 8, 4);
  return riff == 0x46464952 && wave == 0x45564157 ? 1 : 0;
}

void SoundSystem::init() {
  sounds = nullptr;
  soundHeap = nullptr;
  ready = 0;
  SoundRendererInstall(18);
  SmackSoundUseDirectSound(g_SRData.directSound);
  soundDataFile = nullptr;
  friendlyDoneTune = ambientTune = ablTune = enemyDoneTune = missionTune = unknown2a4 = combatTune = contactTune = 0;
  ready = 0;
  sampleRate = 22050;
  bitDepth = 8;
  numChannels = 2;
  soundHeap = nullptr;
  currentMusicId = -1;
  for (int32_t i = 0; i < MAX_DIGITAL_SAMPLES; ++i) {
    handle[i] = nullptr;
    gos_SetChannelProperties(i, SOUND_VOLUME | SOUND_PANNING);
    channelSampleId[i] = -1;
    channelInUse[i] = 0;
    fadeDown[i] = 0;
  }
  handle[STREAM1CHANNEL] = nullptr;
  handle[STREAM2CHANNEL] = nullptr;
  numSoundBites = 0;
  sounds = nullptr;
  soundDataFile = nullptr;
  cdDevice = 0;
  unknown208 = 0;
  gos_SetChannelProperties(STREAM1CHANNEL, SOUND_VOLUME | SOUND_PANNING);
  unknown20c = 0;
  gos_SetChannelProperties(STREAM2CHANNEL, SOUND_VOLUME | SOUND_PANNING);
  stream1Active = stream2Active = 0;
  unknown218[0] = unknown218[1] = 0;
  stream1File = stream2File = nullptr;
  digitalMusicIds = nullptr;
  numDMS = 0;
  digitalStreamBufferSize = 0;
  for (int32_t& v : unknown238) v = 0;
  digitalStreamBitDepth = 8;
  digitalStreamChannels = 2;
  streamSampleRate = 22050;
  streamFadeDownTime = 0;
  stream1Time = stream2Time = 0;
  for (RadioData*& q : queue) q = nullptr;
  messagesInQueue = 0;
  currentMessage = nullptr;
  currentFragment = 0;
  playingNoise = 0;
  messageDone = 0;
  sfxVolume = radioVolume = musicVolume = 0x7f;
  bettySoundBite = nullptr;
  bettyDataFile = nullptr;
}

void SoundSystem::destroy() {
  if (useSound == 0) return;
  purgeSoundSystem();
  ready = 0;
  if (stream1File) {
    stream1File->close();
    freeFile(stream1File);
    stream1File = nullptr;
  }
  if (stream2File) {
    stream2File->close();
    freeFile(stream2File);
    stream2File = nullptr;
  }
  if (soundDataFile) {
    soundDataFile->close();
    freePacketFile(soundDataFile);
  }
  soundDataFile = nullptr;
  if (bettyDataFile) {
    bettyDataFile->close();
    freePacketFile(bettyDataFile);
  }
  bettyDataFile = nullptr;
  noiseData = nullptr;  // FIX (A): docs/fixes.md (SoundSystem::destroy).
  delete soundHeap;
  soundHeap = nullptr;
}

int32_t SoundSystem::init(const char* name) {
  init();
  if (useSound != 0) {
    FullPathFileName sndName;
    sndName.init(soundPath, name, ".snd");
    FitIniFile snd;
    int32_t result = snd.open(sndName, READ, 50);
    Assert(result == 0, uint32_t(result), " Error opening .snd file. ");
    result = snd.seekBlock("SoundSetup");
    Assert(result == 0, uint32_t(result), " Error seeking block in .snd file. ");
    result = snd.readIdULong("sampleRate", sampleRate);
    Assert(result == 0, uint32_t(result), " Couldn't find sampleRate in .snd file. ");
    result = snd.readIdULong("bitDepth", bitDepth);
    Assert(result == 0, uint32_t(result), " Couldn't find bitDepth in .snd file. ");
    result = snd.readIdULong("channels", numChannels);
    Assert(result == 0, uint32_t(result), " Couldn't find channels in .snd file. ");
    uint32_t directSound = 0;
    result = snd.readIdULong("DirectSound", directSound);
    Assert(result == 0, uint32_t(result), " Couldn't find DirectSound in .snd file. ");
    result = snd.readIdULong("soundHeapSize", soundHeapSize);
    Assert(result == 0, uint32_t(result), " Couldn't find soundHeapSize in .snd file. ");
    musicVolume = uint8_t(MusicVolume);
    radioVolume = uint8_t(RadioVolume);
    sfxVolume = uint8_t(SFXVolume);
    result = snd.readIdFloat("MaxSoundDistance", maxSoundDistance);
    Assert(result == 0, uint32_t(result), " Couldn't find maxSoundDistance in .snd file. ");
    uint32_t wcSampleRate = 11025, wcBitDepth = 8, wcChannels = 1;
    result = snd.readIdULong("wcSampleRate", wcSampleRate);
    Assert(result == 0, uint32_t(result), " Couldn't find a variable in .snd file. ");
    result = snd.readIdULong("wcBitDepth", wcBitDepth);
    Assert(result == 0, uint32_t(result), " Couldn't find a variable in .snd file. ");
    result = snd.readIdULong("wcChannels", wcChannels);
    Assert(result == 0, uint32_t(result), " Couldn't find a variable in .snd file. ");
    soundHeap = new UserHeap;
    Assert(soundHeap != nullptr, uint32_t(result), " Couldn't allocate soundHeap. ");
    result = soundHeap->init(soundHeapSize, nullptr);
    Assert(result == 0, uint32_t(result), " Couldn't init soundHeap. ");
    // FIX (A): docs/fixes.md (SoundSystem::init).
    for (int32_t i = 0; i < MAX_DIGITAL_SAMPLES; ++i) {
      channelSampleId[i] = -1;
      channelPosition[i] = {0.0f, 0.0f, 0.0f};
    }
    soundDataFile = new PacketFile;
    Assert(soundDataFile != nullptr, NO_RAM, " Couldn't allocate soundDataFile. ");
    FullPathFileName pakName;
    pakName.init(soundPath, name, ".pak");
    result = soundDataFile->open(pakName, READ, 50);
    Assert(result == 0, uint32_t(result), " Sound file initialization failed. ");
    bettyDataFile = new PacketFile;
    Assert(bettyDataFile != nullptr, NO_RAM, " Couldn't allocate bettyDataFile. ");
    FullPathFileName bettyName;
    bettyName.init(soundPath, "Betty", ".pak");
    result = bettyDataFile->open(bettyName, READ, 50);
    Assert(result == 0, uint32_t(result), " Couldn't open bettyDataFile. ");
    result = snd.seekBlock("SoundBites");
    Assert(result == 0, uint32_t(result), " Couldn't find a variable in betty file. ");
    result = snd.readIdULong("numBites", numSoundBites);
    Assert(result == 0, uint32_t(result), " Couldn't find a variable in betty file. ");
    const uint32_t bites = numSoundBites;
    sounds = static_cast<SoundBite*>(soundHeap->malloc(bites * uint32_t(sizeof(SoundBite))));
    Assert(sounds != nullptr, NO_RAM, " Couldn't allocate soundBiteList. ");
    for (uint32_t i = 0; i < bites; ++i) new (&sounds[i]) SoundBite{};
    for (int32_t i = 0; i < int32_t(numSoundBites); ++i) {
      char block[16];
      std::snprintf(block, sizeof block, "SoundBite%d", i);
      result = snd.seekBlock(block);
      Assert(result == 0, uint32_t(result), " Couldn't find a variable in betty file. ");
      SoundBite& b = sounds[i];
      result = snd.readIdULong("priority", b.priority);
      Assert(result == 0, uint32_t(result), " Couldn't find a variable in betty file. ");
      result = snd.readIdULong("cache", b.cache);
      Assert(result == 0, uint32_t(result), " Couldn't find a variable in betty file. ");
      result = snd.readIdULong("soundId", b.soundId);
      Assert(result == 0, uint32_t(result), " Couldn't find a variable in betty file. ");
      uint32_t preload = 0;
      if (snd.readIdULong("preload", preload) == 0 && preload != 0) preloadSoundBite(i);
      result = snd.readIdFloat("volume", sounds[i].volume);
      Assert(result == 0, uint32_t(result), " Couldn't find a variable in betty file. ");
    }
    result = snd.seekBlock("DigitalMusic");
    Assert(result == 0, uint32_t(result), " Couldn't find a music block in sound file. ");
    result = snd.readIdLong("NumDMS", numDMS);
    Assert(result == 0, uint32_t(result), " Couldn't find a variable in sound file. ");
    result = snd.readIdFloat("StreamFadeDownTime", streamFadeDownTime);
    Assert(result == 0, uint32_t(result), " Couldn't find a variable in sound file. ");
    result = snd.readIdULong("StreamBitDepth", digitalStreamBitDepth);
    Assert(result == 0, uint32_t(result), " Couldn't find a variable in sound file. ");
    result = snd.readIdULong("StreamChannels", digitalStreamChannels);
    Assert(result == 0, uint32_t(result), " Couldn't find a variable in sound file. ");
    result = snd.readIdULong("DigitalStreamBufferSize", digitalStreamBufferSize);
    Assert(result == 0, uint32_t(result), " Couldn't find a variable in sound file. ");
    const int32_t tunes = numDMS;
    digitalMusicIds = static_cast<char**>(soundHeap->malloc(uint32_t(tunes) * uint32_t(sizeof(char*))));
    Assert(digitalMusicIds != nullptr, uint32_t(result), " Couldn't allocate digitalMusicIds. ");
    digitalMusicLoopFlags = static_cast<int32_t*>(soundHeap->malloc(uint32_t(tunes) * 4u));
    Assert(digitalMusicLoopFlags != nullptr, uint32_t(result), " Couldn't allocate digitalMusicLoopFlags. ");
    for (int32_t i = 0; i < tunes; ++i) {
      char id[16], loop[16];
      std::snprintf(id, sizeof id, "DMS%d", i);
      std::snprintf(loop, sizeof loop, "DMSLoop%d", i);
      digitalMusicIds[i] = static_cast<char*>(soundHeap->malloc(0x1e));
      result = snd.readIdString(id, digitalMusicIds[i], 0x1d);
      Assert(result == 0, uint32_t(result), " Couldn't find a variable in sound file. ");
      result = snd.readIdBoolean(loop, digitalMusicLoopFlags[i]);
      Assert(result == 0, uint32_t(result), " Couldn't find a variable in sound file. ");
    }
    snd.close();
    messagesInQueue = 0;
    messageDone = 1;
    for (RadioData*& q : queue) q = nullptr;
  }
  stream2Time = stream1Time = 0;
  stream2Active = stream1Active = 0;
  stream2File = stream1File = nullptr;
  for (int32_t& v : unknown238) v = 0;
  friendlyDoneTune = enemyDoneTune = missionTune = unknown2a4 = combatTune = contactTune = 0;
  ready = 1;
  return 0;
}

SoundBite* SoundSystem::preloadSoundBite(int32_t bite) {
  PacketFile* pak = soundDataFile;
  if (pak->seekPacket(bite) != 0) return nullptr;
  const uint32_t size = uint32_t(pak->getPacketSize());
  if (size == 0) return nullptr;
  SoundBite* b = &sounds[bite];
  if (b->biteSize == 0 || !b->biteData) {
    b->biteSize = size;
    b->biteData = static_cast<uint8_t*>(soundHeap->malloc(size));
    if (!b->biteData) return nullptr;
  }
  pak->readPacket(bite, b->biteData);
  return b;
}

uint8_t* SoundSystem::loadBettySample(int32_t sample) {
  PacketFile* pak = bettyDataFile;
  if (pak->seekPacket(sample) != 0) return nullptr;
  const uint32_t size = uint32_t(pak->getPacketSize());
  if (size != 0) {
    soundHeap->free(bettySoundBite);
    bettySoundBite = static_cast<uint8_t*>(soundHeap->malloc(size));
    if (!bettySoundBite) return nullptr;
  }
  lastBettyId = sample;
  pak->readPacket(sample, bettySoundBite);
  return bettySoundBite;
}

void SoundSystem::removeQueuedMessage(int32_t index) {
  if (index < 0 || index >= 8) return;
  RadioData* m = queue[index];
  if (!m) return;
  UserHeap* heap = m->heap;
  for (int32_t k = 0; k < 16; ++k) {
    heap->free(m->data[k]);
    m->data[k] = nullptr;
    heap->free(m->noise[k]);
    m->noise[k] = nullptr;
  }
  if (m->movie) {
    stopMovie(m->movie);
    deleteMovie(m->movie);
    m->movie = nullptr;
    m->smack = nullptr;
  }
  heap->free(m);
  if (messagesInQueue != 0) --messagesInQueue;
  for (int32_t k = index; k < 7; ++k) queue[k] = queue[k + 1];
  queue[7] = nullptr;
}

int32_t SoundSystem::checkMessage(void* pilot, uint8_t priority, uint32_t type) {
  for (RadioData* m : queue) {
    if (!m) continue;
    if (m->pilot == pilot && m->priority < priority) return 0;
    if (m->priority >= 2 && m->msgType == type) return 0;
  }
  return 1;
}

int32_t SoundSystem::queueRadioMessage(RadioData* message) {
  for (int32_t i = 7; i >= 0; --i) {
    RadioData* m = queue[i];
    if (m && message->turn == m->turn && message->msgId == m->msgId) removeQueuedMessage(i);
  }
  if (message->priority == 1) {
    removeCurrentMessage();
    for (int32_t i = 7; i >= 0; --i) {
      if (queue[i] && queue[i]->pilot == message->pilot) removeQueuedMessage(i);
    }
  }
  int32_t at = 0;
  for (; at < 8; ++at) {
    if (!queue[at]) break;
    if (message->priority < queue[at]->priority) {
      for (int32_t k = 7; k > at; --k) queue[k] = queue[k - 1];
      break;
    }
  }
  if (at == 8) return QUEUE_FULL;
  if (queue[7]) removeQueuedMessage(7);
  queue[at] = message;
  ++messagesInQueue;
  return 0;
}

void SoundSystem::purgeSoundSystem() {
  if (ready == 0) return;
  if (stream1Active != 0 && handle[STREAM1CHANNEL]) {
    gos_StopChannel(STREAM1CHANNEL);
    gos_DestroySoundResource(handle[STREAM1CHANNEL]);
    handle[STREAM1CHANNEL] = nullptr;
    unknown208 = 0;
    stream1Active = 0;
    stream1Time = 0;
    if (stream1File) {
      stream1File->close();
      freeFile(stream1File);
      stream1File = nullptr;
    }
  }
  if (stream2Active != 0 && handle[STREAM2CHANNEL]) {
    gos_StopChannel(STREAM2CHANNEL);
    gos_DestroySoundResource(handle[STREAM2CHANNEL]);
    handle[STREAM2CHANNEL] = nullptr;
    unknown20c = 0;
    stream2Active = 0;
    stream2Time = 0;
    if (stream2File) {
      stream2File->close();
      freeFile(stream2File);
      stream2File = nullptr;
    }
  }
  messagesInQueue = 0;
  messageDone = 1;
  for (int32_t i = 7; i >= 0; --i) removeQueuedMessage(i);
  if (currentMessage) removeCurrentMessage();
  for (int32_t i = 0; i < MAX_DIGITAL_SAMPLES; ++i) {
    gos_StopChannel(i);
    if (handle[i]) gos_DestroySoundResource(handle[i]);
    handle[i] = nullptr;
  }
  inCombat = inContact = friendlyDestroyed = enemyDestroyed = justInCombat = 0;
  currentMusicId = -1;
  for (Radio*& r : Radio::radioList) {
    if (r) {
      if (r->radioMessages) freePacketFile(r->radioMessages);
      r->radioMessages = nullptr;
      ::operator delete(r);
    }
    r = nullptr;
  }
  for (int32_t i = 0; i < int32_t(numSoundBites); ++i) {
    soundHeap->free(sounds[i].biteData);
    sounds[i].biteData = nullptr;
    sounds[i].biteSize = 0;
  }
  delete Radio::radioHeap;
  Radio::radioHeap = nullptr;
  if (Radio::noiseFile) freePacketFile(Radio::noiseFile);
  Radio::noiseFile = nullptr;
  Radio::currentRadio = 0;
  Radio::radioListGo = 0;
  Radio::messageInfoLoaded = 0;
  soundHeap->free(bettySoundBite);
  bettySoundBite = nullptr;
}

void SoundSystem::playStaticNoise() {
  if (useSound == 0) return;
  if (!Radio::noiseFile) {
    FullPathFileName name;
    name.init(CDsoundPath, "noise", ".pak");
    Radio::noiseFile = new PacketFile;
    if (Radio::noiseFile->open(name, READ, 50) != 0) return;
  }
  Radio::noiseFile->seekPacket(2);
  if (!noiseData) noiseData = static_cast<uint8_t*>(soundHeap->malloc(uint32_t(Radio::noiseFile->getPacketSize())));
  Radio::noiseFile->readPacket(2, noiseData);
  if (useSound == 0) return;
  if (handle[FIRE_CHANNEL]) gos_DestroySoundResource(handle[FIRE_CHANNEL]);
  gos_CreateSoundResource(&handle[FIRE_CHANNEL], reinterpret_cast<const char*>(noiseData), SOUNDRESOURCE_MEMORY, 0);
  const int32_t volume = radioVolume;
  fadeDown[FIRE_CHANNEL] = 1;
  gos_SetChannelPanning(FIRE_CHANNEL, 0.0f);
  gos_SetChannelVolume(FIRE_CHANNEL, float(volume) * VOLUME_STEP);
  gos_SetChannelLooping(FIRE_CHANNEL, true);
  gos_PlayChannel(FIRE_CHANNEL, handle[FIRE_CHANNEL]);
}

void SoundSystem::stopStaticNoise() {
  stopDigitalSample(FIRE_CHANNEL);
  soundHeap->free(noiseData);
  noiseData = nullptr;
}

namespace {
void fadeStream(SoundSystem* s, int32_t channel, float& time, void*& handle, int32_t& active) {
  double v;
  if (time < 0.0f) {
    const double t = double(shell.frameLength) + double(time);
    time = float(t);
    if (!x87Below(t, 0.0)) {  // 0x73992a, 0x739ac8
      time = 0.0f;
      gos_StopChannel(channel);
      if (handle) gos_DestroySoundResource(handle);
      handle = nullptr;
      active = 0;
      return;
    }
    v = std::fabs(t) / double(s->streamFadeDownTime) * double(s->musicVolume);
  } else if (time > 0.0f) {
    const double t = double(time) - double(shell.frameLength);
    time = float(t);
    if (!(t > 0.0)) {
      time = 0.0f;
      gos_SetChannelVolume(channel, float(double(s->musicVolume) * double(VOLUME_STEP)));
      return;
    }
    v = (double(s->streamFadeDownTime) - std::fabs(t)) / double(s->streamFadeDownTime) * double(s->musicVolume);
  } else {
    return;
  }
  if (x87Below(v, 0.0)) v = 0.0;  // 0x73997f
  if (v > 128.0) v = 128.0;
  const int32_t byte = crt_ftol(v) & 0xff;
  gos_SetChannelVolume(channel, float(double(byte) * double(VOLUME_STEP)));
}
}

void SoundSystem::update() {
  if (useSound == 0 || useMusic == 0) return;
  for (int32_t& u : channelInUse) u = 0;
  UserHeap* logHeap = soundGame.logisticsHeap ? soundGame.logisticsHeap() : nullptr;
  if (logHeap) {
    const gosEnum_ChannelStatus status = gos_GetChannelStatus(RADIO_CHANNEL);
    if (pilotLogisticsSpeechPtr && status != CHANNEL_PLAYING) {
      if (handle[RADIO_CHANNEL]) gos_DestroySoundResource(handle[RADIO_CHANNEL]);
      handle[RADIO_CHANNEL] = nullptr;
      logHeap->free(pilotLogisticsSpeechPtr);
      pilotLogisticsSpeechPtr = nullptr;
    }
  }
  if (useSound != 0) {
    RadioData* m = currentMessage;
    if (m && gos_GetChannelStatus(RADIO_CHANNEL) != CHANNEL_PLAYING) {
      if (messageDone != 0) {
        removeCurrentMessage();
      } else {
        auto playWords = [&](uint8_t* words) {
          if (handle[RADIO_CHANNEL]) gos_DestroySoundResource(handle[RADIO_CHANNEL]);
          gos_CreateSoundResource(&handle[RADIO_CHANNEL], reinterpret_cast<const char*>(words),
                                  SOUNDRESOURCE_MEMORY, 0);
          gos_SetChannelVolume(RADIO_CHANNEL, float(radioVolume) * VOLUME_STEP);
          gos_PlayChannel(RADIO_CHANNEL, handle[RADIO_CHANNEL]);
          ++currentFragment;
        };
        if (playingNoise == 0 && m->noise[currentFragment]) {
          if (handle[RADIO_CHANNEL]) gos_DestroySoundResource(handle[RADIO_CHANNEL]);
          gos_CreateSoundResource(&handle[RADIO_CHANNEL], reinterpret_cast<const char*>(m->noise[currentFragment]),
                                  SOUNDRESOURCE_MEMORY, 0);
          gos_SetChannelVolume(RADIO_CHANNEL, float(radioVolume) * VOLUME_STEP);
          gos_PlayChannel(RADIO_CHANNEL, handle[RADIO_CHANNEL]);
          playingNoise = 1;
        } else {
          playingNoise = 0;
          if (m->data[currentFragment]) {
            playWords(m->data[currentFragment]);
          } else {
            messageDone = 1;
            ++currentFragment;
          }
        }
      }
    }
    if (useSound != 0 && messagesInQueue != 0 && messageDone != 0) {
      currentFragment = 0;
      moveFromQueueToPlaying();
      // FIX (A): docs/fixes.md (SoundSystem::update).
      if (currentMessage) {
        if (soundGame.tacticalMap && soundGame.tacticalMap() && soundGame.tacticalMapShowing &&
            soundGame.tacticalMapShowing() && currentMessage->movie && soundGame.setStar)
          soundGame.setStar(currentMessage->pilot);
        if (handle[RADIO_CHANNEL]) gos_DestroySoundResource(handle[RADIO_CHANNEL]);
        handle[RADIO_CHANNEL] = nullptr;
        uint8_t* first = currentMessage->noise[currentFragment];
        // FIX (A): docs/fixes.md (SoundSystem::update).
        if (first) {
          gos_CreateSoundResource(&handle[RADIO_CHANNEL], reinterpret_cast<const char*>(first), SOUNDRESOURCE_MEMORY,
                                  0);
          playingNoise = 1;
        } else {
          playingNoise = 0;
        }
        gos_PlayChannel(RADIO_CHANNEL, handle[RADIO_CHANNEL]);
        messageDone = 0;
        void* movie = currentMessage->movie;
        if (movie && currentMessage->smack && soundGame.tacticalMapShowing && soundGame.tacticalMapShowing() &&
            soundGame.startMessageMovie)
          soundGame.startMessageMovie(movie, currentMessage->smack);
      }
    }
  }
  if (useMusic != 0) {
    if (stream1Active != 0 || stream2Active != 0) {
      if (stream1Active != 0)
        fadeStream(this, STREAM1CHANNEL, stream1Time, handle[STREAM1CHANNEL], stream1Active);
      if (stream2Active != 0)
        fadeStream(this, STREAM2CHANNEL, stream2Time, handle[STREAM2CHANNEL], stream2Active);
      auto ended = [&](int32_t channel, void*& h, float& time, int32_t& active) {
        if (active != 0 && h && gos_GetChannelStatus(channel) == CHANNEL_STOPPED) {
          gos_DestroySoundResource(h);
          h = nullptr;
          time = 0.0f;
          active = 0;
          friendlyDoneTune = ambientTune = ablTune = enemyDoneTune = missionTune = unknown2a4 = combatTune =
              contactTune = 0;
          currentMusicId = -1;
        }
      };
      ended(STREAM1CHANNEL, handle[STREAM1CHANNEL], stream1Time, stream1Active);
      ended(STREAM2CHANNEL, handle[STREAM2CHANNEL], stream2Time, stream2Active);
    }
  }
  if (events.scenario) {
    if (startMusic == 0) {
      if (soundGame.checkAnyoneInCombat) soundGame.checkAnyoneInCombat();
      const int32_t enemyDone = enemyDoneTune;
      if (enemyDone != 0 && enemyDestroyed != 0) enemyDestroyed = 0;
      const int32_t friendlyDone = friendlyDoneTune;
      if (friendlyDone != 0 && friendlyDestroyed != 0) friendlyDestroyed = 0;
      auto only = [&](int32_t& flag) {
        friendlyDoneTune = ambientTune = ablTune = enemyDoneTune = missionTune = unknown2a4 = combatTune =
            contactTune = 0;
        flag = 1;
      };
      auto ambient = [&]() {
        if (playDigitalMusic(21, true) == 0) only(ambientTune);
      };
      auto contact = [&]() {
        if (playDigitalMusic(uint8_t(RandomNumber(3) + 5), false) == 0) {
          only(contactTune);
          inContact = 0;
        }
      };
      auto combat = [&]() {
        if (playDigitalMusic(uint8_t(RandomNumber(6) + 14), true) == 0) only(combatTune);
      };
      if (currentMusicId == -1) {
        if (inCombat != 0)
          combat();
        else if (inContact != 0)
          contact();
        else
          ambient();
      } else if (ablTune == 0) {
        if (enemyDestroyed != 0 && enemyDone == 0 && friendlyDone == 0) {
          if (playDigitalMusic(12, false) == 0) {
            only(enemyDoneTune);
            enemyDestroyed = 0;
          }
        } else if (friendlyDestroyed != 0 && friendlyDone == 0 && enemyDone == 0) {
          if (playDigitalMusic(13, false) == 0) {
            only(friendlyDoneTune);
            friendlyDestroyed = 0;
          }
        } else if (inCombat == 0) {
          if (combatTune != 0) {
            if (InDemo != 0)
              ambient();
            else
              contact();
          }
        } else if (combatTune == 0 && enemyDone == 0 && friendlyDone == 0) {
          combat();
        }
      }
    }
    if (events.scenario && somethingOnFire != 0) {
      somethingOnFire = 0;
      if (gos_GetChannelStatus(FIRE_CHANNEL) != CHANNEL_PLAYING) {
        SoundBite* fire = &sounds[22];
        if (!fire->biteData && !(fire = preloadSoundBite(22))) return;
        const uint8_t volume = sfxVolume;
        if (handle[FIRE_CHANNEL]) gos_DestroySoundResource(handle[FIRE_CHANNEL]);
        gos_CreateSoundResource(&handle[FIRE_CHANNEL], reinterpret_cast<const char*>(fire->biteData),
                                SOUNDRESOURCE_MEMORY, 0);
        gos_SetChannelLooping(FIRE_CHANNEL, true);
        gos_SetChannelPanning(FIRE_CHANNEL, 0.0f);
        gos_SetChannelVolume(FIRE_CHANNEL, float(volume) * VOLUME_STEP);
        channelSampleId[FIRE_CHANNEL] = 22;
        gos_PlayChannel(FIRE_CHANNEL, handle[FIRE_CHANNEL]);
      }
      goto ambientDistance;
    }
  }
  if (gos_GetChannelStatus(FIRE_CHANNEL) == CHANNEL_PLAYING) stopDigitalSample(FIRE_CHANNEL);
ambientDistance:
  if (events.scenario) {
    float eyeX = 0.0f, eyeY = 0.0f;
    // FIX (A): docs/fixes.md (SoundSystem::update).
    const bool eye = soundGame.eyePosition && soundGame.eyePosition(&eyeX, &eyeY);
    for (int32_t i = 11; i < 14; ++i) {
      if (gos_GetChannelStatus(i) != CHANNEL_PLAYING || !eye) continue;
      const double dx = double(channelPosition[i].x) - double(eyeX);
      const double dy = double(channelPosition[i].y) - double(eyeY);
      const double far = double(maxSoundDistance) * double(maxSoundDistance);
      if (x87BelowOrEqual(far, dy * dy + dx * dx)) stopDigitalSample(uint32_t(i));  // 0x73a0fc
    }
  }
  for (int32_t i = 0; i < MAX_DIGITAL_SAMPLES; ++i) {
    if (gos_GetChannelStatus(i) == CHANNEL_PLAYING) {
      if (fadeDown[i] != 0) {
        float v = gos_GetChannelVolume(i);
        if (x87BelowOrEqual(v, 0.015625)) v = 0.015625f;  // 0x73a144
        gos_SetChannelVolume(i, v - 0.015625f);
        if (x87Equal(gos_GetChannelVolume(i), 0.0)) {  // 0x73a172
          fadeDown[i] = 0;
          gos_StopChannel(i);
          if (handle[i]) gos_DestroySoundResource(handle[i]);
          handle[i] = nullptr;
        }
      }
    } else {
      fadeDown[i] = 0;
      channelSampleId[i] = -1;
    }
  }
}

int32_t openWaveFile(File* f, uint32_t& bits, uint32_t& channels, uint32_t& rate, uint32_t& size) {
  if (uint32_t(f->readLong()) != 0x46464952) return 0;
  f->readLong();
  if (uint32_t(f->readLong()) != 0x45564157) return 0;
  while (uint32_t(f->readLong()) != 0x20746d66) {
    const uint32_t n = uint32_t(f->readLong());
    f->seek(int32_t((n + 1) & ~1u), 1);
  }
  const int32_t length = f->readLong();
  const int32_t at = int32_t(f->logicalPosition);
  const uint32_t tag = uint32_t(f->readLong());
  if (int16_t(tag) != 1) return 0;
  channels = tag >> 16;
  rate = uint32_t(f->readLong());
  f->readLong();
  const uint32_t align = uint32_t(f->readLong());
  bits = align >> 16;
  f->seek(at + length, 0);
  while (uint32_t(f->readLong()) != 0x61746164) {
    const uint32_t n = uint32_t(f->readLong());
    f->seek(int32_t((n + 1) & ~1u), 1);
  }
  const uint32_t n = uint32_t(f->readLong());
  size = n & ~((channels * (align >> 16) >> 3) - 1);
  return 1;
}

int32_t SoundSystem::playDigitalMusic(int32_t tune, bool loop) {
  if (useMusic == 0 || tune < 0 || tune >= numDMS) return 0;
  char** ids = digitalMusicIds;
  if (std::strncmp(ids[tune], "NONE", 4) == 0) return 0;
  if (tune < 5) missionTune = 1;
  // FIX (bug): docs/fixes.md (SoundSystem::playDigitalMusic).
  const int32_t playing = mcfix::bugFixes() && events.CurPlanet == 1 ? tune + 25 : tune;
  if (playing == currentMusicId) return MUSIC_REFUSED;
  if (!x87Equal(stream1Time, 0.0) && !x87Equal(stream2Time, 0.0)) return MUSIC_REFUSED;  // 0x73a35e, 0x73a371
  if (useSound == 0) return 0;
  if (events.CurPlanet == 1) tune += 25;
  // FIX (A): docs/fixes.md (SoundSystem::playDigitalMusic).
  if (tune >= numDMS) return 0;
  int32_t channel;
  if (stream1Active == 0) {
    channel = STREAM1CHANNEL;
  } else {
    if (stream2Active != 0) return MUSIC_REFUSED;
    channel = STREAM2CHANNEL;
  }
  FullPathFileName name;
  name.init(soundPath, ids[tune], ".wav");
  if (fileExists(name) == 0) return 0;
  if (channel == STREAM1CHANNEL) {
    if (handle[STREAM1CHANNEL]) gos_DestroySoundResource(handle[STREAM1CHANNEL]);
    gos_CreateSoundResource(&handle[STREAM1CHANNEL], name, SOUNDRESOURCE_STREAM, 0);
    if (stream2Active != 0) stream2Time = -streamFadeDownTime;
    stream1Time = streamFadeDownTime;
    stream1Active = 1;
  } else {
    if (handle[STREAM2CHANNEL]) gos_DestroySoundResource(handle[STREAM2CHANNEL]);
    gos_CreateSoundResource(&handle[STREAM2CHANNEL], name, SOUNDRESOURCE_STREAM, 0);
    stream1Time = -streamFadeDownTime;
    stream2Time = streamFadeDownTime;
    stream2Active = 1;
  }
  gos_SetChannelVolume(channel, 0.0f);
  gos_SetChannelPanning(channel, 0.0f);
  gos_SetChannelLooping(channel, loop);
  gos_PlayChannel(channel, handle[channel]);
  currentMusicId = tune;
  return 0;
}

int32_t SoundSystem::playBettySample(uint32_t sample) {
  if (useSound == 0 || sample >= 0x26) return -1;
  uint8_t* wave = loadBettySample(int32_t(sample));
  if (!wave || WaveDataOK(wave) == 0) return -1;
  if (handle[BETTY_CHANNEL]) gos_DestroySoundResource(handle[BETTY_CHANNEL]);
  gos_CreateSoundResource(&handle[BETTY_CHANNEL], reinterpret_cast<const char*>(wave), SOUNDRESOURCE_MEMORY, 0);
  const uint8_t volume = radioVolume;
  fadeDown[BETTY_CHANNEL] = 0;
  gos_SetChannelPanning(BETTY_CHANNEL, 0.0f);
  gos_SetChannelVolume(BETTY_CHANNEL, float(volume) * VOLUME_STEP);
  channelSampleId[BETTY_CHANNEL] = int32_t(sample);
  gos_PlayChannel(BETTY_CHANNEL, handle[BETTY_CHANNEL]);
  return BETTY_CHANNEL;
}

int32_t SoundSystem::isPlayingSample(int32_t bite) {
  for (int32_t id : channelSampleId) {
    if (id == bite) return 1;
  }
  return 0;
}

int32_t SoundSystem::isChannelPlaying(int32_t channel) {
  if (channel < 0 || channel > 16) return 0;
  return gos_GetChannelStatus(channel) == CHANNEL_PLAYING ? 1 : 0;
}

int32_t SoundSystem::playDigitalSample(uint32_t bite, uint32_t, void* object, int32_t ambient, int32_t farther) {
  ++samplesAsked;  // MC1-415: docs/testing.md
  if (useSound == 0 || isPlayingSample(int32_t(bite)) != 0 || bite >= numSoundBites) return -1;
  float eyeX = 0.0f, eyeY = 0.0f;
  if (events.scenario && soundGame.eyePosition) soundGame.eyePosition(&eyeX, &eyeY);
  float x, y;
  if (!object || ambient != 0) {
    x = eyeX;
    y = eyeY;
  } else {
    x = 0.0f;
    y = 0.0f;
    if (soundGame.objectPosition) soundGame.objectPosition(object, &x, &y);
  }
  const float dx = float(double(x) - double(eyeX));
  const double dyWide = double(y) - double(eyeY);
  const float dy = float(dyWide);
  const double distance = dyWide * double(dy) + double(dx) * double(dx);
  const double range = double(farther != 0 ? 15 : 1) * double(maxSoundDistance);
  if (distance > range * range) return -1;
  SoundBite* b = &sounds[bite];
  if (!b->biteData) {
    b = preloadSoundBite(int32_t(bite));
    if (!b || !b->biteData) return -1;
  }
  int32_t channel;
  if (ambient == 0) {
    for (channel = 1; channel < 10; ++channel) {
      if (gos_GetChannelStatus(channel) != CHANNEL_PLAYING && channelInUse[channel] == 0) break;
    }
    if (channel >= 10) return -1;
  } else {
    for (channel = 11; channel < 14; ++channel) {
      if (gos_GetChannelStatus(channel) != CHANNEL_PLAYING && channelInUse[channel] == 0) break;
      if (uint32_t(channelSampleId[channel]) == bite) return -1;
    }
    if (channel >= 14) return -1;
  }
  channelInUse[channel] = 1;
  int32_t pan = 0x40;
  channelPosition[channel] = {x, y, 0.0f};
  fadeDown[channel] = 0;
  if (!x87Equal(eyeX, x) || !x87Equal(eyeY, y)) {  // 0x73a8ce, 0x73a8db
    const float s = float(crtSin(0.7853981633955001));
    const float c = float(crtCos(0.7853981633955001));
    const vector_3d axisX = UnitX * c + UnitY * s;
    const vector_3d axisY = UnitY * c - UnitX * s;
    (void)axisX;
    vector_3d forward{-axisY.x, -axisY.y, -axisY.z};
    vector_3d toSound{dx, dy, 0.0f};
    const float fx = forward.x, fy = forward.y;
    normalize(forward);
    normalize(toSound);
    double angle = crt_acos(forward | toSound) * 57.2957795132;
    if (!(double(fx) * double(dy) - double(fy) * double(dx) > 0.0)) angle = -angle;
    if (x87Below(angle, 0.0)) {  // 0x73aa9b
      angle = x87Below(angle, -90.0) ? angle + 180.0 : std::fabs(angle);  // 0x73aaa8
      pan = 0x40 - int16_t(crt_ftol(std::floor(angle * 0.011111111111111112 * 64.0)));
    } else {
      if (angle > 90.0) angle = 180.0 - angle;
      pan = 0x40 + int16_t(crt_ftol(std::floor(angle * 0.011111111111111112 * 64.0)));
    }
  }
  gos_SetChannelPanning(channel, float((double(pan) - 64.0) * double(VOLUME_STEP)));
  gos_SetChannelVolume(channel, float(double(sfxVolume) * double(VOLUME_STEP) * double(b->volume)));
  channelSampleId[channel] = int32_t(bite);
  if (handle[channel]) gos_DestroySoundResource(handle[channel]);
  uint8_t* wave = sounds[bite].biteData;
  if (wave && WaveDataOK(wave) != 0) {
    gos_CreateSoundResource(&handle[channel], reinterpret_cast<const char*>(wave), SOUNDRESOURCE_MEMORY, 0);
    gos_PlayChannel(channel, handle[channel]);
  }
  return channel;
}

void SoundSystem::stopDigitalSample(uint32_t channel) {
  if (useSound == 0) return;
  if (gos_GetChannelStatus(int32_t(channel)) == CHANNEL_PLAYING) {
    fadeDown[channel] = 1;
    channelSampleId[channel] = -1;
  }
}

void SoundSystem::stopDigitalMusic() {
  if (useSound == 0) return;
  gos_StopChannel(STREAM1CHANNEL);
  if (handle[STREAM1CHANNEL]) gos_DestroySoundResource(handle[STREAM1CHANNEL]);
  handle[STREAM1CHANNEL] = nullptr;
  stream1Active = 0;
  stream1Time = 0;
  gos_StopChannel(STREAM2CHANNEL);
  if (handle[STREAM2CHANNEL]) gos_DestroySoundResource(handle[STREAM2CHANNEL]);
  handle[STREAM2CHANNEL] = nullptr;
  stream2Active = 0;
  stream2Time = 0;
  currentMusicId = -1;
}

// FIX (A): docs/fixes.md (SoundSystem::playCDMusic).
int32_t SoundSystem::playCDMusic(uint32_t) {
  if (useSound == 0) return 0;
  return 266;
}

// FIX (A): docs/fixes.md (SoundSystem::stopCDMusic).
void SoundSystem::stopCDMusic() {}

int32_t SoundSystem::playPilotSpeech(const char* pakName, int32_t packet) {
  UserHeap* logHeap = soundGame.logisticsHeap ? soundGame.logisticsHeap() : nullptr;
  if (!logHeap || pilotLogisticsSpeechPtr) return 0;
  FullPathFileName name;
  name.init(CDsoundPath, pakName, ".pak");
  PacketFile pak;
  int32_t result = pak.open(name, READ, 50);
  if (result != 0) return result;
  result = pak.seekPacket(packet);
  if (result != 0) return result;
  pilotLogisticsSpeechPtr = static_cast<uint8_t*>(logHeap->malloc(uint32_t(pak.getPacketSize())));
  if (!pilotLogisticsSpeechPtr) return 1;
  if (handle[RADIO_CHANNEL]) gos_DestroySoundResource(handle[RADIO_CHANNEL]);
  handle[RADIO_CHANNEL] = nullptr;
  pak.readPacket(packet, pilotLogisticsSpeechPtr);
  gos_CreateSoundResource(&handle[RADIO_CHANNEL], reinterpret_cast<const char*>(pilotLogisticsSpeechPtr),
                          SOUNDRESOURCE_MEMORY, 0);
  fadeDown[RADIO_CHANNEL] = 0;
  gos_SetChannelPanning(RADIO_CHANNEL, 0.0f);
  gos_SetChannelVolume(RADIO_CHANNEL, float(radioVolume) * VOLUME_STEP);
  gos_PlayChannel(RADIO_CHANNEL, handle[RADIO_CHANNEL]);
  currentPilotSpeech = packet;
  pak.close();
  return 0;
}

void SoundSystem::playABLDigitalMusic(int32_t tune) {
  if (ablTune != 0 || tune < 0 || tune >= numDMS) return;
  if (playDigitalMusic(tune, false) == 0) {
    friendlyDoneTune = ambientTune = enemyDoneTune = missionTune = unknown2a4 = combatTune = contactTune = 0;
    ablTune = 1;
  }
}

void SoundSystem::stopABLMusic() { stopDigitalMusic(); }

void SoundSystem::moveFromQueueToPlaying() {
  removeCurrentMessage();
  currentMessage = queue[0];
  for (int32_t k = 0; k < 7; ++k) queue[k] = queue[k + 1];
  queue[7] = nullptr;
  if (messagesInQueue != 0) --messagesInQueue;
}

void SoundSystem::removeCurrentMessage() {
  RadioData* m = currentMessage;
  if (m) {
    UserHeap* heap = m->heap;
    for (int32_t k = 0; k < 16; ++k) {
      heap->free(m->data[k]);
      m->data[k] = nullptr;
      heap->free(m->noise[k]);
      m->noise[k] = nullptr;
    }
    if (m->movie) {
      stopMovie(m->movie);
      if (soundGame.tacticalMap && soundGame.tacticalMap() && soundGame.setStar) soundGame.setStar(nullptr);
      deleteMovie(m->movie);
      m->movie = nullptr;
      m->smack = nullptr;
    }
    heap->free(m);
    currentMessage = nullptr;
  }
  if (handle[RADIO_CHANNEL]) gos_DestroySoundResource(handle[RADIO_CHANNEL]);
  handle[RADIO_CHANNEL] = nullptr;
  gos_StopChannel(RADIO_CHANNEL);
  messageDone = 1;
}
