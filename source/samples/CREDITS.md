# Sample origins

Every sound here was made for ROXTECH with `sketch/gen_sounds.py`, from three open sources. No recording, sample pack or other firmware's sample is in it.

| Files | Made from | Licence |
| --- | --- | --- |
| `textures/` (hum, iron, choir, glass, growl, static, machine, geiger) | [Plaits](https://github.com/pichenettes/eurorack), rendered offline with `sketch/plr.cc`, and the industrial recipes of [Bigorna](https://github.com/nzimas/bigorna), layered and processed | MIT; GPL-3.0-only |
| `loops/` (cobalt, cesium, radon, thorium, polonium, plutonium) | patterns written for ROXTECH, played with Plaits, Bigorna and X0X sounds | MIT; GPL-3.0-only |
| `fx/` (the eleven effects and the crash) | Plaits, Bigorna and noise from the script itself | MIT; GPL-3.0-only |
| `drums/` (RUST and IRON) | X0X's 909 and 808, and Bigorna's metal, driven and cut | GPL-3.0-only |

The files themselves are published with ROXTECH under GPL-3.0-only.

- **Plaits**: Copyright 2016 Emilie Gillet (emilie.o.gillet@gmail.com), MIT licence, below.
- **Bigorna**: Nuno Zimas, GPL-3.0-only. Its recipes were run on a computer ; none of its code is in the firmware.
- **X0X** (https://github.com/charlesvestal/fm1-x0x), GPL-3.0-only: ports of 8W8 and 9W9 (athousanddetails, Gustavo Lima; GPL-3.0; the 909's hats and ride from
  ER-99, Matthew Cieplak, GPL-3.0). `sketch/x0x/` holds the renders ROXTECH's kits start from.

## Ideas

- The reference for the sound is MT4, by Exsiderurgica (https://exsiderurgica.github.io/turing-groovebox-site/mt4/). No code or sound of it is used: it is not published with a
  licence that allows it.
- A sequence that drifts and can be held is the idea of the Turing Machine, by Music Thing Modular. No code of it is here.
- How LOOPS is played follows CHOPPAH, by Laurens Profittlich (https://github.com/profikid/fm1-break-choppah, MPL-2.0). None of its code or samples is here.
- The look owes ideas to AFFINE (InigoHernandez), JIANT FM (juanjiant-bit) and Mutable Dreams (Kid Bunka). None of their code or drawings is here.

## Lettering

`app/racefont.h`: Black Ops One, Copyright 2022 The Black-Ops Project Authors, Tektur, Copyright 2023 The Tektur Project Authors, and Barlow Semi Condensed, Copyright 2017 The
Barlow Project Authors, SIL Open Font License 1.1 (https://openfontlicense.org), drawn by `sketch/gen_racefont.py`.

## The MIT licence of Plaits

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without
restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom
the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE
AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
