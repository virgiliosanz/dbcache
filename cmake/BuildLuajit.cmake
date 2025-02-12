#
# Downloads and builds lua: https://luajit.org
#
# The following relevant variables are set:
# LUA_INCLUDE          - The include directories
# LUA_STATIC_LIBRARIES - The static libraries to link
#

set(LUAJIT_REPO "https://github.com/LuaJIT/LuaJIT.git")
set(LUAJIT_TAG "v2.1")

message(STATUS "Using luajit version ${LUAJIT_TAG}")

ExternalProject_add(luajit
  GIT_REPOSITORY ${LUAJIT_REPO}
  GIT_TAG ${LUAJIT_TAG}
  GIT_SHALLOW TRUE
  SOURCE_DIR ${CMAKE_CURRENT_BINARY_DIR}/luajit
  CONFIGURE_COMMAND ""
  BUILD_IN_SOURCE 1
  BUILD_COMMAND make
# The install command is intentionally left out: for some strange and
# unknown reason it causes the library to be installed as a part of the
# MaxScale package in the location where it would be installed. This is
# definitely not wanted and in addition to that it can break the generated
# package by changing the ownership of home directories to root.
  INSTALL_COMMAND ""
  UPDATE_COMMAND ""
  LOG_DOWNLOAD 1
  LOG_UPDATE 1
  LOG_CONFIGURE 1
  LOG_BUILD 1
  LOG_INSTALL 1
)

set(LUA_INCLUDE_DIR ${CMAKE_CURRENT_BINARY_DIR}/luajit/src)
set(LUA_STATIC_LIBRARIES ${CMAKE_CURRENT_BINARY_DIR}/luajit/src/libluajit.a)
