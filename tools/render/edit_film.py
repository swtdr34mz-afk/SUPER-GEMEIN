#!/usr/bin/env python3
"""The YouTube film, cut from what tools/render/film.cpp filmed (the panel at 2x, every frame, and its sound).

  edit_film.py FILMDIR OUT.mp4 [shot ...]        (shot numbers: only those rendered again)
  edit_film.py FILMDIR --stills F1 F2 ...         (single frames as PNG, to look at)

"A day": about 77 seconds at 70 BPM, 1920x1080, 30 fps. Calm, fine, a little magical: fixed framings of the real
panel (no zooming), soft crossfades on the bars, split screens, the light of the day over it (night, dawn, day,
evening, night), drifting motes of light, thin large type, an end card. Each shot one MP4, joined without encoding
again, the sound (with a touch of reverb, as the reviews advise for this synth) laid under it.
"""
import math, os, subprocess, sys, wave
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageChops

W, H, FPS, BPM = 1920, 1080, 30, 70.0
FPB = FPS * 60.0 / BPM                 # frames a beat (25.714)
SRC = 2.0                              # the panel's pixels a unit in the filmed frames
PW, PH = 1960, 940
FADE = 14                              # crossfade frames
THIN = "/usr/share/fonts/opentype/inter/Inter-Thin.otf"
XLIGHT = "/usr/share/fonts/opentype/inter/Inter-ExtraLight.otf"
LIGHT = "/usr/share/fonts/opentype/inter/Inter-Light.otf"
REG = "/usr/share/fonts/opentype/inter/Inter-Regular.otf"
CYAN = (90, 225, 245)

FILM = sys.argv[1]
OUT = sys.argv[2]
STILLS = OUT == "--stills"
ARGS = [int(s) for s in sys.argv[3:]]
NFR = len([f for f in os.listdir(FILM) if f.endswith(".jpg")])

def fb(beat): return int(round(beat * FPB))

# ------------------------------------------------------------------------------------------------ the shots
def C(x, y, w=960, h=540): return dict(kind="crop", rect=(x, y, w, h))
def S(*rects): return dict(kind="split", rects=rects)
SHOTS = [
    (0, 8, dict(kind="full")),
    (8, 16, C(40, 110)),
    (16, 24, C(500, 110)),
    (24, 28, dict(kind="full")),
    (28, 32, S((1295, 230, 480, 540), (721, 400, 480, 540))),
    (32, 40, C(1000, 230)),
    (40, 48, C(40, 400)),
    (48, 54, S((1480, 400, 480, 540), (520, 110, 480, 540))),
    (54, 60, dict(kind="full")),
    (60, 64, S((930, 110, 320, 540), (1290, 560, 320, 540), (1620, 560, 320, 540))),
    (64, 72, C(1000, 400)),
    (72, 80, dict(kind="full")),
    (80, 90, dict(kind="end")),
]

# the words (beat in, beat out, big line, small line)
TEXTS = [
    (1.0, 7.4, "SUPER GEMEIN", "in the spirit of the UDO Super Gemini"),
    (9.0, 15.2, "two souls. one instrument.", ""),
    (17.0, 23.2, "20 voices  ·  two layers", "upper and lower, each a whole synthesizer"),
    (24.6, 27.6, "binaural", "every voice a left and a right synth"),
    (33.0, 39.2, "arpeggiator  ·  64-step sequencer", ""),
    (41.0, 47.2, "super-wave oscillators", "a 4-pole filter that breathes"),
    (48.6, 53.8, "light it your way", "five scenes  ·  drag the lamp  ·  warm / cool"),
    (54.6, 59.6, "every knob worn by its own hands", ""),
    (65.0, 71.2, "delay freeze", "hold the moment, play over it"),
    (73.0, 79.4, "free", "VST3  ·  Windows  ·  Mac  ·  Linux"),
]

# the day's light over the picture (beat -> exposure; the LEDs keep their glow)
def exposure(b):
    def ramp(t, t0, t1, a, c):
        u = min(1.0, max(0.0, (t - t0) / (t1 - t0))); u = u * u * (3 - 2 * u); return a + (c - a) * u
    if b < 16: return ramp(b, 0, 14, 0.50, 1.0)
    if b < 48: return 1.0
    if b < 64: return ramp(b, 48, 56, 1.0, 0.93)
    return ramp(b, 64, 78, 0.93, 0.62)
