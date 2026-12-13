#!/usr/bin/env bash

set -xe

SELF_PATH="$(dirname "$(realpath "$0")")"

CC=${CC:-cc}
COMMON_CFLAGS="-std=gnu11 -Wall -Wextra -Wshadow -Og -g3 -Isrc -Ilibev/include -Llibev/lib"
LIBEV_SOURCE_DIR="$SELF_PATH/third-party/libev"
LIBEV_INSTALL_DIR="$SELF_PATH/libev"

if [[ ! -e "libev" ]]; then
    cd "$LIBEV_SOURCE_DIR"
    bash "$LIBEV_SOURCE_DIR/configure" --prefix="$LIBEV_INSTALL_DIR"
    make -j$(nproc)
    make install
    make distclean
    ln -rsf "$LIBEV_INSTALL_DIR/lib64" "$LIBEV_INSTALL_DIR/lib"
    rm -f "$LIBEV_INSTALL_DIR"/lib/*.so*
    cd "$SELF_PATH"
fi

$CC $COMMON_CFLAGS \
    -o client \
    src/client.c \
    -lev -lm

$CC $COMMON_CFLAGS \
    -o server \
    src/server.c \
    -lev -lm
