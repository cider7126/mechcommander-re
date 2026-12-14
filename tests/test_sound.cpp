// The sound on the game's own files (docs/sound.md): SoundSystem made from sound.snd, a sound effect and a tune as
// they reach the speakers (what the DirectSound stand-in mixes, worked out here from the WAVs themselves), which tune
// the game picks, and the FIX (A) guards. No sound device: the tests call the mixer as the front end's audio thread
// would.
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <new>
#include <string>
#include <vector>

#include "GameOS/dsound.h"
#include "GameOS/soundrenderer.h"
#include "Lib/Cident.h"
#include "Lib/File.h"
#include "Lib/Heap.h"
#include "Lib/ffile.h"
#include "Sound/radio.h"
#include "Sound/soundsys.h"
#include "check.h"
#include "crt/ftol.h"
#include "crt/rand.h"
#include "fixes/fixes.h"
#include "gui/asystem.h"
#include "gui/debugstart.h"
#include "gui/events.h"
#include "mission/scenario.h"

namespace {

namespace fs = std::filesystem;

std::string install() { return std::string(MCG_GAME_DIR) + "/install"; }

// The game's folder current, its archives open, SoundSystem made from sound.snd (as userInit does); all let go after.
struct Game {
  fs::path before = fs::current_path();
  Scenario scenario;
  // An earlier test's fast files (test_iface_bounds' ART.FST) set aside: openFastFiles starts from none, as at start.
  FastFile** savedFast = fastFiles;
  int32_t savedNum = numFastFiles, savedMax = maxFastFiles;
  Game() {
    fs::current_path(install());
    fastFiles = nullptr;
    numFastFiles = maxFastFiles = 0;
    openFastFiles();
    std::strcpy(soundPath, "data\\sound\\");
    std::strcpy(CDsoundPath, "data\\sound\\");
    useSound = useMusic = 1;
    dsound::audioOut = {};
    dsound::trace = nullptr;
    soundGame = SoundGame{};
    events.scenario = nullptr;
    startMusic = 0;
    inCombat = inContact = friendlyDestroyed = enemyDestroyed = somethingOnFire = 0;
    events.CurPlanet = 0;
    InDemo = 0;
    globalSoundUninstalled = 0;
    g_SRData = SRData{};
    mcfix::options().bugFixes = false;  // the original path; the fix's tests turn it on
    soundSystem = new SoundSystem;
    soundSystem->init("sound");
  }
  ~Game() {
    mcfix::options() = mcfix::Options{};
    delete soundSystem;
    soundSystem = nullptr;
    globalSoundUninstalled = 0;
    SoundRendererUninstall();
    events.scenario = nullptr;
    FastFileFini();
    fastFiles = savedFast;
    numFastFiles = savedNum;
    maxFastFiles = savedMax;
    fs::current_path(before);
  }
};

uint32_t u32(const uint8_t* p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return v;
}

// A WAV image's format and data chunk.
struct Wave {
  dsound::WaveFormat format;
  const uint8_t* data = nullptr;
  uint32_t size = 0;
};
Wave parse(const uint8_t* riff) {
  Wave w;
  const uint8_t* p = riff + 12;
  const uint8_t* end = riff + 8 + u32(riff + 4);
  while (p < end) {
    const uint32_t n = u32(p + 4);
    if (u32(p) == 0x20746d66) std::memcpy(&w.format, p + 8, sizeof w.format);
    if (u32(p) == 0x61746164) {
      w.data = p + 8;
      w.size = n;
    }
    p += 8 + ((n + 1) & ~1u);
  }
  return w;
}

// DirectSound's level (hundredths of a decibel) for a gos volume, as gos_SetChannelVolume gives it.
double gainOf(float volume) {
  const int32_t level = -2000 - crt_ftol(double(volume) * -2000.0);
  return level >= 0 ? 1.0 : std::pow(10.0, double(level) / 2000.0);
}

// Frame i of the WAV's data as both sides hear it.
void frameOf(const Wave& w, uint32_t i, int32_t& l, int32_t& r) {
  const uint8_t* s = w.data + i * w.format.blockAlign;
  if (w.format.bitsPerSample == 8) {
    l = (int32_t(s[0]) - 128) << 8;
    r = w.format.channels > 1 ? (int32_t(s[1]) - 128) << 8 : l;
  } else {
    int16_t a, c;
    std::memcpy(&a, s, 2);
    c = a;
    if (w.format.channels > 1) std::memcpy(&c, s + 2, 2);
    l = a;
    r = c;
  }
}

int16_t clip(long v) { return int16_t(v < -32768 ? -32768 : v > 32767 ? 32767 : v); }

}  // namespace

