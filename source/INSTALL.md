```
ROXDRUM 1.9.9 for the M-VAVE FM-1
=================================

READ THIS FIRST
  This zip does not hold a ready-made .fwsc file: the FM-1's compiler could not be used where ROXDRUM was made, so it has
  never been compiled for the chip. GitHub does it for you, free. You get your own web page with an Install button.
  ROXDRUM has been tested on a real FM-1. You install it at your own risk.

WHAT IS HERE
  ROXDRUM-manual.pdf                    every page and control
  upload-to-github/roxdrum-source.zip   the firmware's source: do not unzip it
  upload-to-github/build.yml.txt        the instructions for GitHub
  LICENSE.txt                           GPL-3.0

1. BUILD IT (a browser is enough, also on a phone)
  a. Sign in at https://github.com, or make a free account.
  b. Open https://github.com/new
       Repository name: roxdrum      Public      tick "Add a README file"      Create repository
  c. Settings > Pages > Source: choose "GitHub Actions".
  d. Go back to the repository's Code page. Add file > Upload files: choose roxdrum-source.zip > Commit changes.
  e. Add file > Create new file. As its name type exactly:
         .github/workflows/build.yml
     Paste the whole text of build.yml.txt under it > Commit changes.
  f. Open the Actions tab and wait for the green mark.
     Red mark on "firmware": open it, download "build-log" if it is there, or copy the last lines, and ask for help.
     Red mark on "site" only: the firmware is built, but step c is missing. Do it, then Actions > the run > Re-run failed jobs.

  Your page:   https://YOUR-NAME.github.io/roxdrum/
  The file:    Actions > the run > Artifacts > roxdrum-firmware  (a zip with the .fwsc)

2. INSTALL IT (a computer with Chrome or Edge, and a USB data cable)
  a. If you want to keep what the FM-1 holds now, back it up first with its own tool. It may be lost.
     Breaks of your own that another firmware kept have to be loaded again: ROXDRUM keeps them in a place of its own.
  b. Leave the FM-1 on, with the music stopped, connected straight to the computer. Close other MIDI programs.
  c. Open your page > Install. Allow MIDI when the browser asks.
  d. Think about ticking "Also install m-bootloader": it gives a recovery menu (hold PLAY while switching on) even if a firmware
     does not start. It replaces M-VAVE's bootloader.
  e. The FM-1 shows INSTALLING, a city that lights up and a car on its way to the flag. Do not unplug it until it says DONE.
     If it stops halfway, plug it in again and press Install: it carries on.

3. FIRST TEST
  a. Press PLAY, turn on drums, break, pads and bass, and add a few effects.
  b. GLO twice. DROPOUTS must stay at 0, and CPU PEAK well under 100. Write them down.
  c. Save, switch off and on, and see that your project comes back.

GOING BACK
  "Back to the stock firmware", on the same page, puts M-VAVE's own firmware on the FM-1.

ROXDRUM is free software (GPL-3.0). What it is built from, and who made it, is on the last page of the manual.
It is not affiliated with M-VAVE.
