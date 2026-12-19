// Lua calls mirror tknGfx.h: pointers are light userdata, enums are plain numbers (named in assets/lua/tknConstants.lua),
// and parameters that tknGfx takes as parallel arrays are given as one table per entry.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#include "tknLuaBinding.h"
#include "lauxlib.h"
#include "tknGfx.h"

#define TKN_MAX_ENTRY_COUNT 16
#define TKN_LOAD_OP_LOAD 0 // tkn.TKN_LOAD_OP_LOAD of tknConstants.lua
#define TKN_LOAD_OP_CLEAR 1 // tkn.TKN_LOAD_OP_CLEAR of tknConstants.lua
#define TKN_STORE_OP_STORE 0 // tkn.TKN_STORE_OP_STORE of tknConstants.lua
#define TKN_COMPARE_FUNCTION_ALWAYS 7 // tkn.TKN_COMPARE_FUNCTION_ALWAYS of tknConstants.lua
#define TKN_STENCIL_OPERATION_KEEP 0 // tkn.TKN_STENCIL_OPERATION_KEEP of tknConstants.lua
#define TKN_TEXTURE_FORMAT_BC7_RGBA_UNORM 145 // tkn.TKN_TEXTURE_FORMAT_BC7_RGBA_UNORM of tknConstants.lua
#define TKN_TEXTURE_FORMAT_ASTC_4X4_UNORM 157 // tkn.TKN_TEXTURE_FORMAT_ASTC_4X4_UNORM of tknConstants.lua

// ───────────── Table fields ─────────────
static void *getFieldPointer(lua_State *pLuaState, int tableIndex, const char *key)
{
    lua_getfield(pLuaState, tableIndex, key);
    void *pointer = lua_touserdata(pLuaState, -1);
    lua_pop(pLuaState, 1);
    return pointer;
}

static lua_Integer checkFieldInteger(lua_State *pLuaState, int tableIndex, const char *key)
{
    lua_getfield(pLuaState, tableIndex, key);
    lua_Integer value = luaL_checkinteger(pLuaState, -1);
    lua_pop(pLuaState, 1);
    return value;
}

// A missing value is defaultValue
static lua_Integer optFieldInteger(lua_State *pLuaState, int tableIndex, const char *key, lua_Integer defaultValue)
{
    lua_getfield(pLuaState, tableIndex, key);
    lua_Integer value = luaL_optinteger(pLuaState, -1, defaultValue);
    lua_pop(pLuaState, 1);
    return value;
}

// The string stays valid while the table that holds it is on the stack
static const char *checkFieldString(lua_State *pLuaState, int tableIndex, const char *key)
{
    lua_getfield(pLuaState, tableIndex, key);
    const char *value = luaL_checkstring(pLuaState, -1);
    lua_pop(pLuaState, 1);
    return value;
}

// table[key] is a list of pointers; a missing list is empty
static uint32_t getFieldPointers(lua_State *pLuaState, int tableIndex, const char *key, void **pointers)
{
    lua_getfield(pLuaState, tableIndex, key);
    uint32_t count = lua_isnil(pLuaState, -1) ? 0 : (uint32_t)luaL_len(pLuaState, -1);
    luaL_argcheck(pLuaState, count <= TKN_MAX_ENTRY_COUNT, tableIndex, key);
    for (uint32_t pointerIndex = 0; pointerIndex < count; pointerIndex++)
    {
        lua_rawgeti(pLuaState, -1, pointerIndex + 1);
        pointers[pointerIndex] = lua_touserdata(pLuaState, -1);
        lua_pop(pLuaState, 1);
    }
    lua_pop(pLuaState, 1);
    return count;
}

static uint32_t checkListLength(lua_State *pLuaState, int listIndex)
{
    luaL_checktype(pLuaState, listIndex, LUA_TTABLE);
    uint32_t count = (uint32_t)luaL_len(pLuaState, listIndex);
    luaL_argcheck(pLuaState, count <= TKN_MAX_ENTRY_COUNT, listIndex, "too many entries");
    return count;
}

// ───────────── Texture and sampler ─────────────
// The unsigned little-endian integer of byteCount bytes at bytes
static uint32_t readLittleEndian(const unsigned char *bytes, uint32_t byteCount)
{
    uint32_t value = 0;
    for (uint32_t byteIndex = 0; byteIndex < byteCount; byteIndex++)
    {
        value |= (uint32_t)bytes[byteIndex] << (8 * byteIndex);
    }
    return value;
}

