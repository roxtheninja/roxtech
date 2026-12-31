# ROXTECH

A groovebox for playing dark techno live on the M-VAVE FM-1. Green on black; the lettering is Black Ops One, Tektur and Barlow Semi Condensed (OFL 1.1).
Tested in the simulator; not yet on a real FM-1. CPU PEAK and DROPOUTS are on GLO, twice.

It is ROXDRUM 1.9.9 with the same architecture and handling: what was BREAK is **LOOPS**, what was PADS is **GRAIN**, and every sound is new.

## What is not ROXDRUM's

- **GRAIN** (`app/grain.h`): a granular engine in the place of the pads. A key is a voice that only holds an envelope and sends out grains, cut from eight textures of two seconds in
  flash (ADPCM, with a head for the decoder every 64 samples, so that a grain starts anywhere) or from the loop that is playing. The grains are a pool of 14: the cost has a ceiling
  whatever is played, and the guard halves it. 20 presets: clouds, pulses in time with the song, stabs, and three made of the loop.
- **The dice**: every sound of a take has its own, from the take's seed, its place and its salt: texture, place, length, octave, density. SCATTER (K2) is how far they may go from the
  preset. MUTATE (K3) is how often a sound gets a new salt as it comes: at 0 the loop stays as it is, and that is what is saved.
- **SEL + PLAY** makes up an atmosphere of four bars: DRONES, SIGNALS, CALLS, SWARM, PULSES or SIREN, with a new seed. SEL + ARP: the one before.
- The colours of a key start with NOTE, OPEN and CLUSTER; the voicing is lower.
- **LOOPS**: six industrial loops made for it, COBALT, CESIUM, RADON, THORIUM, POLONIUM, PLUTONIUM. The bass's KICKS line follows each one's kick.
- **DRUMS**: two kits, RUST and IRON; kick and toms are synthesised and driven, the rest are samples. **ARP**: eleven new effects.
- **Twelve songs** (`app/songs.h`), four versions each.
- **The look** (`app/look.h`, `app/scenes.h`): a reactor's floor, chimneys that are the levels, a trefoil the kick heats, a hazard tape between pages. It draws no more than ROXDRUM's.
- Its own save marks and package identity: it neither reads nor recognises what ROXDRUM saved.

## What it keeps

Everything else: LIVE, build-ups, the looper, SEQ's four versions, sixteen effects, GLUE, mixer, EQ, ENV and LFO, six projects, MIDI clock, the legend on GLO. The manual,
`docs/ROXTECH-manual.pdf`, has every page and control.

- **Sound first**: the sound is worked out in the interrupt and the picture in what is left. A strip of the screen is drawn only when something on it has changed. A guard measures every
  audio block: when one takes nearly all its time, or 85 % on average, the grains get fewer, then the dearest effects fade out. GLO, last page: CPU, DROPOUTS, GUARD, GRAINS.
- The program area goes up to 0xA0000, where the user loops begin (`app_end`): 634,812 B.
- What the FM-1's build refuses and the simulator does not: a constant that reads as a register's address (0x10000..), `memmove`, `strcmp` and anything else outside
  memcpy / memset / memcmp, and 64-bit division or float conversion.

## Building

`app/` on fm1-base at commit `a62027d` (`base/`, beside it). Simulator: `base/.venv/bin/python base/tools/build.py app --host`, then `app/build/host/roxtech_host SCRIPT OUTDIR`; the tests
are `app/tests/*.txt`. Browser: `--web` (Emscripten), copied to `prebuilt/emu`. Firmware: `--release VERSION`, or GitHub's workflow.
The sounds: `sketch/gen_sounds.py`. The manual: `docs/manual/manual.py`. The lettering and the signs: `sketch/gen_racefont.py`.

## Credits and licence

ROXTECH is made from ROXDRUM 1.9.9, which is a modified MemCard 1.0.2, by alb:bis (https://github.com/alb-bis/MemCard), changed in December 2026; it is not an official MemCard release. It is
built on fm1-base (Charles Vestal and others) and felucca-bsp (Leo Kuroshita, Hügelton Instruments). How LOOPS is played follows CHOPPAH, by Laurens Profittlich. The sounds, the
lettering and the ideas: `samples/CREDITS.md`. GPL-3.0-only, see LICENSE. Not affiliated with M-VAVE.
