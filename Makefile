CMAKE ?= cmake
MAKE ?= make

CMAKE_BUILD_TYPES ?= Release ASan Debug
BUILD_DIR := build

.PHONY: all clean realclean test

all:
	@for build_type in $(CMAKE_BUILD_TYPES); do \
		echo "🛠️  Compilando $$build_type..."; \
		mkdir -p $(BUILD_DIR)/$$build_type; \
		$(CMAKE) -S . -B $(BUILD_DIR)/$$build_type -DCMAKE_BUILD_TYPE=$$build_type; \
		$(MAKE) -C $(BUILD_DIR)/$$build_type; \
	done
	@echo "Compilación completa."

test:
	@for build_type in $(CMAKE_BUILD_TYPES); do \
		echo "🧪 Ejecutando tests en $$build_type..."; \
		$(MAKE) -C $(BUILD_DIR)/$$build_type test; \
	done
	@echo "Tests completos."

clean:
	@for build_type in $(CMAKE_BUILD_TYPES); do \
		if [ -d $(BUILD_DIR)/$$build_type ]; then \
			$(MAKE) -C $(BUILD_DIR)/$$build_type clean; \
		fi; \
	done

realclean:
	@rm -rf $(BUILD_DIR)
