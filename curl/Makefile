# Build native _curl module for Zera (portable across any machine / ZERA_HOME layout)

CC ?= gcc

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
SRCS = $(SRC_DIR)/_curl.c
OBJS = $(BUILD_DIR)/_curl.o

CFLAGS_COMMON = -std=c99 -O2 -Wall -Wextra -Wno-unused-parameter -DZERA_SHARED -I"$(ZERA_INCLUDE_DIR)"

ifeq ($(OS),Windows_NT)
  TARGET = _curl.dll
  CFLAGS = $(CFLAGS_COMMON)
  LDFLAGS = -shared -static-libgcc -L"$(ZERA_LIB_DIR)" -lzera -lcurl
  MKDIR = if not exist $(subst /,\,$(1)) mkdir $(subst /,\,$(1))
  RM_RF = if exist $(subst /,\,$(1)) rmdir /S /Q $(subst /,\,$(1))
  RM_F  = if exist $(subst /,\,$(1)) del /Q $(subst /,\,$(1))
else
  UNAME_S := $(shell uname -s)
  PKG_CURL_CFLAGS := $(shell pkg-config --cflags libcurl 2>/dev/null)
  PKG_CURL_LIBS   := $(shell pkg-config --libs libcurl 2>/dev/null)
  ifeq ($(strip $(PKG_CURL_LIBS)),)
    PKG_CURL_LIBS := -lcurl
  endif
  CFLAGS = $(CFLAGS_COMMON) $(PKG_CURL_CFLAGS) -fPIC
  ifeq ($(UNAME_S),Darwin)
    TARGET = _curl.dylib
    LDFLAGS = -dynamiclib -L"$(ZERA_LIB_DIR)" -lzera $(PKG_CURL_LIBS)
  else
    TARGET = _curl.so
    LDFLAGS = -shared -L"$(ZERA_LIB_DIR)" -lzera $(PKG_CURL_LIBS)
  endif
  MKDIR = mkdir -p $(1)
  RM_RF = rm -rf $(1)
  RM_F  = rm -f $(1)
endif

.PHONY: all clean test-native

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) -o $@ $(OBJS) $(LDFLAGS)

$(BUILD_DIR)/_curl.o: $(SRC_DIR)/_curl.c $(SRC_DIR)/curl_internal.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/test_curl_native$(if $(filter Windows_NT,$(OS)),.exe,): tests/native/test_curl_native.c $(SRC_DIR)/curl_internal.h | $(BUILD_DIR)
	$(CC) -std=c99 -O2 -Wall -Wextra -Werror $< -o $@

test-native: $(BUILD_DIR)/test_curl_native$(if $(filter Windows_NT,$(OS)),.exe,)
	$<

$(BUILD_DIR):
	@$(call MKDIR,$(BUILD_DIR))

clean:
	@$(call RM_RF,$(BUILD_DIR))
	@$(call RM_F,$(TARGET))
