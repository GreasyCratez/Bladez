# GreasyCratez Bladez 0.2.4

![Bladez](docs/screenshots/bladez.png)

Standalone instrument • real sliders • MPE and poly aftertouch

Two complete analog-style synths under every key. Each has its own oscillator, high-pass, low-pass, five-stage filter
envelope and touch controls, and pressing into a held key makes that key brighter and louder. It is our take on the giant
touch-sensitive polysynths of the late 1970s: slow brass, wide strings, and a long hall behind them.

## What is in it

- **8 notes, 16 synths.** Layer I and Layer II always sound together. Mix, Detune and a separate octave or fifth
  (16' to 2') for each.
- **One layer**: saw, square with its own width-modulation oscillator, noise, and a pure sine that skips the filters. Then a
  resonant high-pass into a resonant low-pass, 12 dB per octave each.
- **Filter envelope with a start and a peak** (Init, Peak, Attack, Decay, Release) that moves both filters. This is where the
  brass comes from.
- **Touch.** Initial (how hard you hit) and After (how hard you press) each go to brightness and level, separately for each
  layer. Pressure also speeds up the sub oscillator and opens its depth, and a hard hit can bend up into the note.
- **Pressure per note** from the MPC's pads or keys (poly aftertouch) and from **MPE** controllers. With ordinary channel
  aftertouch, choose whether it reaches all notes, the last note or the highest.
- **Eight voice circuits, all slightly different**, used in turn. `Drift` sets how far apart they are; eight lamps show which are
  playing.
- **Ring modulator** with its own attack and decay, a **sub oscillator** (six shapes), keyboard control for brightness and
  level at both ends of the keys, two kinds of **sustain**, and **slide or stepped glide**.
- **Ribbon.** Where you first touch is zero; let go and it springs back. Right bends up, as far as Ribbon Range (an octave
  as set). Left bends down, then dives until the notes all but stop. The whole length of the strip gives the whole
  effect either way. There is no cursor.
- **Chorus / tremolo, tape echo, a slow moving hall**, drive and width.
- **24 tone keys**, 12 for each layer. One press sets a whole layer. They write the real sliders, so you can carry on from there.
- **63 programs**, matched in loudness.

## Status (honest)

- Tested on the MPC Key 61. The figures below were measured on a PC.
- PC measurements (`python tools/probe.py`): tuning within 0.2 cent; aliasing at least 56 dB down; no hanging notes in any
  voice mode; identical sound at every block size; 6000 random moves without a bad sample; programs within 1 dB of each other.
- **Processor**: 8 notes with every effect on took about 2.6 % of one PC core. There is no MPC figure yet. If a 32-bit MPC (Live,
  One, X, Force) struggles, fewer held notes help: each note is two synths.
- We had the paper documentation of the inspiration, not the instrument. Behaviour it leaves open is our own reading.
- It is an **instrument**, so it does not run on the MPC Sample. There is no special window for the MPC desktop software.

## Pages

Touch a slider to move it, double-tap for a large knob. **Every control has a Q-Link on its own page**: a bank is four
neighbours of a row, left to right, and a block of keys counts as one. Touch only: the ribbon, the copy and swap keys, and
the tone keys on PLAY (the tones' Q-Links are on the layer pages).

| Key | Page | Q-Link banks |
|---|---|---|
| F1 | **PLAY** | Layers / Overall / Space / Playing. Also the tone keys for both layers, voice lamps, ribbon and the **MPE** button |
| F1 again | **MPE** | The MPC's own MPE settings, with a choice of targets for Press and Slide |
| F2 | **LAYER I** | Oscillator / High-pass and low-pass / Saw, Square, Noise and Tone. Also copy and swap |
| F2 again | **I ENV** | Filter envelope Init, Peak, Attack, Decay / its Release, then Filter, Sine and Level / Amplifier envelope / Initial and after touch |
| F3, again | **LAYER II**, **II ENV** | The same for the second synth |
| F4 | **MOD** | Sub shape, Speed, Pitch, Filter / its Level, then what pressure adds / Ring modulator / its Mix, then Bend, Velocity, Pressure To |
| F5 | **KEYS** | Keyboard control / Sustain and Glide / Voice mode, Unison, Drift, Spread / Bend range, Ribbon range, Wheel To, Pedal To |
| F6 | **FX** | Echo / Hall / Chorus and Width / Pan, Drive, Tune, Volume |

The Tone Q-Link works like the tone keys: the first click writes the whole layer except Feet.

**Start here:** pick *Neon Skyline*, hold a wide chord, and lean into one key at a time. *Press To Bloom* shows the
pressure range, *Rotor Under Thumb* the pressure on the sub oscillator.

## Programs (63)

Neon Skyline, Golden Poly Brass, Rain Over Sector 9, Stadium Fanfare, Soft Horn Section, Fifth Avenue Brass, Tyrant Swell, Solo
Expression, Celluloid Strings, Tears Of Glass, Memory Pad, Night Flight Pad, Origami Choir, Slow Dawn, Velvet Orchestra, Polar
Sheen, Midnight E Piano, Hotel Tines, City Clav, Baroque Machine, Funk Regulator, Reel Guitar, Cathedral Organ, Combo Organ,
Circuit Harp, Chrome Marimba, Ring Bells, Lacquer Pluck, Raindrop Arpeggio, Lantern Mallets, Zither Drift, Bent Strings Pluck,
Undercity Bass, Round Sine Bass, Growl Pedal, Rubber Wah Bass, Sequencer Bass, Unison Tectonic, Vapor Lead, Whistle Lead, Resonant
Solo, Fifths Lead, Theremin Ghost, Four Stack Lead, Press To Bloom, Second Synth Rises, Rotor Under Thumb, Finger Vibrato Cello,
Aftertouch Growler, Swelling Fifths, Spinner Descent, Broken Transmission, Random Lattice, Helicopter Fog, Machine Tremor, Siren
District, Opening Titles, Blue Hour Theme, Orbital Elevator, Dust And Copper, Last Transmission, Umbrella Crowd, Two Synths Init.

## Install

1. Copy the folder `GreasyCratez - VST - Bladez` into `VST2 Plugins` at the top of an MPC drive.
2. The MPC needs **MPC OS 3.10.1 or later**, with **Preferences → Enhancements (Beta) → Enable Enhancements** and **External
   Plugin Support** switched on.
3. For MPE, switch MPE on for the track in the MPC, or use the **MPE** button on PLAY.

## Build

```bash
python tools/build_all.py
```

The panels in `tools/chassis/` are already rendered. To change them: `python tools/panel_paint.py`, then
`blender -b -P tools/render_plates.py -- --all` (Blender 5.1).

## Changes

- 0.2.4: the ribbon has no cursor. Each direction uses the whole length of the strip, and a long downward slide no
  longer jumps back.
- 0.2.3: letting go of the ribbon now puts the cursor back in the middle and the pitch back in tune.
- 0.2.2: the ribbon's cursor returns to the middle when you let go, and a downward slide from there reaches the full dive.
- 0.2.1: first public release. Fuller low end than the earlier test builds (the two layers now start in step).

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf) ·
[Reddit u/GreasyCratez](https://www.reddit.com/user/GreasyCratez/),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez) and [mpcplug.com](https://mpcplug.com).
The plugins are free. [Leave a tip](https://ko-fi.com/greazy).

## Licence

MIT (see [LICENSE](LICENSE)). Copyright (c) 2026 GreasyCratez.
Fonts: Barlow Semi Condensed and Titillium Web (SIL Open Font License, `tools/fonts/`).
Sound engine, panel and programs are original work. Not affiliated with or endorsed by any other maker.
