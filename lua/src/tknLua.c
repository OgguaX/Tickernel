#include <stdio.h>
#include <stdlib.h>
#include "lauxlib.h"
#include "lualib.h"
#include "tknGfx.h"
#include "tknLua.h"
#include "tknLuaBinding.h"

typedef struct
{
    lua_State *pLuaState;
    void *pTknGfx;
    int mainReference; // The table returned by main.lua
} TknEngine;

static int handleLuaError(lua_State *pLuaState)
{
    luaL_traceback(pLuaState, pLuaState, lua_tostring(pLuaState, 1), 1);
    return 1;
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
    if (lua_pcall(pLuaState, argumentCount, 0, -argumentCount - 2) != LUA_OK)
    {
        fprintf(stderr, "%s\n", lua_tostring(pLuaState, -1));
        abort();
    }
    lua_pop(pLuaState, 1); // Error handler
}

void *tknCreateEnginePtr(void *pTknGfx, const char *assetsPath)
{
    TknEngine *pTknEngine = malloc(sizeof(TknEngine));
    lua_State *pLuaState = luaL_newstate();
    luaL_openlibs(pLuaState);
    tknRegisterLuaBindings(pLuaState);

    lua_getglobal(pLuaState, "package");
    lua_pushfstring(pLuaState, "%s/lua/?.lua", assetsPath);
    lua_setfield(pLuaState, -2, "path");
    lua_pop(pLuaState, 1);

    lua_pushcfunction(pLuaState, handleLuaError);
    lua_getglobal(pLuaState, "require");
    lua_pushstring(pLuaState, "main");
    if (lua_pcall(pLuaState, 1, 1, -3) != LUA_OK)
    {
        fprintf(stderr, "%s\n", lua_tostring(pLuaState, -1));
        abort();
    }
    *pTknEngine = (TknEngine){
        .pLuaState = pLuaState,
        .pTknGfx = pTknGfx,
        .mainReference = luaL_ref(pLuaState, LUA_REGISTRYINDEX),
    };
    lua_pop(pLuaState, 1); // Error handler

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
    free(pEngine);
}

void tknUpdateEnginePtr(void *pTknEngine, uint32_t width, uint32_t height, double time)
{
    TknEngine *pEngine = pTknEngine;
    // A minimized window has no area: no attachment or swapchain can be that size, so the frame is skipped
    if (0 == width || 0 == height)
    {
        return;
    }
    tknBeginFramePtr(pEngine->pTknGfx, width, height);
    pushMainFunction(pEngine, "update");
    lua_pushnumber(pEngine->pLuaState, time);
    lua_pushinteger(pEngine->pLuaState, width);
    lua_pushinteger(pEngine->pLuaState, height);
    callMainFunction(pEngine, 4);
    tknEndFramePtr(pEngine->pTknGfx);
}
