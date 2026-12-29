#pragma once
#include "Fx.h"

// Outils communs aux effets et aux passages. Toutes les tailles sont relatives a l'image : l'apercu et le clip final se ressemblent.
namespace pf
{
inline juce::uint32 scramble (juce::uint32 x)
{
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
inline float chance (int a, int b) { return (float) (scramble ((juce::uint32) (a * 73856093) ^ (juce::uint32) (b * 19349663)) & 0xffffff) / 16777216.0f; }
inline juce::uint8 clip8 (int v) { return (juce::uint8) (v < 0 ? 0 : (v > 255 ? 255 : v)); }
inline juce::uint8 clipf (float v) { return (juce::uint8) (v <= 0 ? 0 : (v >= 255 ? 255 : (int) (v + .5f))); }
inline int lum8 (const juce::uint8* p) { return (p[0] * 29 + p[1] * 150 + p[2] * 77) >> 8; }
inline float smooth (float x) { x = x < 0 ? 0 : (x > 1 ? 1 : x); return x * x * (3 - 2 * x); }
inline float frac (float x) { return x - std::floor (x); }
inline void towards (juce::uint8* o, float b, float g, float r, float k)
{
    o[0] = clipf (o[0] + (b - o[0]) * k); o[1] = clipf (o[1] + (g - o[1]) * k); o[2] = clipf (o[2] + (r - o[2]) * k);
}
struct Tint { float b, g, r; };
inline Tint tint (float hue, float sat = .85f, float val = 1)
{
    const auto c = juce::Colour::fromHSV (frac (hue), sat, val, 1.0f);
    return { (float) c.getBlue(), (float) c.getGreen(), (float) c.getRed() };
}

// Appelle f (pixel, x, y) partout, en partageant les lignes entre les coeurs
template <class F> void each (Frame& f, F&& fn)
{
    Crew::get().rows (f.h, [&] (int y0, int y1) { for (int y = y0; y < y1; ++y) { auto* o = f.row (y); for (int x = 0; x < f.w; ++x, o += 3) fn (o, x, y); } });
}
// Lit une image entre les pixels ; au-dela du bord elle se reflete
inline void pix (const Frame& s, float x, float y, float* o)
{
    auto fold = [] (float v, float n) { v = std::fmod (std::abs (v), 2 * n); return v > n ? 2 * n - v : v; };
    x = fold (x, (float) s.w - 1.01f); y = fold (y, (float) s.h - 1.01f);
    const int ix = (int) x, iy = (int) y;
    const float u = x - (float) ix, v = y - (float) iy;
    const auto* a = s.row (iy) + ix * 3;
    const auto* b = s.row (iy + 1) + ix * 3;
    for (int k = 0; k < 3; ++k) o[k] = (a[k] * (1 - u) + a[k + 3] * u) * (1 - v) + (b[k] * (1 - u) + b[k + 3] * u) * v;
}
// Deplace les pixels : map (x, y, sx, sy) dit ou aller lire
template <class F> void warp (Frame& f, float k, F&& map)
{
    const Frame s = f;
    each (f, [&] (juce::uint8* o, int x, int y)
    {
        float sx = (float) x, sy = (float) y, q[3];
        map (x, y, sx, sy);
        pix (s, sx, sy, q);
        towards (o, q[0], q[1], q[2], k);
    });
}
Frame shrunk (const Frame&, int w, int h);
void enlarged (const Frame& small, int w, int h, Frame& out);
Frame softened (const Frame&, float radius);            // radius : fraction de la hauteur ; meme taille que l'entree
void mixInto (Frame& a, const Frame& b, float t);      // a devient a*(1-t) + b*t
void gainOf (Frame&, float g);

struct Moment { double t = 0; int frame = 0; float kick = 0; };
void applyEffect (Frame&, int id, float amount, float a, float b, const Moment&);      // les effets ajoutes par la 0.2
// x de 0 a 1. "out" contient la nouvelle image et recoit le melange ; direction : -1 ou 1
void applyPassage (int kind, float x, const Frame& before, Frame& out, int direction, int seed, const Moment&);
}
