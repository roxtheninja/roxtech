# ROXTECH

A groovebox for playing dark techno live on the M-VAVE FM-1. Green on black; the lettering is Chakra Petch (OFL 1.1).
1.5.0 has been played on a real FM-1; the newest version, so far, in the simulator. CPU PEAK and DROPOUTS are on GLO, twice.

It is ROXDRUM 1.9.9 with the same architecture and handling: what was BREAK is **LOOPS**, what was PADS is **SYNTH**, and every sound is new.

## What is not ROXDRUM's

- **SYNTH** (`app/synth.h`), in the place of the pads: two machines and 25 presets. METAL, 20 of them, is struck FM: a sine bent by two others at ratios that are not whole. ACID, the last
  five, is one line, a saw through a resonant filter that saturates, with slides and accents. A key is a voice that strikes hits; METAL's are a pool of 14 and ACID is one, so the cost has a
  ceiling whatever is played, and the guard halves it. A key held for more than two sixteenths goes on by itself. (1.0.0 had a granular engine here.)
- **The dice**: every sound of a take has its own, from the take's seed, its place and its salt: ratios, bite, length, note of the scale, place across the room, a stutter. SCATTER (K2)
  is how far they may go from the preset. MUTATE (K3) is how often a sound gets a new salt as it comes: at 0 the loop stays as it is, and that is what is saved.
- **SEL + PLAY** makes up a sequence of two bars: SPARSE, BROKEN, ROLLING, THREES, MACHINE or ALIVE, with a new seed. SEL + ARP: the one before.
- **BASS**: ACID is new, and FM, FOLD, GRIT and HOOVER are added: in all but SUB a steady sine keeps the lows and the sound is in the mids, where the kick leaves room.
- **LAYERS** (`app/layers.h`, ENV): RUMBLE, DRONE, PULSE and STEAM play by themselves under the rest, eight knobs each, a mute each on LIVE and a channel in the mixer; at 0 they cost nothing, and the guard takes them before any effect.
- **DIRT** (`app/dirt.h`, knob 4 of SYNTH and BASS): before their saturation, a gain that sees sixteen samples ahead brings what is played to one level; the knob is how far into the curve it goes.
- The colours of a key start with NOTE, OPEN and CLUSTER; the voicing is lower.
- **LOOPS**: six industrial loops made for it, COBALT, CESIUM, RADON, THORIUM, POLONIUM, PLUTONIUM. The bass's KICKS line follows each one's kick.
- **DRUMS**: two kits, RUST and IRON; kick and toms are synthesised and driven, the rest are samples. **ARP**: eleven new effects.
- **Twelve songs** (`app/songs.h`), four versions each.
- **The look** (`app/look.h`, `app/scenes.h`): a laboratory. Test tubes that are the levels, a flask over a burner that the kick lights, a gel with a lane a slice, molecules for the drums and the basses. It draws less than 1.2.0 did.
- Its own save marks and package identity: it neither reads nor recognises what ROXDRUM saved.

- **The emulator's page** (`app/web/emu`): fm1-base's, with ROXTECH's look, first steps that light their controls, and full screen. `build.py app --web` makes the page; its `fonts`, `icon.svg`,
  `screen.png` and `card.png` go beside it in `prebuilt/emu`.

## What it keeps

Everything else: LIVE, build-ups, the looper, SEQ's four versions, sixteen effects, GLUE, mixer, EQ, envelope and LFO (one page now, on LFO), six projects, MIDI clock, the legend on GLO. The manual,
`docs/ROXTECH-manual.pdf`, has every page and control.

- **Sound first**: the sound is worked out in the interrupt and the picture in what is left. A strip of the screen is drawn only when something on it has changed. A guard measures every
  audio block: when one takes nearly all its time, or 85 % on average, the hits get shorter and fewer, then the dearest effects fade out. GLO, last page: CPU, DROPOUTS, GUARD, HITS.
- The program area goes up to 0xA0000, where the user loops begin (`app_end`): 634,812 B.
- What the FM-1's build refuses and the simulator does not: a constant that reads as a register's address (0x10000..), `memmove`, `strcmp` and anything else outside
  memcpy / memset / memcmp, and 64-bit division or float conversion.

## Building

`app/` on fm1-base at commit `a62027d` (`base/`, beside it). Simulator: `base/.venv/bin/python base/tools/build.py app --host`, then `app/build/host/roxtech_host SCRIPT OUTDIR`; the tests
are `app/tests/*.txt`. Browser: `--web` (Emscripten), copied to `prebuilt/emu`. Firmware: `--release VERSION`, or GitHub's workflow.
The sounds: `sketch/gen_sounds.py`. The manual: `docs/manual/manual.py`; its cover: `docs/manual/cover.py`, with Blender. The lettering and the signs: `sketch/gen_letters.py`.

## Credits and licence

ROXTECH is made from ROXDRUM 1.9.9, which is a modified MemCard 1.0.2, by alb:bis (https://github.com/alb-bis/MemCard), changed in December 2026; it is not an official MemCard release. It is
built on fm1-base (Charles Vestal and others) and felucca-bsp (Leo Kuroshita, Hügelton Instruments). How LOOPS is played follows CHOPPAH, by Laurens Profittlich. The sounds, the
lettering and the ideas: `samples/CREDITS.md`. GPL-3.0-only, see LICENSE. Not affiliated with M-VAVE.
