cmake_minimum_required(VERSION 3.26)
project(TickernelEngine LANGUAGES C)

# Native build: tknGfx on Vulkan (tknGfx/src/vulkan) and the Lua engine. The Web version is built by web/build.sh.
add_subdirectory(tknGfx)
add_subdirectory(lua)
add_custom_target(${PROJECT_NAME} ALL)
add_dependencies(${PROJECT_NAME} TickernelLua)

## Build the shaders from res/wgsl: each <name>.wgsl, its includes (res/wgsl/include) expanded, is written to
## assets/wgslShaders, which the Web runs, then compiled to SPIR-V (assets/spvShaders) with tools of the environment like glslc:
## - tint, the WGSL compiler of Chrome (https://dawn.googlesource.com/dawn, src/tint), compiles one entry point per module
## - spirv-link (Vulkan SDK) joins them, so each shader is one module holding every entry point, as on the Web
find_program(TINT tint REQUIRED)
find_program(SPIRV_LINK spirv-link REQUIRED)
set(WGSL_SOURCE_DIR ${CMAKE_SOURCE_DIR}/res/wgsl)
set(WGSL_SHADER_DIR ${CMAKE_SOURCE_DIR}/assets/wgslShaders)
set(SPV_SHADER_DIR ${CMAKE_SOURCE_DIR}/assets/spvShaders)
file(MAKE_DIRECTORY ${WGSL_SHADER_DIR} ${SPV_SHADER_DIR} ${CMAKE_BINARY_DIR}/shaders)
file(GLOB WGSL_SOURCE_FILES CONFIGURE_DEPENDS ${WGSL_SOURCE_DIR}/*.wgsl)
file(GLOB WGSL_INCLUDE_FILES CONFIGURE_DEPENDS ${WGSL_SOURCE_DIR}/include/*.wgsl)
set(SPIRV_FILES)
foreach(WGSL_SOURCE_FILE ${WGSL_SOURCE_FILES})
    get_filename_component(SHADER_NAME ${WGSL_SOURCE_FILE} NAME_WE)
    set(WGSL_FILE ${WGSL_SHADER_DIR}/${SHADER_NAME}.wgsl)
    # Entry points: the functions marked @vertex, @fragment or @compute, which the includes do not declare
    file(READ ${WGSL_SOURCE_FILE} WGSL_CODE)
    string(REGEX MATCHALL "@(vertex|fragment|compute)[ \t\r\n]+fn[ \t]+[A-Za-z_][A-Za-z0-9_]*" ENTRY_POINT_MATCHES "${WGSL_CODE}")
    set(ENTRY_POINT_SPIRV_FILES)
    set(TINT_COMMANDS)
    foreach(ENTRY_POINT_MATCH ${ENTRY_POINT_MATCHES})
        string(REGEX REPLACE ".*fn[ \t]+" "" ENTRY_POINT "${ENTRY_POINT_MATCH}")
        set(ENTRY_POINT_SPIRV_FILE ${CMAKE_BINARY_DIR}/shaders/${SHADER_NAME}.${ENTRY_POINT}.spv)
        list(APPEND TINT_COMMANDS COMMAND ${TINT} --format spirv --ep ${ENTRY_POINT} -o ${ENTRY_POINT_SPIRV_FILE} ${WGSL_FILE})
        list(APPEND ENTRY_POINT_SPIRV_FILES ${ENTRY_POINT_SPIRV_FILE})
    endforeach()
    add_custom_command(
        OUTPUT ${WGSL_FILE}
        COMMAND ${CMAKE_COMMAND} -DSOURCE=${WGSL_SOURCE_FILE} -DINCLUDE_DIR=${WGSL_SOURCE_DIR}/include -DOUTPUT=${WGSL_FILE} -P ${WGSL_SOURCE_DIR}/expandIncludes.cmake
        MAIN_DEPENDENCY ${WGSL_SOURCE_FILE}
        DEPENDS ${WGSL_INCLUDE_FILES} ${WGSL_SOURCE_DIR}/expandIncludes.cmake
        COMMENT "Expanding shader: ${SHADER_NAME}"
        VERBATIM
    )
    set(SPIRV_FILE ${SPV_SHADER_DIR}/${SHADER_NAME}.spv)
    add_custom_command(
        OUTPUT ${SPIRV_FILE}
        ${TINT_COMMANDS}
        COMMAND ${SPIRV_LINK} --target-env vulkan1.2 -o ${SPIRV_FILE} ${ENTRY_POINT_SPIRV_FILES}
        MAIN_DEPENDENCY ${WGSL_FILE}
        COMMENT "Compiling shader: ${SHADER_NAME}"
        VERBATIM
    )
    list(APPEND SPIRV_FILES ${SPIRV_FILE})
endforeach()
add_custom_target(CompileShaders DEPENDS ${SPIRV_FILES})
add_dependencies(${PROJECT_NAME} CompileShaders)

## Compress the textures of res/textures to assets/textures with the tools of the environment, as glslc and tint, in
## the formats that sample on every GPU (tknCreateTexturePtrWithPath of lua/src/tknLuaBinding.c picks one), each where
## its tool is found, so a platform's package is built where its tool is:
## - <name>.astc, ASTC 4x4, for mobile and Apple GPUs, by astcenc (https://github.com/ARM-software/astc-encoder)
## - <name>.dds, BC7, for desktop GPUs, by texconv of DirectXTex (https://github.com/microsoft/DirectXTex), on Windows
## 4 x 4 is the block of BC7: WebGPU takes no texture of a compressed format that is not of whole blocks, so the
## textures are rounded up to multiples of 4 alike.
find_program(ASTCENC astcenc)
find_program(TEXCONV texconv)
if(NOT ASTCENC)
    message(WARNING "astcenc not found: no ASTC textures")
endif()
if(NOT TEXCONV)
    message(WARNING "texconv not found: no BC7 textures")
endif()
set(TEXTURE_SOURCE_DIR ${CMAKE_SOURCE_DIR}/res/textures)
set(TEXTURE_OUTPUT_DIR ${CMAKE_SOURCE_DIR}/assets/textures)
file(MAKE_DIRECTORY ${TEXTURE_OUTPUT_DIR})
file(GLOB TEXTURE_FILES CONFIGURE_DEPENDS ${TEXTURE_SOURCE_DIR}/*.png ${TEXTURE_SOURCE_DIR}/*.jpg)
set(COMPRESSED_TEXTURE_FILES)
foreach(TEXTURE_FILE ${TEXTURE_FILES})
    get_filename_component(TEXTURE_NAME ${TEXTURE_FILE} NAME_WE)
    if(ASTCENC)
        set(ASTC_FILE ${TEXTURE_OUTPUT_DIR}/${TEXTURE_NAME}.astc)
        add_custom_command(
            OUTPUT ${ASTC_FILE}
            COMMAND ${ASTCENC} -cl ${TEXTURE_FILE} ${ASTC_FILE} 4x4 -thorough
            MAIN_DEPENDENCY ${TEXTURE_FILE}
            COMMENT "Compressing ${TEXTURE_NAME} to ASTC"
            VERBATIM)
        list(APPEND COMPRESSED_TEXTURE_FILES ${ASTC_FILE})
    endif()
    if(TEXCONV)
        # One mip level, as the textures have no mipmaps; BC7 is written with the DX10 header
        set(DDS_FILE ${TEXTURE_OUTPUT_DIR}/${TEXTURE_NAME}.dds)
        add_custom_command(
            OUTPUT ${DDS_FILE}
            COMMAND ${TEXCONV} -nologo -y -f BC7_UNORM -m 1 -o ${TEXTURE_OUTPUT_DIR} ${TEXTURE_FILE}
            MAIN_DEPENDENCY ${TEXTURE_FILE}
            COMMENT "Compressing ${TEXTURE_NAME} to BC7"
            VERBATIM)
        list(APPEND COMPRESSED_TEXTURE_FILES ${DDS_FILE})
    endif()
endforeach()
add_custom_target(CompressTextures DEPENDS ${COMPRESSED_TEXTURE_FILES})
add_dependencies(${PROJECT_NAME} CompressTextures)
