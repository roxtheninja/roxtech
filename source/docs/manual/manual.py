"""The manual: manual.html and the PDF. usage: manual.py SHOTS_DIR FONTS_DIR OUT_DIR   (SHOTS_DIR: roxtech_host docs/manual/shots.txt DIR; FONTS_DIR: chakra.woff2,
chakra-semi.woff2, chakra-bold.woff2, Chakra Petch 400, 600, 700, by sketch/narrow.py; needs google-chrome). The version comes from app/app.h; the cover's picture, cover.jpg, is made by cover.py."""
import base64, pathlib, re, subprocess, sys
shots, fonts, out = map(pathlib.Path, sys.argv[1:4]); ROOT = pathlib.Path(__file__).resolve().parents[2]
VER = re.search(r'APP_VERSION "(.*?)"', (ROOT / "app/app.h").read_text())[1]
b64 = lambda p: base64.b64encode(pathlib.Path(p).read_bytes()).decode()
img = lambda n, cls="": f'<img class="scr {cls}" src="data:image/png;base64,{b64(shots / n)}">'
B = lambda *n: " + ".join(f'<b class="k">{x}</b>' for x in n)
def flask(size, cls="", bg=False):           # the sign: a flask, full, with the trefoil in it
    import math
    P = ""
    for k in range(3):
        a = math.radians(90 + 120 * k); pt = lambda r, d: f"{50 + r * math.cos(a + math.radians(d)):.1f} {74 + r * math.sin(a + math.radians(d)):.1f}"
        P += f'<path fill="#021002" d="M{pt(5.5, -30)}L{pt(16.5, -30)}A16.5 16.5 0 0 1 {pt(16.5, 30)}L{pt(5.5, 30)}A5.5 5.5 0 0 0 {pt(5.5, -30)}Z"/>'
    return (f'<svg class="{cls}" viewBox="0 0 100 100" width="{size}" height="{size}"><path d="M25 54H75L93 86Q96 96 86 96H14Q4 96 7 86Z"/><path fill="none" stroke="#53ff22" stroke-width="5" stroke-linejoin="round" d="M37 6V34L8 85Q4 95 14 95H86Q96 95 92 85L63 34V6"/>'
            f'<path d="M29 2H71V9H29Z"/>{P}<circle fill="#021002" cx="50" cy="74" r="3.4"/><circle cx="45" cy="43" r="3.2"/><circle cx="56" cy="33" r="2.4"/><circle cx="48" cy="21" r="1.9"/></svg>')
def rows(*r, cls=""): return f'<table class="{cls}">' + "".join(f"<tr><th>{a}</th><td>{b}</td></tr>" for a, b in r) + "</table>"
def knobs(*r): return '<div class="kn">' + "".join(f"<div><i>{n}</i>" + "".join(f"<span>{x}</span>" for x in k) + "</div>" for n, k in r) + "</div>"
AFTER = [0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14]
def keys(white, black, wc="", under=()):   # labels; a label that starts with * is lit
    f = lambda t: (' class="on"' if t[:1] == "*" else "", t.lstrip("*"))
    h = '<div class="keys">'
    for i in range(11):
        c, t = f(black[i] if i < len(black) else ""); h += f'<div{c or ""} style="left:{(AFTER[i] + 1) * 6.25 - 2.3}%"><em>{t}</em><u>{i + 1}</u></div>'
    h += "</div><div class='wk'>"
    for i in range(16):
        c, t = f(white[i] if i < len(white) else ""); h += f'<div{c}><em>{t}</em><u>{i + 1}</u></div>'
    h += "</div>"
    if under: h += '<div class="un">' + "".join(f"<span>{u}</span>" for u in under) + "</div>"
    return h
SC = "F G A Bb C *D E F G A Bb C *D E F G".split()
pages = []
def page(title, sub, body): pages.append((title, sub, body))
two = lambda a, b, cls="": f'<div class="two {cls}"><div>{a}</div><div>{b}</div></div>'
box = lambda t, b: f'<div class="box"><h4>{t}</h4>{b}</div>'

page("What it is", "A machine for dark techno", f"""
<p class="lead">ROXTECH turns the M-VAVE FM-1 into a groovebox for dark techno that you play live.</p>
<p>Four engines play together, each with its own page, its own sequence and four versions of it. One page, LIVE, is only for performing.</p>
{rows(("LOOPS", "Six industrial loops, sliced on the keys, with rolls, reverse and glitch under the fingers. Six slots for your own."),
("SYNTH", "Struck metal and acid lines, 25 sounds. Its sequences are made of random hits, and you decide how random they are."),
("BASS", "Eight synthesised sounds, from a clean sub to acid. 8 ready lines and 4 of yours. Play a line and it loops."),
("LAYERS", "Rumble, drone, pulse and steam: four things that play by themselves under the rest, each with its own sound and its own mute."),
("DRUMS", "8 tracks of two industrial kits, RUST and IRON, 8 patterns, accents and rolls."),
("SAMPLES", "11 effects, from a Geiger counter to a meltdown, tuned to the scale."), cls="big")}
<p class="chips"><span>16 effects, each on the tracks you choose</span><span>Build-ups</span><span>Mutes on the bar</span><span>7 scales in any key</span><span>Envelope, LFO and EQ for every engine</span><span>6 projects</span><span>MIDI clock in and out</span></p>
{box("New: this version, in the simulator", f"1.6.0 has been played on a real FM-1. This version has been tried in the simulator, which runs the same code. GLO, twice, shows how yours is doing.")}""")

