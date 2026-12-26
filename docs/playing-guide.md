# Play the hall

Two ways in. [Make your own music](#make-your-own-music) starts with one button and lets the building play. [Your first five minutes](#your-first-five-minutes) teaches **River of Steps**, a 100-second study for the Belur model at 72 BPM. It begins with a simple question. Can you hear a melody move when both notes have the same pitch?

## Start on Windows

Get [AncientMusic for Windows x64](https://github.com/fillslava/AncientMusic/releases/latest), select **AncientMusic-Windows-x64.zip** and choose **Extract All**. Keep the `data` and `build` folders together. Open **Play AncientMusic.cmd**. For a source build see the [repository](https://github.com/fillslava/AncientMusic).

## Make your own music

Open the **Make** tab on the left and press **Surprise me**. Press it again for another idea, or steer the one you have:

- **Change a bit** varies two or three details. **Go back** returns to the setup you had before the last new idea, up to 40 times.
- **Ready-made ideas** opens fifteen finished patches and everything you saved yourself. Start with *Temple clock*, *Night drums* and *Heavy air* to hear three very different uses of the same hall. *The Hanging Pillar* and *Rising Light* take you to Lepakshi.
- **Play** and **Pause** start and stop the clock that readers, steps and loop share. **Stop all** also silences what still rings.

### Read the building

| Reader | What moves | Try |
|---|---|---|
| **Radar** | An arm turns around the centre | Two arms and 32 beats for a slow canon |
| **Ripple** | A ring grows from the centre | **Around me**, then walk while it plays |
| **Sweep** | A wall of light crosses the hall | Turn **Direction** by 90 degrees and hear the plan as another melody |
| **Rise** | A sheet of light climbs all pillars at once | **There and back** with a slow **Beats** setting |
| **Carving** | Light climbs one pillar | Select a pillar, then **Read the selected one** |

**Ripple** can grow as a circle, square, triangle or star. **There and back** sends any reader home the way it came.

**Rhythm** pulls the hits onto a grid. Set it to **Off** to hear the true spacing of the stones. **At once** limits how many pillars sound on one step, **Luck** leaves some out, and the four check boxes choose which rings of pillars take part.

### Play a pillar by its height

Most of these pillars are stacks of blocks: a square foot, a round drum, a thin neck, a wide crown. Each block has a note of its own. Wide blocks ring low and loud, narrow ones high and soft.

- **Click low or high** on a pillar to play the block under the mouse. It glows a little before you click.
- **Hold and slide** along the pillar to run through its blocks, or across to the next pillar.
- **Where I point**, above the pads, changes the hand: the whole pillar, floor to top, top to floor, up and down, or all blocks at once.
- Set the pads to **One pillar**. The first pads are now the blocks of the selected pillar, floor first, and the ones after them run through it.
- The panel on the right draws the selected pillar from the side, with a note on each block. Click there too.
- **Each pillar** under **Read the building** makes the light climb every pillar it meets. **Climb** sets how long that takes.
- **Stack its blocks** in **Steps** writes one row per block, ready for you to rearrange.

### Notes

**Scale** moves every pillar to the nearest note of a scale. **As built** keeps the pitches of the dataset. **Pure ratios** uses the whole-number tuning of Indian music, which you hear best over the **Drone strings**.

### Steps

Open **Steps** at the bottom. Click a pillar in the hall, press **Add selected pillar** and drag across the row to paint. Right-click a step for a loud one, right-click again for a soft one. Right-click the name of a row to mute it, change its length or give it a chance. Rows of 16, 12 and 7 steps drift apart and meet again much later. **New rhythm** writes a pattern for you.

### Loop

Press **L** and play, on the pads or on the pillars themselves. In a quiet hall the loop starts with your first note. If something plays already, it records at once and stays in time. What you play comes around again. Press **L** to add another layer and **Backspace** to remove the last one. **Tidy up** moves notes onto the beat. **As played** leaves them alone.

### Keep it

**Save idea** stores the whole setup in `my-patches`. It is a small text file that you can [edit by hand](patch-format.md). **Make a 45 s sound file** renders the current idea in the background while you play on. To capture a performance as you hear it, use **Record take**.

### Let the air slow down

In the **Hall** tab, pull **Speed of sound** down to about 95 m/s. A strike at the far wall now arrives a tenth of a second late, and each place in the hall has its own rhythm. **Neighbours answer** sets how strongly stones of related pitch ring along.

## Your first five minutes

1. **Find the two A notes.** Start `Play AncientMusic.cmd` from the project folder. Use headphones and begin at low volume. Tap **D**, then **F**. You should hear the first glass mallet to the left and the second to the right. Hold **Shift** on the second strike for a softer echo. Tap keys once per note. The sound rings after you lift your finger.
2. **Add a drone.** Tap **Q** once for a low A drone. Count each slot evenly, about 0.42 seconds per slot. A dot means wait. Play the first bar with the mallets and the second with the flute.

   ```text
   count    1 & 2 & 3 & 4 &  |  1 & 2 & 3 & 4 &
   keys     D F . G H . . .  |  W . . E R . . .
   ```

3. **Make the room part of the phrase.** Repeat those bars. Between repetitions, open **Exact position** in the **Hall** tab and change **Facing** from 0 to 180 degrees. D and F trade sides. Use the **arrow keys** to walk toward a sound and **right-drag** to turn. Press **F2** to orbit above the room. In orbit mode, right-drag and scroll move only the camera. **Shift-click** a clear spot on the floor to move the listener. **Home** returns to the centre facing forward. Press **F1** to hide or restore the panels.
4. **Take the solo.** Click **River of Steps** once to learn the entry. Then choose **Play along**. You get about 13 seconds to settle in. Tap **W** when the white marks reach the bottom of its pad, followed by **E** and **R**. Read the next keys below the pads. The accompaniment continues if you skip notes. Try replacing every other phrase with silence.
5. **Keep a take.** Click **Record take** before **Play along**, play your part and let the last echo fade. Click **Save take**. The app writes a separate `renders/take-….wav` for each performance. Recording captures the stereo mix, including the microphone if you enabled it. The app saves automatically after three minutes or on normal exit. **Space** or **Stop all** silences the instruments, stops patterns and switches off the mic. It leaves recording armed until you save.

If you opened `temple_app.exe` directly, select Belur in the **Hall** tab and click **Its sounds** first. That button restores the example voices, tuning and decay without starting playback. It belongs to **Song pads**, the pad order this lesson uses.

## Sing a phrase

Choose your microphone as the Windows default input. Put on headphones, start at low volume, and open the **Sing** tab. Switch on **Microphone**. The input bar should move. If it stays still, check Windows input selection and microphone access for desktop apps. Turn the mic off and on to reopen it.

1. Uncheck **Pillars answer my voice**. Set **Voice in the hall** to 1 and leave **Echoes on** checked in the **Hall** tab. Sing a short vowel, then leave a gap. The headphones return just the early reflections and late decay. Slide toward 0 for more direct voice. Start with **Mic level** at 1.
2. Turn **Echoes on** off to compare. At full voice mix the monitor goes quiet. Turn the room back on, face a nearby wall and repeat. Try **First echoes** at 0.45, **Hall sound** at 0.61, and **Echo length** at 1.38. The target time is a model setting. Decay varies with position and frequency.
3. Let the pillars answer again. Hum near a tuned pitch until you hear a second tone bloom. Use **Test chant** to try this with the mic off. **Record take** captures the stereo mix with any active mic. Press **Space** to silence playback and turn off the microphone. Click **Save take** to finish recording.

## Five more places to play

Choose a place at the top of the **Hall** tab. Press **M** to see all playable positions. Each note name has its own color, a white ring marks the selected voice, and green marks your ears. Hover for a name and pitch. Click to strike or **Shift-click** to move. Press **M** to return to eye level.

The pads offer **Low to high**, one pad per pitch, so any row of keys is a scale. **By number** follows the pillar IDs. The arrows switch between groups of 16. In Halebidu the last group covers IDs 113–125.

### Halebidu

Set the pads to **By number** and start in **South hall**. Tap **Q W** in the first group, then **E R**. All four notes have the same tuning. The second pair should sound farther away. Move to **North hall** and repeat. Try **South Nandi** and **North Nandi** for the views from the pavilions. Try **Gamelan layers** under **Fixed patterns** in the **Sound** tab at low volume to hear different registers enter at different rates.

The [UNESCO nomination dossier](https://whc.unesco.org/document/192643j#page=94) describes the two shrines and their eastern Nandi pavilions. The [project inventory](../data/temples.json) provides the musical counts. We placed four grand columns around each of the two domes, 15 fluted and seven stepped columns in the aisles, 40 around the outer benches and six at the niches. The pavilions add 30 south and 19 north. Each of the 125 has its own sound source and wave display. IDs 1–24 retain the earlier pitch assignments. The positions, carvings, Nandi figures and pitch distribution are artistic estimates. Each dome has a separate reflected sound path.

### El Castillo

The 13 playable altars form a musical circle in front of the pyramid. Play a short strike, wait, then repeat closer to the stairs. The stair echo follows your distance from the steps. Switch off **91-step chirp** in the **Hall** tab to compare. The nine terraces, four stairways and summit temple draw on the [INAH site description](https://lugares.inah.gob.mx/en/node/4335). The altar circle is an instrument design. The walkable area is the plaza.

### Stonehenge

Choose **Approach**, then walk toward the taller pairs. Strike an outer upright and an inner upright. The model shows a reconstructed complete ring with lintels, five pairs of larger stones and two settings of smaller bluestones. The 30 outer and ten inner sarsen uprights are playable. The layout draws on [English Heritage’s description](https://www.english-heritage.org.uk/visit/places/stonehenge/history-and-stories/history/description/).

### Lepakshi

The Veerabhadra temple has 781 pillars here, and one of them does not touch the ground. Choose **Hanging pillar** in the **Hall** tab. Pillar 34 stands on the edge of the dance floor with a red cloth pulled through the gap below it. Strike it, then strike a neighbour. Because its foot is free, it swings, and a deep hum appears far below its own tone. In the **Sound** tab, **All stand** puts it on the floor and the hum goes. **All hang** lifts every pillar.

Three things to try:

1. Close your eyes and let someone else click pillars around the dance floor. Find the one that hangs by ear.
2. Open *Seventy Pillars*. A wall of light walks through the dance hall and every pillar sounds from floor to ceiling.
3. Open *Twelve Musicians*. The carved piers around the dance floor are drummers, string players, a flute and cymbals, and each strikes a block of its own.

At most 160 stones ring at the same time. When all 781 are asked to sound, the loudest and newest ones win.

The pillar counts, the shapes of the blocks and the way of reading them follow a transcript of the Unfrozen Music film *What Does the Temple of the Hanging Pillar Sound Like?*, which cites D. Hanumantha Rao's *Lepakshi Temple* (1985). The arrangement of the courts, gates, hanging pillar, serpent and marriage hall follows [published plans and descriptions](https://www.indiancolumbusheritage.com/2025/10/lepakshi-temple-layout-veerabhadra.html). We found no published survey with distances, so the spacing between the halls is an estimate. The hum uses the textbook ratio between a bar held at one end and a bar held at both, about one to 6.4. The transcript gives other numbers.

### Süleymaniye

Choose **Dome** to look up, then **Arcade** to listen from the side. Try the four low piers against the higher voices assigned to the side columns and mihrab. Pause after a note to hear the long return. The central dome, two half-domes, lateral domes and great arches draw on [Archnet’s account of the mosque](https://next.archnet.org/sites/2024). The decoration and placement of the 17 musical voices are interpretive.

## What the simulation models

The four turned columns and varied outer shafts draw on the [Mysore archaeological report](https://pa-sankar.github.io/Articles/articles/MAR_029/report.html), [UNESCO’s architectural description](https://whc.unesco.org/document/198086#page=70) and [photographs of the hall](https://yatrikaone.com/india-2/belur-halebidu/belur-chennakeshava-temple-navaranga/). The ceiling takes cues from the [ceiling plan](https://whc.unesco.org/document/195264#page=52). The column positions follow the musical layout. Profiles, screen patterns, bracket figures, the shrine and the lighting are artistic approximations.

The engine models distance, ear timing, head shadow, first reflections from four walls, floor and ceiling, a return from each dome, and a late field from a 16-line feedback delay network. The late field is tuned to a target decay time for each place, 2.6 seconds at Belur and 0.64 seconds at Stonehenge. A strike also wakes stones of related pitch. It uses synthetic acoustics. It has no on-site impulse responses, personalised ear filters or ray-traced scattering from every carving.

## The Belur keyboard

These are sounding note names with the example loaded. The inspector also shows the pillar's underlying frequency. At A4 = 432 Hz, pillars 41 and 39 have 108 Hz bases. The mallets sound two octaves higher at 432 Hz. Hover over a pad for its pillar ID and frequency. You can also click the pads with the mouse. Lower on the pad is louder.

| Keys | Notes in key order | Pillars | Role |
|---|---|---|---|
| D F | A4 A4 | 41 39 | Left and right glass mallets |
| G H J K | C5 D5 G5 A5 | 35 15 30 32 | Higher glass mallets |
| W E R T | A4 C5 D5 G5 | 11 25 9 5 | Flute farther out in the hall |
| Q Y | A2 C3 | 40 17 | A and C drones |
| A S | D2 G2 | 3 42 | D and G drones |
| U I | A2 D3 | 36 7 | Stone bells |

**Change one voice.** Tap F to select pillar 39. In the right panel change its instrument to **Bansuri flute**. Keep D on the mallet. Now alternate D and F. You have turned an echo into a duet without changing the note. **Its sounds** restores the original split. **All pillars** in the **Sound** tab replaces every voice at once.

**Song pads**, **Play along** and the example are specific to Belur.

## Listen for the form

| Time | What to listen for | What to try |
|---|---|---|
| 0–13 s | The near mallets pass a phrase across the listener. | Play D and F at different strengths. |
| 13–40 s | A farther flute answers the mallets. | Take just the first note of each phrase. |
| 40–53 s | The melody thins to expose rubbed stone and low notes. | Leave a full bar of space. |
| 53–80 s | The mallets accent eight slots in groups of 3, 3 and 2. | Count **ONE** two three **ONE** two three **ONE** two. |
| 80–100 s | The opening returns and the final A pair rings out. | Let the room finish the phrase. |

## Sing to the pillars

In the **Sound** tab set **All pillars** to **Soapstone bell** and press **432 Verdi**. In the **Sing** tab set **Chant pitch** to 108, leave **Slide up slowly** off, and enable **Test chant**. You can Ctrl-click the slider to type a value. Watch how many pillars hum along while switching between 432 and 440. The simulated voice has vibrato, so the count can change. Return to 432 and try the same exercise at 216 Hz.

Switch the chant off before testing your own voice. Wear headphones, start with low gain, enable the microphone and hum a comfortable steady pitch. Watch the detected pitch and highlighted pillars. The detector checks your pitch and its second and third harmonics against the pillar bases. A higher **How close** makes it easier to find a match. Keep **Space** handy to stop.

The room, pitch map and voice responses are creative models. The tuning experiment compares a fixed input with two shifted sets of resonances. The choice of 432 Hz for this piece is musical.

## Edit or render a score

The desktop buttons reread `data/river-of-steps.json` each time. For a separate composition, save a new JSON file and run the renderer with that file.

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

Try calling `set_room_acoustics` with `{"enabled":false}` and render a phrase. Repeat with `{"enabled":true,"early_gain":0.45,"reverb_wet":0.61,"rt60_scale":1.38}` and another output name. Explicit wet and decay values in the score override those two defaults. Use the same server session for the entire comparison.

### Play together with an AI

The server has a private engine for its own experiments and renders. Those never disturb the app. Four tools reach into the app that is open on your screen:

| Tool | What it does |
|---|---|
| `live_status` | Reads the current patch, the beat, the loudest pillars and the note you sing |
| `live_apply_patch` | Changes any part of the setup, or opens a ready-made patch |
| `live_play` | Plays a list of notes on your pillars |
| `live_stop` | Presses **Stop all** |

**Let an AI join** at the bottom left of the app switches the link on and off and shows what the AI did last. **Go back** undoes its changes. Only programs under your own Windows account on this computer can connect.

> Look at the temple app. Tell me which scale I am in, then add a second radar arm and make the whole thing slower.

> Listen to my loop. Write four answering notes on the other side of the hall and play them once.

`describe_music_lab` explains patches to the AI, `surprise_patch` invents one, and `render_patch` turns one into a WAV and measures it. The fields are listed in the [patch format](patch-format.md).

### Score format

See [first-phrase.json](../data/first-phrase.json) for the two-bar exercise and [river-of-steps.json](../data/river-of-steps.json) for the full piece.

Each event is `[beat, pillar_id, velocity]`. An optional fourth item is a [touch](patch-format.md#touch), such as `"up"` or `3`, and `climb_beats` sets how long a climb takes. Beat zero starts the score. At 72 BPM, beat 0.5 arrives about 417 ms later. Put two events at the same beat to play a chord. Velocity ranges from 0.001 to 1. Each played ID must belong to exactly one group in `voices`. Groups can use `glass_mallet`, `modal_bell`, `bansuri_flute`, `breath_drone`, `pipe_organ`, `rubbed_stone`, `profile_wavetable`, `plucked_string` or `temple_drum`.

`render_score` uses the active hall and listener. The score supplies its own tuning, instrument assignments and room mix. Defaults are 72 BPM and A4 = 440 Hz. Up to 4,096 strikes fit in 0.5–180 seconds. Set `duration_sec` long enough to include the final decay. Optional `normalize_peak_dbfs` sets the output peak between −24 and −1 dBFS. Omit it for level comparisons. Output names are relative to the configured renders folder.
