# 2Tuff.chop

A sampler for the PS Vita (homebrew) built around an MPC-style workflow:
**sample → chop → assign to pads → play → sequence → arrange → resample.**

## Project layout

```
core/              Audio engine in plain C++17: samples, WAV loading, 32-voice mixer with
                   loop / reverse / filter / envelopes, choke groups, lock-free command queues,
                   sample-accurate sequencer clock, recording, note repeat, metronome,
                   slice preview, built-in synthesized kit, slicer, project save/load.
ui/                Screens and drawing shared by both platforms: shapes, text (stb_truetype),
                   procedural textures, the tab row, the pads, chop, edit, sequencer, song and mix screens.
                   Draws through a small Renderer interface.
platform/vita/     PS Vita app: vita2d renderer (4x MSAA), low-latency audio thread, touch + buttons.
platform/desktop/  SDL2 version of the same app for fast testing on PC.
assets/fonts/      Space Grotesk Bold + Space Mono (SIL OFL), bundled into the VPK.
assets/art/        Cover art: cover_96.png is drawn on the pads card (bundled into the VPK),
                   cover_1024.png is the full-size master.
third_party/       Vendored single-header libraries (see third_party/README.md).
```

## Using it

The main screens are **PADS · SEQ · SONG · MIX**, shown as tabs at the top. Tap a tab, or press SELECT
(desktop: Tab or M) to go to the next one. CHOP and EDIT open from the pads screen.

START plays the sequence when pressed on the SEQ screen and the song when pressed on the SONG screen. On PADS and
MIX it plays whichever of the two you started last (an empty song falls back to the sequence). The pads screen
shows which one is set (`S01 1.1.1` or `SONG FROM 03`).

**Pads screen**

| Action | Vita | Desktop |
|---|---|---|
| Hit a pad | Touch it | Click it, or keys `Z X C V` / `A S D F` / `Q W E R` / `1 2 3 4` (bottom row to top) |
| Play selected pad | ✕ | Space |
| Previous / next bank | L / R | ← / → |
| Chop the selected pad's sample | △ | T |
| Edit the selected pad | □ | G |
| Set play mode (1-SHOT, HOLD, LOOP) / toggle reverse | Tap the chips on the card | Click them |
| Arm / disarm recording | ○ | Backspace |
| Next screen (SEQ), or tap a tab to jump | SELECT, or tap a tab | Tab or M, or click a tab |
| Note repeat (hold while hitting pads) | Finger on the rear touchpad | Hold Left Shift |
| Play / stop (any screen) | START | Enter |
| Exit (saves first) | SELECT + START | Esc |

Pad 1 is bottom-left, like an MPC. Touching a pad selects it and shows its details on the left card.
The four chips under the sample name show the selected pad's play mode (1-SHOT, HOLD, LOOP) and REVERSE;
tap one to change it, the same setting as on the EDIT screen.

**Chop screen**

| Action | Vita | Desktop |
|---|---|---|
| Audition a slice | Touch it on the waveform, or ✕ | Click it, Space, or a pad key (slice 1–16) |
| Previous / next slice | L / R | ← / → |
| Slice count − / + | Down / Up, or the −/+ buttons | ↓ / ↑ |
| Sensitivity − / + (threshold mode) | Left / Right, or drag the slider | `,` / `.` |
| Cycle mode: threshold, regions, manual | SELECT, or tap the mode switch | Tab or M |
| Snap to zero-crossing on/off | □, or tap the switch | G |
| Manual mode markers | Tap to add, drag to move, hold to delete | Same with the mouse |
| Zoom the waveform in / out | Pinch, or the − / + buttons by the slice time (manual mode: D-pad Up / Down) | − / + buttons (manual mode: ↑ / ↓) |
| Scroll while zoomed | Drag with one or two fingers, or drag the box in the overview strip (manual mode: D-pad Left / Right) | Drag, or the overview strip (manual mode: `,` / `.`) |
| Zoom all the way out | Double-tap the overview strip | Double-click it |
| Chop to pads | △, or tap CHOP TO PADS | T |
| Back to pads | ○, or tap ← PADS | Backspace |

Chopping writes up to 16 slices to the first empty bank (or asks before overwriting one), each as a one-shot pad
with 4 ms fades so slices never click. With the built-in kit, B01 holds a generated 2-bar break at 92 BPM to try it on.

Zoom goes from the whole sample down to 20 ms across the screen, so you can put a marker right on a transient.
The strip under the waveform always shows the whole sample, with a box around the part you are looking at. When
zoomed in, zero-crossing snap only searches near your finger, so markers land where you put them.

