cmake_minimum_required(VERSION 3.26)
project(TknGfx LANGUAGES C)
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# One header (include/tknGfx.h), the C every platform compiles (src/*.c: tknCore.h, the fonts on FreeType), and one
# implementation per platform:
#   Web (Emscripten): src/web, JavaScript on top of the browser's WebGPU API; tknWgslReflect.js reflects the WGSL
#   Native: src/vulkan, C on top of Vulkan, with SPIRV-Reflect (../spirv_reflect) compiled in to reflect the SPIR-V;
#   the host passes a TknVulkanPlatformContext (src/vulkan/tknGfxInternal.h), which it declares alike

# FreeType renders the glyphs of tknFont.c, from TrueType fonts alone: none of its optional libraries
foreach(FT_DEPENDENCY ZLIB BZIP2 PNG HARFBUZZ BROTLI HVF)
    set(FT_DISABLE_${FT_DEPENDENCY} ON CACHE BOOL "" FORCE)
endforeach()
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../freetype ${CMAKE_CURRENT_BINARY_DIR}/freetype EXCLUDE_FROM_ALL)
# One name in every configuration, the one the Xcode project links
set_target_properties(freetype PROPERTIES DEBUG_POSTFIX "")

file(GLOB CORE_SOURCE_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.c)
if(EMSCRIPTEN)
    add_library(${PROJECT_NAME} STATIC ${CORE_SOURCE_FILES})
    set(TKN_GFX_JS_LIBRARY ${CMAKE_CURRENT_SOURCE_DIR}/src/web/tknGfx.js)
    set(TKN_WGSL_REFLECT ${CMAKE_CURRENT_SOURCE_DIR}/src/web/tknWgslReflect.js)
    # tknCreateGfxPtr waits for the asynchronous WebGPU device request, which needs Asyncify
    target_link_options(${PROJECT_NAME} INTERFACE "SHELL:--js-library ${TKN_GFX_JS_LIBRARY}" "SHELL:--pre-js ${TKN_WGSL_REFLECT}" -sASYNCIFY)
    set_property(TARGET ${PROJECT_NAME} APPEND PROPERTY INTERFACE_LINK_DEPENDS ${TKN_GFX_JS_LIBRARY} ${TKN_WGSL_REFLECT})
else()
    find_package(Vulkan REQUIRED)
    set(SPIRV_REFLECT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../spirv_reflect)
    file(GLOB VULKAN_SOURCE_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/vulkan/*.c)
    add_library(${PROJECT_NAME} STATIC ${CORE_SOURCE_FILES} ${VULKAN_SOURCE_FILES} ${SPIRV_REFLECT_DIR}/spirv_reflect.c)
    target_link_libraries(${PROJECT_NAME} PUBLIC Vulkan::Vulkan)
    target_include_directories(${PROJECT_NAME} PRIVATE ${SPIRV_REFLECT_DIR})
endif()
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(${PROJECT_NAME} PRIVATE freetype)
