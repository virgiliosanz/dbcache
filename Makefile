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
# CMAKE_BUILD_TYPE=Debug
# CMAKE_BUILD_TYPE=Profiling
CMAKE_BUILD_TYPE=ASan
BUILD_DIR=build/$(CMAKE_BUILD_TYPE)

SHELL := /bin/bash
RM    := rm -rf

all: ./$(BUILD_DIR)/Makefile
	@ $(MAKE) -C $(BUILD_DIR)

tests:
	@ $(MAKE) test

./$(BUILD_DIR)/Makefile: ./$(BUILD_DIR)
	@ (cd $(BUILD_DIR) >/dev/null 2>&1 && cmake -DCMAKE_BUILD_TYPE=$(CMAKE_BUILD_TYPE) ../..)

./$(BUILD_DIR):
	@- mkdir -p ./$(BUILD_DIR)

clean:
	@- $(RM) ./$(BUILD_DIR)/src

realclean:
	@- (cd $(BUILD_DIR) && $(MAKE) clean)

distclean:
	@- $(RM) ./$(BUILD_DIR) ./bin *.json .cache

# valgrind:
# 	valgrind --leak-check=yes build/src/bin/dbcache > proto.log 2>log.log
#

ifeq ($(findstring clean,$(MAKECMDGOALS)),)

    $(MAKECMDGOALS): ./$(BUILD_DIR)/Makefile
	@ $(MAKE) -C $(BUILD_DIR) $(MAKECMDGOALS)

endif
