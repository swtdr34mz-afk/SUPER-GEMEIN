/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
/* The panel's materials drawn at the screen's own pixel density (PROBLEM 12's and TREEGONE's way, the coat white):
 * the white powder coat on the steel, the lamp's fall-off and its broken reflection, a few years of use; the knobs
 * and the fader caps rendered pixel by pixel as the solid things they are. The lamp: above, to the left. */
#include "Art.h"
#include <cmath>
#include <map>

namespace sg_art {
namespace {
/* the lamp: up and to the left (unit vector in the panel's plane, y down) */
const float LX = -0.62f, LY = -0.78f;
const float VIEW_TAN = 0.36f;                                 /* (the view: 20 degrees from straight down, from in front) */
struct V3 { float x, y, z; };
inline V3 nrm(V3 v) { float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); return { v.x / l, v.y / l, v.z / l }; }
inline float dot3(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float hash2(int x, int y, int s)
{
    juce::uint32 h = (juce::uint32)x * 374761393u + (juce::uint32)y * 668265263u + (juce::uint32)s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xffff) / 65535.0f;
}
const V3 LAMP = nrm({ LX * 0.62f, LY * 0.62f, 0.78f });
const V3 FILL = nrm({ 0.55f, 0.35f, 0.75f });                 /* (the room: dim, from the right and in front) */
const V3 EYE = nrm({ 0.0f, VIEW_TAN, 1.0f });

/* a surface's light, per colour channel: n its normal, alb (linear), ks/shin its gloss */
V3 shade(V3 n, V3 alb, float ks, float shin, float env)
{
    float diff = std::max(0.0f, dot3(n, LAMP)) * 1.0f + std::max(0.0f, dot3(n, FILL)) * 0.24f;
    float amb = 0.13f + 0.10f * n.z;
    V3 h = nrm({ LAMP.x + EYE.x, LAMP.y + EYE.y, LAMP.z + EYE.z });
    float sp = std::pow(std::max(0.0f, dot3(n, h)), shin) * ks * (shin + 8.0f) / 40.0f;
    V3 h2 = nrm({ FILL.x + EYE.x, FILL.y + EYE.y, FILL.z + EYE.z });
    sp += std::pow(std::max(0.0f, dot3(n, h2)), shin * 0.6f) * ks * 0.10f;
    float nv = std::max(0.0f, dot3(n, EYE));
    float fr = (0.04f + 0.96f * std::pow(1.0f - nv, 5.0f)) * env;
    float k = amb + diff;
    return { alb.x * k + sp + fr, alb.y * k + sp + fr, alb.z * k + sp * 1.02f + fr * 1.04f };
}
inline juce::uint8 toSrgb(float v)
{
    v = juce::jlimit(0.0f, 1.0f, v);
    v = v <= 0.0031308f ? 12.92f * v : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
    return (juce::uint8)juce::jlimit(0, 255, (int)std::lround(v * 255.0f));
}
/* the plastics: the upper layer's warm white, the lower layer's cyan, the dark grey, the black */
V3 albedo(Tone t, float var)
{
    switch (t) {
    case WHITE: return { 0.80f * var, 0.78f * var, 0.72f * var };
    case CYAN:  return { 0.010f * var, 0.40f * var, 0.52f * var };
    case DARK:  return { 0.040f * var, 0.041f * var, 0.044f * var };
    default:    return { 0.017f * var, 0.017f * var, 0.019f * var };
    }
}

/* the knob as a height field (pixels, centred on its axis) */
struct KnobShape {
    float R, H, ribs, ribDepth, turn, dish, rTop, rShoulder;
    float height(float x, float y, float *rib = nullptr) const
    {
        float r2 = x * x + y * y;
        if (r2 >= R * R) return 0.0f;
        float r = std::sqrt(r2), th = std::atan2(y, x);
        float s = 0.5f + 0.5f * std::cos(ribs * (th - turn));
        s = s * s * (3.0f - 2.0f * s);
        if (rib) *rib = s;
        float Rw = R * (1.0f - ribDepth * (1.0f - s)), Rs = Rw * rShoulder, Rt = R * rTop;
        const float side = 0.86f;
        if (r >= Rw) return 0.0f;
        if (r >= Rs) return H * side * (Rw - r) / (Rw - Rs);
        if (r >= Rt) {
            float t = (r - Rt) / juce::jmax(0.001f, Rs - Rt);
            return H * (side + (1.0f - side) * std::sqrt(juce::jmax(0.0f, 1.0f - t * t)));
        }
        float q = r / Rt;
        return H - dish * H * (1.0f - q * q);
    }
};

/* plain pointers, freed with the last window (never function statics: the host may unload the DLL under its loader lock) */
struct Store {
    std::map<int, juce::Image> coat;
    std::map<juce::int64, juce::Image> knobs, caps;
};
Store *store = nullptr;
Store &get() { if (store == nullptr) store = new Store(); return *store; }

/* the coat's bumps, a tile: a dense field of soft round domes (the powder's orange-peel), lit by the lamp; light
 * where they face it, shaded where they turn away (faint: white paint) */
juce::Image makeCoat(float sc)
{
    using namespace juce;
    const int T = 512;
    std::vector<float> h((size_t)(T * T), 0.0f);
    Random rnd(7719);
    const float spacing = jmax(1.5f, 0.95f * sc);
    const int n = (int)((float)T / spacing);
    const float cell = (float)T / (float)n;
    for (int gy = 0; gy < n; gy++)
        for (int gx = 0; gx < n; gx++) {
            float cx = ((float)gx + 0.2f + 0.6f * rnd.nextFloat()) * cell, cy = ((float)gy + 0.2f + 0.6f * rnd.nextFloat()) * cell;
            float rad = cell * (0.42f + 0.18f * rnd.nextFloat()), amp = 0.7f + 0.5f * rnd.nextFloat();
            int x0 = (int)std::floor(cx - rad * 1.8f), x1 = (int)std::ceil(cx + rad * 1.8f);
            int y0 = (int)std::floor(cy - rad * 1.8f), y1 = (int)std::ceil(cy + rad * 1.8f);
            for (int y = y0; y <= y1; y++)
                for (int x = x0; x <= x1; x++) {
                    float dx = ((float)x - cx) / rad, dy = ((float)y - cy) / rad, e = dx * dx + dy * dy;
                    if (e < 3.2f) h[(size_t)(((y % T + T) % T) * T + ((x % T + T) % T))] += amp * std::exp(-e);
                }
        }
    /* and a slower, larger waviness under it (the coat flowed a little before it cured) */
    Image im(Image::ARGB, T, T, true);
    Image::BitmapData bd(im, Image::BitmapData::writeOnly);
    const float lz = 0.5f, ln = std::sqrt(LX * LX + LY * LY + lz * lz);
    const float lx = LX / ln, ly = LY / ln, lzz = lz / ln, k = 0.9f;
    const float soft = jlimit(0.6f, 1.0f, sc * 0.5f);
    for (int y = 0; y < T; y++)
        for (int x = 0; x < T; x++) {
            float dx = h[(size_t)(y * T + (x + 1) % T)] - h[(size_t)(y * T + (x + T - 1) % T)];
            float dy = h[(size_t)(((y + 1) % T) * T + x)] - h[(size_t)(((y + T - 1) % T) * T + x)];
            float nx = -dx * k, ny = -dy * k, nl = std::sqrt(nx * nx + ny * ny + 1.0f);
            float v = (nx * lx + ny * ly + lzz) / nl - lzz + (rnd.nextFloat() - 0.5f) * 0.05f;
            Colour c = v > 0.0f ? Colours::white.withAlpha(soft * jmin(0.20f, v * 0.42f))
                                : Colour(0xff3a3530).withAlpha(soft * jmin(0.095f, -v * 0.17f));
            bd.setPixelColour(x, y, c);
        }
    return im;
}
} // namespace

