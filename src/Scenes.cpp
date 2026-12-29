#include "Scenes.h"
#include "Bank.h"

namespace pf
{
Trace traceOf (const Frame& f, std::vector<float>& last)
{
    constexpr int sw = 48, sh = 27, cell = 10;
    Trace m;
    std::vector<float> small (sw * sh * 3);
    if (f.w < proxyW || f.h < proxyH) return m;
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x)
        {
            int s[3] { 0, 0, 0 };
            for (int j = 0; j < cell; j += 2)
            {
                const auto* q = f.row (y * cell + j) + x * cell * 3;
                for (int i = 0; i < cell; i += 2, q += 6) { s[0] += q[0]; s[1] += q[1]; s[2] += q[2]; }
            }
            for (int c = 0; c < 3; ++c) small[(size_t) ((y * sw + x) * 3 + c)] = s[c] / (25.0f * 255.0f);
            m.light += (s[0] * .114f + s[1] * .587f + s[2] * .299f) / (25.0f * 255.0f);
            m.warm += (s[2] - s[0]) / (25.0f * 255.0f);
        }
    m.light /= sw * sh; m.warm /= sw * sh;
    if (last.size() == small.size())
    {
        for (size_t i = 0; i < small.size(); ++i) m.diff += std::abs (small[i] - last[i]);
        m.diff /= (float) small.size();
    }
    for (int y = 0; y < Trace::gh; ++y)
        for (int x = 0; x < Trace::gw; ++x)
            for (int c = 0; c < 3; ++c)
            {
                float t = 0; int n = 0;
                for (int v = y * sh / Trace::gh; v < (y + 1) * sh / Trace::gh; ++v)
                    for (int u = x * sw / Trace::gw; u < (x + 1) * sw / Trace::gw; ++u, ++n) t += small[(size_t) ((v * sw + u) * 3 + c)];
                m.sig[(y * Trace::gw + x) * 3 + c] = (juce::uint8) juce::jlimit (0, 255, (int) std::lround (t / (float) n * 255));
            }
    last = std::move (small);
    double lap = 0;
    int cnt = 0;
    for (int y = 20; y < proxyH - 20; y += 3)
    {
        const auto *u = f.row (y - 1) + 1, *c = f.row (y) + 1, *w = f.row (y + 1) + 1;
        for (int x = 20; x < proxyW - 20; x += 3, ++cnt)
        {
            const int l = 4 * c[x * 3] - c[x * 3 - 3] - c[x * 3 + 3] - u[x * 3] - w[x * 3];
            lap += l * l;
        }
    }
    m.sharp = (float) std::sqrt (lap / juce::jmax (1, cnt));
    return m;
}

