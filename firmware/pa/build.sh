#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments; AION: Copyright (C) 2026 Axo
# Build AION for the Pocket AMP (Pendel's build, with AION's sources): build/pa/aion.bin (the app),
# build/pa/loader/loader.bin (the update loader) and, with AC79_SDK set, build/pa/aion.fwsc (the update package:
# tools/pa_install.py, the web installer).
#   JIELI_TOOLCHAIN=/path/to/toolchain AC79_SDK=/path/to/ac79sdk firmware/pa/build.sh
# Needs the generated headers first: make gen.
# PENDEL_CFLAGS adds flags. PENDEL_RELEASE=X.Y.Z makes a release build (the version on the splash, the package
# identity "Pocket AMP_9XY") and build/release-X.Y.Z/: the package, the app, SHA256SUMS and the licences.
set -e
if [ -n "$PENDEL_RELEASE" ]; then
    echo "$PENDEL_RELEASE" | grep -Eq '^[0-9]+\.[0-9]+\.[0-9]+(-[A-Za-z0-9.]+)?$' ||
        { echo "PENDEL_RELEASE=$PENDEL_RELEASE: use X.Y.Z or X.Y.Z-suffix" >&2; exit 1; }
    PKG="9$(echo "$PENDEL_RELEASE" | cut -d. -f1)$(echo "$PENDEL_RELEASE" | cut -d. -f2)"
    [ ${#PKG} -eq 3 ] || { echo "PENDEL_RELEASE=$PENDEL_RELEASE: the package identity needs one-digit X and Y" >&2; exit 1; }
    [ -n "$AC79_SDK" ] || { echo "a release needs AC79_SDK (the package)" >&2; exit 1; }
    PENDEL_CFLAGS="$PENDEL_CFLAGS -DPENDEL_VERSION=\"v$PENDEL_RELEASE\" -DPENDEL_PKG=$PKG"
fi
PKG="${PKG:-900}"
TC="${JIELI_TOOLCHAIN:?JIELI_TOOLCHAIN must point at the JieLi Linux toolchain}"
BSP="${PENDEL_BSP:-$(cd "$(dirname "$0")/../bsp" && pwd)}"   # the submodule firmware/bsp, or PENDEL_BSP
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$HERE/../.."
O="$ROOT/build/pa"
rm -rf "$O"; mkdir -p "$O"
CC="$TC/pi32v2/bin/clang -target pi32v2"
CFLAGS="$PENDEL_CFLAGS -ffunction-sections -fno-builtin -Wall -Wno-unused-function -I$BSP/chip -I$BSP/boards/pocketamp \
 -I$BSP/boards/fm1 -I$ROOT/src/app -I$ROOT/src/ui -I$ROOT/src/dsp -I$ROOT/build -I$ROOT/build/gen"
$CC -c "$BSP/chip/crt0.S" -o "$O/crt0.o"
$CC -c "$BSP/chip/fm1_vec.S" -o "$O/vec.o"
$CC -c "$BSP/chip/fm1_isr.S" -o "$O/isr.o"
OBJS="$O/crt0.o $O/vec.o $O/isr.o"
for f in firmware/pa/main.c src/app/app.c src/ui/aion_ui.c src/dsp/aion.c; do
    o="$O/$(basename "$f" .c).o"
    case "$f" in
        firmware/*) OPT=${PENDEL_FW_OPT:--Os} ;;    # the glue and the BSP it includes, as Felucca builds them
        *) OPT=-O2 ;;             # the engine and the screen
    esac
    $CC $OPT $CFLAGS -c "$ROOT/$f" -o "$o"
    OBJS="$OBJS $o"
done
"$TC/pi32v2/bin/ld" --gc-sections -T "$HERE/app.ld" $OBJS -o "$O/aion.elf"
"$TC/common/bin/objcopy" -O binary -j .text "$O/aion.elf" "$O/text.bin"
"$TC/common/bin/objcopy" -O binary -j .data "$O/aion.elf" "$O/data.bin"
"$TC/common/bin/objcopy" -O binary -j .ram_text "$O/aion.elf" "$O/rt.bin"
"$TC/common/bin/objdump" -t "$O/aion.elf" > "$O/syms.txt"
"$TC/common/bin/objdump" -h "$O/aion.elf" > "$O/sections.txt"
"$TC/common/bin/objdump" -d "$O/aion.o" > "$O/aion.dis" 2>/dev/null || true
python3 - "$O" <<'PY'
import re, sys
out = sys.argv[1]
syms = open(f"{out}/syms.txt").read()
sym = lambda n: int(re.search(r"^([0-9a-f]+) .*\s" + n + "$", syms, re.M).group(1), 16)
assert sym("_start") == 0x02000120, hex(sym("_start"))
img = bytearray(open(f"{out}/text.bin", "rb").read())
for at, part in sorted([(sym("_rt_load"), open(f"{out}/rt.bin", "rb").read()), (sym("_data_load"), open(f"{out}/data.bin", "rb").read())]):
    if part:
        assert at - 0x02000120 >= len(img), "sections overlap"
        img += b"\xff" * (at - 0x02000120 - len(img)) + part
img += b"\xff" * (-len(img) % 4)
open(f"{out}/aion.bin", "wb").write(img)
bss, pool = sym('_bss_end') - sym('_bss_start'), sym('_pool_end') - sym('_pool_start')
print(f"aion.bin: {len(img)} bytes; bss {bss} B (of 72 KiB), pool {pool} B (of {0x59F00} B)")
assert bss <= 72 * 1024 and pool <= 0x59F00, "out of RAM"
PY
# the update loader: one RAM image (pendel-bsp loader/, the Pocket AMP's layout and panel: boards/pocketamp/pa_loader.c)
L="$O/loader"
mkdir -p "$L"
LFLAGS="-Os -ffunction-sections -fno-builtin -Wall -Wno-unused-function -I$BSP/chip -I$BSP/boards/fm1 -DOTA_LOADER_MARK=\"PENDEL-LOADER-01\""
$CC $LFLAGS -c "$BSP/loader/crt0_ldr.S" -o "$L/crt0_ldr.o"
$CC $LFLAGS -c "$BSP/boards/pocketamp/pa_loader.c" -o "$L/loader.o"
"$TC/pi32v2/bin/ld" --gc-sections -e _start -T "$BSP/loader/loader.ld" "$L/crt0_ldr.o" "$L/loader.o" -o "$L/loader.elf"
"$TC/common/bin/objcopy" -O binary -j .text "$L/loader.elf" "$L/loader.bin"
"$TC/common/bin/objdump" -h "$L/loader.elf" > "$L/sections.txt"
python3 - "$L" <<'PY'
import sys
out = sys.argv[1]
for ln in open(f"{out}/sections.txt").read().splitlines():   # the loader rewrites the flash: nothing may run from XIP
    p = ln.split()
    if len(p) > 4 and p[1].startswith(".") and int(p[3], 16) >= 0x02000000 and int(p[2], 16):
        raise SystemExit(f"loader: section {p[1]} at {p[3]} is outside RAM")
print(f"loader.bin: {len(open(f'{out}/loader.bin', 'rb').read())} bytes")
PY
if [ -n "$AC79_SDK" ]; then
    python3 "$ROOT/tools/pa_pkg_make.py" "$O/aion.bin" "$L/loader.bin" "$O/aion.fwsc" --product "Pocket AMP_$PKG"
else
    echo "no AC79_SDK: no package (build/pa/aion.fwsc)"
fi
if [ -n "$PENDEL_RELEASE" ]; then
    python3 - "$ROOT" "$BSP" "$PENDEL_RELEASE" <<'PY'
import hashlib, shutil, sys
from pathlib import Path
root, bsp, ver = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3]
rel = root / "build" / f"release-{ver}"
shutil.rmtree(rel, ignore_errors=True)
(rel / "LICENSES").mkdir(parents=True)
pkg, app = f"aion-{ver}.fwsc", f"aion-{ver}-app.bin"
sums = ""
for name, src in ((pkg, "aion.fwsc"), (app, "aion.bin")):
    data = (root / "build" / "pa" / src).read_bytes()
    (rel / name).write_bytes(data)
    sums += f"{hashlib.sha256(data).hexdigest()}  {name}\n"
(rel / "SHA256SUMS").write_text(sums)
for f in sorted((root / "LICENSES").glob("*.txt")):
    shutil.copy(f, rel / "LICENSES" / f.name)
shutil.copy(bsp / "NOTICE", rel / "LICENSES" / "NOTICE-pendel-bsp.txt")
for doc in ("LICENSE", "LICENSING.md"):
    shutil.copy(root / doc, rel / doc)
print(f"release  {rel}/  {pkg}, {app}")
PY
fi
