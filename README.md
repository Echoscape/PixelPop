# Pixel Pop

**A hyperpop step-sequenced glitch multi-effect for Akai MPC standalone: 11 lanes × 64 steps and 10 glitch modules. It loads Glitch 2 banks.**

![Pixel Pop](images/steps_1_32.png)

## Download

Download **[`pixel-pop-1.0.0-mpc.zip`](https://github.com/Echoscape/PixelPop/raw/main/download/pixel-pop-1.0.0-mpc.zip)** (also in the [`download`](download/) folder). Unzip it and copy the
`ECHOSCAPE - VST - Pixel Pop` folder into **VST2 Plugins** on your MPC drive.

## Screenshots

**Presets and master**

![Presets and master](images/presets.png)

**Retrigger page**

![Retrigger page](images/rtrg.png)

**Gater with 16 gate steps**

![Gater with 16 gate steps](images/gate.png)

**Shuffler page**

![Shuffler page](images/shuf.png)

**Lofi page**

![Lofi page](images/lofi.png)

**Randomizer weights and chain order**

![Randomizer weights and chain order](images/random.png)

## Details

A hyperpop-styled, step-sequenced glitch multi-effect for the Akai MPC. It can load your
Glitch 2 preset banks (`.g2bnk` / `.g2prg`).

Pixel Pop is an original plugin written from scratch. It reads Glitch 2's preset files, but it
doesn't contain or convert any of Glitch 2's code or artwork.

## Install

1. MPC OS 3.10.1 or newer. On the MPC: **Preferences → Enhancements (Beta)** → turn on
   **Enable Enhancements** and **External Plugin Support**.
2. Unzip `pixel-pop-1.0.0-mpc.zip` and copy the folder `ECHOSCAPE - VST - Pixel Pop` into
   **VST2 Plugins** on your MPC drive.
3. To use your Glitch 2 presets, copy the `Glitch2_Presets` folder from the Glitch 2 download to the
   root of your MPC drive (or `<drive>/VST Sound Banks/Glitch2_Presets`, or the plugin's
   `Content/Glitch2_Presets` folder).
4. Load **Pixel Pop** as an insert effect.

On the **MPC Sample** it runs as a Knob FX (firmware v1.4.0+, turn on MIDI Config → Dev
Enhancements (Beta) → Custom Plug-In Support). Its three knobs are Mix, Swing and Volume.

## How it works

Eleven lanes of up to 64 steps (1–8 beats × 2–8 divisions per beat). While a lane's steps are lit,
its module is switched in:

| Lane | What it does |
| --- | --- |
| RND | Switches in a random module, picked by the Randomizer weights and the Seed |
| MOD | Ring modulator with a stereo sine carrier, envelope-to-pitch FM and an audible oscillator |
| TAPE | Tape stop / start (four play modes) |
| RTRG | Beat repeats that slide from a start speed to an end speed, with decay |
| REV | Ping-pong reverse loops between Point A and Point B |
| STRCH | Granular slow-down with jitter and grain-size modulation |
| LOFI | Bit depth and sample-rate crusher, signed or unsigned |
| DIST | Razor, Shape, Fold and Shift distortion with tone and wet/dry |
| GATE | 16-step trance gate |
| DLY | Tempo delay with slew, stereo spread, send, feedback and return |
| SHUF | Slices recent audio and replays slices out of order, repeated or reversed |

Each module also has its own filter (LP/HP/BP/BS), mix, pan and volume. You can change the
processing order on the RANDOM page.

- **Steps:** tap a pad to light it. Lit pads next to each other make one block. A pad with a white
  corner restarts the effect in the middle of a block, as an imported `*` does.
- **M / ?:** mute a lane, or roll a random pattern for that lane.
- **Dice:** Random Scene (pattern, module settings and seed), Random Pattern, Mutate (small nudges)
  and Clear.
- **Trigger:**
  - **Host:** runs while the MPC plays.
  - **Gate / Latch:** starts on an incoming MIDI note.
  - **Free (default):** always runs at the MPC's tempo.

## Pages

- F1 **STEPS 1–32 / 33–64:** the pattern, preset browser, timing, dice and output.
- F2 **MOD · TAPE · RTRG · REV · STRCH**, F3 **LOFI · DIST · GATE · DLY · SHUF:** one page per module,
  with its knobs and its own step lane.
- F4 **PRESETS:** large library browser and master section. **RANDOM:** randomizer weights, seed and
  chain order.

## Glitch 2 banks

Each program's active scene loads: the sequencer pattern, beats and divisions, loop, trigger mode,
master mix/pan/volume, soft clip, processing order, the seed, the gater steps, and every module's
settings. Older banks without the Modulator or Shuffler also load. Notes:

- Glitch 2 programs can hold several scenes switched by MIDI notes. Pixel Pop loads one scene: the
  one that was active.
- Glitch 2's DSP is not public, so Pixel Pop's modules are its own versions. The rhythms and
  settings carry over, but the sound will differ somewhat.
- Time knobs follow the bank format: a higher value means a shorter time. They were calibrated
  against presets with note values in their names, such as "Reverser 1/16" and
  "Retrigger 1/4 - 1/256 @ 1/1".

## Source

- `src/pp_params.h`: parameter layout and value curves
- `src/pp_engine.h`: sequencer and the ten modules
- `src/pp_g2.h`: `.g2bnk` / `.g2prg` reader and library scanner
- `src/PixelPop.cpp`: plugin, dice actions, factory programs
- `tools/make_skin.py`: generates the skin. `tools/preview.py` renders mock-ups.
- `tools/render.cpp`: desktop harness that runs a drum loop through programs or banks.


## Requirements

- MPC OS 3.10.1 or newer.
- On the MPC, go to **Preferences → Enhancements (Beta)** and turn on **Enable Enhancements** and
  **External Plugin Support**.
- On the **MPC Sample**, it runs as a Knob FX: firmware v1.4.0+, then **MIDI Config → Dev
  Enhancements (Beta) → Custom Plug-In Support**.

## Building from source

These are plugins for Akai's MPC plugin builder SDK.

1. Copy this repository's contents into `plugins/Pixel Pop/` inside the SDK.
2. Build with `python3 tools/build.py "plugins/Pixel Pop"`.
3. Package with `python3 tools/package.py "plugins/Pixel Pop"`.

The skin is generated by `tools/make_skin.py`, and `tools/preview.py` renders the mock-ups in
`images/`.

## About

Made by **ECHOSCAPE**: [thumpermusic.us](https://www.thumpermusic.us/)

Glitch 2 is by Illformed (Kieran Foster, 1979–2026), and Akai and MPC are trademarks of inMusic Brands. Pixel Pop is an independent, from-scratch plugin that reads Glitch 2 preset files. It contains none of Glitch 2's code, artwork or presets, and it isn't affiliated with or endorsed by Illformed or inMusic.

## Support ECHOSCAPE

If you enjoy this, you can support ECHOSCAPE and find more music and plugins here:

- **Bandcamp:** [thumper1.bandcamp.com](https://thumper1.bandcamp.com/)
- **Ko-fi:** [ko-fi.com/jamiestarrmusic](https://ko-fi.com/jamiestarrmusic)
