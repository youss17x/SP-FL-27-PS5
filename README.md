<p align="center">
  <img src="assets/icon0.png" width="140" alt="SP FL 27">
</p>

**SP FL 27** lets you play the PC version of *SP Football Life 2027* on a jailbroken PlayStation 5, using your own copy of the game. It gets its own native tile on the PS5 Home screen, called **SP FL 27** (title ID `PPSA27027`), complete with 4K Home screen artwork (`pic0.dds` / `pic1.dds`), Home screen music (`snd0.at9`), and a custom PS5 interface.

It runs the PC version of the game on PS5 with [prospero-win](https://github.com/mpereiraesaa/prospero-win) (Wine + DXVK + RADV) inside its own isolated data folder (`/data/spfl27`).

**You need your own copy of the game. This project does not include it.** The repo and the release archive hold only code, build scripts, settings, and original artwork, plus open-source compatibility libraries built from source. Nothing in them comes from the game. SP FL 27 is not connected to SmokePatch, Konami, or Sony.

## What it does

- Runs *SP Football Life 2027* (`FL_2027.exe`) directly from its own PS5 Home screen tile — your game folder is never modified.
- Includes a custom PS5 glassmorphism UI with background music (`bgm.wav`) and a custom Splash Screen.
- Built-in native PS5 **Settings** page (no Windows `Settings.exe` needed), controlled directly with the DualSense:
  - **Resolution:** `1080p (1920×1080)`, `1440p (2560×1440)`, or `4K (3840×2160)`
  - **120 FPS Frame Generation:** `OFF` / `ON` (for 120Hz displays)
  - **In-Game Frame Rate:** `60 FPS` / `30 FPS`
  - **Replays & Demo Frame Rate:** `60 FPS` / `30 FPS`
  - **HDR Output:** `ON` / `OFF`
  - **VSync:** `Enable 1`, `Enable 2`, or `OFF`
- Automatically sets up `/data/spfl27` on first run with optimal game configuration (`CPU_TOPOLOGY=4:0,1,2,3`, 4 CPU cores, direct system calls / SUD, and default `Full Screen + 60 FPS + HDR + 1080p` in `settings.dat`).
- Full DualSense support (native XInput in-game); hold **Options + Touchpad** for two seconds to return to the menu.

## What you need

- A jailbroken **PlayStation 5** running **[kstuff-ng with SUD (Syscall User Dispatch)](https://github.com/youss17x/kstuff-ng/releases)** enabled (required by `FL_2027.exe` — download the SUD build from the link), an FTP server, `elfldr`, and [ShadowMount+](https://github.com/drakmor/ShadowMountPlus) (or Itemzflow) to mount `/data/homebrew/PPSA27027` on the Home screen.
- **Your `SP Football Life 2027` folder** from a PC installation (containing `FL_2027.exe`).

## Putting it on the PS5

1. Download **`PPSA27027-SP-FL-27-PS5.zip`** from this repo's [Releases](../../releases) page and unzip it.
2. Copy the `PPSA27027` folder to `/data/homebrew/PPSA27027` on your PS5 over FTP (keep `0755` permissions on `eboot.bin`, `lapy.elf`, and `.prx` files). ShadowMount+ adds the **SP FL 27** tile to the Home screen.
3. Place your **`SP Football Life 2027`** folder (containing `FL_2027.exe`) in any of these locations:

   | Location | Notes |
   | --- | --- |
   | `USB/SP Football Life 2027/` | Root of USB0 / USB1 / EXT0 / EXT1 (recommended) |
   | `/data/SP Football Life 2027/` | Internal PS5 storage |
   | `/data/games/SP Football Life 2027/` | Internal PS5 storage |
   | `/data/homebrew/PPSA27027/game/` | Inside the app folder itself |

4. Open **SP FL 27** from the PS5 Home screen, adjust **SETTINGS** if desired, and press **PLAY**.

All runtime data, saves, and settings live cleanly in `/data/spfl27`.

## What is where

| Path | What |
| --- | --- |
| `spfl27_console.c` | Custom PS5 UI, native Settings page, `settings.dat` writer, Splash Screen, and background music player |
| `wine64_main.c` | PS5 native entry point isolated to `/data/spfl27` with custom Splash Screen hook |
| `build.sh` | Builds and signs `PPSA27027/eboot.bin` with dynamic import verification |
| `assemble.py` | Patches `lapy.elf` to `PPSA27027`, writes `param.json`, and assembles the app package |
| `default_settings.dat` | Default `WECF` game settings (`Full Screen`, `60 FPS` In-Game & Replays, `HDR ON`, `1920×1080`) |
| `assets/` | Original PS5 tile icon (`icon0.png`), Home screen artwork (`pic0.png`), and Splash Screen (`splash.png`) |

## Credits

- [prospero-win](https://github.com/mpereiraesaa/prospero-win), [PS5_Vulkan](https://github.com/mpereiraesaa/PS5_Vulkan), [PS5-Lapy-JB-Daemon](https://github.com/mpereiraesaa/PS5-Lapy-JB-Daemon), and `ps5-native-app-boilerplate` by mpereiraesaa.
- [stb_truetype](https://github.com/nothings/stb) by Sean Barrett (Public Domain / MIT).
- Wine, DXVK, Mesa, and LLVM.
- Menu & PS5 Home screen background music (`bgm.wav` / `snd0.at9`): original audio created by the author with Suno.

## License

GPL-3.0 (`LICENSE`).