KN = lambda n: f'<div class="knb"><i></i>{n}</div>'
BT = lambda n: f'<b class="k">{n}</b>'
PANEL = f'''<div class="pan"><div class="pl">{KN("MASTER")}{KN("SELECT")}{KN("PRESETS")}{KN("ALGORITHM")}{BT("OCT −")}{BT("OCT +")}</div>{img("live")}<div class="pr"><div>{KN("KNOB 1")}{KN("KNOB 2")}{KN("KNOB 3")}{KN("KNOB 4")}</div><div>{"".join(map(BT, ["FX", "SEL", "ENV", "LFO", "EDIT", "GLO"]))}</div><div>{"".join(map(BT, ["HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC"]))}</div></div></div>'''
page("The panel", "Everything you can touch", f"""{PANEL}
{keys([""] * 16, [""] * 11)}
<p class="small">White keys are numbered 1–16 and black keys 1–11, from the left.</p>
{two(rows((B("HOME"), "Next page: LIVE, DRUMS, LOOPS, SYNTH, BASS"), (B("SEL"), "The second set of knobs, and the second job of other buttons"), (B("PLAY") + " " + B("REC"), "Start and stop. Record"), (B("SEQ"), "Versions, scale and key"), (B("FX") + " " + B("EDIT"), "Effects. Mixer and equalizer"), (B("ENV"), "The four layers"), (B("LFO"), "Shape and movement of an engine")),
rows((B("ARP"), "The samples"), (B("SAVE"), "Projects"), (B("GLO"), "The legend: what each control does"), ("SELECT", "Length, or which engine"), ("PRESETS", "Pattern, loop, sound or line"), ("ALGORITHM", "Swing, snap, colour or bass sound"), ("KNOBS 1–4", "The four figures at the bottom")))}
<h3>Three habits worth having</h3>
{rows((B("GLO"), "Lost? Touch any control and the screen explains it, without changing the sound. GLO twice leaves"), (B("SEL"), "Tap it alone and the second set of knobs stays on until you tap it again"), (B("SEL", "HOME"), "Straight back to LIVE, from anywhere"))}
<p class="small">The screen always gives way to the sound: when the processor is busy, the pictures slow down first.</p>""")

page("Your first loop", "Five minutes, seven steps", f"""
<ol><li><b>Start.</b> Switch on. You are on LIVE. Press {B("PLAY")}: a dark song is ready, Reactor 4. For another, stop and press {B("SEL", "SAVE")}.</li>
<li><b>Drums.</b> Press {B("HOME")}. Turn PRESETS to choose a pattern, or change this one: black key 1 is the kick, and the white keys are its 16 steps.</li>
<li><b>Loops.</b> {B("HOME")} again. PRESETS changes the loop. Tap the white keys to play its slices; hold one and it repeats. Hold the black keys for rolls and effects.</li>
<li><b>Synth.</b> {B("HOME")}. PRESETS changes the sound. {B("SEL", "PLAY")} makes up a sequence of random hits: press it until you like one. Then turn knob 3, MUTATE, and it never stops changing.</li>
<li><b>Bass.</b> {B("HOME")}. A note a key. {B("REC")}, play a line, {B("REC")} again: it loops. PRESETS walks the ready ones.</li>
<li><b>Play it.</b> {B("SEL", "HOME")} goes back to LIVE. White keys 1–4 mute the engines; keys 13–16, the layers. {B("SEL")} and white key 15: a full build-up.</li>
<li><b>Keep it.</b> Stop, then tap {B("SAVE")}.</li></ol>
<div class="four">{img("drums")}{img("loops")}{img("synth")}{img("bass")}</div>
{two(box("Out of ideas?", f"{B('SEL', 'PLAY')} on DRUMS, SYNTH or BASS makes up something new. {B('SEL', 'ARP')} brings back what you had."), box("Make it move", "Build-ups are on LIVE, the sixteen effects on FX, and the four versions of each sequence on SEQ."))}""")

page("LIVE", "The page for performing", f"""
{two(img("live"), rows(("White 1–4", "Mute an engine"), ("White 5–12", "Mute a drum"), (B("SEL") + " + mute", "It waits for the next bar"), ("White 13–16", "Mute a layer, or bring one in"), (B("SEL") + " + white 13–15", "Build-ups. Again: called off"), (B("SEL") + " + white 16", "Held, it cuts the mix. Let go: it drops"), ("Black 1–11", "The samples")), "scr2")}
{keys(["LOOPS", "SYNTH", "BASS", "DRUMS", "KICK", "SNARE", "CLAP", "CL HAT", "OP HAT", "TOM", "PERC", "CYMB", "*RUMBLE", "*DRONE", "*PULSE", "*STEAM"], ["SAMPLE"] * 11)}
<p>The test tubes are the levels of the engines, two each, and the kick lights the burner under the flask. On a build-up it boils.</p>
<h3>Build-ups</h3><p>SELECT sets how long: 1, 2, 4 or 8 bars. They start on the next bar and end with a crash, everything back in. On keys 13–16 SEL is the build-ups, so the layers do not wait for the bar; on the mixer, SEL and white 6 mutes all four on the bar.</p>
<h3>Knobs</h3>{knobs(("KNOBS", ["Filter", "Space", "Echo", "BPM"]), ("WITH SEL", ["Loops level", "Synth level", "Bass level", "Drums level"]))}
<p class="small">The filter is off in the middle: left takes the highs away, right the lows.</p>""")

page("DRUMS", "Two industrial kits, sound by sound", f"""
{two(img("drums"), rows(("White 1–16", "The steps of the sound in hand. A tap puts one or takes it away"), ("Hold a step", "Knob 1 accent, knob 4 roll (x2 to x4)"), (B("SEL") + " + step", "Accent"), (B("SEL") + " + sound", "Mute that sound"), ("Black 10", "RUST or IRON. With SEL: all of them")), "scr2")}
{keys([""] * 16, ["KICK", "SNARE", "CLAP", "CL HAT", "OP HAT", "TOM", "PERC", "CYMB", "*COPY", "*KIT", "*FILL"])}
<p>RUST is round, driven and dirty; IRON is hard and sharp. Each sound can come from either. Black 9 copies this bar to the other; black 11, held, plays a fill.</p>
{rows(("PRESETS", "Pattern. In a song, 1–4 are its own: Main, Drive, Peak, Break. Then Broken, 2-Step, Electro, Half"), ("ALGORITHM", "Swing"), ("SELECT", "Length of the track, 1–32: each its own"), (B("OCT −") + " " + B("OCT +"), "Bar 1 or 2"), (B("SEL", "PLAY"), f"A new pattern, made up. {B('SEL', 'ARP')} brings the old one back"))}
{knobs(("THIS SOUND", ["Level", "Tune", "Decay", "Filter"]), ("SEL: ALL", ["Level", "Filter", "Reverb", "BPM"]))}""")

