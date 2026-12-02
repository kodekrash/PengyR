#!/bin/bash
# Build PengyR AppImage
# Requires: linuxdeploy + linuxdeploy-plugin-qt in appimage/tools/
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
APPIMAGE_DIR="$ROOT"
TOOLS="$APPIMAGE_DIR/tools"
APPDIR="$APPIMAGE_DIR/PengyR.AppDir"
PROJECT_ROOT="$(dirname "$ROOT")"

# This fork names its binary and its AppImage after itself, so an installed
# pengy-kodekrash never shadows an upstream pengy from a distro package. Keep it
# in step with the desktop entry's Exec= below, or the AppImage will launch
# nothing.
FORK_SUFFIX="kodekrash"
APP_BINARY="pengy-$FORK_SUFFIX"

# The artifact name carries the base release and the build time:
#
#   PengyR-kodekrash-v1.16.2-20261202-1145-x86_64.AppImage
#                  ^^^^^^^  ^^^^^^^^^^^^^
#                  Pat's    when this build was made
#
# The base version is upstream's, read from Cargo.toml -- this fork does not bump
# it, so it names the patw/PengyR release the fork sits on. Two builds of the same
# base are then told apart by the stamp, which is why the stamp is here and the
# commit is not: a filename is for a human choosing a file, and "which one is
# newer" is the question they are asking. The commit is in the About tab.
BASE_VERSION="$(grep -oP '^version\s*=\s*"\K[0-9.]+' "$PROJECT_ROOT/Cargo.toml" | head -1)"
if [ -z "$BASE_VERSION" ]; then
    echo "ERROR: could not read the base version from $PROJECT_ROOT/Cargo.toml" >&2
    exit 1
fi
BUILD_STAMP="$(date +%Y%m%d-%H%M)"
APPIMAGE_NAME="PengyR-$FORK_SUFFIX-v$BASE_VERSION-$BUILD_STAMP-x86_64.AppImage"

echo "==> Cleaning AppDir..."
rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/share/icons/hicolor/256x256/apps" \
         "$APPDIR/usr/share/applications" "$APPDIR/usr/plugins/platforms" \
         "$APPDIR/usr/lib"

# 1. Build Rust core (release)
echo "==> Building Rust core..."
cd "$PROJECT_ROOT"
cargo build --release 2>&1 | tail -3

# 2. Build GUI
echo "==> Building Qt GUI..."
cd "$PROJECT_ROOT/gui"
mkdir -p build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release -DPENGY_FORK_SUFFIX="$FORK_SUFFIX" 2>&1 | grep -E "Pengy core|Fork suffix"
make -j$(nproc) 2>&1 | tail -3

# 3. Copy binary + assets to AppDir
echo "==> Assembling AppDir..."
cp "$PROJECT_ROOT/gui/build/$APP_BINARY" "$APPDIR/usr/bin/"
# The desktop entry is generated, not copied: Name and Exec have to match this
# build's own identity and binary name, and a stale copy is how an installed
# AppImage ends up launching nothing (or launching upstream's pengy).
sed -e "s|^Name=.*|Name=$( [ "$FORK_SUFFIX" = "kodekrash" ] && echo "TK1" || echo "Pengy" )|" \
    -e "s|^Exec=.*|Exec=$APP_BINARY|" \
    "$APPIMAGE_DIR/pengy.desktop" > "$APPDIR/usr/share/applications/pengy.desktop"
cp "$APPIMAGE_DIR/pengy.png" "$APPDIR/usr/share/icons/hicolor/256x256/apps/"
cp "$APPIMAGE_DIR/pengy.png" "$APPDIR/pengy.png"

# 4. Copy Wayland platform plugin + libs (linuxdeploy-plugin-qt only
#    bundles XCB by default; without wayland the AppImage falls back
#    to XWayland and looks blurry on HiDPI).
#
#    IMPORTANT: a Wayland-only compositor (niri, sway, Hyprland, ...) has no
#    X server, so an AppImage that ships *only* libqxcb.so cannot start at all
#    -- Qt picks the "wayland" plugin (because WAYLAND_DISPLAY is set), can't
#    find it, and aborts. We therefore FAIL the build if the wayland plugin
#    isn't available, rather than silently shipping an unbootable AppImage.
echo "==> Bundling Wayland plugin..."
# The wayland platform plugin file name differs by Qt build: most packagers
# ship a single `libqwayland.so`, but Debian/Ubuntu Qt 6.4 (e.g. noble) split
# it into `libqwayland-egl.so` / `libqwayland-generic.so`. mglob handles both.
# Locate the Qt6 plugin and library directories rather than hardcoding one
# distribution's layout. Debian/Ubuntu use /usr/lib/x86_64-linux-gnu, Fedora
# and friends use /usr/lib64; qmake knows its own build either way, so ask it
# first and fall back to the usual paths.
QT6_PLUGINS=""
if command -v qmake6 >/dev/null 2>&1; then
    QT6_PLUGINS="$(qmake6 -query QT_INSTALL_PLUGINS 2>/dev/null || true)"
