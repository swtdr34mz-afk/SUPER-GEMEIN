/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
#include "Art.h"
#include <cmath>
#include <functional>
#include <map>
#include <thread>

using juce::Colour;
using juce::Image;

namespace {
constexpr float PI = 3.14159265f;
constexpr float LIGHT = -2.36f;          /* the light's direction (radians, 0 = up, clockwise): the top left */
const juce::Point<float> LDIR { -0.55f, -0.83f };

struct Rng {
    juce::uint32 s;
    explicit Rng(juce::uint32 seed) : s(seed | 1u) {}
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(s >> 8) / 16777216.0f; }   /* 0..1 */
    float bi() { return next() * 2.0f - 1.0f; }
};
inline juce::uint8 c8(float v) { return (juce::uint8)juce::jlimit(0, 255, (int)std::lround(v)); }
inline juce::uint32 hash2(int x, int y, juce::uint32 seed)
{
    juce::uint32 h = (juce::uint32)x * 374761393u + (juce::uint32)y * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
inline float hf(juce::uint32 h) { return (float)(h & 0xffffff) / 16777216.0f; }
float vnoise(float x, float y, juce::uint32 seed)
{
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float fx = x - (float)xi, fy = y - (float)yi;
    fx = fx * fx * (3.0f - 2.0f * fx); fy = fy * fy * (3.0f - 2.0f * fy);
    float a = hf(hash2(xi, yi, seed)), b = hf(hash2(xi + 1, yi, seed)), c = hf(hash2(xi, yi + 1, seed)), d = hf(hash2(xi + 1, yi + 1, seed));
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
/* rows on all the cores (each row its own, so the picture is the same however many there are) */
bool forRows(int H, const std::atomic<bool> *stop, unsigned threads, const std::function<void(int)> &row)
{
    std::atomic<int> next{ 0 };
    auto work = [&] {
        for (int y; (y = next.fetch_add(4)) < H;) {
            if (stop != nullptr && stop->load(std::memory_order_relaxed)) return;
            for (int yy = y; yy < std::min(H, y + 4); yy++) row(yy);
        }
    };
    unsigned n = juce::jlimit(1u, 16u, threads);
    std::vector<std::thread> pool;
    for (unsigned i = 1; i < n; i++) pool.emplace_back(work);
    work();
    for (auto &t : pool) t.join();
    return stop == nullptr || !stop->load();
}
} // namespace

namespace sg_art {

/* ---------------------------------------------------------------------------- the powder coat --- */
/* a cool light grey, satin: its fine orange-peel (two octaves of soft bumps) lit as a height field by the room's light
 * from the top left, the light falling off toward the lower right, and a lamp over the top left whose reflection the
 * satin only half takes: a broad soft glow, broken into patches by the peel */
Image powder(int w, int h, juce::uint32 seed, const std::atomic<bool> *stop)
{
    unsigned cores = std::max(1u, std::thread::hardware_concurrency()), threads = stop != nullptr ? std::max(1u, cores / 2) : cores;
    const int W = (int)((float)w * SCALE), H = (int)((float)h * SCALE);
    std::vector<float> ht((size_t)W * (size_t)H);
    if (!forRows(H, stop, threads, [&](int y) {
        float fy = (float)y / SCALE;
        for (int x = 0; x < W; x++) {
            float fx = (float)x / SCALE;
            float v = 0.55f * vnoise(fx * 0.8f, fy * 0.8f, seed) + 0.3f * vnoise(fx * 1.9f + 7.3f, fy * 1.9f, seed + 5)
                      + 0.15f * vnoise(fx * 0.09f, fy * 0.09f, seed + 9);   /* (the peel fine, a faint slow waviness) */
            ht[(size_t)y * (size_t)W + (size_t)x] = v;
        }
    })) return {};
    Image img(Image::RGB, W, H, false, juce::SoftwareImageType());
    Image::BitmapData bd(img, Image::BitmapData::writeOnly);
    const float lx = -0.45f, ly = -0.55f, lz = 0.70f;
    const float lampX = 0.24f * (float)W, lampY = 0.06f * (float)H, lampZ = 0.55f * (float)W;
    if (!forRows(H, stop, threads, [&](int y) {
        auto *line = bd.getLinePointer(y);
        float fy = (float)y / SCALE;
        for (int x = 0; x < W; x++) {
            auto at = [&](int xx, int yy) { xx = juce::jlimit(0, W - 1, xx); yy = juce::jlimit(0, H - 1, yy); return ht[(size_t)yy * (size_t)W + (size_t)xx]; };
            float fx = (float)x / SCALE;
            const float bump = 0.22f;
            float dx = (at(x + 1, y) - at(x - 1, y)) * bump, dy = (at(x, y + 1) - at(x, y - 1)) * bump;
            float nx = -dx, ny = -dy, nz = 1.0f, nl = std::sqrt(nx * nx + ny * ny + 1.0f);
            nx /= nl; ny /= nl; nz /= nl;
            float diff = nx * lx + ny * ly + nz * lz;
            /* the room: lighter at the top left */
            float room = 1.0f - 0.07f * ((float)x / (float)W) - 0.05f * ((float)y / (float)H);
            /* the lamp's reflection (the eye straight above): a broad satin lobe, the peel tilting it */
            float qx = lampX - (float)x, qy = lampY - (float)y, qz = lampZ, ql = std::sqrt(qx * qx + qy * qy + qz * qz);
            qx /= ql; qy /= ql; qz /= ql;
            float bx = qx, by = qy, bz = qz + 1.0f, bl = std::sqrt(bx * bx + by * by + bz * bz);
            float nh = std::max(0.0f, (nx * bx + ny * by + nz * bz) / bl);
            float gloss = nh > 0.9f ? std::pow(nh, 90.0f) : 0.0f;
            float broad = nh > 0.8f ? std::pow(nh, 22.0f) : 0.0f;
            /* the paint's slow unevenness and its finest grain */
            float slow = vnoise(fx * 0.006f, fy * 0.006f, seed + 11) - 0.5f;
            float grain = hf(hash2(x, y, seed ^ 0x5bd1e995u)) - 0.5f;
            float v = (205.0f + 22.0f * diff) * room + 18.0f * gloss + 7.0f * broad + 4.0f * slow + 2.2f * grain;
            float r = v * 0.985f, g = v * 1.0f, b = v * 1.018f;     /* (a cool grey) */
            reinterpret_cast<juce::PixelRGB *>(line + (size_t)x * (size_t)bd.pixelStride)->setARGB(255, c8(r), c8(g), c8(b));
        }
    })) return {};
    return img;
}

/* ------------------------------------------------------------------------------ the slate field --- */
static Image *slateTile = nullptr;
void slateField(juce::Graphics &g, juce::Rectangle<float> r, juce::uint32 seed)
{
    if (slateTile == nullptr) {   /* a matte paint's grain, tiled */
        slateTile = new Image(Image::ARGB, 256, 256, true, juce::SoftwareImageType());
        Image::BitmapData bd(*slateTile, Image::BitmapData::writeOnly);
        for (int y = 0; y < 256; y++)
            for (int x = 0; x < 256; x++) {
                float n = hf(hash2(x, y, 0x51a7eu)) - 0.5f + 0.6f * (vnoise((float)x * 0.25f, (float)y * 0.25f, 77) - 0.5f);
                bd.setPixelColour(x, y, n > 0 ? Colour::fromFloatRGBA(1, 1, 1, n * 0.02f) : Colour::fromFloatRGBA(0, 0, 0, -n * 0.05f));
            }
    }
    juce::Path p; p.addRoundedRectangle(r, 1.5f);
    juce::ColourGradient base(Colour(0xff1e2024), r.getX(), r.getY(), Colour(0xff16181b), r.getRight(), r.getBottom(), false);
    g.setGradientFill(base); g.fillPath(p);
    {
        juce::Graphics::ScopedSaveState ss(g);
        g.reduceClipRegion(p);
        Rng rv(seed);
        float ox = rv.next() * 200.0f, oy = rv.next() * 200.0f;
        for (float y = r.getY() - oy; y < r.getBottom(); y += 128.0f)
            for (float x = r.getX() - ox; x < r.getRight(); x += 128.0f)
                g.drawImage(*slateTile, juce::Rectangle<float>(x, y, 128.0f, 128.0f), juce::RectanglePlacement::stretchToFit);
        /* the lamp: a soft sheen at the field's upper left */
        juce::ColourGradient sh(Colour(0x16ffffff), r.getX() + r.getWidth() * 0.2f, r.getY(), Colour(0x00ffffff), r.getX() + r.getWidth() * 0.75f, r.getBottom(), false);
        g.setGradientFill(sh); g.fillPath(p);
    }
    /* the paint's edge: a hair of shadow below, of light above */
    g.setColour(Colour(0x30000000)); g.drawLine(r.getX() + 1, r.getBottom() + 0.4f, r.getRight() - 1, r.getBottom() + 0.4f, 0.7f);
    g.setColour(Colour(0x26ffffff)); g.drawLine(r.getX() + 1, r.getY() - 0.4f, r.getRight() - 1, r.getY() - 0.4f, 0.6f);
}

/* ------------------------------------------------------------------------------------ the dust --- */
/* specks and a few fibres: greyish on the light paint (seen as small shadows), pale on the slate; more toward the
 * bottom and the corners, never a haze */
Image dust(int w, int h, float scale, juce::uint32 seed, const std::vector<juce::Rectangle<float>> &dark)
{
    Image img(Image::ARGB, (int)((float)w * scale), (int)((float)h * scale), true, juce::SoftwareImageType());
    juce::Graphics g(img);
    g.addTransform(juce::AffineTransform::scale(scale));
    Rng r(seed);
    const float W = (float)w, H = (float)h;
    auto onDark = [&](float x, float y) { for (auto &d : dark) if (d.contains(x, y)) return true; return false; };
    int n = (int)(W * H / 700.0f);
    for (int i = 0; i < n; i++) {
        float x = r.next() * W, y = r.next() * H;
        float ex = std::min(x, W - x) / (W * 0.5f), ey = y / H;
        float keep = 0.12f + 0.4f * ey * ey + 0.4f * std::pow(1.0f - ex, 3.0f);
        if (r.next() > keep) continue;
        float sz = 0.15f + r.next() * r.next() * 0.65f;
        bool dk = onDark(x, y);
        g.setColour(dk ? Colour(0xffd8d4cc).withAlpha(0.18f + 0.3f * r.next()) : Colour(0xff6e6a62).withAlpha(0.10f + 0.22f * r.next()));
        g.fillEllipse(x - sz, y - sz, 2 * sz * (0.8f + 0.4f * r.next()), 2 * sz);
    }
    for (int i = 0, m = (int)(W * H / 70000.0f); i < m; i++) {
        float x = r.next() * W, y = H * (0.25f + 0.75f * r.next()), len = 2.5f + r.next() * 7.0f, a = r.next() * 6.28f;
        juce::Path p;
        p.startNewSubPath(x, y);
        p.quadraticTo(x + std::cos(a) * len * 0.5f + r.bi() * 2.0f, y + std::sin(a) * len * 0.5f + r.bi() * 2.0f, x + std::cos(a) * len, y + std::sin(a) * len);
        bool dk = onDark(x, y);
        g.setColour(dk ? Colour(0xffdcd8d0).withAlpha(0.16f + 0.1f * r.next()) : Colour(0xff77736b).withAlpha(0.10f + 0.10f * r.next()));
        g.strokePath(p, juce::PathStrokeType(0.28f));
    }
    return img;
}

static std::map<long, Image> *knobCache = nullptr;
static std::map<int, Image> *capCache = nullptr;
void releaseCaches()
{
    delete knobCache; knobCache = nullptr;
    delete capCache; capCache = nullptr;
    delete slateTile; slateTile = nullptr;
}

/* ------------------------------------------------------------------------------------ the knobs --- */
/* a knob as on the Super Gemini, seen from above: its shadow on the panel, the knurled skirt (each ridge a lit and a
 * shaded face), the chamfer catching the light, the top a shade lighter and slightly domed with the lamp's soft spot
 * in it, a speck of dust or a fine scuff. White, red (the lower layer's) or black. Drawn at 3x, each its own */
constexpr float KS = 3.0f;
static void toneRGB(Tone t, float lit, float &r, float &g, float &b)
{
    switch (t) {
    case WHITE: { float v = 168.0f + 84.0f * lit; r = v * 0.995f; g = v; b = v * 1.005f; break; }
    case CYAN: r = 10.0f + 60.0f * lit * lit; g = 120.0f + 105.0f * lit; b = 140.0f + 100.0f * lit; break;
    case DARK: { float v = 52.0f + 70.0f * lit; r = v; g = v; b = v * 1.03f; break; }
    default: { float v = 10.0f + 62.0f * lit * lit; r = v; g = v; b = v + 1.0f; break; }
    }
}
Image knob(float d, Tone tone, juce::uint32 variant)
{
    if (knobCache == nullptr) knobCache = new std::map<long, Image>();
    long ck = (long)std::lround(d * 10.0f) * 1000000L + (long)tone * 100000L + (long)(variant % 99991u);
    if (auto it = knobCache->find(ck); it != knobCache->end()) return it->second;
    Rng rv(variant * 2654435761u + 0x51EDu);
    const float bright = 1.0f + rv.bi() * 0.035f;
    const float size = d + 26.0f;
    Image img(Image::ARGB, (int)(size * KS), (int)(size * KS), true, juce::SoftwareImageType());
    {
        juce::Graphics g(img);
        g.addTransform(juce::AffineTransform::scale(KS));
        const float cx = size * 0.5f, cy = size * 0.5f - 2.0f, R = d * 0.5f;
        juce::Path disc; disc.addEllipse(cx - R, cy - R, d, d);
        /* the shadows on the light panel: broad and soft, and tight where it stands */
        juce::DropShadow(Colour(0x48000000), (int)(d * 0.34f), { 3, (int)(d * 0.16f) }).drawForPath(g, disc);
        juce::DropShadow(Colour(0x70000000), 3, { 1, 2 }).drawForPath(g, disc);
        /* the skirt's knurls */
        float r0, g0, b0;
        toneRGB(tone, 0.4f, r0, g0, b0);
        g.setColour(Colour(c8(r0), c8(g0), c8(b0))); g.fillPath(disc);
        const float rTop = R * 0.76f;
        const int N = juce::jmax(24, (int)(d * 2.6f));
        for (int i = 0; i < N; i++) {
            float a0 = 2.0f * PI * (float)i / (float)N, a1 = 2.0f * PI * ((float)i + 0.5f) / (float)N, a2 = 2.0f * PI * ((float)i + 1.0f) / (float)N;
            float lit = 0.5f + 0.5f * std::cos(a1 - LIGHT);
            lit = juce::jlimit(0.0f, 1.0f, std::pow(lit, 1.6f) * bright);
            auto pt = [&](float a, float rr) { return juce::Point<float>(cx + std::sin(a) * rr, cy - std::cos(a) * rr); };
            juce::Path fa, fb;
            fa.startNewSubPath(pt(a0, rTop)); fa.lineTo(pt(a0, R)); fa.lineTo(pt(a1, R - 0.25f)); fa.lineTo(pt(a1, rTop)); fa.closeSubPath();
            fb.startNewSubPath(pt(a1, rTop)); fb.lineTo(pt(a1, R - 0.25f)); fb.lineTo(pt(a2, R)); fb.lineTo(pt(a2, rTop)); fb.closeSubPath();
            float r, gg, b;
            toneRGB(tone, lit, r, gg, b);
            g.setColour(Colour(c8(r), c8(gg), c8(b))); g.fillPath(fa);
            toneRGB(tone, lit * 0.55f, r, gg, b);
            g.setColour(Colour(c8(r * 0.92f), c8(gg * 0.92f), c8(b * 0.92f))); g.fillPath(fb);
            if (rv.next() < 0.05f) {                                   /* (dust in a groove) */
                auto q = pt(a1, rTop + (R - rTop) * (0.3f + 0.6f * rv.next()));
                g.setColour((tone == WHITE ? Colour(0xff7b766d) : Colour(0xffd9d4c9)).withAlpha(0.45f));
                g.fillEllipse(q.x - 0.25f, q.y - 0.25f, 0.5f, 0.5f);
            }
        }
        g.setColour(Colour(0x40000000)); g.drawEllipse(cx - R + 0.3f, cy - R + 0.3f, d - 0.6f, d - 0.6f, 0.6f);
        /* the chamfer */
        const float rc = rTop + 0.2f, rIn = rc - juce::jmax(1.3f, d * 0.035f);
        for (int i = 0; i < 160; i++) {
            float a0 = 2.0f * PI * (float)i / 160.0f, a1 = a0 + 2.0f * PI / 160.0f + 0.01f;
            float lit = juce::jlimit(0.0f, 1.0f, std::pow(0.5f + 0.5f * std::cos(a0 - LIGHT), 2.2f) * bright * 1.05f);
            float r, gg, b;
            toneRGB(tone, 0.25f + 0.75f * lit, r, gg, b);
            juce::Path seg; seg.addPieSegment(cx - rc, cy - rc, 2 * rc, 2 * rc, a0, a1, rIn / rc);
            g.setColour(Colour(c8(r), c8(gg), c8(b))); g.fillPath(seg);
        }
        /* the top: slightly domed, satin */
        juce::Rectangle<float> top(cx - rIn, cy - rIn, 2 * rIn, 2 * rIn);
        float rt, gt, bt, rl, gl, bl;
        toneRGB(tone, 0.80f * bright, rt, gt, bt);
        toneRGB(tone, 0.55f, rl, gl, bl);
        juce::ColourGradient dome(Colour(c8(rt), c8(gt), c8(bt)), cx - rIn * 0.45f, cy - rIn * 0.5f,
                                  Colour(c8(rl), c8(gl), c8(bl)), cx + rIn * 0.9f, cy + rIn * 0.9f, true);
        g.setGradientFill(dome); g.fillEllipse(top);
        {
            juce::Graphics::ScopedSaveState ss(g);
            juce::Path cp; cp.addEllipse(top);
            g.reduceClipRegion(cp);
            Rng tx(variant * 31u + (juce::uint32)tone * 7u);
            for (int i = 0; i < (int)(rIn * rIn * 2.0f); i++) {        /* the plastic's fine matte grain */
                float px = top.getX() + tx.next() * top.getWidth(), py = top.getY() + tx.next() * top.getHeight();
                g.setColour(tx.next() < 0.5f ? Colour(0x0affffff) : Colour(0x0c000000));
                g.fillRect(px, py, 0.34f, 0.34f);
            }
            float hx = cx - rIn * 0.38f, hy = cy - rIn * 0.45f;
            juce::ColourGradient spot(Colour(tone == BLACK ? 0x30ffffff : 0x58ffffff), hx, hy, Colour(0x00ffffff), hx + rIn * 0.7f, hy + rIn * 0.5f, true);
            g.setGradientFill(spot); g.fillEllipse(top);
            for (int i = 0, n = 1 + (int)(rv.next() * 4.0f); i < n; i++) {   /* fine scuffs where fingers turned it */
                float a = rv.next() * 2.0f * PI, rr = rIn * (0.3f + 0.65f * rv.next()), len = 0.2f + rv.next() * 0.6f;
                juce::Path arc; arc.addCentredArc(cx, cy, rr, rr, 0.0f, a, a + len, true);
                g.setColour((tone == WHITE ? Colour(0xff000000) : Colour(0xffffffff)).withAlpha(0.04f + 0.05f * rv.next()));
                g.strokePath(arc, juce::PathStrokeType(0.25f));
            }
        }
        g.setColour(Colour(0x30000000)); g.drawEllipse(top, 0.45f);
        for (int i = 0, n = (int)(rv.next() * 3.0f); i < n; i++) {     /* dust on the top */
            float a = rv.next() * 2.0f * PI, rr = rIn * rv.next() * 0.85f, sz = 0.12f + rv.next() * 0.2f;
            g.setColour((tone == WHITE ? Colour(0xff6d6860) : Colour(0xffd8d4ca)).withAlpha(0.3f + 0.3f * rv.next()));
            g.fillEllipse(cx + std::sin(a) * rr - sz, cy - std::cos(a) * rr - sz, 2 * sz, 2 * sz);
        }
    }
    {   /* every pixel inside the skirt opaque (the panel never shows through a knob) */
        Image::BitmapData bd(img, Image::BitmapData::readWrite);
        const float cx = size * 0.5f * KS, cy = (size * 0.5f - 2.0f) * KS, R = (d * 0.5f - 0.6f) * KS;
        for (int y = 0; y < bd.height; y++)
            for (int x = 0; x < bd.width; x++) {
                float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy;
                if (dx * dx + dy * dy > R * R) continue;
                auto c = bd.getPixelColour(x, y);
                if (c.getAlpha() < 255) bd.setPixelColour(x, y, c.withAlpha((juce::uint8)255));
            }
    }
    (*knobCache)[ck] = img;
    return img;
}

/* ------------------------------------------------------------------------------- the fader caps --- */
/* a cap as the Super Gemini's: two faces sloping to a ridge across it, a printed line in the ridge, its shadow on the
 * panel; white, red or dark grey */
Image faderCap(Tone tone, juce::uint32 variant)
{
    if (capCache == nullptr) capCache = new std::map<int, Image>();
    int key = (int)tone * 1000 + (int)(variant % 997u);
    if (auto it = capCache->find(key); it != capCache->end()) return it->second;
    Rng rv(variant * 69069u + 7u);
    float br = 1.0f + rv.bi() * 0.04f;
    Image im(Image::ARGB, (int)(40 * SCALE * 1.5f), (int)(34 * SCALE * 1.5f), true, juce::SoftwareImageType());
    juce::Graphics g(im);
    g.addTransform(juce::AffineTransform::scale(SCALE * 1.5f));
    juce::Rectangle<float> c(3, 4, 34, 24);
    juce::Path p; p.addRoundedRectangle(c, 2.5f);
    juce::DropShadow(Colour(0x55000000), 6, { 2, 5 }).drawForPath(g, p);
    juce::DropShadow(Colour(0x80000000), 2, { 1, 1 }).drawForPath(g, p);
    float r, gg, b, r2, g2, b2, r3, g3, b3;
    toneRGB(tone, 0.95f * br, r, gg, b);        /* the upper face, toward the light */
    toneRGB(tone, 0.62f * br, r2, g2, b2);      /* the ridge */
    toneRGB(tone, 0.42f * br, r3, g3, b3);      /* the lower face */
    juce::ColourGradient up(Colour(c8(r), c8(gg), c8(b)), 0, c.getY(), Colour(c8(r2), c8(g2), c8(b2)), 0, c.getCentreY(), false);
    g.setGradientFill(up); g.fillRoundedRectangle(c.withHeight(c.getHeight() * 0.55f), 2.5f);
    juce::ColourGradient dn(Colour(c8(r3), c8(g3), c8(b3)), 0, c.getCentreY(), Colour(c8(r2 * 0.9f), c8(g2 * 0.9f), c8(b2 * 0.9f)), 0, c.getBottom(), false);
    g.setGradientFill(dn); g.fillRoundedRectangle(c.withTrimmedTop(c.getHeight() * 0.5f), 2.5f);
    g.setColour(Colour(0x55ffffff)); g.drawLine(c.getX() + 2, c.getY() + 0.7f, c.getRight() - 2, c.getY() + 0.7f, 0.8f);
    g.setColour(Colour(0x70000000)); g.drawRoundedRectangle(c, 2.5f, 0.7f);
    /* the line in the ridge: dark on white, white on red and dark */
    g.setColour(tone == WHITE ? Colour(0xff3a3c40).withAlpha(0.9f) : Colour(0xfff6f4ef).withAlpha(0.92f));
    g.fillRect(c.getX() + 3.5f, c.getCentreY() - 0.9f, c.getWidth() - 7.0f, 1.8f);
    for (int i = 0; i < 3; i++) {                                  /* scuffs and dust */
        float x = c.getX() + 3 + rv.next() * (c.getWidth() - 6), y = c.getY() + 2 + rv.next() * (c.getHeight() - 4);
        g.setColour((tone == WHITE ? Colour(0xff000000) : Colour(0xffffffff)).withAlpha(0.05f + 0.07f * rv.next()));
        g.drawLine(x, y, x + 2.0f + rv.next() * 4.0f, y + rv.bi(), 0.35f);
    }
    (*capCache)[key] = im;
    return im;
}

void faderSlot(juce::Graphics &g, juce::Rectangle<float> r)
{
    const float w = juce::jmin(r.getWidth(), r.getHeight());
    g.setColour(Colour(0x90ffffff)); g.fillRoundedRectangle(r.translated(0.6f, 0.8f).expanded(0.6f), w * 0.5f);
    g.setColour(Colour(0xff17171a)); g.fillRoundedRectangle(r, w * 0.5f);
    g.setColour(Colour(0xff050506)); g.fillRoundedRectangle(r.reduced(0.8f, 0.8f), w * 0.4f);
}

/* ------------------------------------------------------------------------------------ the toggles --- */
static Colour chromeAt(juce::Point<float> n, float t, float spec = 1.0f)
{
    float facing = juce::jlimit(-1.0f, 1.0f, n.x * LDIR.x + n.y * LDIR.y);
    float base = 0.28f + 0.30f * (1.0f - t) + 0.35f * juce::jmax(0.0f, facing) * t;
    float hot = std::pow(juce::jmax(0.0f, facing), 18.0f) * spec * t;
    float v = juce::jlimit(0.0f, 1.0f, base + hot * 0.9f - juce::jmax(0.0f, -facing) * 0.16f * t);
    return Colour::fromFloatRGBA(v * 0.97f, v * 0.98f, v, 1.0f);
}

/* the black housing: a glossy rounded slot the lever stands in, sunk a little into the panel, and the chrome bushing */
void toggleHousing(juce::Graphics &g, juce::Rectangle<float> r, bool vertical, juce::uint32 variant)
{
    Rng rv(variant * 2654435761u + 7u);
    float rad = std::min(r.getWidth(), r.getHeight()) * 0.5f;
    juce::Path p; p.addRoundedRectangle(r, rad);
    juce::DropShadow(Colour(0x40000000), 4, { 1, 2 }).drawForPath(g, p);
    g.setColour(Colour(0x55ffffff)); g.drawRoundedRectangle(r.expanded(0.8f).translated(0.3f, 0.6f), rad + 0.8f, 0.7f);
    juce::ColourGradient body(Colour(0xff2a2a2e), r.getX(), r.getY(), Colour(0xff09090a), r.getRight(), r.getBottom(), false);
    g.setGradientFill(body); g.fillPath(p);
    /* its gloss: the lamp in the plastic's upper left curve */
    juce::Path hl; hl.addRoundedRectangle(r.reduced(r.getWidth() * 0.18f, r.getHeight() * 0.1f).translated(-r.getWidth() * 0.08f, -r.getHeight() * 0.02f), rad * 0.6f);
    juce::ColourGradient gl(Colour(0x30ffffff), r.getX(), r.getY(), Colour(0x00ffffff), r.getCentreX(), r.getCentreY(), false);
    g.setGradientFill(gl); g.fillPath(hl);
    g.setColour(Colour(0xff000000)); g.drawRoundedRectangle(r, rad, 0.7f);
    /* the slot the lever moves in */
    auto c = r.getCentre();
    juce::Rectangle<float> slot = vertical ? juce::Rectangle<float>(r.getWidth() * 0.34f, r.getHeight() * 0.72f).withCentre(c)
                                           : juce::Rectangle<float>(r.getWidth() * 0.72f, r.getHeight() * 0.34f).withCentre(c);
    g.setColour(Colour(0xff000000)); g.fillRoundedRectangle(slot, std::min(slot.getWidth(), slot.getHeight()) * 0.5f);
    /* the bushing: a short threaded chrome collar round the slot's middle */
    float bu = std::min(r.getWidth(), r.getHeight()) * 0.33f;
    juce::ColourGradient bg(Colour(0xffd9dce0), c.x + LDIR.x * bu, c.y + LDIR.y * bu, Colour(0xff26272a), c.x - LDIR.x * bu, c.y - LDIR.y * bu, false);
    bg.addColour(0.35, Colour(0xff8a8d92));
    g.setGradientFill(bg); g.fillEllipse(c.x - bu, c.y - bu, 2 * bu, 2 * bu);
    for (int i = 1; i <= 2; i++) {
        float rr = bu * (1.0f - 0.18f * (float)i);
        g.setColour(Colour(0x50000000)); g.drawEllipse(c.x - rr, c.y - rr + 0.3f, 2 * rr, 2 * rr, 0.4f);
        g.setColour(Colour(0x30ffffff)); g.drawEllipse(c.x - rr, c.y - rr - 0.2f, 2 * rr, 2 * rr, 0.3f);
    }
    float hole = bu * 0.5f;
    g.setColour(Colour(0xff060607)); g.fillEllipse(c.x - hole, c.y - hole, 2 * hole, 2 * hole);
    (void)rv;
}

void toggleBat(juce::Graphics &g, juce::Point<float> c, juce::Point<float> tilt, float length, juce::uint32 variant)
{
    Rng rv(variant * 40503u + 3u);
    auto tip = c + tilt * length;
    auto d = tip - c;
    float L = std::sqrt(d.x * d.x + d.y * d.y);
    const float w0 = length * 0.17f, w1 = length * 0.12f, ball = length * 0.21f;
    juce::Point<float> ax = L > 0.5f ? juce::Point<float>(d.x / L, d.y / L) : juce::Point<float>(0.0f, -1.0f);
    juce::Point<float> nx(-ax.y, ax.x);
    {   /* its shadow on the panel: soft, away from the lamp */
        juce::Point<float> sh(-LDIR.x * length * 0.5f, -LDIR.y * length * 0.5f);
        for (int i = 0; i < 5; i++) {
            float k = (float)i;
            g.setColour(Colour(0xff000000).withAlpha(0.08f - 0.012f * k));
            juce::Path s; s.startNewSubPath(c); s.lineTo(tip + sh * (0.6f + 0.1f * k));
            g.strokePath(s, juce::PathStrokeType(w0 * (1.4f + 0.45f * k), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        auto bs = tip + sh * 0.75f;
        g.setColour(Colour(0x2a000000)); g.fillEllipse(bs.x - ball * 1.3f, bs.y - ball * 1.1f, ball * 2.6f, ball * 2.2f);
    }
    if (L > 0.5f) {
        juce::Path rod;
        rod.startNewSubPath(c + nx * w0); rod.lineTo(tip + nx * w1); rod.lineTo(tip - nx * w1); rod.lineTo(c - nx * w0); rod.closeSubPath();
        float side = nx.x * LDIR.x + nx.y * LDIR.y;
        float lit = side > 0 ? 1.0f : -1.0f;
        auto mid = (c + tip) * 0.5f;
        juce::ColourGradient cg(Colour(0xff2a2b2e), mid.x + nx.x * w0 * lit, mid.y + nx.y * w0 * lit, Colour(0xff3a3b3e),
                                mid.x - nx.x * w0 * lit, mid.y - nx.y * w0 * lit, false);
        cg.addColour(0.12, Colour(0xff9ca0a6));
        cg.addColour(0.26, Colour(0xfffafbfc));
        cg.addColour(0.40, Colour(0xffb5b9be));
        cg.addColour(0.64, Colour(0xff4b4d51));
        cg.addColour(0.86, Colour(0xffc9ccd0));                         /* (the light panel reflected along the far side) */
        g.setGradientFill(cg); g.fillPath(rod);
        juce::ColourGradient lg(Colour(0x30000000), c.x, c.y, Colour(0x00000000), tip.x, tip.y, false);
        g.setGradientFill(lg); g.fillPath(rod);
        g.setColour(Colour(0x60000000)); g.strokePath(rod, juce::PathStrokeType(0.35f));
        for (int i = 0; i < 2; i++) {
            float t0 = 0.2f + 0.6f * rv.next(), off = rv.bi() * w1 * 0.6f;
            auto p0 = c + d * t0 + nx * off;
            g.setColour(Colour(0x30ffffff)); g.drawLine(p0.x, p0.y, p0.x + ax.x * 2.5f, p0.y + ax.y * 2.5f, 0.25f);
        }
    }
    {   /* the ball tip: a polished sphere - the room, the lamp's hot spot, the light panel's rim */
        juce::ColourGradient sg(Colour(0xfff2f4f6), tip.x + LDIR.x * ball * 0.45f, tip.y + LDIR.y * ball * 0.45f, Colour(0xff222326),
                                tip.x - LDIR.x * ball * 1.1f, tip.y - LDIR.y * ball * 1.1f, true);
        sg.addColour(0.35, Colour(0xff9a9ea4));
        sg.addColour(0.7, Colour(0xff45474b));
        g.setGradientFill(sg); g.fillEllipse(tip.x - ball, tip.y - ball, 2 * ball, 2 * ball);
        juce::Path rim; rim.addCentredArc(tip.x, tip.y, ball - 0.35f, ball - 0.35f, 0.0f, 1.9f, 3.6f, true);
        g.setColour(Colour(0x90dde1e6)); g.strokePath(rim, juce::PathStrokeType(0.7f));
        auto hs = tip + LDIR * (ball * 0.42f);
        juce::ColourGradient hg(Colour(0xf0ffffff), hs.x, hs.y, Colour(0x00ffffff), hs.x + ball * 0.5f, hs.y, true);
        g.setGradientFill(hg); g.fillEllipse(hs.x - ball * 0.5f, hs.y - ball * 0.5f, ball, ball);
        g.setColour(Colour(0xffffffff)); g.fillEllipse(hs.x - ball * 0.13f, hs.y - ball * 0.1f, ball * 0.26f, ball * 0.2f);
        g.setColour(Colour(0x80000000)); g.drawEllipse(tip.x - ball, tip.y - ball, 2 * ball, 2 * ball, 0.4f);
        if (rv.next() < 0.4f) {                                        /* a fingerprint's dullness on some */
            g.setColour(Colour(0x14ffffff));
            g.fillEllipse(tip.x - ball * 0.6f + rv.bi() * ball * 0.2f, tip.y - ball * 0.2f, ball * 1.0f, ball * 0.8f);
        }
    }
}

/* ------------------------------------------------------------------------------------ the buttons --- */
void button(juce::Graphics &g, juce::Rectangle<float> r, bool dark, bool down, juce::uint32 variant)
{
    Rng rv(variant * 2246822519u + 3u);
    float rad = 2.2f;
    juce::Path p; p.addRoundedRectangle(r, rad);
    if (!down) {
        juce::DropShadow(Colour(0x48000000), 6, { 2, 5 }).drawForPath(g, p);
        juce::DropShadow(Colour(0x60000000), 2, { 1, 1 }).drawForPath(g, p);
    } else juce::DropShadow(Colour(0x50000000), 2, { 0, 1 }).drawForPath(g, p);
    float br = 1.0f + rv.bi() * 0.03f;
    Colour top = dark ? Colour(0xff4a4a4f) : Colour(0xfff1f1ee), bot = dark ? Colour(0xff2a2a2e) : Colour(0xffc9cac7);
    top = top.withMultipliedBrightness(br); bot = bot.withMultipliedBrightness(br);
    /* the cap: its skirt (the sides, seen a little) and its top, slightly dished */
    juce::ColourGradient side(top, 0, r.getY(), bot.darker(0.15f), 0, r.getBottom(), false);
    g.setGradientFill(side); g.fillPath(p);
    auto t = r.reduced(2.2f, 2.0f).withTrimmedBottom(2.0f);
    juce::ColourGradient face(top.brighter(dark ? 0.05f : 0.02f), t.getX(), t.getY(), bot.brighter(0.05f), t.getRight(), t.getBottom(), false);
    g.setGradientFill(face); g.fillRoundedRectangle(t, rad * 0.8f);
    g.setColour(Colour(dark ? 0x1cffffff : 0x70ffffff)); g.drawLine(t.getX() + 1, t.getY() + 0.5f, t.getRight() - 1, t.getY() + 0.5f, 0.7f);
    g.setColour(Colour(dark ? 0x60000000 : 0x40000000)); g.drawRoundedRectangle(r, rad, 0.7f);
    juce::ColourGradient dish(Colour(dark ? 0x10ffffff : 0x26ffffff), t.getCentreX() - t.getWidth() * 0.2f, t.getCentreY() - t.getHeight() * 0.2f,
                              Colour(0x00ffffff), t.getRight(), t.getBottom(), true);
    g.setGradientFill(dish); g.fillRoundedRectangle(t, rad * 0.8f);
    for (int i = 0; i < 2; i++) {                                   /* dust and a scuff */
        float x = t.getX() + 2 + rv.next() * (t.getWidth() - 4), y = t.getY() + 3 + rv.next() * (t.getHeight() - 5);
        g.setColour((dark ? Colour(0xffd8d4ca) : Colour(0xff6f6a62)).withAlpha(0.2f + 0.25f * rv.next()));
        g.fillEllipse(x, y, 0.5f, 0.5f);
    }
}

void led(juce::Graphics &g, juce::Point<float> c, float r, float on)
{
    on = juce::jlimit(0.0f, 1.0f, on);
    /* its bezel in the panel, the dome, the glow when lit */
    {   /* its seat: a soft dark ring where it sits in the plastic, the lamp's shadow a hair down and right */
        juce::ColourGradient seat(Colour(0x5a000000), c.x + 0.3f, c.y + 0.4f, Colour(0x00000000), c.x + 0.3f + r + 1.6f, c.y + 0.4f, true);
        seat.addColour((double)(r / (r + 1.6f)), Colour(0x48000000));
        g.setGradientFill(seat); g.fillEllipse(c.x + 0.3f - r - 1.6f, c.y + 0.4f - r - 1.6f, 2 * r + 3.2f, 2 * r + 3.2f);
    }
    if (on > 0.02f)
        for (int i = 5; i >= 1; i--) { g.setColour(Colour(0xffff2a1a).withAlpha(0.06f * on)); g.fillEllipse(c.x - r - (float)i * 1.1f, c.y - r - (float)i * 1.1f, 2 * r + (float)i * 2.2f, 2 * r + (float)i * 2.2f); }
    juce::ColourGradient lg(Colour(0xffff8a70).withAlpha(0.35f + 0.65f * on), c.x - r * 0.3f, c.y - r * 0.4f,
                            Colour(0xffe0180c).withMultipliedBrightness(0.32f + 0.68f * on), c.x + r, c.y + r, true);
    g.setGradientFill(lg); g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour(Colour(0x70ffffff)); g.fillEllipse(c.x - r * 0.5f, c.y - r * 0.62f, r * 0.6f, r * 0.42f);
}

/* ------------------------------------------------------------------------------------- the ribbon --- */
void ribbon(juce::Graphics &g, juce::Rectangle<float> r)
{
    juce::Path p; p.addRoundedRectangle(r, 4.0f);
    juce::DropShadow(Colour(0x50000000), 8, { 2, 5 }).drawForPath(g, p);
    juce::ColourGradient body(Colour(0xff5d636a), r.getX(), r.getY(), Colour(0xff40454b), r.getX(), r.getBottom(), false);
    body.addColour(0.48, Colour(0xff4d5359));
    body.addColour(0.52, Colour(0xff454a50));
    g.setGradientFill(body); g.fillPath(p);
    /* the soft-touch surface: a fine grain, the lamp's long dull sheen */
    Rng rv(0x71b0u);
    for (int i = 0; i < (int)(r.getWidth() * r.getHeight() / 9.0f); i++) {
        float x = r.getX() + rv.next() * r.getWidth(), y = r.getY() + rv.next() * r.getHeight();
        g.setColour(rv.next() < 0.5f ? Colour(0x0cffffff) : Colour(0x10000000));
        g.fillRect(x, y, 0.5f, 0.5f);
    }
    juce::ColourGradient sheen(Colour(0x1effffff), r.getX() + r.getWidth() * 0.15f, r.getY(), Colour(0x00ffffff), r.getX() + r.getWidth() * 0.6f, r.getY() + r.getHeight(), false);
    g.setGradientFill(sheen); g.fillPath(p);
    g.setColour(Colour(0x40ffffff)); g.drawLine(r.getX() + 4, r.getY() + 0.8f, r.getRight() - 4, r.getY() + 0.8f, 0.8f);
    g.setColour(Colour(0x80000000)); g.drawRoundedRectangle(r, 4.0f, 0.9f);
    /* its end caps: darker moulded plastic */
    for (int e = 0; e < 2; e++) {
        auto cap = e ? r.withLeft(r.getRight() - 88.0f) : r.withWidth(88.0f);
        juce::Path cp; cp.addRoundedRectangle(cap.reduced(0, -3.0f), 5.0f);
        juce::ColourGradient cg(Colour(0xff4a4f55), cap.getX(), cap.getY() - 3, Colour(0xff2b2e33), cap.getX(), cap.getBottom() + 3, false);
        g.setGradientFill(cg); g.fillPath(cp);
        g.setColour(Colour(0x30ffffff)); g.drawLine(cap.getX() + 4, cap.getY() - 2.2f, cap.getRight() - 4, cap.getY() - 2.2f, 0.8f);
        g.setColour(Colour(0x90000000)); g.strokePath(cp, juce::PathStrokeType(0.9f));
    }
}

/* the bender: a black lever in its slot, moved sideways and pushed up (toward the panel) */
void bender(juce::Graphics &g, juce::Rectangle<float> slot, float x, float push)
{
    juce::Path s; s.addRoundedRectangle(slot, 5.0f);
    g.setColour(Colour(0x50ffffff)); g.drawRoundedRectangle(slot.expanded(1.0f).translated(0.4f, 0.8f), 6.0f, 0.8f);
    juce::ColourGradient sg(Colour(0xff050506), slot.getX(), slot.getY(), Colour(0xff1d1d20), slot.getX(), slot.getBottom(), false);
    g.setGradientFill(sg); g.fillPath(s);
    float cx = slot.getCentreX() + x * slot.getWidth() * 0.32f, cy = slot.getCentreY() - push * slot.getHeight() * 0.12f;
    juce::Rectangle<float> lever(cx - slot.getHeight() * 0.32f, cy - slot.getHeight() * 0.4f, slot.getHeight() * 0.64f, slot.getHeight() * 0.8f);
    juce::Path lp; lp.addRoundedRectangle(lever, 3.0f);
    juce::DropShadow(Colour(0x90000000), 5, { 2, 3 }).drawForPath(g, lp);
    juce::ColourGradient lg(Colour(0xff4a4b50), lever.getX(), lever.getY(), Colour(0xff121214), lever.getRight(), lever.getBottom(), false);
    g.setGradientFill(lg); g.fillPath(lp);
    g.setColour(Colour(0x40ffffff)); g.drawLine(lever.getX() + 2, lever.getY() + 1, lever.getRight() - 2, lever.getY() + 1, 0.8f);
    for (int i = 1; i < 6; i++) {                                   /* the grip's ridges */
        float y = lever.getY() + lever.getHeight() * (float)i / 6.0f;
        g.setColour(Colour(0x40000000)); g.drawLine(lever.getX() + 2, y, lever.getRight() - 2, y, 0.8f);
        g.setColour(Colour(0x14ffffff)); g.drawLine(lever.getX() + 2, y - 0.8f, lever.getRight() - 2, y - 0.8f, 0.5f);
    }
}

} // namespace sg_art