void releaseRendered() { delete store; store = nullptr; }

/* ------------------------------------------------------------------------------------ the coat --- */
void coatFace(juce::Graphics &g, juce::Rectangle<float> r, float sc)
{
    using namespace juce;
    Graphics::ScopedSaveState ss(g);
    g.reduceClipRegion(r.toNearestInt());
    auto &cache = get().coat;
    int key = jlimit(4, 32, (int)std::lround(sc * 4.0f));
    auto it = cache.find(key);
    if (it == cache.end()) it = cache.emplace(key, makeCoat((float)key / 4.0f)).first;
    float k = 4.0f / (float)key;
    g.setFillType(FillType(it->second, AffineTransform::scale(k).translated(r.getX(), r.getY())));
    g.fillRect(r);
}

void coatPatches(juce::Graphics &g, juce::Rectangle<float> r)
{
    using namespace juce;
    /* the coat thicker and thinner in soft patches: a hair warmer, a hair greyer */
    Random rnd(1923);
    for (int i = 0; i < (int)(r.getWidth() * r.getHeight() / 9000.0f); i++) {
        float x = r.getX() + rnd.nextFloat() * r.getWidth(), y = r.getY() + rnd.nextFloat() * r.getHeight();
        float s = 40.0f + rnd.nextFloat() * 180.0f;
        Colour c = rnd.nextFloat() < 0.5f ? Colour(0xfffbf8f0) : Colour(0xffc9c6bd);
        g.setGradientFill(ColourGradient(c.withAlpha(0.09f), x, y, c.withAlpha(0.0f), x + s, y, true));
        g.fillEllipse(x - s, y - s, s * 2.0f, s * 2.0f);
    }
}

void lampFalloff(juce::Graphics &g, juce::Rectangle<float> r)
{
    using namespace juce;
    /* the lamp above the top left: the sheet brighter there, the lower right in its own shade */
    ColourGradient fall(Colours::white.withAlpha(0.10f), r.getX() + r.getWidth() * 0.12f, r.getY(), Colour(0xff2a2620).withAlpha(0.16f),
                        r.getRight(), r.getBottom(), true);
    fall.addColour(0.45, Colours::transparentWhite);
    g.setGradientFill(fall);
    g.fillRect(r);
    /* the bottom edge a touch darker (the panel tips away from the lamp there) */
    g.setGradientFill(ColourGradient(Colours::transparentBlack, 0, r.getBottom() - 120.0f, Colour(0xff1c1915).withAlpha(0.07f), 0, r.getBottom(), false));
    g.fillRect(r.withTop(r.getBottom() - 120.0f));
}

