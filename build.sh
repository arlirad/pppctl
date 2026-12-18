#!/bin/sh
# Build pppctl against the sysroot provided by the libc package.
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
sysroot=${ASTIA_SYSROOT:-/tmp/astia-zsh-build/sysroot}
crt0=${ASTIA_CRT0:-$sysroot/lib/crt0.o}
clang=${CLANG:-clang}
arch=${ASTIA_ARCH:-x86_64}
extra_include=${ASTIA_EXTRA_INCLUDE:-}

case "$arch" in
    x86_64)
        target=${ASTIA_TARGET:-x86_64-unknown-elf}
        arch_flags=-mno-red-zone
        builtins_glob=libclang_rt.builtins-x86_64.a
        link_flags=
        base_flag="-Wl,-Ttext-segment=0x40000000"
        ;;
    aarch64)
        target=${ASTIA_TARGET:-aarch64-unknown-elf}
        arch_flags="-mno-outline-atomics -mstrict-align"
        builtins_glob=libclang_rt.builtins-aarch64.a
        link_flags=-fuse-ld=lld
        base_flag="-Wl,--image-base=0x50000000"
        ;;
    *) echo "pppctl: unknown ASTIA_ARCH '$arch'" >&2; exit 1 ;;
esac

out=${ASTIA_TOOL_BUILD:-$root/build}

resource_dir=$($clang --target="$target" -print-resource-dir)
builtins=$(find "$resource_dir" -name "$builtins_glob" -print -quit 2>/dev/null || true)
if [ -z "$builtins" ] && [ "$arch" = aarch64 ]; then
    builtins=$(aarch64-linux-gnu-gcc -print-libgcc-file-name)
fi

includes="-nostdinc -isystem $resource_dir/include -isystem $root/include -isystem $sysroot/lib/include -isystem $sysroot/include"
if [ -n "$extra_include" ]; then
    includes="$includes -isystem $extra_include"
fi

astiautils_lib=$(ls "$sysroot"/lib/libastiautils.so* 2>/dev/null | head -n 1 || true)
if [ -z "$astiautils_lib" ]; then
    echo "pppctl: libastiautils missing from the sysroot" >&2
    exit 1
fi

mkdir -p "$out/obj" "$out/bin"

$clang --target="$target" -ffreestanding -fno-builtin -fPIE \
    -fno-stack-protector -fno-asynchronous-unwind-tables $arch_flags \
    $includes -I"$root/src" -c "$root/src/pppctl.c" -o "$out/obj/pppctl.o"

# libastiautils is a shared library, so the tool is a dynamic executable:
# it runs against the image's libc.so and ld.astia.so.
$clang $link_flags --target="$target" -ffreestanding -fno-builtin \
    -fno-stack-protector -fno-asynchronous-unwind-tables $arch_flags \
    $includes -nostdlib -nostartfiles -nodefaultlibs \
    -Wl,-Bdynamic -Wl,-pie -Wl,-e,_start -Wl,--dynamic-linker=/lib/ld.astia.so \
    -Wl,-rpath-link,"$sysroot/lib" -Wl,--allow-shlib-undefined \
    -o "$out/bin/pppctl" \
    "$crt0" "$out/obj/pppctl.o" "$astiautils_lib" \
    "$sysroot/lib/libc.so" "$builtins"

echo "built pppctl: $out/bin"