//------------------------------------------------------------------------------ deuxieme avis
void CutEye::push (const Frame& f)
{
    if (! on || f.w < proxyW || f.h < proxyH) { on = false; return; }
    auto t = std::make_shared<Tiny>();
    t->rgb.assign (48 * 27 * 3, 0);
    t->colours.assign (512, 0);
    for (int y = 0; y < 27; ++y)
        for (int x = 0; x < 48; ++x)
        {
            int s[3] {};
            for (int j = 0; j < 10; ++j) { const auto* q = f.row (y * 10 + j) + x * 30; for (int i = 0; i < 10; ++i, q += 3) { s[0] += q[2]; s[1] += q[1]; s[2] += q[0]; } }
            int bin = 0;
            for (int c = 0; c < 3; ++c) { const int v = (s[c] + 50) / 100; t->rgb[(size_t) (c * 48 * 27 + y * 48 + x)] = (float) v / 255.0f; bin = bin << 3 | v >> 5; }
            ++t->colours[(size_t) bin];
        }
    double n = 0;
    for (float v : t->colours) n += v * v;
    for (float& v : t->colours) v = (float) (v / std::sqrt (n));
    if (seen++ == 0) window.assign (25, t);
    add (t);
}
void CutEye::add (std::shared_ptr<Tiny> t)
{
    constexpr int n = Ai::cutWindow, wide = Ai::cutAround;
    window.push_back (std::move (t));
    if ((int) window.size() < n) return;
    std::vector<float> pictures ((size_t) (3 * n * 48 * 27)), colours ((size_t) (n * wide), 0.0f), out;
    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < 3; ++c) std::copy_n (window[(size_t) i]->rgb.begin() + c * 48 * 27, 48 * 27, pictures.begin() + (c * n + i) * 48 * 27);
        for (int k = juce::jmax (0, i - 50); k <= juce::jmin (n - 1, i + 50); ++k)
        {
            const auto *a = window[(size_t) i]->colours.data(), *b = window[(size_t) k]->colours.data();
            float s = 0;
            for (int z = 0; z < 512; ++z) s += a[z] * b[z];
            colours[(size_t) (i * wide + k - i + 50)] = s;
        }
    }
    if (! ai.cutsIn (pictures, colours, out)) { on = false; return; }
    said.insert (said.end(), out.begin() + 25, out.begin() + 75);
    window.erase (window.begin(), window.begin() + 50);
}
void CutEye::finish (Traces& t)
{
    while (on && seen > 0 && (int) said.size() < seen) { const auto last = window.back(); add (last); }
    if (on && seen > 0 && said.size() >= t.size()) for (size_t i = 0; i < t.size(); ++i) t[i].cut = said[i];
}

//------------------------------------------------------------------------------ fichier
static constexpr juce::int64 traceMagic = 0x3143525446504B31LL;
juce::File traceFile (const juce::File& bank, int video) { return bank.getChildFile ("Images").getChildFile (juce::String (video) + ".pfm"); }
bool saveTraces (const juce::File& f, const Traces& t)
{
    juce::TemporaryFile temp (f);
    {
        juce::FileOutputStream o (temp.getFile(), 1 << 18);
        if (! o.openedOk()) return false;
        o.writeInt64 (traceMagic);
        o.writeInt ((int) t.size());
        for (auto& x : t) { o.writeFloat (x.diff); o.writeFloat (x.light); o.writeFloat (x.sharp); o.writeFloat (x.warm); if (! o.write (x.sig, sizeof (x.sig))) return false; }
    }
    if (! t.empty() && t[0].cut >= 0)
    {   // le deuxieme avis a son propre fichier : la 0.2.3 sait toujours lire le premier
        juce::MemoryBlock b;
        for (auto& x : t) { const auto v = (juce::uint8) juce::jlimit (0, 255, (int) std::lround (x.cut * 255)); b.append (&v, 1); }
        f.withFileExtension ("pfc").replaceWithData (b.getData(), b.getSize());
    }
    return temp.overwriteTargetFileWithTemporary();
}
Traces loadTraces (const juce::File& f)
{
    Traces t;
    juce::MemoryBlock b;
    if (! f.existsAsFile() || ! f.loadFileAsData (b)) return t;
    juce::MemoryInputStream in (b, false);
    if (in.readInt64() != traceMagic) return t;
    const int n = in.readInt();
    if (n < 1 || in.getNumBytesRemaining() != (juce::int64) n * (16 + Trace::cells)) return t;
    t.resize ((size_t) n);
    for (auto& x : t) { x.diff = in.readFloat(); x.light = in.readFloat(); x.sharp = in.readFloat(); x.warm = in.readFloat(); in.read (x.sig, sizeof (x.sig)); }
    juce::MemoryBlock c;
    if (const auto second = f.withFileExtension ("pfc"); second.existsAsFile() && second.loadFileAsData (c) && c.getSize() == t.size())
        for (size_t i = 0; i < t.size(); ++i) t[i].cut = (float) (juce::uint8) c[i] / 255.0f;
    return t;
}

