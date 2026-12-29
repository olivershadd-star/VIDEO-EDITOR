#include "Study.h"
#include "Bank.h"

namespace pf
{
Pack::Pack (const juce::File& f)
{
    in = std::make_unique<juce::FileInputStream> (f);
    if (! in->openedOk() || in->getTotalLength() < 24) { in.reset(); return; }
    in->setPosition (in->getTotalLength() - 16);
    const auto n = in->readInt64();
    if (n < 1 || n > 10000000 || in->getTotalLength() < 16 + (n + 1) * 8) { in.reset(); return; }
    in->setPosition (in->getTotalLength() - 16 - (n + 1) * 8);
    at.clear();
    for (juce::int64 i = 0; i <= n; ++i) at.push_back (in->readInt64());
}
bool Pack::frame (int i, Frame& f)
{
    if (in == nullptr || i < 0 || i >= count()) return false;
    const auto size = at[(size_t) i + 1] - at[(size_t) i];
    if (size <= 0 || size > 20000000) return false;
    juce::MemoryBlock data ((size_t) size);
    in->setPosition (at[(size_t) i]);
    in->read (data.getData(), (int) size);
    juce::MemoryInputStream m (data, false);
    f = Frame::from (juce::JPEGImageFormat().decodeImage (m));
    return f.w > 0;
}

//============================================================================== mouvement d'ensemble
namespace
{
struct Profile { std::vector<float> across, down; };
Profile profile (const Frame& f)
{   // sommes des contours par colonne et par ligne : elles se decalent comme l'image. Une case par pixel, pour etre precis.
    Profile p { std::vector<float> ((size_t) f.w, 0.0f), std::vector<float> ((size_t) f.h, 0.0f) };
    for (int y = 1; y < f.h - 1; ++y)
    {
        const auto *u = f.row (y - 1) + 1, *q = f.row (y) + 1, *v = f.row (y + 1) + 1;
        int down = 0;
        for (int x = 1; x < f.w - 1; ++x) { p.across[(size_t) x] += (float) (q[x * 3 + 3] - q[x * 3 - 3]); down += v[x * 3] - u[x * 3]; }
        p.down[(size_t) y] = (float) down / (float) f.w;
    }
    for (auto& v : p.across) v /= (float) f.h;
    return p;
}
float slide (const std::vector<float>& a, const std::vector<float>& b, int reach)
{
    const int n = (int) a.size();
    std::vector<float> cost;
    for (int d = -reach; d <= reach; ++d)
    {
        float s = 0; int c = 0;
        for (int i = juce::jmax (2, 2 - d); i < juce::jmin (n - 2, n - 2 - d); ++i, ++c) s += std::abs (b[(size_t) (i + d)] - a[(size_t) i]);
        cost.push_back (s / (float) juce::jmax (1, c));
    }
    int best = (int) (std::min_element (cost.begin(), cost.end()) - cost.begin());
    const float still = cost[(size_t) reach], low = cost[(size_t) best];
    // un motif qui se repete (grille, briques, store) donne plusieurs reponses presque aussi bonnes : la plus petite est la vraie
    for (int d = 0; d <= reach; ++d)
    {
        int found = -1;
        for (int i : { reach - d, reach + d })
        {
            const float c = cost[(size_t) i];
            if (c > low + (still - low) * .3f || (i > 0 && cost[(size_t) i - 1] < c) || (i < 2 * reach && cost[(size_t) i + 1] < c)) continue;
            if (found < 0 || c < cost[(size_t) found]) found = i;
        }
        if (found >= 0) { best = found; break; }
    }
    if (cost[(size_t) best] > still * .82f) return 0;           // pas de deplacement clair
    float sub = 0;
    if (best > 0 && best < 2 * reach)
    {
        const float l = cost[(size_t) best - 1], c = cost[(size_t) best], r = cost[(size_t) best + 1], d = l - 2 * c + r;
        if (d > 1.0e-6f) sub = juce::jlimit (-.5f, .5f, .5f * (l - r) / d);
    }
    return (float) (best - reach) + sub;
}
juce::Point<float> between (const Profile& a, const Profile& b) { const auto w = (float) a.across.size(); return { slide (a.across, b.across, (int) (w * .11f)) / w, slide (a.down, b.down, (int) (w * .08f)) / w }; }
}
juce::Point<float> globalMove (const Frame& a, const Frame& b) { return between (profile (a), profile (b)); }

void studyColours (const Frame& f, Shot& s)
{
    int histogram[256] {};
    double m[3] {}, d[3] {};
    int n = 0;
    for (int y = 1; y < f.h; y += 3)
    {
        const auto* p = f.row (y);
        for (int x = 1; x < f.w; x += 3, ++n)
        {
            const auto* q = p + x * 3;
            const int l = juce::jmin (255, (q[0] * 29 + q[1] * 150 + q[2] * 77) >> 8);
            const double v[3] { l / 255.0, (q[0] - l) / 255.0, (q[2] - l) / 255.0 };
            ++histogram[l];
            for (int c = 0; c < 3; ++c) { m[c] += v[c]; d[c] += v[c] * v[c]; }
        }
    }
    if (n == 0) return;
    for (int c = 0; c < 3; ++c) { m[c] /= n; s.mean[c] = (float) m[c]; s.dev[c] = (float) std::sqrt (juce::jmax (0.0, d[c] / n - m[c] * m[c])); }
    int lo = 0, hi = 255;
    for (int c = 0; lo < 254 && (c += histogram[lo]) < n / 100; ++lo) {}
    for (int c = 0; hi > 1 && (c += histogram[hi]) < n / 100; --hi) {}
    s.low = (float) lo / 255; s.high = (float) juce::jmax (hi, lo + 1) / 255;
}

void studyShot (Pack& pack, Ai& ai, Shot& s)
{
    Frame f;
    if (! pack.frame (s.photo ? 0 : s.middle(), f)) { s.studied = true; return; }
    studyColours (f, s);
    s.aspect = (float) f.w / (float) juce::jmax (1, f.h);

    // le sujet : d'abord les visages, sinon ce qui ressort de l'image
    std::vector<Ai::Face> faces;
    for (float t : s.photo ? std::vector<float> { 0 } : std::vector<float> { .5f, .2f, .8f })
    {
        Frame g;
        if (! s.photo && t != .5f) { if (! pack.frame (s.start + (int) ((float) s.length * t), g)) continue; }
        const auto& q = g.w > 0 ? g : f;
        faces = ai.faces (q.px.data(), q.w, q.h, q.w * 3);
        faces.erase (std::remove_if (faces.begin(), faces.end(), [] (auto& z) { return z.w * z.h < .0012f; }), faces.end());
        if (! faces.empty()) break;
    }
    s.faces = ! faces.empty();
    if (s.faces)
    {
        float x0 = 1, y0 = 1, x1 = 0, y1 = 0, top = 0;
        for (auto& z : faces) top = juce::jmax (top, z.w * z.h);
        for (auto& z : faces)
            if (z.w * z.h > top * .25f) { x0 = juce::jmin (x0, z.x - z.w / 2); x1 = juce::jmax (x1, z.x + z.w / 2); y0 = juce::jmin (y0, z.y - z.h / 2); y1 = juce::jmax (y1, z.y + z.h / 2); }
        s.focusX = juce::jlimit (-1.0f, 1.0f, x0 + x1 - 1); s.focusY = juce::jlimit (-1.0f, 1.0f, y0 + y1 - 1); s.focusW = juce::jlimit (0.0f, 1.0f, x1 - x0); s.focusH = juce::jlimit (0.0f, 1.0f, y1 - y0);
    }
    else if (std::vector<juce::uint8> m; ai.mask (f.px.data(), f.w, f.h, f.w * 3, m))
    {
        double n = 0, x = 0, y = 0, xx = 0, yy = 0;
        for (int j = 0; j < Ai::maskH; ++j)
            for (int i = 0; i < Ai::maskW; ++i)
            {
                const double k = m[(size_t) (j * Ai::maskW + i)] > 110 ? 1 : 0, u = (i + .5) / Ai::maskW, v = (j + .5) / Ai::maskH;
                n += k; x += k * u; y += k * v; xx += k * u * u; yy += k * v * v;
            }
        const double part = n / (Ai::maskW * Ai::maskH);
        if (part > .01 && part < .75)
        {
            x /= n; y /= n;
            s.focusX = (float) (x * 2 - 1); s.focusY = (float) (y * 2 - 1);
            s.focusW = (float) juce::jmin (1.0, 3.4 * std::sqrt (juce::jmax (0.0, xx / n - x * x))); s.focusH = (float) juce::jmin (1.0, 3.4 * std::sqrt (juce::jmax (0.0, yy / n - y * y)));
        }
    }
    s.studied = true;
    if (s.photo || s.length < 6) return;

    // seize petits moments de trois images : sens, tremblement, action
    const int n = juce::jlimit (2, 16, s.length / 6);
    std::vector<float> action;
    std::vector<int> when;
    float dx = 0, dy = 0, jitter = 0;
    for (int i = 0; i < n; ++i)
    {
        const int q = s.start + juce::jlimit (0, s.length - 3, (int) ((i + .5f) * (float) s.length / (float) n) - 1);
        Frame a, b, c;
        if (! pack.frame (q, a) || ! pack.frame (q + 1, b) || ! pack.frame (q + 2, c)) continue;
        const auto pa = profile (a), pb = profile (b), pc = profile (c);
        const auto u = between (pa, pb), v = between (pb, pc);
        dx += u.x + v.x; dy += u.y + v.y;
        jitter += std::abs (v.x - u.x) + std::abs (v.y - u.y);
        // l'action : ce qui change dans l'image, et la nettete
        float change = 0, sharp = 0; int k = 0;
        for (int y = 4; y < a.h - 4; y += 9)
            for (int x = 4; x < a.w - 4; x += 9, ++k)
            {
                const auto *p = a.row (y) + x * 3, *z = c.row (y) + x * 3;
                change += (float) std::abs (p[1] - z[1]);
                sharp += (float) std::abs (2 * p[1] - p[-2] - p[4]);
            }
        action.push_back ((change + sharp * .25f) / (float) juce::jmax (1, k));
        when.push_back (q - s.start);
    }
    if (action.empty()) return;
    const auto count = (float) action.size();
    s.dirX = dx / (2 * count); s.dirY = dy / (2 * count); s.shake = jitter / count;
    size_t best = 0;
    float top = -1;
    for (size_t i = 0; i < action.size(); ++i)
    {   // lisse : on cherche un moment, pas une image isolee
        const float v = action[i] + .6f * (i > 0 ? action[i - 1] : action[i]) + .6f * (i + 1 < action.size() ? action[i + 1] : action[i]);
        if (v > top) { top = v; best = i; }
    }
    s.best = when[best];
}

//============================================================================== detourage
Cutter::~Cutter()
{
    { std::lock_guard<std::mutex> l (m); stop = true; }
    go.notify_all();
    if (worker.joinable()) worker.join();
}
// Quel detourage pour ce plan : une personne se suit d'image en image, le reste passe par le detourage fin s'il est disponible
Cutter::Kind Cutter::kindOf (const Shot& s) const
{
    if (! s.photo && s.faces && ! nobody.count (s.id) && bank.ai.has (Ai::nPeople)) return people;
    if (bank.ai.has (Ai::nFine)) return fine;
    if (s.faces && ! nobody.count (s.id) && bank.ai.has (Ai::nPeople)) return people;
    return light;
}
std::shared_ptr<Frame> Cutter::work (Kind kind, int video, int shot, double index, const Frame& f, bool big)
{
    auto r = std::make_shared<Frame>();
    std::vector<juce::uint8> v;
    int w = Ai::maskW, h = Ai::maskH;
    bool ok = false;
    if (kind == people)
    {
        std::lock_guard<std::mutex> l (working);
        Trail* t = nullptr;
        for (auto& x : trails) if (x.video == video && std::abs (x.index - index) <= 6 && (t == nullptr || std::abs (x.index - index) < std::abs (t->index - index))) t = &x;
        if (t == nullptr)
        {
            if (trails.size() >= 4) trails.erase (std::min_element (trails.begin(), trails.end(), [] (auto& a, auto& b) { return a.used < b.used; }));
            trails.emplace_back();
            t = &trails.back();
            t->video = video;
        }
        t->index = index; t->used = ++turn;
        ok = bank.ai.people (f.px.data(), f.w, f.h, f.w * 3, big, t->memory, v, w, h);
        double part = 0;
        for (size_t i = 0; i < v.size(); i += 7) part += v[i] > 127;
        if (! ok || part * 7 < (double) v.size() * .008)
        {   // un visage, mais pas de personne a detourer (affiche, dessin) : l'autre detourage prend le plan entier
            { std::lock_guard<std::mutex> q (m); nobody.insert (shot); }
            kind = bank.ai.has (Ai::nFine) ? fine : light;
            ok = false;
        }
    }
    if (! ok && kind == fine) ok = bank.ai.subject (f.px.data(), f.w, f.h, f.w * 3, big, v, w, h);
    if (! ok) { w = Ai::maskW; h = Ai::maskH; ok = bank.ai.mask (f.px.data(), f.w, f.h, f.w * 3, v); }
    if (! ok) return r;
    r->size (w, h);
    for (size_t i = 0; i < v.size(); ++i) r->px[i * 3] = r->px[i * 3 + 1] = r->px[i * 3 + 2] = v[i];
    return r;
}
std::shared_ptr<Frame> Cutter::get (const Shot& s, int key, bool whole, const Frame* full)
{
    const Key k { s.video, s.photo ? (whole ? 1 : 0) : key };
    Kind kind;
    {
        std::lock_guard<std::mutex> l (m);
        kind = kindOf (s);
        const auto f = ready.find (k);
        if (f != ready.end()) return f->second;
        for (auto& q : queue) if (q.key == k) return nullptr;
    }
    if (! bank.ai.cuts() && kind == light) return nullptr;
    auto keep = [this] (const Key& q, std::shared_ptr<Frame> f, size_t most)       // m deja pris
    {
        ready[q] = std::move (f);
        order.push_back (q);
        while (order.size() > most) { ready.erase (order.front()); order.erase (order.begin()); }
    };
    if (full != nullptr)
    {
        auto r = work (kind, s.video, s.id, key / 64.0, *full, true);
        std::lock_guard<std::mutex> l (m);
        keep (k, r, 24);
        return r;
    }
    auto source = std::make_shared<Frame>();
    if (! bank.frame (s.video, s.photo ? 0 : key, *source)) return nullptr;
    if (s.photo) photoCanvas (*source, proxyW, proxyH, whole);
    if (wait)
    {
        auto r = work (kind, s.video, s.id, key, *source, false);
        std::lock_guard<std::mutex> l (m);
        keep (k, r, 400);
        return r;
    }
    std::lock_guard<std::mutex> l (m);
    queue.push_back ({ k, source, kind, s.id });
    if (queue.size() > 6) queue.erase (queue.begin());       // on ne court pas apres les images deja passees
    if (! worker.joinable())
        worker = std::thread ([this, keep]
        {
            for (;;)
            {
                Job job;
                {
                    std::unique_lock<std::mutex> u (m);
                    go.wait (u, [this] { return stop || ! queue.empty(); });
                    if (stop) return;
                    job = queue.back();
                }
                auto r = work (job.kind, job.key.first, job.shot, job.key.second, *job.image, false);
                std::lock_guard<std::mutex> u (m);
                queue.erase (std::remove_if (queue.begin(), queue.end(), [&] (auto& q) { return q.key == job.key; }), queue.end());
                keep (job.key, r, 400);
                ++arrivals;
            }
        });
    go.notify_one();
    return nullptr;
}
std::shared_ptr<const Frame> Cutter::mask (const Shot& s, double index, bool whole, const Frame* full)
{
    constexpr int step = 3;
    if (s.photo) { auto r = get (s, 0, whole); return r && r->w > 0 ? r : nullptr; }
    Kind kind;
    { std::lock_guard<std::mutex> l (m); kind = kindOf (s); }
    if (full != nullptr && full->w > proxyW && kind != light)
    {   // rendu : chaque image a son propre masque, pris sur l'image en pleine taille
        auto r = get (s, (int) std::lround (index * 64), whole, full);
        return r && r->w > 0 ? r : nullptr;
    }
    const int last = s.start + s.length - 1, a = juce::jmin (last, s.start + ((int) index - s.start) / step * step), b = juce::jmin (last, a + step);
    auto u = get (s, a, whole), v = get (s, b, whole);
    if (u == nullptr) u = v;
    if (u == nullptr)
    {   // en lecture, mieux vaut un detourage un peu en retard que pas de detourage
        std::lock_guard<std::mutex> l (m);
        for (int d = step; d <= 24 && u == nullptr; d += step) if (const auto f = ready.find ({ s.video, a - d }); f != ready.end()) u = f->second;
    }
    if (u == nullptr || u->w <= 0) return nullptr;
    if (v == nullptr || v->w != u->w || b == a) return u;
    const float t = (float) (index - a) / (float) (b - a);
    auto r = std::make_shared<Frame> (*u);
    for (size_t i = 0; i < r->px.size(); ++i) r->px[i] = (juce::uint8) ((float) u->px[i] * (1 - t) + (float) v->px[i] * t);
    return r;
}
}
