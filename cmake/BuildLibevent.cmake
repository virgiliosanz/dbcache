#
# Downloads and builds libevent: https://github.com/libevent/libevent
#
# The following relevant variables are set:
# LIBEVENT_INCLUDE          - The include directories
# LIBEVENT_STATIC_LIBRARIES - The static libraries to link
#

set(LIBEVENT_REPO "https://github.com/libevent/libevent.git")
set(LIBEVENT_TAG "release-2.1.12-stable")
# set(LIBEVENT_TAG "release-2.2.1-alpha")

message(STATUS "Using libevent version ${LIBEVENT_TAG}")

ExternalProject_add(libevent
  GIT_REPOSITORY ${LIBEVENT_REPO}
  GIT_TAG ${LIBEVENT_TAG}
  GIT_SHALLOW TRUE
  SOURCE_DIR ${CMAKE_CURRENT_BINARY_DIR}/libevent
  CMAKE_ARGS -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DEVENT__LIBRARY_TYPE=STATIC
  BUILD_IN_SOURCE 1
  INSTALL_COMMAND ""
  UPDATE_COMMAND ""
  LOG_DOWNLOAD 1
  LOG_UPDATE 1
  LOG_CONFIGURE 1
  LOG_BUILD 1
  LOG_INSTALL 1
  DISABLE_SSL 1
  DISABLE_MBEDTLS 1
)



set(LIBEVENT_INCLUDE_DIR ${CMAKE_CURRENT_BINARY_DIR}/libevent/include)
set(LIBEVENT_STATIC_LIBRARIES
  ${CMAKE_CURRENT_BINARY_DIR}/libevent/lib/libevent.a
  ${CMAKE_CURRENT_BINARY_DIR}/libevent/lib/libevent_core.a
  ${CMAKE_CURRENT_BINARY_DIR}/libevent/lib/libevent_extra.a
  ${CMAKE_CURRENT_BINARY_DIR}/libevent/lib/libevent_openssl.a
${CMAKE_CURRENT_BINARY_DIR}/libevent/lib/libevent_pthreads.a)