//============================================================================== ou couper
static float gapOf (const Trace& a, const Trace& b)
{
    int s = 0;
    for (int i = 0; i < Trace::cells; ++i) s += std::abs ((int) a.sig[i] - (int) b.sig[i]);
    return (float) s / (Trace::cells * 255.0f);
}
static float offMiddle (const Trace& a, const Trace& m, const Trace& b)      // un fondu passe par la moyenne des deux images
{
    int s = 0;
    for (int i = 0; i < Trace::cells; ++i) s += std::abs (2 * (int) m.sig[i] - (int) a.sig[i] - (int) b.sig[i]);
    return (float) s / (2 * Trace::cells * 255.0f);
}

std::vector<Scene> findScenes (const Traces& t, float sense)
{
    const int n = (int) t.size();
    const float hard = std::pow (2.0f, (0.5f - juce::jlimit (0.0f, 1.0f, sense)) * 2.4f);      // plus grand = plus difficile a couper
    // une coupure enleve quelques images : a = derniere avant, b = premiere apres
    struct Gap { int a, b; bool soft; };
    std::vector<Gap> gaps;
    auto at = [&] (int i) -> const Trace& { return t[(size_t) juce::jlimit (0, n - 1, i)]; };
    const bool second = n > 0 && t[0].cut >= 0;                 // le deuxieme avis est la
    auto said = [&] (int a, int b) { float v = 0; for (int i = a; i <= b; ++i) v = juce::jmax (v, at (i).cut); return v; };

    // 1. passages au noir
    std::vector<bool> black ((size_t) n, false);
    for (int i = 0; i < n;)
    {
        if (at (i).light >= 0.018f) { ++i; continue; }
        int a = i, b = i;
        while (a > 0 && ! black[(size_t) a - 1] && at (a - 1).light < 0.03f) --a;
        while (b + 1 < n && at (b + 1).light < 0.03f) ++b;
        if (b - a >= 2) for (int k = a; k <= b; ++k) black[(size_t) k] = true;
        i = b + 1;
    }
    for (int i = 0; i < n;)
    {
        if (! black[(size_t) i]) { ++i; continue; }
        int b = i;
        while (b + 1 < n && black[(size_t) b + 1]) ++b;
        // le fondu autour du noir ne sert a rien : on l'enleve aussi
        int a = i, z = b;
        while (a > 0 && i - a < 40 && at (a - 1).light < at (a - 16).light * 0.65f && at (a - 1).light <= at (a - 2).light + 0.004f) --a;
        while (z + 1 < n && z - b < 40 && at (z + 1).light < at (z + 16).light * 0.65f && at (z + 1).light <= at (z + 2).light + 0.004f) ++z;
        if (b - i >= 25) { gaps.push_back ({ a - 1, i, false }); gaps.push_back ({ b, z + 1, false }); }      // un long noir reste une scene a part, ecartee
        else gaps.push_back ({ a - 1, z + 1, false });
        i = z + 1 > b ? z + 1 : b + 1;
    }
    auto inGap = [&] (int a, int b) { return std::any_of (gaps.begin(), gaps.end(), [&] (auto& g) { return a < g.b && b > g.a; }); };

    // 2. coupes franches : un saut nettement plus fort que le mouvement autour de lui
    std::vector<int> cuts;
    int skip = 0;
    for (int i = 1; i < n; ++i)
    {
        const float x = at (i).diff;
        if (i < skip || x <= 0.055f * hard) continue;
        float around = 0;
        int c = 0;
        for (int k = -3; k <= 3; ++k) if (k != 0 && i + k > 0 && i + k < n) { around += at (i + k).diff; ++c; }
        around /= (float) juce::jmax (1, c);
        // un flash : la lumiere saute, puis la meme image revient
        bool flash = false;
        if (std::abs (at (i).light - at (i - 1).light) > 0.06f)
            for (int k = 1; k <= 8 && ! flash && i + k < n; ++k)
                if (gapOf (at (i - 1), at (i + k)) < 0.3f * gapOf (at (i - 1), at (i))) { flash = true; skip = i + k + 1; }
        if (flash) continue;
        if (x > around * 2.8f + 0.02f * hard && (cuts.empty() || i - cuts.back() >= 4) && ! inGap (i - 1, i))
        {
            if (second && x < 0.2f * hard && said (i - 4, i + 3) < 0.003f) continue;       // un mouvement brusque : le deuxieme avis n'y voit rien du tout
            cuts.push_back (i);
        }
    }

    // 3. fondus : l'image glisse d'une scene a l'autre, avec du calme avant et apres
    struct Fade { int a, b; float score; bool sure; };
    std::vector<Fade> fades;
    for (int h : { 6, 10, 16, 25 })
        for (int i = h; i + h < n; ++i)
        {
            const int a = i - h, b = i + h;
            const float d = gapOf (at (a), at (b));
            if (d < 0.07f * hard) continue;
            const float off = offMiddle (at (a), at (i), at (b)) / d;
            if (off > 0.24f) continue;
            const float early = offMiddle (at (a), at (i - h / 2), at (i)) / d, late = offMiddle (at (i), at (i + h / 2), at (b)) / d;
            const float before = gapOf (at (a - h), at (a)), after = gapOf (at (b), at (b + h)), calm = juce::jmax (before, after) / d;
            if (early > 0.2f || late > 0.2f || calm > 0.42f) continue;
            // un mouvement de camera deplace l'image ; un fondu la remplace. Aucune image du passage ne doit faire un saut
            float jump = 0;
            for (int k = a + 1; k <= b; ++k) jump = juce::jmax (jump, at (k).diff);
            if (jump > d * 0.45f) continue;
            const bool sure = off < 0.17f && calm < 0.3f;
            if (! sure && sense < 0.65f && ! (second && said (a, b) > 0.3f)) continue;                 // un doute ne coupe que si on demande beaucoup de coupes
            fades.push_back ({ a, b, d * (1 - off) * (1 - calm), sure });
        }
    std::sort (fades.begin(), fades.end(), [] (auto& x, auto& y) { return x.score > y.score; });
    std::vector<Gap> soft;
    for (auto& f : fades)
    {
        // le debut et la fin reels du fondu
        const float d = gapOf (at (f.a), at (f.b));
        int a = f.a, b = f.b;
        while (a < f.b - 1 && gapOf (at (f.a), at (a + 1)) < d * 0.1f) ++a;
        while (b > a + 1 && gapOf (at (f.b), at (b - 1)) < d * 0.1f) --b;
        const auto near = [&] (int p, int q) { return a - 8 < q && b + 8 > p; };
        if (std::any_of (soft.begin(), soft.end(), [&] (auto& g) { return near (g.a, g.b); }) || std::any_of (gaps.begin(), gaps.end(), [&] (auto& g) { return near (g.a, g.b); }) || std::any_of (cuts.begin(), cuts.end(), [&] (int c) { return near (c - 1, c); })) continue;
        if (! f.sure) { b = (a + b) / 2; a = b - 1; }        // pas certain : on coupe au milieu, sans rien jeter
        soft.push_back ({ a, b, true });
    }
    if (second)
    {   // ce que le deuxieme avis est seul a voir : deux decors aux memes couleurs, un passage maquille par un effet
        const float level = juce::jlimit (0.3f, 0.85f, 0.5f * std::sqrt (hard));
        for (int i = 0; i < n; ++i)
        {
            if (at (i).cut < level) continue;
            int b = i;
            while (b + 1 < n && at (b + 1).cut >= level) ++b;
            const int a = i;
            i = b;
            if (b + 10 >= n) break;
            if (a < 9) continue;
            const auto near = [&] (int p, int q) { return a - 14 < q && b + 15 > p; };       // il ne coupe pas pres d'une coupe deja trouvee
            if (std::any_of (soft.begin(), soft.end(), [&] (auto& g) { return near (g.a, g.b); }) || std::any_of (gaps.begin(), gaps.end(), [&] (auto& g) { return near (g.a, g.b); }) || std::any_of (cuts.begin(), cuts.end(), [&] (int c) { return near (c - 1, c); })) continue;
            float same = 1;
            for (int k : { 2, 5, 9 }) for (int q : { 3, 6, 10 }) same = juce::jmin (same, gapOf (at (a - k), at (b + q)));
            if (same < 0.022f) continue;                                // la meme image avant et apres : un flash
            if (b - a <= 2) { int c = b + 1; float top = -1; for (int k = a; k <= b + 2; ++k) if (at (k).diff > top) { top = at (k).diff; c = k; } cuts.push_back (juce::jmax (1, c)); }
            else soft.push_back ({ a, b + 1, true });
        }
    }
    for (auto& g : soft) gaps.push_back (g);
    for (int c : cuts) gaps.push_back ({ c - 2, c + 1, false });       // une image de marge de chaque cote
    std::sort (gaps.begin(), gaps.end(), [] (auto& x, auto& y) { return x.a < y.a; });

    // 4. les scenes, et les tres longues coupees la ou l'image change le plus
    std::vector<Scene> scenes;
    const int longest = (int) (10 * fps * std::pow (hard, 0.6f));
    auto add = [&] (int s0, int s1)
    {
        while (s1 - s0 > longest)
        {
            const int from = s0 + longest * 4 / 10, to = juce::jmin (s0 + longest, s1 - longest * 3 / 10);
            int best = (from + to) / 2;
            float top = -1;
            for (int i = from; i <= to; ++i) { const float v = gapOf (at (i - 10), at (i + 10)); if (v > top * 1.02f) { top = v; best = i; } }
            scenes.push_back ({ s0, best - s0 });
            s0 = best;
        }
        if (s1 - s0 >= 8) scenes.push_back ({ s0, s1 - s0 });          // moins d'un tiers de seconde : inutilisable
    };
    int from = 0;
    for (auto& g : gaps)
    {
        if (g.a + 1 > from) add (from, juce::jmin (n, g.a + 1));
        from = juce::jmax (from, g.b);
    }
    if (from < n) add (from, n);
    return scenes;
}

