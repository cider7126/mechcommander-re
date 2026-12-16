#pragma once
// The original's G:\mcx\Sound\Soundsys.cpp.
#include <cstdint>

#include "Lib/cvmath.h"

class PacketFile;
class UserHeap;
class File;
struct RadioData;

// SoundBite (0x18 bytes).
struct SoundBite {
  uint32_t priority = 0;    // +0x00
  uint32_t cache = 0;       // +0x04
  uint32_t soundId = 0;     // +0x08
  uint32_t biteSize = 0;    // +0x0c
  uint8_t* biteData = nullptr;  // +0x10
  float volume = 0;         // +0x14
};

constexpr int32_t RADIO_CHANNEL = 0, BETTY_CHANNEL = 14, FIRE_CHANNEL = 15, STREAM1CHANNEL = 16,
                  STREAM2CHANNEL = 17, MAX_DIGITAL_SAMPLES = 16;

class SoundSystem {
 public:
  static inline uint32_t samplesAsked = 0;  // MC1-415: docs/testing.md (states)

 public:
  // MCX.EXE 2.99.7.2601 @ 0x00738200 ??0SoundSystem@@QAE@XZ (SoundSystem::SoundSystem): nothing set.
  SoundSystem() = default;
  // MCX.EXE 2.99.7.2601 @ 0x00738240 ??1SoundSystem@@QAE@XZ (SoundSystem::~SoundSystem): destroy's body, a copy.
  ~SoundSystem() { destroy(); }
  // MCX.EXE 2.99.7.2601 @ 0x00738250 ?init@SoundSystem@@QAEXXZ (SoundSystem::init): the renderer installed with 18
  void init();
  // MCX.EXE 2.99.7.2601 @ 0x00738420 ?destroy@SoundSystem@@QAEXXZ (SoundSystem::destroy)
  void destroy();
  // MCX.EXE 2.99.7.2601 @ 0x00738510 ?startSmackerSound@SoundSystem@@QAEXXZ. Empty; never called; preserved.
  void startSmackerSound() {}
  // MCX.EXE 2.99.7.2601 @ 0x00738520 ?init@SoundSystem@@QAEJPAD@Z (SoundSystem::init): `name`.snd read (sound.snd).
  int32_t init(const char* name);
  // MCX.EXE 2.99.7.2601 @ 0x00738dc0 ?dumpCachedSamples@SoundSystem@@IAEJKJ@Z. Never called; preserved.
  int32_t dumpCachedSamples(uint32_t, int32_t) { return int32_t(0xabba0008); }
  // MCX.EXE 2.99.7.2601 @ 0x00738dd0 ?preloadSoundBite@SoundSystem@@IAEPAUSoundBite@@J@Z
  SoundBite* preloadSoundBite(int32_t bite);
  // MCX.EXE 2.99.7.2601 @ 0x00738e50 ?loadBettySample@SoundSystem@@IAEPAEJ@Z
  uint8_t* loadBettySample(int32_t sample);
  // MCX.EXE 2.99.7.2601 @ 0x00738ee0 ?removeQueuedMessage@SoundSystem@@IAEXJ@Z
  void removeQueuedMessage(int32_t index);
  // MCX.EXE 2.99.7.2601 @ 0x00738fe0 ?checkMessage@SoundSystem@@QAEHPAVMechWarrior@@EK@Z
  int32_t checkMessage(void* pilot, uint8_t priority, uint32_t type);
  // MCX.EXE 2.99.7.2601 @ 0x00739040 ?queueRadioMessage@SoundSystem@@QAEJPAURadioData@@@Z
  int32_t queueRadioMessage(RadioData* message);
  // MCX.EXE 2.99.7.2601 @ 0x00739160 ?purgeSoundSystem@SoundSystem@@QAEXXZ (SoundSystem::purgeSoundSystem)
  void purgeSoundSystem();
  // MCX.EXE 2.99.7.2601 @ 0x00739390 ?playStaticNoise@SoundSystem@@QAEXXZ (SoundSystem::playStaticNoise)
  void playStaticNoise();
  // MCX.EXE 2.99.7.2601 @ 0x00739500 ?stopStaticNoise@SoundSystem@@QAEXXZ (SoundSystem::stopStaticNoise)
  void stopStaticNoise();
  // MCX.EXE 2.99.7.2601 @ 0x00739530 ?update@SoundSystem@@QAEXXZ (SoundSystem::update)
  void update();
  // MCX.EXE 2.99.7.2601 @ 0x0073a2e0 ?playDigitalMusic@SoundSystem@@QAEJJ_N@Z (SoundSystem::playDigitalMusic)
  int32_t playDigitalMusic(int32_t tune, bool loop);
  // MCX.EXE 2.99.7.2601 @ 0x0073a5d0 ?playBettySample@SoundSystem@@QAEJK@Z (SoundSystem::playBettySample)
  int32_t playBettySample(uint32_t sample);
  // MCX.EXE 2.99.7.2601 @ 0x0073a690 ?isPlayingSample@SoundSystem@@QAEHJ@Z (SoundSystem::isPlayingSample)
  int32_t isPlayingSample(int32_t bite);
  // MCX.EXE 2.99.7.2601 @ 0x0073a6c0 ?isChannelPlaying@SoundSystem@@QAEHJ@Z (SoundSystem::isChannelPlaying)
  int32_t isChannelPlaying(int32_t channel);
  // MCX.EXE 2.99.7.2601 @ 0x0073a6f0 ?playDigitalSample@SoundSystem@@QAEJKKPAVGameObject@@HH@Z
  int32_t playDigitalSample(uint32_t bite, uint32_t unused, void* object, int32_t ambient, int32_t farther);
  // MCX.EXE 2.99.7.2601 @ 0x0073abc0 ?playMidiMusic@SoundSystem@@QAEJKKK@Z. Never called; preserved.
  int32_t playMidiMusic(uint32_t, uint32_t, uint32_t) { return 0; }
  // MCX.EXE 2.99.7.2601 @ 0x0073abd0 ?stopDigitalSample@SoundSystem@@QAEXK@Z: faded out (update), if playing.
  void stopDigitalSample(uint32_t channel);
  // MCX.EXE 2.99.7.2601 @ 0x0073ac10 ?stopDigitalMusic@SoundSystem@@QAEXXZ (SoundSystem::stopDigitalMusic)
  void stopDigitalMusic();
  // MCX.EXE 2.99.7.2601 @ 0x0073ac80 ?stopMidiMusic@SoundSystem@@QAEXXZ. Empty; never called; preserved.
  void stopMidiMusic() {}
  // MCX.EXE 2.99.7.2601 @ 0x0073ac90 ?setDigitalMasterVolume@SoundSystem@@QAEXE@Z. Empty; never called; preserved.
  void setDigitalMasterVolume(uint8_t) {}
  // MCX.EXE 2.99.7.2601 @ 0x0073aca0 ?setMidiMasterVolume@SoundSystem@@QAEXE@Z. Empty; never called; preserved.
  void setMidiMasterVolume(uint8_t) {}
  // MCX.EXE 2.99.7.2601 @ 0x0073acb0 ?getDigitalMasterVolume@SoundSystem@@QAEJXZ. 0; never called; preserved.
  int32_t getDigitalMasterVolume() { return 0; }
  // MCX.EXE 2.99.7.2601 @ 0x0073acc0 ?getMidiMasterVolume@SoundSystem@@QAEJXZ. 0; never called; preserved.
  int32_t getMidiMasterVolume() { return 0; }
  // MCX.EXE 2.99.7.2601 @ 0x0073acd0 ?playCDMusic@SoundSystem@@QAEJK@Z (SoundSystem::playCDMusic). Never called;
  // preserved. FIX (A): see docs/fixes.md (SoundSystem::playCDMusic).
  int32_t playCDMusic(uint32_t track);
  // MCX.EXE 2.99.7.2601 @ 0x0073adc0 ?playPilotSpeech@SoundSystem@@QAEJPADJ@Z (SoundSystem::playPilotSpeech)
  int32_t playPilotSpeech(const char* pakName, int32_t packet);
  // MCX.EXE 2.99.7.2601 @ 0x0073af40 ?stopCDMusic@SoundSystem@@QAEXXZ. Never called; preserved.
  void stopCDMusic();
  // MCX.EXE 2.99.7.2601 @ 0x0073af60 ?playABLDigitalMusic@SoundSystem@@QAEXJ@Z (SoundSystem::playABLDigitalMusic)
  void playABLDigitalMusic(int32_t tune);
  // MCX.EXE 2.99.7.2601 @ 0x0073afd0 ?stopABLMusic@SoundSystem@@QAEXXZ (SoundSystem::stopABLMusic)
  void stopABLMusic();
  // MCX.EXE 2.99.7.2601 @ 0x0073afe0 ?playABLSFX@SoundSystem@@QAEXJ@Z (SoundSystem::playABLSFX)
  void playABLSFX(int32_t bite) { playDigitalSample(uint32_t(bite), 1, nullptr, 0, 0); }
  // MCX.EXE 2.99.7.2601 @ 0x0073b000 ?playABLVideo@SoundSystem@@QAEXJ@Z. Empty; preserved.
  void playABLVideo(int32_t) {}
  // MCX.EXE 2.99.7.2601 @ 0x0073b010 ?moveFromQueueToPlaying@SoundSystem@@QAEXXZ
  void moveFromQueueToPlaying();
  // MCX.EXE 2.99.7.2601 @ 0x0073b060 ?removeCurrentMessage@SoundSystem@@QAEXXZ
  void removeCurrentMessage();