page("LOOPS", "Slices under your fingers", f"""
{two(img("loops"), "<p>Play the loop with your fingers. It keeps its pitch at any tempo; PITCH moves it, an octave each way, and each version A–D has its own. The lane that lights up is the slice you hear.</p>" + rows(("White, a tap", "Plays that slice, and the loop goes on from there until the next bar"), ("White, held", "The slice repeats, and knobs 1–4 change that key only"), ("Black, held", "A roll or an effect, while you hold it")), "scr2")}
{keys([""] * 5 + ["*"] + [""] * 10, ["ROLL 1/8", "ROLL 1/16", "ROLL 1/32", "REVERSE", "GLITCH", "HALF", "TAPE", "GATE", "RANDOM", "DUB", "*ERASE"])}
{knobs(("KEY HELD", ["Loop", "Pitch", "Start", "Mode"]), ("KNOBS", ["Level", "Filter", "Chaos", "Pitch"]), ("WITH SEL", ["Drive", "Reverb", "Delay", "Chorus"]))}
{rows(("PRESETS", "The six loops, and your own"), ("ALGORITHM", "Snap: slices wait for 1/16, 1/8 or nothing. With a key held: its fade"), ("SELECT", "Length of the take: 1, 2 or 4 bars. With SEL: a fill"))}
{rows(("COBALT 132", "Four on the floor, dry and tight"), ("CESIUM 134", "Broken kick, metal"), ("RADON 138", "Broken, with a deep hole in it"), ("THORIUM 145", "Two bars, restless"), ("POLONIUM 128", "Rolling, slow, heavy"), ("PLUTONIUM 145", "Two bars, half-time weight"), cls="tight col2")}
<p class="small">Modes: loop, ping-pong, reverse, one shot. SEL with a key held puts it back as it was. Black 11, held, erases the take as it passes. Chaos rearranges the loop by itself; past the middle it adds rolls.</p>""")

page("SYNTH", "Metal and acid, never the same twice", f"""
{two(img("synth"), "<p>Two machines on one page. <b>METAL</b> is struck: hard, dissonant hits, like a pipe or a sheet of iron. <b>ACID</b> is a line: a saw through a filter that squeals. PRESETS goes through the 20 of metal, and then the 5 of acid.</p><p><b>Every hit of the sequence throws its own dice</b>: another metal, harder or softer, longer or shorter, another note of the scale. So one sequence is many sounds.</p>", "scr2")}
<h3>Two knobs decide how random it is</h3>
{rows(("Knob 2, SCATTER", "How different the hits are from one another. 0: all of them are the sound in PRESETS. 100: anything can come"), ("Knob 3, MUTATE", "How often a hit throws its dice again as the loop comes round. 0: the loop repeats exactly. 25: something changes now and then. 100: it never repeats"), ("Knob 4, DIRT", "How distorted it is. 0: clean, even with five notes at once. 30: warm, where it starts. 100: all of it"))}
<p>Hear something you like while it mutates? Turn MUTATE to 0 and the loop stays as it is now. Then {B("SAVE")} keeps it, dice and all.</p>
<h3>Make a sequence</h3>
<ol><li><b>Let it do it.</b> {B("SEL", "PLAY")} makes two bars up, in your scale: sparse, broken, rolling, threes, machine or alive. Again: another one. {B("SEL", "ARP")}: the one before.</li>
<li><b>Or play it.</b> {B("REC")}, play some keys, {B("REC")}: it loops, in 1, 2, 4, 8 or 16 bars. The first key starts the loop, and the song if it is stopped. Up to 32 sounds.</li>
<li><b>Then shape it.</b> {B("SEL")} + knob 1, DECAY: dry or ringing. {B("SEL")} + knob 2, BITE: how hard the metal is, how much the acid squeals.</li></ol>
{knobs(("KNOBS", ["Level", "Scatter", "Mutate", "Dirt"]), ("WITH SEL", ["Decay", "Bite", "Reverb", "Delay"]))}
<p class="small">On screen: the piano shows the notes that sound, the bar under it the loop, a block a sound.</p>""")

page("SYNTH: the keys", "Tap for a hit, hold for a line", f"""
<p>Every white key is a degree of the scale, so nothing is out of key. The brightest are the root. <b>Keep a key down and it goes on by itself</b>, a line made of its own dice. The black keys 1–8 are the colour: what is built on that note. NOTE is alone and bare, CLUSTER is the ugly one.</p>
{keys(SC, ["NOTE", "OPEN", "CLUSTER", "TRIAD", "7TH", "9TH", "SUS2", "SUS4", "*NOTES", "*HOLD", "*CLEAR"])}
{rows(("Black 9, NOTES", "Every finger is a note, up to five at once"), ("Black 10, HOLD", "The key stays down when you let go: a line without hands"), ("Black 11, CLEAR", "Empties the loop. Again: it comes back"), ("ALGORITHM", "More colours. With SEL: as you play them, on 1/16, 1/8, 1/4, or LONG, where each sound goes on until the next"), ("SELECT", "Loop twice as long, or half. With SEL: key"), (B("SEL") + " + PRESETS", "Scale. Phrygian is the darkest place to start"))}
<h3>Four recipes</h3>
{rows(("Metal that answers the kick", "ANVIL or SHRAPNEL, SEL + PLAY until it is BROKEN, SCATTER 60, delay (SEL + knob 4)"), ("Acid that will not sit still", "TOXIC, SEL + PLAY until it is ROLLING, MUTATE 30, then BITE slowly to the top"), ("A machine left running", "CHAIN or CENTRIFUGE, HOLD, one key, SCATTER 80"), ("A break nobody can repeat", "Any sound, version D, MUTATE 100. Before the drop, back to 0"))}
{box("Shape", f"{B('LFO')} has wobble, tremolo, rate and sweep, in time. With {B('SEL')}: attack, release, tone and pump, which ducks the synth with the kick. Attack to the right softens the blow of the metal.")}""")

page("The 25 sounds", "In the order PRESETS goes through them", """
<p>Any loop can go through all of them: the notes stay, the material changes.</p>
""" + two(rows(("ANVIL", "Short, hard, dissonant: start here"), ("REBAR", "Brighter, it rings a little"), ("GIRDER", "Low and wide, a beam falling"), ("RIVET", "Very short, high"), ("SHRAPNEL", "Splinters, bright"), ("SCRAP", "Dirty, almost noise"), ("BELL JAR", "A cracked bell, long"), ("CONTROL ROD", "A clear tube, longer still"), ("GEIGER", "Clicks"), ("PLATE", "A sheet of iron, wide"), ("CORE", "Low and growling"), ("BUNKER", "Low, behind a wall"), ("FURNACE", "A rough, tuned roar")),
rows(("CHAIN", "Strikes on the 1/32 while held"), ("CENTRIFUGE", "The same, 1/64"), ("CONVEYOR", "The same, 1/16"), ("TURBINE", "Metal that hums and stays"), ("REACTOR", "A low hum, slow to come"), ("SIREN", "A tone that wavers"), ("MELTDOWN", "A drone tearing itself apart"), ("ACID", "The classic line"), ("TOXIC", "Tight, and it squeals"), ("CAUSTIC", "Open, driven hard"), ("SLUDGE", "Dark, slow filter"), ("ACID RAIN", "Double notes, 1/32")), "names") + """
<h3>Four families</h3>
""" + rows(("ANVIL to FURNACE", "Struck: a hit a note"), ("CHAIN to CONVEYOR", "In time with the song while the key is down"), ("TURBINE to MELTDOWN", "These stay: hold a key, for breaks"), ("ACID to ACID RAIN", "One line, one note at a time. Some slide into the next; the filter opens and closes by itself over eight bars")))