// tkn.tknCreateTexturePtrWithPath(pTknGfx, pathPrefix): pTexture, width, height. As Tickernel main's
// tknCreateImagePtrWithPath, from the file the build compressed res/textures/<name>.* to (CMakeLists.txt), pathPrefix
// being the path without its extension: <pathPrefix>.astc, ASTC 4x4, where the GPU has it, else <pathPrefix>.dds, BC7.
// The texture is of whole 4 x 4 blocks, the image at its top left; width and height are the texture's.
static int luaCreateTexturePtrWithPath(lua_State *pLuaState)
{
    void *pTknGfx = lua_touserdata(pLuaState, 1);
    const char *pathPrefix = luaL_checkstring(pLuaState, 2);
    bool isAstc = tknIsTextureFormatSupported(pTknGfx, TKN_TEXTURE_FORMAT_ASTC_4X4_UNORM);
    const char *path = lua_pushfstring(pLuaState, "%s.%s", pathPrefix, isAstc ? "astc" : "dds");
#ifdef __EMSCRIPTEN__
    // The Web preloads not the textures, of which it downloads that one format, path being its URL from the page
    if (0 != emscripten_wget(path, path))
    {
        return luaL_error(pLuaState, "Cannot download %s", path);
    }
#endif
    FILE *pFile = fopen(path, "rb");
    if (NULL == pFile)
    {
        return luaL_error(pLuaState, "Cannot open %s", path);
    }
    fseek(pFile, 0, SEEK_END);
    long fileSize = ftell(pFile);
    fseek(pFile, 0, SEEK_SET);
    unsigned char *file = malloc((size_t)fileSize);
    size_t readSize = fread(file, 1, (size_t)fileSize, pFile);
    fclose(pFile);
#ifdef __EMSCRIPTEN__
    remove(path); // Out of the memory of the file system, once read
#endif

    uint32_t textureFormat;
    uint32_t blocksOffset;
    uint32_t imageWidth = 0;
    uint32_t imageHeight = 0;
    bool isValid;
    if (isAstc)
    {
        // The .astc header: the magic, the block's and then the image's width, height and depth in texels, 3 bytes each
        textureFormat = TKN_TEXTURE_FORMAT_ASTC_4X4_UNORM;
        blocksOffset = 16;
        isValid = readSize >= blocksOffset && 0x5CA1AB13 == readLittleEndian(file, 4) && 4 == file[4] && 4 == file[5] && 1 == file[6] && 1 == readLittleEndian(file + 13, 3);
        if (isValid)
        {
            imageWidth = readLittleEndian(file + 7, 3);
            imageHeight = readLittleEndian(file + 10, 3);
        }
    }
    else
    {
        // "DDS ", then DDS_HEADER, its height and width at bytes 12 and 16 of the file, then DDS_HEADER_DXT10, its
        // dxgiFormat at byte 128: 98 is DXGI_FORMAT_BC7_UNORM
        textureFormat = TKN_TEXTURE_FORMAT_BC7_RGBA_UNORM;
        blocksOffset = 148;
        isValid = readSize >= blocksOffset && 0 == memcmp(file, "DDS ", 4) && 0 == memcmp(file + 84, "DX10", 4) && 98 == readLittleEndian(file + 128, 4);
        if (isValid)
        {
            imageHeight = readLittleEndian(file + 12, 4);
            imageWidth = readLittleEndian(file + 16, 4);
        }
    }
    uint32_t width = (imageWidth + 3) / 4 * 4;
    uint32_t height = (imageHeight + 3) / 4 * 4;
    uint32_t size = width / 4 * (height / 4) * 16;
    if (!isValid || readSize - blocksOffset != size)
    {
        free(file);
        return luaL_error(pLuaState, "%s is not a 2D image of %s", path, isAstc ? "ASTC 4x4" : "BC7");
    }
    void *pTexture = tknCreateTexturePtr(pTknGfx, textureFormat, width, height);
    tknUpdateTexturePtr(pTknGfx, pTexture, 0, 0, width, height, file + blocksOffset, size);
    free(file);
    lua_pushlightuserdata(pLuaState, pTexture);
    lua_pushinteger(pLuaState, width);
    lua_pushinteger(pLuaState, height);
    return 3;
}

static int luaDestroyTexturePtr(lua_State *pLuaState)
{
    tknDestroyTexturePtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2));
    return 0;
}

// tkn.tknCreateSamplerPtr(pTknGfx, magFilter, minFilter, addressModeU, addressModeV)
static int luaCreateSamplerPtr(lua_State *pLuaState)
{
    uint32_t magFilter = (uint32_t)luaL_checkinteger(pLuaState, 2);
    uint32_t minFilter = (uint32_t)luaL_checkinteger(pLuaState, 3);
    uint32_t addressModeU = (uint32_t)luaL_checkinteger(pLuaState, 4);
    uint32_t addressModeV = (uint32_t)luaL_checkinteger(pLuaState, 5);
    lua_pushlightuserdata(pLuaState, tknCreateSamplerPtr(lua_touserdata(pLuaState, 1), magFilter, minFilter, addressModeU, addressModeV));
    return 1;
}

static int luaDestroySamplerPtr(lua_State *pLuaState)
{
    tknDestroySamplerPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2));
    return 0;
}

// ───────────── Formats ─────────────
// A format is made from a list of fields {name, type, count} (tknCreateFormatPtr of tknGfx.h). The data of buffers of a
// format is a table of its fields by name: each a list of the values of every element one after another, or a number
// for one element. The list of fields is kept by the format's pointer, and by those of the buffers made with it.
static const char *const formatFieldsKey = "tknFormatFields";

// The list of fields of pointer becomes that at fieldsIndex, nil for none
static void setFields(lua_State *pLuaState, void *pointer, int fieldsIndex)
{
    lua_getfield(pLuaState, LUA_REGISTRYINDEX, formatFieldsKey);
    lua_pushlightuserdata(pLuaState, pointer);
    lua_pushvalue(pLuaState, fieldsIndex);
    lua_rawset(pLuaState, -3);
    lua_pop(pLuaState, 1);
}

// Pushes the list of fields of pointer; returns its index
static int pushFields(lua_State *pLuaState, void *pointer)
{
    lua_getfield(pLuaState, LUA_REGISTRYINDEX, formatFieldsKey);
    lua_pushlightuserdata(pLuaState, pointer);
    lua_rawget(pLuaState, -2);
    lua_remove(pLuaState, -2);
    luaL_argcheck(pLuaState, lua_istable(pLuaState, -1), 2, "not made with a format");
    return lua_gettop(pLuaState);
}

