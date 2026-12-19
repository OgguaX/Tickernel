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
target_link_options(tkn PRIVATE
    "SHELL:--js-library ${HOST_JS_LIBRARY}"
    "SHELL:--preload-file ${ASSETS_DIR}/lua@/assets/lua"
    "SHELL:--preload-file ${ASSETS_DIR}/wgslShaders@/assets/wgslShaders"
    "SHELL:--preload-file ${ASSETS_DIR}/models@/assets/models"
    "SHELL:--preload-file ${ASSETS_DIR}/fonts@/assets/fonts")
file(GLOB_RECURSE ASSET_FILES CONFIGURE_DEPENDS ${ASSETS_DIR}/lua/* ${ASSETS_DIR}/wgslShaders/* ${ASSETS_DIR}/models/* ${ASSETS_DIR}/fonts/*)
set_property(TARGET tkn APPEND PROPERTY LINK_DEPENDS ${HOST_JS_LIBRARY} ${ASSET_FILES})

# web/build is what is served: the page, and the textures, which are not preloaded: tknCreateTexturePtrWithPath
# (lua/src/tknLuaBinding.c) downloads the one format of them the GPU samples
add_custom_target(TickernelWebFiles ALL
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/index.html ${CMAKE_CURRENT_BINARY_DIR}/index.html
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${ASSETS_DIR}/textures ${CMAKE_CURRENT_BINARY_DIR}/assets/textures)
