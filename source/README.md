# ROXDRUM

A groovebox for playing techno, jungle and ambient live on the M-VAVE FM-1. Blue on black; the lettering is Tektur, Anton and Barlow Semi Condensed (OFL 1.1).
Tested on a real FM-1 (1.9.8, December 2026). CPU PEAK and DROPOUTS are on GLO, twice.

## What is new

- **LIVE** (the first page; HOME goes on to DRUMS, BREAK, PADS, BASS; SEL + HOME from anywhere): white keys 1-4 mute break, pads, bass, drums; 5-12 the drum tracks
  (with SEL: at the next bar line); 13-15 build-ups (ROLL, SWEEP, FULL; SELECT: 1, 2, 4 or 8 bars; again: called off); 16 held: cut.
  Black keys: the one-shots. K1 master filter, K2 space, K3 echo, K4 BPM.
- **DRUMS** (HOME from LIVE; SEL + EDIT: the first eight white keys play the sounds): the black keys 1-8 choose the sound (kick, snare, clap, closed hat, open hat, tom, perc,
  cymbal), the 16 white keys are its steps. A tap puts a step or takes it away; held, K1 is its accent and K4 its roll (x1..x4).
  SEL + step: accent. SEL + sound: mute. Black 9 copies the bar, 10 switches the sound 808 / 909 (SEL: all), 11 held: a fill.
  SELECT: the track's own length (1..32). OCT: bar 1 / 2. PRESETS: 8 patterns. ALGORITHM: swing. K1-K3: level, tune, decay;
  with SEL: all the drums' level, filter, reverb. SEL + PLAY: a new pattern, SEL + ARP: the old one back. SEL + REC: empty the track.
  Choosing a sound plays it while stopped, and while recording (REC writes it). MIDI channel 10 plays them.
- **Sound first**: the sound is worked out in the interrupt and the picture in what is left. A strip of the screen is drawn only when something on it has
  changed, up to 25 times a second, 15 and then 10 as the processor fills up, and the keys are read between one strip and the next. A guard measures every audio block: when one takes nearly all its time, or 85 % on average, the pads get
  a step simpler, and come back when it is calm. GLO, last page: CPU, DROPOUTS, GUARD.
- **The screens** (`app/look.h` draws, `app/scenes.h` holds the solids and the track, `app/screens.h` the pages): blues on black, shades made of dots, flat
  panels, small stars for markers. LIVE is a track at night: the city's lights are the five engines' levels, the car jumps with the kick, a build-up shows its speed.
  DRUMS has a shape for each sound, round for the 808 and sharp for the 909, that opens as it hits. On BREAK the wave is the skyline and the floor has a lane a
  slice. PADS draws the chord as a constellation under its keys, by a moon; BASS its last notes, by a ring. FX has a sign for each effect. The titles are in
  Tektur.
- **A page an engine** (HOME: LIVE, DRUMS, BREAK, PADS, BASS), all worked the same way:
  - K1-K4: its basic knobs; with SEL, four more. BREAK: level, filter, shuffle / drive, reverb, delay, chorus. PADS: level, tone,
    release / attack, reverb, delay, pump. BASS: level, cutoff, resonance / envelope, decay, drive, reverb. K4 is the tempo.
  - PRESETS: its sound or line. ALGORITHM: shuffle, chord type, bass sound (SUB, ACID, SQUARE, REESE), swing.
  - DRUMS: the white keys are its sixteen steps. The other three are played, and recorded as they are played (below); SEL + EDIT shows BREAK and BASS as steps.
    A tap puts a step or takes it away; held, K1-K4 change it (note, length, type / accent / slide / reverse, roll / octave); the black keys choose the
    slice or the note. OCT: which bar. SELECT: the length. SEL + REC: clear. SEL + SELECT on BREAK: a fill.
  - The first note written on a factory bass line goes to one of four of yours.
- **SEQ: the sequences' page.** Four versions, A to D, of each engine's sequence: the white keys, four an engine. While playing, a version
  comes in at the next bar. Black keys 1-4: that version of all the engines; 5-8: copy the one in hand there; 9: the engine's sequence on /
  off (BREAK: the loop with the steps over it, or the steps alone); 10: white keys play / steps; 11: step and pitch as at first. SELECT: the
  engine. K1 its length, K2 its grid (DRUMS: how long a step is, 1/16 .. 2 bars), K3 its pitch (pads and bass: notes of the scale; break and drums:
  semitones), K4 tempo; second set: swing, on / off, scale, key. PRESETS: scale, ALGORITHM: key. DRUMS' versions are four of the eight
  patterns, BASS's any line: PRESETS on their pages changes the one in hand.
