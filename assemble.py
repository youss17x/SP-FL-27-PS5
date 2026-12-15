#!/usr/bin/env python3
"""Assemble the 100% standalone PPSA27027 PS5 app for SP Football Life 2027."""
import json
import os
import shutil
import stat
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
PC5_RELEASE = Path("/home/neymar/projects/PC5/release/PPSA11018")
NEW_NTDLL = Path("/home/neymar/projects/PC5/.build/prospero-win/.deps/wine-ps5/prx/sce_module/ntdll.prx")
OUT = HERE / "PPSA27027"

OLD_TID = b"PPSA11018"
NEW_TID = b"PPSA27027"


def patch_lapy(src: Path, dst: Path) -> None:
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
    param = json.loads((PC5_RELEASE / "sce_sys" / "param.json").read_text())
    param["conceptId"] = "27027"
    param["titleId"] = "PPSA27027"
    param["contentId"] = "UP0000-PPSA27027_00-SPFOOTBALLLIFE27"
    param["contentVersion"] = "01.002.000"
    param["masterVersion"] = "01.20"
    param["localizedParameters"] = {
        "defaultLanguage": "en-US",
        "en-US": {
            "titleName": "FL 27 & PES 21",
        },
    }
    dst.write_text(json.dumps(param, indent=2) + "\n")
    print(f"==> Wrote {dst}")


def load_font(size: int, bold: bool = True):
    candidates = [
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf" if bold else "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf" if bold else "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
    ]
    for p in candidates:
        if os.path.exists(p):
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()


