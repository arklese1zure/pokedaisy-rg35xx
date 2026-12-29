#!/bin/sh
# Gets PokeDaisy's source at the version this port is made for, applies the port's patch and builds its two cores for
# MiaUI on the RG35XX. The finished paks are left in build/paks. The compiler runs in a container without network.
#   podman build -t miaui-toolchain .    (once)
#   ./build.sh
# Uses Podman, or Docker where there is no Podman. ENGINE=docker ./build.sh picks one.
set -eu
ENGINE=${ENGINE:-$(command -v podman || command -v docker || true)}
[ -n "$ENGINE" ] || { echo "Podman or Docker is needed"; exit 1; }
COMMIT=4505a8ffea545796dad91b202c0d9b875a14a1a7
URL=https://gitlab.com/pokedaisy/pokedaisy.git
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
SRC=$ROOT/source
PATCH=$ROOT/patches/pokedaisy-rg35xx.patch

if [ ! -f "$SRC/.port-ready" ]; then
    [ ! -e "$SRC" ] || { echo "$SRC is unfinished or not ours: delete it and run this again"; exit 1; }
    git init -q "$SRC"; cd "$SRC"
    git fetch -q --depth 1 "$URL" "$COMMIT"
    git -c advice.detachedHead=false checkout -q FETCH_HEAD
    git submodule update --init --depth 1 third_party/mgba third_party/armgba third_party/zlib
    git apply "$PATCH"
    cksum < "$PATCH" > .port-ready
fi
[ "$(cksum < "$PATCH")" = "$(cat "$SRC/.port-ready")" ] || { echo "The patch has changed: delete $SRC and run this again"; exit 1; }

"$ENGINE" run --rm --network=none -v "$ROOT":/port miaui-toolchain /bin/bash -c '
    set -e
    S=/opt/rg35xx/arm-buildroot-linux-gnueabihf/sysroot; CC=arm-buildroot-linux-gnueabihf-gcc
    B=/port/build; J=$(( ($(nproc) + 1) / 2 )); mkdir -p $B
    trap "chown -R --reference=/port $B" EXIT # Docker would leave them to root
    F="-O3 -mcpu=cortex-a9 -mfpu=neon-fp16 -mfloat-abi=hard"
    build() { # source folder, name
        cmake -S /port/source/$1 -B $B/$2 -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=armv7l -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_C_COMPILER=$CC -DCMAKE_CXX_COMPILER=arm-buildroot-linux-gnueabihf-g++ -DCMAKE_ASM_COMPILER=$CC \
            -DCMAKE_FIND_ROOT_PATH=$S -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY \
            -DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER -DBUILD_TESTING=OFF -DPD_AGBA_HBLANK_SKIP=ON \
            -DCMAKE_C_FLAGS="$F -DPD_MIAUI -DPK_WIDE_CACHE" -DCMAKE_CXX_FLAGS="$F" > $B/$2.log 2>&1 &&
        cmake --build $B/$2 --target pokedaisy_$2_libretro -j$J >> $B/$2.log 2>&1 || { tail -20 $B/$2.log; return 1; }
    }
    build libretro gbc & a=$!
    build libretro/armgba gba & b=$!
    wait $a; wait $b
    $CC $F -I/port/source/third_party/mgba/src/platform/libretro /port/test/test_host.c -rdynamic -o $B/test_host -ldl -lpthread
    rm -rf $B/paks; cp -r /port/paks $B/paks
    STRIP=arm-buildroot-linux-gnueabihf-strip
    for d in PDGBA PDGBC; do
        $STRIP -g $B/gbc/pokedaisy_gbc_libretro.so -o $B/paks/$d.pak/pokedaisy_gbc_libretro.so
        cp /port/LICENSE /port/NOTICE $B/paks/$d.pak/
    done
    $STRIP -g $B/gba/pokedaisy_gba_libretro.so -o $B/paks/PDGBA.pak/pokedaisy_gba_libretro.so
    ls -l $B/paks/*
'
