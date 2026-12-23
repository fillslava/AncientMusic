# Play the hall

**River of Steps** is a 100-second study for the Belur model at 72 BPM. It begins with a simple question. Can you hear a melody move when both notes have the same pitch?

## Start on Windows

Get [AncientMusic for Windows x64](https://github.com/fillslava/AncientMusic/releases/latest), select **AncientMusic-Windows-x64.zip** and choose **Extract All**. Keep the `data` and `build` folders together. Open **Play AncientMusic.cmd**. For a source build see the [repository](https://github.com/fillslava/AncientMusic).

## Your first five minutes

1. **Find the two A notes.** Start `Play AncientMusic.cmd` from the project folder. Use headphones and begin at low volume. Tap **D**, then **F**. You should hear the first glass mallet to the left and the second to the right. Hold **Shift** on the second strike for a softer echo. Tap keys once per note. The sound rings after you lift your finger.
2. **Add a drone.** Tap **Q** once for a low A drone. Count each slot evenly, about 0.42 seconds per slot. A dot means wait. Play the first bar with the mallets and the second with the flute.

   ```text
   count    1 & 2 & 3 & 4 &  |  1 & 2 & 3 & 4 &
   keys     D F . G H . . .  |  W . . E R . . .
   ```

3. **Make the room part of the phrase.** Repeat those bars. Between repetitions, change **Facing Yaw** from 0 to 180 degrees. D and F trade sides. Use the **arrow keys** to walk toward a sound and **right-drag** to turn. Press **F2** to orbit above the room. In orbit mode, right-drag and scroll move only the camera. **Shift-click** a clear spot on the floor to move the listener. **Home** returns to the centre facing forward. Press **F1** to hide or restore the panels.
4. **Take the solo.** Click **Play River of Steps** once to learn the entry. Then choose **Play along**. You get about 13 seconds to settle in. Tap **W** when the white marks reach the bottom of its pad, followed by **E** and **R**. Read the next keys below the pads. The accompaniment continues if you skip notes. Try replacing every other phrase with silence.
5. **Keep a take.** Click **Record take** before **Play along**, play your part and let the last echo fade. Click **Save take**. The app writes a separate `renders/take-….wav` for each performance. Recording captures the stereo mix, including the microphone if you enabled it. The app saves automatically after three minutes or on normal exit. **Space** or **Stop** silences the instruments, stops patterns and switches off the mic. It leaves recording armed until you save.

If you opened `temple_app.exe` directly, select Belur and click **Load sounds** first. That button restores the example voices, tuning and decay without starting playback. **Export 4s WAV** on the right renders one selected pillar to `renders/export.wav` and replaces any previous export. Use **Record take** for a full performance.

## Sing a phrase

Choose your microphone as the Windows default input. Put on headphones, start at low volume, and open **Sing in the hall**. Switch on **Live mic**. The input bar should move. If it stays still, check Windows input selection and microphone access for desktop apps. Turn the mic off and on to reopen it.

1. Uncheck **Let nearby pitches excite pillars**. Set **Voice Temple Reverb Mix** to 1 and leave **Room reflections** on. Sing a short vowel, then leave a gap. The headphones return just the early reflections and late decay. Slide toward 0 for more direct voice. Start with **Mic Gain** at 1.
2. Turn **Room reflections** off to compare. At full voice mix the monitor goes quiet. Turn the room back on, face a nearby wall and repeat. Try **Early echoes** at 0.45, **Temple Reverb Wet** at 0.61, and **Stone RT60 Scale** at 1.38. The target time is a model setting. Decay varies with position and frequency.
3. Enable pillar excitation again. Hum near a tuned pitch until you hear a second tone bloom. Use **Synthetic AUM Chant** to try this with the mic off. **Record take** captures the stereo mix with any active mic. Press **Space** to silence playback and turn off the microphone. Click **Save take** to finish recording.

## Four more places to play

Select **Temple** in the left panel. Press **M** to see all playable positions. Gold marks the selected voice and green marks your ears. Hover for a name and pitch. Click to strike or **Shift-click** to move. Press **M** to return to eye level. Selecting a column also opens its keyboard bank in the four additional presets. Use **Prev** and **Next** to browse the rest. The last bank in Halebidu covers IDs 113–125.

### Halebidu

Start in **South hall**. Tap **Q W** on the first bank, then **E R**. All four notes have the same tuning. The second pair should sound farther away. Move to **North hall** and repeat. Try **S Nandi** and **N Nandi** for the views from the pavilions. Try the **Gamelan Layers** pattern at low volume to hear different registers enter at different rates.

The [UNESCO nomination dossier](https://whc.unesco.org/document/192643j#page=94) describes the two shrines and their eastern Nandi pavilions. The [project inventory](../data/temples.json) provides the musical counts. We placed four grand columns around each of the two domes, 15 fluted and seven stepped columns in the aisles, 40 around the outer benches and six at the niches. The pavilions add 30 south and 19 north. Each of the 125 has its own sound source and wave display. IDs 1–24 retain the earlier pitch assignments. The positions, carvings, Nandi figures and pitch distribution are artistic estimates. Each dome has a separate reflected sound path.

### El Castillo

The 13 playable altars form a musical circle in front of the pyramid. Play a short strike, wait, then repeat closer to the stairs. The stair echo follows your distance from the steps. Switch off **El Castillo 91-Step Bragg Chirp** to compare. The nine terraces, four stairways and summit temple draw on the [INAH site description](https://lugares.inah.gob.mx/en/node/4335). The altar circle is an instrument design. The walkable area is the plaza.

### Stonehenge

Choose **Approach**, then walk toward the taller pairs. Strike an outer upright and an inner upright. The model shows a reconstructed complete ring with lintels, five pairs of larger stones and two settings of smaller bluestones. The 30 outer and ten inner sarsen uprights are playable. The layout draws on [English Heritage’s description](https://www.english-heritage.org.uk/visit/places/stonehenge/history-and-stories/history/description/).

### Süleymaniye

Choose **Dome** to look up, then **Arcade** to listen from the side. Try the four low piers against the higher voices assigned to the side columns and mihrab. Pause after a note to hear the long return. The central dome, two half-domes, lateral domes and great arches draw on [Archnet’s account of the mosque](https://next.archnet.org/sites/2024). The decoration and placement of the 17 musical voices are interpretive.

## What the simulation models

The four turned columns and varied outer shafts draw on the [Mysore archaeological report](https://pa-sankar.github.io/Articles/articles/MAR_029/report.html), [UNESCO’s architectural description](https://whc.unesco.org/document/198086#page=70) and [photographs of the hall](https://yatrikaone.com/india-2/belur-halebidu/belur-chennakeshava-temple-navaranga/). The ceiling takes cues from the [ceiling plan](https://whc.unesco.org/document/195264#page=52). The column positions follow the musical layout. Profiles, screen patterns and lighting are artistic approximations.

The engine models distance, ear timing, head shadow, six first reflections in enclosed spaces, a central dome return and a stereo feedback delay network. It uses synthetic acoustics. It has no on-site impulse responses, personalised ear filters or ray-traced scattering from every carving.

## The Belur keyboard

These are sounding note names with the example loaded. The inspector also shows the pillar's underlying frequency. At A4 = 432 Hz, pillars 41 and 39 have 108 Hz bases. The mallets sound two octaves higher at 432 Hz. Hover over a pad for its pillar ID and frequency. You can also click the pads with the mouse.

| Keys | Notes in key order | Pillars | Role |
|---|---|---|---|
| D F | A4 A4 | 41 39 | Left and right glass mallets |
| G H J K | C5 D5 G5 A5 | 35 15 30 32 | Higher glass mallets |
| W E R T | A4 C5 D5 G5 | 11 25 9 5 | Flute farther out in the hall |
| Q Y | A2 C3 | 40 17 | A and C drones |
| A S | D2 G2 | 3 42 | D and G drones |
| U I | A2 D3 | 36 7 | Stone bells |

**Change one voice.** Tap F to select pillar 39. In the right panel change **Voice** to **Flute**. Keep D on the mallet. Now alternate D and F. You have turned an echo into a duet without changing the note. **Load sounds** restores the original split. **Instrument (all)** replaces every voice at once.

Outside Belur the pads follow the first 16 available pillar IDs in keyboard order. Empty positions are silent. **Play along** and the example are specific to Belur.

## Listen for the form

| Time | What to listen for | What to try |
|---|---|---|
| 0–13 s | The near mallets pass a phrase across the listener. | Play D and F at different strengths. |
| 13–40 s | A farther flute answers the mallets. | Take just the first note of each phrase. |
| 40–53 s | The melody thins to expose rubbed stone and low notes. | Leave a full bar of space. |
| 53–80 s | The mallets accent eight slots in groups of 3, 3 and 2. | Count **ONE** two three **ONE** two three **ONE** two. |
| 80–100 s | The opening returns and the final A pair rings out. | Let the room finish the phrase. |

## Sing to the pillars

Select **Instrument (all) → Modal Bell / Soapstone**. In the tuning panel set **A4 = 432 Hz**. Under **Live Mic & Sympathetic Resonance**, set **AUM Chant Hz** to 108, leave **Sweep** off, and enable **Synthetic AUM Chant**. You can Ctrl-click the slider to type a value. Watch the excited-pillar count while switching between 432 and 440. The simulated voice has vibrato, so the count can change. Return to 432 and try the same exercise at 216 Hz.

Switch the chant off before testing your own voice. Wear headphones, start with low gain, enable the microphone and hum a comfortable steady pitch. Watch the detected pitch and highlighted pillars. The detector checks your pitch and its second and third harmonics against the pillar bases. A wider resonance window makes it easier to find a match. Keep **Space** handy to stop.

The room, pitch map and voice responses are creative models. The tuning experiment compares a fixed input with two shifted sets of resonances. The choice of 432 Hz for this piece is musical.

## Edit or render a score

The app and the MCP server run independently. A change in the server does not move the listener in an open desktop window. The desktop buttons reread `data/river-of-steps.json` each time. For a separate composition, save a new JSON file and run the renderer with that file.

From the project directory, using Python 3 and the compiled server, run any of the following.

```powershell
python tools/render_score.py
python tools/render_score.py --no-flute
python tools/render_score.py --yaw 180 --output turned-around.wav
python tools/render_score.py data/first-phrase.json
```

The example WAV is normalized to a peak of −2 dBFS. The desktop uses the live mix level, so a recorded take can be quieter. Each render replaces the same output filename. Choose a new `--output` to keep alternative mixes.

### Use MCP from Codex

The server name is `ancient-temple-synth`. If a running chat does not list its tools yet, start a fresh Codex session after registration. You can ask for the following in plain language.

> Use ancient-temple-synth. Choose Belur and center the listener. Read temple://data/river-of-steps.json and use its JSON as the arguments to render_score. Make a second take facing 180 degrees, saving it as turned-around.wav. Leave the first file intact.

> Show me the pillars tuned to A in get_temple_state. Render a quiet four-bar call and response using only those pillars. Give the left side to the mallets and the right to the flute. Leave two beats empty at the end.

For a new installation, register once using the following PowerShell command from the project folder.

```powershell
codex mcp add ancient-temple-synth -- "$PWD\build\temple_mcp.exe" --data-dir "$PWD\data" --renders-dir "$PWD\renders"
```

Try calling `set_room_acoustics` with `{"enabled":false}` and render a phrase. Repeat with `{"enabled":true,"early_gain":0.45,"reverb_wet":0.61,"rt60_scale":1.38}` and another output name. Explicit wet and decay values in the score override those two defaults. Use the same server session for the entire comparison. The MCP engine runs independently of the desktop window.

### Score format

See [first-phrase.json](../data/first-phrase.json) for the two-bar exercise and [river-of-steps.json](../data/river-of-steps.json) for the full piece.

Each event is `[beat, pillar_id, velocity]`. Beat zero starts the score. At 72 BPM, beat 0.5 arrives about 417 ms later. Put two events at the same beat to play a chord. Velocity ranges from 0.001 to 1. Each played ID must belong to exactly one group in `voices`. Groups can use `glass_mallet`, `modal_bell`, `bansuri_flute`, `breath_drone`, `pipe_organ`, `rubbed_stone` or `profile_wavetable`.

`render_score` uses the active hall and listener. The score supplies its own tuning, instrument assignments and room mix. Defaults are 72 BPM and A4 = 440 Hz. Up to 4,096 strikes fit in 0.5–180 seconds. Set `duration_sec` long enough to include the final decay. Optional `normalize_peak_dbfs` sets the output peak between −24 and −1 dBFS. Omit it for level comparisons. Output names are relative to the configured renders folder.
