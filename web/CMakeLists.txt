cmake_minimum_required(VERSION 3.26)
project(TickernelWeb LANGUAGES C)
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT EMSCRIPTEN)
    message(FATAL_ERROR "Configure with emcmake, see web/build.sh")
endif()

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../tknGfx ${CMAKE_CURRENT_BINARY_DIR}/tknGfx)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../lua ${CMAKE_CURRENT_BINARY_DIR}/lua)

add_executable(tkn ${CMAKE_CURRENT_SOURCE_DIR}/src/main.c)
target_link_libraries(tkn PRIVATE TickernelLua)
set_target_properties(tkn PROPERTIES SUFFIX ".js")
set(HOST_JS_LIBRARY ${CMAKE_CURRENT_SOURCE_DIR}/src/host.js)
set(ASSETS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../assets)
# The shaders of res/wgsl, their includes expanded into assets/wgslShaders, as the native build does (CMakeLists.txt):
# the Web runs the WGSL, so it needs no tint
set(WGSL_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../res/wgsl)
file(GLOB WGSL_SOURCE_FILES CONFIGURE_DEPENDS ${WGSL_SOURCE_DIR}/*.wgsl)
file(GLOB WGSL_INCLUDE_FILES CONFIGURE_DEPENDS ${WGSL_SOURCE_DIR}/include/*.wgsl)
set(WGSL_FILES)
foreach(WGSL_SOURCE_FILE ${WGSL_SOURCE_FILES})
    get_filename_component(SHADER_NAME ${WGSL_SOURCE_FILE} NAME)
    set(WGSL_FILE ${ASSETS_DIR}/wgslShaders/${SHADER_NAME})
    add_custom_command(
        OUTPUT ${WGSL_FILE}
        COMMAND ${CMAKE_COMMAND} -DSOURCE=${WGSL_SOURCE_FILE} -DINCLUDE_DIR=${WGSL_SOURCE_DIR}/include -DOUTPUT=${WGSL_FILE} -P ${WGSL_SOURCE_DIR}/expandIncludes.cmake
        MAIN_DEPENDENCY ${WGSL_SOURCE_FILE}
        DEPENDS ${WGSL_INCLUDE_FILES} ${WGSL_SOURCE_DIR}/expandIncludes.cmake
        COMMENT "Expanding shader: ${SHADER_NAME}"
        VERBATIM)
    list(APPEND WGSL_FILES ${WGSL_FILE})
endforeach()
add_custom_target(TickernelWebShaders DEPENDS ${WGSL_FILES})
add_dependencies(tkn TickernelWebShaders)
target_link_options(tkn PRIVATE
    "SHELL:--js-library ${HOST_JS_LIBRARY}"
    "SHELL:--preload-file ${ASSETS_DIR}/lua@/assets/lua"
    "SHELL:--preload-file ${ASSETS_DIR}/wgslShaders@/assets/wgslShaders"
    "SHELL:--preload-file ${ASSETS_DIR}/models@/assets/models"
    "SHELL:--preload-file ${ASSETS_DIR}/fonts@/assets/fonts")
file(GLOB_RECURSE ASSET_FILES CONFIGURE_DEPENDS ${ASSETS_DIR}/lua/* ${ASSETS_DIR}/wgslShaders/* ${ASSETS_DIR}/models/* ${ASSETS_DIR}/fonts/*)
set_property(TARGET tkn APPEND PROPERTY LINK_DEPENDS ${HOST_JS_LIBRARY} ${ASSET_FILES} ${WGSL_FILES})

# web/build is what is served: the page, and the textures, which are not preloaded: tknCreateTexturePtrWithPath
# (lua/src/tknLuaBinding.c) downloads the one format of them the GPU samples
add_custom_target(TickernelWebFiles ALL
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/index.html ${CMAKE_CURRENT_BINARY_DIR}/index.html
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${ASSETS_DIR}/textures ${CMAKE_CURRENT_BINARY_DIR}/assets/textures)