// The number of values data gives the field name: a list of them, or one number
static uint32_t getValueCount(lua_State *pLuaState, int dataIndex, const char *name)
{
    lua_getfield(pLuaState, dataIndex, name);
    uint32_t valueCount = lua_istable(pLuaState, -1) ? (uint32_t)luaL_len(pLuaState, -1) : (lua_isnumber(pLuaState, -1) ? 1 : 0);
    lua_pop(pLuaState, 1);
    return valueCount;
}

// The values of data, by the fields at fieldsIndex, as tknGfx takes them: pushed onto the stack, to be used before the
// call returns. *pElementCount gets the number of elements.
static double *pushValues(lua_State *pLuaState, int fieldsIndex, int dataIndex, uint32_t *pElementCount)
{
    luaL_checktype(pLuaState, dataIndex, LUA_TTABLE);
    uint32_t fieldCount = checkListLength(pLuaState, fieldsIndex);
    const char *names[TKN_MAX_ENTRY_COUNT]; // Kept alive by the fields
    uint32_t counts[TKN_MAX_ENTRY_COUNT];
    uint32_t valueCount = 0; // Of an element
    for (uint32_t fieldIndex = 0; fieldIndex < fieldCount; fieldIndex++)
    {
        lua_rawgeti(pLuaState, fieldsIndex, fieldIndex + 1);
        names[fieldIndex] = checkFieldString(pLuaState, -1, "name");
        counts[fieldIndex] = (uint32_t)checkFieldInteger(pLuaState, -1, "count");
        valueCount += counts[fieldIndex];
        lua_pop(pLuaState, 1);
    }
    uint32_t elementCount = 0 == fieldCount ? 0 : getValueCount(pLuaState, dataIndex, names[0]) / counts[0];
    double *values = lua_newuserdatauv(pLuaState, sizeof(double) * valueCount * elementCount, 0);
    uint32_t firstValue = 0; // Of the field, in an element
    for (uint32_t fieldIndex = 0; fieldIndex < fieldCount; fieldIndex++)
    {
        uint32_t count = counts[fieldIndex];
        luaL_argcheck(pLuaState, getValueCount(pLuaState, dataIndex, names[fieldIndex]) == elementCount * count, dataIndex, names[fieldIndex]);
        lua_getfield(pLuaState, dataIndex, names[fieldIndex]);
        int fieldValuesIndex = lua_gettop(pLuaState);
        for (uint32_t elementIndex = 0; elementIndex < elementCount; elementIndex++)
        {
            for (uint32_t componentIndex = 0; componentIndex < count; componentIndex++)
            {
                if (lua_istable(pLuaState, fieldValuesIndex))
                {
                    lua_rawgeti(pLuaState, fieldValuesIndex, elementIndex * count + componentIndex + 1);
                }
                else
                {
                    lua_pushvalue(pLuaState, fieldValuesIndex);
                }
                // An integer as itself: lua_Number may be a float (LUA_32BITS), which would round a u32 as 0xCCFFFFFF
                values[elementIndex * valueCount + firstValue + componentIndex] = lua_isinteger(pLuaState, -1) ? (double)lua_tointeger(pLuaState, -1) : (double)luaL_checknumber(pLuaState, -1);
                lua_pop(pLuaState, 1);
            }
        }
        lua_pop(pLuaState, 1);
        firstValue += count;
    }
    *pElementCount = elementCount;
    return values;
}

// The list of integers at indicesIndex, pushed onto the stack; returns their count
static uint32_t pushIndices(lua_State *pLuaState, int indicesIndex, uint32_t **pIndices)
{
    luaL_checktype(pLuaState, indicesIndex, LUA_TTABLE);
    uint32_t indexCount = (uint32_t)luaL_len(pLuaState, indicesIndex);
    uint32_t *indices = lua_newuserdatauv(pLuaState, sizeof(uint32_t) * indexCount, 0);
    for (uint32_t indexIndex = 0; indexIndex < indexCount; indexIndex++)
    {
        lua_rawgeti(pLuaState, indicesIndex, indexIndex + 1);
        indices[indexIndex] = (uint32_t)luaL_checkinteger(pLuaState, -1);
        lua_pop(pLuaState, 1);
    }
    *pIndices = indices;
    return indexCount;
}

// tkn.tknCreateFormatPtr(pTknGfx, {{name, type, count}, ...})
static int luaCreateFormatPtr(lua_State *pLuaState)
{
    uint32_t fieldCount = checkListLength(pLuaState, 2);
    uint32_t types[TKN_MAX_ENTRY_COUNT];
    uint32_t counts[TKN_MAX_ENTRY_COUNT];
    for (uint32_t fieldIndex = 0; fieldIndex < fieldCount; fieldIndex++)
    {
        lua_rawgeti(pLuaState, 2, fieldIndex + 1);
        checkFieldString(pLuaState, -1, "name");
        types[fieldIndex] = (uint32_t)checkFieldInteger(pLuaState, -1, "type");
        counts[fieldIndex] = (uint32_t)checkFieldInteger(pLuaState, -1, "count");
        lua_pop(pLuaState, 1);
    }
    void *pFormat = tknCreateFormatPtr(lua_touserdata(pLuaState, 1), fieldCount, types, counts);
    setFields(pLuaState, pFormat, 2);
    lua_pushlightuserdata(pLuaState, pFormat);
    return 1;
}