def motes_level(b):
    if b < 16: return 1.0 - 0.6 * min(1.0, b / 16)
    if b < 44: return 0.15
    if b < 64: return 0.15 + 0.45 * min(1.0, (b - 44) / 10)
    return 0.6 + 0.4 * min(1.0, (b - 64) / 12)

# ------------------------------------------------------------------------------------------------ helpers
_cache = {}
def frame(f):
    f = max(0, min(NFR - 1, f))
    if f not in _cache:
        if len(_cache) > 6: _cache.clear()
        _cache[f] = Image.open(os.path.join(FILM, "f%05d.jpg" % f)).convert("RGB")
    return _cache[f]

def grade(img, b):
    k = exposure(b)
    if k >= 0.999: return img
    a = np.asarray(img).astype(np.float32)
    r, g, bl = a[..., 0], a[..., 1], a[..., 2]
    led = np.clip((r - 150) / 80.0, 0, 1) * np.clip((r - g - 60) / 60.0, 0, 1)     # (red, bright: the LEDs)
    keep = led[..., None]
    out = a * (k + (1 - k) * keep)
    # the night a little cooler, the dawn a hair warm
    if b < 16: out *= np.array([1.0, 0.985, 1.03])
    elif b > 64: out *= np.array([0.97, 0.98, 1.06])
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8))

def crop(img, rect, size):
    x, y, w, h = rect
    box = (int(x * SRC), int(y * SRC), int((x + w) * SRC), int((y + h) * SRC))
    c = img.crop(box)
    return c if c.size == size else c.resize(size, Image.LANCZOS)

BG = None
def background():
    global BG
    if BG is None:
        a = np.zeros((H, W, 3), np.float32)
        yy, xx = np.mgrid[0:H, 0:W]
        d = np.sqrt(((xx - W / 2) / W) ** 2 + ((yy - H / 2) / H) ** 2)
        a[:] = (np.clip(1 - d * 1.4, 0, 1) * 14 + 6)[..., None] * np.array([1.0, 1.02, 1.08])
        BG = Image.fromarray(a.astype(np.uint8))
    return BG.copy()

def full(img):
    out = background()
    s = img.resize((W, int(round(W * PH / PW))), Image.LANCZOS)
    out.paste(s, (0, (H - s.size[1]) // 2))
    return out

def compose(f, shot):
    b = f / FPB
    k = shot["kind"]
    if k == "end":
        return endcard(f)
    img = grade(frame(f), b)
    if k == "full": return full(img)
    if k == "crop": return crop(img, shot["rect"], (W, H))
    if k == "split":
        n = len(shot["rects"]); pw = W // n
        out = Image.new("RGB", (W, H), (8, 8, 10))
        for i, r in enumerate(shot["rects"]):
            out.paste(crop(img, r, (pw, H)), (i * pw, 0))
        d = ImageDraw.Draw(out)
        for i in range(1, n):
            d.rectangle((i * pw - 2, 0, i * pw + 1, H), fill=(10, 10, 12))
            d.line((i * pw, 0, i * pw, H), fill=(70, 74, 80), width=1)
        return out

# ------------------------------------------------------------------------------------------------ the motes of light
rng = np.random.default_rng(23)
MOTES = [dict(x=rng.uniform(0, W), y=rng.uniform(0, H), vx=rng.uniform(-6, 6), vy=rng.uniform(-22, -8),
              r=rng.uniform(1.5, 5.5), ph=rng.uniform(0, 6.28), sp=rng.uniform(0.6, 1.8),
              c=CYAN if rng.uniform() < 0.35 else (255, 236, 205)) for _ in range(90)]
SPRITES = {}
def sprite(r, c):
    key = (round(r * 2) / 2, c)
    if key not in SPRITES:
        R = int(r * 6) + 2
        yy, xx = np.mgrid[-R:R + 1, -R:R + 1]
        d = np.sqrt(xx ** 2 + yy ** 2)
        a = np.exp(-(d / (r * 1.6)) ** 2) * 0.55 + np.exp(-(d / (r * 0.45)) ** 2) * 0.9
        rgba = np.zeros((2 * R + 1, 2 * R + 1, 3), np.float32)
        rgba[:] = np.array(c, np.float32) / 255.0
        SPRITES[key] = (rgba * a[..., None], R)
    return SPRITES[key]

def motes(img, f):
    lvl = motes_level(f / FPB)
    if lvl <= 0.01: return img
    a = np.asarray(img).astype(np.float32) / 255.0
    t = f / FPS
    for m in MOTES:
        x = (m["x"] + m["vx"] * t + 14 * math.sin(t * 0.4 + m["ph"])) % W
        y = (m["y"] + m["vy"] * t) % H
        tw = 0.5 + 0.5 * math.sin(t * m["sp"] * 2.2 + m["ph"])
        spr, R = sprite(m["r"], m["c"])
        x0, y0 = int(x) - R, int(y) - R
        if x0 < 0 or y0 < 0 or x0 + 2 * R + 1 > W or y0 + 2 * R + 1 > H: continue
        reg = a[y0:y0 + 2 * R + 1, x0:x0 + 2 * R + 1]
        reg += spr * (lvl * (0.25 + 0.75 * tw) * 0.55)          # (added light)
    return Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8))

