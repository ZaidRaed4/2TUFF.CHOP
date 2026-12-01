# 2Tuff.chop

A sampler for the PS Vita (homebrew) built around an MPC-style workflow:
**sample → chop → assign to pads → play → sequence → arrange → resample.**

## Project layout

```
core/              Audio engine in plain C++17: samples, WAV loading, 32-voice mixer,
                   choke groups, lock-free command queue, built-in synthesized kit.
ui/                Screens and drawing shared by both platforms: shapes, text (stb_truetype),
                   procedural textures, the pads screen. Draws through a small Renderer interface.
platform/vita/     PS Vita app: vita2d renderer (4x MSAA), low-latency audio thread, touch + buttons.
platform/desktop/  SDL2 version of the same app for fast testing on PC.
assets/fonts/      Space Grotesk Bold + Space Mono (SIL OFL), bundled into the VPK.
third_party/       Vendored single-header libraries (see third_party/README.md).
```

## Using it

| Action | Vita | Desktop |
|---|---|---|
| Hit a pad | Touch it | Click it, or keys `Z X C V` / `A S D F` / `Q W E R` / `1 2 3 4` (bottom row to top) |
| Play selected pad | ✕ | Space |
| Previous / next bank | L / R | ← / → |
| Exit | START | Esc |

Pad 1 is bottom-left, like an MPC. Touching a pad selects it and shows its details on the left card.

**Samples:** put `.wav` files in `ux0:data/2tuffchop/samples/` on the Vita (the folder is created on first launch),
or `~/2tuffchop/samples/` for the desktop build. They load onto the pads in name order (A01, A02, … up to D16).
With no WAV files there, a built-in synthesized kit loads instead.

**Screenshot (desktop):** `tuffchop_desktop --screenshot out.bmp` renders a few frames, saves the screen and exits.

## One-time setup (Windows 11 + WSL2 Ubuntu)

All building happens inside WSL Ubuntu. Edit code from Windows as usual.

1. **System packages** (asks for your Linux password):

   ```bash
   sudo apt-get update
   sudo apt-get install -y build-essential cmake ninja-build pkg-config git curl wget \
       python3 xz-utils bzip2 libsdl2-dev
   ```

2. **VitaSDK** (toolchain, installed in your home folder so no `sudo` is needed):

   ```bash
   echo 'export VITASDK="$HOME/vitasdk"' >> ~/.bashrc
   echo 'export PATH="$VITASDK/bin:$PATH"' >> ~/.bashrc
   source ~/.bashrc
   git clone https://github.com/vitasdk/vdpm ~/vdpm
   cd ~/vdpm && ./bootstrap-vitasdk.sh --install-dir "$VITASDK"
   ```

3. **Vita libraries** the app links against:

   ```bash
   vdpm install libvita2d freetype libpng libjpeg-turbo zlib
   ```

Tested with VitaSDK release 2026.08 (arm-vita-eabi-gcc 15.2), CMake 3.28, SDL 2.30 on Ubuntu 24.04.

## Building

From WSL, in the project folder (`cd /mnt/d/2Tuff.chop`):

```bash
# PS Vita -> build/vita/platform/vita/tuffchop.vpk
cmake --preset vita && cmake --build --preset vita

# Desktop (window opens on Windows via WSLg)
cmake --preset desktop && cmake --build --preset desktop
./build/desktop/platform/desktop/tuffchop_desktop
```

## Installing on the Vita

1. Requires a hacked Vita with VitaShell.
2. Copy `tuffchop.vpk` to the Vita (VitaShell FTP with SELECT, or USB).
3. In VitaShell, select the `.vpk` and install it.
4. Launch **2Tuff.chop** from the home screen. Press START to exit.

## Vita app info

| Field | Value |
|---|---|
| Title ID | `TUFF00001` |
| Screen | 960 × 544 |
| Data folder | `ux0:data/2tuffchop/` |
| Samples folder | `ux0:data/2tuffchop/samples/` |
