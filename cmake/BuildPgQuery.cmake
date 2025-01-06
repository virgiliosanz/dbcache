#
# Downloads and builds pg_query: https://github.com/pganalyze/libpg_query
#
# The following relevant variables are set:
# PG_QUERY_INCLUDE          - The include directories
# PG_QUERY_STATIC_LIBRARIES - The static libraries to link
#

set(PG_QUERY_REPO "https://github.com/pganalyze/libpg_query.git" CACHE STRING "pg_query Git repository")
set(PG_QUERY_TAG "17-6.0.0" CACHE STRING "pg_query Git tag")

message(STATUS "Using pg_query version ${PG_QUERY_TAG}")

ExternalProject_add(pg_query
  GIT_REPOSITORY ${PG_QUERY_REPO}
  GIT_TAG ${PG_QUERY_TAG}
  GIT_SHALLOW TRUE
  SOURCE_DIR ${CMAKE_CURRENT_BINARY_DIR}/pg_query
  CONFIGURE_COMMAND ""
  BUILD_IN_SOURCE 1
  BUILD_COMMAND make
  INSTALL_COMMAND ""
  UPDATE_COMMAND ""
  LOG_DOWNLOAD 1
  LOG_UPDATE 1
  LOG_CONFIGURE 1
  LOG_BUILD 1
  LOG_INSTALL 1
  )

set(PG_QUERY_INCLUDE_DIR ${CMAKE_CURRENT_BINARY_DIR}/pg_query CACHE INTERNAL "")
set(PG_QUERY_STATIC_LIBRARIES ${CMAKE_CURRENT_BINARY_DIR}/pg_query/libpg_query.a)
