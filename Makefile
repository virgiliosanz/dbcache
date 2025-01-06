##############################################################
#               CMake Project Wrapper Makefile               #
##############################################################

SHELL := /bin/bash
RM    := rm -rf

all: ./build/Makefile
	@ $(MAKE) -C build

tests:
	@ $(MAKE) test

./build/Makefile:
	@ (cd build >/dev/null 2>&1 && cmake ..)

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
