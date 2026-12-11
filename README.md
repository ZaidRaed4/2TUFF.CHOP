<p align="center">
  <img src="assets/art/cover_1024.png" width="360" alt="2Tuff.chop cover art">
</p>

<h1 align="center">2Tuff.chop</h1>

<p align="center">
  An MPC-style sampler for the PS Vita.<br>
  <a href="https://github.com/ZaidRaed4/2TUFF.CHOP/releases/latest">Download VPK</a> ·
  <a href="docs/MANUAL.md">Manual</a> ·
  <a href="#building-from-source">Build from source</a>
</p>

## Screenshots

<p align="center">
  <img src="docs/screenshots/pads.png" width="49%" alt="Pads screen">
  <img src="docs/screenshots/chop.png" width="49%" alt="Chop screen">
  <img src="docs/screenshots/seq.png" width="49%" alt="Sequencer screen">
  <img src="docs/screenshots/mix.png" width="49%" alt="Mix screen">
</p>

## Features

- 64 pads in 4 banks, loaded from your own WAV files or a built-in synthesized kit
- Chop a sample by threshold, by regions or with manual markers, then send up to 16 slices straight to pads
- Per-pad tune, volume, pan, envelope, low-pass or high-pass filter, one-shot / hold / loop, reverse and choke groups
- 16 sequences of up to 8 bars, with quantized recording, overdub, swing, note repeat, count-in and a metronome
- Song mode that chains sequences, up to 64 steps
- Mixer with a fader, pan, meter, mute and solo for every pad, plus a master fader
- Bounce a sequence, a song or a live performance to a new pad, or export it as a WAV file with optional stems
- Put your own picture on the pads screen
- Autosaves your project

## Install

1. You need a hacked Vita with VitaShell.
2. Download `tuffchop.vpk` from the [latest release](https://github.com/ZaidRaed4/2TUFF.CHOP/releases/latest).
3. Copy it to the Vita (VitaShell FTP: press SELECT, or USB).
4. In VitaShell, select the `.vpk` and press ✕ to install it.
5. Launch **2Tuff.chop** from the home screen.

## Quick start

Put `.wav` files in `ux0:data/2tuffchop/samples/` (the folder is created on first launch). They load onto the pads
in name order. With no WAV files there, a built-in kit loads instead.

| Do this | Vita |
|---|---|
| Hit a pad | Touch it |
| Chop the selected pad's sample | △ |
| Edit the selected pad | □ |
| Arm recording, then play | ○, then START |
| Next screen (PADS → SEQ → SONG → MIX) | SELECT |
| Exit (saves first) | SELECT + START |

Every control, for every screen, is in the [manual](docs/MANUAL.md).

## Files on the Vita

Everything lives in `ux0:data/2tuffchop/`:

| Folder | What is in it |
|---|---|
| `samples/` | Your WAV files, loaded onto the pads |
| `projects/autosave.2tc` | The project, saved a moment after every change and on exit |
| `resample/` | Samples made with BOUNCE → TO PAD |
| `exports/` | WAV files and stems made with BOUNCE → TO WAV FILE |
| `covers/` | Your pictures for the [cover on the pads screen](docs/MANUAL.md#custom-cover) |

The app's title ID is `TUFF00001`.

## Building from source

All building happens in WSL2 Ubuntu on Windows 11. Edit the code from Windows as usual.

**One-time setup**

1. System packages (asks for your Linux password):

   ```bash
   sudo apt-get update
   sudo apt-get install -y build-essential cmake ninja-build pkg-config git curl wget \
       python3 xz-utils bzip2 libsdl2-dev
   ```

2. VitaSDK, installed in your home folder so no `sudo` is needed:

   ```bash
   echo 'export VITASDK="$HOME/vitasdk"' >> ~/.bashrc
   echo 'export PATH="$VITASDK/bin:$PATH"' >> ~/.bashrc
   source ~/.bashrc
   git clone https://github.com/vitasdk/vdpm ~/vdpm
   cd ~/vdpm && ./bootstrap-vitasdk.sh --install-dir "$VITASDK"
   ```

3. The Vita libraries the app links against:

   ```bash
   vdpm install libvita2d freetype libpng libjpeg-turbo zlib
   ```

Tested with VitaSDK release 2026.08 (arm-vita-eabi-gcc 15.2), CMake 3.28 and SDL 2.30 on Ubuntu 24.04.

**Build**

From WSL, in the project folder:

```bash
# PS Vita -> build/vita/platform/vita/tuffchop.vpk
cmake --preset vita && cmake --build --preset vita

# Desktop version for testing on PC (the window opens on Windows through WSLg)
cmake --preset desktop && cmake --build --preset desktop
./build/desktop/platform/desktop/tuffchop_desktop
```

The desktop version uses `~/2tuffchop/` instead of `ux0:data/2tuffchop/`. Its keyboard controls, command-line
options and screenshot tool are in the [manual](docs/MANUAL.md#desktop-version).

## Project layout

```
core/              Audio engine in plain C++17: samples, WAV loading, 32-voice mixer, sequencer, slicer,
                   bounce, project save/load. No Vita or SDL code.
ui/                Screens and drawing shared by both versions. Draws through a small Renderer interface.
platform/vita/     PS Vita app: vita2d renderer, audio thread, touch and buttons, LiveArea and icon.
platform/desktop/  SDL2 version of the same app for fast testing on PC.
assets/            Fonts and cover art bundled into the app.
docs/              The manual and screenshots.
third_party/       Vendored single-header libraries.
```

## Credits

- Fonts: Space Grotesk and Space Mono, under the SIL Open Font License
- Libraries: stb_truetype and stb_image by Sean Barrett, dr_wav by David Reid
- Versions and sources are listed in [third_party/README.md](third_party/README.md)
