#include "Pixels.h"
#include <condition_variable>
#include <mutex>
#include <thread>

namespace pf
{
struct Crew::Impl
{
    std::vector<std::thread> hands;
    std::mutex m;
    std::condition_variable go, done;
    const std::function<void (int, int)>* job = nullptr;
    int count = 0, turn = 0, left = 0, n = 1;
    bool stop = false;
    std::mutex oneAtATime;
};
Crew& Crew::get() { static Crew c; return c; }
Crew::Crew() : impl (std::make_unique<Impl>())
{
    impl->n = juce::jlimit (1, 12, (int) std::thread::hardware_concurrency());
    for (int i = 1; i < impl->n; ++i)
        impl->hands.emplace_back ([this, i]
        {
            int seen = 0;
            for (;;)
            {
                std::unique_lock<std::mutex> l (impl->m);
                impl->go.wait (l, [&] { return impl->stop || impl->turn != seen; });
                if (impl->stop) return;
                seen = impl->turn;
                const auto* f = impl->job;
                const int c = impl->count;
                l.unlock();
                (*f) (c * i / impl->n, c * (i + 1) / impl->n);
                l.lock();
                if (--impl->left == 0) impl->done.notify_one();
            }
        });
}
Crew::~Crew()
{
    { std::lock_guard<std::mutex> l (impl->m); impl->stop = true; }
    impl->go.notify_all();
    for (auto& t : impl->hands) t.join();
}
void Crew::rows (int count, const std::function<void (int, int)>& f)
{
    std::lock_guard<std::mutex> solo (impl->oneAtATime);
    if (impl->n == 1 || count < 64) { f (0, count); return; }
    {
        std::lock_guard<std::mutex> l (impl->m);
        impl->job = &f; impl->count = count; impl->left = impl->n - 1; ++impl->turn;
    }
    impl->go.notify_all();
    f (0, count / impl->n);
    std::unique_lock<std::mutex> l (impl->m);
    impl->done.wait (l, [&] { return impl->left == 0; });
}

//==============================================================================
std::vector<Fx> Compositor::fxAt (const Project& p, double t)
{
    const int b = p.blockAt (t);
    return b >= 0 && p.blocks[(size_t) b].ownFx ? p.blocks[(size_t) b].fx : p.style.fx;
}

std::vector<Fx> Compositor::fxFor (const Project& p, const Clip* c, double t) { return c != nullptr && c->ownFx ? c->fx : fxAt (p, t); }

Compositor::Now Compositor::nowFor (const Project& p, const Clip* c, int frame) const
{
    Now n;
    n.frame = frame;
    n.t = toSeconds (frame);
    n.kick = p.kickAt (n.t);
    for (int i = 0; i < numFx; ++i) { n.a[i] = fxInfo (i).da; n.b[i] = fxInfo (i).db; }
    for (auto f : fxFor (p, c, n.t))
    {
        if (f.off || ! juce::isPositiveAndBelow (f.id, (int) numFx)) continue;
        f.amount *= p.followAt (f.follow, n.t);
        f.a = fxA (f); f.b = fxB (f);
        if (f.amount >= n.amount[f.id]) { n.amount[f.id] = f.amount; n.a[f.id] = f.a; n.b[f.id] = f.b; }
        n.chain.push_back (f);
    }
    return n;
}

int Compositor::span (const Shot& s, int offset, int length, float speed)
{
    // de quoi couvrir le plan et la fin du passage suivant (60 images au plus)
    return juce::jlimit (1, juce::jmax (1, s.length - offset), (int) std::ceil ((length + 60) * speed) + 1);
}

namespace
{
// Ou lire dans l'image d'origine pour chaque pixel de l'ecran
struct Geo
{
    float zoom = 1, aimX = 0, aimY = 0, dx = 0, dy = 0, slideX = 0, slideY = 0, angle = 0, tear = 0, bands = 40;
    int beat = 0;
    bool photo = false, mirror = false;
};
void sampleInto (const Frame& src, const Geo& g, int w, int h, const juce::uint8* lut, Frame& out)
{
    const bool plain = ! g.photo && g.zoom < 1.0005f && ! g.mirror && g.tear < 0.01f && g.angle == 0 && src.w == w && src.h == h;
    out.size (w, h);
    Crew::get().rows (h, [&] (int y0, int y1)
    {
        // une photo garde ses proportions : la fenetre se promene dans ce qui depasse
        const float fit = juce::jmin ((float) src.w / w, (float) src.h / h);
        const float kx = (g.photo ? fit : (float) src.w / w) / g.zoom, ky = (g.photo ? fit : (float) src.h / h) / g.zoom;
        const float cx = src.w * 0.5f + g.aimX * juce::jmax (0.0f, (src.w - w * kx) * 0.5f) - g.slideX * src.w, cy = src.h * 0.5f + g.aimY * juce::jmax (0.0f, (src.h - h * ky) * 0.5f) - g.slideY * src.w;
        const float ca = std::cos (g.angle), sa = std::sin (g.angle);
        for (int y = y0; y < y1; ++y)
        {
            auto* o = out.row (y);
            if (plain)
            {
                const auto* q = src.row (y);
                for (int x = 0; x < w * 3; ++x) o[x] = lut[q[x]];
                continue;
            }
            float shift = 0;
            if (g.tear > 0.01f)
            {
                const int band = (int) (y * g.bands / h);
                if (chance (band / 3, g.beat) < g.tear * 0.75f) shift = (chance (band, g.beat + 7) * 2 - 1) * g.tear * 0.16f * src.w;
            }
            if (g.angle != 0)
            {
                const float v = y + 0.5f - h * 0.5f + g.dy;
                for (int x = 0; x < w; ++x)
                {
                    const float u = x + 0.5f - w * 0.5f + g.dx;
                    float q[3];
                    pix (src, cx + (u * ca + v * sa) * kx - 0.5f + shift, cy + (v * ca - u * sa) * ky - 0.5f, q);
                    auto* d = o + (g.mirror ? w - 1 - x : x) * 3;
                    for (int k = 0; k < 3; ++k) d[k] = lut[clipf (q[k])];
                }
                continue;
            }
            const float sy = juce::jlimit (0.0f, (float) src.h - 1.001f, cy + (y + 0.5f - h * 0.5f + g.dy) * ky - 0.5f);
            const int iy = (int) sy, fy = (int) ((sy - iy) * 256);
            const auto *r0 = src.row (iy), *r1 = src.row (juce::jmin (src.h - 1, iy + 1));
            const int maxX = (src.w - 1) * 65536 - 1;
            const float startX = cx + (0.5f - w * 0.5f + g.dx) * kx - 0.5f + shift;
            const int step = (int) (kx * 65536.0f);
            int fx = (int) (startX * 65536.0f);
            for (int x = 0; x < w; ++x, fx += step)
            {
                const int q = fx < 0 ? 0 : (fx > maxX ? maxX : fx);
                const int ix = (q >> 16) * 3, t = (q >> 8) & 255;
                auto* d = o + (g.mirror ? w - 1 - x : x) * 3;
                for (int k = 0; k < 3; ++k)
                {
                    const int u = r0[ix + k] * (256 - t) + r0[ix + 3 + k] * t, v = r1[ix + k] * (256 - t) + r1[ix + 3 + k] * t;
                    d[k] = lut[(u * (256 - fy) + v * fy) >> 16];
                }
            }
        }
    });
}
}

bool Compositor::layer (const Project& p, const Clip& c, int index, bool overlay, const Bank& bank, const Now& now, int w, int h, const Fetch& fetch, Frame& out)
{
    const auto* s = bank.shot (overlay ? c.overlayShot : c.shot);
    out.size (w, h);
    if (s == nullptr) { out.black(); return false; }
    int local = juce::jmax (0, now.frame - c.f0);
    const float st = now.amount[fxStutter];
    if (st > 0.02f && ! overlay)
    {   // l'image se fige par petits groupes
        const int hold = 2 + (int) (st * 14 * now.a[fxStutter]), group = local / (hold * 3);
        if (chance (group + c.f0, 5) < st) local = local / hold * hold;
    }
    const int offset = overlay ? c.overlayOffset : c.offset;
    const float speed = overlay ? 1.0f : c.speed;
    const int sp = span (*s, offset, c.length(), speed);
    const int i = c.freeze && ! overlay ? 0 : juce::jlimit (0, sp - 1, (int) (local * speed));
    const bool smooth = ! overlay && wantsSmooth (p, c, *s);
    const double exact = smooth ? juce::jlimit (0.0, sp - 1.0, (double) local * speed) : i;
    const auto* src = fetch ({ index * 2 + (overlay ? 1 : 0), s->id, s->start + offset, sp, c.reverse && ! overlay, i, exact, smooth });
    if (src == nullptr || src->w <= 0) { out.black(); return false; }

    // Couleur commune : chaque plan est ramene vers la meme lumiere
    const float un = overlay ? 0.0f : now.amount[fxUnify];
    juce::uint8 lut[256];
    const float target = juce::jlimit (0.08f, 0.8f, now.a[fxUnify]), light = juce::jlimit (0.06f, 0.85f, s->light);
    const float gamma = juce::jmap (un, 1.0f, juce::jlimit (0.55f, 1.8f, std::log (target) / std::log (light)));
    for (int k = 0; k < 256; ++k) lut[k] = clip8 ((int) std::lround (255.0f * std::pow (k / 255.0f, gamma)));

    // Cadrage : zoom, tremblement, miroir, bandes deplacees
    const float zf = overlay ? 0.0f : now.amount[fxZoom], sf = overlay ? 0.0f : now.amount[fxShake], df = overlay ? 0.0f : now.amount[fxDistort];
    const float progress = (float) local / (float) juce::jmax (1, c.length());
    // Une photo est filmee : la camera avance, recule ou glisse, et sursaute sur le kick dans les moments forts
    float camera = 1, aimX = 0, aimY = 0;
    if (s->photo)
    {
        const float x = juce::jlimit (0.0f, 1.0f, (float) (now.frame - c.f0) / (float) (c.length() + 25)), e = x * x * (3 - 2 * x), soft = c.length() > 50 ? 0.5f * (x + e) : x;
        const int move = overlay ? (c.f0 % 2 ? mvIn : mvOut) : c.move;
        const float k = overlay ? 0.5f : c.moveAmount;
        aimX = overlay ? 0 : c.aimX; aimY = overlay ? 0 : c.aimY;
        switch (move)
        {
            case mvIn:     camera = 1.02f + 0.30f * k * soft; break;
            case mvOut:    camera = 1.02f + 0.30f * k * (1 - soft); break;
            case mvAcross: camera = 1.06f + 0.16f * k; aimX = (aimX < 0 ? -1.0f : 1.0f) * (0.9f - 1.8f * soft); aimY = (aimY < 0 ? -1.0f : 1.0f) * (0.75f - 1.5f * soft); break;
            case mvBack:   camera = 1.06f + 0.16f * k; aimX = (aimX < 0 ? -1.0f : 1.0f) * (1.8f * soft - 0.9f); aimY *= 0.5f; break;
            case mvPunch:
            {
                const float t = (float) (now.frame - c.f0) / fps, shock = juce::jmax (std::exp (-t * 9), now.kick * 0.7f);
                camera = 1.05f + 0.5f * k * juce::jmin (1.0f, std::abs (c.aimX) + 0.3f) + 0.14f * shock + 0.12f * x;
                aimX = juce::jlimit (-1.0f, 1.0f, aimX + 0.12f * shock * (chance (now.frame, 21) * 2 - 1));
                aimY = juce::jlimit (-1.0f, 1.0f, aimY + 0.12f * shock * (chance (now.frame, 22) * 2 - 1));
                break;
            }
            default: break;
        }
    }
    Geo g;
    g.photo = s->photo;
    g.aimX = aimX; g.aimY = aimY;
    g.mirror = c.mirror && ! overlay;
    g.zoom = juce::jmax (1.0f, camera * (overlay ? 1.0f : c.zoom) * (1.0f + zf * (0.10f + 0.20f * now.a[fxZoom] * progress)) * (1.0f + sf * 0.05f));
    if (sf > 0)
    {
        const int hold = 1 + (int) std::lround ((1 - now.a[fxShake]) * 7), n0 = now.frame / hold;
        const float u = (float) (now.frame % hold) / (float) hold;
        auto wobble = [&] (int k) { const float q = chance (n0, k); return (hold == 1 ? q : q + (chance (n0 + 1, k) - q) * u) * 2 - 1; };
        g.dx = sf * 0.022f * w * wobble (1); g.dy = sf * 0.022f * w * wobble (2);
    }
    g.tear = df;
    g.bands = 40 * std::pow (2.0f, (0.3f - now.a[fxDistort]) * 4);
    g.beat = now.frame / juce::jmax (1, (int) std::lround (4 - 4 * now.b[fxDistort]));
    if (! overlay)
    {   // retouche a la main, et stabilisation
        const auto& q = c.touch;
        if (! s->photo) { g.aimX = c.aimX; g.aimY = c.aimY; }
        g.mirror = g.mirror != q.flip;
        g.angle = q.angle * 0.7854f;
        g.zoom *= std::pow (4.0f, q.zoom) * juce::jmax (1.0f, std::abs (std::sin (g.angle)) * (float) w / (float) h + std::cos (g.angle));
        if (q.x != 0 || q.y != 0)
        {
            g.zoom = juce::jmax (g.zoom, 1 + 0.3f * juce::jmax (std::abs (q.x), std::abs (q.y)));
            g.aimX = juce::jlimit (-1.0f, 1.0f, g.aimX + q.x); g.aimY = juce::jlimit (-1.0f, 1.0f, g.aimY + q.y);
        }
        if ((q.steady || p.steadyAll) && ! s->photo && ! c.freeze)
        {
            const auto& way = bank.steady (*s);
            const int at = offset + (c.reverse ? sp - 1 - i : i);
            if (juce::isPositiveAndBelow (at, (int) way.size())) { g.zoom *= 1.1f; g.slideX = way[(size_t) at].x; g.slideY = way[(size_t) at].y; g.aimX *= 0.3f; g.aimY *= 0.3f; }
        }
    }
    sampleInto (*src, g, w, h, lut, out);
    if (overlay) { tone (out, p, Clip(), *s); return true; }      // l'image posee dessus suit aussi l'ambiance du clip, sans la retouche du plan
    tone (out, p, c, *s);
    if (c.touch.blur > 0.01f) out = softened (out, 0.004f + 0.05f * c.touch.blur * c.touch.blur);
    if (c.touch.sharp > 0.01f) applyEffect (out, fxCrisp, c.touch.sharp * 0.7f, 0.85f, 0, {});
    if (c.touch.cutout != cuNone)
        if (const auto m = bank.cutter->mask (*s, s->start + offset + (c.reverse ? sp - 1 - exact : exact), p.wholePhotos, bank.cutter->wait ? src : nullptr))
        {
            juce::uint8 hard[256];
            const bool crisp = m->w > Ai::maskW;           // les detourages fins ont deja leur contour : on y touche a peine
            for (int k = 0; k < 256; ++k) hard[k] = clipf (255 * pf::smooth (crisp ? (k / 255.0f - 0.08f) / 0.84f : (k / 255.0f - 0.28f) / 0.44f));
            sampleInto (*m, g, w, h, hard, cut);
            const int kind = c.touch.cutout;
            Frame back;
            if (kind == cuBlur) { back = softened (out, 0.05f); gainOf (back, 0.72f); }
            if ((kind == cuBackdrop || kind == cuFill) && (c.overlayShot < 0 || ! layer (p, c, index, true, bank, now, w, h, fetch, back))) { back.size (w, h); back.black(); }
            each (out, [&] (juce::uint8* o, int x, int y)
            {
                const float k = cut.row (y)[x * 3] / 255.0f;
                const auto* q = back.w > 0 ? back.row (y) + x * 3 : nullptr;
                if (kind == cuFill) { const float l = 0.45f + lum8 (o) / 255.0f * 0.9f; towards (o, juce::jmin (255.0f, q[0] * l), juce::jmin (255.0f, q[1] * l), juce::jmin (255.0f, q[2] * l), k); }
                else if (kind == cuColour) { const float l = lum8 (o) * 0.7f; towards (o, l, l, l, 1 - k); }
                else towards (o, q ? q[0] : 0.0f, q ? q[1] : 0.0f, q ? q[2] : 0.0f, 1 - k);
            });
        }
    return true;
}

void Compositor::tone (Frame& f, const Project& p, const Clip& c, const Shot& s)
{
    const auto& q = c.touch;
    const float fix = s.studied ? (q.autoColour ? 1.0f : p.autoColour) : 0.0f, model = s.studied && p.modelPhoto.isNotEmpty() ? p.modelAmount : 0.0f;
    if (fix < 0.01f && model < 0.01f && q.light == 0 && q.contrast == 0 && q.shadows == 0 && q.highlights == 0 && q.saturation == 0 && q.warmth == 0 && q.tint == 0) return;
    // 1. la lumiere : une courbe
    const float lo = s.low * 0.9f * fix, hi = 1 - (1 - s.high) * 0.9f * fix, wide = juce::jmax (0.15f, hi - lo);
    const float middle = juce::jlimit (0.03f, 0.95f, (s.mean[0] - lo) / wide), gamma = 1 + (juce::jlimit (0.6f, 1.6f, std::log (0.4f) / std::log (middle)) - 1) * 0.7f * fix;
    auto corrected = [&] (float v) { return std::pow (juce::jlimit (0.0f, 1.0f, (v - lo) / wide), gamma); };
    const float m1 = corrected (s.mean[0]), stretch = juce::jlimit (0.6f, 1.7f, p.modelDev[0] / juce::jmax (0.02f, s.dev[0] / wide));
    float curve[256];
    for (int i = 0; i < 256; ++i)
    {
        float v = corrected ((float) i / 255);
        v += (juce::jlimit (0.0f, 1.0f, (v - m1) * stretch + p.modelMean[0]) - v) * model;
        v = q.light >= 0 ? 1 - std::pow (1 - v, 1 + q.light * 1.6f) : std::pow (v, 1 - q.light * 1.6f);
        v += q.shadows * 0.32f * (1 - v) * (1 - v) * (1 - v) * juce::jmin (1.0f, 0.35f + v * 4) + q.highlights * 0.32f * v * v * v;
        v = juce::jlimit (0.0f, 1.0f, v);
        v = q.contrast >= 0 ? v + (smooth (v) - v) * q.contrast * 1.4f : 0.5f + (v - 0.5f) * (1 + q.contrast * 0.75f);
        curve[i] = 255 * juce::jlimit (0.0f, 1.0f, v);
    }
    // 2. la couleur : force et decalage du bleu et du rouge autour du gris
    const float sat = q.saturation < 0 ? 1 + q.saturation : 1 + q.saturation * 1.5f;
    float gain[2], push[2];
    for (int k = 0; k < 2; ++k)
    {
        const float cast = s.mean[k + 1] * 255, ratio = juce::jlimit (0.4f, 2.2f, p.modelDev[k + 1] / juce::jmax (0.01f, s.dev[k + 1]));
        gain[k] = (1 + (ratio - 1) * model) * sat;
        push[k] = (-cast * 0.6f * fix * (1 - model) + (p.modelMean[k + 1] * 255 - cast * ratio) * model) * sat;
    }
    push[0] += (-q.warmth * 0.16f + q.tint * 0.10f) * 255; push[1] += (q.warmth * 0.12f + q.tint * 0.10f) * 255;
    each (f, [&] (juce::uint8* o, int, int)
    {
        const int l = lum8 (o);
        const float v = curve[l], tie = juce::jmin (1.0f, v / 70);        // les noirs restent noirs
        const float cb = ((o[0] - l) * gain[0] + push[0]) * tie, cr = ((o[2] - l) * gain[1] + push[1]) * tie;
        o[0] = clipf (v + cb); o[2] = clipf (v + cr); o[1] = clipf (v - (cb * 0.113f + cr * 0.301f) / 0.586f);
    });
}

void Compositor::grade (Frame& f, const Now& n)
{
    const float bw = n.amount[fxBW], co = n.amount[fxContrast], cold = n.amount[fxCold], red = n.amount[fxRed], un = n.amount[fxUnify], neg = n.amount[fxNegative];
    if (bw + co + cold + red + un + neg < 0.01f) return;
    const int sat = (int) (256 * (1 - bw) * (1 - 0.3f * un) * (1 - 0.35f * juce::jmax (cold, red)));
    juce::uint8 lut[3][256];
    const float gains[3] { 1 + 0.22f * cold - 0.55f * red, 1 + 0.03f * cold - 0.45f * red, 1 - 0.24f * cold + 0.22f * red };   // bleu, vert, rouge
    const bool inverted = neg > 0.5f, onlyLight = inverted && n.a[fxNegative] > 0.5f;
    // filtre du noir et blanc : quelle couleur compte dans le gris
    const float eye = (n.a[fxBW] - 0.5f) * 2 * bw;
    const int kb = (int) std::lround (29 + (eye < 0 ? -eye * 150 : -eye * 24)), kr = (int) std::lround (77 + (eye > 0 ? eye * 150 : eye * 62)), kg = 256 - kb - kr;
    for (int c = 0; c < 3; ++c)
        for (int i = 0; i < 256; ++i)
        {
            float v = i / 255.0f;
            const float s = v * v * v * (v * (v * 6 - 15) + 10);        // courbe en S
            v += (s - v) * co * 1.15f - co * 0.03f + n.a[fxContrast] * co * 0.22f * (1 - v);
            v *= gains[c];
            if (inverted && ! onlyLight) v = 1 - v;
            lut[c][i] = clip8 ((int) std::lround (v * 255));
        }
    Crew::get().rows (f.h, [&] (int y0, int y1)
    {
        for (int y = y0; y < y1; ++y)
        {
            auto* p = f.row (y);
            for (int x = 0; x < f.w; ++x, p += 3)
            {
                int l = (p[0] * kb + p[1] * kg + p[2] * kr) >> 8;
                if (onlyLight) { const int z = 255 - 2 * l; p[0] = clip8 (p[0] + z); p[1] = clip8 (p[1] + z); p[2] = clip8 (p[2] + z); l = 255 - l; }
                p[0] = lut[0][clip8 (l + (((p[0] - l) * sat) >> 8))];
                p[1] = lut[1][clip8 (l + (((p[1] - l) * sat) >> 8))];
                p[2] = lut[2][clip8 (l + (((p[2] - l) * sat) >> 8))];
            }
        }
    });
}

void Compositor::finish (Frame& f, const Now& n)
{
    const float px = n.amount[fxPixels], ln = n.amount[fxLines], gr = n.amount[fxGrain], vi = n.amount[fxVignette];
    const int unit = juce::jmax (1, f.h / 540);
    if (px > 0.03f)
    {
        const int cell = juce::jmax (2, (int) (f.h * px * 0.075f)), wide = juce::jmax (cell, (int) (cell * (1 + n.a[fxPixels] * 11)));
        Crew::get().rows ((f.h + cell - 1) / cell, [&] (int c0, int c1)
        {
            for (int c = c0; c < c1; ++c)
            {
                const auto* s = f.row (juce::jmin (f.h - 1, c * cell + cell / 2));
                std::vector<juce::uint8> line ((size_t) f.w * 3);
                for (int x = 0; x < f.w; ++x) for (int k = 0; k < 3; ++k) line[(size_t) (x * 3 + k)] = s[juce::jmin (f.w - 1, x / wide * wide + wide / 2) * 3 + k];
                for (int y = c * cell; y < juce::jmin (f.h, (c + 1) * cell); ++y) std::memcpy (f.row (y), line.data(), line.size());
            }
        });
    }
    static const auto noise = []
    {
        std::vector<juce::int8> t (65536);
        juce::Random r (4711);
        for (auto& v : t) v = (juce::int8) juce::jlimit (-127, 127, (int) ((r.nextFloat() + r.nextFloat() + r.nextFloat() - 1.5f) * 84));
        return t;
    }();
    if (ln < 0.01f && gr < 0.01f && vi < 0.01f) return;
    const int offs = (int) scramble ((juce::uint32) n.frame) & 65535, g = (int) (gr * 150), slip = (int) (ln * f.w * 0.012f * n.b[fxLines] + 0.5f), size = unit * (1 + (int) (n.a[fxGrain] * 4.99f)), dark = (int) (180 * (1 - n.a[fxVignette]));
    const bool speckled = n.b[fxGrain] > 0.5f;
    const int roll = (int) (n.t * f.h * 0.35) % juce::jmax (1, f.h);
    std::vector<int> across ((size_t) f.w);
    for (int x = 0; x < f.w; ++x) { const float u = (x + 0.5f) / f.w * 2 - 1; across[(size_t) x] = (int) (u * u * 256); }
    Crew::get().rows (f.h, [&] (int y0, int y1)
    {
        std::vector<juce::uint8> copy ((size_t) f.w * 3);
        for (int y = y0; y < y1; ++y)
        {
            auto* p = f.row (y);
            if (slip > 0)
            {   // le rouge et le bleu glissent chacun de leur cote
                std::memcpy (copy.data(), p, copy.size());
                for (int x = 0; x < f.w; ++x) { p[x * 3 + 2] = copy[(size_t) (juce::jmin (f.w - 1, x + slip) * 3 + 2)]; p[x * 3] = copy[(size_t) (juce::jmax (0, x - slip) * 3)]; }
            }
            const float v = (y + 0.5f) / f.h * 2 - 1;
            const int down = (int) (v * v * 256), vk = (int) (vi * 220);
            int row = 256;
            if (ln > 0.01f)
            {
                if ((y / unit) % 3 == 0) row = (int) (256 * (1 - ln * 0.84f * n.a[fxLines]));
                const int d = std::abs (y - roll);
                if (d < f.h / 14) row = (int) (row * (1 + ln * 0.70f * n.a[fxLines] * (1 - d * 14.0f / f.h)));
            }
            const int ny = (y / size) * 256 + offs;
            for (int x = 0; x < f.w; ++x)
            {
                int k = row;
                if (vk > 0) k = (k * (256 - juce::jmin (250, (juce::jmax (0, across[(size_t) x] + down - dark) * vk) >> 9))) >> 8;
                const int e = g > 0 ? (noise[(size_t) ((ny + x / size * 7 + (x / size) / 5) & 65535)] * g) >> 8 : 0;
                const int e1 = speckled && g > 0 ? (noise[(size_t) ((ny + x / size * 7 + 1711) & 65535)] * g) >> 8 : e, e2 = speckled && g > 0 ? (noise[(size_t) ((ny + x / size * 7 + 30011) & 65535)] * g) >> 8 : e;
                p[x * 3] = clip8 (((p[x * 3] * k) >> 8) + e);
                p[x * 3 + 1] = clip8 (((p[x * 3 + 1] * k) >> 8) + e1);
                p[x * 3 + 2] = clip8 (((p[x * 3 + 2] * k) >> 8) + e2);
            }
        }
    });
}

void Compositor::text (Frame& f, const Project& p, double t)
{
    for (auto& l : p.lines)
    {
        if (l.isNote() || l.t0 < 0 || t < l.t0 || t >= l.t1) continue;
        const float in = (float) juce::jlimit (0.0, 1.0, (t - l.t0) / 0.12), out = (float) juce::jlimit (0.0, 1.0, (l.t1 - t) / 0.25);
        const float size = f.h * 0.062f;
        const int bandH = (int) (size * 3.2f), top = f.h - bandH - (int) (f.h * 0.045f);
        juce::Image band (juce::Image::ARGB, f.w, bandH, true, juce::SoftwareImageType());
        {
            juce::Graphics g (band);
            const juce::Font font (juce::FontOptions (size, juce::Font::bold));
            juce::AttributedString s;
            s.setJustification (juce::Justification::centredBottom);
            s.setWordWrap (juce::AttributedString::byWord);
            s.append (l.clean(), font, juce::Colours::white);
            juce::TextLayout layout;
            layout.createLayoutWithBalancedLineLengths (s, f.w * 0.84f);
            auto shadow = s;
            shadow.setColour (juce::Colours::black.withAlpha (0.55f));
            juce::TextLayout dark;
            dark.createLayoutWithBalancedLineLengths (shadow, f.w * 0.84f);
            const auto r = juce::Rectangle<float> (f.w * 0.08f, 0, f.w * 0.84f, bandH - size * 0.15f);
            const float o = juce::jmax (1.0f, size * 0.05f);
            for (auto d : { juce::Point<float> (o, o), juce::Point<float> (-o, o), juce::Point<float> (0, 2 * o), juce::Point<float> (0, -o) }) dark.draw (g, r + d);
            layout.draw (g, r);
        }
        juce::Image::BitmapData d (band, juce::Image::BitmapData::readOnly);
        const int k = (int) (256 * juce::jmin (in, out));
        for (int y = 0; y < bandH; ++y)
        {
            if (top + y < 0 || top + y >= f.h) continue;
            auto* o = f.row (top + y);
            const auto* s = reinterpret_cast<const juce::PixelARGB*> (d.getLinePointer (y));
            for (int x = 0; x < f.w; ++x)
            {
                const int al = s[x].getAlpha();
                if (al == 0) continue;
                const int keep = 256 - ((al * k) >> 8) - (al >> 7);
                o[x * 3] = clip8 (((o[x * 3] * keep) >> 8) + ((s[x].getBlue() * k) >> 8));
                o[x * 3 + 1] = clip8 (((o[x * 3 + 1] * keep) >> 8) + ((s[x].getGreen() * k) >> 8));
                o[x * 3 + 2] = clip8 (((o[x * 3 + 2] * keep) >> 8) + ((s[x].getRed() * k) >> 8));
            }
        }
        return;
    }
}

void Compositor::trails (Frame& f, const Now& n)
{
    const float k = n.amount[fxTrails], keep = n.a[fxTrails];
    if (k <= 0.02f) return;
    if (lastFrame == n.frame - 1 && trail.w == f.w && trail.h == f.h)
    {
        const float t = juce::jmin (0.86f, k * 0.9f);
        if (keep < 0.02f) mixInto (f, trail, t);
        else
        {   // le clair reste, comme une longue pose
            const float hold = 0.55f + 0.42f * k;
            each (f, [&] (juce::uint8* o, int x, int y) { const auto* q = trail.row (y) + x * 3; for (int c = 0; c < 3; ++c) { const float m = o[c] + (q[c] - o[c]) * t, l = juce::jmax ((float) o[c], q[c] * hold); o[c] = clipf (m + (l - m) * keep); } });
        }
    }
    trail = f;
    trailed = true;
}

// Les effets, dans l'ordre choisi. Les couleurs voisines passent ensemble, comme en 0.1.
void Compositor::chain (Frame& f, const Now& n, bool withTrails, const std::function<void (Frame&)>& light)
{
    enum { nothing, colour, last, single };
    auto sort = [] (int id)
    {
        switch (id)
        {
            case fxShake: case fxZoom: case fxStutter: case fxDistort: return (int) nothing;       // deja faits en cadrant le plan
            case fxUnify: case fxBW: case fxContrast: case fxCold: case fxRed: case fxNegative: return (int) colour;
            case fxGrain: case fxLines: case fxVignette: return (int) last;
            default: return (int) single;
        }
    };
    const Moment m { n.t, n.frame, n.kick };
    Now part = n;
    auto empty = [&] { std::fill (std::begin (part.amount), std::end (part.amount), 0.0f); };
    int open = nothing;
    bool lit = light == nullptr;
    auto close = [&]
    {
        if (open == colour) grade (f, part);
        if (open == last) finish (f, part);
        open = nothing;
        empty();
    };
    empty();
    for (auto& x : n.chain)
    {
        const int kind = sort (x.id);
        if (kind == nothing) continue;
        if (kind != open) close();
        if (kind != colour && ! lit) { light (f); lit = true; }       // un eclair se pose apres les couleurs
        if (kind == colour || kind == last) { open = kind; part.amount[x.id] = juce::jmax (part.amount[x.id], x.amount); continue; }
        if (x.id == fxTrails) { if (withTrails) trails (f, n); }
        else if (x.id == fxPixels) { part.amount[fxPixels] = x.amount; finish (f, part); empty(); }
        else applyEffect (f, x.id, x.amount, x.a, x.b, m);
    }
    close();
    if (! lit) light (f);
}

void Compositor::whole (const Project& p, const Clip& q, int index, const Bank& bank, const Now& n, int w, int h, const Fetch& fetch, Frame& into)
{
    layer (p, q, index, false, bank, n, w, h, fetch, into);
    if (q.overlay == ovNone || q.overlayShot < 0 || q.touch.cutout == cuBackdrop || q.touch.cutout == cuFill) return;
    if (! layer (p, q, index, true, bank, n, w, h, fetch, over)) return;
    const int am = (int) (q.overlayAmount * 256);
    if (q.overlay == ovInset)
    {   // une petite image posee dans la grande
        const int iw = (int) (w * q.overlayAmount), ih = iw * h / w, left = chance (q.f0, 3) < 0.5f ? w / 14 : w - w / 14 - iw, top = chance (q.f0, 4) < 0.5f ? h / 10 : h - h / 5 - ih, edge = juce::jmax (1, h / 270);
        if (iw < 4 || ih < 4) return;
        for (int y = -edge; y < ih + edge; ++y)
            for (int xx = -edge; xx < iw + edge; ++xx)
            {
                const int X = left + xx, Y = top + y;
                if (X < 0 || Y < 0 || X >= w || Y >= h) continue;
                auto* o = into.row (Y) + X * 3;
                if (y < 0 || xx < 0 || y >= ih || xx >= iw) { o[0] = o[1] = o[2] = 12; continue; }
                const auto* s = over.row (y * h / ih) + (xx * w / iw) * 3;
                o[0] = s[0]; o[1] = s[1]; o[2] = s[2];
            }
        return;
    }
    const int mode = q.overlay;
    if (mode == ovHalf)
    {   // l'ecran partage : une moitie chacun, la coupe penche un peu
        const float lean = (chance (q.f0, 6) - 0.5f) * 0.5f, side = chance (q.f0, 7) < 0.5f ? 1.0f : -1.0f;
        each (into, [&] (juce::uint8* o, int x, int y)
        {
            const float d = (((float) x - w * 0.5f) + ((float) y - h * 0.5f) * lean) * side;
            if (d < 0) return;
            const auto* s = over.row (y) + juce::jlimit (0, w - 1, x - (int) (side * w * 0.25f)) * 3;
            towards (o, s[0], s[1], s[2], juce::jmin (1.0f, d + 0.5f));
        });
        return;
    }
    Crew::get().rows (h, [&] (int y0, int y1)
    {
        for (int y = y0; y < y1; ++y)
        {
            auto* o = into.row (y);
            const auto* s = over.row (y);
            for (int z = 0; z < w * 3; ++z)
            {
                const int m = mode == ovScreen ? 255 - ((255 - o[z]) * (255 - s[z]) + 127) / 255 : (mode == ovMultiply ? (o[z] * s[z] + 127) / 255 : (mode == ovDifference ? std::abs (o[z] - s[z]) : s[z]));
                o[z] = (juce::uint8) ((o[z] * (256 - am) + m * am) >> 8);
            }
        }
    });
}

void Compositor::render (const Project& p, const Version& v, const Bank& bank, int frame, int w, int h, const Fetch& fetch, Frame& out, bool withText)
{
    out.size (w, h);
    trailed = false;
    const auto it = std::upper_bound (v.clips.begin(), v.clips.end(), frame, [] (int f, const Clip& c) { return f < c.f0; });
    const int i = (int) (it - v.clips.begin()) - 1;
    const Clip* here = i < 0 || frame >= v.clips[(size_t) i].f1 ? nullptr : &v.clips[(size_t) i];
    const auto n = nowFor (p, here, frame);
    const int local = here ? frame - here->f0 : 0;
    const bool passing = here && here->transition != trCut && local < here->transitionFrames && i > 0;
    if (here == nullptr) { out.black(); chain (out, n, true, nullptr); }
    else if (! passing) { whole (p, *here, i, bank, n, w, h, fetch, out); chain (out, n, true, nullptr); }
    else
    {
        const auto &c = *here, &before = v.clips[(size_t) i - 1];
        const float x = (local + 0.5f) / (float) c.transitionFrames;
        const bool apart = c.ownFx || before.ownFx;       // chacun garde ses propres effets pendant le passage
        const auto was = apart ? nowFor (p, &before, frame) : n;
        const bool red = c.transition == trRed, flash = red || c.transition == trFlash;
        if (c.transition == trBlack)
        {
            const bool old = x < 0.5f;
            whole (p, old ? before : c, old ? i - 1 : i, bank, old ? was : n, w, h, fetch, out);
            gainOf (out, std::abs (x * 2 - 1));
            chain (out, old ? was : n, true, nullptr);
        }
        else
        {
            whole (p, c, i, bank, n, w, h, fetch, out);
            if (apart) chain (out, n, false, nullptr);
            const int k = (int) (230 * (1 - x));
            auto shine = [&] (Frame& f)
            {
                each (f, [&] (juce::uint8* o, int, int) { o[2] = clip8 (o[2] + k); o[1] = clip8 (o[1] + (red ? -k / 2 : k)); o[0] = clip8 (o[0] + (red ? -k / 2 : k)); });
            };
            if (! flash)
            {
                a.size (w, h);
                if (c.transition != trShake) { whole (p, before, i - 1, bank, was, w, h, fetch, a); if (apart) chain (a, was, false, nullptr); }
                const auto* s = bank.shot (before.shot);
                const int way = s != nullptr && std::abs (s->dirX) > 0.0025f ? (s->dirX < 0 ? 1 : -1) : (chance (c.f0, 13) < 0.5f ? 1 : -1);
                applyPassage (c.transition, x, a, out, way, c.f0, { n.t, frame, n.kick });
            }
            if (apart) { if (flash) shine (out); trails (out, n); }
            else chain (out, n, true, flash ? std::function<void (Frame&)> (shine) : nullptr);
        }
    }
    if (! trailed) trail.w = 0;
    lastFrame = frame;
    // debut et fin toujours propres
    const int total = p.totalFrames();
    const float edge = juce::jmin (1.0f, juce::jmin ((frame + 1) / 6.0f, (total - 1 - frame) / 25.0f));
    if (edge < 1) gainOf (out, juce::jmax (0.0f, edge));
    if (withText && p.showText) text (out, p, n.t);
}
}
