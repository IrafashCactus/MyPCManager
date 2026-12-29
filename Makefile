# My PC Manager — MinGW-w64 C11/C++17 build (Windows x64)

CC          := x86_64-w64-mingw32-gcc
CXX         := x86_64-w64-mingw32-g++
WINDRES     := x86_64-w64-mingw32-windres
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
CXXFLAGS    := -std=c++17 -Wall -Wextra -Wpedantic $(MODE_CFLAGS) -MMD -MP
LDFLAGS     := -mwindows -municode $(MODE_LDFLAGS)
LDLIBS      := -luser32 -lkernel32 -lgdi32 -ldwmapi -lshell32 -lole32 -lwindowscodecs -luuid -ladvapi32 -liphlpapi -lws2_32 -ldnsapi -lsetupapi -lpsapi -ld3d11 -ldxgi -ld3dcompiler -limm32

# Independent compile/link check for the public C APIs from a C++17 caller.
INTEROP_DIR      := $(BUILD_DIR)/obj/interop
INTEROP_TARGET   := $(INTEROP_DIR)/CxxLinkSmoke.exe
INTEROP_C_SRCS   := src/modules/power.c \
                    src/modules/cleaner.c \
                    src/modules/storage.c \
                    src/modules/monitor.c \
                    src/modules/battery.c \
                    src/modules/network.c \
                    src/modules/maintenance.c \
                    src/modules/logger.c \
                    src/platform/windows/windows_utils.c
INTEROP_CPP_SRCS := tests/interop/cxx_link_smoke.cpp
INTEROP_C_OBJS   := $(patsubst %.c,$(INTEROP_DIR)/%.o,$(INTEROP_C_SRCS))
INTEROP_CPP_OBJS := $(patsubst %.cpp,$(INTEROP_DIR)/%.o,$(INTEROP_CPP_SRCS))
INTEROP_OBJS     := $(INTEROP_C_OBJS) $(INTEROP_CPP_OBJS)
INTEROP_DEPS     := $(INTEROP_OBJS:.o=.d)
INTEROP_CFLAGS   := -std=c11 -Wall -Wextra -Wpedantic -O0 -MMD -MP
INTEROP_CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -O0 -MMD -MP

UNIT_DIR        := $(BUILD_DIR)/obj/unit
UNIT_TARGET     := $(UNIT_DIR)/power_cleaner_smoke.exe
UNIT_C_SRCS     := src/modules/power.c \
                   src/modules/cleaner.c \
                   src/modules/logger.c \
                   src/modules/storage.c \
                   src/platform/windows/windows_utils.c \
                   tests/unit/power_cleaner_smoke.c
UNIT_OBJS       := $(patsubst %.c,$(UNIT_DIR)/%.o,$(UNIT_C_SRCS))
UNIT_DEPS       := $(UNIT_OBJS:.o=.d)
UNIT_CFLAGS     := -std=c11 -Wall -Wextra -Wpedantic -O0 -MMD -MP

IMGUI_DIR := third_party/imgui

C_SRCS := src/main.c \
        src/modules/power.c \
        src/modules/cleaner.c \
        src/modules/storage.c \
        src/modules/monitor.c \
        src/modules/battery.c \
        src/modules/network.c \
        src/modules/maintenance.c \
        src/modules/logger.c \
        src/platform/windows/windows_utils.c

CXX_SRCS := src/gui/imgui_host.cpp \
            $(IMGUI_DIR)/imgui.cpp \
            $(IMGUI_DIR)/imgui_draw.cpp \
            $(IMGUI_DIR)/imgui_tables.cpp \
            $(IMGUI_DIR)/imgui_widgets.cpp \
            $(IMGUI_DIR)/backends/imgui_impl_win32.cpp \
            $(IMGUI_DIR)/backends/imgui_impl_dx11.cpp

CPPFLAGS += -I$(IMGUI_DIR) -I$(IMGUI_DIR)/backends

