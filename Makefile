##############################################################
#               CMake Project Wrapper Makefile               #
##############################################################
# cd debug
# cmake -DCMAKE_BUILD_TYPE=Debug ..
# cmake --build .
# cd ../release
# cmake -DCMAKE_BUILD_TYPE=Release ..
# cmake --build .

# CMAKE_BUILD_TYPE=Release
CMAKE_BUILD_TYPE=Debug

SHELL := /bin/bash
RM    := rm -rf

all: ./build/Makefile
	@ $(MAKE) -C build

tests:
	@ $(MAKE) test

./build/Makefile: ./build
	@ (cd build >/dev/null 2>&1 && cmake -DCMAKE_BUILD_TYPE=$(CMAKE_BUILD_TYPE) ..)

./build:
	@- mkdir build

clean:
	@- $(RM) ./build/src

realclean:
	@- (cd build && $(MAKE) clean)

distclean:
	@- $(RM) ./build ./bin *.json .cache

valgrind:
	valgrind --leak-check=yes build/src/bin/dbcache > proto.log 2>log.log


ifeq ($(findstring clean,$(MAKECMDGOALS)),)

    $(MAKECMDGOALS): ./build/Makefile
	@ $(MAKE) -C build $(MAKECMDGOALS)

endif
