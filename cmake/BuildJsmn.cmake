#
# Downloads and builds jsmn: https://github.com/zserge/jsmn
#
# The following relevant variables are set:
# JSMN_INCLUDE          - The include directories
# JSMN_STATIC_LIBRARIES - The static libraries to link
#

set(JSMN_REPO "https://github.com/zserge/jsmn.git" CACHE STRING "jsmn Git repository")
set(JSMN_TAG "v1.1.0" CACHE STRING "jsmn Git tag")

message(STATUS "Using jsmn version ${JSMN_TAG}")

ExternalProject_add(jsmn
  GIT_REPOSITORY ${JSMN_REPO}
  GIT_TAG ${JSMN_TAG}
  GIT_SHALLOW TRUE
  SOURCE_DIR ${CMAKE_CURRENT_BINARY_DIR}/jsmn
  # Tell CMake that project doesn't require a separate build directory:
  # all COMMANDs below will be run from the source directory itself
  BUILD_IN_SOURCE TRUE
  # Disable configuration: in most cases it is about calling
  # 'configure' script or similar, which is not needed in your case.
  CONFIGURE_COMMAND ""
  # All actions are performed in the build step
  # BUILD_COMMAND "make"
  BUILD_COMMAND ""
  # Disable installation step too.
  INSTALL_COMMAND "")

set(JSMN_INCLUDE_DIR ${CMAKE_CURRENT_BINARY_DIR}/jsmn/ CACHE INTERNAL "jsmn")
# set(JSMN_STATIC_LIBRARIES ${CMAKE_CURRENT_BINARY_DIR}/jsmn/libjsmn.a)
