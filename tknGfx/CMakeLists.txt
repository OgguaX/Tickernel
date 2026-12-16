cmake_minimum_required(VERSION 3.26)
project(TknGfx LANGUAGES C)
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# One header (include/tknGfx.h), one implementation per platform:
#   Web (Emscripten): src/web, JavaScript on top of the browser's WebGPU API; tknWgslReflect.js reflects the WGSL
#   Native: src/vulkan, C on top of Vulkan, with SPIRV-Reflect (../spirv_reflect) compiled in to reflect the SPIR-V;
#   the host passes a TknVulkanPlatformContext (src/vulkan/include/tknGfxVulkan.h)
if(EMSCRIPTEN)
    # No C: the library is the JavaScript the link takes in
    add_library(${PROJECT_NAME} INTERFACE)
    set(TKN_GFX_JS_LIBRARY ${CMAKE_CURRENT_SOURCE_DIR}/src/web/tknGfx.js)
    set(TKN_WGSL_REFLECT ${CMAKE_CURRENT_SOURCE_DIR}/src/web/tknWgslReflect.js)
    # tknCreateGfxPtr waits for the asynchronous WebGPU device request, which needs Asyncify
    target_link_options(${PROJECT_NAME} INTERFACE "SHELL:--js-library ${TKN_GFX_JS_LIBRARY}" "SHELL:--pre-js ${TKN_WGSL_REFLECT}" -sASYNCIFY)
    set_property(TARGET ${PROJECT_NAME} APPEND PROPERTY INTERFACE_LINK_DEPENDS ${TKN_GFX_JS_LIBRARY} ${TKN_WGSL_REFLECT})
    target_include_directories(${PROJECT_NAME} INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
else()
    find_package(Vulkan REQUIRED)
    set(SPIRV_REFLECT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../spirv_reflect)
    file(GLOB SOURCE_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/vulkan/*.c)
    add_library(${PROJECT_NAME} STATIC ${SOURCE_FILES} ${SPIRV_REFLECT_DIR}/spirv_reflect.c)
    target_link_libraries(${PROJECT_NAME} PUBLIC Vulkan::Vulkan)
    target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include ${CMAKE_CURRENT_SOURCE_DIR}/src/vulkan/include PRIVATE ${SPIRV_REFLECT_DIR})
endif()
