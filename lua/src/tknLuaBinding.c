// Lua calls mirror tknGfx.h: pointers are light userdata, enums are plain numbers (named in assets/lua/tknConstants.lua),
// and parameters that tknGfx takes as parallel arrays are given as one table per entry.
#include "tknLuaBinding.h"
#include "lauxlib.h"
#include "tknGfx.h"

#define TKN_MAX_ENTRY_COUNT 16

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
// tkn.tknCreateUniformBufferPtr(pTknGfx, size)
static int luaCreateUniformBufferPtr(lua_State *pLuaState)
{
    uint32_t size = (uint32_t)luaL_checkinteger(pLuaState, 2);
    lua_pushlightuserdata(pLuaState, tknCreateUniformBufferPtr(lua_touserdata(pLuaState, 1), size));
    return 1;
}

static int luaDestroyUniformBufferPtr(lua_State *pLuaState)
{
    tknDestroyUniformBufferPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2));
    return 0;
}

// tkn.tknUpdateUniformBufferPtr(pTknGfx, pUniformBuffer, data): data is a binary string (string.pack) in the WGSL layout
static int luaUpdateUniformBufferPtr(lua_State *pLuaState)
{
    size_t size;
    const char *data = luaL_checklstring(pLuaState, 3, &size);
    tknUpdateUniformBufferPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2), data, (uint32_t)size);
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

// ───────────── Mesh ─────────────
// tkn.tknCreateMeshPtr(pTknGfx, vertices, indexFormat, indices, indexCount): vertices and indices are binary strings (string.pack)
static int luaCreateMeshPtr(lua_State *pLuaState)
{
    size_t verticesSize;
    const char *vertices = luaL_checklstring(pLuaState, 2, &verticesSize);
    uint32_t indexFormat = (uint32_t)luaL_checkinteger(pLuaState, 3);
    const char *indices = luaL_checkstring(pLuaState, 4);
    lua_pushlightuserdata(pLuaState, tknCreateMeshPtr(lua_touserdata(pLuaState, 1), vertices, (uint32_t)verticesSize, indexFormat, indices, (uint32_t)luaL_checkinteger(pLuaState, 5)));
    return 1;
}

static int luaDestroyMeshPtr(lua_State *pLuaState)
{
    tknDestroyMeshPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2));
    return 0;
}

// tkn.tknUpdateMeshPtr(pTknGfx, pMesh, vertices, indices, indexCount): binary strings, indices of the mesh's index format
static int luaUpdateMeshPtr(lua_State *pLuaState)
{
    size_t verticesSize;
    const char *vertices = luaL_checklstring(pLuaState, 3, &verticesSize);
    const char *indices = luaL_checkstring(pLuaState, 4);
    tknUpdateMeshPtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2), vertices, (uint32_t)verticesSize, indices, (uint32_t)luaL_checkinteger(pLuaState, 5));
    return 0;
}

// tkn.tknUpdateInstancePtr(pTknGfx, pInstance, instances, instanceCount): instances is a binary string
static int luaUpdateInstancePtr(lua_State *pLuaState)
{
    size_t instancesSize;
    const char *instances = luaL_checklstring(pLuaState, 3, &instancesSize);
    tknUpdateInstancePtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2), instances, (uint32_t)instancesSize, (uint32_t)luaL_checkinteger(pLuaState, 4));
    return 0;
}

// tkn.tknCreateInstancePtr(pTknGfx, instances, instanceCount): instances is a binary string (string.pack)
static int luaCreateInstancePtr(lua_State *pLuaState)
{
    size_t instancesSize;
    const char *instances = luaL_checklstring(pLuaState, 2, &instancesSize);
    lua_pushlightuserdata(pLuaState, tknCreateInstancePtr(lua_touserdata(pLuaState, 1), instances, (uint32_t)instancesSize, (uint32_t)luaL_checkinteger(pLuaState, 3)));
    return 1;
}

static int luaDestroyInstancePtr(lua_State *pLuaState)
{
    tknDestroyInstancePtr(lua_touserdata(pLuaState, 1), lua_touserdata(pLuaState, 2));
    return 0;
}

