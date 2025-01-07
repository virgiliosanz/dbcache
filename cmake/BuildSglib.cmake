#
# Downloads and builds sglib: https://sglib.sourceforge.net/
#
# The following relevant variables are set:
# SGLIB_INCLUDE          - The include directories
# SGLIB_STATIC_LIBRARIES - The static libraries to link
#

set(SGLIB_REPO "https://github.com/Marian-Vittek/sglib.git" CACHE STRING "sglib Git repository")
set(SGLIB_TAG "main" CACHE STRING "sglib Git branch")

message(STATUS "Using sglib version ${SGLIB_TAG}")

ExternalProject_add(sglib
  GIT_REPOSITORY ${SGLIB_REPO}
  GIT_TAG ${SGLIB_TAG}
  GIT_SHALLOW TRUE
  SOURCE_DIR ${CMAKE_CURRENT_BINARY_DIR}/sglib
  # Tell CMake that project doesn't require a separate build directory:
  # all COMMANDs below will be run from the source directory itself
  BUILD_IN_SOURCE TRUE
  # Disable configuration: in most cases it is about calling
  # 'configure' script or similar, which is not needed in your case.
  CONFIGURE_COMMAND ""
  # All actions are performed in the build step
  BUILD_COMMAND ""
  # Disable installation step too.
  INSTALL_COMMAND "")

set(SGLIB_INCLUDE_DIR ${CMAKE_CURRENT_BINARY_DIR}/sglib/ CACHE INTERNAL "sglib")
# set(SGLIB_STATIC_LIBRARIES ${CMAKE_CURRENT_BINARY_DIR}/sglib/libsglib.a)