// sound.snd as the game has it: 82 bites, 49 tunes (MUSICnn), MaxSoundDistance 2800; every tune's file there but two
// (docs/discoveries.md): 24, "opvid1" (the opening movie's name, no WAV), and 32, music32, Desperate Measures's third
// contact tune, which the disc hasn't; 18 channels.
TEST(sound_init_reads_the_game) {
  Game g;
  SoundSystem* s = soundSystem;
  EXPECT(s->ready != 0);
  EXPECT(s->numSoundBites == 82);
  EXPECT(s->numDMS == 49);
  EXPECT(s->maxSoundDistance == 2800.0f);
  EXPECT(g_SRData.numChannels == 18);
  std::vector<std::string> missing;
  for (int32_t i = 0; i < s->numDMS; ++i) {
    const std::string id = s->digitalMusicIds[i];
    if (id.compare(0, 4, "NONE") == 0) continue;
    FullPathFileName name;
    name.init(soundPath, s->digitalMusicIds[i], ".wav");
    if (!fileExists(name)) missing.push_back(id + "@" + std::to_string(i));
  }
  EXPECT((missing == std::vector<std::string>{"opvid1@24", "music32@32"}));
}

// A sound effect at the eye: on channel 1, its WAV through the mixer at the effects' volume times its own, the same on
// both sides (the game never pans: docs/sound.md, Volume and pan), and silence once it ends.
TEST(sound_effect_reaches_the_speakers) {
  Game g;
  SoundSystem* s = soundSystem;
  const uint32_t bite = 3;
  EXPECT(s->playDigitalSample(bite, 1, nullptr, 0, 0) == 1);
  EXPECT(gos_GetChannelStatus(1) == CHANNEL_PLAYING);
  const Wave w = parse(s->sounds[bite].biteData);
  EXPECT(w.data && (w.format.bitsPerSample == 8 || w.format.bitsPerSample == 16));
  if (!w.data) return;
  const double gain = gainOf(float(double(s->sfxVolume) * 0.0078125 * double(s->sounds[bite].volume)));
  const uint32_t count = w.size / w.format.blockAlign;
  const double step = double(w.format.samplesPerSec) / 22050.0;
  const int32_t frames = int32_t(double(count) / step) + 2000;
  std::vector<int16_t> out(size_t(frames) * 2);
  for (int32_t at = 0; at < frames; at += 512) dsound::mix(out.data() + at * 2, std::min(512, frames - at));
  int32_t wrong = 0, heard = 0;
  double pos = 0;
  for (int32_t i = 0; i < frames; ++i) {
    int32_t l = 0, r = 0;
    if (pos < double(count)) {
      frameOf(w, uint32_t(pos), l, r);
      pos += step;
    }
    const int16_t el = clip(std::lround(l * gain)), er = clip(std::lround(r * gain));
    if (out[size_t(i) * 2] != el || out[size_t(i) * 2 + 1] != er) ++wrong;
    if (el != 0) ++heard;
  }
  EXPECT(wrong == 0);
  EXPECT(heard > 100);
  EXPECT(gos_GetChannelStatus(1) != CHANNEL_PLAYING);
}

// A tune streamed from its WAV: the ring refilled as MouseTimer does, and what the mixer gives is the file's data (from
// the start, looping) at the channel's volume (0 until update fades it in: the -20 dB floor).
TEST(sound_music_streams_from_the_wav) {
  Game g;
  SoundSystem* s = soundSystem;
  EXPECT(s->playDigitalMusic(21, true) == 0);
  EXPECT(s->currentMusicId == 21);
  EXPECT(gos_GetChannelStatus(STREAM1CHANNEL) == CHANNEL_PLAYING);
  FullPathFileName name;
  name.init(soundPath, s->digitalMusicIds[21], ".wav");
  std::string path(static_cast<char*>(name));
  for (char& c : path)
    if (c == '\\') c = '/';
  std::ifstream in(path, std::ios::binary);
  const std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  EXPECT(file.size() > 44);
  if (file.size() <= 44) return;
  const Wave w = parse(file.data());
  const double gain = gainOf(0.0f);
  const uint32_t count = w.size / w.format.blockAlign;
  const double step = double(w.format.samplesPerSec) / 22050.0;
  const int32_t frames = 22050 * 12;  // 12 seconds: three rings' worth
  std::vector<int16_t> out(size_t(frames) * 2);
  for (int32_t at = 0; at < frames; at += 1024) {
    dsound::mix(out.data() + at * 2, std::min(1024, frames - at));
    serviceStreams();
  }
  int32_t wrong = 0, heard = 0;
  double pos = 0;
  for (int32_t i = 0; i < frames; ++i) {
    int32_t l, r;
    frameOf(w, uint32_t(pos) % count, l, r);
    pos += step;
    const int16_t el = clip(std::lround(l * gain)), er = clip(std::lround(r * gain));
    if (out[size_t(i) * 2] != el || out[size_t(i) * 2 + 1] != er) ++wrong;
    heard += el != 0;
  }
  EXPECT(wrong == 0);
  EXPECT(heard > 22050);
}