page("BASS", "Play lines and keep them", f"""
{two(img("bass"), f"<p>Every white key is one note, always in the scale. The last notes leave a trail over the liquid.</p><h3>Make a line</h3><ol><li>Press {B('REC')}. It waits for you.</li><li>Play. The first note starts the loop, and the song if it is stopped.</li><li>Press {B('REC')} again: it repeats, in 1, 2, 4, 8 or 16 bars.</li></ol>", "scr2")}
{keys(SC, ["SUB", "ACID", "SQUARE", "REESE", "*ACCENT", "*SLIDE", "*OCT −", "*OCT +", "*KEY/GR", "*HOLD", "*CLEAR"])}
<p>Black 1–4 choose the sound; <b>the same key again, its second one</b>. Press a key while another is down: it slides. Black 5–8 work while held. Black 9: your line stays in the key, or moves with the notes of SYNTH. CLEAR, again: it comes back.</p>
<p>{B("SEL", "PLAY")} makes up a line; {B("SEL", "ARP")} brings back the one before. {B("SEL", "EDIT")} shows it as steps: hold one and turn knobs 1–4 (note, length, accent and slide, octave).</p>
{rows(("PRESETS", "Kicks (it follows the loop's kick), Deep, Synco, Roll, Bounce, Offbeat, Rumble, Drone, and My Line 1–4"), ("ALGORITHM", "Sound. With SEL: notes on 1/16, 1/8, 1/4, or LONG"), ("SELECT", "Loop twice as long, or half. With SEL: key"))}
{knobs(("KNOBS", ["Level", "Cutoff", "Resonance", "Dirt"]), ("WITH SEL", ["Envelope", "Decay", "Drive", "Reverb"]))}""")

page("BASS: the sounds", "Eight, on four keys", f"""
<p>Black 1–4 are the first four. The same key again gives its second sound. ALGORITHM goes through all eight. In all but SUB, a steady sine keeps the lows and the rest is on top, so the bass is heard over the kick.</p>
{rows(("Black 1: SUB", "Clean and deep. CUTOFF gives it body"), ("Black 1 again: FM", "Iron: hard, and out of tune with itself. RESONANCE chooses the metal, in three steps"), ("Black 2: ACID", "A saw through a filter that squeals. ACCENT opens it more"), ("Black 2 again: FOLD", "A sine folded over itself: a growl. RESONANCE folds it further"), ("Black 3: SQUARE", "Hollow, old"), ("Black 3 again: GRIT", "Few bits, few samples"), ("Black 4: REESE", "Three saws that beat against each other"), ("Black 4 again: HOOVER", "Pulses whose width moves"))}
<h3>What the knobs mean</h3>
{rows(("CUTOFF", "How open, or how harsh, the sound is. It also breathes by itself, a little, over eight bars"), ("RESONANCE", "How sharp. On ACID, how much it squeals"), ("ENVELOPE, DECAY (SEL)", "How far each note opens it, and how long that takes. Short and far: acid. Long and near: a growl"), ("DIRT", "How distorted it is, on any of them. 0: clean. 30: where it starts. The level stays put"), ("DRIVE (SEL)", "An effect after it all, for when DIRT is not enough"))}
<h3>Three to try</h3>
{rows(("The classic", "ACID, CUTOFF 30, RESONANCE 80, ENVELOPE 65, DECAY 40, and SEL + PLAY until the line is good. Then only CUTOFF"), ("Under a hard kick", "FOLD, CUTOFF 55, ENVELOPE 60, notes off the beat"), ("A machine", "FM, RESONANCE 80, ENVELOPE 60, DECAY 45"))}""")

page("Playing and recording", "Fingers, steps and takes", f"""
<h3>What the white keys do</h3>
{rows(("LOOPS, SYNTH, BASS", "They play. There is nothing to program"), ("DRUMS", f"They are the 16 steps. {B('SEL', 'EDIT')} makes them play"))}
<h3>Play and stop</h3>
<p>{B("PLAY")} starts at the first bar of your loops. Again, and everything stops in a few milliseconds; only the echo and the reverb ring on.</p>
<h3>Record</h3>
{rows((B("REC"), "Counts one bar, then records. On SYNTH and BASS there is no count: it waits for your first note"), (B("REC") + " again", "Stops recording; the music goes on"), (B("SEL", "REC"), "Clears the engine. Again: it comes back"), (B("SEL", "ARP") + " on LIVE", "Undoes the take"))}
<p>REC keeps what you play on the engine on screen, with its length, over what is there. The samples go to a loop of their own of 2, 4, 8 or 16 bars ({B("SEL", "REC")} on LIVE sets it).</p>
{two(box("Always in time", "What you play a little early goes where it belongs and does not sound twice. A slice waits for the next sixteenth."), box("The guard", "If the processor gets too busy, the hits of SYNTH get shorter and fewer for a moment, and then the heaviest effects fade out, so that the sound does not break up. GLO, twice, shows how busy it is."))}""")

page("SEQ", "Four versions of everything", f"""
{two(img("seq"), rows(("White keys", "Four an engine: version A, B, C, D. While playing, it comes in at the next bar"), ("Black 1–4", "That version of all the engines at once"), ("Black 5–8", "Copy the version in hand there"), ("Black 9", "Sequence on or off. LOOPS: with the loop, or your slices alone"), ("Black 10", "The white keys play, or are steps"), ("Black 11", "Step and pitch back to normal")), "scr2")}
{keys("A B C D *A *B *C *D A B C D *A *B *C *D".split(), ["ALL A", "ALL B", "ALL C", "ALL D", "COPY A", "COPY B", "COPY C", "COPY D", "*ON/OFF", "*PLAY/ST", "*RESET"], under=("LOOPS", "SYNTH", "BASS", "DRUMS"))}
{knobs(("KNOBS", ["Length", "Grid", "Pitch", "BPM"]), ("WITH SEL", ["Swing", "On, off", "Scale", "Key"]))}
{rows(("SELECT", "Which engine"), ("PRESETS", "Scale: Minor, Phrygian, Dorian, Harmonic minor, Phrygian dominant, Major, Mixolydian"), ("ALGORITHM", "Key. The white key D is always the root"))}
<p class="small">Try different lengths on each engine: 12 steps of hats against 16 of kick drift against each other.</p>""")