void lampReflection(juce::Graphics &g, juce::Rectangle<float> r, float px)
{
    using namespace juce;
    /* a long soft streak across the upper left, where the lamp would show in a smooth sheet: only the coat's crowns
     * catch it, so it shows in broken patches, brighter at its heart */
    Random rnd(5150);
    auto c = Point<float>(r.getX() + r.getWidth() * 0.30f, r.getY() + r.getHeight() * 0.22f);
    const float len = r.getWidth() * 0.28f, wid = r.getHeight() * 0.11f, ang = 0.30f;
    Graphics::ScopedSaveState ss(g);
    g.reduceClipRegion(r.toNearestInt());
    g.addTransform(AffineTransform::rotation(ang, c.x, c.y));
    ColourGradient base(Colours::white.withAlpha(0.16f), c.x, c.y, Colours::transparentWhite, c.x + len, c.y, true);
    base.addColour(0.5, Colours::white.withAlpha(0.05f));
    g.setGradientFill(base);
    g.fillEllipse(c.x - len, c.y - wid, len * 2.0f, wid * 2.0f);
    const int n = (int)(2600.0f / jmax(0.3f, px));
    for (int i = 0; i < n; i++) {
        float u = rnd.nextFloat() * 2.0f - 1.0f, v = rnd.nextFloat() * 2.0f - 1.0f, e = u * u + v * v;
        if (e > 1.0f) continue;
        float a = (1.0f - e) * (1.0f - e) * (0.05f + 0.20f * rnd.nextFloat() * rnd.nextFloat());
        float s = px * (1.0f + 2.5f * rnd.nextFloat());
        g.setColour(Colours::white.withAlpha(a));
        g.fillEllipse(c.x + u * len, c.y + v * wid, s * 2.2f, s);
    }
}

void panelEdge(juce::Graphics &g, juce::Rectangle<float> r)
{
    using namespace juce;
    /* the folded steel edge: the top catches the lamp, the bottom in shadow, the sides in between */
    for (int i = 0; i < 5; i++) {
        float a = 0.5f - 0.09f * (float)i;
        auto e = r.reduced((float)i + 0.5f);
        g.setColour(Colours::white.withAlpha(a));
        g.drawLine(e.getX(), e.getY(), e.getRight(), e.getY(), 1.0f);
        g.drawLine(e.getX(), e.getY(), e.getX(), e.getBottom(), 1.0f);
        g.setColour(Colour(0xff201c18).withAlpha(a * 0.55f));
        g.drawLine(e.getX(), e.getBottom(), e.getRight(), e.getBottom(), 1.0f);
        g.drawLine(e.getRight(), e.getY(), e.getRight(), e.getBottom(), 1.0f);
    }
}