static int luaDestroyFormatPtr(lua_State *pLuaState)
{
    void *pFormat = lua_touserdata(pLuaState, 2);
    lua_pushnil(pLuaState);
    setFields(pLuaState, pFormat, lua_gettop(pLuaState));
    tknDestroyFormatPtr(lua_touserdata(pLuaState, 1), pFormat);
    return 0;
}

// pBuffer, made with the format whose fields are at fieldsIndex, gets them and is pushed
static void pushBufferWithFields(lua_State *pLuaState, void *pBuffer, int fieldsIndex)
{
    setFields(pLuaState, pBuffer, fieldsIndex);
    lua_pushlightuserdata(pLuaState, pBuffer);
}

// The buffer at bufferIndex is destroyed: it loses its fields
static void forgetBuffer(lua_State *pLuaState, int bufferIndex)
{
    lua_pushnil(pLuaState);
    setFields(pLuaState, lua_touserdata(pLuaState, bufferIndex), lua_gettop(pLuaState));
    lua_pop(pLuaState, 1);
}

// ───────────── Attachment ─────────────
static int luaGetSwapchainAttachmentPtr(lua_State *pLuaState)
{
    lua_pushlightuserdata(pLuaState, tknGetSwapchainAttachmentPtr(lua_touserdata(pLuaState, 1)));
    return 1;
}

static int luaCreateAttachmentPtr(lua_State *pLuaState)
{
    uint32_t textureFormat = (uint32_t)luaL_checkinteger(pLuaState, 2);
    lua_pushlightuserdata(pLuaState, tknCreateAttachmentPtr(lua_touserdata(pLuaState, 1), textureFormat));
    return 1;
}

static int luaDestroyAttachmentPtr(lua_State *pLuaState)
{
    tknDestroyAttachmentPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2));
    return 0;
}

// ───────────── Uniform buffer ─────────────
// tkn.tknCreateUniformBufferPtr(pTknGfx, pFormat)
static int luaCreateUniformBufferPtr(lua_State *pLuaState)
{
    int fieldsIndex = pushFields(pLuaState, lua_touserdata(pLuaState, 2));
    pushBufferWithFields(pLuaState, tknCreateUniformBufferPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2)), fieldsIndex);
    return 1;
}

static int luaDestroyUniformBufferPtr(lua_State *pLuaState)
{
    forgetBuffer(pLuaState, 2);
    tknDestroyUniformBufferPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2));
    return 0;
}

// tkn.tknUpdateUniformBufferPtr(pTknGfx, pUniformBuffer, data): data is one element
static int luaUpdateUniformBufferPtr(lua_State *pLuaState)
{
    uint32_t elementCount;
    double *values = pushValues(pLuaState, pushFields(pLuaState, lua_touserdata(pLuaState, 2)), 3, &elementCount);
    luaL_argcheck(pLuaState, 1 == elementCount, 3, "not one element");
    tknUpdateUniformBufferPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2), values);
    return 0;
}

// ───────────── Shader ─────────────
// tkn.tknGetShaderFormat()
static int luaGetShaderFormat(lua_State *pLuaState)
{
    lua_pushstring(pLuaState, tknGetShaderFormat());
    return 1;
}

// tkn.tknCreateShaderPtr(pTknGfx, code)
static int luaCreateShaderPtr(lua_State *pLuaState)
{
    size_t codeSize;
    const char *code = luaL_checklstring(pLuaState, 2, &codeSize);
    lua_pushlightuserdata(pLuaState, tknCreateShaderPtr(lua_touserdata(pLuaState, 1), code, (uint32_t)codeSize));
    return 1;
}

static int luaDestroyShaderPtr(lua_State *pLuaState)
{
    tknDestroyShaderPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2));
    return 0;
}

// ───────────── Bind group ─────────────
// tkn.tknCreateBindGroupLayoutPtr(pTknGfx, {pShader, ...}, group)
static int luaCreateBindGroupLayoutPtr(lua_State *pLuaState)
{
    uint32_t shaderCount = checkListLength(pLuaState, 2);
    void *shaderPtrs[TKN_MAX_ENTRY_COUNT];
    for (uint32_t shaderIndex = 0; shaderIndex < shaderCount; shaderIndex++)
    {
        lua_rawgeti(pLuaState, 2, shaderIndex + 1);
        shaderPtrs[shaderIndex] = lua_touserdata(pLuaState, -1);
        lua_pop(pLuaState, 1);
    }
    uint32_t group = (uint32_t)luaL_checkinteger(pLuaState, 3);
    lua_pushlightuserdata(pLuaState, tknCreateBindGroupLayoutPtr(lua_touserdata(pLuaState, 1), shaderCount, shaderPtrs, group));
    return 1;
}

static int luaDestroyBindGroupLayoutPtr(lua_State *pLuaState)
{
    tknDestroyBindGroupLayoutPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2));
    return 0;
}

// tkn.tknCreateBindGroupPtr(pTknGfx, pBindGroupLayout, {{binding, pResource}, ...})
static int luaCreateBindGroupPtr(lua_State *pLuaState)
{
    uint32_t entryCount = checkListLength(pLuaState, 3);
    uint32_t bindings[TKN_MAX_ENTRY_COUNT];
    void *resourcePtrs[TKN_MAX_ENTRY_COUNT];
    for (uint32_t entryIndex = 0; entryIndex < entryCount; entryIndex++)
    {
        lua_rawgeti(pLuaState, 3, entryIndex + 1);
        int entryTableIndex = lua_gettop(pLuaState);
        bindings[entryIndex] = (uint32_t)checkFieldInteger(pLuaState, entryTableIndex, "binding");
        resourcePtrs[entryIndex] = getFieldPointer(pLuaState, entryTableIndex, "pResource");
        lua_pop(pLuaState, 1);
    }
    lua_pushlightuserdata(pLuaState, tknCreateBindGroupPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2), entryCount, bindings, resourcePtrs));
    return 1;
}

