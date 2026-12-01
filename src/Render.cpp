/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
/* The panel's materials drawn at the screen's own pixel density (PROBLEM 12's and TREEGONE's way, the coat white):
 * the white powder coat on the steel, the lamp's fall-off and its broken reflection, a few years of use; the knobs
 * and the fader caps rendered pixel by pixel as the solid things they are. The lamp: above, to the left. */
#include "Art.h"
#include <cmath>
#include <map>
#include <atomic>
#include <functional>
#include <thread>
#include <vector>

namespace sg_art {
namespace {
/* the lamp: up and to the left (unit vector in the panel's plane, y down) */
float LX = -0.62f, LY = -0.78f;                              /* (set by setLight: the lamp's way across the panel) */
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
V3 LAMP = nrm({ LX * 0.62f, LY * 0.62f, 0.78f });
V3 FILL = nrm({ 0.55f, 0.35f, 0.75f });                       /* (the room: dim, from the other side and in front) */
V3 LAMPS[5];                                                  /* (the lamp a broad box: a few directions round it) */
float HARD = 0.55f;                                           /* (0: a big soft box, 1: a small hard lamp) */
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
    juce::Image patches;
    juce::Rectangle<float> patchesFor;
    std::map<juce::int64, juce::Image> knobs, caps, buttons;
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
            Colour c = v > 0.0f ? Colours::white.withAlpha(soft * jmin(0.09f, v * 0.2f))
                                : Colour(0xff000000).withAlpha(soft * jmin(0.16f, -v * 0.28f));
            bd.setPixelColour(x, y, c);
        }
    return im;
}
} // namespace

void releaseRendered() { delete store; store = nullptr; }

/* ------------------------------------------------------------------------------------ the light --- */
static Light current;
static V3 lightVec(float u, float v)
{
    float m = juce::jmin(1.0f, std::hypot(u, v));
    return nrm({ u, v, 1.25f - 0.9f * m });
}
void setLight(const Light &l)
{
    current = l;
    V3 L = lightVec(l.u, l.v);
    float h = std::hypot(L.x, L.y);
    if (h > 1e-3f) { LX = L.x / h; LY = L.y / h; } else { LX = 0.0f; LY = -1.0f; }
    LAMP = L;
    FILL = nrm({ -LX * 0.55f, -LY * 0.45f + 0.2f, 0.8f });
    HARD = juce::jlimit(0.0f, 1.0f, l.hard);
    const float s = 0.025f + 0.2f * (1.0f - HARD);
    LAMPS[0] = L;
    LAMPS[1] = nrm({ L.x + s, L.y, L.z }); LAMPS[2] = nrm({ L.x - s, L.y, L.z });
    LAMPS[3] = nrm({ L.x, L.y + s, L.z }); LAMPS[4] = nrm({ L.x, L.y - s, L.z });
}
const Light &light() { return current; }
void lightVector(float &x, float &y, float &z) { x = LAMP.x; y = LAMP.y; z = LAMP.z; }
Light scene(int i)
{
    Light l;
    l.scene = i;
    switch (i) {
    case 1: l.u = -0.92f; l.v = -0.12f; l.warm = -0.55f; l.hard = 0.25f; l.room = 1.0f; l.vignette = 0.06f; break;   /* DAYLIGHT */
    case 2: l.u = 0.86f; l.v = -0.38f; l.warm = 0.8f; l.hard = 0.7f; l.room = 0.74f; l.vignette = 0.35f; break;      /* EVENING */
    case 3: l.u = 0.0f; l.v = 0.62f; l.warm = -0.08f; l.hard = 0.92f; l.room = 0.86f; l.vignette = 0.22f; break;     /* STAGE */
    case 4: l.u = -0.22f; l.v = -0.5f; l.warm = 0.35f; l.hard = 0.55f; l.room = 0.3f; l.vignette = 0.45f; break;     /* NIGHT */
    default: break;                                                                                                 /* STUDIO */
    }
    return l;
}
const char *sceneName(int i)
{
    static const char *const N[5] = { "STUDIO", "DAYLIGHT", "EVENING", "STAGE", "NIGHT" };
    return N[juce::jlimit(0, 4, i)];
}
namespace { struct LightInit { LightInit() { setLight(Light()); } } lightInit; }
static std::atomic<bool> hqMode{ true };
void setHQ(bool hq) { hqMode.store(hq); }
bool isHQ() { return hqMode.load(); }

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
    /* the coat thicker and thinner in soft patches: a hair warmer, a hair greyer. Soft as they are, painted once
       small and laid over stretched (the same at every size, a fraction of the work) */
    auto &st = get();
    const float q = 0.25f;
    if (!st.patches.isValid() || st.patchesFor != r) {
        Image im(Image::ARGB, jmax(1, (int)std::ceil(r.getWidth() * q)), jmax(1, (int)std::ceil(r.getHeight() * q)), true);
        Graphics pg(im);
        pg.addTransform(AffineTransform::translation(-r.getX(), -r.getY()).scaled(q));
        Random rnd(1923);
        for (int i = 0; i < (int)(r.getWidth() * r.getHeight() / 9000.0f); i++) {
            float x = r.getX() + rnd.nextFloat() * r.getWidth(), y = r.getY() + rnd.nextFloat() * r.getHeight();
            float s = 40.0f + rnd.nextFloat() * 180.0f;
            Colour c = rnd.nextFloat() < 0.5f ? Colour(0xfffbf8f0) : Colour(0xffc9c6bd);
            pg.setGradientFill(ColourGradient(c.withAlpha(0.09f), x, y, c.withAlpha(0.0f), x + s, y, true));
            pg.fillEllipse(x - s, y - s, s * 2.0f, s * 2.0f);
        }
        st.patches = im;
        st.patchesFor = r;
    }
    g.setOpacity(1.0f);
    g.drawImage(st.patches, r, RectanglePlacement::stretchToFit);
}