// ───────────── Pipeline ─────────────
// A buffer layout {arrayStride, {shaderLocation, format, offset}, ...}, as WebGPU's GPUVertexBufferLayout, appended to the
// attribute arrays at firstAttribute; a nil layout has no attributes. Returns the attribute count; *pArrayStride gets the stride.
static uint32_t getFieldBufferLayout(lua_State *pLuaState, int tableIndex, const char *key, uint32_t firstAttribute, uint32_t *pArrayStride, uint32_t *attributeLocations, uint32_t *attributeFormats, uint32_t *attributeOffsets)
{
    lua_getfield(pLuaState, tableIndex, key);
    int layoutIndex = lua_gettop(pLuaState);
    uint32_t attributeCount = 0;
    *pArrayStride = 0;
    if (!lua_isnil(pLuaState, layoutIndex))
    {
        attributeCount = checkListLength(pLuaState, layoutIndex);
        luaL_argcheck(pLuaState, firstAttribute + attributeCount <= TKN_MAX_ENTRY_COUNT, tableIndex, key);
        *pArrayStride = (uint32_t)checkFieldInteger(pLuaState, layoutIndex, "arrayStride");
        for (uint32_t attributeIndex = firstAttribute; attributeIndex < firstAttribute + attributeCount; attributeIndex++)
        {
            lua_rawgeti(pLuaState, layoutIndex, attributeIndex - firstAttribute + 1);
            int attributeTableIndex = lua_gettop(pLuaState);
            attributeLocations[attributeIndex] = (uint32_t)checkFieldInteger(pLuaState, attributeTableIndex, "shaderLocation");
            attributeFormats[attributeIndex] = (uint32_t)checkFieldInteger(pLuaState, attributeTableIndex, "format");
            attributeOffsets[attributeIndex] = (uint32_t)checkFieldInteger(pLuaState, attributeTableIndex, "offset");
            lua_pop(pLuaState, 1);
        }
    }
    lua_pop(pLuaState, 1);
    return attributeCount;
}

