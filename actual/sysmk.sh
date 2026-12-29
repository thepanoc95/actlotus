#!/bin/sh
# Historical wrapper kept for convenience: builds the kernel using the
# project's compiler-preference helper and then invokes make.
set -e
mkdir -p build/bin
cc -std=c89 -pedantic -Wall internal/ccwrap.c -o build/bin/actcc
export PATH="$PWD/build/bin:$PATH"
export CC="${CC:-clang}"
exec make "$@"
