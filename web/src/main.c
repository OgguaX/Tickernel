// Web host: creates tknGfx on the page's canvas, runs the engine once per animation frame
#include <emscripten/html5.h>
#include "tknGfx.h"
#include "tknLua.h"

void *hostCreatePlatformContextPtr(void);
uint32_t hostGetWidth(void);
uint32_t hostGetHeight(void);
void hostListenInput(void *pTknEngine);
void hostSetImeEnabled(bool imeEnabled);

static bool onFrame(double time, void *pTknEngine)
{
    tknUpdateEnginePtr(pTknEngine, hostGetWidth(), hostGetHeight(), time / 1000.0);
    hostSetImeEnabled(tknIsEngineImeEnabled(pTknEngine));
    return true;
}

int main(void)
{
    void *pTknGfx = tknCreateGfxPtr(hostCreatePlatformContextPtr());
    // Relative, so a path of the assets is also the URL, from the page, of the files downloaded on demand: the textures
    void *pTknEngine = tknCreateEnginePtr(pTknGfx, "assets");
    hostListenInput(pTknEngine);
    emscripten_request_animation_frame_loop(onFrame, pTknEngine);
    return 0;
}
