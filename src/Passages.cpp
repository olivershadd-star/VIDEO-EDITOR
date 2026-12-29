#include "Pixels.h"

namespace pf
{
// Chaque passage part de l'ancienne image (x = 0) et finit exactement sur la nouvelle (x = 1).
void applyPassage (int kind, float x, const Frame& A, Frame& out, int dir, int seed, const Moment& m)
{
    if (A.w != out.w || A.h != out.h) return;
    const int w = out.w, h = out.h;
    const float W = (float) w, H = (float) h, cx = W * .5f, cy = H * .5f, e = smooth (x), hill = std::sin (juce::jlimit (0.0f, 1.0f, x) * juce::MathConstants<float>::pi);
    const int unit = juce::jmax (1, h / 270);
    // choisit pixel par pixel entre l'ancienne et la nouvelle ; k = part de la nouvelle
    auto choose = [&] (auto&& part) { each (out, [&] (juce::uint8* o, int X, int Y) { const float k = part (X, Y, o); if (k >= 1) return; const auto* a = A.row (Y) + X * 3; towards (o, a[0], a[1], a[2], 1 - juce::jmax (0.0f, k)); }); };
    // zoom et rotation des deux images, avec un fondu bref au milieu
    auto turn = [&] (float zoomA, float angleA, float zoomB, float angleB, float dx, float dy)
    {
        const Frame B = out;
        const float mix = smooth ((x - .35f) / .3f), ca = std::cos (angleA), sa = std::sin (angleA), cb = std::cos (angleB), sb = std::sin (angleB);
        each (out, [&] (juce::uint8* o, int X, int Y)
        {
            float p[3] {}, q[3] {};
            const float u = (float) X - cx, v = (float) Y - cy;
            if (mix < 1) pix (A, cx + (u * ca - v * sa) / zoomA + dx, cy + (u * sa + v * ca) / zoomA + dy, p);
            if (mix > 0) pix (B, cx + (u * cb - v * sb) / zoomB + dx, cy + (u * sb + v * cb) / zoomB + dy, q);
            for (int c = 0; c < 3; ++c) o[c] = clipf (p[c] * (1 - mix) + q[c] * mix);
        });
    };
    switch (kind)
    {
        case trFade: mixInto (out, A, 1 - e); break;
        case trSlide:
        {
            const int edge = (int) (W * (1 - e));
            const Frame B = out;
            for (int y = 0; y < h; ++y)
            {
                std::memcpy (out.row (y), A.row (y) + (w - edge) * 3, (size_t) edge * 3);
                std::memcpy (out.row (y) + edge * 3, B.row (y), (size_t) (w - edge) * 3);
            }
            break;
        }
        case trLuma: choose ([&] (int, int, const juce::uint8* o) { return smooth ((x * 1.4f - (1 - (float) lum8 (o) / 255)) / .4f); }); break;
        case trBlur:
            mixInto (out, A, 1 - e);
            if (hill > .05f) mixInto (out, softened (out, .004f + .05f * hill), juce::jmin (1.0f, hill * 1.6f));
            break;
        case trBurn:
        {
            if (x < .5f) out = A;
            const float g = x < .5f ? x * 2 : (1 - x) * 2, gain = 1 + g * g * 5, add = 255 * g * g * g;
            each (out, [&] (juce::uint8* o, int, int) { o[0] = clipf (o[0] * gain + add * .82f); o[1] = clipf (o[1] * gain + add * .94f); o[2] = clipf (o[2] * gain + add); });
            break;
        }
        case trSweep:
        {
            const float at = (x * 1.5f - .25f) * W;
            each (out, [&] (juce::uint8* o, int X, int Y)
            {
                const float d = ((dir > 0 ? (float) X : W - (float) X) - at + ((float) Y - cy) * .25f) / W;
                if (d > 0) { const auto* a = A.row (Y) + X * 3; o[0] = a[0]; o[1] = a[1]; o[2] = a[2]; }
                const float g = std::exp (-d * d * 90) * 330 * juce::jmin (1.0f, hill * 2.5f);
                o[0] = clipf (o[0] + g * .8f); o[1] = clipf (o[1] + g * .9f); o[2] = clipf (o[2] + g);
            });
            break;
        }
        case trIris:
        {
            if (x < .5f) out = A;
            const float r = std::abs (x * 2 - 1) * std::hypot (cx, cy) * 1.05f, edge = H * .02f;
            each (out, [&] (juce::uint8* o, int X, int Y) { const float k = smooth ((r - std::hypot ((float) X - cx, (float) Y - cy)) / edge); for (int c = 0; c < 3; ++c) o[c] = (juce::uint8) (o[c] * k); });
            break;
        }
        case trBlink:
        {
            if (x < .5f) out = A;
            const float open = std::abs (x * 2 - 1) * H * .62f, edge = H * .05f;
            each (out, [&] (juce::uint8* o, int X, int Y) { const float u = ((float) X - cx) / cx, k = smooth ((open * (1 - .18f * u * u) - std::abs ((float) Y - cy)) / edge); for (int c = 0; c < 3; ++c) o[c] = (juce::uint8) (o[c] * k); });
            break;
        }
        case trPush:
        {
            const Frame B = out;
            const float speed = hill * .20f * W;
            each (out, [&] (juce::uint8* o, int X, int Y)
            {
                int t[3] {};
                const float grain = chance (X + Y * 7919, m.frame) - .5f;
                for (int i = 0; i < 18; ++i)
                {   // bande : ancienne image puis nouvelle, qui defile
                    int u = (int) ((dir > 0 ? (float) X : W - 1 - (float) X) + e * W + (((float) i + grain) / 17 - .5f) * speed);
                    const bool next = u >= w;
                    u = juce::jlimit (0, w - 1, next ? u - w : u);
                    if (dir <= 0) u = w - 1 - u;
                    const auto* q = (next ? B : A).row (Y) + u * 3;
                    t[0] += q[0]; t[1] += q[1]; t[2] += q[2];
                }
                for (int c = 0; c < 3; ++c) o[c] = (juce::uint8) (t[c] / 18);
            });
            break;
        }
        case trZoom: turn (1 + x * x * 6, 0, juce::jmap (e, .35f, 1.0f), 0, 0, 0); break;
        case trSpin: turn (1 + x * 1.5f, (float) dir * x * x * 2.4f, 1 + (1 - x) * 1.5f, (float) dir * -(1 - x) * (1 - x) * 2.4f, 0, 0); break;
        case trWipe:
        {
            const float ang = chance (seed, 41) * juce::MathConstants<float>::twoPi, ux = std::cos (ang), uy = std::sin (ang);
            choose ([&] (int X, int Y, const juce::uint8*) { const float d = ((((float) X - cx) * ux + ((float) Y - cy) * uy) / (std::abs (ux) * cx + std::abs (uy) * cy) + 1) * .5f; return smooth ((x * 1.25f - d) / .25f); });
            break;
        }
        case trBlinds:
        {
            const float n = 9;
            const bool flat = chance (seed, 43) < .5f;
            choose ([&] (int X, int Y, const juce::uint8*) { const float d = flat ? (float) Y / H : (float) X / W, band = std::floor (d * n), in = frac (d * n); return in < juce::jlimit (0.0f, 1.0f, x * 1.8f - (dir > 0 ? band : n - 1 - band) / (n - 1) * .8f) ? 1.0f : 0.0f; });
            break;
        }
        case trGlitch:
        {
            const Frame B = out;
            const int beat = m.frame, ch = juce::jmax (4, h / 14);
            each (out, [&] (juce::uint8* o, int X, int Y)
            {
                const int by = Y / ch, bx = X * 5 / w, key = by * 977 + bx * 31 + seed;
                const auto& s = chance (key, 5) < x ? B : A;
                const int d = (int) ((chance (by * 13 + seed, beat) - .5f) * hill * .35f * W * (chance (by + seed, beat + 9) < .55f ? 1 : 0)), c = (int) (hill * .02f * W);
                const auto* r = s.row (Y);
                o[0] = r[juce::jlimit (0, w - 1, X + d - c) * 3]; o[1] = r[juce::jlimit (0, w - 1, X + d) * 3 + 1]; o[2] = r[juce::jlimit (0, w - 1, X + d + c) * 3 + 2];
            });
            break;
        }
        case trPixels:
        {
            if (x < .5f) out = A;
            const int cell = juce::jmax (1, (int) (H * .16f * hill * hill));
            if (cell > 1)
            {
                const Frame s = shrunk (out, (w + cell - 1) / cell, (h + cell - 1) / cell);
                each (out, [&] (juce::uint8* o, int X, int Y) { const auto* q = s.row (juce::jmin (s.h - 1, Y / cell)) + juce::jmin (s.w - 1, X / cell) * 3; o[0] = q[0]; o[1] = q[1]; o[2] = q[2]; });
            }
            break;
        }
        case trTear:
        {
            const float go = x * x * 1.15f * W;
            each (out, [&] (juce::uint8* o, int X, int Y)
            {
                const float line = cy + ((float) X - cx) * .22f + (chance (X / (7 * unit), seed) - .5f) * H * .035f, d = (float) Y - line;
                const int u = X + (int) (d < 0 ? go : -go) * dir;
                if (u < 0 || u >= w) { const float k = juce::jmin (1.0f, .35f + x); for (int c = 0; c < 3; ++c) o[c] = (juce::uint8) (o[c] * k); return; }
                const auto* a = A.row (Y) + u * 3;
                const bool edge = x > .02f && std::abs (d) < 1.6f * (float) unit;
                for (int c = 0; c < 3; ++c) o[c] = edge ? (juce::uint8) 225 : a[c];
            });
            break;
        }
        case trSnow:
        {
            if (x < .5f) out = A;
            const int cell = unit;
            each (out, [&] (juce::uint8* o, int X, int Y)
            {
                const auto r = scramble ((juce::uint32) (X / cell / 2 + Y / cell * 8191 + m.frame * 524287));
                const float v = (float) (r & 255) * ((Y / (cell * 2)) % 9 == m.frame % 9 ? 1.3f : .85f);
                towards (o, v, v, v, juce::jmin (1.0f, hill * hill * 1.15f));
            });
            break;
        }
        case trMelt:
        {
            const int col = juce::jmax (2, w / 90);
            each (out, [&] (juce::uint8* o, int X, int Y)
            {
                const int i = X / col;
                const float late = (chance (i, seed) * .6f + chance (i / 5, seed + 7) * .4f) * .45f, go = juce::jlimit (0.0f, 1.0f, (x - late) / .55f), u = (float) Y - go * go * H * 1.02f;
                if (u < 0) return;
                const auto* a = A.row ((int) u) + X * 3;
                o[0] = a[0]; o[1] = a[1]; o[2] = a[2];
            });
            break;
        }
        case trShake:
        {
            const float k = (1 - x) * (1 - x), dx = (chance (m.frame, seed) - .5f) * k * W * .16f, dy = (chance (m.frame, seed + 3) - .5f) * k * W * .12f, z = 1 / (1 + k * .22f);
            warp (out, 1, [&] (int X, int Y, float& sx, float& sy) { sx = cx + ((float) X - cx) * z + dx; sy = cy + ((float) Y - cy) * z + dy; });
            break;
        }
        default: break;
    }
}
}
