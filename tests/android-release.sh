#!/usr/bin/env bash
# Inspect the final APK, not androiddeployqt's staging tree (which may contain old plugins).
set -euo pipefail
apk=${1:?Usage: bash tests/android-release.sh release.apk}
tools="${ANDROID_SDK_ROOT}/build-tools/36.0.0"
files=$(unzip -Z1 "$apk")
resources=$("$tools/aapt2" dump resources "$apk")

# Compressed libraries cannot be loaded directly from the APK.
manifest=$("$tools/aapt2" dump xmltree "$apk" --file AndroidManifest.xml)
grep -q 'android:extractNativeLibs(.*)=true' <<< "$manifest" || {
    echo "Release APK must extract native libraries at install time" >&2
    exit 1
}
LC_ALL=C unzip -lv "$apk" | awk '
    $NF ~ /\.(so|dex)$/ && $2 !~ /^Defl/ { print "Uncompressed release entry:", $NF; failed = 1 }
    $NF ~ /\.rcc$/ && $2 != "Stored" { print "Compressed Qt resource:", $NF; failed = 1 }
    END { exit failed }
'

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
