#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lauxlib.h"
#include "lualib.h"
#include "tknGfx.h"
#include "tknLua.h"
#include "tknLuaBinding.h"

// The counts of input.lua's keyCode and mouseCode, and its inputState
#define TKN_KEY_CODE_COUNT 95
#define TKN_MOUSE_CODE_COUNT 5
enum
{
    TKN_INPUT_STATE_IDLE = 0,
    TKN_INPUT_STATE_DOWN = 1,
    TKN_INPUT_STATE_UP = 2,
};

typedef struct
{
    lua_State *pLuaState;
    void *pTknGfx;
    int mainReference;  // The table returned by main.lua
    int inputReference; // The table of input.lua, which each update fills with the input below
    uint8_t keyCodeStates[TKN_KEY_CODE_COUNT];
    uint8_t mouseCodeStates[TKN_MOUSE_CODE_COUNT];
    float mousePositionX, mousePositionY;
    float scrollingDeltaX, scrollingDeltaY;
    char *inputText;
    size_t inputTextLength;
    bool imeEnabled;
} TknEngine;

static int handleLuaError(lua_State *pLuaState)
{
    luaL_traceback(pLuaState, pLuaState, lua_tostring(pLuaState, 1), 1);
    return 1;
}

static void checkLuaResult(lua_State *pLuaState, int result)
{
    if (LUA_OK != result)
    {
        fprintf(stderr, "%s\n", lua_tostring(pLuaState, -1));
        abort();
    }
}

// Requires moduleName, returning a reference to it
static int requireModule(lua_State *pLuaState, const char *moduleName)
{
    lua_pushcfunction(pLuaState, handleLuaError);
    lua_getglobal(pLuaState, "require");
    lua_pushstring(pLuaState, moduleName);
    checkLuaResult(pLuaState, lua_pcall(pLuaState, 1, 1, -3));
    int reference = luaL_ref(pLuaState, LUA_REGISTRYINDEX);
    lua_pop(pLuaState, 1); // Error handler
    return reference;
}

// Pushes the error handler, main[functionName] and pTknGfx; the caller pushes the remaining arguments
static void pushMainFunction(TknEngine *pTknEngine, const char *functionName)
{
    lua_State *pLuaState = pTknEngine->pLuaState;
    lua_pushcfunction(pLuaState, handleLuaError);
    lua_rawgeti(pLuaState, LUA_REGISTRYINDEX, pTknEngine->mainReference);
    lua_getfield(pLuaState, -1, functionName);
    lua_remove(pLuaState, -2);
    lua_pushlightuserdata(pLuaState, pTknEngine->pTknGfx);
}

static void callMainFunction(TknEngine *pTknEngine, int argumentCount)
{
    lua_State *pLuaState = pTknEngine->pLuaState;
    checkLuaResult(pLuaState, lua_pcall(pLuaState, argumentCount, 0, -argumentCount - 2));
    lua_pop(pLuaState, 1); // Error handler
}

void *tknCreateEnginePtr(void *pTknGfx, const char *assetsPath)
{
    TknEngine *pTknEngine = calloc(1, sizeof(TknEngine));
    lua_State *pLuaState = luaL_newstate();
    luaL_openlibs(pLuaState);
    tknRegisterLuaBindings(pLuaState);

    lua_getglobal(pLuaState, "package");
    lua_pushfstring(pLuaState, "%s/lua/?.lua", assetsPath);
    lua_setfield(pLuaState, -2, "path");
    lua_pop(pLuaState, 1);

    pTknEngine->pLuaState = pLuaState;
    pTknEngine->pTknGfx = pTknGfx;
    pTknEngine->mainReference = requireModule(pLuaState, "main");
    pTknEngine->inputReference = requireModule(pLuaState, "input");

    pushMainFunction(pTknEngine, "start");
    lua_pushstring(pLuaState, assetsPath);
    callMainFunction(pTknEngine, 2);
    return pTknEngine;
}

void tknDestroyEnginePtr(void *pTknEngine)
{
    TknEngine *pEngine = pTknEngine;
    pushMainFunction(pEngine, "stop");
    callMainFunction(pEngine, 1);
    lua_close(pEngine->pLuaState);
    free(pEngine->inputText);
    free(pEngine);
}

// Sets table[key][0 .. stateCount - 1] to the states, the table being on the top of the stack
static void setStates(lua_State *pLuaState, const char *key, const uint8_t *states, uint32_t stateCount)
{
    lua_getfield(pLuaState, -1, key);
    for (uint32_t index = 0; index < stateCount; index++)
    {
        lua_pushinteger(pLuaState, states[index]);
        lua_rawseti(pLuaState, -2, index);
    }
    lua_pop(pLuaState, 1);
}