void lampFalloff(juce::Graphics &g, juce::Rectangle<float> r)
{
    using namespace juce;
    /* the lamp's side of the sheet brighter, the far side in its own shade (stronger the lower and harder the lamp) */
    const float m = jmin(1.0f, std::hypot(current.u, current.v));
    auto near = Point<float>(r.getCentreX() + LX * r.getWidth() * 0.45f * m, r.getCentreY() + LY * r.getHeight() * 0.6f * m);
    auto far = Point<float>(r.getCentreX() - LX * r.getWidth() * 0.55f, r.getCentreY() - LY * r.getHeight() * 0.65f);
    const float k = 0.55f + 0.6f * m * (0.5f + 0.5f * HARD);
    ColourGradient fall(Colours::white.withAlpha(0.10f * k), near.x, near.y, Colour(0xff2a2620).withAlpha(0.15f * k), far.x, far.y, true);
    fall.addColour(0.45, Colours::transparentWhite);
    g.setGradientFill(fall);
    g.fillRect(r);
    g.setGradientFill(ColourGradient(Colours::transparentBlack, 0, r.getBottom() - 120.0f, Colour(0xff1c1915).withAlpha(0.07f), 0, r.getBottom(), false));
    g.fillRect(r.withTop(r.getBottom() - 120.0f));
}

