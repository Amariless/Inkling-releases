#!/usr/bin/env bash
# Builds a portable Inkling AppImage for this machine's processor (x86_64 or
# aarch64) that runs on practically any
# distribution from the last years (build it on the oldest one you target,
# e.g. Ubuntu 22.04, so the glibc requirement stays low).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
WORK="${WORK:-$ROOT/build-appimage}"
mkdir -p "$WORK" && cd "$WORK"
rm -rf AppDir   # never mix in files from an earlier build

cmake -S "$ROOT" -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
DESTDIR="$WORK/AppDir" cmake --install build
# Spell checking dictionaries, found by the app in usr/share/inkling/dictionaries.
"$ROOT/packaging/fetch-dictionaries.sh" "$WORK/AppDir/usr/share/inkling/dictionaries"

ARCH="$(uname -m)"   # x86_64 or aarch64
fetch() { [ -f "$1" ] || { curl -fL -o "$1" "$2"; chmod +x "$1"; }; }
fetch "linuxdeploy-$ARCH.AppImage" "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-$ARCH.AppImage"
fetch "linuxdeploy-plugin-qt-$ARCH.AppImage" "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-$ARCH.AppImage"
# Blank the AppImage mark (bytes 8-10 of the ELF header): with it, an emulated
# ARM64 build (QEMU) doesn't recognise the tools as ARM64 programs. They still
# run normally without it.
for t in "linuxdeploy-$ARCH.AppImage" "linuxdeploy-plugin-qt-$ARCH.AppImage"; do
    printf '\0\0\0' | dd of="$t" bs=1 seek=8 count=3 conv=notrunc status=none
done

# Wayland and X11 platform plugins are both bundled. The Wayland one is
# libqwayland.so in recent Qt and libqwayland-{generic,egl}.so before that.
QMAKE="$(command -v qmake6 || command -v qmake)"
QT_PLUGINS="$("$QMAKE" -query QT_INSTALL_PLUGINS)"
# linuxdeploy finds Qt's libraries through the loader path.
export LD_LIBRARY_PATH="$("$QMAKE" -query QT_INSTALL_LIBS)${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
PLATFORMS="libqxcb.so"
for p in libqwayland.so libqwayland-generic.so libqwayland-egl.so; do
    if [ -f "$QT_PLUGINS/platforms/$p" ]; then PLATFORMS="$PLATFORMS;$p"; fi
done
export EXTRA_PLATFORM_PLUGINS="$PLATFORMS"
export EXTRA_QT_MODULES="waylandcompositor"
if [ -n "${VERSION:-}" ]; then
    # Release builds: a fixed name, and where to look for newer versions
    # (AppImageUpdate, AppImageLauncher), matched by the .zsync next to it.
    export LDAI_OUTPUT="Inkling-$VERSION-Linux-$ARCH.AppImage"
    export LDAI_UPDATE_INFORMATION="gh-releases-zsync|Amariless|Inkling-releases|latest|Inkling-*-Linux-$ARCH.AppImage.zsync"
fi
# Qt opens OpenSSL at run time, so it is not found as a dependency, and not
# every system has the version Qt was built for: without it there are no updates.
mkdir -p AppDir/usr/plugins/tls
cp "$QT_PLUGINS/tls/libqopensslbackend.so" AppDir/usr/plugins/tls/
SSL=()
for lib in libssl.so.3 libcrypto.so.3; do
    path="$(ldconfig -p | awk -v l="$lib" -v a="$([ "$ARCH" = aarch64 ] && echo AArch64 || echo x86-64)" '$1 == l && index($0, a) {print $NF; exit}')"
    [ -n "$path" ] || { echo "$lib not found (install OpenSSL 3)" >&2; exit 1; }
    SSL+=(--library "$path")
done
"./linuxdeploy-$ARCH.AppImage" --appdir AppDir \
    --desktop-file "$ROOT/packaging/linux/inkling.desktop" \
    --icon-file "$ROOT/resources/icons/inkling-256.png" --icon-filename inkling \
    "${SSL[@]}" \
    --plugin qt --output appimage
echo "AppImage ready in $WORK"