// Sets table[key].x and .y, the table being on the top of the stack
static void setVector(lua_State *pLuaState, const char *key, float x, float y)
{
    lua_getfield(pLuaState, -1, key);
    lua_pushnumber(pLuaState, x);
    lua_setfield(pLuaState, -2, "x");
    lua_pushnumber(pLuaState, y);
    lua_setfield(pLuaState, -2, "y");
    lua_pop(pLuaState, 1);
}

static void resetReleased(uint8_t *states, uint32_t stateCount)
{
    for (uint32_t index = 0; index < stateCount; index++)
    {
        if (TKN_INPUT_STATE_UP == states[index])
        {
            states[index] = TKN_INPUT_STATE_IDLE;
        }
    }
}

void tknUpdateEnginePtr(void *pTknEngine, uint32_t width, uint32_t height, double time)
{
    TknEngine *pEngine = pTknEngine;
    lua_State *pLuaState = pEngine->pLuaState;
    // A minimized window has no area: no attachment or swapchain can be that size, so the frame is skipped, and the
    // input waits for the next one
    if (0 == width || 0 == height)
    {
        return;
    }

    lua_rawgeti(pLuaState, LUA_REGISTRYINDEX, pEngine->inputReference);
    setStates(pLuaState, "keyCodeStates", pEngine->keyCodeStates, TKN_KEY_CODE_COUNT);
    setStates(pLuaState, "mouseCodeStates", pEngine->mouseCodeStates, TKN_MOUSE_CODE_COUNT);
    setVector(pLuaState, "mousePositionNDC", pEngine->mousePositionX, pEngine->mousePositionY);
    setVector(pLuaState, "scrollingDelta", pEngine->scrollingDeltaX, pEngine->scrollingDeltaY);
    lua_pushlstring(pLuaState, pEngine->inputText, pEngine->inputTextLength);
    lua_setfield(pLuaState, -2, "inputText");
    lua_pop(pLuaState, 1);

    tknBeginFramePtr(pEngine->pTknGfx, width, height);
    pushMainFunction(pEngine, "update");
    lua_pushnumber(pLuaState, time);
    lua_pushinteger(pLuaState, width);
    lua_pushinteger(pLuaState, height);
    callMainFunction(pEngine, 4);
    tknEndFramePtr(pEngine->pTknGfx);

    // This update has seen it all: what was released is idle from now on, scrolling and text start over
    resetReleased(pEngine->keyCodeStates, TKN_KEY_CODE_COUNT);
    resetReleased(pEngine->mouseCodeStates, TKN_MOUSE_CODE_COUNT);
    pEngine->scrollingDeltaX = 0.0f;
    pEngine->scrollingDeltaY = 0.0f;
    pEngine->inputTextLength = 0;

    lua_rawgeti(pLuaState, LUA_REGISTRYINDEX, pEngine->inputReference);
    lua_getfield(pLuaState, -1, "imeEnabled");
    pEngine->imeEnabled = lua_toboolean(pLuaState, -1);
    lua_pop(pLuaState, 2);
}

void tknSetEngineKeyState(void *pTknEngine, uint32_t keyCode, bool isDown)
{
    TknEngine *pEngine = pTknEngine;
    if (keyCode < TKN_KEY_CODE_COUNT)
    {
        pEngine->keyCodeStates[keyCode] = isDown ? TKN_INPUT_STATE_DOWN : TKN_INPUT_STATE_UP;
    }
}

void tknSetEngineMouseState(void *pTknEngine, uint32_t mouseCode, bool isDown)
{
    TknEngine *pEngine = pTknEngine;
    if (mouseCode < TKN_MOUSE_CODE_COUNT)
    {
        pEngine->mouseCodeStates[mouseCode] = isDown ? TKN_INPUT_STATE_DOWN : TKN_INPUT_STATE_UP;
    }
}

void tknSetEngineMousePosition(void *pTknEngine, float x, float y)
{
    TknEngine *pEngine = pTknEngine;
    pEngine->mousePositionX = x;
    pEngine->mousePositionY = y;
}

void tknAddEngineScrollingDelta(void *pTknEngine, float x, float y)
{
    TknEngine *pEngine = pTknEngine;
    pEngine->scrollingDeltaX += x;
    pEngine->scrollingDeltaY += y;
}

void tknAddEngineInputText(void *pTknEngine, const char *text)
{
    TknEngine *pEngine = pTknEngine;
    size_t length = strlen(text);
    if (0 == length)
    {
        return;
    }
    pEngine->inputText = realloc(pEngine->inputText, pEngine->inputTextLength + length);
    memcpy(pEngine->inputText + pEngine->inputTextLength, text, length);
    pEngine->inputTextLength += length;
}

bool tknIsEngineImeEnabled(void *pTknEngine)
{
    return ((TknEngine *)pTknEngine)->imeEnabled;
}
