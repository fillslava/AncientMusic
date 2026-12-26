# Patch format

A patch is one JSON file that holds a complete musical idea: the hall, where you stand, the tuning, the instruments and everything that plays. The app saves and loads patches, and MCP clients send them to the app or to the renderer.

Fifteen ready-made patches are in [data/patches](../data/patches). **Save idea** in the app writes yours to `my-patches`. Both folders appear in the same menu.

```json
{
  "patch": 1,
  "name": "My clock",
  "note": "This line appears in the app when the patch opens.",
  "temple": "belur",
  "tuning": {"scale": "malkauns", "root": "A"},
  "instruments": {"all": "modal_bell", "plucked_string": ["ring 2"], "glass_mallet": [39, 41]},
  "tempo": {"bpm": 66},
  "reader": {"mode": "radar", "beats": 32, "arms": 2, "snap": 2},
  "drone": {"on": true, "level": 0.35},
  "play": true
}
```

## How fields combine

Every section and every field is optional. What a missing field means depends on how the patch arrives:

- **Opening a patch** in the app, `render_patch`, and `live_apply_patch` with `"fresh": true` or a ready-made `name` start from a fresh hall. Missing fields take their defaults.
- **`live_apply_patch`** with a `patch` alone merges it into the current setup. Missing fields stay as they are, so `{"tempo": {"bpm": 90}}` changes the tempo and nothing else.

The whole patch is checked before anything changes. An unknown field or a value out of range is refused with a message that names the field.

## Place

| Field | Meaning |
|---|---|
| `temple` | `belur`, `halebidu`, `el_castillo`, `stonehenge`, `suleymaniye` or `lepakshi`. A change of hall clears instruments, grid and loop. |
| `listener` | `[x, z, yaw_degrees]`. X and Z are metres from the centre of the hall. Yaw 0 faces +X, which is the east door at Belur. |

### `room`

| Field | Range | Meaning |
|---|---|---|
| `enabled` | true, false | All reflections on or off |
| `early_gain` | 0–1 | First echoes from walls, floor and ceiling |
| `reverb_wet` | 0–1 | Late hall sound |
| `rt60_scale` | 0.3–3 | Multiplies the decay time of the hall |
| `dome_focus` | 0–1 | Strength of the reflection from a dome |
| `sound_speed` | 85–1000 | Metres per second, 343 in real air. Slow air turns distance into rhythm. |
| `sympathy` | 0–1 | How strongly pillars at related pitches answer a strike |
| `stair_chirp` | true, false | The falling chirp from the 91 steps of El Castillo |
| `clay_jars` | true, false | The bass-absorbing jars of the Süleymaniye |

## Notes and sound

### `tuning`

| Field | Meaning |
|---|---|
| `a4` | Reference pitch, 380–480 Hz |
| `scale` | `as_built`, `bhupali`, `malkauns`, `durga`, `yaman`, `bhairav`, `todi`, `kafi`, `bhairavi`, `minor_pent`, `whole_tone`, `slendro_like` or `fifths`. Each pillar moves to the nearest note of the scale. `as_built` keeps the pitches of the dataset. |
| `root` | Home note, `"A"` to `"G#"` |
| `just` | true for whole-number ratios, false for equal temperament |

### `instruments`

`"all"` sets every pillar. Any other key is an instrument with a list of pillar IDs or rings, applied after `all`. Ring 1 is the outer edge and ring 4 the centre.

Instruments: `modal_bell`, `bansuri_flute`, `pipe_organ`, `rubbed_stone`, `profile_wavetable`, `breath_drone`, `glass_mallet`, `plucked_string`, `temple_drum`.

### `voice`

