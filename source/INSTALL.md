# Installing ROXTECH

1.5.0 has been played on a real FM-1; the newest version, so far, in the simulator. You install it at your own risk, without warranty.

You need the FM-1, a USB data cable, and Chrome or Edge on a computer. What the FM-1 holds now may be lost: back it up first with its own tool.

1. Leave the FM-1 on, with the music stopped, connected straight to the computer. Close other MIDI programs.
2. Open the install page, https://roxtheninja.github.io/roxtech/install/ , and allow MIDI when the browser asks.
3. Think about ticking "Also install m-bootloader": it gives a recovery menu (hold PLAY while switching on) even if a firmware does not start. It replaces M-VAVE's bootloader.
4. The test tubes fill as it is written. Do not unplug it until it says DONE. If it stops halfway, plug it in again and press Install: it carries on.

Without the page: `python3 base/tools/fm1_install.py roxtech-1.6.0.fwsc`, from fm1-base.

## First check

1. Play Reactor 4 for a minute; change version on SEQ (black keys 1-4).
2. On SYNTH turn SCATTER and MUTATE to 100, and SEL + knobs 1 and 2 to the top. Go through PRESETS: METAL first, ACID the last five.
3. GLO twice. DROPOUTS must stay at 0, and CPU PEAK well under 100. Write them down, with GUARD.
4. Save, switch off and on, and see that your project comes back.

"Back to the stock firmware", on the same page, puts M-VAVE's own firmware back.
