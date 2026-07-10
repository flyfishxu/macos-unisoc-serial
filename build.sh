#!/bin/sh
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
WORKSPACE=$(CDPATH= cd -- "$ROOT/.." && pwd)
DEPS="$ROOT/.deps"
LIBUSB_VERSION=1.0.30
ARCHIVE="$DEPS/libusb-$LIBUSB_VERSION.tar.bz2"
SOURCE="$DEPS/libusb-$LIBUSB_VERSION"
PREFIX="$DEPS/libusb"
SHA256=fea36f34f9156400209595e300840767ab1a385ede1dc7ee893015aea9c6dbaf

mkdir -p "$DEPS" "$ROOT/bin"

if [ ! -f "$PREFIX/lib/libusb-1.0.a" ]; then
  if [ ! -f "$ARCHIVE" ]; then
    curl -fL --retry 3 -o "$ARCHIVE" \
      "https://github.com/libusb/libusb/releases/download/v$LIBUSB_VERSION/libusb-$LIBUSB_VERSION.tar.bz2"
  fi

  ACTUAL=$(shasum -a 256 "$ARCHIVE" | awk '{print $1}')
  if [ "$ACTUAL" != "$SHA256" ]; then
    echo "libusb SHA-256 mismatch" >&2
    exit 1
  fi

  if [ ! -d "$SOURCE" ]; then
    tar -xjf "$ARCHIVE" -C "$DEPS"
  fi

  (
    cd "$SOURCE"
    ./configure --prefix="$PREFIX" --disable-shared --enable-static
    make -j"$(sysctl -n hw.ncpu)"
    make install
  )
fi

clang -std=c11 -Wall -Wextra -Wpedantic -Werror -O2 \
  -I"$PREFIX/include/libusb-1.0" \
  -I"$ROOT/src" \
  "$ROOT/src/unisoc_serial_bridge.c" "$ROOT/src/unisoc_usb.c" "$ROOT/src/catelog/unisoc_iot_catalog.c" "$PREFIX/lib/libusb-1.0.a" \
  -framework IOKit -framework CoreFoundation -framework Security \
  -lpthread -o "$ROOT/bin/unisoc-serial-bridge"

clang -std=c11 -Wall -Wextra -Wpedantic -Werror -O2 \
  -I"$PREFIX/include/libusb-1.0" \
  -I"$ROOT/src" \
  "$ROOT/src/unisoc_at_terminal.c" "$ROOT/src/unisoc_usb.c" "$ROOT/src/catelog/unisoc_iot_catalog.c" "$PREFIX/lib/libusb-1.0.a" \
  -framework IOKit -framework CoreFoundation -framework Security \
  -lpthread \
  -o "$ROOT/bin/unisoc-at-terminal"

echo "Built:"
echo "  $ROOT/bin/unisoc-serial-bridge"
echo "  $ROOT/bin/unisoc-at-terminal"