static int luaDestroyBindGroupPtr(lua_State *pLuaState)
{
    tknDestroyBindGroupPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2));
    return 0;
}

// ───────────── Mesh and instance ─────────────
// tkn.tknCreateMeshPtr(pTknGfx, pVertexFormat, vertices, indexFormat, indices): indices is a list
static int luaCreateMeshPtr(lua_State *pLuaState)
{
    int fieldsIndex = pushFields(pLuaState, lua_touserdata(pLuaState, 2));
    uint32_t vertexCount;
    double *vertices = pushValues(pLuaState, fieldsIndex, 3, &vertexCount);
    uint32_t *indices;
    uint32_t indexCount = pushIndices(pLuaState, 5, &indices);
    void *pMesh = tknCreateMeshPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2), vertexCount, vertices, (uint32_t)luaL_checkinteger(pLuaState, 4), indexCount, indices);
    pushBufferWithFields(pLuaState, pMesh, fieldsIndex);
    return 1;
}

static int luaDestroyMeshPtr(lua_State *pLuaState)
{
    forgetBuffer(pLuaState, 2);
    tknDestroyMeshPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2));
    return 0;
}

// tkn.tknUpdateMeshPtr(pTknGfx, pMesh, vertices, indices)
static int luaUpdateMeshPtr(lua_State *pLuaState)
{
    uint32_t vertexCount;
    double *vertices = pushValues(pLuaState, pushFields(pLuaState, lua_touserdata(pLuaState, 2)), 3, &vertexCount);
    uint32_t *indices;
    uint32_t indexCount = pushIndices(pLuaState, 4, &indices);
    tknUpdateMeshPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2), vertexCount, vertices, indexCount, indices);
    return 0;
}

// tkn.tknCreateInstancePtr(pTknGfx, pInstanceFormat, instances)
static int luaCreateInstancePtr(lua_State *pLuaState)
{
    int fieldsIndex = pushFields(pLuaState, lua_touserdata(pLuaState, 2));
    uint32_t instanceCount;
    double *instances = pushValues(pLuaState, fieldsIndex, 3, &instanceCount);
    pushBufferWithFields(pLuaState, tknCreateInstancePtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2), instanceCount, instances), fieldsIndex);
    return 1;
}

static int luaDestroyInstancePtr(lua_State *pLuaState)
{
    forgetBuffer(pLuaState, 2);
    tknDestroyInstancePtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2));
    return 0;
}

// tkn.tknUpdateInstancePtr(pTknGfx, pInstance, instanceCount, firstInstance, instances): firstInstance counts from 0,
// as the instance index in WGSL; the instances given are written from it
static int luaUpdateInstancePtr(lua_State *pLuaState)
{
    uint32_t writeCount;
    double *instances = pushValues(pLuaState, pushFields(pLuaState, lua_touserdata(pLuaState, 2)), 5, &writeCount);
    tknUpdateInstancePtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2), (uint32_t)luaL_checkinteger(pLuaState, 3), (uint32_t)luaL_checkinteger(pLuaState, 4), writeCount, instances);
    return 0;
}

// ───────────── Pipeline ─────────────
// The operation, source and destination factors of the blend component table[key], {operation, srcFactor, dstFactor}
static void getFieldBlendComponent(lua_State *pLuaState, int tableIndex, const char *key, uint32_t *blendComponent)
{
    lua_getfield(pLuaState, tableIndex, key);
    luaL_argcheck(pLuaState, lua_istable(pLuaState, -1), tableIndex, key);
    int componentIndex = lua_gettop(pLuaState);
    blendComponent[0] = (uint32_t)checkFieldInteger(pLuaState, componentIndex, "operation");
    blendComponent[1] = (uint32_t)checkFieldInteger(pLuaState, componentIndex, "srcFactor");
    blendComponent[2] = (uint32_t)checkFieldInteger(pLuaState, componentIndex, "dstFactor");
    lua_pop(pLuaState, 1);
}

