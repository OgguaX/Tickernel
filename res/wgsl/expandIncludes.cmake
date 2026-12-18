# WGSL has no includes: this expands the lines `#include "name.wgsl"` of a shader, name.wgsl being read from INCLUDE_DIR.
# A file is expanded where it is first included and left out after, so a file may include what another includes.
# cmake -DSOURCE=<shader.wgsl> -DINCLUDE_DIR=<dir> -DOUTPUT=<expanded.wgsl> -P expandIncludes.cmake
function(expandIncludes FILE_PATH RESULT)
    file(READ ${FILE_PATH} CODE)
    string(REGEX MATCHALL "#include \"[^\"]+\"" DIRECTIVES "${CODE}")
    foreach(DIRECTIVE ${DIRECTIVES})
        string(REGEX REPLACE "#include \"([^\"]+)\"" "\\1" NAME "${DIRECTIVE}")
        get_property(INCLUDED_NAMES GLOBAL PROPERTY INCLUDED_NAMES)
        set(INCLUDED_CODE "")
        if(NOT NAME IN_LIST INCLUDED_NAMES)
            set_property(GLOBAL APPEND PROPERTY INCLUDED_NAMES ${NAME})
            expandIncludes(${INCLUDE_DIR}/${NAME} INCLUDED_CODE)
        endif()
        # The first occurrence only: a second one of the same name stays for its own turn of the loop
        string(FIND "${CODE}" "${DIRECTIVE}" POSITION)
        string(LENGTH "${DIRECTIVE}" DIRECTIVE_LENGTH)
        math(EXPR AFTER_POSITION "${POSITION} + ${DIRECTIVE_LENGTH}")
        string(SUBSTRING "${CODE}" 0 ${POSITION} BEFORE)
        string(SUBSTRING "${CODE}" ${AFTER_POSITION} -1 AFTER)
        set(CODE "${BEFORE}${INCLUDED_CODE}${AFTER}")
    endforeach()
    set(${RESULT} "${CODE}" PARENT_SCOPE)
endfunction()

set_property(GLOBAL PROPERTY INCLUDED_NAMES "")
expandIncludes(${SOURCE} CODE)
get_filename_component(SOURCE_NAME ${SOURCE} NAME)
file(WRITE ${OUTPUT} "// Generated from res/wgsl/${SOURCE_NAME} by res/wgsl/expandIncludes.cmake: edit that file\n${CODE}")