// Which tune: with no music, a combat tune (14-19, by the game's random numbers) when in combat, else ambient 21; in
// Desperate Measures's campaign each 25 on; a tune past the list there refused (FIX (A)).
TEST(sound_music_choice) {
  Game g;
  SoundSystem* s = soundSystem;
  events.scenario = &g.scenario;
  inCombat = 1;
  crt_srand(7);
  const int32_t want = (crt_rand() * 6 >> 15) + 14;
  crt_srand(7);
  s->update();
  EXPECT(s->currentMusicId == want);
  EXPECT(s->combatTune == 1 && s->ambientTune == 0);
  s->stopDigitalMusic();
  inCombat = 0;
  s->update();
  EXPECT(s->currentMusicId == 21);
  EXPECT(s->ambientTune == 1 && s->combatTune == 0);
  s->stopDigitalMusic();
  events.CurPlanet = 1;
  s->update();
  EXPECT(s->currentMusicId == 46);
  s->stopDigitalMusic();
  EXPECT(s->playDigitalMusic(24, false) == 0);  // 49: past the list (the original reads past it)
  EXPECT(s->currentMusicId == -1);
  EXPECT(s->stream1Active == 0 && s->stream2Active == 0);
  EXPECT(s->playDigitalMusic(23, false) == 0);  // 48: the last
  EXPECT(s->currentMusicId == 48);
}

// The radio queue's miscount: a message put in ahead of others in a full queue leaves one more counted than it holds
// (a quirk, kept); once the queue empties, update moves no message to playing, which the original reads through
// (FIX (A)): here nothing plays and the count comes down.
TEST(sound_radio_queue_miscount) {
  Game g;
  SoundSystem* s = soundSystem;
  UserHeap heap;
  heap.init(0x200000, nullptr);  // room for nine messages and their static
  EXPECT(s->preloadSoundBite(3) != nullptr);
  auto message = [&](uint32_t id, uint8_t priority) {
    RadioData* m = new (heap.malloc(sizeof(RadioData))) RadioData{};
    m->msgId = id;
    m->turn = int32_t(id);
    m->priority = priority;
    m->pilot = reinterpret_cast<void*>(uintptr_t(id % 3 + 1));
    m->heap = &heap;
    const uint32_t n = s->sounds[3].biteSize;
    m->noise[0] = static_cast<uint8_t*>(heap.malloc(n));
    std::memcpy(m->noise[0], s->sounds[3].biteData, n);
    return m;
  };
  for (uint32_t i = 0; i < 8; ++i) EXPECT(s->queueRadioMessage(message(i, 3)) == 0);
  EXPECT(s->queueRadioMessage(message(100, 2)) == 0);
  int32_t held = 0;
  for (RadioData* m : s->queue) held += m != nullptr;
  EXPECT(held == 7);
  EXPECT(s->messagesInQueue == 8);
  // Play the queue out: each frame the radio's sound is over.
  int32_t frames = 0;
  for (; frames < 100 && (s->messagesInQueue != 0 || s->currentMessage); ++frames) {
    if (g_SRData.channels[RADIO_CHANNEL]->buffer) g_SRData.channels[RADIO_CHANNEL]->buffer->Stop();
    s->update();
  }
  EXPECT(frames < 100);
  EXPECT(s->messagesInQueue == 0 && s->currentMessage == nullptr);
}