C_OBJS := $(patsubst %.c,$(OBJ_DIR)/%.o,$(C_SRCS))
CXX_OBJS := $(patsubst %.cpp,$(OBJ_DIR)/%.o,$(CXX_SRCS))
RESOURCE_OBJ := $(OBJ_DIR)/resources/app_res.o
OBJS := $(C_OBJS) $(CXX_OBJS) $(RESOURCE_OBJ)
DEPS := $(OBJS:.o=.d)

ifeq ($(BUILD_MODE),debug)
    RESOURCE_CPPFLAGS := -DMPM_DEBUG
else
    RESOURCE_CPPFLAGS :=
endif

.PHONY: all debug release interop-check unit-check integration-check test installer clean help

all: $(BUILD_MODE)

debug:
	@$(MAKE) --no-print-directory BUILD_MODE=debug $(BUILD_DIR)/obj/debug/$(TARGET_NAME)
	@cp -f $(BUILD_DIR)/obj/debug/$(TARGET_NAME) $(TARGET)
	@echo "Built $(TARGET) (debug)"

release:
	@$(MAKE) --no-print-directory BUILD_MODE=release $(BUILD_DIR)/obj/release/$(TARGET_NAME)
	@cp -f $(BUILD_DIR)/obj/release/$(TARGET_NAME) $(TARGET)
	@echo "Built $(TARGET) (release)"

interop-check: $(INTEROP_TARGET)
	@echo "Built C++/C interoperability smoke check ($(INTEROP_TARGET))"

unit-check: $(UNIT_TARGET)
	@echo "Built unit smoke test ($(UNIT_TARGET)); execution requires Windows/Wine."

integration-check: interop-check unit-check
	@echo "Built integration and interoperability checks."

test: integration-check
	@echo "Cross-compiled test suite. Windows PE execution requires Windows runtime or Wine."

installer: release
	powershell.exe -NoProfile -ExecutionPolicy Bypass -File scripts/build_installer.ps1

$(UNIT_TARGET): $(UNIT_OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(UNIT_OBJS) -o $@ -static-libgcc $(LDLIBS)

$(UNIT_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(UNIT_CFLAGS) -c $< -o $@

$(INTEROP_TARGET): $(INTEROP_OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(INTEROP_OBJS) -o $@ -static-libgcc -static-libstdc++ $(LDLIBS)

$(INTEROP_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(INTEROP_CFLAGS) -c $< -o $@

$(INTEROP_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(INTEROP_CXXFLAGS) -c $< -o $@

$(MODE_TARGET): $(OBJS)
	@mkdir -p $(dir $@)
	$(CXX) $(OBJS) -o $@ $(LDFLAGS) -static-libgcc -static-libstdc++ $(LDLIBS)

$(OBJ_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(RESOURCE_OBJ): resources/app.rc assets/shine_cactus_app.ico assets/shine_cactus_app.jpeg \
		assets/shine_cactus_logo.jpeg assets/shine_cactus_wordmark.jpeg include/gui/resource.h
	@mkdir -p $(dir $@)
	$(WINDRES) $(RESOURCE_CPPFLAGS) -Iinclude -i $< -O coff -o $@

clean:
	rm -rf $(BUILD_DIR)/obj $(TARGET)
	@echo "Cleaned build artifacts."

help:
	@echo "My PC Manager — Available make targets:"
	@echo "  make          Build the optimized Windows executable ($(TARGET))"
	@echo "  make debug    Build with debugging symbols (-g3 -O0 -DMPM_DEBUG)"
	@echo "  make release  Build an optimized, stripped release executable"
	@echo "  make interop-check  Compile/link C modules with a C++17 smoke test"
	@echo "  make unit-check     Compile focused C unit smoke tests"
	@echo "  make integration-check  Build interoperability and integration smoke tests"
	@echo "  make test           Build the full cross-compiled test suite"
	@echo "  make installer      Build the Release EXE and Inno Setup installer (Windows only)"
	@echo "  make clean    Remove generated object files and executable"
	@echo "  make help     Display this help message"

-include $(DEPS) $(INTEROP_DEPS) $(UNIT_DEPS)
