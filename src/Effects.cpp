#include "Pixels.h"

namespace pf
{
Frame shrunk (const Frame& s, int w, int h)
{
    Frame o;
    w = juce::jlimit (1, s.w, w); h = juce::jlimit (1, s.h, h);
    o.size (w, h);
    Crew::get().rows (h, [&] (int a, int b)
    {
        for (int y = a; y < b; ++y)
        {
            auto* d = o.row (y);
            const int y0 = y * s.h / h, y1 = juce::jmax (y0 + 1, (y + 1) * s.h / h);
            for (int x = 0; x < w; ++x, d += 3)
            {
                const int x0 = x * s.w / w, x1 = juce::jmax (x0 + 1, (x + 1) * s.w / w);
                int t[3] {}, n = 0;
                for (int v = y0; v < y1; ++v)
                {
                    const auto* q = s.row (v) + x0 * 3;
                    for (int u = x0; u < x1; ++u, q += 3, ++n) { t[0] += q[0]; t[1] += q[1]; t[2] += q[2]; }
                }
                for (int k = 0; k < 3; ++k) d[k] = (juce::uint8) (t[k] / n);
            }
        }
    });
    return o;
}
void enlarged (const Frame& s, int w, int h, Frame& out)
{
    out.size (w, h);
    const float kx = (float) s.w / (float) w, ky = (float) s.h / (float) h;
    Crew::get().rows (h, [&] (int a, int b)
    {
        for (int y = a; y < b; ++y)
        {
            auto* d = out.row (y);
            const float fy = juce::jlimit (0.0f, (float) s.h - 1.0f, ((float) y + .5f) * ky - .5f);
            const int y0 = (int) fy, v = (int) ((fy - (float) y0) * 256);
            const auto *p = s.row (y0), *q = s.row (juce::jmin (s.h - 1, y0 + 1));
            for (int x = 0; x < w; ++x, d += 3)
            {
                const float fx = juce::jlimit (0.0f, (float) s.w - 1.0f, ((float) x + .5f) * kx - .5f);
                const int x0 = (int) fx, u = (int) ((fx - (float) x0) * 256), i = x0 * 3, j = juce::jmin (s.w - 1, x0 + 1) * 3;
                for (int k = 0; k < 3; ++k) d[k] = (juce::uint8) (((p[i + k] * (256 - u) + p[j + k] * u) * (256 - v) + (q[i + k] * (256 - u) + q[j + k] * u) * v) >> 16);
            }
        }
    });
}
Frame softened (const Frame& f, float radius)
{
    const float px = juce::jmax (1.0f, radius * (float) f.h);
    // on travaille sur une petite image : le flou ne coute presque rien, meme en grand
    const int h = juce::jlimit (12, f.h, (int) ((float) f.h * 3.0f / juce::jmax (3.0f, px))), w = juce::jmax (12, h * f.w / f.h);
    auto s = shrunk (f, w, h);
    const int r = juce::jlimit (1, 4, (int) std::lround (px * (float) h / (float) f.h * .6f));
    for (int pass = 0; pass < 3; ++pass)
    {
        const auto a = s;
        for (int y = 0; y < s.h; ++y)
            for (int k = 0; k < 3; ++k)
            {
                int t = 0;
                const auto* q = a.row (y);
                for (int i = -r; i <= r; ++i) t += q[juce::jlimit (0, s.w - 1, i) * 3 + k];
                auto* d = s.row (y);
                for (int x = 0; x < s.w; ++x) { d[x * 3 + k] = (juce::uint8) (t / (2 * r + 1)); t += q[juce::jmin (s.w - 1, x + r + 1) * 3 + k] - q[juce::jmax (0, x - r) * 3 + k]; }
            }
        const auto b = s;
        for (int x = 0; x < s.w * 3; ++x)
        {
            int t = 0;
            for (int i = -r; i <= r; ++i) t += b.row (juce::jlimit (0, s.h - 1, i))[x];
            for (int y = 0; y < s.h; ++y) { s.row (y)[x] = (juce::uint8) (t / (2 * r + 1)); t += b.row (juce::jmin (s.h - 1, y + r + 1))[x] - b.row (juce::jmax (0, y - r))[x]; }
        }
    }
    Frame o;
    enlarged (s, f.w, f.h, o);
    return o;
}
void mixInto (Frame& a, const Frame& b, float t)
{
    const int k = juce::jlimit (0, 256, (int) std::lround (t * 256));
    Crew::get().rows (a.h, [&] (int y0, int y1)
    {
        for (int y = y0; y < y1; ++y)
        {
            auto* o = a.row (y);
            const auto* q = b.row (y);
            for (int x = 0; x < a.w * 3; ++x) o[x] = (juce::uint8) ((o[x] * (256 - k) + q[x] * k) >> 8);
        }
    });
}
void gainOf (Frame& f, float g)
{
    const int k = juce::jlimit (0, 256, (int) std::lround (g * 256));
    Crew::get().rows (f.h, [&] (int y0, int y1) { for (int y = y0; y < y1; ++y) { auto* o = f.row (y); for (int x = 0; x < f.w * 3; ++x) o[x] = (juce::uint8) ((o[x] * k) >> 8); } });
}

//============================================================================== matiere
// Nuage sans raccord, 256 x 256
static const std::vector<float>& cloud()
{
    static const auto c = []
    {
        std::vector<float> v (65536, 0.0f);
        float force = .5f;
        for (int cells = 4; cells <= 64; cells *= 2, force *= .5f)
            for (int y = 0; y < 256; ++y)
                for (int x = 0; x < 256; ++x)
                {
                    const float fx = (float) x * (float) cells / 256.0f, fy = (float) y * (float) cells / 256.0f;
                    const int ix = (int) fx, iy = (int) fy;
                    const float u = smooth (fx - (float) ix), w = smooth (fy - (float) iy);
                    auto at = [&] (int i, int j) { return chance ((i % cells) + cells * 97, (j % cells) + 31); };
                    v[(size_t) (y * 256 + x)] += force * ((at (ix, iy) * (1 - u) + at (ix + 1, iy) * u) * (1 - w) + (at (ix, iy + 1) * (1 - u) + at (ix + 1, iy + 1) * u) * w);
                }
        return v;
    }();
    return c;
}
static float cloudAt (float x, float y)      // en tours de nuage
{
    x = frac (x) * 256; y = frac (y) * 256;
    const int a = (int) x & 255, b = (int) y & 255, c = (a + 1) & 255, d = (b + 1) & 255;
    const float u = x - std::floor (x), v = y - std::floor (y);
    const auto& t = cloud();
    return (t[(size_t) (b * 256 + a)] * (1 - u) + t[(size_t) (b * 256 + c)] * u) * (1 - v) + (t[(size_t) (d * 256 + a)] * (1 - u) + t[(size_t) (d * 256 + c)] * u) * v;
}
struct Lut3 { juce::uint8 v[3][256]; };
template <class F> static Lut3 ramp (F&& colour)      // une couleur par niveau de lumiere
{
    Lut3 l;
    for (int i = 0; i < 256; ++i) { const Tint c = colour ((float) i / 255.0f); l.v[0][i] = clipf (c.b); l.v[1][i] = clipf (c.g); l.v[2][i] = clipf (c.r); }
    return l;
}
static void recolour (Frame& f, const Lut3& l, float k) { each (f, [&] (juce::uint8* o, int, int) { const int i = lum8 (o); towards (o, l.v[0][i], l.v[1][i], l.v[2][i], k); }); }
static Tint blend (Tint a, Tint b, float t) { return { a.b + (b.b - a.b) * t, a.g + (b.g - a.g) * t, a.r + (b.r - a.r) * t }; }
static Tint along (const std::vector<Tint>& p, float x)
{
    const float q = juce::jlimit (0.0f, .9999f, x) * (float) (p.size() - 1);
    return blend (p[(size_t) q], p[(size_t) q + 1], q - std::floor (q));
}

void applyEffect (Frame& f, int id, float k, float a, float b, const Moment& m)
{
    if (id == fxMirror || id == fxKaleido || id == fxTunnel || id == fxTiles) k = juce::jmin (1.0f, k * 1.5f);      // franc des les deux tiers : pas d'image fantome
    if (k < .004f || f.w < 8 || f.h < 8) return;
    const float w = (float) f.w, h = (float) f.h, cx = w * .5f, cy = h * .5f;
    const auto t = (float) std::fmod (m.t, 3600.0);
    const int unit = juce::jmax (1, f.h / 270);
    switch (id)
    {
        case fxDuo:
        {
            auto dark = tint (a, .9f, .22f), lit = tint (b, .55f, 1);
            recolour (f, ramp ([&] (float v) { return blend (dark, lit, smooth (v * .85f + .05f)); }), k);
            break;
        }
        case fxFaded:
        {
            const float warm = (a - .5f) * 2;
            each (f, [&] (juce::uint8* o, int, int)
            {
                const float l = (float) lum8 (o);
                float q[3];
                for (int c = 0; c < 3; ++c) q[c] = 38 + (l * .35f + o[c] * .65f) * .74f;
                towards (o, q[0] - 26 * warm, q[1] + 3 * warm, q[2] + 20 * warm, k);
            });
            break;
        }
        case fxTinted:
        {
            const auto c = tint (a, .8f, 1);
            recolour (f, ramp ([&] (float v) { return v < .6f ? blend ({ 0, 0, 0 }, c, v / .6f) : blend (c, { 255, 255, 255 }, (v - .6f) / .4f * .8f); }), k);
            break;
        }
        case fxSolar:
        {
            const float s = .25f + a * .5f;
            juce::uint8 l[256];
            for (int i = 0; i < 256; ++i) { const float v = (float) i / 255; l[i] = clipf (255 * (v < s ? v / s : 1 - (v - s) / (1 - s))); }
            each (f, [&] (juce::uint8* o, int, int) { towards (o, l[o[0]], l[o[1]], l[o[2]], k); });
            break;
        }
        case fxPoster:
        {
            const float n = 2 + std::floor (a * 7);
            juce::uint8 l[256];
            for (int i = 0; i < 256; ++i) l[i] = clipf (255 * juce::jmin (1.0f, std::floor ((float) i / 256 * (n + 1)) / n));
            each (f, [&] (juce::uint8* o, int, int) { towards (o, l[o[0]], l[o[1]], l[o[2]], k); });
            break;
        }
        case fxThreshold:
        {
            const float s = .08f + a * .75f, e = .01f + b * .35f;
            recolour (f, ramp ([&] (float v) { const float q = 255 * smooth ((v - s) / (2 * e) + .5f); return Tint { q, q, q }; }), k);
            break;
        }
        case fxKeep:
        {
            const float wide = .03f + b * .25f;
            each (f, [&] (juce::uint8* o, int, int)
            {
                const int hi = juce::jmax (o[0], o[1], o[2]), lo = juce::jmin (o[0], o[1], o[2]), d = hi - lo;
                float hue = 0;
                if (d > 0) hue = (hi == o[2] ? (float) (o[1] - o[0]) / (float) d : (hi == o[1] ? 2 + (float) (o[0] - o[2]) / (float) d : 4 + (float) (o[2] - o[1]) / (float) d)) / 6.0f;
                float gapTo = std::abs (frac (hue) - a);
                gapTo = juce::jmin (gapTo, 1 - gapTo);
                const float grey = 1 - smooth ((wide - gapTo) / wide * 2) * smooth (((float) d / (float) juce::jmax (1, hi) - .15f) * 4);
                const auto l = (float) lum8 (o);
                towards (o, l, l, l, k * grey);
            });
            break;
        }
        case fxHeat:
        {
            static const std::vector<Tint> hot { { 60, 0, 10 }, { 160, 10, 60 }, { 120, 0, 200 }, { 20, 70, 250 }, { 0, 200, 255 }, { 220, 255, 255 } };
            static const std::vector<Tint> iron { { 0, 0, 0 }, { 10, 0, 90 }, { 0, 40, 220 }, { 0, 170, 255 }, { 200, 250, 255 } };
            static const std::vector<Tint> xray { { 235, 255, 240 }, { 200, 160, 60 }, { 120, 60, 10 }, { 40, 12, 0 }, { 0, 0, 0 } };
            recolour (f, ramp ([&] (float v) { return a < .5f ? blend (along (hot, v), along (iron, v), smooth (a * 2)) : blend (along (iron, v), along (xray, v), smooth (a * 2 - 1)); }), k);
            break;
        }
        case fxNight:
        {
            each (f, [&] (juce::uint8* o, int x, int y)
            {
                const float dx = ((float) x - cx) / cx, dy = ((float) y - cy) / cy, l = std::pow ((float) lum8 (o) / 255, .6f) * 230;
                const float q = juce::jmax (0.0f, (l + (chance (x / unit + y / unit * 4099, m.frame) - .5f) * 170 * a) * (1 - .55f * juce::jmin (1.4f, dx * dx + dy * dy)) * ((y / unit) % 2 ? 1.0f : .88f));
                towards (o, q * .32f, q, q * .28f, k);
            });
            break;
        }
        case fxGlow:
        {
            auto s = shrunk (f, juce::jmax (32, f.w / 3), juce::jmax (18, f.h / 3));
            const float th = b * 200;
            each (s, [&] (juce::uint8* o, int, int) { const float q = juce::jlimit (0.0f, 1.0f, ((float) lum8 (o) - th) / juce::jmax (20.0f, 255 - th)) * 1.5f; for (int c = 0; c < 3; ++c) o[c] = clipf (o[c] * q); });
            s = softened (s, .02f + a * .12f);
            Frame g;
            enlarged (s, f.w, f.h, g);
            each (f, [&] (juce::uint8* o, int x, int y) { const auto* q = g.row (y) + x * 3; for (int c = 0; c < 3; ++c) o[c] = clipf (255 - (255 - o[c]) * (255 - juce::jmin (255.0f, q[c] * k * 1.15f)) / 255); });
            break;
        }
        case fxSoft: { mixInto (f, softened (f, .006f + a * .06f), k); break; }
        case fxMotionBlur:
        case fxZoomBlur:
        {
            const Frame s = f;
            const float ang = b * juce::MathConstants<float>::pi, len = k * (.02f + a * .16f) * w, ux = std::cos (ang) * len, uy = std::sin (ang) * len, pull = k * (.05f + a * .4f);
            constexpr int n = 14;
            const bool zoom = id == fxZoomBlur;
            each (f, [&] (juce::uint8* o, int x, int y)
            {
                float t0[3] {};
                for (int i = 0; i < n; ++i)
                {
                    const float z = (float) i / (n - 1);
                    const int X = juce::jlimit (0, s.w - 1, (int) (zoom ? cx + ((float) x - cx) * (1 - pull * z) : (float) x + ux * (z - .5f)));
                    const int Y = juce::jlimit (0, s.h - 1, (int) (zoom ? cy + ((float) y - cy) * (1 - pull * z) : (float) y + uy * (z - .5f)));
                    const auto* q = s.row (Y) + X * 3;
                    t0[0] += q[0]; t0[1] += q[1]; t0[2] += q[2];
                }
                for (int c = 0; c < 3; ++c) o[c] = clipf (t0[c] / n);
            });
            break;
        }
        case fxCrisp:
        {
            const auto s = softened (f, .003f + (1 - a) * .02f);
            const float g = k * 2.4f;
            each (f, [&] (juce::uint8* o, int x, int y) { const auto* q = s.row (y) + x * 3; for (int c = 0; c < 3; ++c) o[c] = clipf ((float) o[c] + (float) (o[c] - q[c]) * g); });
            break;
        }
        case fxEdges:
        {
            const Frame s = f;
            const auto c = b < .02f ? Tint { 255, 255, 255 } : tint (b, .8f, 1);
            const int d = juce::jmax (1, f.h / 360);
            each (f, [&] (juce::uint8* o, int x, int y)
            {
                const auto *u = s.row (juce::jmax (0, y - d)), *v = s.row (juce::jmin (s.h - 1, y + d)), *r = s.row (y);
                const int l = juce::jmax (0, x - d) * 3, e = juce::jmin (s.w - 1, x + d) * 3;
                const float gx = (float) (lum8 (u + e) + 2 * lum8 (r + e) + lum8 (v + e) - lum8 (u + l) - 2 * lum8 (r + l) - lum8 (v + l)), gy = (float) (lum8 (v + l) + 2 * lum8 (v + x * 3) + lum8 (v + e) - lum8 (u + l) - 2 * lum8 (u + x * 3) - lum8 (u + e));
                const float g = smooth ((std::sqrt (gx * gx + gy * gy) - 40) / 240);
                towards (o, o[0] * a + (c.b - o[0] * a) * g, o[1] * a + (c.g - o[1] * a) * g, o[2] * a + (c.r - o[2] * a) * g, k);
            });
            break;
        }
        case fxRelief:
        {
            const Frame s = f;
            const float ang = a * juce::MathConstants<float>::twoPi;
            const int dx = (int) std::lround (std::cos (ang) * 1.5f * (float) unit), dy = (int) std::lround (std::sin (ang) * 1.5f * (float) unit);
            each (f, [&] (juce::uint8* o, int x, int y)
            {
                const auto *p = s.row (juce::jlimit (0, s.h - 1, y - dy)) + juce::jlimit (0, s.w - 1, x - dx) * 3, *q = s.row (juce::jlimit (0, s.h - 1, y + dy)) + juce::jlimit (0, s.w - 1, x + dx) * 3;
                const float v = 112 + (float) (lum8 (q) - lum8 (p)) * 1.6f;
                towards (o, v * 1.04f, v, v * .97f, k);
            });
            break;
        }
        case fxSplit:
        {
            const Frame s = f;
            const float ang = b * juce::MathConstants<float>::pi, d = k * (.004f + a * .045f) * w;
            const int dx = (int) std::lround (std::cos (ang) * d), dy = (int) std::lround (std::sin (ang) * d);
            each (f, [&] (juce::uint8* o, int x, int y)
            {
                o[2] = s.row (juce::jlimit (0, s.h - 1, y + dy))[juce::jlimit (0, s.w - 1, x + dx) * 3 + 2];
                o[0] = s.row (juce::jlimit (0, s.h - 1, y - dy))[juce::jlimit (0, s.w - 1, x - dx) * 3];
            });
            break;
        }
        case fxWave:
        {
            const float size = juce::MathConstants<float>::twoPi * (9 - a * 7.5f) / h, sp = t * (1 + b * 9), d = k * h * .05f;
            warp (f, 1, [&] (int x, int y, float& sx, float& sy) { sx = (float) x + d * std::sin ((float) y * size + sp); sy = (float) y + d * .6f * std::sin ((float) x * size * .7f + sp * .8f); });
            break;
        }
        case fxMirror:
        {
            const int way = juce::jlimit (0, 4, (int) std::lround (a * 4));
            warp (f, k, [&] (int x, int y, float& sx, float& sy)
            {
                const auto X = (float) x, Y = (float) y;
                if (way == 0 || way == 4) sx = X > cx ? w - 1 - X : X;
                if (way == 1) sx = X < cx ? w - 1 - X : X;
                if (way == 2 || way == 4) sy = Y > cy ? h - 1 - Y : Y;
                if (way == 3) sy = Y < cy ? h - 1 - Y : Y;
            });
            break;
        }
        case fxKaleido:
        {
            const float n = (float) (3 + (int) (a * 9)), slice = juce::MathConstants<float>::twoPi / n, spin = t * b * 1.2f;
            warp (f, k, [&] (int x, int y, float& sx, float& sy)
            {
                const float dx = (float) x - cx, dy = (float) y - cy, r = std::sqrt (dx * dx + dy * dy);
                float an = frac (std::atan2 (dy, dx) / slice + spin * .25f) * slice;
                if (an > slice * .5f) an = slice - an;
                an += spin * .35f;
                sx = cx + std::cos (an) * r; sy = cy + std::sin (an) * r;
            });
            break;
        }
        case fxLens:
        {
            const float p = (a - .5f) * 2 * k, far = std::sqrt (cx * cx + cy * cy);
            warp (f, 1, [&] (int x, int y, float& sx, float& sy)
            {
                const float dx = (float) x - cx, dy = (float) y - cy, r = std::sqrt (dx * dx + dy * dy) / far, g = p > 0 ? std::pow (juce::jmax (.001f, r), p * .9f) : 1 - p * .55f * r * r - p * .1f;
                sx = cx + dx * (p > 0 ? g : g / (1 - p * .65f)); sy = cy + dy * (p > 0 ? g : g / (1 - p * .65f));
            });
            break;
        }
        case fxTunnel:
        {
            const float s = .58f, ls = std::log (s), go = frac (t * a * 1.6f), twist = (b - .5f) * 1.2f;
            warp (f, k, [&] (int x, int y, float& sx, float& sy)
            {
                float dx = ((float) x - cx) / cx, dy = ((float) y - cy) / cy;
                const float grow = std::pow (s, go);
                dx *= grow; dy *= grow;
                const float r = juce::jmax (.004f, std::abs (dx), std::abs (dy)), level = juce::jmin (9.0f, std::floor (std::log (r) / ls)), up = std::pow (s, -level), an = twist * level;
                const float X = dx * up * cx, Y = dy * up * cy, ca = std::cos (an), sa = std::sin (an);
                sx = cx + X * ca - Y * sa; sy = cy + X * sa + Y * ca;
            });
            break;
        }
        case fxTurn:
        {
            const float an = a < .02f ? k * .5f : k * std::sin (t * (.4f + a * 5)) * .6f + (a > .7f ? t * k * (a - .7f) * 6 : 0.0f), ca = std::cos (an), sa = std::sin (an), z = 1 / (1 + .35f * juce::jmin (1.0f, std::abs (sa) * 1.6f));
            warp (f, 1, [&] (int x, int y, float& sx, float& sy) { const float dx = ((float) x - cx) * z, dy = ((float) y - cy) * z; sx = cx + dx * ca - dy * sa; sy = cy + dx * sa + dy * ca; });
            break;
        }
        case fxTiles:
        {
            const int n = 2 + (int) (a * 6.99f);
            const Frame s = shrunk (f, f.w / n, f.h / n);
            each (f, [&] (juce::uint8* o, int x, int y)
            {
                const int tx = x / s.w, ty = y / s.h;
                int u = x % s.w, v = y % s.h;
                if (b > .25f && tx % 2) u = s.w - 1 - u;
                if (b > .65f && ty % 2) v = s.h - 1 - v;
                const auto* q = s.row (v) + u * 3;
                towards (o, q[0], q[1], q[2], k);
            });
            break;
        }
        case fxBroken:
        {
            const Frame s = f;
            const int cell = juce::jmax (4, (int) (h * (.03f + a * .2f))), beat = m.frame / 3;
            const float often = k * (.06f + b * .6f);
            each (f, [&] (juce::uint8* o, int x, int y)
            {
                const int bx = x / (cell * 2), by = y / cell, key = bx * 131 + by * 7919;
                if (chance (key, beat) >= often) return;
                const int X = juce::jlimit (0, s.w - 1, x + (int) ((chance (key, beat + 11) - .5f) * w * .5f)), Y = juce::jlimit (0, s.h - 1, y + (int) ((chance (key, beat + 23) - .5f) * h * .25f));
                const auto* q = s.row (Y) + X * 3;
                const int turn = (int) (chance (key, beat + 37) * 6);
                o[0] = turn == 1 ? q[1] : q[0]; o[1] = turn == 2 ? q[2] : q[1]; o[2] = turn == 3 ? q[0] : q[2];
            });
            break;
        }
        case fxSort:
        {
            const int th = (int) (60 + (1 - k) * 60 + a * 110);
            const float hold = std::pow (.004f, 1.0f / juce::jmax (4.0f, k * .55f * (b > .5f ? h : w)));
            const bool down = b > .5f;
            Crew::get().rows (down ? f.w : f.h, [&] (int q0, int q1)
            {
                for (int q = q0; q < q1; ++q)
                {
                    float carry[3] {};
                    const int n = down ? f.h : f.w;
                    for (int i = 0; i < n; ++i)
                    {
                        auto* o = down ? f.row (i) + q * 3 : f.row (q) + i * 3;
                        const int l = lum8 (o);
                        if (l > th && l > carry[1]) { carry[0] = o[0]; carry[1] = juce::jmax ((float) o[1], (float) l); carry[2] = o[2]; continue; }
                        for (int c = 0; c < 3; ++c) { carry[c] *= hold; if (carry[c] > o[c]) o[c] = (juce::uint8) carry[c]; }
                    }
                }
            });
            break;
        }
        case fxDots:
        {
            const int cell = juce::jmax (3, (int) (h * (.008f + a * .035f)));
            const Frame s = shrunk (f, (f.w + cell - 1) / cell, (f.h + cell - 1) / cell);
            const bool coloured = b > .5f;
            each (f, [&] (juce::uint8* o, int x, int y)
            {
                const auto* q = s.row (juce::jmin (s.h - 1, y / cell)) + juce::jmin (s.w - 1, x / cell) * 3;
                const float dx = (float) (x % cell) + .5f - (float) cell * .5f, dy = (float) (y % cell) + .5f - (float) cell * .5f, d = std::sqrt (dx * dx + dy * dy) / (float) cell, l = (float) lum8 (q) / 255;
                if (coloured) { const float in = smooth ((std::sqrt (l) * .74f - d) * (float) cell * .5f + .5f), g = 1.15f; towards (o, q[0] * g * in, q[1] * g * in, q[2] * g * in, k); }
                else { const float in = smooth ((std::sqrt (1 - l) * .74f - d) * (float) cell * .5f + .5f), v = 238 - 226 * in; towards (o, v * .95f, v, v, k); }
            });
            break;
        }
        case fxDither:
        {
            static const int bayer[16] { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
            const int cell = juce::jmax (1, (int) (h / 270 * (1 + b * 5)));
            const float n = 1 + std::floor (a * 4.99f);
            const Frame s = cell > 1 ? shrunk (f, (f.w + cell - 1) / cell, (f.h + cell - 1) / cell) : f;
            each (f, [&] (juce::uint8* o, int x, int y)
            {
                const int X = juce::jmin (s.w - 1, x / cell), Y = juce::jmin (s.h - 1, y / cell);
                const float d = ((float) bayer[(Y & 3) * 4 + (X & 3)] + .5f) / 16;
                const auto* q = s.row (Y) + X * 3;
                float r[3];
                for (int c = 0; c < 3; ++c) r[c] = 255 * juce::jmin (1.0f, std::floor ((float) q[c] / 255 * n + d) / n);
                towards (o, r[0], r[1], r[2], k);
            });
            break;
        }
        case fxScratch:
        {
            const int slow = m.frame / 7;
            for (int i = 0; i < 9; ++i)
            {   // rayures verticales qui durent quelques images
                if (chance (i + 100, slow) > a * k * 1.1f) continue;
                const float x0 = (chance (i, slow) + (chance (i, m.frame + 5) - .5f) * .004f) * w, wide = (float) unit * (.5f + chance (i, slow + 3) * 1.2f), force = (chance (i, slow + 9) < .7f ? 1.0f : -1.0f) * 62 * (.4f + .6f * k);
                for (int y = 0; y < f.h; ++y)
                    for (int x = juce::jmax (0, (int) (x0 - wide)); x <= juce::jmin (f.w - 1, (int) (x0 + wide)); ++x) { auto* o = f.row (y) + x * 3; for (int c = 0; c < 3; ++c) o[c] = clipf (o[c] + force); }
            }
            const int dust = (int) (b * k * 34 * chance (m.frame, 77));
            for (int i = 0; i < dust; ++i)
            {
                const float px = chance (i, m.frame * 3) * w, py = chance (i, m.frame * 3 + 1) * h, r = (float) unit * (.8f + 3.5f * std::pow (chance (i, m.frame * 3 + 2), 4.0f)), v = chance (i, m.frame + 9) < .6f ? 8.0f : 240.0f;
                for (int y = juce::jmax (0, (int) (py - r)); y <= juce::jmin (f.h - 1, (int) (py + r)); ++y)
                    for (int x = juce::jmax (0, (int) (px - r)); x <= juce::jmin (f.w - 1, (int) (px + r)); ++x)
                    {
                        const float d = std::hypot ((float) x - px, ((float) y - py) * (1 + chance (i, 4)));
                        towards (f.row (y) + x * 3, v, v, v, .8f * smooth (r - d + .5f));
                    }
            }
            break;
        }
        case fxLeak:
        {
            const auto c = tint (a, .9f, 1), c2 = tint (a + .06f, .7f, 1);
            const float go = t * (.05f + b * .8f), px = (.5f + .62f * std::sin (go * 1.7f + 1)) * w, py = (.5f + .5f * std::sin (go * 1.1f)) * h, qx = (.5f + .6f * std::sin (go * .9f + 3)) * w;
            each (f, [&] (juce::uint8* o, int x, int y)
            {
                const float dx = ((float) x - px) / w, dy = ((float) y - py) / h, ex = ((float) x - qx) / w;
                const float g = std::exp (-(dx * dx * 9 + dy * dy * 3)) * k * .9f, e = std::exp (-ex * ex * 40) * k * .45f;
                o[0] = clipf (255 - (255 - o[0]) * (1 - g * c.b / 255) * (1 - e * c2.b / 255));
                o[1] = clipf (255 - (255 - o[1]) * (1 - g * c.g / 255) * (1 - e * c2.g / 255));
                o[2] = clipf (255 - (255 - o[2]) * (1 - g * c.r / 255) * (1 - e * c2.r / 255));
            });
            break;
        }
        case fxStrobe:
        {
            const int period = 2 + (int) ((1 - a) * 10);
            if (m.frame % period >= (period + 1) / 2) break;
            const float v = b > .5f ? 255.0f : 0.0f;
            each (f, [&] (juce::uint8* o, int, int) { towards (o, v, v, v, k * (b > .5f ? .8f : 1.0f)); });
            break;
        }
        case fxBars:
        {
            const int n = (int) (h * k * (.04f + a * .17f));
            for (int y = 0; y < n; ++y) { std::memset (f.row (y), 0, (size_t) f.w * 3); std::memset (f.row (f.h - 1 - y), 0, (size_t) f.w * 3); }
            break;
        }
        case fxFog:
        {
            const float go = t * (.01f + b * .12f);
            each (f, [&] (juce::uint8* o, int x, int y)
            {
                const float u = (float) x / h, v = (float) y / h, c = cloudAt (u * .35f + go, v * .5f + go * .2f) * .6f + cloudAt (u * .8f - go * .7f, v * .9f + .3f) * .4f;
                const float g = k * smooth ((c - .62f + a * .42f) * 3) * .85f;
                towards (o, 176, 170, 166, g);
            });
            break;
        }
        case fxSnow:
        {
            const int cell = juce::jmax (1, (int) ((float) unit * (1 + a * 5)));
            const float often = k * k * .9f + k * .1f;
            each (f, [&] (juce::uint8* o, int x, int y)
            {
                const auto r = scramble ((juce::uint32) (x / cell / 2 + y / cell * 8191 + m.frame * 524287));
                if ((float) (r & 1023) / 1023 > often) return;
                const auto v = (float) ((r >> 10) & 255);
                towards (o, v, v, v, .35f + .6f * k);
            });
            break;
        }
        case fxInterlace:
        {
            const Frame s = f;
            const int d = (int) ((chance (m.frame / 2, 3) * 2 - 1) * (.006f + a * .05f) * w * k);
            each (f, [&] (juce::uint8* o, int x, int y)
            {
                if ((y / unit) % 2 == 0) return;
                const auto* q = s.row (y) + juce::jlimit (0, s.w - 1, x + d) * 3;
                for (int c = 0; c < 3; ++c) o[c] = (juce::uint8) (q[c] * (1 - .25f * k));
            });
            break;
        }
        default: break;
    }
}
}
