# Unfrozen Music (`b9oUbD2plA4`) — Technical Research Report & Digital Instrument Blueprint

> **Target Video:** [3 Hours of Bells from 42 Temple Pillars | Meditation, Deep Relaxation & Sleep](https://www.youtube.com/watch?v=b9oUbD2plA4)  
> **Channel:** **Unfrozen Music | Sacred Geometry** (`@unfrozen-music`, [unfrozenmusic.com](https://unfrozenmusic.com))  
> **Structured Datasets Generated:** [data/temples.json](file:///e:/AI/AncientMusic/data/temples.json) · [data/belur-42-pillars.json](file:///e:/AI/AncientMusic/data/belur-42-pillars.json)

---

## 1. How the Project (`b9oUbD2plA4`) Was Built

Unfrozen Music is **not** recording live ringing stone or real room impulse responses inside Belur. As the creator transparently discloses in the video descriptions:

> *"What is real and what is not: the shapes are measured; the arrangement is ours; the sound is synthesized (the stone does not ring like this); the hall's acoustics are simulated, not recorded; the sand figures are calculated. No music was composed."*

No source code or proprietary math formulas are published on `unfrozenmusic.com` (they also sell an iOS app, *Unfrozen: Rose Window Sounds*, and custom geometry-to-sound commissions). However, across `b9oUbD2plA4`, its companion breakdowns (`GikHozr9iW4`, `wiWXbNTD-w4`), and the Halebidu 125-pillar breakdown (`-ExnQ8eZ1hg`), the **exact engineering pipeline** is clearly revealed:

```
Architectural Drawings / Photos (INTACH / UNESCO / Historical Sections)
        │
        ▼
[1. 2D/3D Geometric Measurement]
  • Trace floor plan + vertical elevation profiles of each pillar (floor → ceiling)
  • Group widths within ±2.5% tolerance into discrete size classes
  • Ignore fine sculptural carvings (macro geometric moldings & cross-sections only)
        │
        ▼
[2. Geometry-to-Music Mapping ("Measured, Not Composed")]
  • Vertical Height (z)   ──▶ Time (playhead sweeps floor→ceiling or ceiling→floor)
  • Molding Tier (z_i)    ──▶ Discrete strike event
  • Tier Width / Radius   ──▶ Pitch (f ∝ 1 / width: wide = low, narrow = high) & Volume
  • Widest Shaft Tier     ──▶ Pillar's "Main Tone" (fundamental identity)
  • Rhythm / Tempo        ──▶ Natya Shastra tala: 8 matras (~1 sec/matra = 8s cycle)
        │
        ▼
[3. Sound Synthesis Layer]
  • Struck Modal Bell Synthesizer (primary voice)
  • Held Soft Fundamental Drone with 10.5s breathing LFO envelope
  • Alternative test modes: Wavetable profile scan, Phonograph spin, Rubbed friction,
    Sympathetic vocal resonator (±30 cents), Flute/Organ resynthesis, Gamelan layering
        │
        ▼
[4. Simulated Spatial Hall Acoustics]
  • Plan + section geometry (walls, floor, ceiling, central dome)
  • Early reflections + 2–3 s stone reverberation tail + low hall resonances
  • Listener path walks clockwise ring-by-ring (East door → walls → aisles → dome)
        │
        ▼
[5. Visual Simulation]
  • Calculated Chladni plate sand figures (2D circular/square plate eigenmodes)
  • Breathing halo synchronized to the 10.5 s drone cycle
```

### Key Quantitative Rules Extracted from the Creator's Videos
1. **Inverse Linear Width-to-Pitch Law ($f \propto 1/w$):**
   - Verified across Halebidu (`-ExnQ8eZ1hg`): a ~7–8% thinner measurement of the turned Nandi pavilion pillar shifted its pitch from `E4` (~330 Hz) to `F4` (`357 Hz`), and the bench pillars (~3/4 width) landed at `A♯4` (`478 Hz`, ratio $478/357 = 1.339 \approx 4/3$).
   - **Main Tone Definition:** *"The widest tier of the shaft"* (*le plus grand niveau du fût*).
   - **Grouping Tolerance:** Pillars within **±2.5%** width are merged into the same pitch/voice class (Halebidu's 125 free-standing pillars collapse into **24 voices**).
2. **Belur's 42-Pillar Harmonic Fingerprint (`b9oUbD2plA4` & `wiWXbNTD-w4`):**
   - Full 42-pillar catalog extracted to [data/belur-42-pillars.json](file:///e:/AI/AncientMusic/data/belur-42-pillars.json).
   - **Mean Main Tone:** `123.3 Hz` (`B2`).
   - **Narasimha Pillar:** `75.9 Hz` (`D♯2`).
   - **Dominant Pitch Classes:** `A` (7 pillars, including 3 of 4 central dome pillars) and `C♯` (7 pillars).
   - **Absent Pitch Classes:** Zero `E` pillars and zero `F` pillars — mapped to Indian *swaras* with `Sa = A`, every *swara* is present **except *Pa* (`E`) and *komal dha* (`F`)**.
3. **Six Expressive Playing Modes Demonstrated on `@unfrozen-music`:**
   - **Vertical Sweep (Bell Arpeggio):** Playhead moves floor→ceiling or ceiling→floor across an 8-beat *matra* cycle.
   - **Profile-as-Wavetable:** Trace up the left silhouette of a pillar and down the right silhouette to form one single-cycle waveform, played back at the pillar's main frequency (e.g., Narasimha at `75.9 Hz`, Halebidu Srikara at `355 Hz`).
   - **Phonograph / Record Spin:** Repeatedly scan a carved pillar profile while accelerating rotational speed until discrete clicks fuse into a continuous pitch (`C4 ≈ 256 Hz` in Halebidu Short `G6fFYp0tOMI`).
   - **Sympathetic Resonance Filter:** Feed an external voice (e.g. `AUM` drone at `130 Hz`) or solo instrument (e.g. Sila Eser's viola concerto tuned to Süleymaniye's `783 Hz` dome); a stone element resonates *only* when input energy falls within **±30 cents** of its main tone.
   - **Gamelan Polyrhythmic Layering (Kotekan-style):** Stratify pillars into pitch registers where lower pillars strike every 8 beats, mid every 4 or 2 beats, high every beat, and highest twice per beat.
   - **Spatial Wavefront Propagation:** Strike all pillars simultaneously, or stagger outward from the central dome (`0 s`, `0.03 s`, `0.1 s`, `0.3 s` ring delays).

---

## 2. Public Data Catalog of Temples Featured on `@unfrozen-music`

All 61 channel videos (20 long-form + 41 Shorts) were surveyed. Below are the core ancient temples, monuments, and domes with their public dimensions, acoustic characteristics, and open data sources (structured in [data/temples.json](file:///e:/AI/AncientMusic/data/temples.json)):

| Temple / Site | Era & Material | Key Public Dimensions | Acoustic / Sonification Data | Open / Public Data Sources |
| :--- | :--- | :--- | :--- | :--- |
| **Chennakeshava Temple, Belur** (India) | 1117 CE · Polished chloritic schist (soapstone) | 54.2 × 47.5 m footprint; 42 free-standing *navaranga* pillars; central dome Ø 3.0 m × 1.8 m deep | Mean tone `123.3 Hz` (B2); Narasimha `75.9 Hz`; simulated RT60 `2–3 s`; 10.5 s breath halo | [UNESCO #1670 Dossier (INTACH 2020)](https://whc.unesco.org/en/list/1670/documents/); Narasimhachar (1919); Rice (1902) |
| **Hoysaleswara Temple, Halebidu** (India) | c. 1121–1160 CE · Chloritic schist | Twin shrine (*dvikuta*); height 11.1 m; pillars ~4.9 m tall; **125 free-standing pillars** (5 types → 24 width voices) | Srikara `355 Hz` (F4); Turned `357 Hz` (F4); Bench `478 Hz` (A♯4, 29 pillars); range `E4–G♯5` | [UNESCO #1670 Dossier (INTACH 2020)](https://whc.unesco.org/en/list/1670/documents/); Rijksmuseum ~1870 photos (CC0) |
| **El Castillo, Chichén Itzá** (Mexico) | c. 800–1200 CE · Limestone | Base 55.3 m; height 24 m (+6 m temple); 4 × 91 + 1 = 365 steps; riser `0.264 m`, tread `0.262 m` | **Real physical chirp echo** via Bragg diffraction: downward pitch glide `~796 → 471 Hz` over `177 ms` (quetzal call) | Declercq et al., *JASA* 116 (2004) (`10.1121/1.1764833`); Lubman (1998); Frühholz et al. (2024) |
| **Borobudur** (Java, Indonesia) | c. 780–840 CE · Andesite | Base 123 × 123 m; height 35 m (orig. 42 m); 6 square + 3 circular tiers; **72 + 1 = 73 stupas** (`32, 24, 16 + 1`) | Deepest tone `132 Hz` (C3), played ground-up | [UNESCO #592](https://whc.unesco.org/en/list/592/); Wilsen & Mieling (1873) drawings (Tropenmuseum); RRD Borobudur 3D Dataset |
| **Kailasa Temple (Cave 16), Ellora** (India) | c. 756–773 CE · Monolithic basalt | Courtyard 82 × 46 m; peak height 32.6 m; ~200,000 t excavated top-down | Deepest tone `185 Hz` (F♯3), played top-down; cliff-wall canyon reflections + rock-cut hall | [UNESCO #243](https://whc.unesco.org/en/list/243/); Havell (1915) elevation; *Popular Science Monthly* (1892) plan |
| **Stonehenge** (UK) | c. 3000–2000 BCE · Sarsen silcrete | Sarsen ring Ø ~30 m; 157 stones (2200 BCE model) vs 34 surviving / 75 great stones | **Measured real scale-model RT60 ≈ 0.64 s** mid-freq across 61 positions | Cox, Fazenda & Greaney (2020) **Open Impulse Responses** on Salford Figshare (`10.1016/j.jas.2020.105218`) |
| **Temple of Hathor & Dendera Zodiac** (Egypt) | c. 54 BCE – 50 CE · Sandstone | Hypostyle hall 43 m long × 27 m high, 24 columns (17 m tall); Zodiac slab 2.55 × 2.53 m (disc Ø 2.50 m) | 4 women, 4 falcon pairs, 12 zodiac signs, 36 decans mapped radially; diffuse 24-column acoustic forest | *Description de l'Égypte* (1809–1822) plates (PD); Louvre Inv. D 38 / E 13482 |
| **Sheikh Lotfollah Mosque, Isfahan** (Iran) | 1603–1619 CE · Glazed brick & tile | Single-shell dome: outer Ø ~22 m, height ~32 m; concentric rings of **32 shrinking lozenges** | Estimated RT60 `1.5–2.5 s` with central dome focal reflection; paired with santur / ney / oud | [UNESCO #115](https://whc.unesco.org/en/list/115/); Wikimedia straight-on dome imagery (CC BY-SA) |
| **Süleymaniye Mosque, Istanbul** (Turkey) | 1550–1557 CE · Masonry + Horasan plaster + clay jars | Hall 59 × 58 m; dome Ø 26.5 m, height 53 m, volume ~95,000 m³; **224 Helmholtz clay jars (*sebu*)** | **Measured RT60:** `15–20 s` empty (125 Hz), `4–5 s` occupied; clay jars damp `63–250 Hz`; video dome = 13 tones, lowest `783 Hz` (G5) | CAHRISMA project; Sü Gül, Çalışkan & Tavukçuoğlu (METU / *JASA* / *Megaron*) |
| **Aztec Sun Stone** (Mexico) | c. 1502–1521 CE · Olivine basalt | Ø 3.58 m, thickness 0.98 m, ~24.5 tonnes; 20 day signs × 13 = 260-day *tonalpohualli* | 13 × 20 interlocking cyclic clock; 73 × 260 = 52 × 365 | Wikimedia orthographic plates (CC BY-SA); Humboldt (1810) Dresden Codex (PD) |
| **Rosslyn Chapel (Apprentice Pillar)** (Scotland) | 1446–1484 CE · Sandstone | Chapel 21 × 13 m; pillar 2.4 m tall; 8 base dragons + 4 helical vines | Main tone `286 Hz` (D4); helical music-box readout | Andrew Kerr (1877) section; Cornell Univ. ~1865 archive photo |
| **Gothic Rose Windows & Cathedrals** (Europe) | 12th–15th c. · Limestone & stained glass | Notre-Dame, Chartres, Strasbourg, Stephansdom, Durham, Canterbury, St Paul's, Funchal (`C♯5 / 569 Hz`) | Concentric ring + radial ray ratios → bell/organ partials | **[OpenAIR IR Library (Univ. of York)](https://webfiles.york.ac.uk/OPENAIR/IRs/)** — real B-format & stereo IRs for York Minster, St Paul's, Durham, Maes Howe, Newgrange |

---

## 3. Blueprint: Building Your Ancient Temple Digital Musical Instrument

To build an instrument that **both emulates Unfrozen Music's expressive sound AND goes further with real archaeoacoustic physics**, structure it as a **4-stage modular DSP + Geometry engine** (ideal stacks: **Web Audio API + AudioWorklet + Three.js/Canvas** for instant cross-platform browser playability, or **JUCE (C++) / Rust (`nih-plug`)** for a VST3/AU plugin).

### Stage 1: Architectural Geometry Engine (Preset & Custom Importer)
- **Temple Preset Loader:** Reads [data/temples.json](file:///e:/AI/AncientMusic/data/temples.json) and [data/belur-42-pillars.json](file:///e:/AI/AncientMusic/data/belur-42-pillars.json).
- **2D Profile / SVG / Image Importer:** Allows dropping any pillar elevation silhouette, floor plan, or rose window photo:
  - Extracts radial widths $w(z)$ along vertical slices $z \in [0, H]$ (for pillars/monoliths) or polar energy $r(\theta)$ along concentric rings (for domes/rosettes).
  - Computes fundamental frequency via selectable physical scaling laws:
    - *Unfrozen Inverse-Width Law:* $f_i = K / w_i$ (user-tunable register constant $K$, default normalized to architectural air wavelength $c / (2 w_i)$ or octave-transposed).
    - *Stone Elastic Mode Law:* $f_n \propto \frac{v_{\text{stone}}}{L} \cdot \beta_n$ (using actual rock P-wave speed $v_s$: soapstone ~4500 m/s, basalt ~5500 m/s, sandstone ~3000 m/s).

### Stage 2: Multi-Mode Sound Generator (6 Playable Voices)
1. **Modal Temple Bell / Stone Resonator (Primary):**
   - Bank of 8–16 damped second-order resonant bandpass filters (biquads or complex-phasor oscillators) excited by a short filtered noise/mallet impulse.
   - **Geometry-driven inharmonicity:** Cross-section fold symmetry $N$ (4 = square, 8 = octagon, 16 = star, 64 = fluted star) modulates modal frequency ratios and brightness:
     - Higher flute count ($N = 64$) adds shimmering upper modal clusters and tighter beating pairs (split degenerate modes from slight carving asymmetry).
     - Classic bell ratios `[0.5, 1.0, 1.183, 1.506, 2.0, 2.514, 2.662, 3.011]` blend continuously toward stone bar/cylinder ratios `[1.0, 2.756, 5.404, 8.933]` via a **"Bronze ↔ Stone"** morph knob.
2. **Held Breath Drone:**
   - Soft additive fundamental + subtle octave/fifth partials under each active pillar, modulated by a slow sinusoidal **breath LFO** (default period `10.5 s` as in `b9oUbD2plA4`, user-adjustable).
3. **Profile Wavetable Oscillator:**
   - Converts any pillar's left+right silhouette $w(z)$ directly into a band-limited single-cycle wavetable (via FFT/IFFT with Nyquist truncation), pitched to the pillar's main tone (emulating `wiWXbNTD-w4` & `-ExnQ8eZ1hg` Ch. 21).
4. **Sympathetic Temple Resonator (Live Audio / MIDI Input Mode):**
   - Takes microphone input (singing/chanting) or an incoming instrument track, runs real-time pitch/FFT tracking, and excites every pillar whose resonant frequency falls within a configurable **detune tolerance** (default **±30 cents**).
5. **El Castillo Bragg-Diffraction Chirp Engine:**
   - Explicit 91-tap geometric delay line where tap $k \in [0..90]$ has delay $\tau_k = \frac{2}{c}\sqrt{(d_0 + k \cdot \Delta x)^2 + (h_0 + k \cdot \Delta y)^2}$ (with $\Delta x = 0.262\text{ m}, \Delta y = 0.264\text{ m}$), producing the authentic downward quetzal frequency chirp (`796 → 471 Hz`) for *any* played percussive note or clap!
6. **Temporal / Sequencer Modes:**
   - **Pilgrim Walk:** Automates listener $(x, y)$ position clockwise through rings (e.g., Belur Rings 1→4) with configurable dwell time.
   - **Natya Shastra Tala / Polyrhythm Clock:** 8-matra vertical pillar scan, Halebidu Gamelan register stratification (`8 / 4 / 2 / 1 / 0.5` beats), or Mesoamerican `13 × 20` *tonalpohualli* sequencer.

### Stage 3: Spatial Temple Acoustics & Material Reverb Engine
- **Early Reflections (Image-Source Method):** Computed dynamically from each temple's floor plan dimensions $(L, W, H)$ and listener coordinates $(x, y, z)$, plus a dedicated **Dome Focal Delay** for domed spaces (Belur central dome, Sheikh Lotfollah, Süleymaniye).
- **Late Reverberation (Feedback Delay Network — 8×8 or 16×16 Hadamard FDN):**
  - Per-band damping filters calibrated directly to the stone octave-band absorption coefficients $\alpha(f)$ in [data/temples.json](file:///e:/AI/AncientMusic/data/temples.json) (`125 Hz – 4 kHz`).
  - **Süleymaniye Helmholtz Bank Mode:** Inserts narrow-band notch/resonator dampers tuned across `63–250 Hz` to emulate Sinan's 224 embedded clay *sebu* jars.
- **Hybrid Convolution Slot:** Supports loading real open-access WAV impulse responses (e.g., **Stonehenge Figshare IRs** and **University of York OpenAIR** cathedrals/megaliths) blended with the parametric FDN.

### Stage 4: Interactive Visual Layer
- **Interactive Floor Plan:** Click or MIDI-map individual pillars (e.g., all 42 Belur pillars arranged in their 4 concentric rings) and drag the listener icon through the hall to hear real-time spatial panning and distance cues.
- **Real-Time Chladni Sand Simulator:** GPU fragment shader evaluating circular plate Bessel modes $J_m(k_{mn} r) \cos(m\theta)$ or square plate standing waves $\cos(n\pi x)\cos(m\pi y) - \cos(m\pi x)\cos(n\pi y)$ driven live by the instrument's active spectral peaks.

---

## 4. Recommended Next Build Steps
1. **Prototype MVP in Web Audio + Canvas (Zero Install, Runs Locally in Browser):**
   - Load `belur-42-pillars.json` and `temples.json`.
   - Implement the Modal Bell/Stone AudioWorklet + Breath Drone + 8-channel Stone FDN Reverb + El Castillo 91-step Bragg Chirp delay + interactive 42-pillar Belur floorplan + Chladni visualizer + MIDI keyboard support.
2. **Download Real Public Reference Assets (Optional Enrichment):**
   - Download the **UNESCO #1670 nomination dossier PDF** (INTACH Belur & Halebidu floor plans/elevations) to trace exact $w(z)$ vertical molding arrays for every pillar.
   - Download **OpenAIR** cathedral/monument IRs and **Salford Figshare Stonehenge IRs** for authentic convolution presets.
3. **Upgrade to Native Plugin (Optional):**
   - Port the DSP core to **C++ (JUCE)** or **Rust (`nih-plug`)** to use as a VST3/AU instrument inside Ableton, Logic, Reaper, or FL Studio.
