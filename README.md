<p align="center">
  <img src="assets/icon0.png" width="140" alt="SP FL 27">
</p>

<p align="center">
  <a href="https://ko-fi.com/youss17x"><img src="https://img.shields.io/badge/Support%20on%20Ko--fi-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white" alt="Support on Ko-fi"></a>
</p>

**SP FL 27** lets you play the PC version of *SP Football Life 2027* on a jailbroken PlayStation 5, using your own copy of the game. It gets its own native tile on the PS5 Home screen, called **SP FL 27** (title ID `PPSA27027`), complete with 4K Home screen artwork (`pic0.dds` / `pic1.dds`), Home screen music (`snd0.at9`), a live animated PS5 interface & Splash Screen, built-in Sider, DualSense controls, and full Online support (**NOBK Online** & **PESBUL Online**).

> 📖 **New here or getting an error?** Read the **[Complete Setup & FAQ Guide (GUIDE.md)](GUIDE.md)**!

It runs the PC version of the game on PS5 with [prospero-win](https://github.com/mpereiraesaa/prospero-win) (Wine + DXVK + RADV) inside its own isolated data folder (`/data/spfl27`).

**You need your own copy of the game. This project does not include it.** The repo and the release archive hold only code, build scripts, settings, and original artwork, plus open-source compatibility libraries built from source. Nothing in them comes from the game. SP FL 27 is not connected to SmokePatch, Konami, or Sony.

## What's New in v1.1.1

- **Full PESBUL Online & NOBK Online Support (PS5 Networking Root Fixes):**
  - Fixed PS5 Wine networking (`nsi.dll` Ethernet interface routing + `ws2_32.dll` FreeBSD UDP `connect(port=0)` workaround) so **PESBUL Online** UPnP, STUN, and P2P gameplay packets work natively alongside **NOBK Online**!
  - Added **Online UDP Port (P2P)** selector (`5739 (Default)`, `10000`, `12000`, `15000`, `20000`, `35000`) in **ONLINE & SIDER** settings for custom router Port Forwarding.
  - **Auto Online Stadium Fix:** Automatically disables `common\stadiums.lua` during Online modes (preventing black pitches in online matches) and restores all 52 real stadiums automatically in Offline mode.
- **Custom Luxury Glassmorphism FPS & Online Ping HUD:**
  - Replaced the raw DXVK text & bottom-left frametime graph with a sleek top-left obsidian glass capsule rendering live **FPS** and real-time **Online Ping (`ms`)** with 4-bar signal strength indicator and color-coded quality dot (via lock-free `ws2_32.dll` shared-memory RTT tracking).
  - Works seamlessly in both Sider ON and Sider OFF modes!
- **Complete DualSense Sider Controls + XInput Isolation:**
  - Full DualSense button mapping for Sider 7 with Arial-safe PS5 button hints (`[▲]`, `[●]`, `[■]`, `[×]`), full XInput isolation while Sider overlay is open (buttons won't leak into the game menu behind Sider), and clean `F3` Search IME typing.
- **Ultra-Fast USB-to-SSD Copy (`Double-Buffer` + Smart Resume + Live Speed):**
  - Upgraded **Copy Game to Internal SSD** to `2 × 4 MB` parallel double-buffering for large `.cpk` files, automatic **Smart Resume** (skips already-copied files `≥ 1 MB` if interrupted), and live `MB/s` speed + ETA display.
- **Smaller Package Size (-73 MB) & Reliability Fixes:**
  - Streamlined launcher music to a single clean track (**Music: ON / OFF**), saving ~73 MB from the release archive.
  - Expanded PS5 sandbox `/app0` scan to 256 slots (`000`–`255`) for rock-solid relaunches without rebooting.

## What's New in v1.1.0

- **Full Built-in Sider + DualSense Overlay Controls (No Keyboard Needed):**
  - Custom `version_sider.dll` loader automatically injects `SiderAddons\sider.dll` cleanly after window creation (zero warnings in NOBK Online).
  - Control Sider directly from your DualSense: **`L3 + R3`** toggles the Sider overlay; **`L1 / R1`** switches modules (Stadiums, Scoreboards, Kits, Camera...); **`D-Pad`** browses; **`Triangle`** toggles Manual/Auto.
- **3-Way Online Mode Switcher (Offline / NOBK Online / PESBUL Online):**
  - **OFF (Fast 4s Boot):** Instant offline launch (~4 seconds) without deleting `dinput8.dll`.
  - **NOBK Online:** Full NOBK FL27 Online multiplayer (Divisions, Matchmaking, Friendly Lobbies, Co-op, 11v11) with zero warnings.
  - **PESBUL Online:** Full PESBUL FL27 Online support (`FL_2027_Online.exe`) with automatic `sider.ini` isolation and automatic persistent `0x464c` Profile ID management in `sys.ini`.
- **Native PS5 On-Screen Keyboard (`libSceImeDialog`):**
  - Press **`Touchpad Click`** (single finger) anywhere inside the game to open the official PS5 keyboard and type directly into PES/FL27, NOBK, PESBUL, Master League, or Edit Mode — no external USB keyboard needed!
- **Upgraded 3-Tab Luxury Glassmorphism Settings (`L1 / R1`):**
  - **DISPLAY & GFX:** Resolution (`1080p` / `1440p` / `4K`), `120 FPS Frame Generation`, In-Game & Replay FPS, HDR, VSync, **DXVK FPS & Perf HUD**, **16x Anisotropic Filtering**, **3-Track Launcher Music Selector** (`Playlist / Track 1 / Track 2 / Track 3 / OFF`), and **Quick Launch (Skip Menu)** (hold `L1` or `Options` at boot to open the menu).
  - **ONLINE & SIDER:** Online Mode switcher, Built-in Sider toggle, and live **Sider Mod Manager** (`sider.ini` toggles for Overlay, Stadium Server, Scoreboards, Kits, Camera, Weather & Nets).
  - **TOOLS & PATCHES:** Live **System Health Check** banner (Storage USB/SSD, Sider + Stadium pack count, NOBK/PESBUL status, USB status), **Backup / Restore Saves** (`USB:/SPFL27_BACKUP/`), **1-Click Patch / Option File / CPK / Sider / NOBK / PESBUL Installer** (`USB:/SPFL27_PATCHES/`), **Gameplay Switcher** (`dt18_all.cpk`), and **Copy Game from USB to Internal SSD** with live progress bar.
- **Live Animated Splash Screen & Launcher + Dynamic DualSense Lightbar:**
  - Real-time 30 FPS neon animations on both the Splash Screen and Launcher, 3-track BGM playlist (`L1 / R1` to skip tracks on the Home screen), and dynamic DualSense Lightbar colors (Emerald = Offline, Cyan = NOBK, Purple = PESBUL, Gold = Settings).

## What you need

- A jailbroken **PlayStation 5** running **[kstuff-ng with SUD (Syscall User Dispatch)](https://github.com/youss17x/kstuff-ng/releases)** enabled (required by `FL_2027.exe` — download the SUD build from the link), an FTP server, `elfldr`, and [ShadowMount+](https://github.com/drakmor/ShadowMountPlus) (or Itemzflow) to mount `/data/homebrew/PPSA27027` on the Home screen.
- **Your `SP Football Life 2027` folder** from a PC installation (containing `FL_2027.exe`).

## Putting it on the PS5

1. Download **`PPSA27027-SP-FL-27-PS5.zip`** from this repo's [Releases](../../releases) page and unzip it (or install/update directly from **ProsperoStore**).
2. Copy the `PPSA27027` folder to `/data/homebrew/PPSA27027` on your PS5 over FTP (keep `0755` permissions on `eboot.bin`, `lapy.elf`, and `.prx` files). ShadowMount+ adds the **SP FL 27** tile to the Home screen.
3. Place your **`SP Football Life 2027`** folder (containing `FL_2027.exe`) in any of these locations:

   | Location | Notes |
   | --- | --- |
   | `/data/spfl27/game/SP Football Life 2027/` | Internal PS5 SSD (fastest boot — use built-in **Copy to Internal SSD** tool!) |
   | `USB/SP Football Life 2027/` | Root of USB0 / USB1 / EXT0 / EXT1 |
   | `/data/SP Football Life 2027/` | Internal PS5 storage |
   | `/data/games/SP Football Life 2027/` | Internal PS5 storage |
   | `/data/homebrew/PPSA27027/game/` | Inside the app folder itself |

4. Open **SP FL 27** from the PS5 Home screen, adjust **SETTINGS** if desired, and press **PLAY**.

### USB Folder Conventions (for Tools & Patches)

| USB Path | Purpose |
| --- | --- |
| `USB:/SPFL27_BACKUP/` | Save backups & restores (`SPGAME` / `KONAMI`) |
| `USB:/SPFL27_PATCHES/` | Drop `EDIT00000000`, `*.cpk`, `SiderAddons/`, `WEPES/`, `NOBK-FL27-Online/`, `FL_2027_Online.exe`, or custom `dt18_all.cpk` here and install with 1 click from **TOOLS & PATCHES** |

### DualSense In-Game Shortcuts

| Shortcut | Action |
| --- | --- |
| **`Touchpad Click`** | Open native **PS5 On-Screen Keyboard** |
| **`L3 + R3`** | Toggle **Sider Overlay** (Stadiums, Scoreboards, Kits, Camera...) |
| **`L1 / R1`** (while Sider is open) | Switch Sider module (`~` / `1`) |
| **`D-Pad`** (while Sider is open) | Browse stadiums / kits / balls (`PageUp` / `PageDown` / `Up` / `Down`) |
| **`L2 / R2`** (while Sider is open) | Decrease / Increase **Camera** & Kit values (`-` / `+`, hold to repeat) |
| **`△ / ○ / □ / ✕`** (while Sider is open) | `9` / `0` / `8` / `7` (Camera property, Manual/Auto, Restore, Favorite, Away Kit) |
| **`Right Stick ▲ / ► / ▼ / ◄`** (while Sider is open) | `3` / `4` / `5` / `6` (Time of Day, Weather, Effects, Home Kit / Season) |
| **`L3` / `R3` tap** (while Sider is open) | `2` (Kit Editor) / `F3` (Search — use `Touchpad` to type, `OPTIONS` = `Enter`) |
| **`Options + Create`** (hold 1s) | Close game and return to launcher |
| **`L1` or `Options`** (hold on boot) | Open launcher menu when **Quick Launch** is enabled |

All runtime data, saves, and settings live cleanly in `/data/spfl27`.

## What is where

| Path | What |
| --- | --- |
| `spfl27_console.c` | Custom PS5 UI, 3-tab Settings, live animated Splash & Launcher, 3-track BGM playlist, DualSense Lightbar, and `settings.dat` writer |
| `spfl27_tools.h` | Sider `sider.ini` Mod Manager, NOBK/PESBUL isolation, `sys.ini` Profile ID manager, Save Backup/Restore, Patch Installer, Gameplay Switcher, and USB-to-SSD copier |
| `spfl_ime_ps5.h` | Native PS5 On-Screen Keyboard (`libSceImeDialog`) with real VK keystroke injection |
| `sider_loader/` | Custom `version_sider.dll` proxy that loads `SiderAddons\sider.dll` and adds DualSense `L3+R3` Sider overlay controls |
| `wine64_main.c` | PS5 native entry point isolated to `/data/spfl27` with Splash Screen & PS5 Keyboard hooks |
| `build.sh` | Builds and signs `PPSA27027/eboot.bin` with dynamic import verification |
| `assemble.py` | Patches `lapy.elf` to `PPSA27027`, writes `param.json`, and assembles the app package |
| `default_settings.dat` | Default `WECF` game settings (`Full Screen`, `60 FPS` In-Game & Replays, `HDR ON`, `1920×1080`) |
| `assets/` | Original PS5 tile icon (`icon0.png`), Home screen artwork (`pic0.png`), and Splash Screen (`splash.png`) |

## Support the Project

If you enjoy **SP FL 27 PS5** and want to support ongoing development (Online fixes, Voice Chat, Sider features, and future PS5 ports), you can buy me a coffee on Ko-fi:

[![Support on Ko-fi](https://img.shields.io/badge/Support%20on%20Ko--fi-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white)](https://ko-fi.com/youss17x)

## Credits

- **PS5 Port & Features** by **Youss17x** (`@youss17x`).
- **NOBK.Online** (`@nobkonline`) & **PESBUL** — community online servers & FL 27 online support.
- **juce** — Sider 7 for PES 2021 / Football Life.
- **SmokePatch** — SP Football Life 2027.
- [prospero-win](https://github.com/mpereiraesaa/prospero-win), [PS5_Vulkan](https://github.com/mpereiraesaa/PS5_Vulkan), [PS5-Lapy-JB-Daemon](https://github.com/mpereiraesaa/PS5-Lapy-JB-Daemon), and `ps5-native-app-boilerplate` by mpereiraesaa.
- [stb_truetype](https://github.com/nothings/stb) by Sean Barrett (Public Domain / MIT).
- Wine, DXVK, Mesa, and LLVM.
- Menu & PS5 Home screen background music (`bgm.wav` / `bgm2.wav` / `bgm3.wav` / `snd0.at9`): original audio created by the author.

## License

GPL-3.0 (`LICENSE`).
