<p align="center">
  <img src="assets/icon0.png" width="150" alt="FL 27 & PES 21">
</p>

<h1 align="center">FL 27 &amp; PES 21 — PS5 Standalone Dual-Game Hub</h1>

<p align="center">
  <a href="https://ko-fi.com/youss17x">
    <img src="https://img.shields.io/badge/Support%20on%20Ko--fi-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white" alt="Support on Ko-fi">
  </a>
</p>

**FL 27 & PES 21** (`PPSA27027`) lets you play **both** *SP Football Life 2027* and *eFootball PES 2021* (PC versions) on a jailbroken **PlayStation 5**, using your own copies of the games. It installs as a single native PS5 Home screen tile (**FL 27 & PES 21**, title ID `PPSA27027`) with **true 4K BC7** Home screen artwork (`pic0.dds` / `pic1.dds`), looping Home screen music (`snd0.at9`), per-game luxury animated themes & boot splashes, built-in **Sider 7**, **DualSense** controls, **Online multiplayer** (**NOBK Online** & **PESBUL Online**), and **built-in Dual-Icon P2P Voice Chat**!

> 📖 **New here or getting an error?** Read the **[Complete Setup & FAQ Guide (GUIDE.md)](GUIDE.md)**!

It runs both PC games on PS5 with [prospero-win](https://github.com/mpereiraesaa/prospero-win) (Wine + DXVK + RADV) inside its own isolated data folder (`/data/spfl27`), keeping full backward compatibility with all existing `v1.1.x` saves and game installations.

**Disclaimer:** **You need your own copies of the games. This project does not include any game files.** The repository and release archive contain only launcher code, build scripts, compatibility shims, original custom artwork, and open-source libraries built from source. This is an independent, unofficial community project and is not affiliated with, endorsed by, or connected to Konami, SmokePatch, or Sony Interactive Entertainment. All trademarks belong to their respective owners.

---

## What's New in v1.2.0

- **Dual-Game PS5 Hub (`FOOTBALL LIFE 2027` ↔ `eFOOTBALL PES 2021`):**
  - Switch seamlessly between **SP Football Life 2027** and **eFootball PES 2021** with **`L1 / R1`** from the top frosted-glass switcher bar.
  - **100% Independent Per-Game Settings & Storage:** Separate configs (`settings.cfg` / `settings_pes21.cfg`), separate `settings.dat` paths (`SPGAME` / `KONAMI`), separate USB Backup folders (`SPFL27_BACKUP` / `PES21_BACKUP`), and separate USB Patch folders (`SPFL27_PATCHES` / `PES21_PATCHES`).
  - **Per-Game Luxury Themes & Animated Boot Splashes:**
    - *Football Life 2027*: Deep Sapphire-Emerald glass UI + animated cyan-emerald boot splash.
    - *eFootball PES 2021*: Deep Royal Gold-Crimson glass UI + animated 24K gold-crimson boot splash.
  - **Upgraded PS5 Home Screen Identity:** Diagonal split `FL 27 / PES 21` icon (`icon0.png`), true 4K `3840×2160` BC7 night stadium artwork with pearl-white match ball (`pic1.dds` / `pic0.dds`), clean splash (`splash.png`), and **seamless looping Home screen music** (`snd0.at9` with RIFF `smpl` loop metadata).
- **Built-in P2P Voice Chat (`DualSense Mic` & `3.5mm / USB Headset`):**
  - Native PS5 `libSceAudioIn` + 16 kHz IMA ADPCM P2P voice engine (UDP `27027`) with automatic UPnP port mapping, NAT hole-punching, and **Match-Only Auto-Disconnect** (automatically disconnects 10s after a match ends).
  - **3 Settings Modes (`SETTINGS` → `ONLINE & SIDER` → `Voice Chat`):**
    - **`OFF`** — Completely disabled.
    - **`All Online Matches`** — Automatically activates in every online match (Quick Match, Divisions, Friendly Rooms).
    - **`Friendly Rooms Only`** — Automatically detects Friendly Match Rooms on **both PESBUL and NOBK** (stays silent in Quick Match / Divisions; optional `L1 + R3` quick mute/toggle anytime).
  - **Dual-Icon Voice HUD:**
    - **Your Mic (`🎙️`)**: Slate-white (Ready), Glowing Emerald + Waves (Talking), **Coral-Red + Slash (`\`)** (instant hardware mute detection when DualSense Mute LED or Headset Mute is ON!).
    - **Opponent Speaker (`🔊`)**: Automatically appears next to your mic when connected to a voice-enabled opponent — White (Ready), Glowing Cyan + Waves (Opponent Talking), Red + Slash (Opponent Muted).
  - Built-in **`Test Microphone (DualSense / Headset)`** loopback test in **TOOLS & PATCHES**.
- **Customizable 4-Way In-Game HUD (`FPS & Ping HUD`):**
  - Choose exactly what you want on screen: **`OFF`**, **`FPS + Ping`**, **`Ping Only`**, or **`FPS Only`**.
- **Built-in PESBUL 2021 Support & Smarter USB Patch Installer:**
  - In-process `*.konami.net` DNS redirect in `version_sider.dll` + automatic unique persistent `SteamID` in `CPY.ini` (no `.bat` or writable `/etc/hosts` needed).
  - USB Patch Installer now supports full **`download/`**, **`Data/`**, **`DpFileList.bin`**, **`PES2021.exe`**, and **`FL_2027.exe`** updates with **Smart Skip** (automatically skips already-installed large `.cpk` files `> 10 MB` with identical size).

<details>
<summary><strong>Previous Releases (v1.1.1 &amp; v1.1.0)</strong></summary>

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

- A jailbroken **PlayStation 5** running **[kstuff-ng with SUD (Syscall User Dispatch)](https://github.com/youss17x/kstuff-ng/releases)** enabled, an FTP server, `elfldr`, and [ShadowMount+](https://github.com/drakmor/ShadowMountPlus) (or Itemzflow) to mount `/data/homebrew/PPSA27027` on the Home screen.
- **Your own PC installation** of **`SP Football Life 2027`** (`FL_2027.exe`) and/or **`eFootball PES 2021`** (`PES2021.exe`).

## Putting it on the PS5

1. Download **`PPSA27027-FL27-PES21-PS5-v1.2.0.zip`** from this repo's [Releases](../../releases) page and unzip it (or install/update directly from **ProsperoStore**).
2. Copy the `PPSA27027` folder to `/data/homebrew/PPSA27027` on your PS5 over FTP (keep `0755` permissions on `eboot.bin`, `lapy.elf`, and `.prx` files). ShadowMount+ adds the **FL 27 & PES 21** tile to the Home screen.
3. Place your game folder(s) in any of these locations:

   | Game | Folder Name | Recommended Location |
   | --- | --- | --- |
   | **SP Football Life 2027** | `SP Football Life 2027` | `/data/spfl27/game/SP Football Life 2027/` (SSD) or `USB:/SP Football Life 2027/` |
   | **eFootball PES 2021** | `eFootball PES 2021` | `/data/spfl27/game/eFootball PES 2021/` (SSD) or `USB:/eFootball PES 2021/` |

   *(You can also copy either game from USB to Internal SSD directly inside **SETTINGS → TOOLS & PATCHES**!)*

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
| `spfl27_console.c` | Dual-game PS5 Hub UI (`FL 27 & PES 21`), per-game themed 3-tab Settings, per-game animated Splash Screens, DualSense Lightbar, and `settings.dat` writer |
| `spfl27_tools.h` | Sider `sider.ini` Mod Manager, NOBK/PESBUL isolation, `sys.ini` & `CPY.ini` ID managers, Save Backup/Restore, Smart-Skip Patch/Update Installer, Gameplay Switcher, and USB-to-SSD copier |
| `spfl_voice_ps5.h` / `spfl_voice_shm.h` | Native PS5 DualSense/Headset `libSceAudioIn` + 16 kHz IMA ADPCM P2P Voice Chat engine, UPnP port mapper, and auto Friendly Room detector |
| `spfl_ime_ps5.h` | Native PS5 On-Screen Keyboard (`libSceImeDialog`) with real VK keystroke injection |
| `sider_loader/` | Custom `version_sider.dll` proxy (`Sider 7` loader, DualSense `L3+R3` controls, 4-way FPS/Ping/Dual-Icon Voice HUD, PESBUL `*.konami.net` DNS redirect) |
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
