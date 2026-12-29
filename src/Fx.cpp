#include "Fx.h"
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
static juce::uint32 scramble (juce::uint32 x)
{
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
static float chance (int a, int b) { return (float) (scramble ((juce::uint32) (a * 73856093) ^ (juce::uint32) (b * 19349663)) & 0xffffff) / 16777216.0f; }
static inline juce::uint8 clip8 (int v) { return (juce::uint8) (v < 0 ? 0 : (v > 255 ? 255 : v)); }

std::vector<Fx> Compositor::fxAt (const Project& p, double t)
{
    const int b = p.blockAt (t);
    return b >= 0 && p.blocks[(size_t) b].ownFx ? p.blocks[(size_t) b].fx : p.style.fx;
}

int Compositor::span (const Shot& s, int offset, int length, float speed)
{
    // de quoi couvrir le plan et la fin du passage suivant (60 images au plus)
    return juce::jlimit (1, juce::jmax (1, s.length - offset), (int) std::ceil ((length + 60) * speed) + 1);
}

bool Compositor::layer (const Clip& c, int index, bool overlay, const Bank& bank, const Now& now, int w, int h, const Fetch& fetch, Frame& out)
{
    const auto* s = bank.shot (overlay ? c.overlayShot : c.shot);
    out.size (w, h);
    if (s == nullptr) { out.black(); return false; }
    int local = juce::jmax (0, now.frame - c.f0);
    const float st = now.amount[fxStutter];
    if (st > 0.02f && ! overlay)
    {   // l'image se fige par petits groupes
        const int hold = 2 + (int) (st * 7), group = local / (hold * 3);
        if (chance (group + c.f0, 5) < st) local = local / hold * hold;
    }
    const int offset = overlay ? c.overlayOffset : c.offset;
    const float speed = overlay ? 1.0f : c.speed;
    const int sp = span (*s, offset, c.length(), speed);
    const int i = juce::jlimit (0, sp - 1, (int) (local * speed));
    const auto* src = fetch ({ index * 2 + (overlay ? 1 : 0), s->id, s->start + offset, sp, c.reverse && ! overlay, i });
    if (src == nullptr || src->w <= 0) { out.black(); return false; }

    // Couleur commune : chaque plan est ramene vers la meme lumiere
    const float un = overlay ? 0.0f : now.amount[fxUnify];
    juce::uint8 lut[256];
    const float target = 0.36f, light = juce::jlimit (0.06f, 0.85f, s->light);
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
    const float zoom = juce::jmax (1.0f, camera * (overlay ? 1.0f : c.zoom) * (1.0f + zf * (0.10f + 0.10f * progress)) * (1.0f + sf * 0.05f));
    const float dx = sf * 0.022f * w * (chance (now.frame, 1) * 2 - 1), dy = sf * 0.022f * w * (chance (now.frame, 2) * 2 - 1);
    const bool mirror = c.mirror && ! overlay;
    const bool plain = ! s->photo && zoom < 1.0005f && ! mirror && df < 0.01f && src->w == w && src->h == h;
    Crew::get().rows (h, [&] (int y0, int y1)
    {
        // une photo garde ses proportions : la fenetre se promene dans ce qui depasse
        const float fit = juce::jmin ((float) src->w / w, (float) src->h / h);
        const float kx = (s->photo ? fit : (float) src->w / w) / zoom, ky = (s->photo ? fit : (float) src->h / h) / zoom;
        const float cx = src->w * 0.5f + aimX * juce::jmax (0.0f, (src->w - w * kx) * 0.5f), cy = src->h * 0.5f + aimY * juce::jmax (0.0f, (src->h - h * ky) * 0.5f);
        for (int y = y0; y < y1; ++y)
        {
            auto* o = out.row (y);
            if (plain)
            {
                const auto* q = src->row (y);
                for (int x = 0; x < w * 3; ++x) o[x] = lut[q[x]];
                continue;
            }
            const float sy = juce::jlimit (0.0f, (float) src->h - 1.001f, cy + (y + 0.5f - h * 0.5f + dy) * ky - 0.5f);
            float shift = 0;
            if (df > 0.01f)
            {
                const int band = y * 40 / h, n = now.frame / 2;
                if (chance (band / 3, n) < df * 0.75f) shift = (chance (band, n + 7) * 2 - 1) * df * 0.16f * src->w;
            }
            const int iy = (int) sy, fy = (int) ((sy - iy) * 256);
            const auto *r0 = src->row (iy), *r1 = src->row (juce::jmin (src->h - 1, iy + 1));
            const int maxX = (src->w - 1) * 65536 - 1;
            const float startX = cx + (0.5f - w * 0.5f + dx) * kx - 0.5f + shift;
            const int step = (int) (kx * 65536.0f);
            int fx = (int) (startX * 65536.0f);
            for (int x = 0; x < w; ++x, fx += step)
            {
                const int q = fx < 0 ? 0 : (fx > maxX ? maxX : fx);
                const int ix = (q >> 16) * 3, t = (q >> 8) & 255;
                auto* d = o + (mirror ? w - 1 - x : x) * 3;
                for (int k = 0; k < 3; ++k)
                {
                    const int u = r0[ix + k] * (256 - t) + r0[ix + 3 + k] * t, v = r1[ix + k] * (256 - t) + r1[ix + 3 + k] * t;
                    d[k] = lut[(u * (256 - fy) + v * fy) >> 16];
                }
            }
        }
    });
    return true;
}

static void mix (Frame& a, const Frame& b, float t)      // a devient a*(1-t) + b*t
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
static void gain (Frame& f, float g)
{
    const int k = juce::jlimit (0, 256, (int) std::lround (g * 256));
    Crew::get().rows (f.h, [&] (int y0, int y1) { for (int y = y0; y < y1; ++y) { auto* o = f.row (y); for (int x = 0; x < f.w * 3; ++x) o[x] = (juce::uint8) ((o[x] * k) >> 8); } });
}

void Compositor::grade (Frame& f, const Now& n)
{
    const float bw = n.amount[fxBW], co = n.amount[fxContrast], cold = n.amount[fxCold], red = n.amount[fxRed], un = n.amount[fxUnify], neg = n.amount[fxNegative];
    if (bw + co + cold + red + un + neg < 0.01f) return;
    const int sat = (int) (256 * (1 - bw) * (1 - 0.3f * un) * (1 - 0.35f * juce::jmax (cold, red)));
    juce::uint8 lut[3][256];
    const float gains[3] { 1 + 0.22f * cold - 0.55f * red, 1 + 0.03f * cold - 0.45f * red, 1 - 0.24f * cold + 0.22f * red };   // bleu, vert, rouge
    const bool inverted = neg > 0.5f;
    for (int c = 0; c < 3; ++c)
        for (int i = 0; i < 256; ++i)
        {
            float v = i / 255.0f;
            const float s = v * v * v * (v * (v * 6 - 15) + 10);        // courbe en S
            v += (s - v) * co * 1.15f - co * 0.03f;
            v *= gains[c];
            if (inverted) v = 1 - v;
            lut[c][i] = clip8 ((int) std::lround (v * 255));
        }
    Crew::get().rows (f.h, [&] (int y0, int y1)
    {
        for (int y = y0; y < y1; ++y)
        {
            auto* p = f.row (y);
            for (int x = 0; x < f.w; ++x, p += 3)
            {
                const int l = (p[0] * 29 + p[1] * 150 + p[2] * 77) >> 8;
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
        const int cell = juce::jmax (2, (int) (f.h * px * 0.075f));
        Crew::get().rows ((f.h + cell - 1) / cell, [&] (int c0, int c1)
        {
            for (int c = c0; c < c1; ++c)
            {
                const auto* s = f.row (juce::jmin (f.h - 1, c * cell + cell / 2));
                std::vector<juce::uint8> line ((size_t) f.w * 3);
                for (int x = 0; x < f.w; ++x) for (int k = 0; k < 3; ++k) line[(size_t) (x * 3 + k)] = s[juce::jmin (f.w - 1, x / cell * cell + cell / 2) * 3 + k];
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
    const int offs = (int) scramble ((juce::uint32) n.frame) & 65535, g = (int) (gr * 150), slip = (int) (ln * f.w * 0.006f + 0.5f);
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
                if ((y / unit) % 3 == 0) row = (int) (256 * (1 - ln * 0.42f));
                const int d = std::abs (y - roll);
                if (d < f.h / 14) row = (int) (row * (1 + ln * 0.35f * (1 - d * 14.0f / f.h)));
            }
            const int ny = (y / unit) * 256 + offs;
            for (int x = 0; x < f.w; ++x)
            {
                int k = row;
                if (vk > 0) k = (k * (256 - juce::jmin (250, (juce::jmax (0, across[(size_t) x] + down - 90) * vk) >> 9))) >> 8;
                const int e = g > 0 ? (noise[(size_t) ((ny + x / unit * 7 + (x / unit) / 5) & 65535)] * g) >> 8 : 0;
                p[x * 3] = clip8 (((p[x * 3] * k) >> 8) + e);
                p[x * 3 + 1] = clip8 (((p[x * 3 + 1] * k) >> 8) + e);
                p[x * 3 + 2] = clip8 (((p[x * 3 + 2] * k) >> 8) + e);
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

void Compositor::render (const Project& p, const Version& v, const Bank& bank, int frame, int w, int h, const Fetch& fetch, Frame& out, bool withText)
{
    out.size (w, h);
    Now n;
    n.frame = frame;
    n.t = toSeconds (frame);
    n.kick = p.kickAt (n.t);
    const int bi = p.blockAt (n.t);
    n.intensity = bi >= 0 ? p.blocks[(size_t) bi].intensity : 0.5f;
    for (auto& f : fxAt (p, n.t))
    {
        const float x = f.amount * (f.follow == 1 ? n.kick : (f.follow == 2 ? juce::jlimit (0.0f, 1.0f, (n.intensity - 0.2f) * 1.25f) : 1.0f));
        n.amount[f.id] = juce::jmax (n.amount[f.id], x);
    }

    const auto it = std::upper_bound (v.clips.begin(), v.clips.end(), frame, [] (int f, const Clip& c) { return f < c.f0; });
    const int i = (int) (it - v.clips.begin()) - 1;
    if (i < 0 || frame >= v.clips[(size_t) i].f1) out.black();
    else
    {
        const auto& c = v.clips[(size_t) i];
        const int local = frame - c.f0;
        const bool passing = c.transitionFrames > 0 && local < c.transitionFrames && i > 0;
        const float x = passing ? (local + 0.5f) / (float) c.transitionFrames : 1.0f;
        auto whole = [&] (int k, Frame& into)
        {
            const auto& q = v.clips[(size_t) k];
            layer (q, k, false, bank, n, w, h, fetch, into);
            if (q.overlay == ovNone || q.overlayShot < 0) return;
            if (! layer (q, k, true, bank, n, w, h, fetch, over)) return;
            const int am = (int) (q.overlayAmount * 256);
            if (q.overlay == ovInset)
            {   // une petite image posee dans la grande
                const int iw = (int) (w * q.overlayAmount), ih = iw * h / w, left = chance (q.f0, 3) < 0.5f ? w / 14 : w - w / 14 - iw, top = chance (q.f0, 4) < 0.5f ? h / 10 : h - h / 5 - ih, edge = juce::jmax (1, h / 270);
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
            const bool screen = q.overlay == ovScreen;
            Crew::get().rows (h, [&] (int y0, int y1)
            {
                for (int y = y0; y < y1; ++y)
                {
                    auto* o = into.row (y);
                    const auto* s = over.row (y);
                    for (int z = 0; z < w * 3; ++z)
                    {
                        const int m = screen ? 255 - ((255 - o[z]) * (255 - s[z]) + 127) / 255 : (o[z] * s[z] + 127) / 255;
                        o[z] = (juce::uint8) ((o[z] * (256 - am) + m * am) >> 8);
                    }
                }
            });
        };
        if (passing && c.transition == trBlack)
        {
            whole (x < 0.5f ? i - 1 : i, out);
            gain (out, std::abs (x * 2 - 1));
        }
        else
        {
            whole (i, out);
            if (passing && c.transition == trFade) { whole (i - 1, a); mix (out, a, 1 - x * x * (3 - 2 * x)); }
            if (passing && c.transition == trSlide)
            {
                whole (i - 1, a);
                const int edge = (int) (w * (1 - x * x * (3 - 2 * x)));
                b = out;
                for (int y = 0; y < h; ++y)
                {
                    std::memcpy (out.row (y), a.row (y) + (w - edge) * 3, (size_t) edge * 3);
                    std::memcpy (out.row (y) + edge * 3, b.row (y), (size_t) (w - edge) * 3);
                }
            }
        }
        grade (out, n);
        if (passing && c.transition == trFlash)
        {
            const int k = (int) (230 * (1 - x));
            Crew::get().rows (h, [&] (int y0, int y1) { for (int y = y0; y < y1; ++y) { auto* o = out.row (y); for (int z = 0; z < w * 3; ++z) o[z] = clip8 (o[z] + k); } });
        }
    }
    const float tr0 = n.amount[fxTrails];
    if (tr0 > 0.02f)
    {
        if (lastFrame == frame - 1 && trail.w == w && trail.h == h) mix (out, trail, juce::jmin (0.86f, tr0 * 0.9f));
        trail = out;
    }
    else trail.w = 0;
    lastFrame = frame;
    finish (out, n);
    // debut et fin toujours propres
    const int total = p.totalFrames();
    const float edge = juce::jmin (1.0f, juce::jmin ((frame + 1) / 6.0f, (total - 1 - frame) / 25.0f));
    if (edge < 1) gain (out, juce::jmax (0.0f, edge));
    if (withText && p.showText) text (out, p, n.t);
}
}