fi
if [ -z "$QT6_PLUGINS" ] || [ ! -d "$QT6_PLUGINS/platforms" ]; then
    for candidate in /usr/lib64/qt6/plugins /usr/lib/x86_64-linux-gnu/qt6/plugins \
                     /usr/lib/qt6/plugins; do
        if [ -d "$candidate/platforms" ]; then QT6_PLUGINS="$candidate"; break; fi
    done
fi
if [ -z "$QT6_PLUGINS" ] || [ ! -d "$QT6_PLUGINS/platforms" ]; then
    echo "ERROR: could not find the Qt6 plugins directory (tried qmake6 -query" >&2
    echo "       QT_INSTALL_PLUGINS and the usual /usr/lib* locations)." >&2
    exit 1
fi
echo "    Qt6 plugins: $QT6_PLUGINS"
# The Qt6 runtime libraries live beside the plugins, not necessarily under a
# multiarch triple. Derive it from the plugin dir's parent's parent.
QT6_LIBS="$(dirname "$(dirname "$QT6_PLUGINS")")"
mapfile -t WAYLAND_PLUGINS < <(find "$QT6_PLUGINS/platforms" -maxdepth 1 -name 'libqwayland*.so' 2>/dev/null)
if [ "${#WAYLAND_PLUGINS[@]}" -gt 0 ]; then
    cp "${WAYLAND_PLUGINS[@]}" "$APPDIR/usr/plugins/platforms/"
    echo "    bundled: $(basename -a "${WAYLAND_PLUGINS[@]}" | tr '\n' ' ')"
    # Bundle the complete Qt Wayland runtime family.  The EGL platform plugin
    # needs libQt6WaylandEglClientHwIntegration.so.6 in addition to the client
    # library.  AppImages must never resolve these Qt libraries from the host.
    for pattern in libQt6Wayland*.so.6* libwayland-client.so.0* \
                   libwayland-cursor.so.0* libxkbcommon.so.0*; do
        while IFS= read -r f; do
            cp "$f" "$APPDIR/usr/lib/"
        done < <(find "$QT6_LIBS" -maxdepth 1 -name "$pattern" 2>/dev/null)
    done
    # Copy Wayland shell-integration plugins (xdg-shell etc).
    # Without these, Qt prints "No shell integration named 'xdg-shell' found"
    # and falls back to XWayland (blurry on HiDPI).
    if [ -d "$QT6_PLUGINS/wayland-shell-integration" ]; then
        mkdir -p "$APPDIR/usr/plugins/wayland-shell-integration"
        cp -a "$QT6_PLUGINS/wayland-shell-integration/"* "$APPDIR/usr/plugins/wayland-shell-integration/"
    fi
    if [ -d "$QT6_PLUGINS/wayland-graphics-integration-client" ]; then
        mkdir -p "$APPDIR/usr/plugins/wayland-graphics-integration-client"
        cp -a "$QT6_PLUGINS/wayland-graphics-integration-client/"* "$APPDIR/usr/plugins/wayland-graphics-integration-client/"
    fi
    if [ -d "$QT6_PLUGINS/wayland-decoration-client" ]; then
        mkdir -p "$APPDIR/usr/plugins/wayland-decoration-client"
        cp -a "$QT6_PLUGINS/wayland-decoration-client/"* "$APPDIR/usr/plugins/wayland-decoration-client/"
    fi
else
    echo "ERROR: no Qt6 wayland platform plugin found under $QT6_PLUGINS/platforms (libqwayland*.so)." >&2
    echo "       The AppImage would ship xcb-only and fail to start on Wayland-only" >&2
    echo "       compositors (niri/sway/Hyprland). Install the 'qt6-wayland' + " >&2
    echo "       'libqt6waylandclient6' packages (on Debian/Ubuntu), then rebuild." >&2
    exit 1
fi

