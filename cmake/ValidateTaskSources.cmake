# Run both at configure time and before compilation: a stash/pop in an already
# configured lab checkout can otherwise produce pages of misleading C++ errors.
get_filename_component(TASK_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
file(GLOB_RECURSE TASK_INPUTS "${TASK_ROOT}/include/*.hpp" "${TASK_ROOT}/src/*.cpp")
foreach(TASK_INPUT IN LISTS TASK_INPUTS)
    file(STRINGS "${TASK_INPUT}" CONFLICT_LINES
        REGEX "^(<<<<<<<|=======|>>>>>>>|[|][|][|][|][|][|][|])($|[ \t])")
    if(CONFLICT_LINES)
        message(FATAL_ERROR
            "Unresolved Git conflict in ${TASK_INPUT}. "
            "Back up local edits and resolve/restore the conflicted files before rebuilding. "
            "Restore the conflicted files from git (see README.md).")
    endif()
endforeach()
