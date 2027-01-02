#!/usr/bin/env bash
set -euo pipefail

HERE=$(cd "$(dirname "$0")" && pwd)
PC5="/home/neymar/projects/PC5"
B="$PC5/.build"
PW="$B/prospero-win"
FOUNDATION="$PW/.deps/ps5-native-app-boilerplate"
SDK="$FOUNDATION/.deps/native/ps5-payload-sdk"
TOOL=$(ls "$FOUNDATION/build/host/ps5-native-tool-"* | head -n 1)
LAYOUT="$FOUNDATION/tooling/native/ps5-pie-high.ld"
OBJ_DIR="$PW/build/native/obj"
STUBS="$PW/build/native/import-stubs"

MODE="${1:-hb}"
if [[ "$MODE" == "pkg" ]]; then
    TITLE_ID="PPSA13026"
    EXTRA_DEFS=(-DSPFL_STANDALONE_FL27=1)
else
    TITLE_ID="PPSA27027"
    EXTRA_DEFS=()
fi
OUT_BUILD="$HERE/build_${TITLE_ID}"
OUT_APP="$HERE/$TITLE_ID"

mkdir -p "$OUT_BUILD" "$OUT_APP/sce_sys" "$OUT_APP/sce_module"

CC=(env PS5_PAYLOAD_SDK="$SDK" sh "$FOUNDATION/tooling/prospero-clang18")
COMMON=(
    -DPW_BUILD_ID=\"spfl27-ps5-1.3.6\"
    -O2 -Wall -Wextra -Werror -ffunction-sections -fdata-sections
    -I"$PW/include" -I"$PW/src" -I"$PW/native" -I"$PW/native/ps5log" -I"$HERE"
    -DPW_WINE64_SCRIPT=0 -DPW_WINE64_SECONDS=0 -DPW_WINE64_SCRIPT_CYCLES=0 -DPW_WINE64_WAIT_WATCHDOG=0
    -DPW_TITLE_ID=\""$TITLE_ID"\"
    "${EXTRA_DEFS[@]}"
)

echo "==> Compiling spfl27_console.c (pure prospero-win, zero PC5 deps)"
"${CC[@]}" -std=c11 "${COMMON[@]}" -c "$HERE/spfl27_console.c" -o "$OUT_BUILD/spfl27_console.o"

echo "==> Compiling wine64_main.c for $TITLE_ID (PW_PC5 disabled)"
"${CC[@]}" -std=c11 "${COMMON[@]}" -c "$HERE/wine64_main.c" -o "$OUT_BUILD/wine64_main.o"

# Link ONLY core prospero-win objects (zero native_pc5_*.o, zero fribidi, zero mbedtls, zero ffmpeg)
OBJECTS=("$OUT_BUILD/wine64_main.o" "$OUT_BUILD/spfl27_console.o")
for f in "$OBJ_DIR"/*.o; do
    base=$(basename "$f")
    case "$base" in
        app_crt.o|agc-import.o|agc-driver-import.o|native_wine64_main.c.o|native_pc5_*)
            continue
            ;;
        *)
            OBJECTS+=("$f")
            ;;
    esac
done

echo "==> Linking llvm-pie.elf (${#OBJECTS[@]} pure prospero-win objects)"
"$SDK/bin/prospero-lld" -T "$LAYOUT" --eh-frame-hdr -e _start \
    -o "$OUT_BUILD/llvm-pie.elf" \
    "$OBJ_DIR/app_crt.o" "${OBJECTS[@]}" \
    --as-needed "$SDK"/target/lib/*.so \
    "$STUBS/libSceAgc.so" "$STUBS/libSceAgcDriver.so"

echo "==> Converting to eboot.elf and signing eboot.bin"
"$TOOL" link --in "$OUT_BUILD/llvm-pie.elf" --out "$OUT_BUILD/eboot.elf" \
    --stub-dir "$SDK/target/lib" --module-sdk 0x02000009 \
    --stub "$STUBS/libSceAgc.so" \
    --stub "$STUBS/libSceAgcDriver.so" \
    --companion-sdk 0x08050001 --file-name eboot.elf

"$TOOL" self --sign --in "$OUT_BUILD/eboot.elf" --out "$OUT_APP/eboot.bin" \
    --magic 0x1D3D154F
chmod 755 "$OUT_APP/eboot.bin"

echo "==> Checking dynamic imports"
READELF=$(command -v llvm-readelf-18 || command -v llvm-readelf || true)
if [[ -n $READELF ]]; then
    "$READELF" --dyn-syms "$OUT_BUILD/llvm-pie.elf" \
        | awk '$7 == "UND" { print $8 }' | sort -u > "$OUT_BUILD/DYNAMIC_IMPORTS.txt"
    if grep -qxE 'strcasestr|f?statv?fs|getfsstat|getmntinfo' "$OUT_BUILD/DYNAMIC_IMPORTS.txt"; then
        echo "ERROR: banned dynamic import found!" >&2
        exit 1
    fi
    python3 - "$SDK/target/lib" "$OUT_BUILD/DYNAMIC_IMPORTS.txt" <<'PY'
import glob, subprocess, sys
stubs, imp_path = sys.argv[1], sys.argv[2]
nm = "/usr/lib/llvm-18/bin/llvm-nm"
def defined(libs):
    s = set()
    for lib in libs:
        for line in subprocess.check_output([nm, "-D", "--defined-only", f"{stubs}/{lib}.so"], text=True).splitlines():
            p = line.split()
            if p: s.add(p[-1])
    return s
all_libs = [p.split("/")[-1][:-3] for p in glob.glob(f"{stubs}/*.so")]
excl = {"libkernel_sys", "libkernel_web", "libScePosixForWebKit"}
gets = defined([l for l in all_libs if l not in excl and not l.endswith("_stub_weak")])
lacks = defined(["libkernel_sys", "libkernel_web", "libScePosixForWebKit"])
bad = sorted((set(open(imp_path).read().splitlines()) & lacks) - gets)
if bad:
    raise SystemExit(f"ERROR: eboot imports title-unavailable symbols: {bad}")
PY
fi

echo "==> Done: $OUT_APP/eboot.bin ($(stat -c%s "$OUT_APP/eboot.bin") bytes)"