void lampReflection(juce::Graphics &g, juce::Rectangle<float> r, float px)
{
    using namespace juce;
    /* a long streak where the lamp would show in a smooth sheet (on the lamp's side; a hard lamp a smaller, brighter
     * streak, a soft box a broad faint one): only the coat's crowns catch it, so it shows in broken patches */
    Random rnd(5150);
    const float m = jmin(1.0f, std::hypot(current.u, current.v));
    auto c = Point<float>(r.getCentreX() + LX * r.getWidth() * 0.26f * (0.4f + m), r.getCentreY() + LY * r.getHeight() * 0.36f * (0.4f + m));
    const float soft = 1.0f - HARD;
    const float len = r.getWidth() * (0.16f + 0.18f * soft), wid = r.getHeight() * (0.06f + 0.08f * soft);
    const float ang = std::atan2(LY, LX) + 1.5708f + 0.25f;
    const float bright = 0.75f + 0.6f * HARD;
    Graphics::ScopedSaveState ss(g);
    g.reduceClipRegion(r.toNearestInt());
    g.addTransform(AffineTransform::rotation(ang, c.x, c.y));
    ColourGradient base(Colours::white.withAlpha(0.16f * bright), c.x, c.y, Colours::transparentWhite, c.x + len, c.y, true);
    base.addColour(0.5, Colours::white.withAlpha(0.05f * bright));
    g.setGradientFill(base);
    g.fillEllipse(c.x - len, c.y - wid, len * 2.0f, wid * 2.0f);
    const int n = (int)(2600.0f / jmax(0.3f, px));
    for (int i = 0; i < n; i++) {
        float u = rnd.nextFloat() * 2.0f - 1.0f, v = rnd.nextFloat() * 2.0f - 1.0f, e = u * u + v * v;
        if (e > 1.0f) continue;
        float a = (1.0f - e) * (1.0f - e) * (0.05f + 0.20f * rnd.nextFloat() * rnd.nextFloat()) * bright;
        float s = px * (1.0f + 2.5f * rnd.nextFloat());
        g.setColour(Colours::white.withAlpha(jmin(1.0f, a)));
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
        g.setColour(Colour(0xff000000).withAlpha(len > 50.0f ? 0.06f : 0.08f + 0.08f * rnd.nextFloat()));
        g.strokePath(p, st, AffineTransform::translation(w * 0.5f, w * 0.6f));
        g.setColour(Colour(0xffc9ccd0).withAlpha(len > 50.0f ? 0.05f : 0.07f + 0.08f * rnd.nextFloat()));   /* (the bare aluminium in the groove) */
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
        g.setColour((lint ? Colour(0xfff6f2ea) : Colour(0xffb4b0a8)).withAlpha(lint ? 0.4f : 0.07f + 0.16f * rnd.nextFloat()));   /* (pale on the dark anodising) */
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
/* ------------------------------------------------------------------- the things handled every day --- */
namespace {
float vnoise(float x, float y, int s)
{
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float fx = x - (float)xi, fy = y - (float)yi;
    fx = fx * fx * (3.0f - 2.0f * fx); fy = fy * fy * (3.0f - 2.0f * fy);
    float a = hash2(xi, yi, s), b = hash2(xi + 1, yi, s), c = hash2(xi, yi + 1, s), d = hash2(xi + 1, yi + 1, s);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
float fbm(float x, float y, int s)
{
    return 0.5f * vnoise(x, y, s) + 0.27f * vnoise(x * 2.03f, y * 2.03f, s + 101) + 0.14f * vnoise(x * 4.1f, y * 4.1f, s + 202)
           + 0.09f * vnoise(x * 8.3f, y * 8.3f, s + 303);
}
inline float sstep(float a, float b, float x) { float t = juce::jlimit(0.0f, 1.0f, (x - a) / (b - a)); return t * t * (3.0f - 2.0f * t); }
/* a fingertip's grease (u, v in its own frame, -1..1): ridges in a loop, smeared, faded to its edge */
float printAt(float u, float v, int seed)
{
    float r = std::sqrt(u * u + v * v * 0.75f);
    if (r >= 1.0f) return 0.0f;
    float wu = u + 0.35f * (fbm(u * 1.3f + 7.0f, v * 1.3f, seed) - 0.5f), wv = v + 0.35f * (fbm(u * 1.3f, v * 1.3f + 4.0f, seed + 5) - 0.5f);
    float cu = wu * 1.25f, cv = (wv + 0.35f) * 0.85f;
    float loop = std::sqrt(cu * cu + cv * cv) + 0.22f * cv * std::fabs(cu) - 0.12f * cu;
    float ridge = 0.5f + 0.5f * std::sin(loop * 7.0f * 6.2832f);
    float smear = sstep(0.2f, 0.75f, fbm(u * 0.9f + 3.0f, v * 3.5f, seed + 13));
    return (1.0f - sstep(0.4f, 1.0f, r)) * (0.45f * smear + 0.55f * ridge) * (0.5f + 0.5f * smear);
}
/* rows on all the cores (each row its own: the picture the same however many there are) */
void rows(int H, const std::function<void(int)> &row)
{
    std::atomic<int> next{ 0 };
    auto work = [&] { for (int y; (y = next.fetch_add(2)) < H;) for (int yy = y; yy < std::min(H, y + 2); yy++) row(yy); };
    unsigned n = juce::jlimit(1u, 12u, std::thread::hardware_concurrency());
    std::vector<std::thread> pool;
    for (unsigned i = 1; i < n; i++) pool.emplace_back(work);
    work();
    for (auto &t : pool) t.join();
}
/* the panel under a solid (heights h(x, y)): how much of the lamp it sees, and how close the solid stands */
template <typename HF> float panelShade(HF &&h, float x, float y, float Hmax, float reach, int nl)
{
    float lit = 0.0f;
    for (int li = 0; li < nl; li++) {
        const V3 &L = LAMPS[li];
        bool hit = false;
        const float k = 1.0f / L.z, step = Hmax / 9.0f;
        for (float z = step * 0.5f; z <= Hmax; z += step)
            if (h(x + L.x * k * z, y + L.y * k * z) > z) { hit = true; break; }
        lit += hit ? 0.0f : 1.0f / (float)nl;
    }
    /* the contact: the dark seam right round its foot, fading over a short reach */
    float near = 0.0f;
    for (int i = 0; i < 8; i++) {
        float a = (float)i * 0.785f;
        if (h(x + std::cos(a) * reach, y + std::sin(a) * reach) > 0.0f) near += 0.125f;
        if (h(x + std::cos(a) * reach * 0.4f, y + std::sin(a) * reach * 0.4f) > 0.0f) near += 0.125f;
    }
    return (1.0f - lit) * 0.42f + juce::jmin(1.0f, near) * 0.38f;
}
inline juce::PixelARGB px4(V3 c, float a, float sh)   /* (the solid over its shadow, premultiplied) */
{
    auto cl = [](float v) { return juce::jlimit(0.0f, 1.0f, v); };
    a = cl(a); sh = cl(sh);
    float A = a + sh * (1.0f - a);
    if (A <= 0.0f) return juce::PixelARGB(0, 0, 0, 0);
    /* the shadow: warm dark (the white coat's own colour in the dark) */
    float r = c.x * a + 0.05f * sh * (1.0f - a), g = c.y * a + 0.045f * sh * (1.0f - a), b = c.z * a + 0.038f * sh * (1.0f - a);
    auto s8 = [](float v) { return toSrgb(v); };
    float k = 1.0f / A;
    return juce::PixelARGB((juce::uint8)std::lround(A * 255.0f), (juce::uint8)std::lround(s8(r * k) * A),
                           (juce::uint8)std::lround(s8(g * k) * A), (juce::uint8)std::lround(s8(b * k) * A));
}
} // namespace

/* ---------------------------------------------------------------------------------- the knobs --- */
static float knobR(float d) { return d * 0.5f * 0.84f; }
static juce::Point<float> knobTop(juce::Rectangle<float> r)
{
    const float d = juce::jmin(r.getWidth(), r.getHeight()), R = knobR(d), H = R * 0.6f;
    return r.getCentre().translated(0.0f, -H * VIEW_TAN);
}

/* Each knob its own: its plastic a shade off the others, its ribs turned its own way, and its own history - how much
 * it has been turned (the crests polished where the fingers grip it, grime in the valleys), a thumb's shine on its
 * top, now and then a fingerprint or a fine scuff. Rendered with its shadow on the panel: the lamp's soft shadow
 * and the dark seam at its foot, traced. */
void knobBody(juce::Graphics &g, juce::Rectangle<float> r, int seed, Tone tone)
{
    using namespace juce;
    const bool hq = isHQ();
    const int NS = hq ? 4 : (g.getInternalContext().getPhysicalPixelScaleFactor() >= 1.5f ? 1 : 2), NL = hq ? 5 : 1;
    if (!hq) seed = seed % 6;                                  /* (SQ: six of each size and plastic, shared) */
    Random rnd(seed * 7919 + 13);
    const float sc = jmax(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const float d = jmin(r.getWidth(), r.getHeight());
    const Point<float> c = r.getCentre();
    const float R = knobR(d), H = R * 0.6f;
    const bool light = tone == WHITE || tone == CYAN;
    const float S = d * 1.5f;                                  /* (the picture: the knob and its shadow) */
    const int W = (int)std::ceil(S * sc);
    auto &made = get().knobs;
    const juce::int64 key = ((juce::int64)W << 40) | ((juce::int64)hq << 36) | ((juce::int64)tone << 32) | (juce::int64)(juce::uint32)seed;
    auto it = made.find(key);
    if (it == made.end()) {
        Random vr(seed * 31 + (int)tone);
        const float Rp = R * sc, Hp = H * sc;
        const float use = 0.12f + 0.5f * vr.nextFloat() * vr.nextFloat() + 0.15f * vr.nextFloat();   /* (most a little, some more) */
        KnobShape k{ Rp, Hp, 40.0f, 0.03f, vr.nextFloat() * 6.283f, 0.02f + 0.012f * vr.nextFloat(), 0.72f, 0.88f };
        const float polishA = vr.nextFloat() * 6.283f, polishW = 3.0f + 5.0f * vr.nextFloat();
        V3 alb = albedo(tone, 0.94f + 0.12f * vr.nextFloat());
        if (tone == WHITE) { float y = 0.03f * vr.nextFloat(); alb = { alb.x, alb.y * (1.0f - y * 0.4f), alb.z * (1.0f - y) }; }   /* (some a hair yellowed) */
        const float thumbX = (vr.nextFloat() - 0.5f) * 0.6f, thumbY = (vr.nextFloat() - 0.5f) * 0.6f, thumb = use * (0.5f + vr.nextFloat());
        const bool printed = vr.nextFloat() < 0.35f;
        const float prA = vr.nextFloat() * 6.283f, prS = 0.6f + 0.4f * vr.nextFloat();
        const int nScuff = vr.nextFloat() < 0.5f ? 1 + vr.nextInt(3) : 0;
        float scuff[3][4];
        for (int i = 0; i < 3; i++) for (int j = 0; j < 4; j++) scuff[i][j] = vr.nextFloat();
        const int sd = seed;
        Image img(Image::ARGB, jmax(1, W), jmax(1, W), true);
        {
            Image::BitmapData bd(img, Image::BitmapData::writeOnly);
            const float cx = (float)W * 0.5f, cy = (float)W * 0.5f;
            const int steps = jmax(10, (int)(Hp * VIEW_TAN * 1.5f));
            auto hfun = [&](float x, float y) { return k.height(x, y); };
            rows(W, [&](int py) {
                for (int px = 0; px < W; px++) {
                    V3 acc{ 0, 0, 0 };
                    float cov = 0.0f, sh = 0.0f;
                    for (int sub = 0; sub < NS; sub++) {
                        float sx = (float)px + (NS == 1 ? 0.5f : 0.25f + 0.5f * (float)((NS == 2 ? sub * 3 : sub) & 1)) - cx;
                        float sy = (float)py + (NS == 1 ? 0.5f : 0.25f + 0.5f * (float)((NS == 2 ? sub * 3 : sub) >> 1)) - cy;
                        bool hit = false;
                        float z = Hp, zPrev = Hp;
                        if (sx * sx + (sy + Hp * VIEW_TAN * 0.5f) * (sy + Hp * VIEW_TAN * 0.5f) <= (Rp + Hp * VIEW_TAN) * (Rp + Hp * VIEW_TAN) + 4.0f)
                            for (int i = 1; i <= steps; i++) {
                                z = Hp * (1.0f - (float)i / (float)steps);
                                if (k.height(sx, sy + z * VIEW_TAN) >= z) { hit = true; break; }
                                zPrev = z;
                            }
                        if (!hit || z <= 0.0f) {
                            /* the panel: the knob's shadow on it */
                            if (sx * sx + sy * sy < Rp * Rp * 2.6f) sh += panelShade(hfun, sx, sy, Hp, Rp * 0.16f, NL);
                            continue;
                        }
                        float lo = z, hi = zPrev;
                        for (int t = 0; t < 7; t++) {
                            float m = 0.5f * (lo + hi);
                            if (k.height(sx, sy + m * VIEW_TAN) >= m) lo = m; else hi = m;
                        }
                        float hz = lo, hy = sy + hz * VIEW_TAN;
                        if (hz < 0.02f * Hp) { sh += 0.75f; continue; }
                        const float e = 0.3f;
                        float rib = 0.0f;
                        k.height(sx, hy, &rib);
                        float dx = (k.height(sx + e, hy) - k.height(sx - e, hy)) / (2.0f * e);
                        float dy = (k.height(sx, hy + e) - k.height(sx, hy - e)) / (2.0f * e);
                        V3 n = nrm({ -dx, -dy, 1.0f });
                        float rr = std::sqrt(sx * sx + hy * hy) / Rp, zz = hz / Hp;
                        float ks, shin, env;
                        V3 a = alb;
                        float ux = sx / Rp, uy = hy / Rp;
                        if (zz > 0.995f - k.dish && rr < k.rTop) {         /* the top: matte, its grain; a thumb's shine */
                            float gx = hash2((int)(sx * 1.7f), (int)(hy * 1.7f), sd) - 0.5f, gy = hash2((int)(hy * 1.7f) + 99, (int)(sx * 1.7f), sd) - 0.5f;
                            float tq = std::hypot(ux - thumbX, uy - thumbY);
                            float polish = thumb * (1.0f - sstep(0.1f, 0.55f, tq)) * (0.6f + 0.4f * fbm(ux * 3.0f, uy * 3.0f, sd));
                            float rough = 0.08f * (1.0f - 0.7f * polish);
                            n = nrm({ n.x + gx * rough, n.y + gy * rough, n.z });
                            ks = (light ? 0.07f : 0.05f) + 0.35f * polish; shin = 8.0f + 40.0f * polish; env = 0.03f + 0.05f * polish;
                            float lift = 1.035f;
                            a = { a.x * lift, a.y * lift, a.z * lift };
                            if (printed) {                                   /* a fingerprint's grease: a faint sheen, the ridges */
                                float cs = std::cos(prA), sn = std::sin(prA);
                                float pu = (ux * cs - uy * sn) / (0.42f * prS), pv = (ux * sn + uy * cs) / (0.5f * prS);
                                float pr = printAt(pu, pv, sd + 7);
                                ks += 0.15f * pr; shin = jmax(shin, 20.0f * pr + shin * (1.0f - pr));
                                float dk = 1.0f - 0.05f * pr;
                                a = { a.x * dk, a.y * dk, a.z * dk };
                            }
                            for (int i = 0; i < nScuff; i++) {               /* a fine scuff: lighter, matte */
                                float x0 = (scuff[i][0] - 0.5f) * 1.0f, y0 = (scuff[i][1] - 0.5f) * 1.0f, ang = scuff[i][2] * 3.14f, len = 0.15f + 0.35f * scuff[i][3];
                                float qx = ux - x0, qy = uy - y0;
                                float al = qx * std::cos(ang) + qy * std::sin(ang), ac = -qx * std::sin(ang) + qy * std::cos(ang);
                                if (std::fabs(al) < len && std::fabs(ac) < 0.012f) {
                                    float m = light ? 0.93f : 1.6f;
                                    a = { a.x * m, a.y * m, a.z * m }; ks *= 0.4f;
                                }
                            }
                        } else if (zz > 0.85f) {                           /* the rounded edge: smooth, worn shinier where gripped */
                            float aa = std::atan2(hy, sx);
                            float pol = std::pow(0.5f + 0.5f * std::cos(aa - polishA), polishW) * use;
                            ks = (light ? 0.30f : 0.50f) + 0.4f * pol; shin = 50.0f + 50.0f * pol; env = 0.10f;
                        } else {                                           /* the ribbed side: crests polished, grime in the valleys */
                            float aa = std::atan2(hy, sx);
                            float pol = std::pow(0.5f + 0.5f * std::cos(aa - polishA), polishW) * use * 1.6f;
                            ks = (light ? 0.10f : 0.18f) + 0.22f * rib * (0.4f + pol);
                            shin = 20.0f + 36.0f * rib * (0.5f + pol);
                            env = 0.06f;
                            float grime = (1.0f - rib) * (0.10f + 0.28f * use) * (0.6f + 0.8f * fbm(aa * 4.0f, zz * 3.0f, sd + 3))
                                          * (1.0f - 0.6f * pol) * (light ? 1.0f : 0.3f);
                            float low = 1.0f - 0.25f * (1.0f - zz) * (light ? 1.0f : 0.0f);   /* (dust settled at the foot) */
                            a = { a.x * (1.0f - grime) * low, a.y * (1.0f - grime * 1.05f) * low, a.z * (1.0f - grime * 1.15f) * low };
                        }
                        V3 s = shade(n, a, ks, shin, env);
                        acc = { acc.x + s.x, acc.y + s.y, acc.z + s.z };
                        cov += 1.0f;
                    }
                    V3 col = cov > 0.0f ? V3{ acc.x / cov, acc.y / cov, acc.z / cov } : V3{ 0, 0, 0 };
                    float a = cov / (float)NS, shA = sh / (float)NS;
                    if (a <= 0.0f && shA < 0.003f) continue;
                    *(juce::PixelARGB *)bd.getPixelPointer(px, py) = px4(col, a, shA);
                }
            });
        }
        it = made.emplace(key, img).first;
    }
    g.setOpacity(1.0f);
    g.drawImage(it->second, Rectangle<float>(S, S).withCentre(c), RectanglePlacement::stretchToFit);
    /* dust on the top, more of it at the foot of the ribs (the side away from the hand) */
    {
        auto tc = c.translated(0.0f, -H * VIEW_TAN);
        float rt = R * 0.72f;
        int n = 1 + rnd.nextInt(6);
        for (int i = 0; i < n; i++) {
            float rr = rt * std::sqrt(rnd.nextFloat()) * 0.92f, aa = rnd.nextFloat() * 6.283f;
            auto p = tc.getPointOnCircumference(rr, aa);
            float s = d * (0.005f + 0.009f * rnd.nextFloat());
            g.setColour((light ? Colour(0xff7a7262) : Colour(0xffcfcac0)).withAlpha(0.12f + 0.26f * rnd.nextFloat()));
            g.fillEllipse(Rectangle<float>(s, s * (0.6f + 0.6f * rnd.nextFloat())).withCentre(p));
        }
        for (int i = 0; i < 2 + rnd.nextInt(6); i++) {
            float aa = -2.6f + rnd.nextFloat() * 2.0f;
            auto p = c.getPointOnCircumference(R * (0.92f + 0.06f * rnd.nextFloat()), aa + 1.5708f);
            float s = d * (0.005f + 0.008f * rnd.nextFloat());
            g.setColour((light ? Colour(0xff6e6656) : Colour(0xffcfcac0)).withAlpha(0.12f + 0.2f * rnd.nextFloat()));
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
    /* the line printed into the top: a hair worn at its outer end (where the finger rests) */
    g.setColour(Colours::black.withAlpha(darkLine ? 0.10f : 0.30f));
    g.drawLine({ p0.translated(0.3f, 0.45f), p1.translated(0.3f, 0.45f) }, w * 1.1f);
    Colour ink = darkLine ? Colour(0xff2a2b2f) : Colour(0xffefece4);
    if (!darkLine) {
        float lit = 0.5f + 0.5f * std::cos(ang - std::atan2(LY, LX) - 1.5708f);
        ink = ink.interpolatedWith(Colour(0xfffbfaf6), lit);
    }
    ColourGradient lg(ink, p0.x, p0.y, ink.withMultipliedAlpha(0.82f), p1.x, p1.y, false);
    g.setGradientFill(lg);
    g.drawLine({ p0, p1 }, w);
    g.setColour(Colours::white.withAlpha(darkLine ? 0.10f : 0.3f));
    g.drawLine({ p0.translated(-0.2f, -0.25f), p1.translated(-0.2f, -0.25f) }, w * 0.3f);
}

/* ------------------------------------------------------------------------------- the fader caps --- */
/* Each its own: its plastic a shade off, the front edge rubbed smoother by the fingers that push it (some more than
 * others), grime in the grooves, the shadow traced on the panel. */
void faderCapBody(juce::Graphics &g, juce::Rectangle<float> cap, int seed, float height, Tone tone)
{
    using namespace juce;
    const bool hq = isHQ();
    const int NS = hq ? 4 : (g.getInternalContext().getPhysicalPixelScaleFactor() >= 1.5f ? 1 : 2), NL = hq ? 5 : 1;
    const int dustSeed = seed;
    if (!hq) seed = seed % 8;
    Random rnd(dustSeed * 977 + 31);
    const float sc = jmax(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const float hw = cap.getWidth() * 0.5f * sc, hh = cap.getHeight() * 0.5f * sc, Hp = height * sc;
    const float pad = 7.0f * sc;
    const int W = (int)std::ceil(hw * 2.0f + pad * 2.0f), Hh = (int)std::ceil(hh * 2.0f + pad * 2.0f + Hp * VIEW_TAN);
    const bool light = tone == WHITE || tone == CYAN;
    auto &made = get().caps;
    const juce::int64 key = ((juce::int64)W << 44) | ((juce::int64)Hh << 32) | ((juce::int64)tone << 28) | ((juce::int64)hq << 27) | (juce::int64)(seed & 0x7ffffff);
    auto it = made.find(key);
    if (it == made.end()) {
        Random vr(seed * 313 + (int)tone * 7 + 5);
        const float fil = jmin(hw, hh) * 0.32f;
        const float lineY = (vr.nextFloat() - 0.5f) * 0.4f * sc, lineW = 0.85f * sc;
        const V3 alb = albedo(tone, 0.93f + 0.14f * vr.nextFloat());
        const float use = 0.1f + 0.6f * vr.nextFloat() * vr.nextFloat();
        const bool vertical = hw > hh;                         /* (pushed up and down: the front and back edges rubbed) */
        const int sd = seed;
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
                        if (mat && v > 0.3f) *mat = 2;
                    }
                }
            }
            return z;
        };
        auto hplain = [&](float x, float y) { return hf(x, y, nullptr); };
        Image img(Image::ARGB, jmax(1, W), jmax(1, Hh), true);
        {
            Image::BitmapData bd(img, Image::BitmapData::writeOnly);
            const float cx = (float)W * 0.5f, cy = pad + hh + Hp * VIEW_TAN;
            const int steps = jmax(10, (int)(Hp * VIEW_TAN * 1.5f));
            rows(Hh, [&](int py) {
                for (int px = 0; px < W; px++) {
                    V3 acc{ 0, 0, 0 };
                    float cov = 0.0f, sh = 0.0f;
                    for (int sub = 0; sub < NS; sub++) {
                        float sx = (float)px + (NS == 1 ? 0.5f : 0.25f + 0.5f * (float)((NS == 2 ? sub * 3 : sub) & 1)) - cx;
                        float sy = (float)py + (NS == 1 ? 0.5f : 0.25f + 0.5f * (float)((NS == 2 ? sub * 3 : sub) >> 1)) - cy;
                        float zPrev = Hp, z = Hp;
                        bool hit = false;
                        for (int i = 1; i <= steps; i++) {
                            z = Hp * (1.0f - (float)i / (float)steps);
                            if (hf(sx, sy + z * VIEW_TAN, nullptr) >= z) { hit = true; break; }
                            zPrev = z;
                        }
                        if (!hit || z <= 0.0f) { sh += panelShade(hplain, sx, sy, Hp, 1.6f * sc, NL); continue; }
                        float lo = z, hi = zPrev;
                        for (int t = 0; t < 7; t++) {
                            float m = 0.5f * (lo + hi);
                            if (hf(sx, sy + m * VIEW_TAN, nullptr) >= m) lo = m; else hi = m;
                        }
                        float hz = lo, hy = sy + hz * VIEW_TAN;
                        if (hz < 0.02f * Hp) { sh += 0.75f; continue; }
                        const float e = 0.3f;
                        int mat = 0;
                        hf(sx, hy, &mat);
                        float dx = (hf(sx + e, hy, nullptr) - hf(sx - e, hy, nullptr)) / (2.0f * e);
                        float dy = (hf(sx, hy + e, nullptr) - hf(sx, hy - e, nullptr)) / (2.0f * e);
                        V3 n = nrm({ -dx, -dy, 1.0f });
                        V3 s;
                        if (mat == 1) {                                     /* the line: paint, flat, a little worn */
                            float wear = use * sstep(0.55f, 0.9f, fbm(sx * 0.4f / sc, 0.0f, sd + 9));
                            V3 la = tone == WHITE ? V3{ 0.02f, 0.02f, 0.022f } : V3{ 0.80f, 0.79f, 0.76f };
                            la = { la.x + (alb.x - la.x) * wear, la.y + (alb.y - la.y) * wear, la.z + (alb.z - la.z) * wear };
                            s = shade(nrm({ n.x * 0.3f, n.y * 0.3f, 1.0f }), la, 0.2f, 30.0f, 0.04f);
                        } else {
                            float gx = hash2((int)(sx * 1.5f), (int)(hy * 1.5f), sd) - 0.5f;
                            n = nrm({ n.x + gx * 0.06f, n.y, n.z });
                            float edge = vertical ? std::fabs(hy) / hh : std::fabs(sx) / hw;   /* (toward the edges the fingers push) */
                            float rub = use * sstep(0.55f, 0.95f, edge) * (0.6f + 0.6f * fbm(sx * 0.3f / sc, hy * 0.3f / sc, sd));
                            V3 a = alb;
                            if (mat == 2 && light) { float gm = 1.0f - (0.08f + 0.22f * use); a = { a.x * gm, a.y * gm * 0.99f, a.z * gm * 0.96f }; }
                            s = shade(n, a, (light ? 0.18f : 0.30f) + 0.35f * rub, 34.0f + 40.0f * rub, 0.08f);
                        }
                        acc = { acc.x + s.x, acc.y + s.y, acc.z + s.z };
                        cov += 1.0f;
                    }
                    V3 col = cov > 0.0f ? V3{ acc.x / cov, acc.y / cov, acc.z / cov } : V3{ 0, 0, 0 };
                    float a = cov / (float)NS, shA = sh / (float)NS;
                    if (a <= 0.0f && shA < 0.003f) continue;
                    *(juce::PixelARGB *)bd.getPixelPointer(px, py) = px4(col, a, shA);
                }
            });
        }
        it = made.emplace(key, img).first;
    }
    auto at = Rectangle<float>((float)W / sc, (float)Hh / sc).withCentre({ cap.getCentreX(), cap.getCentreY() - height * VIEW_TAN * 0.5f });
    g.setOpacity(1.0f);
    g.drawImage(it->second, at, RectanglePlacement::stretchToFit);
    if (rnd.nextFloat() < 0.6f) {                              /* a speck of dust in a groove */
        g.setColour((light ? Colour(0xff6e6656) : Colour(0xffcfc8bb)).withAlpha(0.25f + 0.3f * rnd.nextFloat()));
        float dx = cap.getX() + 3.0f + rnd.nextFloat() * (cap.getWidth() - 6.0f);
        float dy = cap.getCentreY() - height * VIEW_TAN + (rnd.nextBool() ? 1.0f : -1.0f) * (3.0f + rnd.nextFloat() * 3.0f);
        g.fillEllipse(dx, dy, 0.8f + rnd.nextFloat() * 0.6f, 0.7f);
    }
}

/* -------------------------------------------------------------------------------- the buttons --- */
/* A square plastic cap in its opening in the panel: a soft rounded top, a little dished; its own shade; the middle
 * of its top polished by the fingers that press it (some much, some hardly), grime round its edge and in the gap,
 * the lamp's soft shadow. Pressed: it sits lower, its shadow shorter. */
void buttonBody(juce::Graphics &g, juce::Rectangle<float> r, bool dark, bool down, int seed)
{
    using namespace juce;
    const bool hq = isHQ();
    const int NS = hq ? 4 : (g.getInternalContext().getPhysicalPixelScaleFactor() >= 1.5f ? 1 : 2);
    if (!hq) seed = seed % 8;
    const float sc = jmax(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const float m = 6.0f;
    const int W = (int)std::ceil((r.getWidth() + 2 * m) * sc), Hh = (int)std::ceil((r.getHeight() + 2 * m) * sc);
    auto &made = get().buttons;
    const juce::int64 key = ((juce::int64)W << 44) | ((juce::int64)Hh << 32) | ((juce::int64)(dark ? 2 : 0) << 29) | ((juce::int64)(down ? 1 : 0) << 28)
                            | ((juce::int64)hq << 27) | (juce::int64)(seed & 0x7ffffff);
    auto it = made.find(key);
    if (it == made.end()) {
        Random vr(seed * 7 + 11);
        const float hw = r.getWidth() * 0.5f * sc, hh = r.getHeight() * 0.5f * sc, rad = 2.4f * sc;
        const float use = 0.1f + 0.7f * vr.nextFloat() * vr.nextFloat();
        const float tone = 0.94f + 0.1f * vr.nextFloat(), yel = dark ? 0.0f : 0.06f * vr.nextFloat() * vr.nextFloat();
        const float pX = (vr.nextFloat() - 0.5f) * 0.3f, pY = 0.1f + (vr.nextFloat() - 0.5f) * 0.3f;   /* (the finger: a hair below the LED) */
        const bool printed = vr.nextFloat() < 0.3f;
        const float sink = down ? 0.9f * sc : 0.0f;
        const float shOff = down ? 0.5f : 1.0f;
        const V3 base = dark ? V3{ 0.050f * tone, 0.050f * tone, 0.056f * tone } : V3{ 0.78f * tone, 0.775f * tone * (1.0f - yel * 0.4f), 0.75f * tone * (1.0f - yel) };
        auto box = [&](float x, float y, float bw, float bh, float br) {
            float qx = std::fabs(x) - (bw - br), qy = std::fabs(y) - (bh - br);
            float o = std::sqrt(jmax(qx, 0.0f) * jmax(qx, 0.0f) + jmax(qy, 0.0f) * jmax(qy, 0.0f));
            return o + jmin(jmax(qx, qy), 0.0f) - br;
        };
        Image img(Image::ARGB, jmax(1, W), jmax(1, Hh), true);
        {
            Image::BitmapData bd(img, Image::BitmapData::writeOnly);
            const float cx = (float)W * 0.5f, cy = (float)Hh * 0.5f;
            const float lx = -LAMPS[0].x / LAMPS[0].z, ly = -LAMPS[0].y / LAMPS[0].z;   /* (the shadow's way, per unit height) */
            const float capH = (3.2f * sc - sink) * shOff;
            rows(Hh, [&](int py) {
                for (int px = 0; px < W; px++) {
                    V3 acc{ 0, 0, 0 };
                    float cov = 0.0f, sh = 0.0f;
                    for (int sub = 0; sub < NS; sub++) {
                        float x = (float)px + (NS == 1 ? 0.5f : 0.25f + 0.5f * (float)((NS == 2 ? sub * 3 : sub) & 1)) - cx;
                        float y = (float)py + (NS == 1 ? 0.5f : 0.25f + 0.5f * (float)((NS == 2 ? sub * 3 : sub) >> 1)) - cy + sink * 0.3f;
                        float dd = box(x, y, hw, hh, rad);
                        if (dd > 0.0f) {
                            /* the gap in the panel round it, the lamp's soft shadow (down and right), the room's */
                            float gap = dd < 0.9f * sc ? 0.6f : 0.0f;
                            float ds = box(x - lx * capH, y - ly * capH, hw, hh, rad);
                            float soft = 0.42f * (1.0f - sstep(-0.5f * sc, 2.6f * sc, ds));
                            float ao = 0.30f * (1.0f - sstep(0.0f, 2.2f * sc, dd));
                            sh += jmin(1.0f, jmax(gap, soft + ao));
                            continue;
                        }
                        float in = -dd, bevel = jmin(2.6f * sc, hh * 0.4f);
                        float ex = x - jlimit(-hw + rad + bevel, hw - rad - bevel, x), ey = y - jlimit(-hh + rad + bevel, hh - rad - bevel, y);
                        float el = std::sqrt(ex * ex + ey * ey);
                        V3 n{ 0, 0, 1 };
                        if (in < bevel && el > 0.0f) {
                            float t = 1.0f - in / bevel, a = 1.15f * t * t;
                            n = nrm({ std::sin(a) * ex / el, std::sin(a) * ey / el, std::cos(a) });
                        }
                        float u = x / hw, v = y / hh;
                        n = nrm({ n.x - u * 0.06f, n.y - v * 0.06f, n.z });     /* (the top a little dished) */
                        float gx = hash2((int)(x * 1.3f), (int)(y * 1.3f), seed) - 0.5f;
                        float pol = use * (1.0f - sstep(0.15f, 0.75f, std::hypot(u - pX, v - pY))) * (0.6f + 0.5f * fbm(u * 2.0f, v * 2.0f, seed));
                        n = nrm({ n.x + gx * 0.05f * (1.0f - pol), n.y, n.z });
                        V3 a = base;
                        float edgeGrime = (1.0f - sstep(0.0f, bevel * 1.4f, in)) * (0.10f + 0.25f * use) * (dark ? 0.2f : 1.0f)
                                          * (0.5f + fbm(u * 3.0f + 4.0f, v * 3.0f, seed + 3));
                        a = { a.x * (1.0f - edgeGrime), a.y * (1.0f - edgeGrime * 1.05f), a.z * (1.0f - edgeGrime * 1.15f) };
                        /* a fine film of dust where no finger goes (the white shows it, the black hardly) */
                        float film = (1.0f - sstep(0.0f, 0.6f, pol / jmax(0.05f, use))) * (0.02f + 0.05f * use) * (0.4f + 1.2f * fbm(u * 5.0f, v * 5.0f, seed + 21));
                        if (dark) a = { a.x + film * 0.25f, a.y + film * 0.24f, a.z + film * 0.22f };
                        else a = { a.x * (1.0f - film), a.y * (1.0f - film * 1.04f), a.z * (1.0f - film * 1.12f) };
                        float ks = (dark ? 0.16f : 0.10f) + 0.35f * pol, shin = 14.0f + 50.0f * pol;
                        if (printed) {
                            float pr = printAt((u - pX) / 0.7f, (v - pY) / 0.8f, seed + 17);
                            ks += (dark ? 0.07f : 0.12f) * pr;
                        }
                        V3 s = shade(n, a, ks, shin, 0.06f);
                        if (down) s = { s.x * 0.93f, s.y * 0.93f, s.z * 0.93f };
                        acc = { acc.x + s.x, acc.y + s.y, acc.z + s.z };
                        cov += 1.0f;
                    }
                    V3 col = cov > 0.0f ? V3{ acc.x / cov, acc.y / cov, acc.z / cov } : V3{ 0, 0, 0 };
                    float a = cov / (float)NS, shA = sh / (float)NS;
                    if (a <= 0.0f && shA < 0.003f) continue;
                    *(juce::PixelARGB *)bd.getPixelPointer(px, py) = px4(col, a, shA);
                }
            });
        }
        it = made.emplace(key, img).first;
    }
    g.setOpacity(1.0f);
    g.drawImage(it->second, r.expanded(m), RectanglePlacement::stretchToFit);
}

} // namespace sg_art
