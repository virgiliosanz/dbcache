##############################################################
#               CMake Project Wrapper Makefile               #
##############################################################

SHELL := /bin/bash
RM    := rm -rf

all: ./build/Makefile
	@ $(MAKE) -C build

tests:
	@ $(MAKE) test

./build/Makefile: ./build
	@ (cd build >/dev/null 2>&1 && cmake ..)

./build:
	@- mkdir build

clean:
	@- (cd build >/dev/null 2>&1 && cmake .. >/dev/null 2>&1)
	@- $(MAKE) --silent -C build clean || true
	# @- $(RM) ./build/*

distclean:
	@- $(RM) ./build ./bin *.json .cache

ifeq ($(findstring clean,$(MAKECMDGOALS)),)

    $(MAKECMDGOALS): ./build/Makefile
	@ $(MAKE) -C build $(MAKECMDGOALS)

endif
