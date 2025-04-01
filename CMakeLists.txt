cmake_minimum_required(VERSION 3.25)

set(PROJECT_NAME dbcache)
set(PROJ_VERSION 0.0.1)

project(${PROJECT_NAME})

# set(CMAKE_BUILD_TYPE release)
set(CMAKE_BUILD_TYPE debug)
message("CMAKE_BUILD_TYPE = ${CMAKE_BUILD_TYPE}")
set(CMAKE_VERBOSE_MAKEFILE 0)

enable_testing()

if(CMAKE_COMPILER_IS_GNUCC)
  # Enable debug mode if not release is comming
  if(CMAKE_BUILD_TYPE MATCHES release)
    # add_definitions(-Ofast)
    add_compile_options(-Ofast)
  else()
    # add_definitions(-O0 -ggdb)
    add_compile_options(-O0 -ggdb3)
    add_compile_options(-fsanitize=address
                     -fsanitize=leak
                     -fsanitize=undefined
                     # -fno-sanitize-recover=all
                     -fsanitize=alignment
                     -fsanitize=null
                     # -fsanitize=thread
                     # -fno-sanitize=null
                     # -fno-sanitize=alignment
    )

    add_link_options(-fsanitize=address
                     -fsanitize=leak
                     -fsanitize=undefined
                     # -fno-sanitize-recover=all
                     -fsanitize=alignment
                     -fsanitize=null
                     # -fsanitize=thread
                     # -fno-sanitize=null
                     # -fno-sanitize=alignment
                     -lasan)
  endif()

  add_definitions(-Wall -Wextra -Werror -ansi -pedantic -std=gnu11)
  # add_compile_options(-Wall -Wextra -Werror -ansi -pedantic -std=c11 -pthread)
  # add_link_options(-lpthread)

endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(COMPILATION_DB "${PROJECT_SOURCE_DIR}/compile_commands.json")
add_custom_command (OUTPUT "${COMPILATION_DB}"
  COMMAND "${CMAKE_COMMAND}" -E create_symlink
    "${PROJECT_BINARY_DIR}/compile_commands.json"
    "${PROJECT_SOURCE_DIR}/compile_commands.json"
  COMMENT "symlinking compilation database"
)
add_custom_target(link_compile_commands_json ALL
  DEPENDS "${COMPILATION_DB}"
  COMMENT "link commands for lsp")

# put binaries and tests in bin dir
# set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_SOURCE_DIR}/bin/)

find_package(Threads)
include(ExternalProject)
include(cmake/BuildHiredis.cmake)
include(cmake/BuildPgQuery.cmake)
include(cmake/BuildJsmn.cmake)
include(cmake/BuildLua.cmake)
# include(cmake/BuildLuajit.cmake)
include(cmake/BuildLibevent.cmake)

set(THIRDPARTY_LIBRARIES ${PGQUERY_STATIC_LIBRARIES} ${HIREDIS_STATIC_LIBRARIES}
                         ${JSMN_STATIC_LIBRARIES} ${LUA_STATIC_LIBRARIES}
                         ${LIBEVENT_STATIC_LIBRARIES} -lm)

set(THIRDPARTY_INCLUDES ${PGQUERY_INCLUDE_DIR} ${HIREDIS_INCLUDE_DIR}
                        ${JSMN_INCLUDE_DIR} ${LUA_INCLUDE_DIR}
                        ${LIBEVENT_INCLUDE_DIR})

###### lib dir helpers
# Add Include directories
include_directories(src/lib ${THIRDPARTY_INCLUDES})
# Add link directories for library
link_directories("${CMAKE_BINARY_DIR}/src/lib")
# library name
set(LIB_NAME "projectlibs")

##### source code dirs
add_subdirectory(src)