**Edit screen**

| Action | Vita | Desktop |
|---|---|---|
| Pick a parameter | D-pad, or touch a tile | `,` `.` ↑ ↓, or click a tile |
| Change the value | L / R (hold to repeat), or drag sideways on a tile | ← / →, or drag |
| Hear the pad | ✕, or touch the waveform | Space, or click the waveform |
| Trim start / end | Drag the S / E handles (snaps to zero-crossings) | Same with the mouse |
| Back to pads | ○ or □, or tap ← PADS | Backspace or G |
| Delete the pad, or clear its whole bank | △ or tap DELETE, then ✕ (pad) / □ (bank) / ○ (cancel) | T, then Space / G / Backspace |

Deleting only empties pads: WAV files on the memory card are never touched, and sequence hits stay in place (they
play whatever you put on those pads next). A deleted WAV does not come back at the next start; rename the file to
load it again.

Parameters: tune (±24 semitones), volume, pan, attack, decay, release, play mode (one-shot, hold, loop),
reverse, filter (low-pass or high-pass) with cutoff and resonance, and choke group (1–8).

**Sequencer screen**

| Action | Vita | Desktop |
|---|---|---|
| Add / remove a hit | Tap a grid cell | Click a cell |
| Pick a pad row | D-pad Up / Down, or tap the row name (also plays it) | ↑ / ↓, or click |
| Hear the selected pad | ✕ | Space |
| Pick a setting tile | D-pad Left / Right, or tap it | `,` / `.` |
| Change the setting | L / R (hold to repeat), or drag sideways | ← / → |
| Tap tempo | Tap the BPM tile in rhythm | Click it in rhythm |
| Undo the last recording pass | △ | T |
| Clear the selected pad's hits | □ twice | G twice |
| Sequence 1–16, bar page, pads 1–8 / 9–16 | Arrow buttons on screen | Click them |
| Back to pads | ○, or tap PADS | Backspace, or click PADS |
| Next screen (SONG) | SELECT | Tab or M |

Recording: arm REC (○), press START. With count-in on you get one bar of clicks first. Hits are quantized to
the QUANTIZE setting as they are recorded, and keep layering every loop (overdub). Swing (50–75%) shifts the
off-beat 16ths when playing back. Hold and loop pads remember how long they were held.

**Song screen**

A song is a list of up to 64 steps. Each step plays one sequence 1–16 times, then moves on to the next step
exactly on the bar. The timeline under the steps shows the whole song to scale.

| Action | Vita | Desktop |
|---|---|---|
| Pick a step | D-pad Left / Right, tap a step, or tap it on the timeline | `,` / `.`, or click |
| Change the step's sequence | L / R (hold to repeat), or drag the SEQUENCE tile | ← / → |
| Change how many times it repeats | D-pad Up / Down, or drag the REPEATS tile | ↑ / ↓ |
| Insert a copy of the step after it | △ | T |
| Add a step at the end | Tap + ADD | Click + ADD |
| Delete the step | □ twice | G twice |
| Play the song from the selected step | ✕, or START | Space, or Enter |
| Loop the song on / off | Tap the LOOP SONG tile | Click it |
| Tap tempo | Tap the BPM tile in rhythm | Click it in rhythm |
| Back to pads | ○, or tap PADS | Backspace, or click PADS |
| Next screen (MIX) | SELECT | Tab or M |

All steps share one tempo. Recording only works in SEQ mode; build sequences there, then arrange them here.
Changes to a sequence or to the song are heard straight away, even while the song is playing.

**Mix screen**

One channel strip per pad (16 per bank) plus the master. Each strip has a level fader (−48 to +6 dB, the same
volume as on the EDIT screen), pan, a peak meter, and mute (M) and solo (S). Level and pan changes are heard on
notes that are already ringing, smoothed so they never click.

| Action | Vita | Desktop |
|---|---|---|
| Pick a strip (runs on into the next bank) | D-pad Left / Right, or touch a strip | `,` / `.`, or click |
| Switch bank | Tap A–D | Click A–D |
| Level | Drag the fader up / down, or D-pad Up / Down (hold to repeat) | Drag, or ↑ / ↓ |
| Pan | Drag sideways under the fader, or L / R | Drag, or ← / → |
| Back to 0 dB / centre | Double-tap the fader / pan | Double-click |
| Mute / solo | Tap M / S, or △ / □ | Click, or T / G |
| Hear the selected pad | ✕ | Space |
| Master level | Drag the master fader (all the way down = off) | Drag |
| Reset the CLIP light and peak | Tap CLIP | Click CLIP |
| Back to pads | ○, or tap PADS | Backspace, or click PADS |
| Next screen (PADS) | SELECT | Tab or M |