FXN = "Lowpass,Hipass,Sweep,Phaser,Drive,Crush,Reverb,Delay,Gate 8,Gate 16,Pump,Freeze,Roll 8,Roll 16,Reverse,Tape stop".split(",")
page("FX", "Sixteen effects, each on its tracks", f"""
{two(img("fx"), rows(("White keys", "One effect each. A tap: on or off. Held: only while you hold it"), ("Black 1–5", "The tracks it goes to: LOOPS, SYNTH, BASS, DRUMS, SAMPLES. Lit: it goes there"), ("Black 6", "LAYERS, the four together"), ("Black 7", "All the tracks, or none"), ("Black 11", "Every effect off")), "scr2")}
{keys([x.upper() for x in FXN], ["LOOPS", "SYNTH", "BASS", "DRUMS", "SAMPLES", "LAYERS", "*ALL", "", "", "", "*ALL OFF"])}
<p>Hold an effect and press the black keys to choose its tracks: it stays on when you let go. With nothing held, they change the last one you touched.</p>
<p>From an engine, FX opens on it: the white keys are the effects of that engine only. From LIVE, each effect goes to the tracks you gave it. SELECT chooses the engine for the keys and the knobs, or ALL.</p>
{knobs(("KNOBS", ["Chorus", "Reverb", "Delay", "Drive"]), ("WITH SEL", ["Filter", "Level", "Low", "High"]))}
{box("For the dark", "Reverb and Freeze on SYNTH alone, held for a bar, then Tape stop on everything. Crush on LOOPS turns metal into sand.")}""")

page("Samples", "Eleven sounds from inside the plant", f"""
{two(img("samples"), f"<p>{B('ARP')} opens them.</p>" + rows(("Black 1–11", "Choose one and play it. Again: it stops"), ("White keys", "Play it at the notes of the scale. D: as recorded"), (B("SEL") + " + black", "Back to how it was recorded"), (B("REC"), "Records them, with their notes, in the free loop")), "scr2")}
{keys(SC, ["GEIGER", "SIREN", "IMPACT", "SUB DROP", "REVERSE", "STEAM", "SCRAPE", "RADIO", "GROWL", "GHOST", "MELTDOWN"])}
{knobs(("EACH ONE", ["Level", "Tune", "Length", "Filter"]), ("SEL: ALL", ["Reverb", "Delay", "Drive", "Chorus"]))}
<p class="small">The first set belongs to each sample; the second to all of them.</p>
<h3>Your own loops</h3><p>Six more loops of up to 3.3 seconds each can be loaded over USB, from the page the installer's site links to, with the music stopped. They come after PLUTONIUM on LOOPS.</p>""")

page("LAYERS", "What plays under the rest", f"""
{two(img("layers"), f"<p>Press {B('ENV')}. Four things play by themselves, in the key and the tempo of the song, and leave room for the kick. White keys 1–4, or SELECT, choose one; the knobs are its own. At LEVEL 0 it is not there.</p>" + rows(("White 1–4", "Choose a layer"), ("White 13–16", "Mute it, or bring it in"), (B("SEL") + " + white 1–4", "Its sound as it was at first")), "scr2")}
{rows(("RUMBLE", "What a big room gives back of the kick: low, between one kick and the next. It steps aside when the bass plays"), ("DRONE", "Two pieces of metal that hum on the root and never agree. They move very slowly"), ("PULSE", "A small muted sound in threes over the four. Its notes change every eight bars"), ("STEAM", "Air: noise that opens and closes over four bars, broken up in time"))}
<h3>Knobs</h3>{knobs(("RUMBLE", ["Level", "Tune", "Length", "Dirt"]), ("DRONE", ["Level", "Tune", "Clash", "Bite"]), ("PULSE", ["Level", "Tune", "Length", "Rate"]), ("STEAM", ["Level", "Colour", "Reso", "Chop"]), ("ALL, WITH SEL", ["Reverb", "Echo", "Pan", "Pump"]))}
<p>TUNE goes twelve semitones each way, 50 is the root. CLASH is how far apart the two metals are. RATE is how close together the pulses come. CHOP breaks the steam up. PUMP ducks the layer with the kick.</p>
{rows(("A build without drums", "Mute DRUMS on LIVE. Raise DRONE and STEAM for eight bars, then bring the drums back"), ("A heavier floor", "RUMBLE at 60 and a bass with mids, FOLD or FM: the lows are the rumble's"))}
<p class="small">On LIVE they are white keys 13–16; on the mixer, one channel for the four. They are saved with the project. {B('FX')} from here opens the effects on them, and on the EQ they are a track more: always the four together. FILTER, SPACE, CUT and the build-ups on LIVE reach them too. If the guard has to help, they are among the first to go.</p>""")

page("Shape and mix", "Envelope, LFO, mixer and equalizer", f"""
<div class="four">{img("lfo")}{img("env")}{img("mixer")}{img("eq")}</div><div class="four cap"><span>{B("LFO")}</span><span>{B("LFO")}, with SEL</span><span>{B("EDIT")}</span><span>{B("EDIT")} twice</span></div>
<h3>Envelope: LFO, with SEL</h3>{knobs(("LOOPS", ["Attack", "Decay", "Rate", "Pump"]), ("SYNTH", ["Attack", "Release", "Tone", "Pump"]), ("BASS", ["Cutoff", "Reso", "Envelope", "Decay"]), ("DRUMS", ["Attack", "Decay", "Tune", "Punch"]))}
<h3>LFO</h3>{knobs(("ALL OF THEM", ["Wobble", "Tremolo", "Rate", "Sweep"]))}
<p class="small">Wobble is the pitch, tremolo the level, sweep the filter; the rate is in time. SELECT changes the engine, and the white keys play it.</p>
<h3>Mixer</h3>{knobs(("KNOBS", ["Loops", "Synth", "Bass", "Drums"]), ("WITH SEL", ["Samples", "Main", "Glue", "Layers"]))}
<p>White keys 1–6 mute; 6 is the four layers at once. GLUE is a compressor on the whole mix, with the pump of techno: at each kick the rest gives way and comes back in time. With no kick from DRUMS, the lows of the loop push the bass and the synth. 40 is where it starts, 100 is a lot, 0 is off. The lamps beside MAIN show how much it holds back.</p>
<h3>Equalizer</h3><p>Low, mid, high and a filter for each track, or for all: SELECT chooses. 50 is flat.</p>""")

