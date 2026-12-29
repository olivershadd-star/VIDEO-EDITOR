#include "Engine.h"
#include <numeric>

namespace pf
{
juce::String Engine::flavourName (int f)
{
    static const char* n[] { "La plus équilibrée", "La plus surprenante", "La plus nerveuse" };
    return tr (n[juce::jlimit (0, 2, f)]);
}

static bool wantsBlack (const juce::String& phrase)
{
    const auto p = phrase.toLowerCase();
    return p.contains ("tout noir") || p.contains (tr ("écran noir")) || p == "noir";
}

Engine::Pool Engine::pool() const
{
    Pool p;
    for (auto& s : bank.shots)
        if (bank.usable (s) && ! project.thrown.count (s.id) && s.length >= 6) p.shots.push_back (&s);
    if (p.shots.empty())      // tout a ete jete : on repart de ce qui existe
        for (auto& s : bank.shots) if (bank.usable (s) && s.length >= 6) p.shots.push_back (&s);
    // potard PHOTOS a fond d'un cote ou de l'autre : une seule sorte d'images, si elle existe
    const float share = project.style.knobs[kPhotos];
    const bool some = std::any_of (p.shots.begin(), p.shots.end(), [] (auto* s) { return s->photo; }), films = std::any_of (p.shots.begin(), p.shots.end(), [] (auto* s) { return ! s->photo; });
    if (some && films && (share < 0.01f || share > 0.99f))
        p.shots.erase (std::remove_if (p.shots.begin(), p.shots.end(), [share] (auto* s) { return s->photo == (share < 0.5f); }), p.shots.end());
    for (auto* s : p.shots) p.photos += s->photo;
    // energie relative : le plan le plus agite de la banque vaut 1, le plus calme 0
    std::vector<size_t> o (p.shots.size());
    std::iota (o.begin(), o.end(), 0);
    std::sort (o.begin(), o.end(), [&] (size_t a, size_t b) { return p.shots[a]->motion < p.shots[b]->motion; });
    p.energy.resize (o.size());
    for (size_t i = 0; i < o.size(); ++i)
        p.energy[o[i]] = 0.5f * (o.size() > 1 ? (float) i / (float) (o.size() - 1) : 0.5f) + 0.5f * p.shots[o[i]]->motion;
    // un film de 500 scenes ne doit pas noyer une video de 5
    std::map<int, int> many;
    for (auto* s : p.shots) ++many[s->video];
    for (auto* s : p.shots) p.chance.push_back (std::pow ((float) many[s->video], -project.balance));
    for (auto* s : p.shots) { p.longest = juce::jmax (p.longest, (float) s->length); if (! s->photo) p.longestFilm = juce::jmax (p.longestFilm, (float) s->length); }
    return p;
}

int Engine::lineAt (int frame) const
{
    const double t = toSeconds (frame) + 0.02;
    for (size_t i = 0; i < project.lines.size(); ++i)
        if (project.lines[i].t0 >= 0 && t >= project.lines[i].t0 && t < project.lines[i].t1) return (int) i;
    return -1;
}

std::vector<float> Engine::scores (const Pool& p, int f0, int f1, const juce::String& phrase, const Shot* before, const Shot* after, const Memory& mem, const float* knobs) const
{
    const auto n = p.shots.size();
    std::vector<float> v (n, 0.0f);
    const int bi = project.blockAt (toSeconds (f0) + 0.02);
    const auto* block = bi >= 0 ? &project.blocks[(size_t) bi] : nullptr;
    const float wanted = block ? project.style.recipes[block->type].motion * 0.6f + block->intensity * 0.4f : 0.5f;

    if (phrase.isNotEmpty() && knobs[kText] > 0.01f)
    {   // le sens : compare aux autres plans, pas dans l'absolu
        const auto e = bank.ai.text (phrase);
        const auto low = phrase.toLowerCase();
        std::vector<float> s (n, 0.0f);
        double m = 0, d = 0;
        for (size_t i = 0; i < n; ++i)
        {
            s[i] = e.empty() || p.shots[i]->meaning.empty() ? 0.0f : dot (e, p.shots[i]->meaning);
            m += s[i];
        }
        m /= (double) n;
        for (auto x : s) d += (x - m) * (x - m);
        d = std::sqrt (d / (double) n) + 0.004;
        for (size_t i = 0; i < n; ++i)
        {
            v[i] += 1.1f * knobs[kText] * juce::jlimit (-1.5f, 3.0f, (float) ((s[i] - m) / d));
            const auto name = bank.familyName (p.shots[i]->family).toLowerCase().trimCharactersAtEnd ("s");
            if (name.length() > 2 && low.contains (name)) v[i] += 1.5f * knobs[kText];
        }
    }
    const int need = f1 - f0;
    const float patience = juce::jlimit (4.0f, 60.0f, (float) n * 0.6f) * fps;      // une grande banque peut attendre plus longtemps avant de se repeter
    for (size_t i = 0; i < n; ++i)
    {
        const auto& s = *p.shots[i];
        v[i] += s.photo ? 0.95f : 1.3f * (1.0f - std::abs (p.energy[i] - wanted) * 1.6f);      // une photo prend l'energie qu'on lui donne
        if (s.length < need) v[i] -= 1.6f * (1.0f - (float) s.length / (float) need) + (s.length < need * 0.4f ? 12.0f : 0.0f);      // meme au ralenti, il se figerait
        const auto last = mem.last.find (s.id);
        if (last != mem.last.end()) v[i] -= 3.2f * std::exp (-(float) std::abs (f0 - last->second) / patience);
        const auto uses = mem.uses.find (s.id);
        if (uses != mem.uses.end()) v[i] -= 0.35f * (float) juce::jmin (6, uses->second);
        for (auto* o : { before, after })
            if (o != nullptr)
            {
                if (o->id == s.id) v[i] -= 6.0f;
                else if (o->video == s.video) v[i] -= 0.9f;
                if (! s.meaning.empty() && ! o->meaning.empty()) v[i] -= 4.0f * juce::jmax (0.0f, dot (s.meaning, o->meaning) - 0.86f) / 0.14f;
                v[i] -= 0.5f * std::abs (s.light - o->light);
            }
        if (s.favourite) v[i] += 0.7f;
        if (s.status == Status::verify) v[i] -= 0.6f;
    }
    return v;
}

int Engine::pick (const Pool& p, const std::vector<float>& v, float randomness, Dice& dice) const
{
    if (v.empty()) return -1;
    const float top = *std::max_element (v.begin(), v.end());
    const float heat = 0.05f + randomness * randomness * 1.6f;
    double sum = 0;
    std::vector<double> w (v.size());
    for (size_t i = 0; i < v.size(); ++i) sum += w[i] = std::exp ((v[i] - top) / heat) * p.chance[i];
    double r = dice.f() * sum;
    for (size_t i = 0; i < v.size(); ++i)
        if ((r -= w[i]) <= 0) return p.shots[i]->id;
    return p.shots[(size_t) (std::max_element (v.begin(), v.end()) - v.begin())]->id;
}

int Engine::nextCut (int from, int limit, const float* knobs, Dice& dice) const
{
    const double t = toSeconds (from) + 0.02;
    const int bi = project.blockAt (t);
    if (bi < 0) return juce::jmin (limit, from + 2 * fps);
    const auto& b = project.blocks[(size_t) bi];
    const auto& r = project.style.recipes[b.type];
    const int blockEnd = juce::jmin (limit, toFrame (b.t1));
    const float speed = std::pow (2.0f, (0.5f - knobs[kSpeed]) * 2.4f) * juce::jmap (b.intensity, 0.0f, 1.0f, 1.2f, 0.85f);
    // le hasard joue dans la plage ; a zero on reste au milieu
    const float spread = 0.35f + 0.65f * knobs[kRandom];
    const float mid = 0.5f + (dice.f() - 0.5f) * spread;
    double d = juce::jmax (0.12, (double) (r.minS * std::pow (r.maxS / juce::jmax (0.05f, r.minS), mid) * speed));
    if (r.cut == cutAccelerate)
    {
        const float done = (float) ((t - b.t0) / juce::jmax (0.1, b.t1 - b.t0));
        d = juce::jmax (0.12, (double) (r.maxS * std::pow (r.minS / r.maxS, done) * speed));
    }
    const double beat = project.beatLength(), target = toSeconds (from) + d, shortest = toSeconds (from) + juce::jmax (0.12, d * 0.45);
    auto onGrid = [&] (double step, double origin)
    {
        double c = origin + std::round ((target - origin) / step) * step;
        while (c < shortest) c += step;
        return c;
    };
    double cut = target;
    switch (r.cut)
    {
        case cutKick:
        {
            auto it = std::lower_bound (project.kicks.begin(), project.kicks.end(), shortest);
            double best = -1;
            for (; it != project.kicks.end() && *it < target + 1.0; ++it)
                if (best < 0 || std::abs (*it - target) < std::abs (best - target)) best = *it;
            cut = best > 0 && std::abs (best - target) < juce::jmax (0.35, beat) ? best : onGrid (beat / 2, project.firstBeat);
            break;
        }
        case cutBeat:       cut = onGrid (d < beat * 0.7 ? beat / 2 : beat, project.firstBeat); break;
        case cutBar:        cut = onGrid (d < beat * 2.5 ? beat * 2 : beat * 4, project.firstBeat + project.barPhase * beat); break;
        case cutFourBars:   cut = onGrid (d < beat * 10 ? beat * 4 : beat * 16, project.firstBeat + project.barPhase * beat); break;
        case cutAccelerate: cut = onGrid (d < beat * 0.7 ? beat / 2 : beat, project.firstBeat); break;
        default: break;
    }
    int f = juce::jmax (from + 3, toFrame (cut));
    if (blockEnd > from + 2 && f > blockEnd - juce::jmin (8, (blockEnd - from) / 3)) f = blockEnd;      // un changement de bloc est toujours une coupe
    if (limit - f < 4) f = limit;
    return juce::jmin (limit, f);
}

void Engine::film (Clip& c, const Shot& s, Dice& dice) const
{
    const int bi = project.blockAt (toSeconds (c.f0) + 0.02);
    const int type = bi >= 0 ? project.blocks[(size_t) bi].type : (int) bVerse;
    const float force = bi >= 0 ? project.blocks[(size_t) bi].intensity : 0.5f;
    const bool calm = type == bBreak || type == bIntro || type == bEnd || type == bBridge, strong = type == bChorus || type == bDrop;
    c.aimX = dice.range (-0.5f, 0.5f);
    c.aimY = dice.range (-0.6f, 0.2f);             // plutot vers le haut : c'est la que sont les visages
    const float x = dice.f();
    if (calm)        { c.move = x < 0.38f ? mvIn : (x < 0.62f ? mvOut : (x < 0.82f ? mvAcross : mvBack)); c.moveAmount = dice.range (0.25f, 0.6f); }
    else if (strong || c.length() < 14) { c.move = x < 0.62f ? mvPunch : (x < 0.82f ? mvIn : mvOut); c.moveAmount = c.move == mvPunch ? dice.range (0.1f, 0.35f + 0.65f * force) : 1.0f; }
    else             { c.move = x < 0.45f ? mvIn : (x < 0.75f ? mvOut : (x < 0.9f ? mvAcross : mvPunch)); c.moveAmount = dice.range (0.4f, 0.85f); }
    c.speed = 1;
    c.reverse = false;
    aim (c, s, dice);
}

void Engine::aim (Clip& c, const Shot& s, Dice& dice) const
{
    if (! s.photo) c.aimX = c.aimY = 0;
    if (! project.aimSubject || ! s.studied || s.focusW <= 0) return;
    float x = s.focusX, y = s.focusY + (s.faces ? 0.12f : 0.0f);         // un visage se pose un peu au-dessus du milieu
    if (s.photo && project.wholePhotos && s.aspect < 1.25f) x *= s.aspect / (16.0f / 9.0f);      // photo en hauteur posee sur son fond flou
    c.aimX = juce::jlimit (-1.0f, 1.0f, x * 2.4f + dice.range (-0.1f, 0.1f));
    c.aimY = juce::jlimit (-1.0f, 1.0f, y * 2.4f + dice.range (-0.1f, 0.1f));
}

void Engine::place (Clip& c, int shotId, Dice& dice) const
{
    const auto* s = bank.shot (shotId);
    c.shot = s ? shotId : -1;
    c.offset = 0;
    c.reverse = false;
    c.move = mvNone;
    if (s == nullptr) return;
    if (s->photo) { film (c, *s, dice); return; }
    const int len = c.length();
    if (c.speed * (float) len > (float) s->length) c.speed = juce::jmax (0.35f, (float) s->length / (float) juce::jmax (1, len));
    const int need = juce::jmin (s->length, (int) std::ceil (len * c.speed) + 1);
    c.offset = dice.i (juce::jmax (1, s->length - need + 1));
    aim (c, *s, dice);
    if (project.bestMoment && s->studied && s->best > 0 && s->length > need && dice.chance (0.92f - 0.5f * project.style.knobs[kRandom]))
    {   // le moment fort arrive juste apres la coupe
        const int wanted = s->best - (int) (need * dice.range (0.15f, 0.45f));
        c.offset = juce::jlimit (0, juce::jmax (0, s->length - need), wanted);
    }
}

Version Engine::make (juce::int64 seed, int flavour, const Version* base, int f0, int f1) const
{
    Version out;
    if (base) out = *base;
    out.seed = seed;
    out.flavour = flavour;
    if (out.name.isEmpty()) out.name = flavourName (flavour);
    const int total = project.totalFrames();
    if (f1 < 0 || f1 > total) f1 = total;
    f0 = juce::jlimit (0, total, f0);
    const auto p = pool();
    out.clips.clear();
    if (total <= 0 || p.shots.empty()) return out;

    float knobs[numKnobs];
    std::copy (std::begin (project.style.knobs), std::end (project.style.knobs), knobs);
    if (flavour == 1) knobs[kRandom] = juce::jmin (1.0f, knobs[kRandom] + 0.3f);
    if (flavour == 2) { knobs[kSpeed] = juce::jmin (1.0f, knobs[kSpeed] + 0.22f); knobs[kOverlay] *= 0.6f; }
    Dice dice (seed);
    // au milieu, les photos sortent selon leur nombre dans la banque ; le potard tire d'un cote ou de l'autre
    const float natural = (float) p.photos / (float) p.shots.size(), knob = project.style.knobs[kPhotos];
    const float photoShare = p.photos == 0 ? 0.0f : (knob <= 0.5f ? natural * 2 * knob : natural + (1 - natural) * (knob - 0.5f) * 2);

    // 1. Ce qui est garde : hors de la zone, ou verrouille
    std::vector<Cell> cells;
    if (base)
        for (auto c : base->clips)
        {
            c.f1 = juce::jmin (c.f1, total);
            if (c.f1 <= c.f0) continue;
            if (c.f1 <= f0 || c.f0 >= f1 || c.locked) { cells.push_back ({ c.f0, c.f1, -1, true, c }); continue; }
            // un plan a cheval sur la limite : on garde sa partie du dehors
            if (c.f1 > f1)
            {
                auto tail = c;
                tail.offset += (int) ((f1 - c.f0) * c.speed);
                tail.f0 = f1;
                tail.transition = trCut; tail.transitionFrames = 0;
                cells.push_back ({ f1, c.f1, -1, true, tail });
            }
            if (c.f0 < f0) { auto head = c; head.f1 = f0; cells.push_back ({ c.f0, f0, -1, true, head }); }
        }
    auto free = [&] (int a, int b) { return std::none_of (cells.begin(), cells.end(), [&] (auto& c) { return c.f0 < b && c.f1 > a; }); };

    // 2. Les images du texte
    for (size_t i = 0; i < project.lines.size(); ++i)
    {
        const auto& l = project.lines[i];
        if (l.t0 < 0 || l.t1 <= l.t0) continue;
        const bool chosen = l.shot >= 0 && bank.shot (l.shot) != nullptr, black = wantsBlack (l.clean());
        if (! chosen && ! black && l.family < 0 && dice.f() > 0.15f + knobs[kText] * 0.95f) continue;
        const double snapped = project.snapToBeat (l.t0);
        const int a = toFrame (std::abs (snapped - l.t0) < project.beatLength() * 0.3 ? snapped : l.t0);
        if (a < f0 || a >= f1) continue;
        int end = juce::jmin (f1, toFrame (l.t1));
        const int wantedEnd = black || l.isNote() ? end : nextCut (a, end, knobs, dice);
        end = juce::jlimit (juce::jmin (end, a + 12), juce::jmax (a + 12, end), wantedEnd);
        if (end - a < 6 || ! free (a, end)) continue;
        Cell c { a, end, (int) i, false, {} };
        c.clip.f0 = a; c.clip.f1 = end;
        if (chosen) { place (c.clip, l.shot, dice); c.clip.why = tr ("choisi à la main pour « ") + l.clean() + tr (" »"); c.fixed = true; }
        else if (black) { c.clip.shot = -1; c.clip.why = tr ("noir demandé par le texte"); c.fixed = true; }
        cells.push_back (c);
    }
    std::sort (cells.begin(), cells.end(), [] (auto& a, auto& b) { return a.f0 < b.f0; });

    // 3. Les trous sont decoupes selon la recette du bloc
    std::vector<Cell> cut;
    auto fill = [&] (int a, int b)
    {
        for (int guard = 0; a < b && guard < 20000; ++guard)
        {
            int e = nextCut (a, b, knobs, dice);
            // un plan ne peut pas durer plus que ce que la banque sait fournir (ralenti compris)
            e = juce::jmin (e, a + juce::jmax (6, (int) (p.longest / 0.4f)));
            if (b - e < 3) e = b;
            // rafale : dans les moments forts, une case devient parfois plusieurs photos tres courtes
            const int bi = project.blockAt (toSeconds (a) + 0.02), type = bi >= 0 ? project.blocks[(size_t) bi].type : (int) bVerse, line = lineAt (a);
            const bool strong = type == bChorus || type == bDrop || type == bRise;
            int parts = 1;
            if (strong && line < 0 && e - a >= 12 && p.photos >= 5 && dice.chance (0.10f + 0.35f * photoShare)) parts = juce::jlimit (3, 6, (e - a) / 4);
            for (int k = 0; k < parts; ++k)
            {
                Cell c { a + (e - a) * k / parts, a + (e - a) * (k + 1) / parts, line, false, {}, parts > 1 };
                c.clip.f0 = c.f0; c.clip.f1 = c.f1;
                cut.push_back (c);
            }
            a = e;
        }
    };
    int at = f0;
    for (auto& c : cells)
    {
        if (c.f0 > at && at < f1) fill (at, juce::jmin (f1, c.f0));
        at = juce::jmax (at, c.f0 < f1 ? c.f1 : f1);
        cut.push_back (c);
    }
    if (at < f1) fill (at, f1);
    std::sort (cut.begin(), cut.end(), [] (auto& a, auto& b) { return a.f0 < b.f0; });

    // 4. Tirage : d'abord les phrases, puis le reste dans l'ordre du temps
    Memory mem;
    auto remember = [&] (const Clip& c) { if (c.shot >= 0) { mem.last[c.shot] = c.f0; ++mem.uses[c.shot]; } };
    for (auto& c : cut) if (c.fixed) remember (c.clip);
    auto neighbour = [&] (size_t i, int step) -> const Shot*
    {
        const auto k = (juce::int64) i + step;
        return k >= 0 && k < (juce::int64) cut.size() ? bank.shot (cut[(size_t) k].clip.shot) : nullptr;
    };
    std::map<int, std::vector<int>> firstOfType;      // plans du premier refrain, du premier couplet... pour les retours
    std::map<int, int> firstBlock;
    auto fillCell = [&] (size_t i, bool textFirst)
    {
        auto& c = cut[i];
        const int bi = project.blockAt (toSeconds (c.f0) + 0.02);
        const auto* block = bi >= 0 ? &project.blocks[(size_t) bi] : nullptr;
        const int type = block ? block->type : (int) bVerse;
        const bool calm = type == bBreak || type == bIntro || type == bEnd || type == bBridge;
        const auto* line = c.line >= 0 ? &project.lines[(size_t) c.line] : nullptr;

        if (! textFirst && ! line && ! c.burst && dice.chance (knobs[kBlack] * (calm ? 0.22f : 0.06f)) && c.f1 - c.f0 < 3 * fps && i > 0 && cut[i - 1].clip.shot >= 0)
        {
            c.clip.shot = -1;
            c.clip.why = "respiration noire";
            return;
        }
        // vitesse de lecture : ralenti dans le calme, parfois plus vif dans le fort
        c.clip.speed = calm ? (dice.chance (0.5f) ? dice.range (0.5f, 0.85f) : 1.0f) : (dice.chance (0.22f) ? dice.range (1.15f, 1.7f) : 1.0f);

        int chosen = -1;
        if (! textFirst && ! line && ! c.burst && block && firstBlock.count (type) && firstBlock[type] != bi && dice.chance (knobs[kReturns] * 0.75f))
        {   // retour : l'image vue la premiere fois revient, retournee ou plus serree
            auto& f = firstOfType[type];
            if (! f.empty())
            {
                const int k = f[(size_t) dice.i (juce::jmin ((int) f.size(), 8))];
                const auto *a = neighbour (i, -1), *b = neighbour (i, 1);
                if ((a == nullptr || a->id != k) && (b == nullptr || b->id != k) && bank.shot (k) != nullptr && ! project.thrown.count (k))
                {
                    chosen = k;
                    c.clip.mirror = dice.chance (0.5f);
                    c.clip.zoom = dice.range (1.1f, 1.5f);
                    c.clip.why = "retour d'une image du premier " + blockName (type).toLowerCase();
                }
            }
        }
        if (chosen < 0)
        {
            auto v = scores (p, c.f0, c.f1, line ? line->clean() : juce::String(), neighbour (i, -1), neighbour (i, 1), mem, knobs);
            if (line && line->family >= 0)
                for (size_t k = 0; k < v.size(); ++k) if (p.shots[k]->family == line->family) v[k] += 8.0f;
            if (p.photos > 0 && p.photos < (int) p.shots.size())
            {
                const bool photo = c.burst || dice.chance (photoShare) || p.longestFilm < (float) (c.f1 - c.f0) * 0.4f;
                if (textFirst) { for (size_t k = 0; k < v.size(); ++k) if (p.shots[k]->photo) v[k] += (knob - 0.5f) * 2.5f; }      // pour une phrase, le sens passe d'abord
                else for (size_t k = 0; k < v.size(); ++k) if (p.shots[k]->photo != photo) v[k] -= 30.0f;
            }
            chosen = pick (p, v, textFirst ? knobs[kRandom] * 0.45f : knobs[kRandom], dice);
            c.clip.why = line ? tr ("pour la phrase « ") + line->clean() + tr (" »") : tr ("énergie du bloc ") + blockName (type);
            if (c.burst) c.clip.why = tr ("rafale de photos");
        }
        if (block && ! line)
        {
            if (! firstBlock.count (type)) firstBlock[type] = bi;
            if (firstBlock[type] == bi) firstOfType[type].push_back (chosen);
        }
        place (c.clip, chosen, dice);
        if (const auto* q = bank.shot (chosen); q && ! q->photo && c.clip.length() <= 36 && dice.chance (0.10f * knobs[kRandom])) c.clip.reverse = true;
        remember (c.clip);
    };
    for (size_t i = 0; i < cut.size(); ++i) if (! cut[i].fixed && cut[i].line >= 0) fillCell (i, true);
    for (size_t i = 0; i < cut.size(); ++i) if (! cut[i].fixed && cut[i].line < 0) fillCell (i, false);

    // 5. Passages et superpositions, seulement sur ce qui vient d'etre tire
    for (auto& c : cut) { c.clip.f0 = c.f0; c.clip.f1 = c.f1; out.clips.push_back (c.clip); }
    std::vector<bool> fresh;
    for (auto& c : cut) fresh.push_back (! (c.fixed && c.line < 0));
    for (int i = 0; i < (int) out.clips.size(); ++i)
        if (fresh[(size_t) i] && ! cut[(size_t) i].burst) dress (out.clips, i, i + 1, knobs, p, dice);
    return out;
}

int Engine::passageFor (int kind, const Clip& before, const Clip& now, int type, Dice& dice) const
{
    const Shot none;
    const auto *pa = bank.shot (before.shot), *pb = bank.shot (now.shot);
    const auto &a = pa ? *pa : none, &b = pb ? *pb : none;
    const float force = project.blockAt (toSeconds (now.f0) + 0.02) >= 0 ? project.blocks[(size_t) project.blockAt (toSeconds (now.f0) + 0.02)].intensity : 0.5f;
    const float side = juce::jlimit (0.0f, 1.0f, (std::abs (a.dirX) - 0.002f) * 120), gapOfLight = std::abs (a.light - b.light);
    const bool calm = type == bBreak || type == bIntro || type == bEnd || type == bBridge, onKick = project.kickAt (toSeconds (now.f0) + 0.03) > 0.5f, centred = b.focusW > 0 && std::abs (b.focusX) < 0.35f;
    std::vector<std::pair<int, float>> choice;
    switch (kind)
    {
        case pkFade:   choice = { { trFade, 1.0f }, { trLuma, 0.3f + 2.2f * gapOfLight }, { trBlur, calm ? 0.9f : 0.4f } }; break;
        case pkLight:  choice = { { trFlash, onKick ? 1.4f : 0.7f }, { trBurn, 0.2f + 1.6f * juce::jmax (0.0f, juce::jmax (a.light, b.light) - 0.3f) }, { trRed, 0.15f + 1.5f * juce::jmax (0.0f, juce::jmax (a.warmth, b.warmth)) + 0.3f * force }, { trSweep, 0.25f + side } }; break;
        case pkBlack:  choice = { { trBlack, 1.0f }, { trIris, centred ? 0.7f : 0.15f }, { trBlink, b.faces || a.faces ? 0.9f : 0.3f } }; break;
        case pkMove:   choice = { { trSlide, 0.4f }, { trPush, 0.4f + 2.0f * side }, { trZoom, centred ? 0.9f : 0.4f }, { trSpin, 0.1f + 0.5f * force }, { trWipe, calm ? 0.7f : 0.25f }, { trBlinds, 0.25f }, { trShake, onKick ? 0.3f + force : 0.1f } }; break;
        case pkSignal: choice = { { trGlitch, 0.6f + force }, { trPixels, 0.4f }, { trTear, 0.2f + 0.5f * force }, { trSnow, 0.4f }, { trMelt, calm ? 0.9f : 0.3f } }; break;
        default: return trCut;
    }
    float sum = 0;
    for (auto& c : choice) { if (c.first == before.transition) c.second *= 0.4f; sum += c.second; }      // on varie
    float x = dice.f() * sum;
    for (auto& c : choice) if ((x -= c.second) <= 0) return c.first;
    return choice.front().first;
}

void Engine::chooseTransition (std::vector<Clip>& clips, int i, Dice& dice) const
{
    auto& c = clips[(size_t) i];
    const int bi = project.blockAt (toSeconds (c.f0) + 0.02);
    const int type = bi >= 0 ? project.blocks[(size_t) bi].type : (int) bVerse;
    const auto& r = project.style.recipes[type];
    const bool calm = type == bBreak || type == bIntro || type == bEnd || type == bBridge;
    const int len = c.length(), before = i > 0 ? clips[(size_t) i - 1].length() : 0;
    float sum = 0;
    for (auto w : r.weights) sum += w;
    float x = dice.f() * juce::jmax (0.001f, sum);
    int kind = pkCut;
    for (int k = 0; k < numKinds; ++k) if ((x -= r.weights[k]) <= 0) { kind = k; break; }
    c.transition = i > 0 ? passageFor (kind, clips[(size_t) i - 1], c, type, dice) : (int) trCut;
    const int room = juce::jmin (len / 2, before / 2 + 1);
    switch (c.transition)
    {
        case trCut:   c.transitionFrames = 0; break;
        case trFade: case trLuma: case trBlur: c.transitionFrames = juce::jmin (room, dice.i (calm ? 38 : 14) + (calm ? 12 : 6)); break;
        case trFlash: case trRed: case trShake: c.transitionFrames = juce::jmin (len, 4 + dice.i (4)); break;
        case trMelt:  c.transitionFrames = juce::jmin (room, 12 + dice.i (calm ? 24 : 10)); break;
        case trSlide: c.transitionFrames = juce::jmin (room, 4 + dice.i (5)); break;
        case trPush: case trGlitch: case trSnow: case trTear: c.transitionFrames = juce::jmin (room, 6 + dice.i (6)); break;
        default:      c.transitionFrames = juce::jmin (room, (calm ? 12 : 7) + dice.i (calm ? 16 : 7)); break;
    }
}

void Engine::redoPassage (Version& v, int i, juce::int64 seed) const
{
    if (! juce::isPositiveAndBelow (i, (int) v.clips.size())) return;
    Dice dice (seed);
    chooseTransition (v.clips, i, dice);
    auto& c = v.clips[(size_t) i];
    c.passageByHand = false;
    if (i == 0 || c.transitionFrames < 2) { c.transition = trCut; c.transitionFrames = 0; }
}

void Engine::dress (std::vector<Clip>& clips, int first, int last, const float* knobs, const Pool& p, Dice& dice) const
{
    for (int i = first; i < last; ++i)
    {
        auto& c = clips[(size_t) i];
        const int bi = project.blockAt (toSeconds (c.f0) + 0.02);
        const int type = bi >= 0 ? project.blocks[(size_t) bi].type : (int) bVerse;
        const bool calm = type == bBreak || type == bIntro || type == bEnd || type == bBridge;
        const int len = c.length();
        if (! c.passageByHand) chooseTransition (clips, i, dice);
        if (i == 0 || c.transitionFrames < 2) { c.transition = trCut; c.transitionFrames = 0; c.passageByHand = false; }

        c.overlay = ovNone;
        c.overlayShot = -1;
        if (c.shot >= 0 && len >= 10 && p.shots.size() > 2 && dice.chance (knobs[kOverlay] * (calm ? 0.75f : 0.35f)))
        {
            const auto* mine = bank.shot (c.shot);
            for (int k = 0; k < 12; ++k)
            {
                const auto* o = bank.shot (pick (p, std::vector<float> (p.shots.size(), 0.0f), 0.5f, dice));
                if (o->id == c.shot || (mine && o->video == mine->video && k < 8) || (o->length < len / 2 && k < 10)) continue;
                c.overlayShot = o->id;
                const float w = dice.f();
                // une image claire se pose en lumiere, une sombre en ombre
                c.overlay = w < 0.15f ? ovInset : w < 0.21f ? ovHalf : (w < 0.27f && ! calm) ? ovDifference : w < 0.36f ? ovBlend : (o->light > 0.5f && mine && mine->light > 0.35f ? ovMultiply : ovScreen);
                c.overlayAmount = c.overlay == ovInset ? dice.range (0.3f, 0.42f) : dice.range (0.35f, 0.75f);
                c.overlayOffset = o->photo ? 0 : dice.i (juce::jmax (1, o->length - len));
                break;
            }
        }
    }
}

void Engine::rerollClip (Version& v, int index, juce::int64 seed, bool avoidCurrent) const
{
    if (! juce::isPositiveAndBelow (index, (int) v.clips.size())) return;
    auto& c = v.clips[(size_t) index];
    const auto p = pool();
    if (p.shots.empty()) return;
    Dice dice (seed);
    Memory mem;
    for (auto& o : v.clips) if (&o != &c && o.shot >= 0) { auto& l = mem.last[o.shot]; if (! l || std::abs (o.f0 - c.f0) < std::abs (l - c.f0)) l = o.f0; ++mem.uses[o.shot]; }
    const int li = lineAt (c.f0);
    const auto* a = index > 0 ? bank.shot (v.clips[(size_t) index - 1].shot) : nullptr;
    const auto* b = index + 1 < (int) v.clips.size() ? bank.shot (v.clips[(size_t) index + 1].shot) : nullptr;
    auto s = scores (p, c.f0, c.f1, li >= 0 ? project.lines[(size_t) li].clean() : juce::String(), a, b, mem, project.style.knobs);
    if (avoidCurrent) for (size_t i = 0; i < s.size(); ++i) if (p.shots[i]->id == c.shot) s[i] -= 50.0f;
    c.mirror = false; c.zoom = 1; c.speed = 1; c.freeze = false; c.touch = {};       // la retouche valait pour l'ancienne image
    place (c, pick (p, s, juce::jmax (0.35f, project.style.knobs[kRandom]), dice), dice);
    c.why = li >= 0 ? tr ("pour la phrase « ") + project.lines[(size_t) li].clean() + tr (" »") : tr ("nouveau tirage");
    dress (v.clips, index, index + 1, project.style.knobs, p, dice);
}

std::vector<int> Engine::alternatives (const Version& v, int index, int count) const
{
    std::vector<int> r;
    if (! juce::isPositiveAndBelow (index, (int) v.clips.size())) return r;
    const auto& c = v.clips[(size_t) index];
    const auto p = pool();
    const int li = lineAt (c.f0);
    const auto* a = index > 0 ? bank.shot (v.clips[(size_t) index - 1].shot) : nullptr;
    const auto* b = index + 1 < (int) v.clips.size() ? bank.shot (v.clips[(size_t) index + 1].shot) : nullptr;
    auto s = scores (p, c.f0, c.f1, li >= 0 ? project.lines[(size_t) li].clean() : juce::String(), a, b, {}, project.style.knobs);
    std::vector<size_t> o (s.size());
    std::iota (o.begin(), o.end(), 0);
    std::stable_sort (o.begin(), o.end(), [&] (size_t x, size_t y) { return s[x] > s[y]; });
    for (auto i : o)
    {
        const auto* q = p.shots[i];
        if (q->id == c.shot) continue;
        bool close = false;
        for (auto k : r) { const auto* z = bank.shot (k); close = close || (z->video == q->video && r.size() < 3 && o.size() > 12) || (! z->meaning.empty() && dot (z->meaning, q->meaning) > 0.93f); }
        if (close) continue;
        r.push_back (q->id);
        if ((int) r.size() >= count) break;
    }
    return r;
}

std::vector<int> Engine::suggestions (const juce::String& phrase, int count, juce::int64 turn) const
{
    std::vector<int> r;
    auto hits = bank.search (phrase, -1, 100000);
    hits.erase (std::remove_if (hits.begin(), hits.end(), [&] (auto& h) { return project.thrown.count (h.shot) > 0; }), hits.end());
    if (hits.empty())       // sans IA et sans mot connu : on propose quand meme
        for (auto& s : bank.shots) if (bank.usable (s)) hits.push_back ({ s.id, 0 });
    if (hits.empty()) return r;
    Dice dice (turn * 7919 + phrase.hashCode64());
    if (hits.front().score == hits.back().score) for (size_t i = hits.size(); i > 1; --i) std::swap (hits[i - 1], hits[(size_t) dice.i ((int) i)]);
    size_t skip = (size_t) turn * (size_t) (count - 1);
    if (skip + (size_t) count > hits.size()) skip = 0;
    for (size_t i = skip; i < hits.size() && (int) r.size() < count - 1; ++i)
    {
        const auto* s = bank.shot (hits[i].shot);
        bool close = false;
        for (auto k : r) { const auto* z = bank.shot (k); close = close || (! z->meaning.empty() && dot (z->meaning, s->meaning) > 0.94f); }
        if (! close || hits.size() < 8) r.push_back (s->id);
    }
    // la surprise : encore un lien, mais lointain
    for (int k = 0; k < 40 && (int) r.size() < count; ++k)
    {
        const auto lo = hits.size() / 12, hi = juce::jmax (lo + 1, hits.size() / 3);
        const int s = hits[juce::jmin (hits.size() - 1, lo + (size_t) dice.i ((int) (hi - lo)))].shot;
        if (std::find (r.begin(), r.end(), s) == r.end()) r.push_back (s);
    }
    return r;
}

juce::String Engine::check (const Bank& bank, const Project& p, const Version& v, juce::StringArray& good, juce::StringArray& watch)
{
    int at = 0, holes = 0, blacks = 0, gone = 0;
    std::map<int, int> uses;
    std::set<int> videos;
    for (auto& c : v.clips)
    {
        if (c.f0 > at + 1) ++holes;
        at = juce::jmax (at, c.f1);
        if (c.shot < 0) { ++blacks; continue; }
        ++uses[c.shot];
        const auto* s = bank.shot (c.shot);
        if (s == nullptr) { ++gone; continue; }
        videos.insert (s->video);
    }
    if (at < p.totalFrames() - 2) ++holes;
    holes == 0 ? good.add ("Aucun trou dans le montage") : watch.add (juce::String (holes) + " trou(s) dans le montage : relance le tirage");
    int timed = 0, waiting = 0;
    for (auto& l : p.lines) (l.t0 >= 0 ? timed : waiting) += 1;
    if (! p.lines.empty()) waiting == 0 ? good.add (tr ("Toutes les phrases sont calées")) : watch.add (juce::String (waiting) + tr (" phrase(s) pas encore calée(s) sur le morceau"));
    int lost = 0;
    for (auto id : videos) if (const auto* q = bank.video (id); q && ! juce::File (q->path).existsAsFile()) ++lost;
    lost + gone == 0 ? good.add (tr ("Tous les fichiers d'origine sont là")) : watch.add (juce::String (lost + gone) + tr (" fichier(s) d'origine introuvable(s) : bouton Retrouver, dans la Banque"));
    int most = 0;
    for (auto& u : uses) most = juce::jmax (most, u.second);
    if (most > 4) watch.add ("Un plan revient " + juce::String (most) + tr (" fois : ajoute des images, ou baisse Retours"));
    else if (! uses.empty()) good.add (tr ("Pas de plan trop répété"));
    int cutouts = 0;
    for (auto& c : v.clips) if (c.touch.cutout != cuNone) if (const auto* q = bank.shot (c.shot); q && ! q->photo) cutouts += c.length();
    if (cutouts > 10 * fps) watch.add (tr ("Détourage sur ") + juce::String (cutouts / fps) + tr (" s de vidéo : le rendu sera plus long"));
    juce::ignoreUnused (blacks, timed);
    return juce::String (v.clips.size()) + " plans, " + juce::String (uses.size()) + tr (" images différentes, ") + juce::String (videos.size()) + tr (" fichiers");
}
}
