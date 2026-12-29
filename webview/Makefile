CXX = g++
ZERA_ROOT ?= $(if $(ZERA_HOME),$(ZERA_HOME),../../zera)
ZERA_DIR := $(if $(wildcard ../../include/zera.h),../..,$(ZERA_ROOT))
ZERA_INC ?= $(if $(ZERA_INCLUDE_DIR),$(ZERA_INCLUDE_DIR),$(ZERA_DIR)/include)
ZERA_LIB ?= $(if $(ZERA_LIB_DIR),$(ZERA_LIB_DIR),$(ZERA_DIR)/build/bin)
CXXFLAGS = -Wall -Wextra -std=c++14 -O2 -DZERA_SHARED -I"$(ZERA_INC)" -Isrc -Isrc/vendor

ifeq ($(OS),Windows_NT)
OUT = _webview.dll
CXXFLAGS += -DUNICODE -D_UNICODE
LDFLAGS = -L"$(ZERA_LIB)" -lzera -lole32 -lshell32 -lshlwapi -luser32 -lversion -lcomdlg32 -ladvapi32 -ldwmapi -luuid
MKDIR_BUILD = @if not exist build mkdir build 2>nul
RM_BUILD = @if exist $(OUT) del /f /q $(OUT) & if exist build rmdir /s /q build
else
CXXFLAGS += -fPIC
UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
OUT = _webview.dylib
LDFLAGS = -L"$(ZERA_LIB)" -lzera -framework WebKit -framework Cocoa -Wl,-rpath,"$(ZERA_LIB)"
else
OUT = _webview.so
WEBKIT_FLAGS := $(shell pkg-config --cflags --libs webkit2gtk-4.0 gtk+-3.0 2>/dev/null)
LDFLAGS = -L"$(ZERA_LIB)" -lzera $(if $(WEBKIT_FLAGS),$(WEBKIT_FLAGS),-lwebkit2gtk-4.0 -lgtk-3) -Wl,-rpath,'$(ZERA_LIB)'
endif
MKDIR_BUILD = @mkdir -p build
RM_BUILD = @rm -rf $(OUT) build
endif

SRCS = src/_webview.cpp src/wv_impl.cpp src/wv_common.cpp src/wv_app.cpp \
       src/wv_window.cpp src/wv_callbacks.cpp src/wv_dialogs.cpp src/wv_menu_tray.cpp
OBJS = $(patsubst src/%.cpp,build/%.o,$(SRCS))

all: $(OUT)

build/%.o: src/%.cpp src/wv_common.h
	$(MKDIR_BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT): $(OBJS)
	$(CXX) -shared $(OBJS) -o $@ $(LDFLAGS)

clean:
	$(RM_BUILD)

.PHONY: all clean
