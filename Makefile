BUILD_TYPE ?= Release
CMAKE_ARGS ?=

ifeq ($(OS),Windows_NT)
    NATIVE := windows-x64-native
    WINDOWS := windows-x64-native
else
    HOST := $(shell uname -s)
    NATIVE := $(if $(filter Darwin,$(HOST)),macos-arm64,linux-x64)
    WINDOWS := windows-x64
endif

PRESETS := linux-x64 windows-x64 windows-x64-native macos-arm64

ANDROID_PRESETS := android-arm64 android-x64
QT_ANDROID_ENV ?= $(HOME)/develop/qt-cross/env.sh

.PHONY: android $(ANDROID_PRESETS) all linux windows macos run test lint clean help $(PRESETS)
all: $(NATIVE)
linux: linux-x64
windows: $(WINDOWS)
macos: macos-arm64

android: android-arm64

$(ANDROID_PRESETS):
	. "$(QT_ANDROID_ENV)" && cmake --preset $@ $(CMAKE_ARGS) && cmake --build --preset $@

$(PRESETS):
	cmake --preset $@ -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) $(CMAKE_ARGS)
	cmake --build --preset $@ --parallel

run: $(NATIVE)
	cmake --build --preset $(NATIVE) --target run

test: $(NATIVE)
	ctest --test-dir build/$(NATIVE) --output-on-failure --no-tests=error

lint: $(NATIVE)
	cmake --build --preset $(NATIVE) --target all_qmllint

clean:
	cmake -E rm -rf $(addprefix build/,$(PRESETS) $(ANDROID_PRESETS))

help:
	@echo "make                 Build $(NATIVE) (BUILD_TYPE=Release or Debug)"
	@echo "make linux           Build Linux x86_64 on Linux"
	@echo "make windows         Build Windows x86_64 on Linux (MinGW) or Windows"
	@echo "make macos           Build macOS arm64 on macOS"
	@echo "make android         Build Android arm64-v8a APK"
	@echo "make android-x64     Build Android x86_64 emulator APK"
	@echo "make run             Build and launch the native app"
	@echo "make test            Run the workflow and startup tests"
	@echo "make lint            Check the QML components"
	@echo "make clean           Remove build directories for all presets"
