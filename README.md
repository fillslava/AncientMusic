# Ancient Music

A playable model of six ancient places. The floor plan is the score: a playhead moves through the hall, and every pillar it touches rings. Height, shape and position of the stones become pitch, tone and rhythm, and you hear it all from the spot where you stand.

The desktop app (`temple_app.exe`) and an MCP server (`temple_mcp.exe`) are written in C++20 and work offline. An AI assistant connected through MCP can join the open app, change the music and play along.

Inspired by **Unfrozen Music | Sacred Geometry** (`@unfrozen-music`). The places are the 42-pillar **Chennakeshava Temple in Belur**, **Halebidu** with 125 pillars, **El Castillo** at Chichén Itzá, **Stonehenge**, the **Süleymaniye Mosque**, and the **Veerabhadra Temple in Lepakshi** with 781 pillars, one of which hangs from the ceiling.

## Download for Windows

1. Open [AncientMusic on GitHub](https://github.com/fillslava/AncientMusic) and go to [Releases](https://github.com/fillslava/AncientMusic/releases/latest). Download **AncientMusic-Windows-x64.zip** under Assets.
2. Choose **Extract All** to a writable folder. Keep the launcher, `build` and `data` together.
3. Double-click **Play AncientMusic.cmd**. The instrument opens at the centre of the hall. Use headphones at low volume. You can play offline without Python, Codex or a microphone.

Requires 64-bit Windows and OpenGL 3.3. If Windows reports missing VCRUNTIME or MSVCP files, install the [Microsoft Visual C++ x64 Redistributable](https://aka.ms/vs/17/release/vc_redist.x64.exe). The **Code → Download ZIP** option gives you the source for building below.

## Make something in one minute

1. Press **Surprise me**. You get a scale, instruments, a rhythm and a way to read the building.
2. Press **Change a bit** to vary two or three details. **Go back** returns to the setup before, also when an AI changed it.
3. Choose another reader under **Read the building**: **Radar** turns like a clock hand, **Ripple** opens like a drop in water, **Sweep** walks across the hall, **Rise** climbs all pillars together, and **Carving** climbs one pillar and plays its mouldings.
4. Walk with the **arrow keys**. What is near gets louder, and with **Around me** the pattern follows you.
5. Play along on the **Q–I** and **A–K** keys, or click pillars. Most pillars are stacks of blocks with notes of their own, so click low or high, or hold and slide. Press **L** to record what you play as a loop.
6. **Save idea** keeps the setup. **Make a 45 s sound file** writes a WAV to `renders`.

The [playing guide](docs/playing-guide.md) covers the pads, the step grid, the loop recorder, singing and each of the five places.

| Key | Action |
|---|---|
| Q–I, A–K | Play the pads. Shift plays softly. |
| Enter | Start or pause the readers, steps and loop |
| Space | Stop everything and switch the microphone off |
| L, Backspace | Record a loop layer, undo the last one |
| Arrow keys, right-drag | Walk, look around |
| M, F2, Home | Map, view from outside, back to the start |
| F1, F3 | Hide the panels, show or hide the Listen panel |

## Play with an AI

Register `temple_mcp.exe` once with your MCP client. For Codex, run this in the project folder:

```powershell
codex mcp add ancient-temple-synth -- "$PWD\build\temple_mcp.exe" --data-dir "$PWD\data" --renders-dir "$PWD\renders"
```

Other clients can use [mcp-config.example.json](mcp-config.example.json). Open the app, leave **Let an AI join** switched on, and ask for something:

> Look at what I am playing in the temple app. Keep my drum rows and add a slow ripple of glass notes in Bhairavi.

The link is a named pipe that accepts only programs running under your own Windows account on this computer. The server also works without the app and renders patches and scores to WAV files.

## What is inside

- **Five halls** with 42, 125, 13, 40 and 17 playable stones, a map view and first-person listening.
- **Three ways to play by themselves** on one clock: the readers, an eight-row step grid whose rows can have different lengths, and a layered loop recorder.
- **Nine instruments** per pillar: soapstone bell, bansuri flute, pipe organ, rubbed stone, carved-shape wave, breath drone, glass mallet, plucked string and temple drum.
- **Thirteen scales** with a movable home note, in equal temperament or whole-number ratios. *As built* keeps the pitches of the dataset. A4 runs from 392 to 466 Hz.
- **Spatial sound:** travel time and level per pillar, a simple head model, first echoes from walls, floor, ceiling and domes, and a 16-line late field tuned to each hall's decay time. Slowing the speed of sound turns distance into rhythm.
- **Pillars that answer:** a strike or a sung note makes stones of related pitch ring.
- **Things to watch:** each note name has its own color on the pillars, pads, map and spectrum. Sand settles into patterns on a vibrating plate, and the sound climbing the selected pillar is drawn as a moving picture.
- **21 MCP tools** for exploring halls, rendering patches and scores, measuring echoes and playing the open app.

## Build from source on Windows

Install Git, CMake 3.24 or newer, Ninja, and Visual Studio 2022 Build Tools with **Desktop development with C++**. In the **x64 Native Tools Command Prompt**, open the extracted source directory and run the commands below. The first configure downloads dependencies.

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
"Play AncientMusic.cmd"
```

## Run
- **App:** `.\build\temple_app.exe`
- **Tests:** `ctest --test-dir build --output-on-failure -j 4`, or directly `.\build\temple_tests.exe` and `python tests/test_mcp.py -v`
- **MCP server:** `.\build\temple_mcp.exe`

Useful options for the app:

| Option | Effect |
|---|---|
| `--preset halebidu` | Start in `belur`, `halebidu`, `el_castillo`, `stonehenge` or `suleymaniye` |
| `--patch 03-lotus-ripple` | Open a patch by file name or path |
| `--studio` | Start inside Belur with the sounds of River of Steps |
| `--map` | Start with the map |
| `--listener -8 -9 0 15` | Start at X and Z in metres, with yaw and tilt in degrees |
| `--size 1600 900`, `--ui-scale 1.5` | Window size and text size |
| `--smoke-test-frames 5 --smoke-png shot.png` | Draw without a window or sound and save a picture |

The model is an artistic interpretation of these spaces. Its pitches, reflections and resonance responses describe the software. They do not establish how the original buildings sounded.

## Research and data
- [docs/playing-guide.md](docs/playing-guide.md) — How to play, sing, record and work with an AI
- [docs/patch-format.md](docs/patch-format.md) — Every field of a saved idea
- [data/patches](data/patches) — Nine ready-made ideas
- [data/river-of-steps.json](data/river-of-steps.json) — The 100-second example piece
- [docs/research-report.md](docs/research-report.md) — Reverse-engineering of `@unfrozen-music` and DSP architecture blueprint
- [data/belur-42-pillars.json](data/belur-42-pillars.json) — Complete 42-pillar Belur dataset
- [data/temples.json](data/temples.json) — Public dimensions, stone absorption tables, and acoustic references for all featured temples
