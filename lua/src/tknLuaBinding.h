#pragma once
#include "lua.h"

// Registers the tknGfx functions as the global table `tkn`
void tknRegisterLuaBindings(lua_State *pLuaState);