  int32_t unknown00[4] = {};          // +0x000
  int32_t ready = 0;                  // +0x010
  uint32_t sampleRate = 0;            // +0x014
  uint32_t bitDepth = 0;              // +0x018
  uint32_t numChannels = 0;           // +0x01c
  UserHeap* soundHeap = nullptr;      // +0x020
  void* handle[18] = {};              // +0x024
  int32_t channelSampleId[16] = {};   // +0x06c
  int32_t channelInUse[16] = {};      // +0x0ac
  vector_3d channelPosition[16] = {}; // +0x0ec
  int32_t fadeDown[16] = {};          // +0x1ac
  uint32_t numSoundBites = 0;         // +0x1ec
  SoundBite* sounds = nullptr;        // +0x1f0
  uint8_t* bettySoundBite = nullptr;  // +0x1f4
  float maxSoundDistance = 0;         // +0x1f8
  PacketFile* soundDataFile = nullptr;   // +0x1fc
  PacketFile* bettyDataFile = nullptr;   // +0x200
  uint32_t cdDevice = 0;              // +0x204
  int32_t unknown208 = 0;             // +0x208
  int32_t unknown20c = 0;             // +0x20c
  int32_t stream1Active = 0;          // +0x210
  int32_t stream2Active = 0;          // +0x214
  int32_t unknown218[2] = {};         // +0x218
  File* stream1File = nullptr;        // +0x220
  File* stream2File = nullptr;        // +0x224
  char** digitalMusicIds = nullptr;   // +0x228
  int32_t* digitalMusicLoopFlags = nullptr;  // +0x22c
  int32_t numDMS = 0;                 // +0x230
  uint32_t digitalStreamBufferSize = 0;  // +0x234
  int32_t unknown238[4] = {};         // +0x238
  uint32_t digitalStreamBitDepth = 0; // +0x248
  uint32_t digitalStreamChannels = 0; // +0x24c
  uint32_t streamSampleRate = 0;      // +0x250
  float streamFadeDownTime = 0;       // +0x254
  float stream1Time = 0;              // +0x258
  float stream2Time = 0;              // +0x25c
  int32_t currentMusicId = -1;        // +0x260
  RadioData* currentMessage = nullptr;  // +0x264
  int32_t messagesInQueue = 0;        // +0x268
  RadioData* queue[8] = {};           // +0x26c
  int32_t currentFragment = 0;        // +0x28c
  int32_t playingNoise = 0;           // +0x290
  int32_t messageDone = 0;            // +0x294
  uint8_t sfxVolume = 0x7f;           // +0x298
  uint8_t radioVolume = 0x7f;         // +0x299
  uint8_t musicVolume = 0x7f;         // +0x29a
  int32_t contactTune = 0;            // +0x29c
  int32_t combatTune = 0;             // +0x2a0
  int32_t unknown2a4 = 0;             // +0x2a4
  int32_t missionTune = 0;            // +0x2a8
  int32_t enemyDoneTune = 0;          // +0x2ac
  int32_t friendlyDoneTune = 0;       // +0x2b0
  int32_t ablTune = 0;                // +0x2b4
  int32_t ambientTune = 0;            // +0x2b8
};

