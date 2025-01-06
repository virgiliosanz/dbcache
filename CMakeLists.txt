cmake_minimum_required(VERSION 3.26)

set(PROJECT_NAME dbcache)
set(PROJ_VERSION 0.0.1)

# set(CMAKE_BUILD_TYPE release)
set(CMAKE_VERBOSE_MAKEFILE 0)

project(${PROJECT_NAME})
enable_testing()

# Enabke debug mode if not release is comming
if (NOT CMAKE_BUILD_TYPE MATCHES release)
    set(CMAKE_BUILD_TYPE debug)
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
    # add_definitions(-Wall -Werror -ansi -pedantic -std=gnu99)
    add_definitions(-Wall -std=gnu99)
endif(CMAKE_COMPILER_IS_GNUCC)

find_package(Threads)
include(ExternalProject)
include(cmake/BuildHiredis.cmake)
include(cmake/BuildPgQuery.cmake)
include(cmake/BuildJsmn.cmake)
set(THIRDPARTY_LIBRARIES ${PG_QUERY_STATIC_LIBRARIES} ${HIREDIS_STATIC_LIBRARIES} ${JSMN_STATIC_LIBRARIES})
set(THIRDPARTY_INCLUDES ${PG_QUERY_INCLUDE_DIR} ${HIREDIS_INCLUDE_DIR} ${JSMN_INCLUDE_DIR})

# include(cmake/BuildNanojsonc.cmake)
# set(THIRDPARTY_LIBRARIES ${PG_QUERY_STATIC_LIBRARIES} ${HIREDIS_STATIC_LIBRARIES} ${NANOJSONC_STATIC_LIBRARIES})
# set(THIRDPARTY_INCLUDES ${PG_QUERY_INCLUDE_DIR} ${HIREDIS_INCLUDE_DIR} ${NANOJSONC_INCLUDE_DIR})


# Add Include directories
include_directories(src/lib)

# Source code dirs
add_subdirectory(src)
