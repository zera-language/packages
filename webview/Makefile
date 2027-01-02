# Build native _webview module for Zera (portable across any machine / ZERA_HOME layout)

CXX ?= g++

# 1. Discover ZERA_DIR cleanly: ZERA_HOME -> zera in PATH (walk up to include/zera.h) -> local repo sibling
ifndef ZERA_DIR
  ifdef ZERA_HOME
    ZERA_DIR := $(ZERA_HOME)
  else ifeq ($(OS),Windows_NT)
    ZERA_DIR := $(shell powershell -NoProfile -Command "$$c=Get-Command zera -ErrorAction SilentlyContinue; if($$c){ $$d=Split-Path -Parent $$c.Source; while($$d){ if(Test-Path (Join-Path $$d 'include\zera.h')){ $$d; break }; $$d=Split-Path -Parent $$d } }" 2>NUL)
  else
    ZERA_DIR := $(shell sh -c 'p=$$(command -v zera 2>/dev/null); if [ -n "$$p" ]; then command -v readlink >/dev/null && p=$$(readlink -f "$$p" 2>/dev/null || printf "%s" "$$p"); d=$$(dirname "$$p"); while [ "$$d" != "/" ]; do if [ -f "$$d/include/zera.h" ]; then printf "%s" "$$d"; break; fi; d=$$(dirname "$$d"); done; fi' 2>/dev/null)
  endif
endif

ifeq ($(strip $(ZERA_DIR)),)
  ZERA_DIR := $(firstword $(wildcard ../../zera ../zera /usr/local/zera $(HOME)/.zera))
endif

# 2. Respect zpm-supplied ZERA_INCLUDE_DIR / ZERA_LIB_DIR, else resolve cleanly (space-safe)
ZERA_INCLUDE_DIR ?= $(ZERA_DIR)/include
ifndef ZERA_LIB_DIR
  ifeq ($(OS),Windows_NT)
    ZERA_LIB_DIR := $(shell powershell -NoProfile -Command "$$r='$(ZERA_DIR)'; foreach($$s in @('build\bin','lib','bin','.')){ $$p=Join-Path $$r $$s; if((Test-Path (Join-Path $$p 'libzera.dll.a')) -or (Test-Path (Join-Path $$p 'zera.dll'))){ $$p; break } }" 2>NUL)
  else
    ZERA_LIB_DIR := $(shell sh -c 'r="$(ZERA_DIR)"; for s in build/bin lib bin .; do p="$$r/$$s"; if [ -f "$$p/libzera.so" ] || [ -f "$$p/libzera.dylib" ] || [ -f "$$p/libzera.a" ]; then printf "%s" "$$p"; break; fi; done' 2>/dev/null)
  endif
  ifeq ($(strip $(ZERA_LIB_DIR)),)
    ZERA_LIB_DIR := $(ZERA_DIR)/build/bin
  endif
endif

SRC_DIR = src
BUILD_DIR = build
COMMON_SRCS = $(SRC_DIR)/wv_impl.cpp $(SRC_DIR)/wv_runtime.cpp $(SRC_DIR)/wv_window.cpp $(SRC_DIR)/wv_os_ui.cpp $(SRC_DIR)/_webview.cpp

CXXFLAGS_COMMON = -std=c++14 -O2 -Wall -Wextra -Wno-unused-parameter -DZERA_SHARED \
                  -I"$(ZERA_INCLUDE_DIR)" -I"$(SRC_DIR)" -I"$(SRC_DIR)/vendor"

ifeq ($(OS),Windows_NT)
  TARGET = _webview.dll
  SRCS = $(COMMON_SRCS) $(SRC_DIR)/wv_backend_win.cpp
  CXXFLAGS = $(CXXFLAGS_COMMON) -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN
  LDFLAGS = -shared -static-libgcc -static-libstdc++ -L"$(ZERA_LIB_DIR)" -lzera \
            -lole32 -loleaut32 -luuid -lcomctl32 -lcomdlg32 -lshell32 -lshlwapi -lgdi32 -ldwmapi -luser32 -ladvapi32
  MKDIR = if not exist $(subst /,\,$(1)) mkdir $(subst /,\,$(1))
  RM_RF = if exist $(subst /,\,$(1)) rmdir /S /Q $(subst /,\,$(1))
  RM_F  = if exist $(subst /,\,$(1)) del /Q $(subst /,\,$(1))
else
  UNAME_S := $(shell uname -s)
  CXXFLAGS = $(CXXFLAGS_COMMON) -fPIC
  ifeq ($(UNAME_S),Darwin)
    TARGET = _webview.dylib
    SRCS = $(COMMON_SRCS) $(SRC_DIR)/wv_backend_mac.mm
    LDFLAGS = -dynamiclib -L"$(ZERA_LIB_DIR)" -lzera -framework Cocoa -framework WebKit
  else
    TARGET = _webview.so
    SRCS = $(COMMON_SRCS) $(SRC_DIR)/wv_backend_linux.cpp
    PKG_CFLAGS := $(shell pkg-config --cflags gtk+-3.0 webkit2gtk-4.1 2>/dev/null || pkg-config --cflags gtk+-3.0 webkit2gtk-4.0)
    PKG_LIBS   := $(shell pkg-config --libs gtk+-3.0 webkit2gtk-4.1 2>/dev/null || pkg-config --libs gtk+-3.0 webkit2gtk-4.0)
    CXXFLAGS += $(PKG_CFLAGS)
    LDFLAGS = -shared -L"$(ZERA_LIB_DIR)" -lzera $(PKG_LIBS) -ldl
  endif
  MKDIR = mkdir -p $(1)
  RM_RF = rm -rf $(1)
  RM_F  = rm -f $(1)
endif

OBJS = $(patsubst $(SRC_DIR)/%.mm,$(BUILD_DIR)/%.o,$(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(SRCS)))

.PHONY: all clean test-native

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) -o $@ $(OBJS) $(LDFLAGS)

# Upstream webview.h + WebView2 COM macros emit noisy third-party warnings; suppress only for wv_impl.cpp.
$(BUILD_DIR)/wv_impl.o: $(SRC_DIR)/wv_impl.cpp $(SRC_DIR)/vendor/webview.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -w -c $< -o $@

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp $(SRC_DIR)/wv_runtime.h $(SRC_DIR)/wv_backend.h $(SRC_DIR)/wv_security.h $(SRC_DIR)/wv_win32_frameless.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.mm $(SRC_DIR)/wv_runtime.h $(SRC_DIR)/wv_backend.h $(SRC_DIR)/wv_security.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -ObjC++ -c $< -o $@

$(BUILD_DIR)/test_wv_native$(if $(filter Windows_NT,$(OS)),.exe,): tests/native/test_wv_native.cpp $(SRC_DIR)/wv_security.h $(SRC_DIR)/wv_win32_frameless.h | $(BUILD_DIR)
	$(CXX) -std=c++14 -O2 -Wall -Wextra -Werror $< -o $@

test-native: $(BUILD_DIR)/test_wv_native$(if $(filter Windows_NT,$(OS)),.exe,)
	$<

$(BUILD_DIR):
	@$(call MKDIR,$(BUILD_DIR))

clean:
	@$(call RM_RF,$(BUILD_DIR))
	@$(call RM_F,$(TARGET))