void wear(juce::Graphics &g, juce::Rectangle<float> r, float px, const std::vector<juce::Point<float>> &played,
          const std::vector<juce::Rectangle<float>> &keepOut)
{
    using namespace juce;
    Random rnd(4242);
    auto P = [&](float mx, float my) { return Point<float>(r.getX() + mx * r.getWidth(), r.getY() + my * r.getHeight()); };
    auto clear = [&](Point<float> p, float rr) {
        for (auto &k : keepOut) if (k.expanded(rr).contains(p)) return false;
        return true;
    };
    /* round the knobs played most: the coat a hair polished close round the knob, faint circular scratches */
    for (auto c : played) {
        float rr = 26.0f + rnd.nextFloat() * 6.0f;
        ColourGradient cg(Colours::white.withAlpha(0.0f), c.x, c.y, Colours::white.withAlpha(0.0f), c.x + rr * 1.25f, c.y, true);
        cg.addColour(0.72, Colours::white.withAlpha(0.05f + 0.04f * rnd.nextFloat()));
        g.setGradientFill(cg);
        g.fillEllipse(Rectangle<float>(rr * 2.5f, rr * 2.5f).withCentre(c));
        for (int k = 0; k < 7; k++) {
            float a0 = rnd.nextFloat() * 6.283f, len = 0.2f + rnd.nextFloat() * 0.5f, rad = rr * (0.85f + rnd.nextFloat() * 0.3f);
            Path p;
            p.addCentredArc(c.x, c.y, rad, rad, 0.0f, a0, a0 + len, true);
            g.setColour(Colour(0xff6c665e).withAlpha(0.03f + 0.04f * rnd.nextFloat()));
            g.strokePath(p, PathStrokeType(px));
        }
    }
    /* finger grease where the hands rest and reach: the white a touch greyer and glossier, a print's faint arcs;
     * never on a control */
    for (int i = 0; i < 9; i++) {
        Point<float> c;
        int tries = 0;
        do c = P(0.04f + 0.92f * rnd.nextFloat(), 0.10f + 0.84f * rnd.nextFloat());
        while (!clear(c, 18.0f) && ++tries < 60);
        if (tries >= 60) continue;
        float w = 16.0f + rnd.nextFloat() * 20.0f, h = w * (0.65f + 0.3f * rnd.nextFloat());
        Graphics::ScopedSaveState s(g);
        g.addTransform(AffineTransform::rotation(rnd.nextFloat() * 3.14f, c.x, c.y));
        g.setGradientFill(ColourGradient(Colour(0xff8a8174).withAlpha(0.07f), c.x, c.y, Colour(0xff8a8174).withAlpha(0.0f), c.x + w * 0.5f, c.y, true));
        g.fillEllipse(c.x - w * 0.5f, c.y - h * 0.5f, w, h);
        for (int k = 0; k < 9; k++) {
            float rr = h * (0.12f + 0.045f * (float)k);
            Path arc;
            arc.addCentredArc(c.x, c.y + h * 0.15f, rr * 1.25f, rr, 0.0f, -1.3f, 1.3f, true);
            g.setColour(Colour(0xff7c7366).withAlpha(0.045f));
            g.strokePath(arc, PathStrokeType(px * 0.9f));
            g.setColour(Colours::white.withAlpha(0.05f));
            g.strokePath(arc, PathStrokeType(px * 0.6f), AffineTransform::translation(-px * 0.5f, -px * 0.5f));
        }
    }
    /* fine scratches: a groove's shadow and its lit lip (most along the hand's way across the panel) */
    for (int i = 0; i < 260; i++) {
        auto a = P(rnd.nextFloat(), rnd.nextFloat());
        float len = rnd.nextFloat() < 0.85f ? 4.0f + rnd.nextFloat() * 24.0f : 30.0f + rnd.nextFloat() * 100.0f;
        if (!clear(a, 2.0f)) continue;
        float ang = rnd.nextFloat() < 0.6f ? -0.3f + rnd.nextFloat() * 0.6f : rnd.nextFloat() * 3.14f;
        auto b = a + Point<float>(std::cos(ang), std::sin(ang)) * len;
        Path p;
        p.startNewSubPath(a);
        p.quadraticTo((a + b) * 0.5f + Point<float>(rnd.nextFloat() - 0.5f, rnd.nextFloat() - 0.5f) * len * 0.15f, b);
        float w = px * (0.9f + rnd.nextFloat() * 0.6f);
        PathStrokeType st(w, PathStrokeType::curved, PathStrokeType::rounded);
        g.setColour(Colour(0xff4a443c).withAlpha(len > 50.0f ? 0.05f : 0.07f + 0.07f * rnd.nextFloat()));
        g.strokePath(p, st, AffineTransform::translation(w * 0.5f, w * 0.6f));
        g.setColour(Colours::white.withAlpha(0.18f + 0.2f * rnd.nextFloat()));
        g.strokePath(p, st);
    }
    /* one deeper scratch near the lower right corner, a gig's souvenir: the coat cut to the grey primer */
    {
        auto a = P(0.80f, 0.955f), b = a + Point<float>(58.0f, -8.0f);
        Path p;
        p.startNewSubPath(a);
        p.cubicTo(a + Point<float>(18, -5), b + Point<float>(-20, 3), b);
        g.setColour(Colour(0xff3a342c).withAlpha(0.32f));
        g.strokePath(p, PathStrokeType(px * 1.7f), AffineTransform::translation(0.6f, 0.8f));
        g.setColour(Colour(0xff9a968e).withAlpha(0.6f));
        g.strokePath(p, PathStrokeType(px * 1.1f));
    }
    /* chips at the edges, bare steel with a dark lip */
    for (int i = 0; i < 24; i++) {
        float t = rnd.nextFloat();
        int side = rnd.nextInt(4);
        Point<float> c = side == 0 ? P(t, 0.0f) : side == 1 ? P(t, 1.0f) : side == 2 ? P(0.0f, t) : P(1.0f, t);
        if (side < 2) c.y += (side == 0 ? 1.0f : -1.0f) * rnd.nextFloat() * 3.0f;
        else c.x += (side == 2 ? 1.0f : -1.0f) * rnd.nextFloat() * 3.0f;
        Path chip;
        int n = 7 + rnd.nextInt(4);
        float s = 0.8f + rnd.nextFloat() * rnd.nextFloat() * 3.4f;
        for (int k = 0; k < n; k++) {
            float a = (float)k / (float)n * 6.283f;
            auto q = c + Point<float>(std::cos(a), std::sin(a)) * s * (0.45f + rnd.nextFloat() * 0.7f);
            if (k) chip.lineTo(q); else chip.startNewSubPath(q);
        }
        chip.closeSubPath();
        g.setColour(Colour(0xff2a2622).withAlpha(0.45f));
        g.strokePath(chip, PathStrokeType(px * 1.2f));
        g.setGradientFill(ColourGradient(Colour(0xffb9bab6), c.x - s, c.y - s, Colour(0xff5e5f5c), c.x + s, c.y + s, false));
        g.fillPath(chip);
    }
    /* dust: grey specks everywhere, gathered along the edges and in the corners */
    const int n = (int)(r.getWidth() * r.getHeight() * 0.0012f);
    for (int i = 0; i < n; i++) {
        float u = rnd.nextFloat(), v = rnd.nextFloat();
        if (rnd.nextFloat() < 0.45f) {
            int e = rnd.nextInt(4);
            if (e == 0) u = rnd.nextFloat() * rnd.nextFloat() * 0.05f;
            else if (e == 1) u = 1.0f - rnd.nextFloat() * rnd.nextFloat() * 0.05f;
            else if (e == 2) v = 1.0f - rnd.nextFloat() * rnd.nextFloat() * 0.08f;
            else v = rnd.nextFloat() * rnd.nextFloat() * 0.04f;
        }
        auto c = P(u, v);
        float s = px * (0.7f + 1.8f * rnd.nextFloat() * rnd.nextFloat());
        bool lint = rnd.nextFloat() < 0.25f;
        g.setColour((lint ? Colour(0xfff6f2ea) : Colour(0xff6e665a)).withAlpha(lint ? 0.4f : 0.10f + 0.24f * rnd.nextFloat()));
        g.fillEllipse(c.x, c.y, s, s * (0.6f + 0.7f * rnd.nextFloat()));
    }
    /* a fibre or two */
    for (int i = 0; i < 4; i++) {
        auto a = P(0.1f + 0.8f * rnd.nextFloat(), 0.15f + 0.8f * rnd.nextFloat());
        if (!clear(a, 16.0f)) continue;
        Path p;
        p.startNewSubPath(a);
        p.cubicTo(a + Point<float>(4, -3), a + Point<float>(8, 4), a + Point<float>(13 + 6 * rnd.nextFloat(), 1));
        g.setColour(Colour(0xff5e584e).withAlpha(0.22f));
        g.strokePath(p, PathStrokeType(px * 0.8f));
    }
}

