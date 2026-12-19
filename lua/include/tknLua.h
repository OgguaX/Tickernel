#pragma once
#include <stdbool.h>
#include <stdint.h>

// Runs assets/lua/main.lua, which renders through tknGfx. pTknGfx is owned by the host.
void *tknCreateEnginePtr(void *pTknGfx, const char *assetsPath);
void tknDestroyEnginePtr(void *pTknEngine);
// Starts a frame at width x height, lets main.update record it, then submits. The input received since the last update
// is what assets/lua/input.lua holds during it.
void tknUpdateEnginePtr(void *pTknEngine, uint32_t width, uint32_t height, double time);

// Input, from the host's events. keyCode and mouseCode are those of input.lua: a key or button pressed is down until
// released, then up for one update.
void tknSetEngineKeyState(void *pTknEngine, uint32_t keyCode, bool isDown);
void tknSetEngineMouseState(void *pTknEngine, uint32_t mouseCode, bool isDown);
// x from -1 at the left to 1 at the right, y from -1 at the top to 1 at the bottom
void tknSetEngineMousePosition(void *pTknEngine, float x, float y);
void tknAddEngineScrollingDelta(void *pTknEngine, float x, float y);
// The UTF-8 text typed, as the platform's text input (its IME) composes it
void tknAddEngineInputText(void *pTknEngine, const char *text);
// Whether Lua takes text input (input.imeEnabled): only then should the host run its IME, which keys would otherwise compose
bool tknIsEngineImeEnabled(void *pTknEngine);
