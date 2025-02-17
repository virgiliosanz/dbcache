#
# Downloads and builds pg_query: https://github.com/pganalyze/libpg_query
#
# The following relevant variables are set:
# PGQUERY_INCLUDE          - The include directories
# PGQUERY_STATIC_LIBRARIES - The static libraries to link
#

set(PGQUERY_REPO "https://github.com/pganalyze/libpg_query.git")
# set(PGQUERY_TAG "17-6.0.0")
set(PGQUERY_TAG "17-latest")

message(STATUS "Using pg_query version ${PGQUERY_TAG}")

ExternalProject_add(pg_query
  GIT_REPOSITORY ${PGQUERY_REPO}
  GIT_TAG ${PGQUERY_TAG}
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

set(PGQUERY_INCLUDE_DIR ${CMAKE_CURRENT_BINARY_DIR}/pg_query
  ${CMAKE_CURRENT_BINARY_DIR}/pg_query/vendor)
set(PGQUERY_STATIC_LIBRARIES ${CMAKE_CURRENT_BINARY_DIR}/pg_query/libpg_query.a)
