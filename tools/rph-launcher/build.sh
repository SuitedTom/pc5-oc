#!/usr/bin/env bash
# Build rph_launcher.asi and clr_probe.asi (and clr_probe_payload.dll if mcs/csc exists).
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
out="$here/dist"
cc=${MINGW_CC:-x86_64-w64-mingw32-gcc}

mkdir -p "$out"

if ! command -v "$cc" >/dev/null 2>&1; then
    echo "error: $cc not found. Install mingw-w64 (x86_64-w64-mingw32-gcc) to build ASI plugins." >&2
    exit 1
fi

"$cc" -shared -O2 -Wall -Wextra -Werror \
    "$here/rph_launcher.c" \
    -o "$out/rph_launcher.asi" \
    -Wl,--subsystem,windows -lkernel32 -luser32

"$cc" -shared -O2 -Wall -Wextra -Werror \
    "$here/clr_probe.c" \
    -o "$out/clr_probe.asi" \
    -Wl,--subsystem,windows -lkernel32 -lole32

if command -v mcs >/dev/null 2>&1; then
    mcs -target:library -out:"$out/clr_probe_payload.dll" "$here/clr_probe_payload.cs"
elif command -v csc >/dev/null 2>&1; then
    csc /nologo /target:library /out:"$out/clr_probe_payload.dll" "$here/clr_probe_payload.cs"
else
    echo "note: neither mcs nor csc found; compile clr_probe_payload.cs on a machine with Mono or .NET SDK:"
    echo "  mcs -target:library -out:$out/clr_probe_payload.dll $here/clr_probe_payload.cs"
fi

ls -lh "$out"
