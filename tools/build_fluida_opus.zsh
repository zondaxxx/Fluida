#!/bin/zsh
set -euo pipefail

version=1.6.1
digest=6ffcb593207be92584df15b32466ed64bbec99109f007c82205f0194572411a1
cache="$1"
if [[ -f "$cache/local/lib/libopus.0.dylib" ]]; then
	exit 0
fi
mkdir -p "$cache"
cd "$cache"
if [[ ! -f opus.tar.gz ]]; then
	curl -fL --retry 2 -o opus.tar.gz.part \
		"https://downloads.xiph.org/releases/opus/opus-$version.tar.gz"
	mv opus.tar.gz.part opus.tar.gz
fi
echo "$digest  opus.tar.gz" | shasum -a 256 -c -
if [[ ! -f opus-$version/configure ]]; then
	tar -xzf opus.tar.gz
fi
mkdir -p shared
cd shared
if [[ ! -f Makefile ]]; then
	CFLAGS="-g -O2 -DUSE_WEIGHTS_FILE" "../opus-$version/configure" \
		--prefix="$cache/local" --disable-static --disable-doc \
		--disable-extra-programs --enable-dred
fi
make -j6 libopus.la
make install-libLTLIBRARIES
