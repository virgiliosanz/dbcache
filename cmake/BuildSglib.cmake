#
# Downloads and builds sglib: https://sglib.sourceforge.net/
#
# The following relevant variables are set:
# SGLIB_INCLUDE          - The include directories
# SGLIB_STATIC_LIBRARIES - The static libraries to link
#

set(SGLIB_REPO "https://github.com/Marian-Vittek/sglib.git")
set(SGLIB_TAG "main")

message(STATUS "Using sglib version ${SGLIB_TAG}")

ExternalProject_add(sglib
  GIT_REPOSITORY ${SGLIB_REPO}
  GIT_TAG ${SGLIB_TAG}
  GIT_SHALLOW TRUE
  SOURCE_DIR ${CMAKE_CURRENT_BINARY_DIR}/sglib
  BUILD_IN_SOURCE 1
  CONFIGURE_COMMAND ""
  BUILD_COMMAND ""
  UPDATE_COMMAND ""
  INSTALL_COMMAND "")

set(SGLIB_INCLUDE_DIR ${CMAKE_CURRENT_BINARY_DIR}/sglib/)
# set(SGLIB_STATIC_LIBRARIES ${CMAKE_CURRENT_BINARY_DIR}/sglib/libsglib.a)
