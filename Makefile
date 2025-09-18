# ===================== Makefile =====================
# Wrapper around CMake – build, test, run & stop
# ======================================================

# ---------------- USER‑CONFIGURABLE VARIABLES -----------------
PREFIX     ?= /usr/local          # installation prefix
BUILD_DIR  ?= build
CMAKE      ?= cmake
MAKE       ?= make

# Build type (Release, Debug, Profiling, ASan)
BUILD_TYPE ?= Release

# ---------------- DIRECTORIES & HELPERS ---------------------
# Binaries live in the project root (next to this Makefile)
BIN_DIR    := $(CURDIR)/bin
LOG_DIR    := $(BUILD_DIR)/logs
PID_FILE   := $(BUILD_DIR)/.run_pids

# ---------------- PHONY TARGETS -----------------------------
.PHONY: all configure build test clean run stop help

# ---------------- DEFAULT ----------------------------------
all: configure build

# ---------------- CONFIGURE --------------------------------
configure:
	@echo "=== Configuring project (build type: $(BUILD_TYPE)) ==="
	@mkdir -p $(BUILD_DIR)
	@cd $(BUILD_DIR) && \
	 $(CMAKE) .. -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
			        -DCMAKE_INSTALL_PREFIX=$(PREFIX)

# ---------------- BUILD ------------------------------------
build:
	@echo "=== Building project ==="
	@$(MAKE) -C $(BUILD_DIR)

# ---------------- TEST -------------------------------------
test:
	@echo "=== Running tests ==="
	@$(MAKE) -C $(BUILD_DIR) test

# ---------------- CLEAN ------------------------------------
clean:
	@echo "=== Cleaning build artifacts ==="
	@rm -rf $(BUILD_DIR)
	@rm -rf $(BIN_DIR)

# ---------------- RUN --------------------------------------
# Start binaries in background, capture their PIDs in one shell

run: build
	@echo "=== Starting dbcproxy and dbcwebconsole ==="
	@mkdir -p $(LOG_DIR)
	@> $(PID_FILE)
	@nohup $(BIN_DIR)/dbcproxy > $(LOG_DIR)/dbcproxy.log 2>&1 & \
		echo $$! >> $(PID_FILE); \
		nohup $(BIN_DIR)/dbcwebconsole > $(LOG_DIR)/dbcwebconsole.log 2>&1 & \
		echo $$! >> $(PID_FILE)
	@echo "PIDs written to $(PID_FILE)"
	@echo "logs in $(LOG_DIR)"

# ---------------- STOP ------------------------------------
stop:
	@echo "=== Stopping processes ==="
	@if test -f $(PID_FILE); then \
		xargs kill < $(PID_FILE) && rm -f $(PID_FILE); \
	else \
		echo "PID file not found. Have you run 'make run'?"; \
	fi

# ---------------- HELP ------------------------------------
help:
	@echo "Usage:"
	@echo "  make            – Configure and build the project."
	@echo "  make test       – Run the test suite."
	@echo "  make clean      – Remove the build directory."
	@echo "  make run        – Start dbcproxy and dbcwebconsole in background."
	@echo "  make stop       – Kill the processes started with 'make run'."
	@echo "  make help       – Show this help message."
