// Web host: creates tknGfx on the page's canvas, runs the engine once per animation frame
#include <emscripten/html5.h>
#include "tknGfx.h"
#include "tknLua.h"

void *hostCreatePlatformContextPtr(void);
uint32_t hostGetWidth(void);
uint32_t hostGetHeight(void);

static bool onFrame(double time, void *pTknEngine)
{
    tknUpdateEnginePtr(pTknEngine, hostGetWidth(), hostGetHeight(), time / 1000.0);
    return true;
}

int main(void)
{
    void *pTknGfx = tknCreateGfxPtr(hostCreatePlatformContextPtr());
    emscripten_request_animation_frame_loop(onFrame, tknCreateEnginePtr(pTknGfx, "/assets"));
    return 0;
}
