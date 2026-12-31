# ROXTECH

![ROXTECH playing on its LIVE page](docs/roxtech-screen.png)

ROXTECH turns the M-VAVE FM-1 into a live groovebox for dark techno: industrial loops sliced on the keys, a synth of metal and acid whose
sequences never sound the same twice, an acid bass, four layers that play under it all and a hard drum machine, with build-ups, sixteen effects, four versions of each sequence and twelve dark songs to start from.

- **[Install it](https://roxtheninja.github.io/roxtech/install/)** from Chrome or Edge, with the FM-1 connected by USB
- **[Try it in the browser](https://roxtheninja.github.io/roxtech/emu/)**
- **[The manual](source/docs/ROXTECH-manual.pdf)** (PDF, 25 pages)
- [Releases](https://github.com/roxtheninja/roxtech/releases): the package and its checksum

1.6.0 has been played on a real FM-1; the newest version, so far, in the simulator. You install it at your own risk; the install page can put M-VAVE's own firmware back. **Back up first** what another firmware
has saved: ROXTECH does not read it, and may write over it.

## The source

Everything is in [`source/`](source): the firmware in `source/app`, the sounds in `source/samples`, the tests in `source/app/tests`. The platform under it is
[fm1-base](https://github.com/charlesvestal/fm1-base) at commit `a62027d`. [The workflow](.github/workflows/build.yml) builds the package from there, on GitHub.

## Versions

- **1.6.1**: `source/`, and [Roxtech 1.6.1](Roxtech%201.6.1): TAPE STOP on all the tracks takes half the work
- **1.6.0**: [Roxtech 1.6.0](Roxtech%201.6.0): the loop's pitch, on its own page
- **1.5.3**: [Roxtech 1.5.3](Roxtech%201.5.3): LOWPASS and TAPE STOP clean on all the tracks; new lettering
- **1.5.2**: [Roxtech 1.5.2](Roxtech%201.5.2): effects on many tracks at once no longer break up the sound, and cost less
- **1.5.1**: [Roxtech 1.5.1](Roxtech%201.5.1): an identity of its own, for The Firmware Hub; it plays and sounds as 1.5.0
- **1.5.0**: [Roxtech 1.5.0](Roxtech%201.5.0): effects and EQ on the layers; SYNTH and BASS clean by nature, with a DIRT knob
- **1.4.0**: [Roxtech 1.4.0](Roxtech%201.4.0): each of the four layers with its own page, knobs and mute
- **1.3.0**: [Roxtech 1.3.0](Roxtech%201.3.0): the laboratory. New screens, new lettering and a new manual; the sound is 1.2.0's
- **1.2.0**: [Roxtech 1.2.0](Roxtech%201.2.0): a new bass, LAYERS, and a mix with room for them
- **1.1.0**: [Roxtech 1.1.0](Roxtech%201.1.0): SYNTH, metal and acid, in the place of the granular engine
- **1.0.0**: [Roxtech 1.0.0](Roxtech%201.0.0): the first one

## Licence and credits

GPL-3.0-only. ROXTECH is made from ROXDRUM 1.9.9, a modified [MemCard 1.0.2](https://github.com/alb-bis/MemCard), by alb:bis, and is not an official MemCard release. It is built on
[fm1-base](https://github.com/charlesvestal/fm1-base) (Charles Vestal and others) and [felucca-bsp](https://github.com/hugelton/felucca-bsp) (Leo Kuroshita, Hügelton
Instruments). Its sounds are made with Plaits, Bigorna and X0X. All of it, sound by sound: [source/samples/CREDITS.md](source/samples/CREDITS.md). Not affiliated with M-VAVE.
