#!/usr/bin/env bash
set -euo pipefail

build=$1
keystore=$2
password_file=$3
# Pin the public certificate from the first release APK. Never export the private key.
release_cert_sha256=a651566dcd4b19386ec434289edc119e1a27158111f2b3b1d5dcf9ebf9058076

cache_value() {
    sed -n "s/^$1:[^=]*=//p" "$build/CMakeCache.txt"
}

tools="$ANDROID_SDK_ROOT/build-tools/$(cache_value QT_ANDROID_SDK_BUILD_TOOLS_REVISION)"
name="Underlined-$(cache_value CMAKE_PROJECT_VERSION)-$(cache_value ANDROID_ABI)-release.apk"
mkdir -p build/releases
apk=$(mktemp build/releases/.signing.XXXXXXXX.apk)
trap 'unlink "$apk"' EXIT

"$tools/apksigner" sign --ks "$keystore" --ks-type PKCS12 --ks-key-alias underlined-release \
    --ks-pass "file:$password_file" --debuggable-apk-permitted false \
    --v4-signing-enabled false --out "$apk" "$build/android-build/Underlined.apk" </dev/null

"$tools/zipalign" -c -P 16 4 "$apk"
cert=$("$tools/apksigner" verify --print-certs "$apk" |
    sed -n 's/^Signer #[0-9]* certificate SHA-256 digest: //p')
if [[ "$cert" != "$release_cert_sha256" ]]; then
    echo 'APK signing certificate does not match the Underlined release certificate.' >&2
    exit 1
fi

mv "$apk" "build/releases/$name"
trap - EXIT
(cd build/releases && sha256sum "$name" > "$name.sha256")
echo "Signed and verified build/releases/$name"
