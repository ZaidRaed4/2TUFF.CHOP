# 2Tuff.chop

A sampler for the PS Vita (homebrew) built around an MPC-style workflow:
**sample → chop → assign to pads → play → sequence → arrange → resample.**

## Project layout

```
core/              Engine in plain C++17: sample pool, voices, slicer, sequencer, DSP.
                   No Vita or SDL code, so it builds and tests on any PC.
platform/vita/     PS Vita app: audio thread, vita2d UI, touch + buttons, VPK packaging.
platform/desktop/  SDL2 version of the same app for fast testing on PC.
third_party/       Vendored single-header libraries (see third_party/README.md).
```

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
4. Launch **2Tuff.chop** from the home screen. Press START to exit (scaffold build).

## Vita app info

| Field | Value |
|---|---|
| Title ID | `TUFF00001` |
| Screen | 960 × 544 |
| Data folder | `ux0:data/2tuffchop/` |
