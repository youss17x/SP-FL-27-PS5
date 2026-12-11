#!/usr/bin/env python3
"""Assemble the PPSA27027 native PS5 package for SP Football Life 2027."""
import json
import os
import shutil
from pathlib import Path

HERE = Path(__file__).resolve().parent
PROSPERO_WIN = Path(
    os.environ.get("PROSPERO_WIN_DIR", "")
).resolve() if os.environ.get("PROSPERO_WIN_DIR") else None
OUT = HERE / "PPSA27027"

OLD_TID = b"PPSA11018"
NEW_TID = b"PPSA27027"


def patch_lapy(src: Path, dst: Path) -> None:
    """Patch lapy.elf title ID to PPSA27027."""
    data = bytearray(src.read_bytes())
    n = len(data)
    sites = []
    compares = 0
    strings = 0
    for i in range(n - 9):
        if data[i] == 0x48 and 0xB8 <= data[i + 1] <= 0xBF and data[i + 2 : i + 10] == OLD_TID[:8]:
            imm = i + 2
            j = imm + 8
            while j + 3 < n and j < imm + 48:
                if data[j] == 0x48 and data[j + 1] == 0x83:
                    break
                j += 1
            if j + 3 >= n or j >= imm + 48 or (data[j + 2] & 0xF8) != 0xF0 or data[j + 3] != OLD_TID[8]:
                raise RuntimeError(f"Unexpected movabs compare sequence in lapy.elf at 0x{i:x}")
            sites.append((imm, NEW_TID[:8]))
            sites.append((j + 3, NEW_TID[8:9]))
            compares += 1
        elif data[i : i + 9] == OLD_TID and data[i + 9] == 0:
            sites.append((i, NEW_TID))
            strings += 1

    if compares != 2 or strings != 1:
        raise RuntimeError(f"lapy.elf patch check failed: compares={compares}, strings={strings}")

    for off, repl in sites:
        data[off : off + len(repl)] = repl

    dst.write_bytes(data)
    os.chmod(dst, 0o755)
    print(f"==> Patched lapy.elf ({compares} compares, {strings} string) -> {dst}")


def write_param_json(dst: Path) -> None:
    param = {
        "applicationCategoryType": 0,
        "applicationDrmType": "standard",
        "attribute": 0,
        "attribute2": 0,
        "attribute3": 4,
        "conceptId": "27027",
        "contentBadgeType": 0,
        "contentId": "UP0000-PPSA27027_00-SPFOOTBALLLIFE27",
        "contentVersion": "01.000.000",
        "downloadDataSize": 0,
        "localizedParameters": {
            "defaultLanguage": "en-US",
            "en-US": {
                "titleName": "SP FL 27",
            },
        },
        "masterVersion": "01.00",
        "pubtools": {"creationDate": "2026-01-01 00:00:00"},
        "requiredSystemSoftwareVersion": "0x0400000000000000",
        "sdkVersion": "0x0400003100000000",
        "titleId": "PPSA27027",
        "versionFileUri": "",
    }
    dst.write_text(json.dumps(param, indent=2) + "\n")
    print(f"==> Wrote {dst}")


def copy_assets(sce_sys: Path, runtime: Path) -> None:
    assets = HERE / "assets"
    icon_src = assets / "icon0.png"
    if icon_src.exists():
        shutil.copy2(icon_src, sce_sys / "icon0.png")

    default_dat = HERE / "default_settings.dat"
    if default_dat.exists():
        shutil.copy2(default_dat, runtime / "default_settings.dat")

    for font_candidate in (
        Path("/usr/share/fonts/truetype/ubuntu/Ubuntu-B.ttf"),
        Path("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"),
    ):
        if font_candidate.exists():
            shutil.copy2(font_candidate, runtime / "font.ttf")
            print(f"==> Copied UI font: {font_candidate.name}")
            break


def main() -> None:
    if not (OUT / "eboot.bin").exists():
        raise SystemExit("Run build.sh first so PPSA27027/eboot.bin exists.")

    sce_sys = OUT / "sce_sys"
    sce_mod = OUT / "sce_module"
    runtime = OUT / "runtime"
    sce_sys.mkdir(parents=True, exist_ok=True)
    sce_mod.mkdir(parents=True, exist_ok=True)
    runtime.mkdir(parents=True, exist_ok=True)

    write_param_json(sce_sys / "param.json")
    copy_assets(sce_sys, runtime)

    if PROSPERO_WIN and PROSPERO_WIN.exists():
        lapy_src = PROSPERO_WIN / "build" / "lapy.elf"
        if lapy_src.exists():
            patch_lapy(lapy_src, OUT / "lapy.elf")

        wine_prx_dir = PROSPERO_WIN / ".deps" / "wine-ps5" / "prx" / "sce_module"
        for prx_name in ("ntdll.prx", "wineserver.prx", "win32u.prx"):
            src_prx = wine_prx_dir / prx_name
            dst_prx = OUT / "win" / "wine" / "lib" / "wine" / "x86_64-unix" / prx_name
            if src_prx.exists() and dst_prx.parent.exists():
                shutil.copy2(src_prx, dst_prx)
                os.chmod(dst_prx, 0o755)
                print(f"==> Updated {prx_name} ({dst_prx.stat().st_size} bytes)")

    for root, _, files in os.walk(OUT):
        for name in files:
            if name.endswith((".prx", ".elf", ".bin")):
                p = Path(root) / name
                if not p.is_symlink():
                    os.chmod(p, 0o755)

    total = sum(p.stat().st_size for p in OUT.rglob("*") if p.is_file() and not p.is_symlink())
    print(f"==> Package ready at {OUT} ({total / (1024 * 1024):.1f} MiB)")


if __name__ == "__main__":
    main()