page("Projects", "Six, on one button", f"""
{two(img("projects"), "<p>Each project keeps everything: sequences, dice, sounds, effects, mix, tempo and scale.</p>" + rows(("Tap " + B("SAVE"), "Saves the open project"), ("Hold " + B("SAVE"), "Shows the six, and the keys below"), (B("SEL", "SAVE"), "A new project, in the first empty place, with a dark song in it. Again: the next one")), "scr2")}
{keys([f"*OPEN {i}" for i in range(1, 7)], [f"SAVE {i}" for i in range(1, 7)])}
<h3>Nothing by surprise</h3>
<ul><li>If you would lose changes, or write over another project, it asks you to press the key again.</li><li>Saving silences the sound for a moment, so while the music plays a tap waits for STOP: the button blinks until then. Opening waits too.</li><li>If the power goes in the middle of a save in projects 2–6, the copy before is still there.</li><li>The last project you used opens when you switch on.</li><li>What another firmware saved is not read, and may be written over: back it up first.</li></ul>
{box("For a set", "Changing project needs a stop. For songs that must run into each other, use the four versions A–D of one project.")}""")

SG = re.findall(r'\{"([^"]+)", (\d+), (\d+), (\d+), (\d+), (\d+), BS_(\w+),', (ROOT / "app/songs.h").read_text())
PR = re.findall(r'^    \{"([A-Z -]+)", +[0-9.]+f,', (ROOT / "app/synth.h").read_text(), re.M)
LN = ["Cobalt", "Cesium", "Radon", "Thorium", "Polonium", "Plutonium"]; NT = "D D# E F F# G G# A A# B C C#".split(); SCN = ["minor", "phrygian", "dorian", "harm. minor", "phryg. dom."]
assert len(SG) == 12 and len(PR) == 25
page("Twelve dark songs", "To start from, or to take apart", f"""
<p>The first time you switch on after installing, Reactor 4 is open. Change a song, save it, and it is yours. An empty place holds a song.</p>
{rows(("Hold " + B("SAVE") + " + white 1–6", "Opens that place: your project, or its song if it is empty"), ("Hold " + B("SAVE") + " + PRESETS", "Goes through the twelve songs, and an empty one"), ("Hold " + B("SAVE") + ", " + B("REC") + " twice", "The first six songs in the six places. It erases what they had"), (B("SEL", "SAVE"), "The next song"))}
<table class="songs"><tr><th></th><th>SONG</th><th>BPM</th><th>KEY</th><th>LOOP</th><th>SYNTH</th><th>BASS</th></tr>""" + "".join(f"<tr><td>{i + 1}</td><td><b>{n.title()}</b></td><td>{b}</td><td>{NT[int(r)]} {SCN[int(s)]}</td><td>{LN[int(l)]}</td><td>{PR[int(p)].title()}</td><td>{bs.title()}</td></tr>" for i, (n, b, r, s, l, p, bs) in enumerate(SG)) + f"""</table>
<h3>Four versions of each</h3><p>A the groove. B the drive, with more drums. C the peak. D the break: few drums, and keys held down that play by themselves. On SEQ, black keys 1–4 change all the engines at the next bar.</p>
{box("Your own work is safe", "A song opens in an empty place. If all six are in use, a tap of SAVE asks before it writes over one.")}""")

page("MIDI", "Clock and channels", f"""
{two(img("midi"), f"<p>{B('SEL', 'SEQ')} opens it.</p>" + rows(("CLOCK", "FOLLOW a clock that comes over USB or the MIDI jack, 80–220 BPM. SEND one over USB. Or OFF"), ("PLAY/STOP", "Obey, or send, start and stop"), ("OFFSET", "−20 to +20 ms, to line it up by ear"), ("NOTES", "Play the engines from outside")), "scr2")}
<ul><li>With the other machine already running, PLAY waits and comes in on its next bar.</li><li>If the clock is lost, the music goes on at the same tempo.</li><li>The FM-1 has no MIDI out jack: clock goes out over USB only.</li></ul>
<h3>Channels</h3><p>With SEL, a channel for each engine: 1–16, OFF, or THE REST. These are the first ones:</p>
{rows(("3 · LOOPS", "From C1 (36), one a slice"), ("the rest · SYNTH", "A note is a sound, in the colour chosen"), ("2 · BASS", "Any note"), ("10 · DRUMS", "35, 36 kick · 38, 40 snare · 39 clap · 42, 44 closed hat · 46 open hat · 41–47 odd toms · 37, 56 perc · 49, 51 cymbal"))}""")

page("SEL, all in one place", "The second job of each control", rows((B("SEL") + " tapped", "Keeps the second set of knobs until the next tap"), (B("SEL", "HOME"), "Straight to LIVE"), (B("SEL", "SEQ"), "MIDI"), (B("SEL", "EDIT"), "White keys: steps or play. SYNTH: colours or notes · BASS, LOOPS: see the steps"), (B("SEL", "SAVE"), "New project with a song. Again: the next song"), (B("SEL", "REC"), "Clear the sequence. Again: it comes back. On LIVE: length of the samples' loop"), (B("SEL", "PLAY"), "DRUMS: a new pattern · SYNTH: a new sequence · BASS: a new line"), (B("SEL", "ARP"), "LIVE: undo the take · DRUMS: pattern before · SYNTH: sequence before · LOOPS: hold · BASS: line before"), (B("SEL") + " + mute", "LIVE (white 1–12), mixer: wait for the bar"), (B("SEL") + " + white 13–16", "LIVE: ROLL, SWEEP, FULL, CUT"), (B("SEL") + " + step", "DRUMS: accent"), (B("SEL") + " + PRESETS", "SYNTH, BASS: scale"), (B("SEL") + " + SELECT", "SYNTH, BASS: key · LOOPS: a fill"), (B("SEL") + " + ALGORITHM", "SYNTH, BASS: LONG, 1/16, 1/8, 1/4"), (B("SEL") + " + OCT − +", "With the keys on PLAY: SYNTH a semitone down or up")) +
f'<div class="four g2">{img("legend")}{img("system")}</div><div class="four cap g2"><span>{B("GLO")}: the legend</span><span>{B("GLO")} twice: the machine</span></div>')