# ------------------------------------------------------------------------------------------------ the words
def tracked(draw, xy, text, font, fill, track):
    x, y = xy
    for ch in text:
        draw.text((x, y), ch, font=font, fill=fill)
        x += draw.textlength(ch, font=font) + track
def tracked_len(draw, text, font, track):
    return sum(draw.textlength(ch, font=font) + track for ch in text) - track

TEXTCACHE = {}
def text_layer(big, small, big_size=88, small_size=34, track_big=10, track_small=3):
    key = (big, small, big_size)
    if key in TEXTCACHE: return TEXTCACHE[key]
    fb_ = ImageFont.truetype(THIN if big_size > 100 else LIGHT, big_size)
    fs = ImageFont.truetype(LIGHT, small_size)
    tmp = Image.new("L", (10, 10)); d = ImageDraw.Draw(tmp)
    wb = tracked_len(d, big, fb_, track_big); ws = tracked_len(d, small, fs, track_small) if small else 0
    w = int(max(wb, ws)) + 80; h = big_size + (small_size + 30 if small else 0) + 60
    layer = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    tracked(d, ((w - wb) / 2, 20), big, fb_, (255, 255, 255, 255), track_big)
    if small: tracked(d, ((w - ws) / 2, 20 + big_size + 22), small, fs, (210, 238, 245, 235), track_small)
    glow = layer.filter(ImageFilter.GaussianBlur(14))
    ga = np.asarray(glow).copy(); ga[..., 3] = (ga[..., 3] * 0.45).astype(np.uint8)
    shadow = Image.new("RGBA", layer.size, (0, 0, 0, 0))
    sa = np.asarray(layer.filter(ImageFilter.GaussianBlur(6))).copy(); sa[..., :3] = 0; sa[..., 3] = (sa[..., 3] * 0.55).astype(np.uint8)
    out = Image.alpha_composite(Image.fromarray(sa), Image.fromarray(ga))
    out = Image.alpha_composite(out, layer)
    TEXTCACHE[key] = out
    return out

def words(img, f):
    b = f / FPB
    for (b0, b1, big, small) in TEXTS:
        if b < b0 or b > b1: continue
        tin = (b - b0) * 60 / BPM; tout = (b1 - b) * 60 / BPM
        a = min(1.0, tin / 0.9) * min(1.0, tout / 0.7)
        a = a * a * (3 - 2 * a)
        lay = text_layer(big, small, 118 if big == "SUPER GEMEIN" else 80, 34, 26 if big == "SUPER GEMEIN" else 8)
        rise = int((1 - min(1.0, tin / 1.2)) * 18)
        if a < 0.999:
            lay = lay.filter(ImageFilter.GaussianBlur((1 - a) * 5))
        la = np.asarray(lay).copy(); la[..., 3] = (la[..., 3] * a).astype(np.uint8)
        lay = Image.fromarray(la)
        x = (W - lay.size[0]) // 2
        y = H - lay.size[1] - 70 + rise
        if big == "SUPER GEMEIN": y = (H - lay.size[1]) // 2 + 250 + rise
        if big == "light it your way": y = 60 + rise                 # (above: the lamp's field is at the bottom)
        base = img.convert("RGBA")
        # (a frosted band under the words: the panel behind them blurred and darkened, its edges soft)
        y0b, y1b = max(0, y - 34), min(H, y + lay.size[1] + 34)
        band = img.crop((0, y0b, W, y1b)).filter(ImageFilter.GaussianBlur(12))
        ba = np.asarray(band).astype(np.float32) * 0.42
        band = Image.fromarray(ba.astype(np.uint8)).convert("RGBA")
        hh = y1b - y0b
        ramp = np.minimum(1.0, np.minimum(np.arange(hh), hh - 1 - np.arange(hh)) / 30.0)
        mask = (np.tile(ramp[:, None], (1, W)) * 255 * a).astype(np.uint8)
        band.putalpha(Image.fromarray(mask))
        base.alpha_composite(band, (0, y0b))
        base.alpha_composite(lay, (x, y))
        img = base.convert("RGB")
    return img

