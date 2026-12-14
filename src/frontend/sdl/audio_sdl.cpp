// FIX (A): docs/fixes.md (DirectSound).
#include "frontend/sdl/audio_sdl.h"

#include <SDL3/SDL.h>

#include <mutex>

#include "GameOS/dsound.h"

namespace sdlfe {

namespace {
SDL_AudioStream* stream = nullptr;
bool audioStarted = false;
std::vector<int16_t>* capture = nullptr;
std::mutex captureLock;
std::vector<int16_t> block;

void SDLCALL feed(void*, SDL_AudioStream* s, int additional, int) {
  if (additional <= 0) return;
  const int32_t frames = additional / 4;
  if (frames == 0) return;
  block.resize(size_t(frames) * 2);
  dsound::mix(block.data(), frames);
  {
    std::lock_guard<std::mutex> g(captureLock);
    if (capture) capture->insert(capture->end(), block.begin(), block.end());
  }
  SDL_PutAudioStreamData(s, block.data(), frames * 4);
}

bool open(uint32_t rate) {
  if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
    SDL_Log("mcg: no audio: %s", SDL_GetError());
    return false;
  }
  audioStarted = true;
  const SDL_AudioSpec spec{SDL_AUDIO_S16LE, 2, int(rate)};
  stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, nullptr);
  if (!stream) {
    SDL_Log("mcg: no audio device: %s", SDL_GetError());
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    audioStarted = false;
    return false;
  }
  SDL_ResumeAudioStreamDevice(stream);
  return true;
}

void close() {
  if (stream) SDL_DestroyAudioStream(stream);
  stream = nullptr;
  if (audioStarted) SDL_QuitSubSystem(SDL_INIT_AUDIO);
  audioStarted = false;
}
}

// MC1-322: docs/setup-menu.md
void holdAudio(bool hold) {
  if (!stream) return;
  if (hold)
    SDL_PauseAudioStreamDevice(stream);
  else
    SDL_ResumeAudioStreamDevice(stream);
}

void useSdlAudio() {
  dsound::audioOut.open = open;
  dsound::audioOut.close = close;
}

void captureAudio(std::vector<int16_t>* out) {
  std::lock_guard<std::mutex> g(captureLock);
  capture = out;
}

}