- **ARP: the samples.** The eleven effects and voices: a black key chooses one and plays it (again: stops it), the white keys play it at the
  notes of the scale (D: as it is). K1-K4, each sample its own: level, tune, length, filter; second set: the reverb, delay, drive and chorus
  of them all. SEL + a black key: as recorded. REC writes them with their notes. FX and EQ from here open on their channel. What ARP did is
  now SEL + ARP: PADS the chords before, BREAK hold, BASS the line before, DRUMS the pattern before, LIVE undo the take.
- **GLO: the legend.** Touch any control and the screen says what it does on each page ; nothing it is asked about happens. GLO
  again: CPU, dropouts and guard; again: out.
- **EQ, ENV and LFO on every engine.** EQ (EDIT twice) and the FX page's knobs work on BREAK, PADS, BASS, SAMPLES, DRUMS or ALL;
  ENV and LFO one for each engine. SELECT changes it; they open on the engine you come from (from LIVE: FX and EQ on ALL). The white keys
  play that engine. ENV: BREAK attack, decay, rate, pump (the kick ducks it); PADS attack, release, tone, pump; BASS cutoff, resonance,
  envelope, decay; DRUMS attack, decay, tune, punch. LFO: wobble (pitch), tremolo, rate, sweep (filter), in time with the song.
- **SEL, tapped alone**: the knobs' second set stays until the next tap (held: only meanwhile). LIVE: the four levels. An engine: its other
  four knobs. FX: the channel's filter, level, low, high. ENV: the LFO's, and the other way round. Mixer: one-shots, main, glue, tempo.
