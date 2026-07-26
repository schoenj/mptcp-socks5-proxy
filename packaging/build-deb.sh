#!/bin/sh
set -eu

ARCH="${ARCH:-amd64}"
PACKAGE="mptcp-socks5-relay"
SCRIPT_DIR="$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)"
PROJECT_DIR="$(dirname -- "$SCRIPT_DIR")"
BUILD_DIR="$PROJECT_DIR/build/deb"
OUTPUT_DIR="$PROJECT_DIR/dist"

VERSION_PREFIX="$(tr -d '[:space:]' < "$PROJECT_DIR/versions.txt")"

if ! git -C "$PROJECT_DIR" ls-files --error-unmatch versions.txt >/dev/null 2>&1 ||
   ! git -C "$PROJECT_DIR" diff --quiet HEAD -- versions.txt; then
    # A new or locally changed prefix starts a new version line at patch zero.
    VERSION_COMMIT_COUNT=0
else
    VERSION_BASE_COMMIT="$(git -C "$PROJECT_DIR" log -1 --format=%H -- versions.txt)"
    VERSION_COMMIT_COUNT="$(git -C "$PROJECT_DIR" rev-list --count "$VERSION_BASE_COMMIT..HEAD")"
fi

VERSION="${VERSION_PREFIX}${VERSION_COMMIT_COUNT}"
PACKAGE_ROOT="$BUILD_DIR/${PACKAGE}_${VERSION}_${ARCH}"

case "$VERSION" in
    *[!0-9A-Za-z.+:~-]*|'')
        echo "Invalid Debian package version: $VERSION" >&2
        exit 1
        ;;
esac

echo "Building $PACKAGE version $VERSION for $ARCH"

if ! command -v dpkg-deb >/dev/null 2>&1; then
    echo "dpkg-deb is required to build the package." >&2
    exit 1
fi

CMAKE_BUILD_DIR="$PROJECT_DIR/build/package"
cmake -S "$PROJECT_DIR" -B "$CMAKE_BUILD_DIR" \
    -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_TESTING=OFF
cmake --build "$CMAKE_BUILD_DIR" --parallel

rm -rf "$PACKAGE_ROOT"
install -d \
    "$PACKAGE_ROOT/DEBIAN" \
    "$PACKAGE_ROOT/etc/$PACKAGE" \
    "$PACKAGE_ROOT/usr/bin" \
    "$PACKAGE_ROOT/usr/lib/$PACKAGE" \
    "$PACKAGE_ROOT/usr/lib/systemd/system" \
    "$PACKAGE_ROOT/usr/share/doc/$PACKAGE/examples" \
    "$OUTPUT_DIR"

install -m 0755 "$CMAKE_BUILD_DIR/mptcp_proxy" \
    "$PACKAGE_ROOT/usr/bin/mptcp_proxy"
install -m 0755 "$SCRIPT_DIR/mptcp-socks5-relay-start" \
    "$PACKAGE_ROOT/usr/lib/$PACKAGE/start"
install -m 0644 "$SCRIPT_DIR/default.conf" \
    "$PACKAGE_ROOT/etc/$PACKAGE/default.conf"
install -m 0644 "$SCRIPT_DIR/entry.conf.example" \
    "$PACKAGE_ROOT/usr/share/doc/$PACKAGE/examples/entry.conf"
install -m 0644 "$SCRIPT_DIR/exit.conf.example" \
    "$PACKAGE_ROOT/usr/share/doc/$PACKAGE/examples/exit.conf"
install -m 0644 "$SCRIPT_DIR/network-list.example" \
    "$PACKAGE_ROOT/usr/share/doc/$PACKAGE/examples/network-list.conf"
install -m 0644 "$SCRIPT_DIR/mptcp-socks5-relay@.service" \
    "$PACKAGE_ROOT/usr/lib/systemd/system/$PACKAGE@.service"

sed "s/@VERSION@/$VERSION/g; s/@ARCH@/$ARCH/g" \
    "$SCRIPT_DIR/debian/control" > "$PACKAGE_ROOT/DEBIAN/control"
install -m 0644 "$SCRIPT_DIR/debian/conffiles" "$PACKAGE_ROOT/DEBIAN/conffiles"
install -m 0755 "$SCRIPT_DIR/debian/postinst" "$PACKAGE_ROOT/DEBIAN/postinst"
install -m 0755 "$SCRIPT_DIR/debian/prerm" "$PACKAGE_ROOT/DEBIAN/prerm"
install -m 0755 "$SCRIPT_DIR/debian/postrm" "$PACKAGE_ROOT/DEBIAN/postrm"

dpkg-deb --root-owner-group --build \
    "$PACKAGE_ROOT" "$OUTPUT_DIR/${PACKAGE}_${VERSION}_${ARCH}.deb"