Mute and solo only silence the sequence and song: pads you hit live always play, so you can mute a part and play
it by hand. Faded strips are the ones the sequence will not play (muted, or not soloed while something is). CLIP
lights when the mix goes over full scale. The soft clipper keeps that from sounding harsh, but turning the master
down a few dB gives the cleanest result.

**Bounce (resample to a pad, or export a WAV file)**

Tap **BOUNCE** at the top of the SEQ, SONG or MIX screen. With **TO: PAD** it records what the app plays into a new
stereo sample, saves it as `resample/RS001.wav` (then RS002, …) and puts it on the first empty pad, starting with
the bank you are on. With **TO: WAV FILE** it writes `exports/SEQ01_001.wav` or `exports/SONG_001.wav` instead,
with no length limit. Mixer levels, mute, solo and the master all apply; the metronome is never recorded.

STEMS (WAV file only) writes one file per pad the sequence or song plays, e.g. `SEQ01_002_A01_KICK.wav`, each at
its mix level so they line up and add back up to the mix in any DAW. Muted pads are left out. Stems are not
normalized. Copy the files off the Vita with VitaShell.

| Source | What it does |
|---|---|
| SEQ | Renders the current sequence 1, 2 or 4 times (up to 8 for a file), much faster than real time. With LOOP on, it plays one pass first and keeps the pass after it, so notes ringing over the loop point are already at the start: the sample loops exactly like the sequencer does, and lands on the pad in LOOP mode. With LOOP off it starts cold and keeps the natural ring-out. |
| SONG | Renders the whole song once from step 1 (even with LOOP SONG on), plus its ring-out. |
| LIVE (pad only) | Records in real time while you play pads, the sequence, anything. A red bar shows the time; tap it or BOUNCE again to stop. Silence before the first sound and after the last is trimmed. Up to 60 seconds. |

| Action | Vita | Desktop |
|---|---|---|
| Pick a row / change it | D-pad Up / Down, then Left / Right or L / R, or tap | ↑ / ↓, then `,` `.` or ← → |
| Go | ✕, or tap the black button | Space |
| Cancel / close | ○, or tap outside the panel | Backspace |
| Chop the new sample (after it is done) | △, or tap CHOP IT | T |

Pad samples are limited to 60 seconds. NORMALIZE (on by default) brings the loudest peak to −0.3 dB; for a file
it renders twice, once to measure and once to write. While a sequence or song renders, the speakers go quiet and
playback stops; cancelling deletes any half-written file. On the desktop build the files go to
`~/2tuffchop/resample/` and `~/2tuffchop/exports/` (or `--resample <dir>` / `--exports <dir>`).

**Saving:** the project autosaves a moment after any change and on exit, to
`ux0:data/2tuffchop/projects/autosave.2tc` (desktop: `~/2tuffchop/projects/autosave.2tc`, or `--project <file>`).
It is a small text file that stores pad settings (including mute and solo), the 16 sequences, the song, the master
level and the paths of the WAV files used; built-in
kit sounds are regenerated on load. New WAV files dropped into the samples folder are added to the first empty pads at startup.

**Samples:** put `.wav` files in `ux0:data/2tuffchop/samples/` on the Vita (the folder is created on first launch),
or `~/2tuffchop/samples/` for the desktop build. They load onto the pads in name order (A01, A02, … up to D16). Files longer than 4 seconds start in HOLD mode
(they play only while the pad is held); shorter ones are one-shots. Switching screens or stopping playback cuts any
sound still ringing.
With no WAV files there, a built-in synthesized kit loads instead.

**Screenshot (desktop):** `tuffchop_desktop --screenshot out.bmp` renders a few frames, saves the screen and exits.
Add `--press R,PAD1,TRIANGLE` to run inputs first, one per frame (`CROSS CIRCLE TRIANGLE SQUARE L R UP DOWN LEFT
RIGHT SELECT START`, `PAD1`–`PAD16`, or `TAP:x:y` for a screen tap), e.g. to capture the chop screen.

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
| Project autosave | `ux0:data/2tuffchop/projects/autosave.2tc` |
| Resampled audio | `ux0:data/2tuffchop/resample/` |
| Exported WAV files | `ux0:data/2tuffchop/exports/` |
