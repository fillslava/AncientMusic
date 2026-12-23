# Ancient Temple 3D Acoustic Synthesizer & MCP Server

Offline, hardware-efficient **C++20** desktop instrument (`temple_app.exe`) and headless **Model Context Protocol (MCP)** server (`temple_mcp.exe`) that simulates 3D sound propagation, sympathetic vocal resonance, swappable pillar instruments, **432 Hz vs 440 Hz** tuning experiments, and live vertical sound-wave visualization inside ancient stone temples.

Inspired by **Unfrozen Music | Sacred Geometry** (`@unfrozen-music`), especially the 42-pillar **Chennakeshava Temple in Belur (1117 CE)**, with additional architectural/acoustic presets for **Halebidu (125 pillars)**, **El Castillo (Chichén Itzá Bragg chirp)**, **Stonehenge (0.64 s open-air ring)**, and **Süleymaniye Mosque (Helmholtz clay-jar dome)**.

## Download for Windows

1. Open [AncientMusic on GitHub](https://github.com/fillslava/AncientMusic) and go to [Releases](https://github.com/fillslava/AncientMusic/releases/latest). Download **AncientMusic-Windows-x64.zip** under Assets.
2. Choose **Extract All** to a writable folder. Keep the launcher, `build` and `data` together.
3. Double-click **Play AncientMusic.cmd**. The instrument opens at the centre of the hall. Use headphones at low volume. You can play offline without Python, Codex or a microphone.

Requires 64-bit Windows and OpenGL 3.3. If Windows reports missing VCRUNTIME or MSVCP files, install the [Microsoft Visual C++ x64 Redistributable](https://aka.ms/vs/17/release/vc_redist.x64.exe). The **Code → Download ZIP** option gives you the source for building below.

## Walk, listen and sing

Use **arrow keys** to move. **Right-drag** to turn in first person. **F2** switches to an orbit view where you can **Shift-click** a floor position. **Home** returns you to the centre and **F1** hides the side panels. Toggle **Room reflections** to compare direct sound with the room. Adjust **Early echoes**, **Temple Reverb Wet** and **Stone RT60 Scale** for the reflected level, late level and decay.

Under **Sing in the hall**, enable **Live mic** after plugging in headphones. Sing a short note and pause. **Voice Temple Reverb Mix** at 1 lets you hear the reflected voice alone when pillar excitation is off. Press **Space** to mute the mic and silence all voices. [Learn the keyboard and record a take](docs/playing-guide.md).

## Explore the other four sites

Choose **Temple** in the left panel. Press **M** for a full map. Hover over a marker to see its ID and pitch, click to strike it, or **Shift-click** a clear spot to move. Press **M** again to listen from there. **Prev** and **Next** switch banks of 16 keys.

Halebidu has **125 individually playable columns** across the connected halls and two Nandi pavilions. Try **South hall** and play **Q W**, then switch to **North hall** and play **E R**. The first four columns share a pitch. Listen for changes in distance and direction.

[Explore the four layouts and their sources](docs/playing-guide.md#four-more-places-to-play). To launch directly in a particular room, run `build\temple_app.exe --preset halebidu`. The other preset names are `el_castillo`, `stonehenge`, `suleymaniye` and `belur`. Append `--map` for the plan or `--listener -8 -9 0 15` for a starting X, Z, yaw and tilt in metres and degrees.

## Play River of Steps

Double-click **Play AncientMusic.cmd** in the project folder. This opens Belur with the example sounds loaded and the microphone off. Choose **Play River of Steps** to hear the 100-second piece, **Play along** to take the flute part, or **Record take** to capture your own performance. Press **Space** to silence the hall.

Try tapping **D** then **F** on headphones. Both play A4 from different sides of the room. Follow with **G H**, then answer on **W E R**.

- [Five-minute playing guide and MCP examples](docs/playing-guide.md)
- [Editable score](data/river-of-steps.json)
- Run `python tools/render_score.py` to recreate the stereo WAV. Add `--no-flute` for the backing track. No Python packages are needed.

## Key Features
- **3D Temple Sound Propagation:** Real-time distance delay ($c = 343\text{ m/s}$), ITD/ILD binaural head-shadow panning, 1st-order image-source early reflections, central lotus dome focus, and 8×8 Hadamard FDN stone reverb calibrated to octave-band stone absorption ($\alpha$).
- **Center of the 4 Pillars:** Default main listener position sits at `(0, 1.6, 0)` directly between Belur's 4 central dome pillars (Ring 4), with click-to-move 3D navigation anywhere in the hall.
- **Live Microphone Singing & Sympathetic Resonance:** Duplex WASAPI mic input with real-time YIN pitch detection; singing within ±30 cents (configurable) of any pillar's tuned fundamental or harmonic excites that stone pillar while your voice reverberates inside the 3D hall.
- **7 Swappable Pillar Instrument Models:** `GlassMallet` (two octaves up, velocity-sensitive partials), `ModalBell` (Bronze ↔ Soapstone morph), `BansuriFlute` (+2 octaves default), `PipeOrgan` (42-pipe temple organ, tallest 2.5 m), `RubbedStone` (64-groove friction), `ProfileWavetable` (pillar silhouette = 1 waveform cycle), and `BreathDrone` (10.5 s breathing LFO).
- **432 Hz Tuning Lab:** Instant `440 Hz` / `432 Hz` switching, continuous reference slider, Indian *Swara* readout (`Sa = A`), and automated A/B comparison.
- **Vertical Sound Wave Visualization:** Every 3D pillar renders live vertical traveling/standing-wave signal strength along its 64 height tiers, paired with expanding 3D acoustic wavefront rings and a 2D Time × Height wave heatmap inspector.
- **Headless MCP Server (`temple_mcp.exe`):** JSON-RPC 2.0 over stdio exposing 13 tools, including `set_room_acoustics` and `render_score`, so MCP clients can run controlled acoustic experiments, render offline WAVs, compute RT60/EDT/C80 impulse responses, and export PNG acoustic maps.

## Build from source on Windows

Install Git, CMake 3.24 or newer, Ninja, and Visual Studio 2022 Build Tools with **Desktop development with C++**. In the **x64 Native Tools Command Prompt**, open the extracted source directory and run the commands below. The first configure downloads dependencies.

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
"Play AncientMusic.cmd"
```

## Run
- **Interactive 3D App:** `.\build\temple_app.exe` (or `.\build\temple_app.exe --smoke-test-frames 5` for headless GPU verification)
- **Automated Tests:** `.\build\temple_tests.exe` and `python tests/test_mcp.py -v`
- **MCP Server:** `.\build\temple_mcp.exe` (see `mcp-config.example.json` for Codex CLI / MCP client registration)

The model is an artistic interpretation of these spaces. Its pitches, reflections and resonance responses describe the software. They do not establish how the original buildings sounded.

## Research & Data
- [docs/research-report.md](docs/research-report.md) — Reverse-engineering of `@unfrozen-music` and DSP architecture blueprint
- [data/belur-42-pillars.json](data/belur-42-pillars.json) — Complete 42-pillar Belur dataset
- [data/temples.json](data/temples.json) — Public dimensions, stone absorption tables, and acoustic references for all featured temples