void measureShot (const Traces& t, Shot& s)
{
    const int a = juce::jlimit (0, juce::jmax (0, (int) t.size() - 1), s.start), b = juce::jmin ((int) t.size(), s.start + s.length);
    if (b <= a) return;
    std::vector<float> sharp;
    float diff = 0;
    s.light = s.warmth = 0;
    for (int q = a; q < b; ++q)
    {
        const auto& m = t[(size_t) q];
        s.light += m.light; s.warmth += m.warm;
        sharp.push_back (m.sharp);
        if (q > a) diff += m.diff;
    }
    s.light /= (float) (b - a); s.warmth /= (float) (b - a);
    diff /= (float) juce::jmax (1, b - a - 1);
    s.motion = juce::jlimit (0.0f, 1.0f, std::sqrt (diff / 0.06f));
    std::nth_element (sharp.begin(), sharp.begin() + (long) sharp.size() / 2, sharp.end());
    const float sh0 = sharp[sharp.size() / 2];
    s.sharp = juce::jlimit (0.0f, 1.0f, std::sqrt (sh0 / 40.0f));
    if (s.light < 0.025f) { s.status = Status::rejected; s.reason = "image noire"; }
    else if (sh0 < 0.9f && s.light < 0.97f && diff < 0.0006f) { s.status = Status::rejected; s.reason = tr ("image unie"); }
    else if (sh0 < 1.6f) { s.status = Status::verify; s.reason = tr ("très flou"); }
}