page("Installing", "And what to check afterwards", f"""
<p>You need the FM-1, a USB data cable, and Chrome or Edge on a computer. What the FM-1 holds now may be lost: back up first if your firmware can.</p>
<ol><li>Leave the FM-1 switched on, music stopped, and connect it straight to the computer.</li><li>Open the install page, or the installer of your firmware hub with the .fwsc file, press Install and allow MIDI.</li><li>The test tubes fill as it is written. Do not unplug it or switch it off until it says DONE. If the cable drops, the screen says USB LOST: plug it in again and it carries on.</li></ol>
<h3>First check, five minutes</h3>
<ul><li>Play Reactor 4 for a minute, and change version on SEQ (black 1–4).</li><li>On SYNTH, turn SCATTER and MUTATE to 100, and SEL + knobs 1 and 2 to the top. On ENV, the four layers to 100.</li><li>GLO twice: DROPOUTS must stay at 0, and CPU PEAK well under 100. Write them down, with GUARD.</li><li>Save, switch off and on, and see that your project comes back.</li></ul>
<h3>A safety net</h3><p>The installer offers m-bootloader. With it, holding PLAY while switching on opens a recovery menu, even if a firmware will not start. It is worth having. It replaces M-VAVE's bootloader. <b>Back to the stock firmware</b>, on the same page, puts M-VAVE's own firmware back.</p>
<h3>If something is wrong</h3>
{rows(("The FM-1 is not found", "Close other tabs and apps that use MIDI, and try another cable"), ("It stopped halfway", "Unplug, plug in again and press Install: it carries on"), ("The sound breaks up", "GLO twice: write down CPU PEAK, DROPOUTS and GUARD"), ("It crashed", "Do not switch it off: “Report a problem” on the page reads the crash record"))}
<p class="small">You install it at your own risk, without warranty.</p>""")

page("Facts", "In figures", rows(("Version", VER), ("Audio", "Computed at 22.05 kHz, played at 44.1 kHz, stereo"), ("Tempo", "80–220 BPM"), ("Synth", "25 sounds, METAL (FM) and ACID (saw and filter); up to 14 hits at once"), ("Bass", "8 sounds"), ("Layers", "4, each with 8 knobs and a mute; effects and EQ for the four"), ("Sequences", "Drums: 32 steps. Loops: 4 bars. Synth: 32 sounds, bass: 40 notes, up to 16 bars. 4 versions each"), ("Drums", "8 tracks, 8 patterns, 2 kits"), ("Loops", "6 built in, 6 slots of 3.3 s"), ("MIDI in", "USB and TRS jack: notes, clock, start, stop, continue, song position"), ("MIDI out", "USB: clock, start, stop"), ("State", "1.5.0 played on a real FM-1; this version, in the simulator"), ("Not in it", "Sampling from the FM-1 itself, changing project without stopping, MIDI notes out, control changes")) + """
<h3>Credits</h3><div class="cred">
<p>ROXTECH is made from ROXDRUM 1.9.9, which is a modified MemCard 1.0.2 by alb:bis, and is not an official MemCard release. It is built on fm1-base (Charles Vestal and others) and felucca-bsp (Leo Kuroshita, Hügelton Instruments). How LOOPS is played follows CHOPPAH, by Laurens Profittlich.</p>
<p>The sounds were made for ROXTECH from three open sources: Plaits, by Émilie Gillet (Mutable Instruments, MIT licence), the industrial recipes of Bigorna, by Nuno Zimas (GPL-3.0), and the drums of X0X (Charles Vestal, after 8W8 and 9W9 by athousanddetails and ER-99 by Matthew Cieplak, GPL-3.0). The reference for the mood is MT4, by Exsiderurgica: no code or sound of it is used. The sequence that drifts and can be held is the idea of the Turing Machine, by Music Thing Modular. The look owes ideas to AFFINE, JIANT FM and Mutable Dreams.</p>
<p>Lettering: Chakra Petch, SIL Open Font License. ROXTECH is free software under the GPL-3.0; its source is at github.com/roxtheninja/roxtech. M-VAVE and FM-1 are trademarks of their owners. ROXTECH is not affiliated with M-VAVE.</p></div>""")