# ------------------------------------------------------------------------------------------------ the end card
ENDBG = {}
def endcard(f):
    b = f / FPB
    if "bg" not in ENDBG:
        src = grade(frame(fb(79.5)), 79.5)
        bg = full(src).filter(ImageFilter.GaussianBlur(18))
        bga = np.asarray(bg).astype(np.float32) * 0.42
        ENDBG["bg"] = Image.fromarray(bga.astype(np.uint8))
    img = ENDBG["bg"].copy().convert("RGBA")
    t = (b - 80) * 60 / BPM
    def put(text, font, size, y, track, alpha, col=(255, 255, 255)):
        fnt = ImageFont.truetype(font, size)
        lay = Image.new("RGBA", (W, size + 40), (0, 0, 0, 0))
        d = ImageDraw.Draw(lay)
        wl = tracked_len(d, text, fnt, track)
        tracked(d, ((W - wl) / 2, 10), text, fnt, col + (255,), track)
        la = np.asarray(lay).copy(); la[..., 3] = (la[..., 3] * alpha).astype(np.uint8)
        img.alpha_composite(Image.fromarray(la), (0, y))
    ease = lambda u: (lambda v: v * v * (3 - 2 * v))(min(1.0, max(0.0, u)))
    put("SUPER GEMEIN", THIN, 150, 300, 30, ease(t / 1.2))
    put("in the spirit of the UDO Super Gemini", LIGHT, 34, 480, 3, ease((t - 0.5) / 1.0), (210, 238, 245))
    put("free  ·  VST3  ·  Windows  ·  Mac  ·  Linux", REG, 40, 600, 4, ease((t - 1.0) / 1.0))
    put("swtdr34mz-afk.github.io", LIGHT, 44, 680, 3, ease((t - 1.5) / 1.0), CYAN)
    put("v0.1.0", LIGHT, 26, 780, 6, ease((t - 2.0) / 1.0), (170, 176, 184))
    out = img.convert("RGB")
    end = 90 * 60 / BPM - (80 * 60 / BPM)
    if t > end - 1.6:
        k = max(0.0, (end - t) / 1.6)
        out = Image.fromarray((np.asarray(out).astype(np.float32) * k).astype(np.uint8))
    return out

# ------------------------------------------------------------------------------------------------ rendering
def render_frame(f, i):
    b0, b1, shot = SHOTS[i]
    img = compose(f, shot)
    s0 = fb(b0)
    if i > 0 and f - s0 < FADE:
        prev = compose(f, SHOTS[i - 1][2])
        u = (f - s0 + 1) / (FADE + 1); u = u * u * (3 - 2 * u)
        img = Image.blend(prev, img, u)
    img = motes(img, f)
    img = words(img, f)
    if f < 20:                                  # (out of the dark)
        img = Image.fromarray((np.asarray(img).astype(np.float32) * (f / 20.0)).astype(np.uint8))
    return img

def shot_file(i): return os.path.join(os.path.dirname(os.path.abspath(OUT)), "shot%02d.mp4" % i)

def render_shot(i):
    b0, b1, _ = SHOTS[i]
    f0, f1 = fb(b0), min(fb(b1), int(90 * FPB))
    tmp = shot_file(i).replace(".mp4", ".part.mp4")
    p = subprocess.Popen(["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}",
                          "-r", str(FPS), "-i", "-", "-c:v", "libx264", "-preset", "medium", "-crf", "16",
                          "-pix_fmt", "yuv420p", "-r", str(FPS), tmp], stdin=subprocess.PIPE)
    for f in range(f0, f1):
        p.stdin.write(render_frame(f, i).tobytes())
    p.stdin.close()
    if p.wait() == 0: os.replace(tmp, shot_file(i))
    print("shot", i, "done", flush=True)

