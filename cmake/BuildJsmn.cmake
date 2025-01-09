#
# Downloads and builds jsmn: https://github.com/zserge/jsmn
#
# The following relevant variables are set:
# JSMN_INCLUDE          - The include directories
# JSMN_STATIC_LIBRARIES - The static libraries to link
#

set(JSMN_REPO "https://github.com/zserge/jsmn.git")
set(JSMN_TAG "v1.1.0")

message(STATUS "Using jsmn version ${JSMN_TAG}")

ExternalProject_add(jsmn
  GIT_REPOSITORY ${JSMN_REPO}
  GIT_TAG ${JSMN_TAG}
  GIT_SHALLOW TRUE
  SOURCE_DIR ${CMAKE_CURRENT_BINARY_DIR}/jsmn
  BUILD_IN_SOURCE 1
  CONFIGURE_COMMAND ""
  BUILD_COMMAND ""
  UPDATE_COMMAND ""
  INSTALL_COMMAND "")

set(JSMN_INCLUDE_DIR ${CMAKE_CURRENT_BINARY_DIR}/jsmn/)
# set(JSMN_STATIC_LIBRARIES ${CMAKE_CURRENT_BINARY_DIR}/jsmn/libjsmn.a)
