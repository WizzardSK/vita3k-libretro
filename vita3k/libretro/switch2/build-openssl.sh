#!/bin/sh
# Switch 2 (libounce): OpenSSL's libcrypto and libssl, static, for
# psvpfstools and the PKG/zRIF decryption (no prebuilt for the console).
# Built in the libounce image after switch2vars.sh; installs into $1.
set -e
PREFIX=$1
HERE=$(cd "$(dirname "$0")" && pwd)
[ -f "$PREFIX/lib/libcrypto.a" ] && exit 0
SRC=$(mktemp -d)
git clone -q --depth 1 -b openssl-3.0.15 https://github.com/openssl/openssl.git "$SRC/openssl"
cd "$SRC/openssl"
CC=aarch64-none-elf-gcc AR=aarch64-none-elf-ar RANLIB=aarch64-none-elf-ranlib \
./Configure linux-generic64 --prefix="$PREFIX" --libdir=lib \
	no-shared no-dso no-asm no-async no-tests no-engine no-ui-console no-afalgeng no-secure-memory \
	-fPIC -D__SWITCH__ -D__SWITCH2__ -DOPENSSL_NO_SECURE_MEMORY -DNO_SYSLOG -I"$HERE/include" $CFLAGS $CPPFLAGS -ftls-model=global-dynamic -mtls-dialect=trad \
	> "$SRC/configure.log" 2>&1 || { tail -40 "$SRC/configure.log"; exit 1; }
make -k -j"$(nproc)" build_libs > "$SRC/make.log" 2>&1 || { grep -E "error:|undefined" "$SRC/make.log" | sort -u | head -60; exit 1; }
make install_dev > /dev/null
ls -la "$PREFIX/lib"
