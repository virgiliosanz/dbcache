cmake_minimum_required(VERSION 3.25)

set(PROJECT_NAME dbcache)
set(PROJ_VERSION 0.0.1)

# set(CMAKE_BUILD_TYPE release)
set(CMAKE_BUILD_TYPE debug)
set(CMAKE_VERBOSE_MAKEFILE 0)

project(${PROJECT_NAME})
enable_testing()

# Enabke debug mode if not release is comming
if (CMAKE_BUILD_TYPE MATCHES release)
  add_definitions(-Ofast)
endif()
message("CMAKE_BUILD_TYPE = ${CMAKE_BUILD_TYPE}")

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
IF( EXISTS "${CMAKE_CURRENT_BINARY_DIR}/compile_commands.json" )
  EXECUTE_PROCESS( COMMAND ${CMAKE_COMMAND} -E copy_if_different
    ${CMAKE_CURRENT_BINARY_DIR}/compile_commands.json
    ${CMAKE_CURRENT_SOURCE_DIR}/compile_commands.json
)
ENDIF()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_SOURCE_DIR}/bin/)

# Make compaining compiler if gcc
if(CMAKE_COMPILER_IS_GNUCC)
  # add_definitions(-Wall -Werror -ansi -pedantic -std=c11)
  add_definitions(-Wall -ansi -pedantic -std=gnu11)
endif(CMAKE_COMPILER_IS_GNUCC)

find_package(Threads)
include(ExternalProject)
include(cmake/BuildHiredis.cmake)
include(cmake/BuildPgQuery.cmake)
include(cmake/BuildJsmn.cmake)
include(cmake/BuildLua.cmake)

set(THIRDPARTY_LIBRARIES ${PGQUERY_STATIC_LIBRARIES}
                         ${HIREDIS_STATIC_LIBRARIES}
                         ${JSMN_STATIC_LIBRARIES}
                         ${LUA_STATIC_LIBRARIES})

set(THIRDPARTY_INCLUDES ${PGQUERY_INCLUDE_DIR}
                        ${HIREDIS_INCLUDE_DIR}
                        ${JSMN_INCLUDE_DIR}
                        ${LUA_INCLUDE_DIR})

# Add Include directories
include_directories(src/lib)

# Source code dirs
add_subdirectory(src)
