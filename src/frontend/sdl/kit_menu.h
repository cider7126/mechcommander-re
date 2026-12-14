#pragma once
// MC1-322: docs/setup-menu.md
#include <SDL3/SDL.h>

#include <functional>
#include <string>

namespace sdlfe::kitmenu {

struct Context {
  std::string writeDir;
  std::string gameDir;
};
void prepare(const Context& context);
void clear();

void start(SDL_Window* window);
void stop();

void event(const SDL_Event& e, void (*game)(const SDL_Event&));
bool isOpen();
bool holds();
void drawOver(SDL_Renderer* renderer);
void applyPending();

std::function<void()>& whileHeld();

}  // namespace sdlfe::kitmenu
