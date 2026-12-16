#pragma once
#include <stdint.h>

// Runs assets/lua/main.lua, which renders through tknGfx. pTknGfx is owned by the host.
void *tknCreateEnginePtr(void *pTknGfx, const char *assetsPath);
void tknDestroyEnginePtr(void *pTknEngine);
// Starts a frame at width x height, lets main.update record it, then submits
void tknUpdateEnginePtr(void *pTknEngine, uint32_t width, uint32_t height, double time);
