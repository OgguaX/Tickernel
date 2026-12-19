cmake_minimum_required(VERSION 3.26)
project(TickernelLua VERSION 2.0 LANGUAGES C)
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# FreeType renders the glyphs of tknFont.c, from TrueType fonts alone: none of its optional libraries
foreach(FT_DEPENDENCY ZLIB BZIP2 PNG HARFBUZZ BROTLI HVF)
    set(FT_DISABLE_${FT_DEPENDENCY} ON CACHE BOOL "" FORCE)
endforeach()
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../freetype ${CMAKE_CURRENT_BINARY_DIR}/freetype EXCLUDE_FROM_ALL)
# One name in every configuration, the one the Xcode project links
set_target_properties(freetype PROPERTIES DEBUG_POSTFIX "")

# Lua core + the Tickernel host API (tknLua.c), graphics bindings (tknLuaBinding.c) and fonts (tknFont.c)
file(GLOB_RECURSE SOURCE_FILES ${CMAKE_CURRENT_SOURCE_DIR}/src/*.c)

add_library(${PROJECT_NAME} STATIC ${SOURCE_FILES})
target_include_directories(${PROJECT_NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(${PROJECT_NAME} PUBLIC TknGfx freetype)