def make_artwork(sce_sys: Path) -> None:
    # 512x512 icon0.png
    w, h = 512, 512
    img = Image.new("RGB", (w, h), (10, 22, 34))
    draw = ImageDraw.Draw(img)
    for y in range(h):
        t = y / (h - 1)
        r = int(8 + 8 * t)
        g = int(18 + 38 * t)
        b = int(32 + 22 * (1 - t))
        draw.line([(0, y), (w, y)], fill=(r, g, b))

    # Subtle pitch stripes & center circle
    for x in range(0, w, 64):
        if (x // 64) % 2 == 0:
            draw.rectangle([x, 0, x + 64, h], fill=(12, 34, 42))
    draw.ellipse([106, 106, 406, 406], outline=(46, 204, 113), width=5)
    draw.line([(0, h // 2), (w, h // 2)], fill=(46, 204, 113), width=3)

    # Outer accent border
    draw.rounded_rectangle([14, 14, w - 14, h - 14], radius=28, outline=(46, 204, 113), width=6)

    f_big = load_font(128, bold=True)
    f_med = load_font(44, bold=True)
    f_small = load_font(28, bold=False)

    def center_text(y_pos, text, font, fill):
        bb = draw.textbbox((0, 0), text, font=font)
        tw = bb[2] - bb[0]
        draw.text(((w - tw) // 2, y_pos), text, font=font, fill=fill)

    center_text(96, "SP", f_med, (46, 204, 113))
    center_text(152, "FL 27", f_big, (245, 250, 255))
    center_text(324, "FOOTBALL LIFE", f_med, (215, 232, 240))
    center_text(388, "PS5 STANDALONE", f_small, (120, 220, 165))

    icon_path = sce_sys / "icon0.png"
    img.save(icon_path, "PNG")
    print(f"==> Generated {icon_path}")

    # 1920x1080 pic0.png
    pw, ph = 1920, 1080
    bg = Image.new("RGB", (pw, ph), (9, 20, 30))
    bdraw = ImageDraw.Draw(bg)
    for y in range(ph):
        t = y / (ph - 1)
        r = int(8 + 8 * t)
        g = int(16 + 34 * t)
        b = int(30 + 18 * (1 - t))
        bdraw.line([(0, y), (pw, y)], fill=(r, g, b))
    bdraw.ellipse([660, 240, 1260, 840], outline=(32, 130, 80), width=6)
    bdraw.line([(0, ph // 2), (pw, ph // 2)], fill=(25, 100, 65), width=3)

    f_title = load_font(112, bold=True)
    f_sub = load_font(42, bold=False)
    bb = bdraw.textbbox((0, 0), "SP FOOTBALL LIFE 2027", font=f_title)
    bdraw.text(((pw - (bb[2] - bb[0])) // 2, 410), "SP FOOTBALL LIFE 2027", font=f_title, fill=(242, 248, 252))
    sub = "PS5 STANDALONE EDITION  •  PLAY & SETTINGS"
    bb2 = bdraw.textbbox((0, 0), sub, font=f_sub)
    bdraw.text(((pw - (bb2[2] - bb2[0])) // 2, 560), sub, font=f_sub, fill=(46, 204, 113))

    pic_path = sce_sys / "pic0.png"
    bg.save(pic_path, "PNG")
    print(f"==> Generated {pic_path}")


def copy_runtime() -> None:
    sce_sys = OUT / "sce_sys"
    sce_mod = OUT / "sce_module"
    sce_sys.mkdir(parents=True, exist_ok=True)
    sce_mod.mkdir(parents=True, exist_ok=True)

    # libc.prx + pc5child.elf
    shutil.copy2(PC5_RELEASE / "sce_module" / "libc.prx", sce_mod / "libc.prx")
    os.chmod(sce_mod / "libc.prx", 0o755)
    shutil.copy2(PC5_RELEASE / "pc5child.elf", OUT / "pc5child.elf")
    os.chmod(OUT / "pc5child.elf", 0o755)

    # win/ and pc5/
    for folder in ("win", "pc5"):
        dst = OUT / folder
        if dst.exists():
            shutil.rmtree(dst)
        print(f"==> Copying {folder}/ from PC5 release...")
        shutil.copytree(PC5_RELEASE / folder, dst, symlinks=True)

    # Prune PC5-only assets not used by standalone SP Football Life 2027
    prune = [
        OUT / "pc5" / "forwarder",
        OUT / "pc5" / "lang",
        OUT / "pc5" / "mono",
        OUT / "pc5" / "mono.list",
        OUT / "pc5" / "mono-version.txt",
        OUT / "pc5" / "sounds",
        OUT / "pc5" / "steam",
        OUT / "pc5" / "ui",
        OUT / "pc5" / "fonts-ja.bin",
        OUT / "pc5" / "fonts-ko.bin",
        OUT / "pc5" / "fonts-zh-Hans.bin",
        OUT / "pc5" / "fonts-zh-Hant.bin",
        OUT / "win" / "mesa-zink",
    ]
    for p in prune:
        if p.is_dir():
            shutil.rmtree(p)
        elif p.exists():
            p.unlink()

    # Refresh matching PRX triplet (ntdll, wineserver, win32u) from latest wine-ps5 build
    wine_prx_dir = NEW_NTDLL.parent
    for prx_name in ("ntdll.prx", "wineserver.prx", "win32u.prx"):
        src_prx = wine_prx_dir / prx_name
        dst_prx = OUT / "win" / "wine" / "lib" / "wine" / "x86_64-unix" / prx_name
        if src_prx.exists() and dst_prx.parent.exists():
            shutil.copy2(src_prx, dst_prx)
            os.chmod(dst_prx, 0o755)
            print(f"==> Updated {prx_name} ({dst_prx.stat().st_size} bytes)")

    # Include preconfigured default_settings.dat (FullScreen + 60fps Replays + HDR)
    default_dat = HERE / "default_settings.dat"
    if default_dat.exists():
        shutil.copy2(default_dat, OUT / "pc5" / "default_settings.dat")

    # Ensure all .prx and .elf files are executable
    for root, _, files in os.walk(OUT):
        for name in files:
            if name.endswith((".prx", ".elf", ".bin")):
                p = Path(root) / name
                if not p.is_symlink():
                    os.chmod(p, 0o755)


def main() -> None:
    if not (OUT / "eboot.bin").exists():
        raise SystemExit("Run build.sh first so PPSA27027/eboot.bin exists.")
    patch_lapy(PC5_RELEASE / "lapy.elf", OUT / "lapy.elf")
    write_param_json(OUT / "sce_sys" / "param.json")
    make_artwork(OUT / "sce_sys")
    copy_runtime()

    total = sum(p.stat().st_size for p in OUT.rglob("*") if p.is_file() and not p.is_symlink())
    print(f"==> Standalone package ready at {OUT} ({total / (1024 * 1024):.1f} MiB)")


if __name__ == "__main__":
    main()