# ------------------------------------------------------------------------------------------------ the sound
def master(src, dst):
    w = wave.open(src); n = w.getnframes(); sr = w.getframerate()
    raw = np.frombuffer(w.readframes(n), np.uint8).reshape(-1, 3)
    x = (raw[:, 0].astype(np.int32) | (raw[:, 1].astype(np.int32) << 8) | (raw[:, 2].astype(np.int32) << 16))
    x = np.where(x >= 1 << 23, x - (1 << 24), x).astype(np.float64) / 8388608.0
    x = x.reshape(-1, 2)
    # a hall: decorrelated noise, 3.4 s, darker as it decays, 24 ms before it
    L = int(sr * 3.4); t = np.arange(L) / sr
    r2 = np.random.default_rng(5)
    ir = np.zeros((L, 2))
    for c in range(2):
        nz = r2.standard_normal(L) * np.exp(-t * 6.9 / 3.4)
        # (high frequencies die faster: a one-pole low-pass whose cutoff falls with time, in blocks)
        out = np.zeros(L); s = 0.0
        for blk in range(0, L, 1024):
            fc = 9000 * math.exp(-blk / sr * 1.1) + 1200
            a = math.exp(-2 * math.pi * fc / sr)
            seg = nz[blk:blk + 1024]; o = np.empty_like(seg)
            for j in range(len(seg)):
                s = (1 - a) * seg[j] + a * s; o[j] = s
            out[blk:blk + 1024] = o
        pre = int(0.024 * sr)
        ir[pre:, c] = out[:L - pre]
    ir /= np.sqrt((ir ** 2).sum(0))
    N = 1 << int(math.ceil(math.log2(len(x) + L)))
    wet = np.zeros((len(x) + L, 2))
    for c in range(2):
        X = np.fft.rfft(x[:, c], N); I = np.fft.rfft(ir[:, c], N)
        wet[:, c] = np.fft.irfft(X * I, N)[:len(x) + L]
    dry = np.vstack([x, np.zeros((L, 2))])
    y = dry * 0.82 + wet * 0.5 * (np.sqrt((dry ** 2).mean()) / (np.sqrt((wet ** 2).mean()) + 1e-12))
    y = y[:int(sr * 90 * 60 / BPM)]
    # the last two seconds fade; the peak at -1 dBFS (a soft knee above -6 dBFS)
    fade = int(sr * 2.0); y[-fade:] *= np.linspace(1, 0, fade)[:, None] ** 2
    y /= np.abs(y).max() / 0.75
    thr = 0.5; m = np.abs(y) > thr
    y[m] = np.sign(y[m]) * (thr + (1 - thr) * np.tanh((np.abs(y[m]) - thr) / (1 - thr)))
    y *= 0.891 / np.abs(y).max()
    o = wave.open(dst, "wb"); o.setnchannels(2); o.setsampwidth(2); o.setframerate(sr)
    o.writeframes((np.clip(y, -1, 1) * 32767).astype(np.int16).tobytes()); o.close()

if __name__ == "__main__":
    if STILLS:
        for f in ARGS:
            i = max(k for k, (b0, b1, s) in enumerate(SHOTS) if fb(b0) <= f)
            render_frame(f, i).save("/tmp/still_%05d.png" % f)
            print("/tmp/still_%05d.png" % f)
        sys.exit(0)
    todo = ARGS if ARGS else list(range(len(SHOTS)))
    for i in todo: render_shot(i)
    d = os.path.dirname(os.path.abspath(OUT))
    with open(os.path.join(d, "shots.txt"), "w") as fl:
        for i in range(len(SHOTS)): fl.write("file '%s'\n" % shot_file(i))
    master(os.path.join(FILM, "audio.wav"), os.path.join(d, "master.wav"))
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "concat", "-safe", "0", "-i", os.path.join(d, "shots.txt"), "-c", "copy",
                    os.path.join(d, "video_only.mp4")], check=True)
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", os.path.join(d, "video_only.mp4"), "-i", os.path.join(d, "master.wav"),
                    "-map", "0:v", "-map", "1:a", "-c:v", "copy", "-c:a", "aac", "-b:a", "256k", "-shortest", OUT], check=True)
    print("wrote", OUT)