// tkn.tknCreatePipelinePtr(pTknGfx, {pShader, vertexEntryPoint, fragmentEntryPoint, pVertexFormat = nil, pInstanceFormat = nil,
//     bindGroupLayoutPtrs, colorTargets = {{pAttachment, blend = nil}, ...}, cullMode, pDepthStencilAttachment = nil,
//     depthWriteEnabled = false, depthCompareFunction = ALWAYS, stencilCompareFunction = ALWAYS, stencilPassOperation = KEEP}):
//     a blend is {color = {operation, srcFactor, dstFactor}, alpha = {...}}, as WebGPU's GPUBlendState
static int luaCreatePipelinePtr(lua_State *pLuaState)
{
    luaL_checktype(pLuaState, 2, LUA_TTABLE);
    void *pVertexFormat = getFieldPointer(pLuaState, 2, "pVertexFormat");
    void *pInstanceFormat = getFieldPointer(pLuaState, 2, "pInstanceFormat");
    if (NULL != pVertexFormat)
    {
        pushFields(pLuaState, pVertexFormat); // Only checks it is a format
    }
    if (NULL != pInstanceFormat)
    {
        pushFields(pLuaState, pInstanceFormat);
    }
    void *bindGroupLayoutPtrs[TKN_MAX_ENTRY_COUNT];
    uint32_t bindGroupLayoutCount = getFieldPointers(pLuaState, 2, "bindGroupLayoutPtrs", bindGroupLayoutPtrs);
    lua_getfield(pLuaState, 2, "colorTargets");
    int colorTargetsIndex = lua_gettop(pLuaState);
    uint32_t colorAttachmentCount = checkListLength(pLuaState, colorTargetsIndex);
    void *colorAttachmentPtrs[TKN_MAX_ENTRY_COUNT];
    bool blendEnableds[TKN_MAX_ENTRY_COUNT];
    uint32_t blends[6 * TKN_MAX_ENTRY_COUNT] = {0};
    for (uint32_t attachmentIndex = 0; attachmentIndex < colorAttachmentCount; attachmentIndex++)
    {
        lua_rawgeti(pLuaState, colorTargetsIndex, attachmentIndex + 1);
        int targetIndex = lua_gettop(pLuaState);
        colorAttachmentPtrs[attachmentIndex] = getFieldPointer(pLuaState, targetIndex, "pAttachment");
        lua_getfield(pLuaState, targetIndex, "blend");
        int blendIndex = lua_gettop(pLuaState);
        blendEnableds[attachmentIndex] = !lua_isnil(pLuaState, blendIndex);
        if (blendEnableds[attachmentIndex])
        {
            getFieldBlendComponent(pLuaState, blendIndex, "color", &blends[6 * attachmentIndex]);
            getFieldBlendComponent(pLuaState, blendIndex, "alpha", &blends[6 * attachmentIndex + 3]);
        }
        lua_pop(pLuaState, 2); // The blend and the target
    }
    lua_pop(pLuaState, 1); // colorTargets
    lua_getfield(pLuaState, 2, "depthWriteEnabled");
    bool depthWriteEnabled = lua_toboolean(pLuaState, -1);
    lua_pop(pLuaState, 1);
    void *pPipeline = tknCreatePipelinePtr(lua_touserdata(pLuaState, 1),
                                           getFieldPointer(pLuaState, 2, "pShader"),
                                           checkFieldString(pLuaState, 2, "vertexEntryPoint"),
                                           checkFieldString(pLuaState, 2, "fragmentEntryPoint"),
                                           pVertexFormat, pInstanceFormat,
                                           bindGroupLayoutCount, bindGroupLayoutPtrs,
                                           colorAttachmentCount, colorAttachmentPtrs, blendEnableds, blends,
                                           (uint32_t)checkFieldInteger(pLuaState, 2, "cullMode"),
                                           getFieldPointer(pLuaState, 2, "pDepthStencilAttachment"), depthWriteEnabled,
                                           (uint32_t)optFieldInteger(pLuaState, 2, "depthCompareFunction", TKN_COMPARE_FUNCTION_ALWAYS),
                                           (uint32_t)optFieldInteger(pLuaState, 2, "stencilCompareFunction", TKN_COMPARE_FUNCTION_ALWAYS),
                                           (uint32_t)optFieldInteger(pLuaState, 2, "stencilPassOperation", TKN_STENCIL_OPERATION_KEEP));
    lua_pushlightuserdata(pLuaState, pPipeline);
    return 1;
}

static int luaDestroyPipelinePtr(lua_State *pLuaState)
{
    tknDestroyPipelinePtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2));
    return 0;
}

// ───────────── Command recording ─────────────
// tkn.tknBeginRenderPassPtr(pTknGfx, {colorAttachments = {{pAttachment, loadOp, storeOp, clearColor = {r, g, b, a}}, ...},
//     pDepthStencilAttachment = nil, depthLoadOp = LOAD, depthStoreOp = STORE, depthClearValue = 0, stencilLoadOp = LOAD,
//     stencilStoreOp = STORE, stencilClearValue = 0}): clearColor is only read with TKN_LOAD_OP_CLEAR, as WebGPU's clearValue
static int luaBeginRenderPassPtr(lua_State *pLuaState)
{
    luaL_checktype(pLuaState, 2, LUA_TTABLE);
    lua_getfield(pLuaState, 2, "colorAttachments");
    int colorAttachmentsIndex = lua_gettop(pLuaState);
    uint32_t colorAttachmentCount = checkListLength(pLuaState, colorAttachmentsIndex);
    void *colorAttachmentPtrs[TKN_MAX_ENTRY_COUNT];
    uint32_t colorLoadOps[TKN_MAX_ENTRY_COUNT];
    uint32_t colorStoreOps[TKN_MAX_ENTRY_COUNT];
    float clearColors[TKN_MAX_ENTRY_COUNT * 4] = {0}; // Read only for the attachments cleared
    for (uint32_t attachmentIndex = 0; attachmentIndex < colorAttachmentCount; attachmentIndex++)
    {
        lua_rawgeti(pLuaState, colorAttachmentsIndex, attachmentIndex + 1);
        int attachmentTableIndex = lua_gettop(pLuaState);
        colorAttachmentPtrs[attachmentIndex] = getFieldPointer(pLuaState, attachmentTableIndex, "pAttachment");
        colorLoadOps[attachmentIndex] = (uint32_t)checkFieldInteger(pLuaState, attachmentTableIndex, "loadOp");
        colorStoreOps[attachmentIndex] = (uint32_t)checkFieldInteger(pLuaState, attachmentTableIndex, "storeOp");
        if (TKN_LOAD_OP_CLEAR == colorLoadOps[attachmentIndex])
        {
            lua_getfield(pLuaState, attachmentTableIndex, "clearColor");
            for (int componentIndex = 0; componentIndex < 4; componentIndex++)
            {
                lua_rawgeti(pLuaState, -1, componentIndex + 1);
                clearColors[attachmentIndex * 4 + componentIndex] = (float)luaL_checknumber(pLuaState, -1);
                lua_pop(pLuaState, 1);
            }
            lua_pop(pLuaState, 1); // clearColor
        }
        lua_pop(pLuaState, 1); // The attachment table
    }
    lua_pop(pLuaState, 1); // colorAttachments
    lua_getfield(pLuaState, 2, "depthClearValue");
    float depthClearValue = (float)luaL_optnumber(pLuaState, -1, 0.0);
    lua_pop(pLuaState, 1);
    tknBeginRenderPassPtr(lua_touserdata(pLuaState, 1),
                          colorAttachmentCount, colorAttachmentPtrs, colorLoadOps, colorStoreOps, clearColors,
                          getFieldPointer(pLuaState, 2, "pDepthStencilAttachment"),
                          (uint32_t)optFieldInteger(pLuaState, 2, "depthLoadOp", TKN_LOAD_OP_LOAD),
                          (uint32_t)optFieldInteger(pLuaState, 2, "depthStoreOp", TKN_STORE_OP_STORE),
                          depthClearValue,
                          (uint32_t)optFieldInteger(pLuaState, 2, "stencilLoadOp", TKN_LOAD_OP_LOAD),
                          (uint32_t)optFieldInteger(pLuaState, 2, "stencilStoreOp", TKN_STORE_OP_STORE),
                          (uint32_t)optFieldInteger(pLuaState, 2, "stencilClearValue", 0));
    return 0;
}

