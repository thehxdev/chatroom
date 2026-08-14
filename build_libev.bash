#!/usr/bin/env bash

SELF="$(dirname "$(realpath "$0")")"

LIBEV_SOURCE_DIR="$SELF/third-party/libev"

cd "$LIBEV_SOURCE_DIR"

make distclean
"$LIBEV_SOURCE_DIR/configure" --prefix="$SELF/libev"
make -j$(nproc)
make install
make distclean

cd "$SELF"