# linuxdeploy fixes RPATHs for plugins it discovers itself (such as XCB), but
# not the Wayland plugins copied above.  Patch them before linuxdeploy packages
# the AppDir, otherwise an Arch host can load its newer libQt6WaylandClient
# against this AppImage's bundled Qt Core (e.g. Qt_6.11 vs Qt 6.4).
if ! command -v patchelf >/dev/null 2>&1; then
    echo "ERROR: patchelf is required to make bundled Wayland plugins self-contained." >&2
    exit 1
fi
echo "==> Setting AppImage-local RPATHs for Wayland plugins..."
while IFS= read -r -d '' plugin; do
    patchelf --set-rpath '$ORIGIN/../../lib:$ORIGIN' "$plugin"
done < <(find "$APPDIR/usr/plugins" -type f -name '*.so' \( -path '*/platforms/libqwayland*.so' -o -path '*/wayland-shell-integration/*' -o -path '*/wayland-graphics-integration-client/*' -o -path '*/wayland-decoration-client/*' \) -print0)

# 5. Run linuxdeploy with Qt plugin
echo "==> Bundling with linuxdeploy..."
export QML_SOURCES_PATHS="$PROJECT_ROOT/gui"
export LDAI_OUTPUT="$PROJECT_ROOT/$APPIMAGE_NAME"

"$TOOLS/linuxdeploy-x86_64.AppImage" \
    --appdir "$APPDIR" \
    --plugin qt \
    --desktop-file "$APPDIR/usr/share/applications/pengy.desktop" \
    --icon-file "$APPDIR/usr/share/icons/hicolor/256x256/apps/pengy.png" \
    --output appimage 2>&1

# 6. Verify the final AppImage bundles the Wayland platform plugin. linuxdeploy
#    keeps $APPDIR around after --output appimage, so checking it here both
#    catches a strippage and reminds us the published artifact must ship wayland.
echo "==> Verifying Wayland plugin made it into the AppImage..."
if ! ls "$APPDIR"/usr/plugins/platforms/libqwayland*.so >/dev/null 2>&1; then
    echo "ERROR: no 'libqwayland*.so' in $APPDIR/usr/plugins/platforms." >&2
    echo "       The AppImage would fail to start on Wayland-only compositors." >&2
    exit 1
fi
if ! ls "$APPDIR"/usr/lib/libQt6WaylandClient.so.6* >/dev/null 2>&1; then
    echo "ERROR: 'libQt6WaylandClient.so.6' is missing from $APPDIR/usr/lib." >&2
    echo "       The Wayland plugin would load but fail at runtime." >&2
    exit 1
fi
# The Wayland EGL client integration is packaged differently by Qt version:
#   - Qt <= 6.4 (Debian/Ubuntu noble): a standalone shared lib,
#     libQt6WaylandEglClientHwIntegration.so.6
#   - Qt >= 6.5 (incl. 6.10): folded into a graphics-integration *plugin*,
#     wayland-graphics-integration-client/libqt-plugin-wayland-egl.so
# Accept either form -- the invariant that matters is that some bundled Wayland
# EGL backend ships with the AppImage (never resolved from the host Qt).
if ! ls "$APPDIR"/usr/lib/libQt6WaylandEglClientHwIntegration.so.6* >/dev/null 2>&1 \
   && ! ls "$APPDIR"/usr/plugins/wayland-graphics-integration-client/lib*-wayland-egl.so >/dev/null 2>&1; then
    echo "ERROR: no bundled Wayland EGL client integration found (neither" >&2
    echo "       libQt6WaylandEglClientHwIntegration.so.6 nor a wayland-graphics-integration-client" >&2
    echo "       wayland-egl plugin is present). The EGL Wayland plugin would load" >&2
    echo "       a host Qt library at runtime." >&2
    exit 1
fi
while IFS= read -r -d '' plugin; do
    if [[ "$(patchelf --print-rpath "$plugin")" != *'$ORIGIN/../../lib'* ]]; then
        echo "ERROR: Wayland plugin lacks an AppImage-local RPATH: $plugin" >&2
        exit 1
    fi
done < <(find "$APPDIR/usr/plugins" -type f -name '*.so' \( -path '*/platforms/libqwayland*.so' -o -path '*/wayland-shell-integration/*' -o -path '*/wayland-graphics-integration-client/*' -o -path '*/wayland-decoration-client/*' \) -print0)

echo ""
echo "==> Done!"
echo "    base release: $BASE_VERSION   built: $BUILD_STAMP"
ls -lh "$PROJECT_ROOT/$APPIMAGE_NAME" 2>/dev/null || echo "AppImage not found, check output above"
