BUILD_TYPE ?= Release
CMAKE_ARGS ?=

ifeq ($(OS),Windows_NT)
    NATIVE := windows-x64-native
    WINDOWS := windows-x64-native
else ifeq ($(shell uname -s),Linux)
    NATIVE := linux-x64
    WINDOWS := windows-x64
endif

PRESETS := linux-x64 windows-x64 windows-x64-native

ANDROID_PRESETS := android-arm64 android-x64
ANDROID_RELEASE_DIR := build/android-arm64-release
QT_ANDROID_ENV ?= $(HOME)/develop/qt-cross/env.sh

.PHONY: android android-release $(ANDROID_PRESETS) all linux windows run test lint clean help $(PRESETS)

ifdef NATIVE
all: $(NATIVE)
linux: linux-x64
windows: $(WINDOWS)

$(PRESETS):
	cmake --preset $@ -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) $(CMAKE_ARGS)
	cmake --build --preset $@ --parallel

run: $(NATIVE)
	cmake --build --preset $(NATIVE) --target run

test: $(NATIVE)
	ctest --test-dir build/$(NATIVE) --output-on-failure --no-tests=error

lint: $(NATIVE)
	cmake --build --preset $(NATIVE) --target all_qmllint
else
all linux windows run test lint $(PRESETS):
	$(error Desktop builds require a Linux or Windows host)
endif

android: android-arm64

$(ANDROID_PRESETS):
	. "$(QT_ANDROID_ENV)" && cmake --preset $@ $(CMAKE_ARGS) && cmake --build --preset $@

android-release:
	@test -f "$(KEYSTORE)" && test -f "$(KS_PASS_FILE)" || \
		{ echo 'Set KEYSTORE and KS_PASS_FILE to the existing release files.' >&2; exit 1; }
	. "$(QT_ANDROID_ENV)" && \
		cmake --preset android-arm64 -B $(ANDROID_RELEASE_DIR) -UUNDERLINED_SETUP_PRESETS $(CMAKE_ARGS) \
			-DCMAKE_BUILD_TYPE=Release -DQT_ANDROID_SIGN_APK=OFF && \
		cmake --build $(ANDROID_RELEASE_DIR) --target apk --parallel 6 && \
		bash packaging/sign-android-release.sh $(ANDROID_RELEASE_DIR) "$(KEYSTORE)" "$(KS_PASS_FILE)"

clean:
	cmake -E rm -rf $(addprefix build/,$(PRESETS) $(ANDROID_PRESETS)) $(ANDROID_RELEASE_DIR)

help:
	@echo "make                 Build the native desktop app (BUILD_TYPE=Release or Debug)"
	@echo "make linux           Build Linux x86_64 on Linux"
	@echo "make windows         Build Windows x86_64 on Linux (MinGW) or Windows"
	@echo "make android         Build Android arm64-v8a APK"
	@echo "make android-release KEYSTORE=... KS_PASS_FILE=...  Build a signed arm64-v8a release APK"
	@echo "make android-x64     Build Android x86_64 emulator APK"
	@echo "make run             Build and launch the native app"
	@echo "make test            Run the workflow and startup tests"
	@echo "make lint            Check the QML components"
	@echo "make clean           Remove build directories for all presets"
