#
# Downloads and builds xxHash:
#
# The following relevant variables are set: https://github.com/Cyan4973/xxHash.git
# XXHASH_INCLUDE          - The include directories
# XXHASH_STATIC_LIBRARIES - The static libraries to link
#

set(XXHASH_REPO "https://github.com/Cyan4973/xxHash.git")
set(XXHASH_TAG "v0.8.3")

message(STATUS "Using xxHash version ${XXHASH_TAG}")

ExternalProject_add(xxHash
  GIT_REPOSITORY ${XXHASH_REPO}
  GIT_TAG ${XXHASH_TAG}
  GIT_SHALLOW TRUE
  SOURCE_DIR ${CMAKE_CURRENT_BINARY_DIR}/xxhash
  CONFIGURE_COMMAND ""
  BUILD_IN_SOURCE 1
  # BUILD_COMMAND make USE_SSL=1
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

set(XXHASH_INCLUDE_DIR ${CMAKE_CURRENT_BINARY_DIR}/xxhash)
# set(XXHASH_STATIC_LIBRARIES ${CMAKE_CURRENT_BINARY_DIR}/xxhash/libxxhash.a ${CMAKE_CURRENT_BINARY_DIR}/xxhash/libxxhash_ssl.a)
set(XXHASH_STATIC_LIBRARIES ${CMAKE_CURRENT_BINARY_DIR}/xxhash/libxxhash.a)
