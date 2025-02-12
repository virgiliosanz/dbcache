cmake_minimum_required(VERSION 3.25)

set(PROJECT_NAME dbcache)
set(PROJ_VERSION 0.0.1)

# set(CMAKE_BUILD_TYPE release)
# set(CMAKE_BUILD_TYPE debug)
set(CMAKE_VERBOSE_MAKEFILE 0)

project(${PROJECT_NAME})
enable_testing()

# Enable debug mode if not release is comming
if(CMAKE_BUILD_TYPE MATCHES release)
  add_definitions(-Ofast)
else()
  add_definitions(-O0 -g3)
  # add_definitions(-O0 -g3 -pg -fsanitize=address,undefined -fno-omit-frame-pointer)
  # add_link_options(-fsanitize=address,undefined)
endif()
message("CMAKE_BUILD_TYPE = ${CMAKE_BUILD_TYPE}")


if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  add_definitions(-Wall -Wextra -Werror -ansi -pedantic -std=gnu11)

  # elseif (CMAKE_CXX_COMPILER_ID STREQUAL "Intel")
  #   # using Intel C++
  # elseif (CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
  #   # using Visual Studio C++
endif()

set (CMAKE_EXPORT_COMPILE_COMMANDS ON)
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
# set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_SOURCE_DIR}/bin/)

# Make compaining compiler if gcc
if(CMAKE_COMPILER_IS_GNUCC)
endif(CMAKE_COMPILER_IS_GNUCC)

find_package(Threads)
include(ExternalProject)
include(cmake/BuildHiredis.cmake)
include(cmake/BuildPgQuery.cmake)
include(cmake/BuildJsmn.cmake)
# include(cmake/BuildLua.cmake)
include(cmake/BuildLuajit.cmake)
include(cmake/BuildLibevent.cmake)

set(THIRDPARTY_LIBRARIES ${PGQUERY_STATIC_LIBRARIES} ${HIREDIS_STATIC_LIBRARIES}
                         ${JSMN_STATIC_LIBRARIES} ${LUA_STATIC_LIBRARIES}
                         ${LIBEVENT_STATIC_LIBRARIES})

set(THIRDPARTY_INCLUDES ${PGQUERY_INCLUDE_DIR} ${HIREDIS_INCLUDE_DIR}
                        ${JSMN_INCLUDE_DIR} ${LUA_INCLUDE_DIR}
                        ${LIBEVENT_INCLUDE_DIR})

# Add Include directories
include_directories(src/lib)

# Source code dirs
add_subdirectory(src)