| Field | Range | Meaning |
|---|---|---|
| `hardness` | 0–1 | Soft felt to bare wood |
| `shimmer` | 0–1 | Slow beating between split partials |
| `stone_morph` | 0–1 | Bronze to soapstone |
| `decay_scale` | 0.3–2.5 | Ring time of the instruments |
| `flute_octave_shift` | 0–3 | Octaves above the pillar's own pitch |
| `feet` | | `as_built`, `stand` or `hang`. A hanging pillar swings at its foot and adds a hum about 2.7 octaves below its own tone. `as_built` lets only the hanging pillar of Lepakshi do so. |

### Touch

A pillar is a stack of blocks. Each block has its own width, and with it its own note: a wide block rings lower and louder, a narrow one higher and softer. A touch says how a strike meets the stack. The reader, a grid row and a loop note can each have one.

| Touch | Meaning |
|---|---|
| `"whole"` | The pillar as one stone. This is the default. |
| `"up"`, `"down"` | Every block in turn, from the floor or from the top. Tall blocks last longer. |
| `"up_down"` | Up and back down |
| `"chord"` | All blocks at once |
| `1`, `2`, … | One block, counted from the floor. `describe_pillar` in the MCP server lists them, and so does the panel of the selected pillar. |

## What plays

The reader, the grid and the loop share one clock and can run together.

| Field | Meaning |
|---|---|
| `play` | true starts the clock |
| `tempo` | `bpm` 20–300, `swing` 0–1, `climb_beats` 0.05–16. The last is the time a touch takes from floor to top. |
| `seed` | Whole number. The same seed repeats the same chances. |
| `click` | Metronome on or off |
| `drone` | `on` and `level` 0–1. Tanpura-like strings on the home note and its fifth, or the fourth in scales without a fifth. |

### `reader`

A playhead crosses the floor plan and strikes each pillar it touches.

| Field | Range | Meaning |
|---|---|---|
| `mode` | | `off`, `radar` (a turning arm), `ripple` (a growing ring), `sweep` (a crossing wall), `carving` (climbs one pillar and plays its mouldings) or `rise` (a level sheet of light that climbs all pillars together and plays each block it reaches) |
| `beats` | 0.5–256 | Length of one pass |
| `arms` | 1–8 | Arms of the radar |
| `reverse` | true, false | Runs backwards |
| `around_listener` | true, false | Centres the playhead on the listener |
| `angle_deg` | −360–360 | Direction of the sweep |
| `snap` | 0–8 | Steps per beat. 0 strikes exactly on contact. |
| `density` | 1–32 | Most strikes on one step |
| `chance` | 0–1 | Probability that a touched pillar sounds |
| `level` | 0–1 | Loudness |
| `rings` | list of 1–4 | Rings that may sound, such as `[1, 4]`. The playhead covers just these. |
| `pillar` | pillar ID | The pillar that `carving` reads |
| `own_stone` | true, false | With `carving`: true plays the pillar's own blocks, false the pillars tuned closest to each moulding |
| `touch` | see [Touch](#touch) | How `radar`, `ripple` and `sweep` play each pillar |
| `there_and_back` | true, false | The playhead returns the way it came within one pass |
| `shape` | | Outline of the `ripple`: `circle`, `square`, `triangle` or `star` |

### `grid`

Up to eight rows. Each row is one pillar:

```json
{"pillar": 31, "steps": "X.....x...x.....", "chance": 0.8, "mute": false, "touch": "up"}
```

`steps` has one character per sixteenth note, up to 32: `X` loud, `x` normal, `o` soft, `.` silent. Rows of different lengths drift against each other. A `grid` list replaces all rows. `"grid_on": false` silences the grid and keeps its rows.

### `loop`

| Field | Range | Meaning |
|---|---|---|
| `bars` | 1–16 | Length in bars of four beats |
| `snap` | 0–12 | Steps per beat for recorded notes. 0 keeps your timing. |
| `mute` | true, false | Silences the loop and keeps it |
| `notes` | up to 1024 | `[beat, pillar_id, velocity]`. An optional fourth item is the recording layer, a fifth the [touch](#touch). |