void lookAt (Pack& pack, Ai& ai, Shot& s)
{
    if (ai.ready())
    {
        Embedding sum;
        for (float t : { 0.2f, 0.5f, 0.8f })
        {
            Frame g;
            if (! pack.frame (juce::jlimit (0, juce::jmax (0, pack.count() - 1), s.start + (int) (s.length * t)), g)) continue;
            const auto e = ai.image (g.px.data(), g.w, g.h, g.w * 3);
            if (sum.empty()) sum = e;
            else for (size_t k = 0; k < juce::jmin (sum.size(), e.size()); ++k) sum[k] += e[k];
        }
        normalise (sum);
        s.meaning = std::move (sum);
    }
    studyShot (pack, ai, s);
}

//============================================================================== en arriere-plan
SceneWorker::SceneWorker (Bank& b) : juce::Thread ("scenes"), bank (b) {}
SceneWorker::~SceneWorker() { *alive = false; abandon = true; stopThread (30000); }
void SceneWorker::cancel() { const juce::ScopedLock sl (lock); for (auto& j : queue) if (j.cut) --cuts; now.total -= (int) queue.size(); queue.clear(); abandon = true; }
void SceneWorker::push (std::vector<Job> jobs)
{
    if (jobs.empty()) return;
    {
        const juce::ScopedLock sl (lock);
        if (! working) now = {};
        for (auto& j : jobs) { ++now.total; if (j.cut) ++cuts; queue.push_back (std::move (j)); }
        abandon = false;
        if (working) return;
        working = true;
    }
    waitForThreadToExit (5000);
    startThread (juce::Thread::Priority::low);
}
void SceneWorker::recut (const std::vector<int>& videos, float sense)
{
    std::vector<Job> jobs;
    for (int id : videos)
        if (const auto* v = bank.video (id); v && ! v->photo)
        {
            Job j;
            j.video = id; j.sense = sense; j.name = v->name; j.cut = true;
            for (int s : bank.scenes (id)) j.shots.push_back (*bank.shot (s));
            jobs.push_back (std::move (j));
        }
    push (std::move (jobs));
}
void SceneWorker::look (const std::vector<Shot>& shots)
{
    if (shots.empty()) return;
    Job j;
    j.video = shots.front().video; j.shots = shots;
    if (const auto* v = bank.video (j.video)) j.name = v->name;
    push ({ j });
}
void SceneWorker::run()
{
    const auto folder = bank.folder();
    for (;;)
    {
        Job j;
        {
            const juce::ScopedLock sl (lock);
            if (queue.empty() || threadShouldExit()) { working = false; break; }
            j = std::move (queue.front());
            queue.erase (queue.begin());
            now.name = j.name; now.progress = 0;
            abandon = false;
        }
        auto step = [&] (float p) { const juce::ScopedLock sl (lock); now.progress = p; return ! abandon && ! threadShouldExit(); };
        Pack pack (Bank::pack (folder, j.video));
        bool go = true;
        if (j.cut && pack.count() > 0)
        {
            auto t = loadTraces (traceFile (folder, j.video));
            CutEye eye (bank.ai);
            if ((int) t.size() != pack.count() || (eye.active() && t[0].cut < 0))
            {   // video importee avant la 0.2.3, ou sans deuxieme avis : on mesure ses images allegees, une seule fois
                t.clear();
                std::vector<float> last;
                Frame f;
                for (int i = 0; i < pack.count() && go; ++i)
                {
                    if (pack.frame (i, f)) t.push_back (traceOf (f, last)); else t.push_back (t.empty() ? Trace() : t.back());
                    if (eye.active()) eye.push (f);
                    if (i % 50 == 0) go = step (0.6f * (float) i / (float) pack.count());
                }
                if (go) { eye.finish (t); saveTraces (traceFile (folder, j.video), t); }
            }
            std::vector<Shot> fresh;
            std::vector<Scene> scenes;
            if (go)
            {
                scenes = findScenes (t, j.sense);
                for (auto& q : scenes)
                {
                    if (std::any_of (j.shots.begin(), j.shots.end(), [&] (auto& s) { return s.start == q.start && s.length == q.length; })) continue;
                    Shot s;
                    s.video = j.video; s.start = q.start; s.length = q.length;
                    measureShot (t, s);
                    fresh.push_back (std::move (s));
                }
                for (size_t i = 0; i < fresh.size() && go; ++i) { if (fresh[i].status != Status::rejected) lookAt (pack, bank.ai, fresh[i]); go = step (0.6f + 0.4f * (float) (i + 1) / (float) fresh.size()); }
            }
            if (go)
                juce::MessageManager::callAsync ([this, flag = alive, video = j.video, sense = j.sense, name = j.name, scenes, fresh]
                {
                    if (! *flag || bank.video (video) == nullptr) return;
                    // on compare a ce qui est dans la banque maintenant : rien ne doit rester en double
                    std::vector<int> gone;
                    for (int id : bank.scenes (video)) if (const auto* s = bank.shot (id); std::none_of (scenes.begin(), scenes.end(), [&] (auto& q) { return q.start == s->start && q.length == s->length; })) gone.push_back (id);
                    for (auto& v : bank.videos) if (v.id == video) v.sense = sense;
                    if (! gone.empty() || ! fresh.empty()) bank.replaceScenes (video, gone, fresh);
                    else bank.changed();
                    if (onMessage) onMessage (name + " : " + juce::String ((int) bank.scenes (video).size()) + tr (" scènes"));
                });
        }
        else if (! j.cut)
        {
            for (size_t i = 0; i < j.shots.size() && go; ++i) { lookAt (pack, bank.ai, j.shots[i]); go = step ((float) (i + 1) / (float) j.shots.size()); }
            if (go) juce::MessageManager::callAsync ([this, flag = alive, all = j.shots] { if (*flag) { bank.study (all); bank.changed(); } });
        }
        { const juce::ScopedLock sl (lock); ++now.done; if (j.cut) --cuts; }
    }
    juce::MessageManager::callAsync ([this, flag = alive] { if (*flag) bank.sendChangeMessage(); });
}

