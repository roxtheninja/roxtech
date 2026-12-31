#!/usr/bin/env python3
"""ROXTECH's sounds, made offline: samples/{textures,loops,fx,drums}/*.wav. The firmware is built from those files, not from this script.

    gen_sounds.py PLR BIGORNA_OUT SAMPLES_DIR        (needs numpy and scipy)

PLR: sketch/plr.cc built against Plaits (Emilie Gillet, MIT). BIGORNA_OUT: what `build/host render DIR 8` of Bigorna (Nuno Zimas, GPL-3.0-only)
writes: every recipe of its patch generator, eight seeds. The drums of X0X (GPL-3.0-only) are read from sketch/x0x."""
import pathlib, subprocess, sys
import numpy as np
import scipy.io.wavfile as wavfile
from scipy.signal import butter, sosfilt, resample_poly

PLR, BIG, OUT = sys.argv[1], pathlib.Path(sys.argv[2]), pathlib.Path(sys.argv[3])
X0X = pathlib.Path(__file__).resolve().parent / "x0x"
SR = 44100
rng = np.random.default_rng(1986)

# ---- sources
def norm(x, p=1.0): return x * (p / (np.abs(x).max() + 1e-9))
def rate(x, a, b): return resample_poly(x, b // np.gcd(a, b), a // np.gcd(a, b))
def big(name, seed, secs=None, st=0):
    sr, x = wavfile.read(BIG / f"{name}_{seed}.wav")
    x = norm(x.astype(float).mean(1))
    on = np.nonzero(np.abs(x) > 0.02)[0]; x = x[max(0, on[0] - 8):]
    if st: x = pitch(x, st)
    return x if secs is None else fit(x, secs)
def x0x(name, st=0):
    sr, x = wavfile.read(X0X / f"{name}.wav")
    x = norm(rate(x.astype(float), sr, SR))
    return pitch(x, st) if st else x
def plr(engine, secs, note, harm, timb, morph, trig=0, decay=0.5, colour=0.5, aux=False):
    two = lambda v: (v, v) if np.isscalar(v) else v
    a = [engine, secs, *two(note), *two(harm), *two(timb), *two(morph), trig, decay, colour]
    r = subprocess.run([PLR], input=" ".join(map(str, a)).encode(), capture_output=True, check=True)
    f = np.frombuffer(r.stdout, np.float32).reshape(-1, 2).astype(float)
    return norm(rate(f[:, 1 if aux else 0], 48000, SR))
E_PD, E_TERRAIN, E_STRINGS, E_VA, E_SHAPE, E_FM, E_FORMANT, E_ADD, E_CHORD, E_SPEECH, E_SWARM, E_NOISE, E_DUST, E_STRING, E_MODAL, E_BD, E_SD, E_HH = \
    1, 5, 6, 8, 9, 10, 11, 12, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23

# ---- tools
def fit(x, secs):
    n = int(secs * SR); return x[:n] if len(x) >= n else np.pad(x, (0, n - len(x)))
def pitch(x, st):
    r = 2 ** (st / 12); i = np.arange(0, len(x) - 1, r); return np.interp(i, np.arange(len(x)), x)
class dec:                                                 # x * dec(tau): it falls to 1/e in tau seconds
    __array_ufunc__ = None
    def __init__(s, tau): s.tau = tau
    def __rmul__(s, x): return x * np.exp(-np.arange(len(x)) / SR / s.tau)
def lp(x, f, n=2): return sosfilt(butter(n, f, "low", fs=SR, output="sos"), x)
def hp(x, f, n=2): return sosfilt(butter(n, f, "high", fs=SR, output="sos"), x)
def bp(x, a, b, n=2): return sosfilt(butter(n, [a, b], "band", fs=SR, output="sos"), x)
def drive(x, g): return np.tanh(x * g) / np.tanh(g)
def fold(x, g): return np.sin(np.pi / 2 * x * g)
def crush(x, bits, hold=1):
    q = 2 ** (bits - 1); x = np.repeat(x[::hold], hold)[:len(x)]; return np.round(x * q) / q
def env(x, tau, a=0.0005):
    t = np.arange(len(x)) / SR; return x * np.exp(-t / tau) * np.minimum(1, t / a)
def fade(x, i=0.0, o=0.02):
    x = x.copy(); a, b = int(i * SR), int(o * SR)
    if a: x[:a] *= np.linspace(0, 1, a)
    if b: x[-b:] *= np.linspace(1, 0, b) ** 1.5
    return x
def room(secs, dark, pre=0.0):
    n = int(secs * 1.6 * SR); h = rng.standard_normal(n) * 10 ** (-3 * np.arange(n) / SR / secs)
    h = lp(hp(h, 90), dark); h[:int(0.004 * SR)] *= np.linspace(0, 1, int(0.004 * SR))
    return np.pad(h / np.sqrt((h * h).sum()), (int(pre * SR), 0))
def conv(x, h, n=None):
    n = n or len(x) + len(h); return np.fft.irfft(np.fft.rfft(x, n) * np.fft.rfft(h, n), n)
def wet(x, secs, dark, mix, n=None): return (lambda y: fit(x, len(y) / SR) + mix * y)(conv(x, room(secs, dark), n)[:n or len(x)])
def lay(*p):
    n = max(len(x) for x in p); return sum(np.pad(x, (0, n - len(x))) for x in p)
def noise(secs): return rng.standard_normal(int(secs * SR))
def swept(x, f0, f1, q=6.0, kind="band"):                # a state-variable filter whose frequency moves
    n = len(x); f = f0 * (f1 / f0) ** (np.arange(n) / n); g = np.tan(np.pi * np.minimum(f, SR * 0.45) / SR); k = 1 / q
    y = np.empty(n); s1 = s2 = 0.0
    for i in range(n):
        a1 = 1 / (1 + g[i] * (g[i] + k)); v3 = x[i] - s2; v1 = a1 * s1 + g[i] * a1 * v3; v2 = s2 + g[i] * v1
        s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; y[i] = v1 * k if kind == "band" else v2
    return y
def save(path, x, sr, peak=0.9):
    p = OUT / path; p.parent.mkdir(parents=True, exist_ok=True)
    y = norm(rate(x, SR, sr), peak) if sr != SR else norm(x, peak)
    wavfile.write(p, sr, np.round(y * 32767).astype(np.int16))
    print("%-28s %.2f s" % (path, len(y) / sr))

# ---- textures: what the grains are cut from. Two seconds, seamless, 11025 Hz; tonal ones on one note (app/tools/samples.py has which)
TEX = 2.0
def seamless(x, secs=TEX, xf=0.35):
    n, m = int(secs * SR), int(xf * SR); x = fit(x, secs + xf); w = np.sin(np.linspace(0, np.pi / 2, m))
    y = x[:n].copy(); y[:m] = x[:m] * w + x[n:n + m] * w[::-1]; return y
def level(x):                                              # the grains take any part of it: its loudness kept even
    w = int(0.25 * SR); e = np.sqrt(np.convolve(np.pad(x * x, w, mode="wrap"), np.ones(w) / w, "same")[w:-w]); return x * (1 / (e + 0.15 * e.max()))
L = TEX + 0.4
def textures():
    t = {}
    a = plr(E_SWARM, L, 48, .22, (.25, .5), .15) + .7 * plr(E_STRINGS, L, 48, .1, (.2, .6), .35)
    t["hum"] = level(seamless(drive(lp(a, 2600), 1.6)))
    a = plr(E_MODAL, L, 48, .34, .55, .85, .8, .9) + .6 * plr(E_MODAL, L, 48, .62, .35, .9, 1.1, .9) + .35 * plr(E_STRING, L, 48, .8, .4, .8, .6, .9)
    t["iron"] = level(seamless(wet(norm(a), 2.5, 3500, .9)))
    a = plr(E_FORMANT, L, 48, (.3, .55), (.35, .6), .5) * .5 + plr(E_SPEECH, L, 48, .18, .45, (.15, .8)) * .8 + .5 * plr(E_SPEECH, L, 48.12, .18, .55, (.7, .2))
    t["choir"] = level(seamless(wet(lp(norm(a), 3200), 2.8, 3000, 1.5)))
    a = plr(E_FM, L, 60, .72, (.45, .2), .1, .67, .8) + .7 * plr(E_ADD, L, 60, .6, (.75, .5), .25)
    t["glass"] = level(seamless(wet(norm(a), 2.2, 5000, .7)))
    a = plr(E_SHAPE, L, 36, (.2, .8), (.3, .9), (.2, .7)) + .8 * plr(E_TERRAIN, L, 36, .6, (.3, .8), (.2, .6)) + .5 * plr(E_VA, L, 24, .3, .5, .6)
    t["growl"] = level(seamless(lp(drive(norm(a), 3.0), 3200)))
    # without a note
    a = norm(plr(E_NOISE, L, (70, 90), .7, (.4, .8), .4)) * .5 + bp(fit(big("RADIO", 3), L), 500, 4500) + .8 * crush(bp(noise(L), 1200, 4800), 4, 6) * (.4 + .6 * np.repeat(rng.random(24), int(L * SR / 24) + 1)[:int(L * SR)])
    t["static"] = level(seamless(a))
    m = np.zeros(int(L * SR))
    def put(x, at, g):
        i = int(at * SR); x = x[:len(m) - i]; m[i:i + len(x)] += x * g
    for i, (n, s) in enumerate([("CLANG", 2), ("SCRAPE", 3), ("RATTLE", 2), ("STAMP", 4), ("SCRAPE", 7), ("CLANG", 5), ("RATTLE", 7), ("SLAM", 4), ("MACHINE", 1), ("CLANG", 7), ("METAL_HIT", 5), ("RATTLE", 4)]): put(big(n, s), i * L / 12, .9)
    m += .5 * fit(big("MACHINE", 6), L) + .35 * fit(big("NOISE_ENGINE", 5), L)
    t["machine"] = level(seamless(wet(m, 1.2, 4000, .5)))
    m[:] = 0; at = 0.0
    while at < L - .02:                                     # a counter near something it should not be near
        k = rng.random(); c = env(noise(.03), .0012) if k < .6 else env(np.sin(2 * np.pi * rng.choice([1100, 1760, 2637, 3520]) * np.arange(int(.05 * SR)) / SR), .012) if k < .85 else fit(big("FM_GLITCH", rng.integers(0, 8)), .08)
        put(norm(c), at, rng.uniform(.4, 1)); at += rng.exponential(.024) + .003
    t["geiger"] = seamless(wet(m, .5, 5000, .35))
    for n, x in t.items(): save(f"textures/{n}.wav", hp(x, 30), 11025, .95)

# ---- loops: a bar or two, made round: every tail that passes the end is at the beginning
def loop(name, bpm, steps, tracks, bus=1.5, tone=9000, top=.93):
    n = int(round(steps * SR * 15 / bpm)); six = n / steps; mix = np.zeros(n)
    for x, pat, g, sw, rv in tracks:
        ch = np.zeros(n); pat = (pat * steps)[:steps]
        for i, c in enumerate(pat):
            if c == ".": continue
            v = {"X": 1.0, "x": .6, "o": .32}[c] * g
            at = int(i * six + (sw * six if i & 1 else 0)); k = min(len(x), n); np.add.at(ch, (at + np.arange(k)) % n, x[:k] * v)
        if rv: ch = ch + rv[2] * hp(np.roll(conv(np.concatenate([ch, ch]), room(rv[0], rv[1]), 2 * n)[n:], 0), rv[3] if len(rv) > 3 else 150)
        mix += ch
    mix = np.roll(lp(np.concatenate([mix, mix]), tone, 1)[n:], 80)      # each hit 1.8 ms after its line: a slice fades in before it
    save(f"loops/{name}_{bpm}.wav", drive(norm(mix), bus), 22050, top)
def kick(st=0, d=2.0, tau=.16):
    t = np.arange(int(.5 * SR)) / SR; f = 47 * 2 ** (st / 12) * (1 + 5.2 * np.exp(-t / .012) + .9 * np.exp(-t / .05)); return norm(drive(np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / tau) + .25 * env(hp(noise(.5), 1500), .002), d))
