# Build native _webview module for Zera

CXX ?= g++
ZERA_DIR ?= $(firstword $(wildcard ../../zera ../zera))
ifeq ($(ZERA_DIR),)
  ifdef ZERA_HOME
    ZERA_DIR := $(ZERA_HOME)
  else ifeq ($(OS),Windows_NT)
    ZERA_DIR := $(shell powershell -NoProfile -Command "$$c=Get-Command zera -ErrorAction SilentlyContinue; if($$c){ Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $$c.Source)) }" 2>NUL)
  else
    ZERA_DIR := $(shell sh -c 'p=$$(command -v zera 2>/dev/null); [ -n "$$p" ] && dirname "$$(dirname "$$(dirname "$$p")")"' 2>/dev/null)
  endif
endif
ZERA_INCLUDE_DIR ?= $(ZERA_DIR)/include
ZERA_LIB_DIR     ?= $(ZERA_DIR)/build/bin

SRC_DIR = src
BUILD_DIR = build
SRCS = $(SRC_DIR)/wv_impl.cpp $(SRC_DIR)/wv_runtime.cpp $(SRC_DIR)/wv_window.cpp $(SRC_DIR)/wv_os_ui.cpp $(SRC_DIR)/_webview.cpp
OBJS = $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(SRCS))

CXXFLAGS_COMMON = -std=c++14 -O2 -Wall -Wextra -Wno-unused-parameter -DZERA_SHARED \
                  -I"$(ZERA_INCLUDE_DIR)" -I"$(SRC_DIR)" -I"$(SRC_DIR)/vendor"

ifeq ($(OS),Windows_NT)
  TARGET = _webview.dll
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
    LDFLAGS = -dynamiclib -L"$(ZERA_LIB_DIR)" -lzera -framework Cocoa -framework WebKit
  else
    TARGET = _webview.so
    PKG_CFLAGS := $(shell pkg-config --cflags gtk+-3.0 webkit2gtk-4.1 2>/dev/null || pkg-config --cflags gtk+-3.0 webkit2gtk-4.0)
    PKG_LIBS   := $(shell pkg-config --libs gtk+-3.0 webkit2gtk-4.1 2>/dev/null || pkg-config --libs gtk+-3.0 webkit2gtk-4.0)
    CXXFLAGS += $(PKG_CFLAGS)
    LDFLAGS = -shared -L"$(ZERA_LIB_DIR)" -lzera $(PKG_LIBS)
  endif
  MKDIR = mkdir -p $(1)
  RM_RF = rm -rf $(1)
  RM_F  = rm -f $(1)
endif

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) -o $@ $(OBJS) $(LDFLAGS)

# Upstream webview.h + WebView2 COM macros emit noisy third-party warnings; suppress only for wv_impl.cpp.
$(BUILD_DIR)/wv_impl.o: $(SRC_DIR)/wv_impl.cpp $(SRC_DIR)/vendor/webview.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -w -c $< -o $@

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp $(SRC_DIR)/wv_runtime.h | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR):
	@$(call MKDIR,$(BUILD_DIR))

clean:
	@$(call RM_RF,$(BUILD_DIR))
	@$(call RM_F,$(TARGET))