- **Scale**: pads and bass share a key. SEL + PRESETS: minor, phrygian, dorian, harmonic minor, phrygian dominant, major, mixolydian; SEL +
  SELECT: the root. The white key D is always the root, every key is a note of the scale, and the chord type KEY builds each
  chord from it. Your bass lines are single notes of the scale and stay in the key (black 9 on BASS: or move with the pads).
  The chords and slices of an old save become steps (its tracker's bass and pad rows do not).
- **Mixer** (EDIT; twice: the equalizer): K1-K4 break, pads, bass, drums; SEL + K1 one-shots, SEL + K2 main, SEL + K3 GLUE, a compressor on
  the whole that makes the parts move together, with a sidechain from the drums' kick and from the lows of the break (0: off; the lamps by MAIN show what it holds back); white keys 1-5 mute.
- **BREAK, played.** The white keys are the break's sixteen slices, on the grid (ALGORITHM: SNAP 1/16, 1/8, off); a tap plays a slice and the break goes on from
  there until the bar line; held, it loops, and K1-K4 are that key's own loop, pitch, start and mode (SEL: reset). Black 1-10, while held: rolls of 1/8, 1/16
  and 1/32, reverse, glitch, half speed, tape stop, gate, random, dub; 11 erases. K3 is CHAOS. REC writes slices and black keys, a sixteenth at a time, in a
  take of 1, 2 or 4 bars (SELECT). SEL + EDIT shows the take as steps. (`app/breaks.h`, `app/hands.h`.)
- **PADS, played.** A white key is a chord in the scale; black 1-8 are its colour (triad, 7th, 9th, add9, sus2, sus4, 6th, open), 9 changes to NOTES, where every
  finger is a note and up to five make the chord, 10 holds, 11 clears (again: it comes back). REC makes a new loop: it waits for the first chord, which starts
  the song if it is stopped, and REC again closes it at 1, 2, 4, 8 or 16 bars. Up to 32 chords. SEL + ALGORITHM: LONG (on the half bar, each chord goes on until the
  next) or as played, on 1/16, 1/8 or 1/4. SEL + PLAY makes up four chords of the scale; SEL + ARP brings back the ones before. SELECT doubles the loop or
  halves it. REC started on another engine plays over what there is. There are no steps to fill in. PRESETS has 28 pads: 14, each with one made from it
  after it, and NITRO and IGNITION, which come at once. The screen: a piano with the notes that sound, the loop,
  the chord over a sea that rises with it, and the sixteen keys.
- **BASS, played.** The same looper, for a line of single notes: a white key is a note of the scale. REC waits for the first one, REC again closes the loop
  at 1, 2, 4, 8 or 16 bars; up to 40 notes, each with its length. A key pressed while another is down slides to it. Black 1-4: the sound; held, 5 accent, 6
  slide, 7 and 8 an octave down and up; 9 in the key / follows the pads; 10 hold; 11 clear, and back. SEL + ALGORITHM: 1/16, 1/8, 1/4 or LONG. SEL + PLAY makes
  up a line of two bars; SEL + ARP brings back the one before. The lines of 1.3 to 1.5, steps, are moved over.
- **PLAY, STOP, REC, SAVE.** PLAY starts at step 1. STOP fades what sounds in a few milliseconds (the echo and reverb end by themselves) and
  takes the versions and mutes that waited for the bar. REC counts a bar in, heard when it starts from silence, then writes what is played on the
  engine in sight; the samples go to a free loop. From silence the take begins on its first bar. A hit played a
  little early is not played twice. SEL + ARP on LIVE undoes the take, steps included. SEL + REC empties, and pressed again brings it back.
  SAVE while playing blinks and waits for STOP: writing the flash silences the sound for some milliseconds.
- **MIDI (SEL + SEQ).** CLOCK: FOLLOW follows a clock from USB or the TRS jack (80 to 220 BPM), with Start, Stop, Continue and the song position; the
  song leans onto the master's place and never jumps, and goes on by itself if the clock is lost. PLAY with the master going waits for its bar. SEND
  sends clock, Start and Stop over USB (the FM-1 has no MIDI out jack). OFFSET: -20..+20 ms. SEL: a channel for each engine (BREAK 3 from C1,
  BASS 2, DRUMS 10, PADS the rest).
- **Projects.** SAVE keeps the project in hand. SAVE held: white 1-6 opens one, black 1-6 keeps this one there; it asks again before anything is lost.
  While playing both wait for STOP. SEL + SAVE: a new one, in the first empty place. Project 1 is the first save; the others, two copies each, are in
  0xE7000..0xFAFFF.
- **FX.** Sixteen effects, one per white key (a tap: on; held: while it is down). The black keys 1-5 are the tracks it goes to (break, pads, bass, drums,
  samples), 6 all of them, 11 takes every effect off. Opened from an engine's page (or with SELECT on one) the white keys are that engine's effects and
  touch no other; from LIVE each goes to the tracks it has. DRUMS: K4 is a filter for each sound, SEL + K2 the filter of all.
- **Install**: `INSTALL.md`; the manual is `docs/ROXDRUM-manual.pdf`.
- The program area goes up to 0xA0000, where the user breaks begin (`app_end`).
- What the FM-1's build refuses and the simulator does not: a constant that reads as a register's address (0x10000..), `memmove`, `strcmp` and anything
  else outside memcpy / memset / memcmp, and 64-bit division or float conversion (their library comes only with Bluetooth). `midi.h` has `q32` and `ticks_q32`.
- The guard: the pads' tails get short, then their second oscillator rests, then the dearest effects fade out. A held chord is never cut.
- A break loaded from the main loop is decoded with a state of its own: the render decodes too, and both on one state mixed its pieces up (`brk_load`).
- The render never reads a take while `input()` writes it (`tk_busy`).
- The kick ducks the pads and the bass. The new settings are saved in an object of their own.

Tests: `app/build/host/roxdrum_host app/tests/live.txt OUT` (also `samples.txt`, `seq.txt`, `engines.txt`, `pages.txt`, `drums.txt`, `save.txt`, `transport.txt`, `midi.txt`, `projects.txt`, `fx.txt`, `breaks.txt`, `pads.txt`, `bass.txt`, `oldsave.txt`).
- **The install screen** (`app/loader/ldr_screen.c`): what the FM-1 shows while ROXDRUM is written to it, a city that lights up and a car on its way to the
  flag. The build puts it in place of the update loader's own; its test is `app/loader/ldr_screen_test.c`.

## Credits and licence

ROXDRUM is a modified MemCard 1.0.2, by alb:bis (https://github.com/alb-bis/MemCard), changed in December 2026; it is not an official MemCard release. It
is built on fm1-base (Charles Vestal and others) and felucca-bsp (Leo Kuroshita, Hügelton Instruments). How BREAK is played follows CHOPPAH, by Laurens
Profittlich. The sounds, the lettering and the ideas: `samples/CREDITS.md`. GPL-3.0-only, see LICENSE. Not affiliated with M-VAVE.