def loops():
    k = kick(); hat = norm(hp(x0x("909_closed"), 5000)); oh = env(x0x("909_open"), .09); ride = env(x0x("909_ride", -2), .16)
    # the rumble: the kick through a big dark room, driven, and out of its own way
    n = int(round(16 * SR * 15 / 132)); r = np.zeros(n)
    for b in range(4): i = int(b * n / 4); np.add.at(r, (i + np.arange(len(k))) % n, k)
    w = lp(conv(np.tile(r, 3), room(1.1, 320), 3 * n)[2 * n:], 130, 2); w = drive(norm(w), 3.2); ph = (np.arange(n) % (n // 4)) / (n / 4); w *= np.clip((ph - .12) * 4, 0, 1)
    rum = w[:n]
    loop("cobalt", 132, 16, [(env(k, .11), "X...X...X...X...", .9, 0, None), (norm(rum), "X" + "." * 15, .27, 0, None), (hat, "..x...x...x...xo", .6, 0, None), (env(big("RATTLE", 7), .05), ".....o....x..o..", .85, 0, (.6, 3000, .4))], 1.7, 8000, .8)
    loop("cesium", 134, 16, [(env(big("CLANG", 2), .07), "X..x..X....x..x.", .75, 0, (.7, 3000, .45)), (env(big("COMB_HIT", 7), .1), "...x...X..x....x", .5, 0, (.9, 2500, .4)), (big("STAMP", 4), "....X.......X...", .7, 0, (.6, 2600, .35)),
                              (hat, "x.xxx.xxx.xxx.xx", .2, 0, None), (env(kick(5, 1.4), .06), "X.....x...x.....", .55, 0, None)], 1.8)
    loop("radon", 138, 16, [(ride, "x.x.x.x.x.x.x.x.", .42, 0, None), (oh, "..X...X...X...X.", .55, 0, (.35, 6000, .2, 800)), (hat, "xoxxxoxxxoxxxoxx", .34, .06, None), (env(big("METAL_HAT", 2), .05), "...x..x....x..x.", .5, 0, (.5, 5000, .4, 600)),
                             (env(kick(3, 1.2), .05), "X.........x.....", .4, 0, None)], 2.6, 10000)
    loop("thorium", 145, 32, [(k, "X.....x...X.....X..x......X...x.", .95, 0, None), (norm(lay(x0x("909_snare", -5), .8 * big("SLAM", 4, .3))), "....X.......X.......X.......X..x", .72, 0, (.6, 3200, .3)),
                               (env(big("CLANG", 5), .06), "..x....x......x....x.....x....x.", .42, 0, (.8, 2600, .4)), (hat, "x.xxx.x.xxx.x.xx", .26, 0, None), (big("CRUNCH", 2), "...........x..............x.....", .4, 0, None)], 2.0, 9000, .85)
    loop("polonium", 128, 16, [(env(crush(bp(noise(.4), 700, 5000), 5, 4), .045), "..x..x..x.x..x.x", .55, 0, None), (env(big("STATIC_BURST", 4), .06), "....X.......X..o", .7, 0, (.7, 3500, .4)), (env(big("SCRAPE", 3), .12), "X.......x.......", .5, 0, (1.2, 2500, .5)),
                                (big("FM_GLITCH", 5, .15), ".x....x..x....x.", .35, 0, (.4, 5000, .3)), (env(kick(0, 1.6), .1), "X..x..X...x...x.", .7, 0, None)], 1.9)
    tom = norm(drive(x0x("808_cowbell", -14), 1.2)); t2 = big("TOM", 2, .35)
    loop("plutonium", 145, 32, [(norm(env(t2, .12)), "X..x..x...x..x..X..x..x...x.x.x.", .8, 0, (.8, 1500, .35)), (norm(env(pitch(t2, -5), .16)), "......X.......x.......X......x..", .75, 0, (.9, 1200, .35)), (env(tom, .07), "...x.......x.......x...x........", .42, 0, (.9, 2500, .5)),
                                 (env(big("METAL_HIT", 5), .15), "............X...............X...", .45, 0, (1.2, 3000, .5)), (hat, "..x...x...x...x.", .22, 0, None), (env(k, .1), "X.......X.......", .5, 0, None)], 2.4, 7500)

# ---- one-shots: 11025 Hz, 2.6 s at most
def shots():
    def out(n, x, secs, o=.35): save(f"fx/{n}.wav", fade(fit(hp(x, 28), secs), .001, o), 11025)
    m = np.zeros(int(1.8 * SR)); at = 0.0
    while at < 1.7: c = norm(env(noise(.03), .0011)); i = int(at * SR); c = c[:len(m) - i]; m[i:i + len(c)] += c * rng.uniform(.5, 1); at += rng.exponential(.012 + .06 * abs(at - .9)) + .004
    out("geiger", drive(norm(wet(m, .4, 5000, .3)), 5), 1.8, .2)
    t = np.arange(int(2.4 * SR)) / SR; s = np.sin(2 * np.pi * np.cumsum(np.where((t * 1.7) % 1 < .5, 466, 349)) / SR); out("siren", wet(lp(drive(s + .3 * np.sin(3 * np.cumsum(2 * np.pi * 349 / SR * np.ones(len(t)))), 3), 2400), 1.8, 2200, 1.1), 2.4, .7)
    out("impact", wet(lay(big("IMPACT", 0), .8 * kick(-5, 3, .4), .5 * big("SLAM", 1), .4 * big("CYMBAL", 1, 1.5)), 2.2, 2200, 1.0, int(2.4 * SR)), 2.4, .9)
    t = np.arange(int(2.2 * SR)) / SR; out("drop", drive(np.sin(2 * np.pi * np.cumsum(26 + 120 * np.exp(-t / .45)) / SR) * np.exp(-t / 1.1), 2.4), 2.2, .5)
    out("reverse", fade(wet(lay(big("CYMBAL", 1, 1.6), .7 * big("METAL_HIT", 3)), 1.8, 4500, 1.3, int(2.2 * SR))[::-1], .3, 0), 2.2, .01)
    s = swept(noise(1.6), 900, 4200, 2.0); e = np.exp(-np.arange(len(s)) / SR / .45); out("steam", wet(s * e * (1 + .4 * np.sign(np.sin(2 * np.pi * 23 * np.arange(len(s)) / SR))), .6, 5000, .4), 1.6)
    out("scrape", wet(lay(big("SCRAPE", 1), .7 * big("SCREECH", 2)), 1.6, 3000, .6), 2.3, .6)
    r = bp(fit(big("RADIO", 6), 2.0) + .5 * plr(E_SPEECH, 2.0, (41, 38), .62, .5, (.1, .9)) + .16 * noise(2.0), 380, 2800); out("radio", crush(drive(norm(r), 3), 6, 4), 2.0, .1)
    out("growl", wet(lp(drive(lay(big("FM_GROWL", 3), .8 * big("SYNC_GRIND", 2)), 2.5), 2600), 1.2, 1800, .5), 2.0, .6)
    g = plr(E_SPEECH, 2.4, (50, 43), .18, .5, (.9, .1)) + .7 * plr(E_FORMANT, 2.4, (50.2, 43.1), .4, (.6, .2), .6); g = fade(g, .5, .9); out("ghost", wet(lp(norm(g), 3000), 2.6, 2600, 1.8), 2.6, .9)
    b = norm(lay(plr(E_SWARM, 2.5, (26, 50), .6, (.2, .9), .2), .6 * plr(E_SHAPE, 2.5, (38, 62), (.2, .9), (.2, .9), .6))); b *= np.linspace(.1, 1, len(b)) ** 1.5; out("meltdown", drive(b, 2.5), 2.5, .02)

# ---- drums: two kits, 22050 Hz; IRON hard and dry, RUST the machines
def drums():
    def out(n, x, secs, o=.03): save(f"drums/{n}.wav", fade(fit(x, secs), 0, o), 22050, .95)
    out("iron_snare", drive(lay(x0x("909_snare", -4), .7 * bp(env(noise(.25), .05), 900, 6500), .4 * env(kick(12, 1), .05)), 2.2) * dec(.09), .26)
    out("iron_clap", drive(wet(x0x("909_clap", -3), .25, 3500, .5), 2.0) * dec(.09), .26)
    out("iron_closed", drive(hp(x0x("909_closed", -2), 3500), 1.6), .07, .01)
    out("iron_open", drive(hp(x0x("909_open", -3), 2500), 1.7), .38, .1)
    out("iron_rim", hp(drive(lay(x0x("909_rim", -5), .5 * big("RIM", 0, .1)), 1.8), 320), .09)
    out("iron_ride", drive(lay(x0x("909_ride", -4), .35 * hp(big("RIDE", 3, .6), 2500)), 1.4) * dec(.28), .60, .15)
    out("rust_snare", drive(lay(env(big("SLAM", 4), .09), .8 * env(big("DIRTY_SNARE", 5), .08)), 1.8) * dec(.1), .28)
    out("rust_clap", hp(drive(lay(env(big("CLAP", 3), .07), .7 * env(big("RATTLE", 5), .08)), 2.4), 380), .28)
    out("rust_hat", hp(drive(env(lay(big("METAL_HAT", 4, .4), .7 * big("METAL_HAT", 7, .4), .5 * hp(big("STATIC_BURST", 4, .4), 3000)), .16), 2.0), 2200), .36, .08)
    out("rust_clank", wet(drive(env(big("CLANG", 5), .09), 1.6), .5, 3500, .4), .34, .08)
    out("rust_cymbal", wet(drive(lay(big("CYMBAL", 0, .8), .7 * big("CLANG", 1)), 1.5), .9, 6000, .4) * dec(.3), .70, .25)
    save("fx/crash.wav", fade(fit(wet(drive(lay(big("CYMBAL", 3), .8 * big("CYMBAL", 0), .3 * big("METAL_HIT", 5)), 1.4), 1.0, 7000, .3) * dec(.35), .95), 0, .35), 22050, .95)

what = sys.argv[4:] or ["textures", "loops", "shots", "drums"]
for w_ in what: globals()[w_]()
