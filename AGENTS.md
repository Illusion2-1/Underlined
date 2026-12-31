Keep application version changes in `VERSION`. Run `GITHUB_OUTPUT=/dev/stdout cmake -P .github/scripts/version.cmake` from the repository root to check version parsing without publishing.

For Linux distribution checks, install `patchelf`, configure with `-DUNDERLINED_DEPLOY_RUNTIME=ON`, build, then run `cmake --install build/linux-x64 --prefix "$PWD/build/stage"`. Use `QT_QPA_PLATFORM=xcb QT_QUICK_BACKEND=software xvfb-run -a build/stage/bin/Underlined --smoke-test` without Qt kit environment overrides. The staged package uses the real desktop platform plugins, not the test kit's offscreen plugin.

Check workflow changes with `actionlint .github/workflows/build.yml` and `shellcheck .github/scripts/desktop.sh packaging/sign-android-release.sh tests/android-release.sh`.

Qt 6.11.2 `win64_mingw` uses MinGW 13.1.0 with MSVCRT. Keep its matching Qt tools package in Windows CI; the runner's UCRT toolchain cannot resolve `__imp___argc` from `Qt6EntryPoint`.

On Windows, run the Qt tests through CTest so the offscreen plugin sees the system fonts (`QT_QPA_FONTDIR`) and the runner captures Qt Test assertions (`QT_FORCE_STDERR_LOGGING=1`). Keep the import-link sender in a separate process: Windows named-pipe writes can wait for the receiver's event loop.
