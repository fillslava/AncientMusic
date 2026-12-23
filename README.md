# Ancient Temple 3D Acoustic Synthesizer & MCP Server

Offline, hardware-efficient **C++20** desktop instrument (`temple_app.exe`) and headless **Model Context Protocol (MCP)** server (`temple_mcp.exe`) that simulates 3D sound propagation, sympathetic vocal resonance, swappable pillar instruments, **432 Hz vs 440 Hz** tuning experiments, and live vertical sound-wave visualization inside ancient stone temples.

Inspired by **Unfrozen Music | Sacred Geometry** (`@unfrozen-music`), especially the 42-pillar **Chennakeshava Temple in Belur (1117 CE)**, with additional architectural/acoustic presets for **Halebidu (125 pillars)**, **El Castillo (Chichén Itzá Bragg chirp)**, **Stonehenge (0.64 s open-air ring)**, and **Süleymaniye Mosque (Helmholtz clay-jar dome)**.

## Key Features
- **3D Temple Sound Propagation:** Real-time distance delay ($c = 343\text{ m/s}$), ITD/ILD binaural head-shadow panning, 1st-order image-source early reflections, central lotus dome focus, and 8×8 Hadamard FDN stone reverb calibrated to octave-band stone absorption ($\alpha$).
- **Center of the 4 Pillars:** Default main listener position sits at `(0, 1.6, 0)` directly between Belur's 4 central dome pillars (Ring 4), with click-to-move 3D navigation anywhere in the hall.
- **Live Microphone Singing & Sympathetic Resonance:** Duplex WASAPI mic input with real-time YIN pitch detection; singing within ±30 cents (configurable) of any pillar's tuned fundamental or harmonic excites that stone pillar while your voice reverberates inside the 3D hall.
- **6 Swappable Pillar Instrument Models:** `ModalBell` (Bronze ↔ Soapstone morph), `BansuriFlute` (+2 octaves default), `PipeOrgan` (42-pipe temple organ, tallest 2.5 m), `RubbedStone` (64-groove friction), `ProfileWavetable` (pillar silhouette = 1 waveform cycle), and `BreathDrone` (10.5 s breathing LFO).
- **432 Hz Tuning Lab:** Instant `440 Hz` / `432 Hz` switching, continuous reference slider, Indian *Swara* readout (`Sa = A`), and automated A/B comparison.
- **Vertical Sound Wave Visualization:** Every 3D pillar renders live vertical traveling/standing-wave signal strength along its 64 height tiers, paired with expanding 3D acoustic wavefront rings and a 2D Time × Height wave heatmap inspector.
- **Headless MCP Server (`temple_mcp.exe`):** JSON-RPC 2.0 over stdio exposing 11 tools so AI agents (such as Astra 6.3 via Codex CLI) can run controlled acoustic experiments, render offline WAVs, compute RT60/EDT/C80 impulse responses, and export PNG acoustic maps.

## Build (Windows MSVC x64 + CMake + Ninja)

```powershell
cmd /c "call `"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat`" && cd /d e:\AI\AncientMusic && cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build"
```

## Run
- **Interactive 3D App:** `.\build\temple_app.exe` (or `.\build\temple_app.exe --smoke-test-frames 5` for headless GPU verification)
- **Automated Tests:** `.\build\temple_tests.exe`
- **MCP Server:** `.\build\temple_mcp.exe` (see `mcp-config.example.json` for Codex CLI / MCP client registration)

## Research & Data
- [docs/research-report.md](docs/research-report.md) — Reverse-engineering of `@unfrozen-music` and DSP architecture blueprint
- [data/belur-42-pillars.json](data/belur-42-pillars.json) — Complete 42-pillar Belur dataset
- [data/temples.json](data/temples.json) — Public dimensions, stone absorption tables, and acoustic references for all featured temples
