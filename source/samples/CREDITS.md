# Sample origins

Breaks come from freesound.org; the licence is the one shown on each sound's page.

| File | Source | Licence on the page | Note |
| --- | --- | --- | --- |
| breaks/Frantic_180.wav | https://freesound.org/people/shart69/sounds/372258/ | CC0 | from an "Amen Pack" |
| breaks/Flower_Gated_161.wav (first 2 bars) | https://freesound.org/people/SamplingSamTheMarylandMan/sounds/468518/ | CC0 | mashup of unnamed breaks |
| breaks/Amen_Remake_120.wav (first bar) | https://freesound.org/people/JapanYoshiTheGamer/sounds/576561/ | CC0 | remake made from scratch |
| breaks/Amen_Bar_Dolfeus_137.wav | https://freesound.org/people/Dolfeus/sounds/43389/ | CC0 | |
| breaks/Obsidian_168.wav (first 2 bars) | https://freesound.org/people/midge-f/sounds/810427/ | CC0 | made in Loopmix |
| breaks/Stunn18_189.wav | | | sent by the author of MemCard |
| fx/Ghost_Whispers.wav | https://freesound.org/people/IENBA/sounds/656439/ | CC0 | "ghost-whispers" by IENBA, sent by the author of MemCard; the fourth black key's sound |
| fx/D4CYMB38.wav | | | sent by the author of MemCard; the FX page's cymbal |

## Pads

The pads are synthesised: wavetables computed at start-up from the harmonic amplitudes, the loudness and the
grain of five pad samples (DREAM, CREAM, AIR, GLASS, CFVA), measured with `sketch/gen_syn.py`. No pad sample is in the firmware
or in this repository any more. The measured numbers are in `app/engine.h` and `sketch/syn_consts_*cycle.txt`.

The five analysed files were kept outside the repository. One of them is AIR:
`Air_Pad_Gs3_single_note.wav`, https://freesound.org/people/lerwickdj/sounds/246139/ (CC0, one note filtered out of a chord).
The others were `Dream_Pad_01_single_note.wav`, `Cream_Pad_01_single_note.wav`, `Dream_Pad_04_single_note.wav` and
`CFVA_Single_Note_B_03.wav`.

## Pad 22 (preset DAWN LAP)

`loops/Pad22_loop.wav` is a 3.9 s seamless loop (11025 Hz, cut from 4.0-8.5 s) of a pad by Lumifluidity, from the module
https://modarchive.org/index.php?request=view_by_moduleid&query=198838 . It is a whole D-minor cloud, not one note, so it is played as a
sample (ADPCM, about 21 KB) at its own pitch, not synthesised like the five above.

## Drums (drums/, ROXDRUM)

Short renders of X0X's 808 and 909 engines (https://github.com/charlesvestal/fm1-x0x, GPL-3.0-only), 22050 Hz mono, cut and faded. Those
are ports of 8W8 and 9W9 (athousanddetails, Gustavo Lima; GPL-3.0; the 909's hats and ride from ER-99, Matthew Cieplak, GPL-3.0). GPL-3.0-only.
The way steps are held to edit them, each track's own length and the pattern regeneration are ideas after EXS/MT4 by Exsiderurgica
(https://exsiderurgica.github.io/turing-groovebox-site/mt4/); no code or sound of it is used.

## Lettering

`app/racefont.h`: Anton, Copyright 2020 The Anton Project Authors, Tektur, Copyright 2023 The Tektur Project Authors, and Barlow Semi Condensed, Copyright 2017 The Barlow Project Authors, SIL Open Font
License 1.1 (https://openfontlicense.org), drawn by `sketch/gen_racefont.py`.

## Ideas

How BREAK is played follows CHOPPAH, by Laurens Profittlich (https://github.com/profikid/fm1-break-choppah, MPL-2.0). None of its code or samples is here.

The look of the screens owes ideas to three firmwares for the FM-1: AFFINE, by InigoHernandez (https://github.com/InigoHernandez/affine), JIANT FM, by
juanjiant-bit (https://github.com/juanjiant-bit/JIANT), and Mutable Dreams, by Kid Bunka (https://github.com/kidbee85-beep/mutable-dreams). None of their
code or drawings is here.

`breaks/grid/` holds the same breaks with each hit moved onto its sixteenth (app/tools/grid_breaks.py). They are what the firmware is built with; origin and terms are those of the files above.

## What came with MemCard

The six breaks, the effects in `fx/`, the voices in `vox/` and the pad in `loops/` are the files of MemCard 1.0.2, by alb-bis
(https://github.com/alb-bis/MemCard), unchanged; that repository is published under GPL-3.0-only. MemCard's list gives no source or licence of
their own for `breaks/Stunn18_189.wav`, `fx/D4CYMB38.wav`, the voices and the other effects in `fx/`, nor a licence for the pad: what is known
of them is what is written here. ROXDRUM added the drums in `drums/` and the retimed copies in `breaks/grid/`, and no other sound.