static int luaEndRenderPassPtr(lua_State *pLuaState)
{
    tknEndRenderPassPtr(lua_touserdata(pLuaState, 1));
    return 0;
}

static int luaSetPipelinePtr(lua_State *pLuaState)
{
    tknSetPipelinePtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2));
    return 0;
}

// ───────────── Fonts ─────────────
static int luaCreateFontLibraryPtr(lua_State *pLuaState)
{
    lua_pushlightuserdata(pLuaState, tknCreateFontLibraryPtr());
    return 1;
}

// tkn.tknDestroyFontLibraryPtr(pFontLibrary, pTknGfx): destroys its fonts too
static int luaDestroyFontLibraryPtr(lua_State *pLuaState)
{
    tknDestroyFontLibraryPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2));
    return 0;
}

// tkn.tknCreateFontPtr(pFontLibrary, pTknGfx, fontPaths, fontSize, atlasLength, boldStrengths = nil) -> pFont, pTexture,
//     maxAscender, minDescender: the glyphs of the first of fontPaths that has them, in pTexture, an R8 atlas of
//     atlasLength x atlasLength; boldStrengths, in 26.6 pixels, one per font
static int luaCreateFontPtr(lua_State *pLuaState)
{
    luaL_checktype(pLuaState, 3, LUA_TTABLE);
    uint32_t fontPathCount = checkListLength(pLuaState, 3);
    const char *fontPaths[TKN_MAX_ENTRY_COUNT];
    int32_t boldStrengths[TKN_MAX_ENTRY_COUNT];
    bool hasBoldStrengths = !lua_isnoneornil(pLuaState, 6);
    for (uint32_t fontIndex = 0; fontIndex < fontPathCount; fontIndex++)
    {
        lua_rawgeti(pLuaState, 3, fontIndex + 1);
        fontPaths[fontIndex] = luaL_checkstring(pLuaState, -1); // Valid while the table holds it
        lua_pop(pLuaState, 1);
        if (hasBoldStrengths)
        {
            lua_rawgeti(pLuaState, 6, fontIndex + 1);
            boldStrengths[fontIndex] = (int32_t)luaL_checkinteger(pLuaState, -1);
            lua_pop(pLuaState, 1);
        }
    }
    void *pTexture;
    int32_t maxAscender;
    int32_t minDescender;
    void *pFont = tknCreateFontPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2), fontPathCount, fontPaths,
                                   (uint32_t)luaL_checkinteger(pLuaState, 4), (uint32_t)luaL_checkinteger(pLuaState, 5),
                                   hasBoldStrengths ? boldStrengths : NULL, &pTexture, &maxAscender, &minDescender);
    if (NULL == pFont)
    {
        return luaL_error(pLuaState, "Cannot load the fonts");
    }
    lua_pushlightuserdata(pLuaState, pFont);
    lua_pushlightuserdata(pLuaState, pTexture);
    lua_pushinteger(pLuaState, maxAscender);
    lua_pushinteger(pLuaState, minDescender);
    return 4;
}

// tkn.tknDestroyFontPtr(pFontLibrary, pFont, pTknGfx)
static int luaDestroyFontPtr(lua_State *pLuaState)
{
    tknDestroyFontPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2), lua_touserdata(pLuaState, 3));
    return 0;
}

// tkn.tknFlushFontPtr(pFont, pTknGfx): uploads the glyphs loaded since the last flush
static int luaFlushFontPtr(lua_State *pLuaState)
{
    tknFlushFontPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2));
    return 0;
}

