#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Makes files/: the launcher PC5 puts into GTA V's folder to run RAGE Plugin Hook inside the game
# (title/pc5_rph.c, docs/lspdfr-ps5.md). PC5's build takes files/ as they are in the repository,
# the ones tried on the console; this is for changing them.
#
#   tools/rph-inside/build.sh launcher WINE_MONO   rph_inside.asi and rph_inside_host.dll
#   tools/rph-inside/build.sh mono [WORK]          libmono-2.0-x86_64.dll, in WORK (.build/rph-mono)
#
# WINE_MONO is the mono-2.0 folder of Wine Mono 11.3.0: drive_c/windows/mono/mono-2.0 in a Wine
# prefix, or pc5/mono/mono-2.0 in the app. Packages for the launcher (Debian, Ubuntu):
#   mingw-w64 mono-mcs mono-runtime libmono-cecil-private-cil python3
# and for Mono: git autoconf automake libtool gettext python3 curl xz-utils make gcc g++ perl
#
# After a change to either, raise VERSION in rph_inside.c: it is the first line of rph_inside.log.
set -euo pipefail
here=$(realpath -- "$(dirname -- "$0")")
repo=$(realpath -- "$here/../..")
out=$here/files

# The time tools/make-app.py gives every PE module of the app, so the app's copy is this one.
dated() {
    python3 - "$repo/tools/make-app.py" "$@" <<'EOF'
import calendar, importlib.util, pathlib, sys
spec = importlib.util.spec_from_file_location("make_app", sys.argv[1])
app = importlib.util.module_from_spec(spec)
spec.loader.exec_module(app)
for name in sys.argv[2:]:
    app.steady_pe(pathlib.Path(name), calendar.timegm(app.STAMP))
EOF
}

launcher() { # mono-2.0 folder
    local gac=$1/lib/mono/gac work cecil name
    [[ -d $gac/Microsoft.CSharp ]] || { echo "build.sh: no Wine Mono in $1" >&2; exit 2; }
    work=$(mktemp -d)
    trap 'rm -rf "$work"' RETURN
    cecil=$(ls /usr/lib/mono/gac/Mono.Cecil/0.11*/Mono.Cecil.dll | head -1)
    # Microsoft.CSharp as RAGE Plugin Hook reads it, which goes into rph_inside.asi.
    mkdir "$work/references"
    cp "$gac"/System.Core/4*/System.Core.dll "$gac"/System/4*/System.dll "$1/lib/mono/4.5/mscorlib.dll" "$work/references/"
    cp "$cecil" "$work/"
    mcs -out:"$work/make_csharp.exe" -r:"$cecil" "$here/make_csharp.cs"
    mono "$work/make_csharp.exe" "$(ls "$gac"/Microsoft.CSharp/4*/Microsoft.CSharp.dll)" "$work/references" "$work/Microsoft.CSharp.framework.dll"
    # -Wa,-I: where .incbin finds it. An image base of its own, or the linker takes one from the path.
    x86_64-w64-mingw32-gcc -shared -O2 -Wall -Wextra -Werror -static-libgcc -Wa,-I"$work" "$here/rph_inside.c" \
        -o "$out/rph_inside.asi" -Wl,--subsystem,windows -Wl,--image-base=0x1e0610000 -luser32 -lole32 -ladvapi32
    mcs -target:library -out:"$out/rph_inside_host.dll" "$here/rph_inside_host.cs" \
        $(for name in PresentationFramework PresentationCore WindowsBase System.Xaml; do echo "-r:$(ls "$gac/$name"/4*/"$name.dll")"; done)
    dated "$out/rph_inside.asi"
}

# Wine Mono's runtime with patches/wine-mono, built as Wine Mono builds it: Mono at the commit of
# Wine Mono 11.3.0, with the llvm-mingw below. Only the runtime: its libraries stay Wine Mono's.
MONO_URL=https://github.com/wine-mono/mono.git
MONO_COMMIT=73610cc7350b7b51dd3bde3323a8ae28eaf5f7fc
LLVM_MINGW_URL=https://github.com/mstorsjo/llvm-mingw/releases/download/20251007/llvm-mingw-20251007-ucrt-ubuntu-22.04-x86_64.tar.xz
LLVM_MINGW_SHA256=ee1c1f3e4a584f231b1d664eb1f4b9d9f7cae133b64b55dae749f50969cef958

mono_runtime() { # work folder
    local work=$1 part
    mkdir -p "$work/llvm-mingw" "$work/build"
    work=$(realpath -- "$work")
    if [[ ! -x $work/llvm-mingw/bin/x86_64-w64-mingw32-clang ]]; then
        curl -fsSL --retry 3 -o "$work/llvm-mingw.tar.xz" "$LLVM_MINGW_URL"
        echo "$LLVM_MINGW_SHA256  $work/llvm-mingw.tar.xz" | sha256sum --check --status ||
            { echo "build.sh: llvm-mingw isn't the one pinned here" >&2; exit 1; }
        tar -xJf "$work/llvm-mingw.tar.xz" -C "$work/llvm-mingw" --strip-components=1
    fi
    [[ -d $work/mono/.git ]] || git init -q "$work/mono"
    git -C "$work/mono" cat-file -e "$MONO_COMMIT^{commit}" 2>/dev/null || git -C "$work/mono" fetch -q --depth 1 "$MONO_URL" "$MONO_COMMIT"
    git -C "$work/mono" -c advice.detachedHead=false checkout -q --force "$MONO_COMMIT"
    git -C "$work/mono" apply "$repo"/patches/wine-mono/*.patch
    export PATH=$work/llvm-mingw/bin:$PATH
    rm -f "$work/mono/scripts/update_submodules.sh"   # the runtime alone needs none of Mono's submodules
    [[ -x $work/mono/configure ]] || (cd "$work/mono" && NOCONFIGURE=1 ./autogen.sh --disable-boehm) > "$work/autogen.log" 2>&1
    cd "$work/build"
    [[ -f config.status ]] || "$work/mono/configure" --prefix="$work/install" --build=x86_64-linux-gnu --target=x86_64-w64-mingw32 \
        --host=x86_64-w64-mingw32 --with-tls=none --disable-mcs-build --enable-win32-dllmain=yes --with-libgc-threads=win32 \
        PKG_CONFIG=false mono_cv_clang=no --disable-boehm mono_feature_disable_cleanup=yes > "$work/configure.log" 2>&1
    for part in eglib utils culture zlib sgen metadata; do make -j"$(nproc)" -C "mono/$part"; done > "$work/make.log" 2>&1
    { make -C mono/mini built_sources; make -j"$(nproc)" -C mono/mini libmonosgen-2.0.la; } >> "$work/make.log" 2>&1
    x86_64-w64-mingw32-strip -o "$out/libmono-2.0-x86_64.dll" mono/mini/.libs/libmonosgen-2.0.dll
    dated "$out/libmono-2.0-x86_64.dll"
}

case ${1:-} in
launcher) [[ $# == 2 ]] || { sed -n '3,18s/^# \{0,1\}//p' "$0" >&2; exit 2; }; launcher "$2" ;;
mono) mono_runtime "${2:-$repo/.build/rph-mono}" ;;
*) sed -n '3,18s/^# \{0,1\}//p' "$0" >&2; exit 2 ;;
esac
chmod 644 "$out"/*
ls -l "$out"