// tkn.tknCreatePipelinePtr(pTknGfx, {pShader, vertexEntryPoint, fragmentEntryPoint, vertexBufferLayout = nil, instanceBufferLayout = nil,
//     bindGroupLayoutPtrs, colorAttachmentPtrs, cullMode, pDepthAttachment = nil, depthWriteEnabled, depthCompareFunction}):
//     the buffer layouts are those of getFieldBufferLayout; the depth fields are only read with a depth attachment
static int luaCreatePipelinePtr(lua_State *pLuaState)
{
    luaL_checktype(pLuaState, 2, LUA_TTABLE);
    uint32_t attributeLocations[TKN_MAX_ENTRY_COUNT];
    uint32_t attributeFormats[TKN_MAX_ENTRY_COUNT];
    uint32_t attributeOffsets[TKN_MAX_ENTRY_COUNT];
    uint32_t vertexStride;
    uint32_t instanceStride;
    uint32_t vertexAttributeCount = getFieldBufferLayout(pLuaState, 2, "vertexBufferLayout", 0, &vertexStride, attributeLocations, attributeFormats, attributeOffsets);
    uint32_t instanceAttributeCount = getFieldBufferLayout(pLuaState, 2, "instanceBufferLayout", vertexAttributeCount, &instanceStride, attributeLocations, attributeFormats, attributeOffsets);
    void *bindGroupLayoutPtrs[TKN_MAX_ENTRY_COUNT];
    void *colorAttachmentPtrs[TKN_MAX_ENTRY_COUNT];
    uint32_t bindGroupLayoutCount = getFieldPointers(pLuaState, 2, "bindGroupLayoutPtrs", bindGroupLayoutPtrs);
    uint32_t colorAttachmentCount = getFieldPointers(pLuaState, 2, "colorAttachmentPtrs", colorAttachmentPtrs);
    void *pDepthAttachment = getFieldPointer(pLuaState, 2, "pDepthAttachment");
    bool depthWriteEnabled = false;
    uint32_t depthCompareFunction = 0;
    if (NULL != pDepthAttachment)
    {
        lua_getfield(pLuaState, 2, "depthWriteEnabled");
        depthWriteEnabled = lua_toboolean(pLuaState, -1);
        lua_pop(pLuaState, 1);
        depthCompareFunction = (uint32_t)checkFieldInteger(pLuaState, 2, "depthCompareFunction");
    }
    void *pPipeline = tknCreatePipelinePtr(lua_touserdata(pLuaState, 1),
                                           getFieldPointer(pLuaState, 2, "pShader"),
                                           checkFieldString(pLuaState, 2, "vertexEntryPoint"),
                                           checkFieldString(pLuaState, 2, "fragmentEntryPoint"),
                                           vertexAttributeCount, instanceAttributeCount, attributeLocations, attributeFormats, attributeOffsets, vertexStride, instanceStride,
                                           bindGroupLayoutCount, bindGroupLayoutPtrs,
                                           colorAttachmentCount, colorAttachmentPtrs,
                                           (uint32_t)checkFieldInteger(pLuaState, 2, "cullMode"),
                                           pDepthAttachment, depthWriteEnabled, depthCompareFunction);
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
//     pDepthAttachment = nil, depthLoadOp, depthStoreOp, depthClearValue}): the depth fields are only read with a depth attachment
static int luaBeginRenderPassPtr(lua_State *pLuaState)
{
    luaL_checktype(pLuaState, 2, LUA_TTABLE);
    lua_getfield(pLuaState, 2, "colorAttachments");
    int colorAttachmentsIndex = lua_gettop(pLuaState);
    uint32_t colorAttachmentCount = checkListLength(pLuaState, colorAttachmentsIndex);
    void *colorAttachmentPtrs[TKN_MAX_ENTRY_COUNT];
    uint32_t colorLoadOps[TKN_MAX_ENTRY_COUNT];
    uint32_t colorStoreOps[TKN_MAX_ENTRY_COUNT];
    float clearColors[TKN_MAX_ENTRY_COUNT * 4];
    for (uint32_t attachmentIndex = 0; attachmentIndex < colorAttachmentCount; attachmentIndex++)
    {
        lua_rawgeti(pLuaState, colorAttachmentsIndex, attachmentIndex + 1);
        int attachmentTableIndex = lua_gettop(pLuaState);
        colorAttachmentPtrs[attachmentIndex] = getFieldPointer(pLuaState, attachmentTableIndex, "pAttachment");
        colorLoadOps[attachmentIndex] = (uint32_t)checkFieldInteger(pLuaState, attachmentTableIndex, "loadOp");
        colorStoreOps[attachmentIndex] = (uint32_t)checkFieldInteger(pLuaState, attachmentTableIndex, "storeOp");
        lua_getfield(pLuaState, attachmentTableIndex, "clearColor");
        for (int componentIndex = 0; componentIndex < 4; componentIndex++)
        {
            lua_rawgeti(pLuaState, -1, componentIndex + 1);
            clearColors[attachmentIndex * 4 + componentIndex] = (float)luaL_checknumber(pLuaState, -1);
            lua_pop(pLuaState, 1);
        }
        lua_pop(pLuaState, 2); // clearColor and the attachment table
    }
    lua_pop(pLuaState, 1); // colorAttachments
    void *pDepthAttachment = getFieldPointer(pLuaState, 2, "pDepthAttachment");
    uint32_t depthLoadOp = 0;
    uint32_t depthStoreOp = 0;
    float depthClearValue = 0.0f;
    if (NULL != pDepthAttachment)
    {
        depthLoadOp = (uint32_t)checkFieldInteger(pLuaState, 2, "depthLoadOp");
        depthStoreOp = (uint32_t)checkFieldInteger(pLuaState, 2, "depthStoreOp");
        lua_getfield(pLuaState, 2, "depthClearValue");
        depthClearValue = (float)luaL_checknumber(pLuaState, -1);
        lua_pop(pLuaState, 1);
    }
    tknBeginRenderPassPtr(lua_touserdata(pLuaState, 1),
                          colorAttachmentCount, colorAttachmentPtrs, colorLoadOps, colorStoreOps, clearColors,
                          pDepthAttachment, depthLoadOp, depthStoreOp, depthClearValue);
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
        {"tknSetBindGroupPtr", luaSetBindGroupPtr},
        {"tknDrawPtr", luaDrawPtr},
        {"tknDrawMeshPtr", luaDrawMeshPtr},
        {NULL, NULL},
    };
    luaL_newlib(pLuaState, functions);
    lua_setglobal(pLuaState, "tkn");
}