// tkn.tknLoadChar(pFont, unicode) -> hasLoaded, x, y, width, height, bearingX, bearingY, advance, or nil if no font
//     renders it: hasLoaded false means it is new, to be flushed
static int luaLoadChar(lua_State *pLuaState)
{
    bool hasLoaded;
    uint32_t x, y, width, height, advance;
    int32_t bearingX, bearingY;
    if (!tknLoadCharPtr(lua_touserdata(pLuaState, 1), (uint32_t)luaL_checkinteger(pLuaState, 2), &hasLoaded, &x, &y, &width, &height, &bearingX, &bearingY, &advance))
    {
        lua_pushnil(pLuaState);
        return 1;
    }
    lua_pushboolean(pLuaState, hasLoaded);
    lua_pushinteger(pLuaState, x);
    lua_pushinteger(pLuaState, y);
    lua_pushinteger(pLuaState, width);
    lua_pushinteger(pLuaState, height);
    lua_pushinteger(pLuaState, bearingX);
    lua_pushinteger(pLuaState, bearingY);
    lua_pushinteger(pLuaState, advance);
    return 8;
}

static int luaSetStencilReferencePtr(lua_State *pLuaState)
{
    tknSetStencilReferencePtr(lua_touserdata(pLuaState, 1), (uint32_t)luaL_checkinteger(pLuaState, 2));
    return 0;
}

static int luaSetBindGroupPtr(lua_State *pLuaState)
{
    tknSetBindGroupPtr(lua_touserdata(pLuaState, 1), (uint32_t)luaL_checkinteger(pLuaState, 2), lua_touserdata(pLuaState, 3));
    return 0;
}

// tkn.tknDrawPtr(pTknGfx, vertexCount, instanceCount = 1)
static int luaDrawPtr(lua_State *pLuaState)
{
    tknDrawPtr(lua_touserdata(pLuaState, 1), (uint32_t)luaL_checkinteger(pLuaState, 2), (uint32_t)luaL_optinteger(pLuaState, 3, 1));
    return 0;
}

// tkn.tknDrawMeshPtr(pTknGfx, pMesh, pInstance = nil)
static int luaDrawMeshPtr(lua_State *pLuaState)
{
    tknDrawMeshPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2), lua_touserdata(pLuaState, 3));
    return 0;
}

void tknRegisterLuaBindings(lua_State *pLuaState)
{
    const luaL_Reg functions[] = {
        {"tknGetSwapchainAttachmentPtr", luaGetSwapchainAttachmentPtr},
        {"tknCreateAttachmentPtr", luaCreateAttachmentPtr},
        {"tknDestroyAttachmentPtr", luaDestroyAttachmentPtr},
        {"tknCreateTexturePtrWithPath", luaCreateTexturePtrWithPath},
        {"tknDestroyTexturePtr", luaDestroyTexturePtr},
        {"tknCreateSamplerPtr", luaCreateSamplerPtr},
        {"tknDestroySamplerPtr", luaDestroySamplerPtr},
        {"tknCreateFormatPtr", luaCreateFormatPtr},
        {"tknDestroyFormatPtr", luaDestroyFormatPtr},
        {"tknCreateUniformBufferPtr", luaCreateUniformBufferPtr},
        {"tknDestroyUniformBufferPtr", luaDestroyUniformBufferPtr},
        {"tknUpdateUniformBufferPtr", luaUpdateUniformBufferPtr},
        {"tknGetShaderFormat", luaGetShaderFormat},
        {"tknCreateShaderPtr", luaCreateShaderPtr},
        {"tknDestroyShaderPtr", luaDestroyShaderPtr},
        {"tknCreateBindGroupLayoutPtr", luaCreateBindGroupLayoutPtr},
        {"tknDestroyBindGroupLayoutPtr", luaDestroyBindGroupLayoutPtr},
        {"tknCreateBindGroupPtr", luaCreateBindGroupPtr},
        {"tknDestroyBindGroupPtr", luaDestroyBindGroupPtr},
        {"tknCreateMeshPtr", luaCreateMeshPtr},
        {"tknDestroyMeshPtr", luaDestroyMeshPtr},
        {"tknUpdateMeshPtr", luaUpdateMeshPtr},
        {"tknCreateInstancePtr", luaCreateInstancePtr},
        {"tknDestroyInstancePtr", luaDestroyInstancePtr},
        {"tknUpdateInstancePtr", luaUpdateInstancePtr},
        {"tknCreatePipelinePtr", luaCreatePipelinePtr},
        {"tknDestroyPipelinePtr", luaDestroyPipelinePtr},
        {"tknBeginRenderPassPtr", luaBeginRenderPassPtr},
        {"tknEndRenderPassPtr", luaEndRenderPassPtr},
        {"tknSetPipelinePtr", luaSetPipelinePtr},
        {"tknSetStencilReferencePtr", luaSetStencilReferencePtr},
        {"tknCreateFontLibraryPtr", luaCreateFontLibraryPtr},
        {"tknDestroyFontLibraryPtr", luaDestroyFontLibraryPtr},
        {"tknCreateFontPtr", luaCreateFontPtr},
        {"tknDestroyFontPtr", luaDestroyFontPtr},
        {"tknFlushFontPtr", luaFlushFontPtr},
        {"tknLoadChar", luaLoadChar},
        {"tknSetBindGroupPtr", luaSetBindGroupPtr},
        {"tknDrawPtr", luaDrawPtr},
        {"tknDrawMeshPtr", luaDrawMeshPtr},
        {NULL, NULL},
    };
    lua_newtable(pLuaState);
    lua_setfield(pLuaState, LUA_REGISTRYINDEX, formatFieldsKey);
    luaL_newlib(pLuaState, functions);
    lua_setglobal(pLuaState, "tkn");
}
