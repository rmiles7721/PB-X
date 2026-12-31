# The version number: src/pb2/pbx_version.h has it, nothing else does.
# Windows programs also get it in their file properties (Details), with the
# commit they were built from, so an .exe on a board can be told from another.
# An add-on has a number of its own, the one in its FILE_ID.DIZ.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/pb2/pbx_version.h)
file(STRINGS ${CMAKE_SOURCE_DIR}/src/pb2/pbx_version.h PBX_VERSION REGEX "^#define PBX_VERSION ")
string(REGEX REPLACE "^#define PBX_VERSION +\"([0-9]+\\.[0-9]+\\.[0-9]+)\".*" "\\1" PBX_VERSION "${PBX_VERSION}")
if(NOT PBX_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
  message(FATAL_ERROR "src/pb2/pbx_version.h: PBX_VERSION must look like \"0.3.0\"")
endif()

# a new commit = configure again (-DPBX_COMMIT=... when there is no .git)
if(EXISTS ${CMAKE_SOURCE_DIR}/.git/logs/HEAD)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/.git/logs/HEAD)
endif()
set(PBX_COMMIT "" CACHE STRING "The commit shown in the programs' file properties; empty = ask git")
set(PBX_BUILT_FROM "${PBX_COMMIT}")
if(NOT PBX_BUILT_FROM)
  execute_process(COMMAND git -C ${CMAKE_SOURCE_DIR} describe --always --dirty --abbrev=7 --exclude=*
                  OUTPUT_VARIABLE PBX_BUILT_FROM OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
endif()
if(NOT PBX_BUILT_FROM)
  set(PBX_BUILT_FROM "unknown commit")
endif()

# pbx_file_version(<target> <version> <description> <PRODUCT NAME>)
function(pbx_file_version target version description product)
  if(NOT WIN32)
    return()
  endif()
  string(REPLACE "." "," numbers "${version}")
  string(REGEX MATCHALL "," commas "${numbers}")
  list(LENGTH commas n)
  while(n LESS 3)
    string(APPEND numbers ",0")
    math(EXPR n "${n}+1")
  endwhile()
  get_target_property(type ${target} TYPE)
  set(filetype 1)                      # VFT_APP
  if(type STREQUAL "SHARED_LIBRARY")
    set(filetype 2)                    # VFT_DLL
  endif()
  set(rc ${CMAKE_BINARY_DIR}/version/${target}.rc)
  configure_file(${CMAKE_SOURCE_DIR}/cmake/version.rc.in ${rc} @ONLY)
  target_sources(${target} PRIVATE ${rc})
endfunction()

# pbx_addon_version(<target>): name and number from src/addons/pkg/<NAME>/FILE_ID.DIZ
function(pbx_addon_version target)
  string(TOUPPER ${target} name)
  set(diz ${CMAKE_SOURCE_DIR}/src/addons/pkg/${name}/FILE_ID.DIZ)
  set_property(DIRECTORY ${CMAKE_SOURCE_DIR} APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${diz})
  file(STRINGS ${diz} line LIMIT_COUNT 1)
  if(NOT line MATCHES "^${name} ([0-9]+\\.[0-9]+) - (.*)$")
    message(FATAL_ERROR "${diz}: the first line must start with \"${name} 1.0 - \"")
  endif()
  pbx_file_version(${target} ${CMAKE_MATCH_1} "${CMAKE_MATCH_2}" "${name} for PB-X")
endfunction()