struct SoundGame {
  void (*checkAnyoneInCombat)() = nullptr;      // Scenario::checkAnyoneInCombat (0x00738150)
  bool (*eyePosition)(float* x, float* y) = nullptr;  // eye (0x007f0918): +0xbc, +0xc0
  void (*objectPosition)(void* object, float* x, float* y) = nullptr;  // vtable +0x6c
  UserHeap* (*logisticsHeap)() = nullptr;       // globalLogPtr (0x00808634), heap +0x23c
  bool (*tacticalMap)() = nullptr;
  bool (*tacticalMapShowing)() = nullptr;       // vtable +0x10c, +0x7c4
  void (*setStar)(void* pilot) = nullptr;       // VideoWindow::SetStar; the map's video window +0x744
  bool (*startMessageMovie)(void* window, void* smack) = nullptr;
  void (*stopMessageMovie)(void* window) = nullptr;    // vtable +0x134
  void (*deleteMessageMovie)(void* window) = nullptr;
};
extern SoundGame soundGame;

extern SoundSystem* soundSystem;      // 0x00809454
extern int32_t useSound;              // 0x007a5460
extern int32_t useMusic;              // 0x007a2f10
extern int32_t SFXVolume;             // 0x007a5494
extern int32_t RadioVolume;           // 0x007a5490
extern int32_t MusicVolume;           // 0x007a548c
extern uint32_t soundHeapSize;        // 0x00809458
extern int32_t lastBettyId;           // 0x00809478
extern uint8_t* noiseData;            // 0x00809480
extern char CDsoundPath[80];          // 0x007a9e80
extern int32_t inCombat;              // 0x0080945c
extern int32_t inContact;             // 0x00809460
extern int32_t friendlyDestroyed;     // 0x00809464
extern int32_t enemyDestroyed;        // 0x00809468
extern int32_t justInCombat;          // 0x0080946c
extern int32_t somethingOnFire;       // 0x00809470
extern int32_t currentPilotSpeech;    // 0x00809474
extern uint8_t* pilotLogisticsSpeechPtr;  // 0x0080947c
extern int32_t startMusic;            // 0x00809410
extern int32_t InDemo;                // 0x00808798

// MCX.EXE 2.99.7.2601 @ 0x00738210 ?WaveDataOK@@YAHPAE@Z (WaveDataOK): a RIFF WAVE image.
int32_t WaveDataOK(const uint8_t* data);
// MCX.EXE 2.99.7.2601 @ 0x0073a1c0 ?openWaveFile@@YAJPAVFile@@AAK111@Z (openWaveFile). Never called; preserved.
int32_t openWaveFile(File* file, uint32_t& bits, uint32_t& channels, uint32_t& rate, uint32_t& size);
