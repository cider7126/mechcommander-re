#pragma once
#include <cstdint>
#include <vector>

namespace sdlfe {
void useSdlAudio();

void captureAudio(std::vector<int16_t>* out);
void holdAudio(bool hold);
}
