# Full screen and the screen the game starts on (MC1-424)

Upgrade, ours; the game's frame is drawn and scaled as before.

- **Full screen is the desktop's own borderless window.** `SDL_SetWindowFullscreen` with no display mode of its own, so the
  monitor's mode never changes and switching screens is instant. The widescreen upgrade used to pick the closest exclusive
  mode for its size; that is gone. The setup menu's WINDOW / FULLSCREEN choice (prefs.cfg's `DirectDraw`, full screen by
  default) is unchanged.
- **The pointer is held on the game's screen** (`SDL_SetWindowMouseRect` over the whole window) while the game has focus in
  full screen, so edge scrolling never slides it onto another screen. In a window it is free, as before; losing focus or
  opening the setup menu frees it.
- **The game starts on the screen it was last on.** `display = NAME @ X,Y` in `mcg.cfg` (the display's name and its top
  left corner in the desktop) is written when the window changes display, and at exit. At start the window goes to the
  display with that name at that place; if the layout moved, to the one with that name; if it is gone, to the primary
  display. Full screen goes to the screen the window is on, and a window can be dragged to any screen. A new folder has no line.
- Mac: SDL's borderless full screen is the desktop-sized window it gives the app (no separate Space is made by this
  change); Cmd+Tab out and back frees and re-holds the pointer through the focus events. Windows: borderless gets the
  compositor's flip presentation. Both are for Owen's two-screen try; not checked here.

Tests: `screen_remembers_the_display_and_falls_back` (the saved line, replaced not added, none when unset; the pick),
`sdl_full_screen_is_borderless_and_holds_the_pointer` (no display mode, held on focus in full screen, freed in a window
and on focus lost). The dummy video driver has no mouse rect, so the test reads what the display asked for.