namespace {
// A sound effect (bite 3) from an object 500 units from the eye, `degrees` to the left of where the listener faces
// (docs/sound.md: up the screen, turned 45 degrees), mixed to its end: each side's sum of sample sizes.
float objectX = 0.0f, objectY = 0.0f;
void soundFromTheLeft(double degrees, double& left, double& right, int32_t& wrongRight, double& rightGain) {
  SoundSystem* s = soundSystem;
  const double f[2] = {std::sqrt(0.5), -std::sqrt(0.5)};  // forward
  const double l[2] = {-std::sqrt(0.5), -std::sqrt(0.5)}; // to the left
  const double a = degrees * 3.14159265358979323846 / 180.0;
  objectX = float(500.0 * (f[0] * std::cos(a) + l[0] * std::sin(a)));
  objectY = float(500.0 * (f[1] * std::cos(a) + l[1] * std::sin(a)));
  soundGame.objectPosition = [](void*, float* x, float* y) {
    *x = objectX;
    *y = objectY;
  };
  static int object;
  const uint32_t bite = 3;
  EXPECT(s->playDigitalSample(bite, 1, &object, 0, 0) == 1);
  const Wave w = parse(s->sounds[bite].biteData);
  const double gain = gainOf(float(double(s->sfxVolume) * 0.0078125 * double(s->sounds[bite].volume)));
  const uint32_t count = w.size / w.format.blockAlign;
  const double step = double(w.format.samplesPerSec) / 22050.0;
  const int32_t frames = int32_t(double(count) / step) + 2000;
  std::vector<int16_t> out(size_t(frames) * 2);
  for (int32_t at = 0; at < frames; at += 512) dsound::mix(out.data() + at * 2, std::min(512, frames - at));
  left = right = 0;
  wrongRight = 0;
  double pos = 0;
  for (int32_t i = 0; i < frames; ++i) {
    int32_t sl = 0, sr = 0;
    if (pos < double(count)) {
      frameOf(w, uint32_t(pos), sl, sr);
      pos += step;
    }
    left += std::abs(out[size_t(i) * 2]);
    right += std::abs(out[size_t(i) * 2 + 1]);
    if (std::abs(out[size_t(i) * 2 + 1] - clip(std::lround(sr * gain * rightGain))) > 1) ++wrongRight;
  }
  soundGame.objectPosition = nullptr;
}
}  // namespace

// FIX (bug): a sound 30 degrees to the left. The game works out a pan of 43 (64 - floor(30 / 90 * 64)), the channel's
// -0.1640625, and with the fix DirectSound's -1640: the right side 16.4 dB down (0.151 of the left), sample by
// sample. With the switch off, the original's cut to a whole number: both sides the same.
TEST(sound_effect_pans_by_its_side) {
  Game g;
  mcfix::options().bugFixes = true;
  double left, right, rightGain = std::pow(10.0, -1640.0 / 2000.0);
  int32_t wrong;
  soundFromTheLeft(30.0, left, right, wrong, rightGain);
  EXPECT(left > 100000);
  EXPECT(wrong == 0);
  EXPECT(std::fabs(right / left - rightGain) < 0.005);
}
TEST(sound_effect_pans_off_plays_in_the_middle) {
  Game g;  // the switch off
  double left, right, rightGain = 1.0;
  int32_t wrong;
  soundFromTheLeft(30.0, left, right, wrong, rightGain);
  EXPECT(left > 100000);
  EXPECT(wrong == 0);
  EXPECT(left == right);
}

// FIX (bug): in Desperate Measures's campaign the tune playing (21, its own 46) asked for again is refused and keeps
// playing; the original's path starts it again on the other channel with a fresh fade in.
TEST(sound_expansion_tune_not_restarted) {
  Game g;
  SoundSystem* s = soundSystem;
  events.CurPlanet = 1;
  mcfix::options().bugFixes = true;
  EXPECT(s->playDigitalMusic(21, true) == 0);
  EXPECT(s->currentMusicId == 46);
  EXPECT(s->playDigitalMusic(21, true) == int32_t(0xabba000e));
  EXPECT(s->stream1Active == 1 && s->stream2Active == 0);
  EXPECT(gos_GetChannelStatus(STREAM1CHANNEL) == CHANNEL_PLAYING);
  // A different tune still comes in.
  s->stream1Time = 0.0f;
  EXPECT(s->playDigitalMusic(5, false) == 0);
  EXPECT(s->currentMusicId == 30 && s->stream2Active == 1);
  s->stopDigitalMusic();
  // The original's path: the same tune again starts over.
  mcfix::options().bugFixes = false;
  s->stream1Time = s->stream2Time = 0.0f;
  s->stream1Active = s->stream2Active = 0;
  EXPECT(s->playDigitalMusic(21, true) == 0);
  s->stream1Time = 0.0f;
  EXPECT(s->playDigitalMusic(21, true) == 0);
  EXPECT(s->currentMusicId == 46 && s->stream2Active == 1);
}

// The settings file: bugfixes 0 or 1 read, comments and blanks skipped, a line it doesn't know skipped; no file, no
// change.
TEST(fixes_settings_file) {
  const std::string path = std::string(MCG_TEST_TMP) + "/mcg_settings.cfg";
  mcfix::options() = mcfix::Options{};
  EXPECT(mcfix::readSettings(path + ".none"));
  EXPECT(mcfix::bugFixes());
  {
    std::ofstream out(path);
    out << "# the rebuild's settings\n\n  bugfixes = 0   # the original's bugs\nshininess = 11\n";
  }
  EXPECT(mcfix::readSettings(path));
  EXPECT(!mcfix::bugFixes());
  {
    std::ofstream out(path);
    out << "bugfixes=1\n";
  }
  EXPECT(mcfix::readSettings(path));
  EXPECT(mcfix::bugFixes());
  std::filesystem::remove(path);
  mcfix::options() = mcfix::Options{};
}
