<p align="center">
  <img src="assets/icon0.png" width="150" alt="FL 27 & PES 21">
</p>

<h1 align="center">FL 27 &amp; PES 21 — PS5 Port</h1>

<p align="center">
  <a href="https://ko-fi.com/youss17x">
    <img src="https://img.shields.io/badge/Support%20on%20Ko--fi-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white" alt="Support on Ko-fi">
  </a>
</p>

**FL 27 & PES 21** (`PPSA27027`) brings both *SP Football Life 2027* and *eFootball PES 2021* to a jailbroken **PlayStation 5** as a native PS5 Home screen app — complete with 4K artwork, looping Home screen music, built-in **Sider 7**, full **DualSense** controls, **Online multiplayer** (**NOBK Online** & **PESBUL Online**), and **built-in Voice Chat**.

> 📖 **New here or getting an error?** Read the **[Complete Setup & FAQ Guide (GUIDE.md)](GUIDE.md)**!

Powered by [prospero-win](https://github.com/mpereiraesaa/prospero-win), with all saves and settings isolated in `/data/spfl27` and fully compatible with existing `v1.1.x` installations.

**Disclaimer:** **You need your own copies of the games. No game files are included.** This is an independent, unofficial community project and is not affiliated with Konami, SmokePatch, or Sony Interactive Entertainment.

---

## What's New in v1.3.6

- **World-First Native PS5 Support for Optimized Realism 3.5.4 (by Bruhdreed2123 — Graphics + Live 3D Menus!):**
  - Built-in **In-Process Stage Runner (`version_sider.dll` / `or_stage_runner.h`)** runs `OptimizedRealismStage.exe` natively inside the game process on PS5 — unlocking the full graphics overhaul, live 3D menus, and warm-up scenes at 60 FPS.
  - **Native PS5 DualSense Controls for Optimized Realism:** **`R1 + L3`** Open / Save & Close (blocks game input while open), **`D-Pad / L-Stick`** Navigate & Adjust, **`□`** Reset, **`○`** Save & Close — with 100% PS5-native menu labels (`PS5Mode: Ultra / Medium / Fast / PS5 Lite`).
  - **1-Click NextPort Store Auto-Config:** Installing **Optimized Realism 3.5.4** from NextPort Store (`FL 27 → Add-ons → Mods`) automatically enables `luajit.ext.enabled = 1` and `OptimizedRealism.lua` in `sider.ini`.
- **DualSense Polish:** Removed the controller speaker goal chime while keeping the celebratory Light Bar flash, DualSense haptic pulse, and referee whistle.

## What's New in v1.3.5

- **8-Language PS5 Launcher UI & Modern Arabic RTL Font:** Full translations (`Auto (PS5)`, English, Arabic, French, Spanish, Portuguese, Turkish, Italian, German) across Home, all 5 Settings tabs, FL27 Switcher, Sider Mod Manager, and Internal SSD Save Snapshots — complete with bundled `runtime/font_ar.ttf`, full Arabic RTL shaping, and mirrored brackets/arrows.
- **PlayStation-Native Sider 7 DualSense Controls & Styling:**
  - Crisp **official PlayStation button colors & bold styling** rendered directly inside Sider via `FW1FontWrapper` (`[ × ]` Blue, `[ ○ ]` Red, `[ □ ]` Pink, `[ ▲ ]` Green, `[ L3+R3 ]` Cyan, Gold shoulders/sticks) with uniform DirectWrite font sizing and a compact bottom PS5 legend bar.
  - Intuitive mapping: **`L3 + R3`** Open/Close, **`L1 / R1`** Prev/Next Module, **`D-Pad` or `L-Stick ◄/►`** Browse, **`L2 / R2`** `-/+` (hold to repeat), **`✕`** = `9` (Auto/Manual / Prev Camera), **`□`** = `8` (Favorite / Reset Camera), **`▲`** = `7` (Save Favorite / Away Kit), **`○`** = `0` (Reload / Next Camera).
  - Automatically disables Sider's built-in `LT/RT` module-switch hijack in `sider.ini` (both Offline & Online), fixes `R3` Search-mode lockout, and stops `OPTIONS` from pausing the game behind Sider.
- **3D Add-on Stadium Fix ([#19](https://github.com/youss17x/SP-FL-27-PS5/issues/19)) & Auto-Mount Community Mods:** Automatically ensures `[sider]` + `exe.name = "\FL_2027.exe"` in `sider.ini`, auto-maps all 639 official SmokePatch stadiums, and auto-mounts custom `SiderAddons/livecpk/` folders & community Lua modules.
- **FL27 Switcher Upgrades:** Added **BGM Pack Selector** (all 8 official SmokePatch BGM packs + Default), automatic stock `EDIT00000000` deployment on first launch + **Restore Stock v1.20** option, and automatic 6 KB dummy CPK placeholders so DualSense HUD icons (`SMK_Addcontrol.cpk`) and themes work even without the Facepack installed.
- **Custom Game Path Override ([#22](https://github.com/youss17x/SP-FL-27-PS5/issues/22)):** Load FL 27 or PES 2021 from any custom SSD/USB/external path using `/data/spfl27/game_path.txt` or `/data/spfl27/game_path.ini` (plain path or `fl27_path=` / `pes21_path=`).
- **Automatic Conflicting PC DLL Quarantine ([#20](https://github.com/youss17x/SP-FL-27-PS5/issues/20)):** Non-destructively renames leftover PC graphics hooks (`dxgi.dll`, `d3d11.dll`, ReShade, RenoDX, SpecialK, vkBasalt) to `*.disabled_ps5` on boot, preventing the 14 FPS lock when migrating a PC installation.
- **Game-Aware PES 2021 Settings & Camera Preset Fixes:** Cleanly separates PES 2021 from FL27-only options (`FL27 Switcher`, unconfigured Sider module rows), writes Camera Angle Presets directly to `SiderAddons/camera.ini` (preserving manual Sider camera tweaks when set to `Default`), and syncs Language, Menu BGM, and Night Mode across both games.

## What's New in v1.3.4

- **Match 30 Hz Frame-Limiter Fix ([#14](https://github.com/youss17x/SP-FL-27-PS5/issues/14)):** Fixed DXVK engaging an implicit ~30 Hz frame-rate limiter during matches when **In-Game FPS = 60** is selected (`dxgi.maxFrameRate = -1` and explicit `dxgi.syncInterval` in `/data/spfl27/dxvk.conf`, active even when AF16 is OFF).
- **Updated `kstuff-ng` FW 14.00–14.42 Support:** Verified on FW `14.00 – 14.42` with [`kstuff-v1.06.4-sud-test.elf`](https://github.com/youss17x/kstuff-ng/releases/tag/v1.06.4-sud-test) (fixes both `sigreturn` deadlock and `0xa002030a`).

## What's New in v1.3.3

- **PS5 Firmware `14.00 – 14.42` Support:** Updated the bundled `lapy.elf` elevation helper for `PPSA27027` with `14.00 – 14.42` kernel offsets, fixing the startup exit on `FW 14.xx`.
- **Full `kstuff-ng v1.06 + SUD` Compatibility:** Works on `FW 14.00 – 14.42` alongside [`kstuff-v1.06.4-sud-test.elf`](https://github.com/youss17x/kstuff-ng/releases/tag/v1.06.4-sud-test).

## What's New in v1.3.2

- **NOBK Online Font Fix ([#7](https://github.com/youss17x/SP-FL-27-PS5/issues/7)):** Auto-installs Arial-compatible fonts (`Liberation Sans`) on boot so the NOBK Online menu renders at normal readable size.
- **PESBUL Online UCRT Fix ([#6](https://github.com/youss17x/SP-FL-27-PS5/issues/6)):** Auto-installs native UCRT DLLs and `FL_2027_Online.exe` overrides in PESBUL mode, fixing match disconnections and controller input (works even on the default UDP port).
- **DualSense Adaptive Triggers:** Default set to `OFF`, disabled in launcher UI, and softened to ultra-light (`1/8`) when enabled in-game.
- **New `ABOUT` Tab:** Added an About tab in Settings with GitHub Issues & Ko-fi QR codes.

*Thanks to [@l3sp4ul](https://github.com/l3sp4ul) for the #6 and #7 fixes!*

## What's New in v1.3.1

- **Automatic Sider Stadium Texture Fix (`dt00_x64.cpk`):** Automatically pads `Data/dt00_x64.cpk` by `128 MiB` of zero-bytes on boot when Sider is enabled (instant `ftruncate` with safe write fallback, zero changes to original CPK contents/offsets, runs once only). Fixes the 41.75 MB read truncation limit that caused missing textures on large external Stadium Server FPKs (for both FL 27 and PES 2021). *(Discovery credit: [@giangidic86](https://github.com/darkxex/ps5-homebrew-catalog/discussions/1739))*

## What's New in v1.3.0

- **Redesigned 4-Tab Settings UI:** Clean, zero-scroll layout (`DISPLAY & GFX` • `ONLINE & SIDER` • `MODS & PATCHES` • `SAVES & SYSTEM`).
- **LAN Career, Save & Mod Web Control Panel (`:8027`):** Manage Master League saves (compatible with Touchline / FL27 Manager), Option Files (`EDIT00000000`), `.cpk`/`.lua` uploads, live `sider.ini` editing, and `sider.log` viewing from any PC or phone browser over Wi-Fi — stays active during gameplay.
- **Full DualSense Match Experience:** Kit-aware Light Bar colors, broadcast-style Goal & Whistle controller speaker SFX, Adaptive Triggers persistence, Match FX toggle, and **Night Mode**.
- **RADV Shader Cache Control:** `ON`, `Auto-Clear on Boot`, or `OFF (Fix Mod Textures)` + real `/data/spfl27/cache/radv` cleaner.
- **New Mod & Save Tools:** Quick Graphics Presets, Pro Camera Presets, Auto `DpFileList.bin` Generator, Stadium Server Health Checker, Mod Conflict & Sider Log Checker, and silent Master League Auto-Backup on Boot (for both FL 27 and PES 2021).

<details>
<summary><strong>Previous Releases (v1.2.0, v1.1.1 &amp; v1.1.0)</strong></summary>

### v1.2.0
- Dual-Game PS5 Hub (`FL 27` ↔ `PES 21`) with `L1/R1` switching, per-game settings/themes, built-in Voice Chat (DualSense Mic & Headsets), 4-Way FPS & Ping HUD, and PESBUL online support.

### v1.1.1
- Full PESBUL Online & NOBK Online PS5 networking fixes (`nsi.dll` + `ws2_32.dll`), Online UDP Port selector (`5739`–`35000`), and Auto Online Stadium Fix.
- Luxury Glassmorphism FPS & Online Ping HUD + Complete DualSense Sider controls with XInput isolation.
- Ultra-fast `2 × 4 MB` double-buffered USB-to-SSD copy with Smart Resume.

### v1.1.0
- Built-in Sider 7 loader (`version_sider.dll`) + DualSense `L3+R3` overlay controls.
- Native PS5 On-Screen Keyboard (`Touchpad Click`), 3-Tab Settings UI, Save Backup/Restore, Gameplay Switcher, and Quick Launch.

</details>

---

## What you need

- A jailbroken **PlayStation 5** running **[kstuff-ng with SUD (Syscall User Dispatch)](https://github.com/youss17x/kstuff-ng/releases)** enabled, an FTP server, [`elfldr`](https://github.com/ps5-payload-dev/elfldr), and [ShadowMount+](https://github.com/drakmor/ShadowMountPlus) (or Itemzflow) to mount `/data/homebrew/PPSA27027` on the Home screen.
  - **Important:** Standard `kstuff-ng` / `kstuff-ng-p2k` builds **without SUD** will crash with `0xa002030a` — always use a SUD-enabled build such as [`kstuff-v1.06.4-sud-test.elf`](https://github.com/youss17x/kstuff-ng/releases/tag/v1.06.4-sud-test).
- **Your own PC installation** of **`SP Football Life 2027`** (`FL_2027.exe`) and/or **`eFootball PES 2021`** (`PES2021.exe`).

## Putting it on the PS5

1. Download **`PPSA27027-FL27-PES21-PS5-v1.3.5.zip`** from this repo's [Releases](../../releases) page and unzip it (or install/update directly from **NextPort Store**).
2. Copy the `PPSA27027` folder to `/data/homebrew/PPSA27027` on your PS5 over FTP (keep `0755` permissions on `eboot.bin`, `lapy.elf`, and `.prx` files). ShadowMount+ adds the **FL 27 & PES 21** tile to the Home screen.
3. Place your game folder(s) in any of these locations:

   | Game | Folder Name | Recommended Location |
   | --- | --- | --- |
   | **SP Football Life 2027** | `SP Football Life 2027` | `/data/spfl27/game/SP Football Life 2027/` (SSD) or `USB:/SP Football Life 2027/` |
   | **eFootball PES 2021** | `eFootball PES 2021` | `/data/spfl27/game/eFootball PES 2021/` (SSD) or `USB:/eFootball PES 2021/` |

   *(You can also copy either game from USB to Internal SSD directly inside **SETTINGS → SAVES & SYSTEM**, or specify any custom path in `/data/spfl27/game_path.txt` / `/data/spfl27/game_path.ini` using a plain path or `fl27_path=` / `pes21_path=`!)*

4. Open **FL 27 & PES 21** from the PS5 Home screen, press **`L1 / R1`** to pick your game, adjust **SETTINGS** if desired, and press **PLAY**.

### USB Folder Conventions (Independent Per Game)

| Game | Backup / Restore Saves | Patches, Updates, Option Files & Sider |
| --- | --- | --- |
| **Football Life 2027** | `USB:/SPFL27_BACKUP/` | `USB:/SPFL27_PATCHES/` (`EDIT00000000`, `download/`, `Data/`, `DpFileList.bin`, `*.cpk`, `SiderAddons/`, `WEPES/`, `NOBK-FL27-Online/`, `FL_2027.exe`, `FL_2027_Online.exe`, custom `dt18_all.cpk`) |
| **eFootball PES 2021** | `USB:/PES21_BACKUP/` | `USB:/PES21_PATCHES/` (`EDIT00000000`, `download/`, `Data/`, `DpFileList.bin`, `*.cpk`, `SiderAddons/`, `WEPES/`, `PES2021.exe`, custom `dt18_all.cpk`) |

### DualSense In-Game Shortcuts

| Shortcut | Action |
| --- | --- |
| **`Touchpad Click`** | Open native **PS5 On-Screen Keyboard** |
| **`L1 + R3`** | Quick toggle **Voice Chat** ON / OFF mid-match |
| **`DualSense Mute Button`** | Hardware mute/unmute mic (live Red-Slashed HUD indicator) |
| **`L3 + R3`** | Open / Close **Sider Overlay** (Stadiums, Scoreboards, Kits, Camera...) |
| **`L1 / R1`** (while Sider is open) | Switch Sider module (`~` / `1`) |
| **`D-Pad` or `L-Stick ◄/►`** (while Sider is open) | Browse stadiums / kits / balls (`PageUp` / `PageDown` / `Up` / `DEL`) |
| **`L2 / R2`** (while Sider is open) | Decrease / Increase **Camera** & Kit values (`-` / `+`, hold to repeat) |
| **`✕ / □ / ▲ / ○`** (while Sider is open) | `9` / `8` / `7` / `0` (Auto-Manual & Prev Camera / Favorite & Reset / Save Favorite & Away Kit / Reload & Next Camera) |
| **`Right Stick ▲ / ► / ▼ / ◄`** (while Sider is open) | `3` / `4` / `5` / `6` (Time of Day, Weather, Effects, Home Kit / Season) |
| **`L3` / `R3` tap** (while Sider is open) | `2` (Kit Editor) / `F3` (Search — use `Touchpad` to type, `OPTIONS` = Confirm, `R3` = Cancel) |
| **`Options + Create`** (hold 1s) | Close game and return to launcher |
| **`L1` or `Options`** (hold on boot) | Open launcher menu when **Quick Launch** is enabled |

All runtime data, saves, and settings live cleanly in `/data/spfl27`.

## What is where

| Path | What |
| --- | --- |
| `spfl27_console.c` | Dual-game PS5 Hub UI (`FL 27 & PES 21`), per-game themed 5-tab Settings, per-game animated Splash Screens, DualSense Lightbar, and `settings.dat` writer |
| `spfl27_lang.h` | 8-language PS5 launcher localization (`EN/AR/FR/ES/PT/TR/IT/DE`) with full Arabic RTL shaping & bracket mirroring |
| `spfl27_switcher.h` | Native PS5 FL27 Switcher (Gameplay, Theme, LUT, HUD Icons, Classics, Lockdown, Replays, BGM Packs, and stock `EDIT00000000`) |
| `spfl27_tools.h` | Sider Mod Manager, Auto-Mount `livecpk`/Lua, Auto Stadium Mapper, PC DLL Quarantine, Save Backup/Restore, Patch Installer, and USB-to-SSD copier |
| `spfl_voice_ps5.h` / `spfl_voice_shm.h` | Native PS5 Voice Chat engine with DualSense/Headset mic support and automatic Friendly Room detection |
| `spfl_ime_ps5.h` | Native PS5 On-Screen Keyboard (`libSceImeDialog`) |
| `sider_loader/` | Built-in Sider loader, DualSense overlay controls, and FPS / Ping / Voice HUD |
| `wine64_main.c` | PS5 native entry point isolated to `/data/spfl27` with Splash Screen & PS5 Keyboard hooks |
| `build.sh` | Builds and signs `PPSA27027/eboot.bin` with dynamic import verification |
| `assemble.py` | Patches `lapy.elf` to `PPSA27027`, writes `param.json`, and assembles the app package |
| `assets/` | Original PS5 tile icon (`icon0.png`), Home screen artwork (`pic0.png`), PES 2021 backdrop (`bg_pes21.png`), and Splash Screen (`splash.png`) |

## Support

If you enjoy this project and want to support future PS5 ports and updates:

<p>
  <a href="https://ko-fi.com/youss17x">
    <img src="https://img.shields.io/badge/Buy%20me%20a%20coffee%20on%20Ko--fi-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white" alt="Support on Ko-fi">
  </a>
</p>

## Credits

- **PS5 Port & Features** by **Youss17x** (`@youss17x`).
- **NOBK.Online** (`@nobkonline`) & **PESBUL** — community online servers.
- **juce** — Sider 7 for PES 2021 / Football Life.
- **SmokePatch** — SP Football Life 2027.
- [prospero-win](https://github.com/mpereiraesaa/prospero-win), [PS5_Vulkan](https://github.com/mpereiraesaa/PS5_Vulkan), [PS5-Lapy-JB-Daemon](https://github.com/mpereiraesaa/PS5-Lapy-JB-Daemon), and `ps5-native-app-boilerplate` by mpereiraesaa.
- [stb_truetype](https://github.com/nothings/stb) by Sean Barrett (Public Domain / MIT).
- Wine, DXVK, Mesa, and LLVM.
- Menu & PS5 Home screen background music (`bgm.wav` / `snd0.at9`): original audio created by the author.

## License

GPL-3.0 (`LICENSE`).
