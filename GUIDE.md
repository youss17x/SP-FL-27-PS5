# ⚽ SP FL 27 for PS5 (PPSA27027) — Complete Setup & FAQ Guide

## 1. Requirements (READ FIRST!)

1. **Jailbroken PS5 running `kstuff-ng` with SUD (Syscall User Dispatch):**
   - Download the **SUD build** here: https://github.com/youss17x/kstuff-ng/releases
   - ⚠️ **Standard `kstuff` or etaHEN's built-in `kstuff` (without SUD) WILL crash (`0xa002030a`)!**
2. **[ShadowMount+](https://github.com/drakmor/ShadowMountPlus)** (or Itemzflow) + FTP server (`elfldr`).
3. **Your own installed PC copy of SP Football Life 2027:**
   - Install FL 27 on a PC first, then copy the **installed** `SP Football Life 2027` folder (must contain the ~450 MB **`FL_2027.exe`** — **NOT** the setup installer and **NOT** `FL_2027 start.exe`!).

---

## 2. Installation (3 Minutes)

1. Download **`PPSA27027-SP-FL-27-PS5.zip`** from the latest release:
   https://github.com/youss17x/SP-FL-27-PS5/releases/latest
   *(or install/update directly from **ProsperoStore**)*
2. Unzip and copy the `PPSA27027` folder to `/data/homebrew/PPSA27027/` on your PS5 via FTP.
   - Keep **`0755`** permissions on `eboot.bin`, `lapy.elf`, and `.prx` files.
   - Mount `/data/homebrew/PPSA27027` with **ShadowMount+** so the **SP FL 27** tile appears on the PS5 Home screen.
3. Place your **`SP Football Life 2027`** folder in **either**:
   - **Internal PS5 SSD (Recommended — 2.5× faster boot!):** `/data/spfl27/game/SP Football Life 2027/`
   - **USB / External Drive:** `USB:/SP Football Life 2027/`
   - 💡 *Tip:* If you put the game on USB first, open **SP FL 27 → SETTINGS → TOOLS & PATCHES → Copy Game to Internal SSD** (supports fast double-buffer copy + Smart Resume!). Once finished, the Internal SSD is used automatically and you can unplug the USB.
4. Load **`kstuff-ng` (SUD)** → Open **SP FL 27** → Press **PLAY**!

---

## 3. Online Multiplayer Setup (NOBK & PESBUL)

### NOBK Online
1. Place `dinput8.dll` + `online_mod/` inside your `SP Football Life 2027` folder *(or drop `NOBK-FL27-Online/` into `USB:/SPFL27_PATCHES/` and use **1-Click Install Patches**)*.
2. In **SETTINGS → ONLINE & SIDER**:
   - `Online Mode`: **NOBK Online**
   - `Online UDP Port`: **5739 (Default)**

### PESBUL Online
1. Place `FL_2027_Online.exe` inside your `SP Football Life 2027` folder *(or drop it into `USB:/SPFL27_PATCHES/` and use **1-Click Install Patches**)*.
2. In **SETTINGS → ONLINE & SIDER**:
   - `Online Mode`: **PESBUL Online**
   - Enable **UPnP** on your router (or pick a port like `10000` in `Online UDP Port` and forward that UDP port to your PS5 IP).

### Offline Mode
- Set `Online Mode`: **OFF** → Instant offline boot with all **52 real stadiums** automatically enabled!
- *(Stadium Server is automatically disabled online to prevent black pitches and automatically restored offline.)*

---

## 4. DualSense Controls (No Keyboard Needed!)

| Button | Action |
| --- | --- |
| **`Touchpad Click`** | Open native **PS5 On-Screen Keyboard** |
| **`L3 + R3`** | Toggle **Sider Overlay** (Stadiums, Scoreboards, Kits, Camera...) |
| **`L1 / R1`** *(Sider open)* | Switch Sider module |
| **`D-Pad`** *(Sider open)* | Browse items (Stadiums / Kits / Balls) |
| **`L2 / R2`** *(Sider open)* | Camera / Kit values `-` / `+` (hold to repeat) |
| **`△ / ○ / □ / ✕`** *(Sider open)* | Sider actions (`9` / `0` / `8` / `7`) |
| **`Right Stick`** *(Sider open)* | Time / Weather / Effects / Home Kit (`3` / `4` / `5` / `6`) |
| **`R3` tap** *(Sider open)* | Search (`F3` — use `Touchpad` to type, `Options` = Enter) |
| **`Options + Create`** *(hold 1s)* | Exit game back to launcher |
| **Hold `L1` on boot** | Open menu when **Quick Launch** is ON |

---

## 5. 1-Click USB Patches & Save Backups

- **`USB:/SPFL27_PATCHES/`** → Drop `EDIT00000000`, `*.cpk`, `SiderAddons/`, `WEPES/`, `NOBK-FL27-Online/`, `FL_2027_Online.exe`, or custom `dt18_all.cpk` here → install with 1 click in **TOOLS & PATCHES**.
- **`USB:/SPFL27_BACKUP/`** → 1-click **Backup / Restore Saves** in **TOOLS & PATCHES**.

---

## 6. Common Errors & Instant Fixes (FAQ)

- ❌ **`0xa002030a (SYSTEM_ILLEGAL_FUNCTION_CALL)`**
  → You are **not** running **`kstuff-ng` with SUD**, or `eboot.bin`/`lapy.elf`/`.prx` lost `0755` permissions during FTP transfer. Load the **SUD build** of `kstuff-ng` and update to **v1.1.1+**.
- ❌ **`Runtime error 255 at 00405881`**
  → You launched/renamed `FL_2027 start.exe` or the setup installer instead of the installed PC game (`FL_2027.exe` ~450 MB). Install FL 27 on PC first, then copy the installed folder.
- ❌ **PESBUL `VZLN_0002` / `Unable to connect`**
  → Update to **v1.1.1+**, enable **UPnP** on your router (or forward your chosen `Online UDP Port` to your PS5 IP).
- ❌ **Black stadium in Online matches**
  → Update to **v1.1.1+** (fixed automatically).
- ❌ **Slow loading (~3 minutes)**
  → Game is running from USB/HDD. Use **Copy Game to Internal SSD** (~67 seconds boot, zero stutter).
- ❌ **No FPS / Ping HUD**
  → Turn **FPS & Ping HUD = ON** in **SETTINGS → DISPLAY & GFX**.
