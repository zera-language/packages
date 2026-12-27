CC = gcc
ZERA_ROOT ?= ../../zera
ZERA_DIR := $(if $(wildcard ../../include/zera.h),../..,$(ZERA_ROOT))
CFLAGS = -Wall -Wextra -std=c99 -O2 -DZERA_SHARED -I$(ZERA_DIR)/include -Isrc
ifeq ($(OS),Windows_NT)
OUT = _raylib.dll
LDFLAGS = -L$(ZERA_DIR)/build/bin -lzera -lraylib -lm
MKDIR_BUILD = @if not exist build mkdir build 2>nul
RM_BUILD = @if exist $(OUT) del /f /q $(OUT) & if exist build rmdir /s /q build
else
CFLAGS += -fPIC
UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
OUT = _raylib.dylib
LDFLAGS = -L$(ZERA_DIR)/build/bin -lzera -lraylib -lm -Wl,-rpath,@loader_path/$(ZERA_DIR)/build/bin
else
OUT = _raylib.so
LDFLAGS = -L$(ZERA_DIR)/build/bin -lzera -lraylib -lm -Wl,-rpath,'$$ORIGIN/$(ZERA_DIR)/build/bin'
endif
MKDIR_BUILD = @mkdir -p build
RM_BUILD = @rm -rf $(OUT) build
endif

SRCS = src/_raylib.c src/rl_common.c src/rl_core.c src/rl_input.c \
       src/rl_shapes.c src/rl_textures.c src/rl_text.c src/rl_models.c src/rl_audio.c
OBJS = $(patsubst src/%.c,build/%.o,$(SRCS))

all: $(OUT)

build/%.o: src/%.c src/rl_common.h
	$(MKDIR_BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(OUT): $(OBJS)
	$(CC) -shared $(OBJS) -o $@ $(LDFLAGS)

clean:
	$(RM_BUILD)

.PHONY: all clean
