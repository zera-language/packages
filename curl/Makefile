# Build native _curl module for Zera

CC ?= gcc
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
  CFLAGS = $(CFLAGS_COMMON) -fPIC
  ifeq ($(UNAME_S),Darwin)
    TARGET = _curl.dylib
    LDFLAGS = -dynamiclib -L"$(ZERA_LIB_DIR)" -lzera -lcurl
  else
    TARGET = _curl.so
    LDFLAGS = -shared -L"$(ZERA_LIB_DIR)" -lzera -lcurl
  endif
  MKDIR = mkdir -p $(1)
  RM_RF = rm -rf $(1)
  RM_F  = rm -f $(1)
endif

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) -o $@ $(OBJS) $(LDFLAGS)

$(BUILD_DIR)/_curl.o: $(SRC_DIR)/_curl.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR):
	@$(call MKDIR,$(BUILD_DIR))

clean:
	@$(call RM_RF,$(BUILD_DIR))
	@$(call RM_F,$(TARGET))