//============================================================================== un fichier par scene
bool SceneExporter::write (const Item& i, const juce::File& out, juce::String& error)
{
    int code = 1;
    // le format d'origine est garde (taille, cadence) ; on recode pour couper a l'image pres
    const auto text = Proc::runForText ({ ffmpegFile().getFullPathName(), "-hide_banner", "-nostdin", "-loglevel", "error", "-n", "-ss", juce::String (i.start, 3), "-i", i.path, "-t", juce::String (i.length, 3),
                                          "-map", "0:v:0", "-map", "0:a:0?", "-sn", "-dn", "-vf", "scale=trunc(iw/2)*2:trunc(ih/2)*2", "-c:v", "libx264", "-preset", "veryfast", "-crf", "17", "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "256k", "-movflags", "+faststart", out.getFullPathName() }, true, &code);
    if (code == 0 && out.getSize() > 500) return true;
    out.deleteFile();
    error = code == -1 ? tr ("FFmpeg est introuvable (dossier Outils)") : text.trim().upToFirstOccurrenceOf ("\n", false, false);
    return false;
}
bool SceneExporter::start (std::vector<Item> v, const juce::File& folder)
{
    if (busy() || v.empty() || ! folder.createDirectory()) return false;
    items = std::move (v);
    { const juce::ScopedLock sl (lock); now = {}; now.total = (int) items.size(); now.folder = folder; }
    abandon = false;
    startThread (juce::Thread::Priority::low);
    return true;
}
void SceneExporter::run()
{
    for (auto& i : items)
    {
        if (abandon || threadShouldExit()) break;
        juce::String e;
        const auto folder = state().folder;
        const bool ok = write (i, folder.getChildFile (i.name + ".mp4"), e);
        const juce::ScopedLock sl (lock);
        ++now.done;
        if (! ok) { ++now.failed; now.error = e; }
    }
    const juce::ScopedLock sl (lock);
    now.finished = true;
}
}