CSS = """@page{size:148mm 210mm;margin:0}*{box-sizing:border-box}body{margin:0;background:#020a02;color:#cfe9c4;font:400 8.5pt/1.32 Chakra;-webkit-print-color-adjust:exact}
section{width:148mm;height:210mm;padding:33mm 12mm 0;position:relative;overflow:hidden;page-break-after:always;background:radial-gradient(90mm 60mm at 85% 0,#0f4d0a 0,#041a04 55%,transparent 80%),linear-gradient(#020a02,#010501 70%,#052405)}
section>svg.bg{position:absolute;right:-7mm;top:-9mm;fill:#39ff14;opacity:.17;transform:rotate(9deg)}
header{position:absolute;left:12mm;top:12mm}header svg{fill:#53ff22;position:absolute;left:0;top:1mm}h1{font:700 21pt/1 Chakra;color:#eaffdc;margin:0 0 1.5mm 11mm;text-transform:uppercase;letter-spacing:.5pt}h2{font:400 9pt/1 Chakra;color:#53ff22;margin:0 0 0 11mm}
h3{font:700 8.6pt/1 Chakra;color:#53ff22;text-transform:uppercase;margin:4mm 0 1.6mm}h4{font:700 9pt/1.1 Chakra;color:#8dff5a;margin:0 0 1mm}
p{margin:0 0 2mm}.lead{font:600 12.5pt/1.25 Chakra;color:#eaffdc}.small{font-size:7.4pt;color:#8fb881;margin-top:1.6mm}
table{width:100%;border-collapse:collapse;margin:0 0 2mm}th{text-align:left;font-weight:600;color:#8dff5a;width:31%;vertical-align:top;padding:.9mm 2mm .9mm 0}td{vertical-align:top;padding:.9mm 0}tr{border-bottom:.2mm solid #14501080}
.big th{font:700 10.5pt/1.2 Chakra;width:24%;padding:2mm 0}.big td{padding:2mm 0}.two{display:flex;gap:5mm}.two>div{flex:1}.two th{width:38%}.scr2>div:first-child{flex:0 0 46mm}.names th{width:42%}
.tight th{width:36%}.tight td,.tight th{padding:.5mm 0}
.scr{width:46mm;height:46mm;image-rendering:pixelated;border:.4mm solid #2fae14;border-radius:1.2mm;display:block}.four{display:flex;gap:3mm;margin:2mm 0 1mm}.four .scr{width:28.7mm;height:28.7mm}.four.g2 .scr{width:36mm;height:36mm}.cap span{width:28.7mm;text-align:center;font-size:7.4pt}.cap.g2 span{width:36mm}
b.k{font:600 6.6pt/1 Chakra;color:#eaffdc;background:#1a6a10;border-radius:.8mm;padding:.5mm 1.3mm;white-space:nowrap;display:inline-block}b{color:#eaffdc}
ol{list-style:none;counter-reset:n;margin:0 0 2mm;padding:0}ol li{counter-increment:n;position:relative;padding:0 0 1.8mm 7mm}ol li:before{content:counter(n);position:absolute;left:0;top:.2mm;width:4.6mm;height:4.6mm;border-radius:.8mm;background:#53ff22;color:#021002;font:700 8pt/4.6mm Chakra;text-align:center}
ul{margin:0 0 2mm;padding:0 0 0 4mm}ul li{margin:0 0 1mm}ul li::marker{color:#53ff22}
.box{background:#0a2f08;border-left:.8mm solid #53ff22;border-radius:0 1mm 1mm 0;padding:2.6mm 3mm;margin:2.5mm 0}.chips span{display:inline-block;background:#0f4a0b;color:#d9ffc9;border-radius:.8mm;padding:.6mm 1.8mm;margin:0 1.2mm 1.2mm 0;font-size:7.6pt}
.keys{position:relative;height:16.5mm;margin-top:3mm}.keys>div{position:absolute;top:0;width:4.6%;height:15.5mm;border-radius:1mm;background:linear-gradient(#2a8f19,#125c0b);color:#eaffdc}.wk{display:flex;gap:.5mm;margin-bottom:3mm}.wk>div{flex:1;height:17mm;border-radius:1mm;background:linear-gradient(#58f02a,#26a012);position:relative;color:#021002}
.keys .on,.wk .on{background:linear-gradient(#eaffdc,#a9f58a);color:#021002}.keys em,.wk em{position:absolute;left:0;right:0;bottom:4mm;height:12mm;writing-mode:vertical-rl;transform:rotate(180deg);font:700 6.3pt/1 Chakra;margin:auto;text-align:left;white-space:nowrap;display:flex;align-items:center}.keys em{bottom:3.6mm;height:11.4mm}
.keys u,.wk u{position:absolute;bottom:.9mm;left:0;right:0;text-align:center;font:600 5pt/1 Chakra;text-decoration:none;opacity:.8}.un{display:flex;margin:-2mm 0 2mm}.un span{flex:1;text-align:center;font:600 7pt Chakra;color:#8dff5a}
.kn{margin:2mm 0 2.5mm}.kn>div{display:flex;gap:3mm;align-items:flex-end;margin-bottom:1.6mm}.kn i{width:18mm;font:700 6.6pt/1.6 Chakra;color:#53ff22}.kn span{flex:1;font-weight:600;font-size:7.8pt;line-height:1.25;border-bottom:.45mm solid #2fae14;color:#eaffdc}
.pan{display:flex;gap:3mm;align-items:center;margin-top:-4mm}.pan .scr{width:30mm;height:30mm}.pl{width:32mm;display:grid;grid-template-columns:1fr 1fr;gap:1mm;justify-items:center}.pr{flex:1}.pr>div{display:flex;justify-content:space-between;margin-bottom:2.4mm}.pr .k{width:9.2mm;text-align:center;padding:1.3mm 0}
.knb{font:600 5.6pt/1 Chakra;color:#8dff5a;text-align:center}.knb i{display:block;width:8mm;height:8mm;border-radius:50%;margin:0 auto .8mm;border:.5mm solid #53ff22;background:linear-gradient(#53ff22,#53ff22) 50% 0/.6mm 3mm no-repeat #041a04}
.songs th{color:#53ff22;font:700 7pt Chakra;width:auto}.songs td,.songs th{padding:.65mm 1mm .65mm 0;font-size:7.9pt}.cred{font-size:7.3pt;line-height:1.38;color:#a9cc9c}
footer{position:absolute;left:12mm;right:12mm;bottom:5mm;font:400 7.4pt Chakra;color:#8fb881;display:flex;justify-content:space-between}
.toc th{width:12%;color:#53ff22}.toc td b{display:inline-block;width:46mm}section.cover{padding:15mm 0 0;text-align:center;background:#000}.cover img{position:absolute;inset:0;width:148mm;height:210mm;object-fit:cover}
.cover h1{position:relative;font:700 58pt/1 Chakra;letter-spacing:3pt;margin:0 0 3mm;color:#eaffdc;text-shadow:0 0 9mm #39ff1480}.cover p{position:relative;font:400 11.5pt Chakra;color:#a9f58a;margin:0}.cover p.v{position:absolute;left:0;right:0;bottom:8mm;font-size:9pt;color:#8fb881}"""
face = lambda n, f, w: f"@font-face{{font-family:{n};font-weight:{w};src:url(data:font/woff2;base64,{b64(fonts / f)})}}"
H = f'<!DOCTYPE html><meta charset="utf-8"><title>ROXTECH {VER} manual</title><style>{face("Chakra", "chakra.woff2", 400)}{face("Chakra", "chakra-semi.woff2", 600)}{face("Chakra", "chakra-bold.woff2", 700)}{CSS}</style>'
H += f'<section class="cover"><img src="data:image/jpeg;base64,{b64(ROOT / "docs/manual/cover.jpg")}"><h1>ROXTECH</h1><p>Dark techno groovebox for the M-VAVE FM-1</p><p class="v">Manual · version {VER}</p></section>'
H += f'<section>{flask(190, "bg")}<header>{flask(26)}<h1>Contents</h1><h2>Play first, read later</h2></header>' + '<table class="toc">' + "".join(f"<tr><th>{i + 3}</th><td><b>{t}</b> {s}</td></tr>" for i, (t, s, _) in enumerate(pages)) + f"</table><footer><span>ROXTECH {VER}</span><span>2</span></footer></section>"
for i, (t, s, b) in enumerate(pages): H += f'<section>{flask(190, "bg")}<header>{flask(26)}<h1>{t}</h1><h2>{s}</h2></header><main>{b}</main><footer><span>ROXTECH {VER}</span><span>{i + 3}</span></footer></section>'
out.mkdir(parents=True, exist_ok=True); h = out / "manual.html"; h.write_text(H)
subprocess.run(["google-chrome", "--headless", "--no-sandbox", "--disable-gpu", "--no-pdf-header-footer", f"--print-to-pdf={out / 'ROXTECH-manual.pdf'}", h.resolve().as_uri()], check=True, capture_output=True)
print(len(pages) + 2, "pages")
