#!/usr/bin/env bash
set -euo pipefail

cmake --install "$1" --prefix "$PWD/stage"

# The installed application must not resolve plugins from the build kit.
unset LD_LIBRARY_PATH DYLD_LIBRARY_PATH DYLD_FRAMEWORK_PATH QT_PLUGIN_PATH \
    QT_QPA_PLATFORM_PLUGIN_PATH QML_IMPORT_PATH QML2_IMPORT_PATH
case "$RUNNER_OS" in
    Linux)
        QT_QPA_PLATFORM=xcb QT_QUICK_BACKEND=software xvfb-run -a stage/bin/Underlined --smoke-test
        ;;
    Windows)
        PATH="" QT_QPA_PLATFORM=windows QSG_RHI_BACKEND=d3d11 QSG_RHI_PREFER_SOFTWARE_RENDERER=1 \
            stage/Underlined.exe --smoke-test
        ;;
    macOS)
        app=stage/Underlined.app
        test "$(plutil -extract CFBundleShortVersionString raw "$app/Contents/Info.plist")" = "$VERSION"
        codesign --force --deep --sign - "$app"
        codesign --verify --deep --strict "$app"
        QT_QUICK_BACKEND=software "$app/Contents/MacOS/Underlined" --smoke-test
        ;;
esac

if [[ "$PACKAGE" == true ]]; then
    mkdir -p artifacts
    prefix="artifacts/Underlined-$VERSION"
    case "$RUNNER_OS" in
        Linux) XZ_OPT="-T2 -7" tar -cJf "$prefix-linux-x64.tar.xz" -C stage . ;;
        Windows) (cd stage && 7z a -tzip -mx=9 "../$prefix-windows-x64.zip" ./*) ;;
        macOS) ditto -c -k --sequesterRsrc stage "$prefix-macos-arm64.zip" ;;
    esac
fi
