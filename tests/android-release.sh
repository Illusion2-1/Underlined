#!/usr/bin/env bash
# Inspect the final APK, not androiddeployqt's staging tree (which may contain old plugins).
set -euo pipefail
apk=${1:?Usage: bash tests/android-release.sh release.apk}
tools="${ANDROID_SDK_ROOT}/build-tools/36.0.0"
files=$(unzip -Z1 "$apk")
resources=$("$tools/aapt2" dump resources "$apk")

require() {
    grep -Fq -- "$1" <<< "$files" || { echo "Missing from APK: $1" >&2; exit 1; }
}

# Qt loads the libraries in these resource arrays before starting main().
grep -q 'array/qt_libs' <<< "$resources"
entries=$(grep -oE '"(arm64-v8a|x86_64);[^"]+"' <<< "$resources" | tr -d '"')
while IFS=';' read -r abi name; do
    [[ "$name" == *.so ]] || name="lib${name}.so"
    require "lib/$abi/$name"
done <<< "$entries"

for plugin in platforms_qtforandroid sqldrivers_qsqlite tls_qopensslbackend imageformats_qjpeg; do
    require "libplugins_${plugin}_"
done
require 'libqml_QtQuick_Controls_Basic_qtquickcontrols2basicstyleplugin_'
for script in Latn Hani Jpan Kore; do
    require "/${script}_ctc/optical/lstm_model.fb"
done
# R8 can leave a registrar class in the DEX but remove its reflective constructor.
constructors=$("$tools/dexdump" -l xml "$apk" | grep '<constructor name=')
for registrar in CommonComponentRegistrar VisionCommonRegistrar TextRegistrar; do
    grep -Fq "name=\"$registrar\"" <<< "$constructors" || { echo "Missing constructor: $registrar" >&2; exit 1; }
done
if grep -E -e 'libQt6(QuickDialogs2|LabsFolderListModel|Svg|QuickEffects)' \
        -e 'libqml_QtQuick_Dialogs_|libplugins_(qmltooling_|imageformats_qsvg_)' \
        -e 'libqml_QtQuick_Controls_(FluentWinUI3|Fusion|Imagine|Material|Universal)_' <<< "$files"; then
    echo "Unexpected Qt modules or plugins in release APK" >&2
    exit 1
fi
