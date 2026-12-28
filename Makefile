# My PC Manager — Cross-Compilation Makefile (MinGW-w64 x64)

CC          := x86_64-w64-mingw32-gcc
TARGET_NAME := PCManager.exe
BUILD_DIR   := build
TARGET      := $(BUILD_DIR)/$(TARGET_NAME)

# Default build mode when running `make` with no target
BUILD_MODE  ?= release

ifeq ($(BUILD_MODE),debug)
    MODE_CFLAGS  := -g3 -O0 -DMPM_DEBUG
    MODE_LDFLAGS :=
else ifeq ($(BUILD_MODE),release)
    MODE_CFLAGS  := -O2 -DNDEBUG
    MODE_LDFLAGS := -s
else
    $(error Invalid BUILD_MODE '$(BUILD_MODE)'. Use 'debug' or 'release'.)
endif

OBJ_DIR     := $(BUILD_DIR)/obj/$(BUILD_MODE)
MODE_TARGET := $(OBJ_DIR)/$(TARGET_NAME)

CPPFLAGS    := -Iinclude \
               -DUNICODE -D_UNICODE \
               -DWIN32_LEAN_AND_MEAN \
               -D_WIN32_WINNT=0x0A00

CFLAGS      := -std=c11 -Wall -Wextra -Wpedantic $(MODE_CFLAGS) -MMD -MP
LDFLAGS     := -mwindows -municode -static-libgcc $(MODE_LDFLAGS)
LDLIBS      := -luser32 -lkernel32 -lgdi32 -lshell32 -lole32 -luuid -ladvapi32 -liphlpapi -lws2_32 -ldnsapi -lsetupapi -lpsapi

SRCS := src/main.c \
        src/app/application.c \
        src/app/window.c \
        src/modules/power.c \
        src/modules/cleaner.c \
        src/modules/storage.c \
        src/modules/monitor.c \
        src/modules/battery.c \
        src/modules/network.c \
        src/modules/maintenance.c \
        src/modules/logger.c \
        src/platform/windows/windows_utils.c

OBJS := $(patsubst %.c,$(OBJ_DIR)/%.o,$(SRCS))
DEPS := $(OBJS:.o=.d)

.PHONY: all debug release clean help

all: $(BUILD_MODE)

debug:
	@$(MAKE) --no-print-directory BUILD_MODE=debug $(BUILD_DIR)/obj/debug/$(TARGET_NAME)
	@cp -f $(BUILD_DIR)/obj/debug/$(TARGET_NAME) $(TARGET)
	@echo "Built $(TARGET) (debug)"

release:
	@$(MAKE) --no-print-directory BUILD_MODE=release $(BUILD_DIR)/obj/release/$(TARGET_NAME)
	@cp -f $(BUILD_DIR)/obj/release/$(TARGET_NAME) $(TARGET)
	@echo "Built $(TARGET) (release)"

$(MODE_TARGET): $(OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(OBJS) -o $@ $(LDFLAGS) $(LDLIBS)

$(OBJ_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD_DIR)/obj $(TARGET)
	@echo "Cleaned build artifacts."

help:
	@echo "My PC Manager — Available make targets:"
	@echo "  make          Build the optimized Windows executable ($(TARGET))"
	@echo "  make debug    Build with debugging symbols (-g3 -O0 -DMPM_DEBUG)"
	@echo "  make release  Build an optimized, stripped release executable"
	@echo "  make clean    Remove generated object files and executable"
	@echo "  make help     Display this help message"

-include $(DEPS)