/* ---------------------------------------------------------------------------------- the knobs --- */
static float knobR(float d) { return d * 0.5f * 0.84f; }
static juce::Point<float> knobTop(juce::Rectangle<float> r)
{
    const float d = juce::jmin(r.getWidth(), r.getHeight()), R = knobR(d), H = R * 0.6f;
    return r.getCentre().translated(0.0f, -H * VIEW_TAN);
}

void knobBody(juce::Graphics &g, juce::Rectangle<float> r, int seed, Tone tone)
{
    using namespace juce;
    Random rnd(seed * 7919 + 13);
    const float sc = jmax(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const float d = jmin(r.getWidth(), r.getHeight());
    const Point<float> c = r.getCentre();
    const float R = knobR(d), H = R * 0.6f;
    const bool light = tone == WHITE || tone == CYAN;
    /* the shadows on the panel: the dark ring where it stands, the lamp's soft shadow down and to the right */
    {
        const float off = jmin(H * 0.55f, d * 0.5f - R * 1.12f);
        const float ll = std::hypot(LAMP.x, LAMP.y);
        auto sh = c.translated(-LAMP.x / ll * off, -LAMP.y / ll * off);
        const float reach = d * 0.5f - off;
        ColourGradient cs(Colour(0xff1a1610).withAlpha(0.42f), sh.x, sh.y, Colours::transparentBlack, sh.x + reach, sh.y, true);
        cs.addColour(R / reach, Colour(0xff1a1610).withAlpha(0.30f));
        g.setGradientFill(cs);
        g.fillEllipse(Rectangle<float>(reach * 2.0f, reach * 2.0f).withCentre(sh));
        ColourGradient ao(Colours::black.withAlpha(0.6f), c.x, c.y, Colours::transparentBlack, c.x + R * 1.1f, c.y, true);
        ao.addColour(0.9, Colours::black.withAlpha(0.45f));
        g.setGradientFill(ao);
        g.fillEllipse(Rectangle<float>(R * 2.2f, R * 2.2f).withCentre(c));
    }
    /* the body, rendered: one of six for its size and plastic (each its own shade, its ribs turned its own way, its
     * own worn side), kept */
    const float Rp = R * sc, Hp = H * sc;
    const int variant = (int)((unsigned)seed % 6u);
    Random vr(variant * 7717 + (int)tone * 31 + 1);
    KnobShape k{ Rp, Hp, 40.0f, 0.03f, vr.nextFloat() * 6.283f, 0.025f, 0.72f, 0.88f };
    const float polishA = vr.nextFloat() * 6.283f;
    const V3 alb = albedo(tone, 0.90f + 0.2f * vr.nextFloat());
    const int W = (int)std::ceil(d * sc);
    auto &made = get().knobs;
    const juce::int64 key = ((juce::int64)W << 12) | ((juce::int64)tone << 4) | variant;
    auto it = made.find(key);
    if (it == made.end()) {
        Image img(Image::ARGB, jmax(1, W), jmax(1, W), true);
        {
            Image::BitmapData bd(img, Image::BitmapData::writeOnly);
            const float cx = (float)W * 0.5f, cy = (float)W * 0.5f;
            const int steps = jmax(10, (int)(Hp * VIEW_TAN * 1.5f));
            for (int py = 0; py < W; py++)
                for (int px = 0; px < W; px++) {
                    V3 acc{ 0, 0, 0 };
                    float cov = 0.0f;
                    for (int sub = 0; sub < 4; sub++) {
                        float sx = (float)px + 0.25f + 0.5f * (float)(sub & 1) - cx;
                        float sy = (float)py + 0.25f + 0.5f * (float)(sub >> 1) - cy;
                        if (sx * sx + (sy + Hp * VIEW_TAN * 0.5f) * (sy + Hp * VIEW_TAN * 0.5f) > (Rp + Hp * VIEW_TAN) * (Rp + Hp * VIEW_TAN) + 4.0f) continue;
                        float zPrev = Hp, z = Hp;
                        bool hit = false;
                        for (int i = 1; i <= steps; i++) {
                            z = Hp * (1.0f - (float)i / (float)steps);
                            if (k.height(sx, sy + z * VIEW_TAN) >= z) { hit = true; break; }
                            zPrev = z;
                        }
                        if (!hit || z <= 0.0f) continue;
                        float lo = z, hi = zPrev;
                        for (int t = 0; t < 7; t++) {
                            float m = 0.5f * (lo + hi);
                            if (k.height(sx, sy + m * VIEW_TAN) >= m) lo = m; else hi = m;
                        }
                        float hz = lo, hy = sy + hz * VIEW_TAN;
                        if (hz < 0.02f * Hp) continue;
                        const float e = 0.3f;
                        float rib = 0.0f;
                        k.height(sx, hy, &rib);
                        float dx = (k.height(sx + e, hy) - k.height(sx - e, hy)) / (2.0f * e);
                        float dy = (k.height(sx, hy + e) - k.height(sx, hy - e)) / (2.0f * e);
                        V3 n = nrm({ -dx, -dy, 1.0f });
                        float rr = std::sqrt(sx * sx + hy * hy) / Rp, zz = hz / Hp;
                        float ks, shin, env;
                        V3 a = alb;
                        if (zz > 0.995f - k.dish && rr < k.rTop) {         /* the top: matte, a fine grain */
                            float gx = hash2((int)(sx * 1.7f), (int)(hy * 1.7f), seed) - 0.5f, gy = hash2((int)(hy * 1.7f) + 99, (int)(sx * 1.7f), seed) - 0.5f;
                            n = nrm({ n.x + gx * 0.08f, n.y + gy * 0.08f, n.z });
                            ks = light ? 0.08f : 0.05f; shin = 8.0f; env = 0.03f;
                            float lift = 1.04f;                              /* (the top a hair lighter: the mould's skin) */
                            a = { a.x * lift, a.y * lift, a.z * lift };
                        } else if (zz > 0.85f) {                           /* the rounded edge: smooth, the highlight */
                            ks = light ? 0.35f : 0.55f; shin = 60.0f; env = 0.10f;
                        } else {                                           /* the ribbed side: satin, the crests worn smoother */
                            float aa = std::atan2(hy, sx);
                            float pol = std::pow(0.5f + 0.5f * std::cos(aa - polishA), 6.0f);
                            ks = (light ? 0.12f : 0.20f) + 0.22f * rib + 0.22f * pol * rib;
                            shin = 24.0f + 30.0f * rib; env = 0.07f;
                            float dirt = 1.0f - 0.18f * (1.0f - rib);        /* (grime in the valleys) */
                            a = { a.x * dirt, a.y * dirt, a.z * dirt };
                        }
                        V3 s = shade(n, a, ks, shin, env);
                        acc = { acc.x + s.x, acc.y + s.y, acc.z + s.z };
                        cov += 1.0f;
                    }
                    if (cov <= 0.0f) continue;
                    bd.setPixelColour(px, py, Colour::fromRGBA(toSrgb(acc.x / cov), toSrgb(acc.y / cov), toSrgb(acc.z / cov),
                                                               (juce::uint8)std::lround(cov / 4.0f * 255.0f)));
                }
        }
        it = made.emplace(key, img).first;
    }
    g.setOpacity(1.0f);
    g.drawImage(it->second, Rectangle<float>(d, d).withCentre(c), RectanglePlacement::stretchToFit);
    /* its own history: a little dust on the top, more of it at the foot of the ribs */
    {
        auto tc = c.translated(0.0f, -H * VIEW_TAN);
        float rt = R * k.rTop;
        int n = 2 + rnd.nextInt(6);
        for (int i = 0; i < n; i++) {
            float rr = rt * std::sqrt(rnd.nextFloat()) * 0.92f, aa = rnd.nextFloat() * 6.283f;
            auto p = tc.getPointOnCircumference(rr, aa);
            float s = d * (0.006f + 0.010f * rnd.nextFloat());
            g.setColour((light ? Colour(0xff7a7262) : Colour(0xffcfcac0)).withAlpha(0.16f + 0.26f * rnd.nextFloat()));
            g.fillEllipse(Rectangle<float>(s, s * (0.6f + 0.6f * rnd.nextFloat())).withCentre(p));
        }
        for (int i = 0; i < 3 + rnd.nextInt(5); i++) {
            float aa = -2.6f + rnd.nextFloat() * 2.0f;
            auto p = c.getPointOnCircumference(R * (0.9f + 0.06f * rnd.nextFloat()), aa + 1.5708f);
            float s = d * (0.006f + 0.008f * rnd.nextFloat());
            g.setColour((light ? Colour(0xff6e6656) : Colour(0xffcfcac0)).withAlpha(0.14f + 0.2f * rnd.nextFloat()));
            g.fillEllipse(Rectangle<float>(s, s).withCentre(p));
        }
    }
}

void knobPointer(juce::Graphics &g, juce::Rectangle<float> r, float pos, float sweep, Tone tone)
{
    using namespace juce;
    const float d = jmin(r.getWidth(), r.getHeight()), rt = knobR(d) * 0.72f;
    const Point<float> c = knobTop(r);
    const float ang = -sweep * MathConstants<float>::pi + pos * 2.0f * sweep * MathConstants<float>::pi;
    auto p0 = c.getPointOnCircumference(rt * 0.16f, ang), p1 = c.getPointOnCircumference(rt * 0.93f, ang);
    const float w = jmax(1.3f, d * 0.05f);
    const bool darkLine = tone == WHITE;
    g.setColour(Colours::black.withAlpha(darkLine ? 0.12f : 0.35f));
    g.drawLine({ p0.translated(0.35f, 0.5f), p1.translated(0.35f, 0.5f) }, w * 1.15f);
    if (darkLine) g.setColour(Colour(0xff26272b));
    else {
        float lit = 0.5f + 0.5f * std::cos(ang - std::atan2(LY, LX) - 1.5708f);
        g.setColour(Colour(0xffe9e6de).interpolatedWith(Colour(0xfffbfaf6), lit));
    }
    g.drawLine({ p0, p1 }, w);
    g.setColour(Colours::white.withAlpha(darkLine ? 0.12f : 0.35f));
    g.drawLine({ p0.translated(-0.2f, -0.25f), p1.translated(-0.2f, -0.25f) }, w * 0.3f);
}

/* ------------------------------------------------------------------------------- the fader caps --- */
void faderCapBody(juce::Graphics &g, juce::Rectangle<float> cap, int seed, float height, Tone tone)
{
    using namespace juce;
    Random rnd(seed * 977 + 31);
    const float sc = jmax(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const float hw = cap.getWidth() * 0.5f * sc, hh = cap.getHeight() * 0.5f * sc, Hp = height * sc;
    const float pad = 3.0f * sc;
    const int W = (int)std::ceil(hw * 2.0f + pad * 2.0f), Hh = (int)std::ceil(hh * 2.0f + pad * 2.0f + Hp * VIEW_TAN);
    const bool light = tone == WHITE || tone == CYAN;
    const int variant = (int)((unsigned)seed % 8u);
    /* its shadows on the panel: where it stands, and the lamp's, down and to the right */
    auto base = cap;
    g.setColour(Colour(0xff1a1610).withAlpha(0.20f));
    g.fillRoundedRectangle(base.translated(height * 0.5f, height * 0.6f).expanded(2.5f, 2.0f), 4.0f);
    g.setColour(Colour(0xff1a1610).withAlpha(0.28f));
    g.fillRoundedRectangle(base.translated(height * 0.3f, height * 0.38f).expanded(1.0f, 0.8f), 3.0f);
    g.setColour(Colours::black.withAlpha(light ? 0.28f : 0.5f));
    g.fillRoundedRectangle(base.expanded(0.6f), 2.5f);
    auto &made = get().caps;
    const juce::int64 key = ((juce::int64)W << 24) | ((juce::int64)Hh << 8) | ((juce::int64)tone << 4) | variant;
    auto it = made.find(key);
    if (it == made.end()) {
        Random vr(variant * 313 + (int)tone * 7 + 5);
        const float fil = jmin(hw, hh) * 0.32f;
        const float lineY = (vr.nextFloat() - 0.5f) * 0.4f * sc, lineW = 0.85f * sc;
        const V3 alb = albedo(tone, 0.9f + 0.2f * vr.nextFloat());
        auto hf = [&](float x, float y, int *mat) -> float {
            float ax = std::abs(x), ay = std::abs(y), ex = hw - ax, ey = hh - ay;
            if (ex <= 0.0f || ey <= 0.0f) return 0.0f;
            float rx = fil - ex, ry = fil - ey, din;
            if (rx > 0.0f && ry > 0.0f) din = fil - std::sqrt(rx * rx + ry * ry);
            else din = jmin(ex, ey);
            if (din <= 0.0f) return 0.0f;
            const float wall = Hp * 0.18f;
            float z;
            if (din < wall) z = Hp * 0.80f * din / wall;
            else if (din < wall + fil * 0.8f) {
                float t = 1.0f - (din - wall) / (fil * 0.8f);
                z = Hp * (0.80f + 0.20f * std::sqrt(jmax(0.0f, 1.0f - t * t)));
            } else z = Hp;
            float q = y / hh;
            z -= Hp * 0.10f * (1.0f - q * q) * jmin(1.0f, (din - wall) / (fil + 0.01f));
            if (mat) *mat = 0;
            if (din > wall + fil * 0.5f) {
                float yy = y - lineY;
                if (std::abs(yy) < lineW) { if (mat) *mat = 1; }
                else {
                    float a = std::abs(yy) - 2.0f * sc;
                    if (a > 0.0f && a < 6.6f * sc) {
                        float ph = std::fmod(a, 2.2f * sc) / (2.2f * sc);
                        float v = jmax(0.0f, 1.0f - std::abs(ph - 0.5f) / 0.22f);
                        z -= Hp * (light ? 0.05f : 0.09f) * v;
                    }
                }
            }
            return z;
        };
        Image img(Image::ARGB, jmax(1, W), jmax(1, Hh), true);
        {
            Image::BitmapData bd(img, Image::BitmapData::writeOnly);
            const float cx = (float)W * 0.5f, cy = pad + hh + Hp * VIEW_TAN;
            const int steps = jmax(10, (int)(Hp * VIEW_TAN * 1.5f));
            for (int py = 0; py < Hh; py++)
                for (int px = 0; px < W; px++) {
                    V3 acc{ 0, 0, 0 };
                    float cov = 0.0f;
                    for (int sub = 0; sub < 4; sub++) {
                        float sx = (float)px + 0.25f + 0.5f * (float)(sub & 1) - cx;
                        float sy = (float)py + 0.25f + 0.5f * (float)(sub >> 1) - cy;
                        float zPrev = Hp, z = Hp;
                        bool hit = false;
                        for (int i = 1; i <= steps; i++) {
                            z = Hp * (1.0f - (float)i / (float)steps);
                            if (hf(sx, sy + z * VIEW_TAN, nullptr) >= z) { hit = true; break; }
                            zPrev = z;
                        }
                        if (!hit || z <= 0.0f) continue;
                        float lo = z, hi = zPrev;
                        for (int t = 0; t < 7; t++) {
                            float m = 0.5f * (lo + hi);
                            if (hf(sx, sy + m * VIEW_TAN, nullptr) >= m) lo = m; else hi = m;
                        }
                        float hz = lo, hy = sy + hz * VIEW_TAN;
                        if (hz < 0.02f * Hp) continue;
                        const float e = 0.3f;
                        int mat = 0;
                        hf(sx, hy, &mat);
                        float dx = (hf(sx + e, hy, nullptr) - hf(sx - e, hy, nullptr)) / (2.0f * e);
                        float dy = (hf(sx, hy + e, nullptr) - hf(sx, hy - e, nullptr)) / (2.0f * e);
                        V3 n = nrm({ -dx, -dy, 1.0f });
                        V3 s;
                        if (mat == 1) {                                     /* the line: paint, flat */
                            V3 la = light && tone == WHITE ? V3{ 0.02f, 0.02f, 0.022f } : V3{ 0.80f, 0.79f, 0.76f };
                            s = shade(nrm({ n.x * 0.3f, n.y * 0.3f, 1.0f }), la, 0.2f, 30.0f, 0.04f);
                        } else {
                            float gx = hash2((int)(sx * 1.5f), (int)(hy * 1.5f), variant) - 0.5f;
                            n = nrm({ n.x + gx * 0.06f, n.y, n.z });
                            bool front = hy > hh - fil * 0.9f;              /* (the front edge: rubbed smoother) */
                            s = shade(n, alb, front ? (light ? 0.35f : 0.55f) : (light ? 0.18f : 0.30f), front ? 60.0f : 34.0f, 0.08f);
                        }
                        acc = { acc.x + s.x, acc.y + s.y, acc.z + s.z };
                        cov += 1.0f;
                    }
                    if (cov <= 0.0f) continue;
                    bd.setPixelColour(px, py, Colour::fromRGBA(toSrgb(acc.x / cov), toSrgb(acc.y / cov), toSrgb(acc.z / cov),
                                                               (juce::uint8)std::lround(cov / 4.0f * 255.0f)));
                }
        }
        it = made.emplace(key, img).first;
    }
    auto at = Rectangle<float>((float)W / sc, (float)Hh / sc).withCentre({ cap.getCentreX(), cap.getCentreY() - height * VIEW_TAN * 0.5f });
    g.setOpacity(1.0f);                                        /* (drawImage takes the colour's alpha: the cap is solid) */
    g.drawImage(it->second, at, RectanglePlacement::stretchToFit);
    /* a speck of dust in a rib */
    if (rnd.nextFloat() < 0.7f) {
        g.setColour((light ? Colour(0xff6e6656) : Colour(0xffcfc8bb)).withAlpha(0.3f + 0.3f * rnd.nextFloat()));
        float dx = cap.getX() + 3.0f + rnd.nextFloat() * (cap.getWidth() - 6.0f);
        float dy = cap.getCentreY() - height * VIEW_TAN + (rnd.nextBool() ? 1.0f : -1.0f) * (3.0f + rnd.nextFloat() * 3.0f);
        g.fillEllipse(dx, dy, 0.9f + rnd.nextFloat() * 0.6f, 0.8f);
    }
}

} // namespace sg_art
