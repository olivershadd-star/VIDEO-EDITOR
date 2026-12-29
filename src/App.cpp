#include "App.h"

namespace pf
{
Player::Player() = default;
Player::~Player() { device.removeAudioCallback (this); device.closeAudioDevice(); }
void Player::open()
{
    if (opened) return;
    opened = true;
    device.initialiseWithDefaultDevices (0, 2);
    device.addAudioCallback (this);
}
void Player::setAudio (juce::AudioBuffer<float>&& b)
{
    running = false;
    const juce::SpinLock::ScopedLockType sl (swap);
    buffer = std::move (b);
    pos = 0; loopA = 0; loopB = 0;
}
void Player::play (bool p)
{
    if (p && buffer.getNumSamples() < 2) return;
    if (p) { open(); if (position() > length() - 0.1) pos = 0; }
    running = p;
}
void Player::audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int channels, int n, const juce::AudioIODeviceCallbackContext&)
{
    for (int c = 0; c < channels; ++c) if (out[c]) juce::FloatVectorOperations::clear (out[c], n);
    const juce::SpinLock::ScopedTryLockType sl (swap);
    if (! sl.isLocked() || ! running || buffer.getNumSamples() < 2) return;
    double p = pos;
    const double step = 44100.0 / rate * speed, a = loopA, b = loopB;
    const int total = buffer.getNumSamples();
    for (int i = 0; i < n; ++i, p += step)
    {
        if (b > a + 1000 && p >= b) p = a;
        const int k = (int) p;
        if (k + 1 >= total) { running = false; p = total - 1; break; }
        const float t = (float) (p - k);
        for (int c = 0; c < juce::jmin (2, channels); ++c)
        {
            const auto* s = buffer.getReadPointer (juce::jmin (c, buffer.getNumChannels() - 1));
            if (out[c]) out[c][i] = s[k] + (s[k + 1] - s[k]) * t;
        }
    }
    pos = p;
}

//==============================================================================
App::App()
{
    Card::get().look();
    bank.load();
    reloadStyles();
    project.style = styles.front();
    helpers.emplace_back ([this, flag = alive]
    {
        prepareAi (ai);
        juce::MessageManager::callAsync ([this, flag] { if (*flag) { aiChecked = true; if (! ai.ready()) say (tr ("IA absente : ") + ai.error() + tr (". Le rangement se fait par lumière et mouvement.")); bank.sendChangeMessage(); studyOldShots(); if (const int n = importer.resume(); n > 0) say (tr ("Je reprends l'import interrompu : ") + juce::String (n) + (n > 1 ? " fichiers" : " fichier")); } });
    });
    startTimer (1000);
}
App::~App()
{
    *alive = false;
    *closing = true;
    cardStop = true;
    stopTimer();
    player.play (false);
    job.stop();
    for (auto& t : helpers) if (t.joinable()) t.join();
    if (dirty && project.duration > 0) project.save (safetyFile());
}
void App::timerCallback()
{
    if (dirty && ++sinceSafety >= 45 && project.duration > 0) { sinceSafety = 0; project.save (safetyFile()); }
    if (carrying)
    {
        const auto s = traveller.state();
        if (s.running) say (tr ("J'emporte le projet : ") + juce::String (s.done) + " sur " + juce::String (s.total));
        else
        {
            carrying = false;
            if (s.ok) { say (tr ("Projet prêt à emporter : ") + s.folder.getFileName() + (s.missing > 0 ? "  (" + juce::String (s.missing) + tr (" fichiers introuvables)") : juce::String())); s.folder.getChildFile ("projet.pforge").revealToUser(); }
            else say (tr ("Le projet n'a pas pu être emporté : ") + s.error);
        }
    }
}
void App::carry (const juce::File& where)
{
    if (project.version() == nullptr) { say (tr ("Tire d'abord un montage : on emporte les scènes qu'il utilise")); return; }
    if (traveller.state().running) return;
    if (traveller.start (project, bank, where)) carrying = true;
    else say (tr ("Le projet n'a pas pu être emporté : ") + traveller.state().error);
}
void App::testCard()
{
    { const juce::ScopedLock sl (cardLock); if (cardNow.running) return; cardNow = { true, tr ("Je commence"), 0 }; }
    cardStop = false;
    helpers.emplace_back ([this, flag = alive]
    {
        prepareAi (ai);
        const bool done = Card::get().test (ai, [this] (const juce::String& m, float p)
        {
            const juce::ScopedLock sl (cardLock);
            cardNow.message = m; cardNow.progress = p;
            return ! cardStop;
        });
        { const juce::ScopedLock sl (cardLock); cardNow.running = false; cardNow.message = done ? Card::get().summary() : tr ("Test arrêté : rien n'a changé"); cardNow.progress = done ? 1.0f : 0.0f; }
        juce::MessageManager::callAsync ([this, flag] { if (*flag) { bank.cutter = std::make_shared<Cutter> (bank); say (cardTest().message); sendChangeMessage(); } });
    });
}
void App::say (const juce::String& m) { message = m; if (onMessage) onMessage(); }

void App::newProject()
{
    remember();
    player.setAudio ({});
    const auto style = project.style;
    project = {};
    project.style = style;
    projectFile = juce::File();
    selectedLine = selectedBlock = -1;
    dirty = false;
    sendChangeMessage();
}
void App::openProject (const juce::File& f)
{
    Project p;
    const bool travelled = Traveller::isTravelling (f);
    if (travelled)
    {
        juce::String e;
        int lost = 0;
        if (! Traveller::unpack (f, bank, p, e, lost)) { say (e); return; }
        say (lost > 0 ? tr ("Projet arrivé, mais ") + juce::String (lost) + tr (" plans n'ont pas retrouvé leur scène") : tr ("Projet arrivé : ses scènes sont dans la banque. Enregistre-le ici."));
    }
    else if (! Project::load (f, p)) { say (tr ("Ce fichier n'est pas un projet Picture Forge")); return; }
    past.clear(); future.clear();
    project = std::move (p);
    projectFile = f == safetyFile() || travelled ? juce::File() : f;        // le dossier emporte reste intact : on enregistre a cote
    selectedLine = selectedBlock = -1;
    dirty = travelled;
    held.clear();
    player.setAudio ({});
    const juce::File sound (project.audio);
    if (sound.existsAsFile())
    {
        analysing = true;
        helpers.emplace_back ([this, flag = alive, sound]
        {
            auto b = std::make_shared<juce::AudioBuffer<float>>();
            juce::String e;
            const bool ok = readAudio (sound, *b, e);
            juce::MessageManager::callAsync ([this, flag, b, ok, e] { if (! *flag) return; analysing = false; if (ok) { if (project.bass.empty()) measureBands (*b, 44100, project); player.setAudio (std::move (*b)); } else say (e); sendChangeMessage(); });
        });
    }
    else if (project.audio.isNotEmpty()) say (tr ("Le morceau est introuvable : ") + project.audio);
    sendChangeMessage();
}
bool App::saveProject (const juce::File& f)
{
    project.name = f.getFileNameWithoutExtension();
    if (! project.save (f)) { say (tr ("Enregistrement impossible à cet endroit")); return false; }
    projectFile = f;
    dirty = false;
    say (tr ("Projet enregistré : ") + f.getFileName());
    sendChangeMessage();
    return true;
}
void App::openMusic (const juce::File& f)
{
    if (analysing) return;
    analysing = true;
    say (tr ("J'écoute le morceau…"));
    sendChangeMessage();
    helpers.emplace_back ([this, flag = alive, f]
    {
        auto b = std::make_shared<juce::AudioBuffer<float>>();
        auto p = std::make_shared<Project>();
        juce::String e;
        const bool ok = readAudio (f, *b, e);
        if (ok) analyseMusic (*b, 44100, *p);
        juce::MessageManager::callAsync ([this, flag, f, b, p, ok, e]
        {
            if (! *flag) return;
            analysing = false;
            if (! ok) { say (f.getFileName() + " : " + e); sendChangeMessage(); return; }
            remember();
            project.audio = f.getFullPathName();
            project.duration = p->duration; project.bpm = p->bpm; project.firstBeat = p->firstBeat; project.barPhase = p->barPhase;
            project.kicks = p->kicks; project.wave = p->wave; project.bass = p->bass; project.treble = p->treble; project.blocks = p->blocks;
            for (auto& l : project.lines) { l.t0 = l.t1 = -1; }
            project.versions.clear();
            if (project.name == "Sans titre" || project.name.isEmpty()) project.name = f.getFileNameWithoutExtension();
            selectedBlock = -1;
            player.setAudio (std::move (*b));
            say (juce::String (project.bpm, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " BPM, " + juce::String (project.blocks.size()) + tr (" blocs trouvés. Vérifie leurs noms, puis passe au Montage."));
            changed();
        });
    });
}
void App::remember()
{
    past.push_back (project);
    if (past.size() > 60) past.erase (past.begin());
    future.clear();
}
void App::undo()
{
    if (past.empty()) return;
    future.push_back (std::move (project));
    project = std::move (past.back());
    past.pop_back();
    changed();
}
void App::redo()
{
    if (future.empty()) return;
    past.push_back (std::move (project));
    project = std::move (future.back());
    future.pop_back();
    changed();
}
void App::changed()
{
    dirty = true;
    compositor.forget();
    sendChangeMessage();
}

//------------------------------------------------------------------------------ montage
static juce::int64 freshSeed() { return juce::Random::getSystemRandom().nextInt64() & 0x3fffffff; }

void App::drawVersions()
{
    if (! canDraw()) { say (tr ("Il faut un morceau et au moins une image dans la banque")); return; }
    remember();
    Engine e (bank, project);
    const auto old = project.versions;
    project.versions.clear();
    for (int i = 0; i < 3; ++i)
    {
        const bool keep = i < (int) old.size() && old[(size_t) i].kept;
        project.versions.push_back (keep ? old[(size_t) i] : e.make (freshSeed(), i, i < (int) old.size() ? &old[(size_t) i] : nullptr));
    }
    project.current = juce::jlimit (0, 2, project.current);
    say (tr ("Trois versions tirées. Les plans verrouillés et les versions gardées n'ont pas bougé."));
    changed();
}
void App::redrawAll()
{
    if (project.version() == nullptr) { drawVersions(); return; }
    if (! canDraw()) return;
    remember();
    auto& v = *project.version();
    v = Engine (bank, project).make (freshSeed(), v.flavour, &v);
    changed();
}
void App::redrawBlock (int b)
{
    if (project.version() == nullptr || ! juce::isPositiveAndBelow (b, (int) project.blocks.size()) || ! canDraw()) return;
    remember();
    auto& v = *project.version();
    const auto& q = project.blocks[(size_t) b];
    v = Engine (bank, project).make (freshSeed(), v.flavour, &v, toFrame (q.t0), toFrame (q.t1));
    changed();
}
void App::redrawClip (int c)
{
    if (project.version() == nullptr || ! canDraw()) return;
    remember();
    Engine (bank, project).rerollClip (*project.version(), c, freshSeed(), true);
    changed();
}
void App::lockClip (int c, bool on)
{
    auto* v = project.version();
    if (v == nullptr || ! juce::isPositiveAndBelow (c, (int) v->clips.size())) return;
    remember();
    project.version()->clips[(size_t) c].locked = on;
    changed();
}
void App::throwClip (int c)
{
    auto* v = project.version();
    if (v == nullptr || ! juce::isPositiveAndBelow (c, (int) v->clips.size())) return;
    remember();
    v = project.version();
    auto& q = v->clips[(size_t) c];
    q.locked = false;
    if (q.shot >= 0) project.thrown.insert (q.shot);
    Engine (bank, project).rerollClip (*v, c, freshSeed(), true);
    say (tr ("Plan jeté : il ne reviendra plus dans ce projet"));
    changed();
}
void App::replaceClip (int c, int shot)
{
    auto* v = project.version();
    if (v == nullptr || ! juce::isPositiveAndBelow (c, (int) v->clips.size())) return;
    remember();
    auto& q = project.version()->clips[(size_t) c];
    Dice d (freshSeed());
    q.speed = 1; q.mirror = false; q.zoom = 1; q.freeze = false; q.touch = {};
    Engine (bank, project).place (q, shot, d);
    q.why = tr ("choisi à la main");
    q.locked = true;
    changed();
}
void App::editClip (int c, const std::function<void (Clip&)>& f, bool start, bool finished)
{
    auto* v = project.version();
    if (v == nullptr || ! juce::isPositiveAndBelow (c, (int) v->clips.size())) return;
    if (start) remember();
    auto& q = project.version()->clips[(size_t) c];
    f (q);
    q.locked = true;                              // un plan retouche ne bouge plus aux tirages
    const auto* s = bank.shot (q.shot);
    if (s != nullptr && ! s->photo) q.offset = juce::jlimit (0, juce::jmax (0, s->length - 2), q.offset);
    dirty = true;
    if (finished) changed();
}
void App::moveCut (int c, int halves)
{
    auto* v = project.version();
    if (v == nullptr || ! juce::isPositiveAndBelow (c, (int) v->clips.size() - 1)) return;
    const auto &me = v->clips[(size_t) c], &after = v->clips[(size_t) c + 1];
    const double half = project.beatLength() / 2, origin = project.firstBeat, now = toSeconds (me.f1);
    // sur la grille : le demi-temps suivant dans le sens demande
    const double k = (now - origin) / half, to = halves > 0 ? std::floor (k + .02 + 1) : std::ceil (k - .02 - 1);
    const int f = juce::jlimit (me.f0 + 4, after.f1 - 4, toFrame (origin + to * half));
    if (f == me.f1) { say (tr ("Plus de place pour déplacer cette coupe")); return; }
    remember();
    v = project.version();
    auto &p = v->clips[(size_t) c], &q = v->clips[(size_t) c + 1];
    const int d = f - p.f1;
    p.f1 = q.f0 = f;
    p.locked = q.locked = true;
    for (auto* x : { &p, &q })
        if (const auto* s = bank.shot (x->shot); s && ! s->photo)
        {
            if (x == &q) x->offset = juce::jlimit (0, juce::jmax (0, s->length - 2), x->offset + (int) (d * x->speed));
            const int need = (int) ((float) x->length() * x->speed);
            if (x->offset + need > s->length) x->offset = juce::jmax (0, s->length - need);
            if (need > s->length) x->speed = juce::jmax (.25f, (float) s->length / (float) juce::jmax (1, x->length()));
        }
    q.transitionFrames = juce::jmin (q.transitionFrames, q.length());
    changed();
}
void App::copyTouch (int c)
{
    const auto* v = project.version();
    if (v == nullptr || ! juce::isPositiveAndBelow (c, (int) v->clips.size())) return;
    copied = std::make_unique<Clip> (v->clips[(size_t) c]);
    say (tr ("Retouche copiée. Coller la pose sur un plan, une famille ou un bloc."));
    sendChangeMessage();
}
int App::pasteTouch (int c, PasteOn on)
{
    const auto* v = project.version();
    if (copied == nullptr || v == nullptr || ! juce::isPositiveAndBelow (c, (int) v->clips.size())) return 0;
    remember();
    auto& clips = project.version()->clips;
    const auto* me = bank.shot (clips[(size_t) c].shot);
    const int family = me ? me->family : -1, block = project.blockAt (toSeconds (clips[(size_t) c].f0) + .02);
    int n = 0;
    for (int i = 0; i < (int) clips.size(); ++i)
    {
        auto& q = clips[(size_t) i];
        const auto* s = bank.shot (q.shot);
        if (on == onClip ? i != c : (on == onFamily ? s == nullptr || s->family != family : (on == onBlock && project.blockAt (toSeconds (q.f0) + .02) != block))) continue;
        q.touch = copied->touch; q.ownFx = copied->ownFx; q.fx = copied->fx;
        if ((q.touch.cutout == cuBackdrop || q.touch.cutout == cuFill) && q.overlayShot < 0) { q.overlayShot = copied->overlayShot; q.overlayOffset = 0; }
        q.locked = true;
        ++n;
    }
    say (tr ("Retouche posée sur ") + juce::String (n) + (n > 1 ? " plans" : " plan"));
    changed();
    return n;
}
bool App::setModelPhoto (const juce::File& f)
{
    Frame q;
    juce::String e;
    Shot s;
    if (Importer::isVideo (f)) { say (tr ("Choisis une photo, pas une vidéo")); return false; }
    if (! readPhoto (f, proxyW, proxyH, q, e)) { say (f.getFileName() + " : " + e); return false; }
    studyColours (q, s);
    remember();
    project.modelPhoto = f.getFullPathName();
    std::copy (std::begin (s.mean), std::end (s.mean), project.modelMean);
    std::copy (std::begin (s.dev), std::end (s.dev), project.modelDev);
    if (project.modelAmount < .05f) project.modelAmount = .7f;
    say (tr ("Le clip prend les couleurs de ") + f.getFileName());
    changed();
    return true;
}
void App::studyOldShots()
{
    auto todo = std::make_shared<std::vector<Shot>>();
    for (auto& s : bank.shots) if (! s.studied && bank.usable (s)) { Shot q; q.id = s.id; q.video = s.video; q.start = s.start; q.length = s.length; q.photo = s.photo; todo->push_back (q); }
    if (todo->empty()) return;
    say (tr ("J'étudie les images déjà rangées : sujet, moment fort, mouvement…"));
    helpers.emplace_back ([this, flag = alive, stop = closing, todo, folder = bank.folder()]
    {
        std::vector<Shot> done;
        auto send = [&] (bool end)
        {
            juce::MessageManager::callAsync ([this, flag, end, all = done] { if (! *flag) return; bank.study (all); if (end) { bank.save(); say (tr ("Banque prête pour les outils intelligents")); sendChangeMessage(); } });
            done.clear();
        };
        std::unique_ptr<Pack> pack;
        int video = -1;
        for (auto& s : *todo)
        {
            if (*stop) return;
            if (s.video != video) { pack = std::make_unique<Pack> (Bank::pack (folder, s.video)); video = s.video; }
            studyShot (*pack, ai, s);
            done.push_back (s);
            if (done.size() >= 40) send (false);
        }
        send (true);
    });
}
int App::clipAt (double t) const
{
    if (! juce::isPositiveAndBelow (project.current, (int) project.versions.size())) return -1;
    const auto& c = project.versions[(size_t) project.current].clips;
    const int f = (int) (t * fps + 0.001);
    for (size_t i = 0; i < c.size(); ++i) if (f >= c[i].f0 && f < c[i].f1) return (int) i;
    return -1;
}
const Frame* App::held_ (const Compositor::Ask& a)
{
    const auto* s = bank.shot (a.shot);
    if (s == nullptr) return nullptr;
    if (s->photo)
    {
        auto& k = held[a.layer];
        if (k.video != s->video || k.whole != project.wholePhotos)
        {
            k.video = s->video; k.index = -1; k.whole = project.wholePhotos;
            if (bank.frame (s->video, 0, k.frame)) photoCanvas (k.frame, proxyW, proxyH, k.whole); else k.frame.size (0, 0);
        }
        return &k.frame;
    }
    const int i = a.start + (a.reverse ? a.span - 1 - a.index : a.index);
    auto& k = held[a.layer];
    if (k.video != s->video || k.index != i) { k.video = s->video; k.index = i; if (! bank.frame (s->video, i, k.frame)) k.frame.size (0, 0); }
    return &k.frame;
}
void App::catalogue (double t, int id, Frame& out)
{
    const auto* v = project.version();
    const int i = clipAt (t);
    constexpr int w = 208, h = 117;
    if (v == nullptr || i < 0) { out.size (w, h); out.black(); return; }
    if (held.size() > 24) held.clear();
    Project p;
    p.duration = project.duration; p.kicks = project.kicks; p.blocks = project.blocks; p.bass = project.bass; p.treble = project.treble; p.wholePhotos = project.wholePhotos; p.showText = false;
    for (auto& b : p.blocks) b.ownFx = false;
    p.style.fx = { { id, id == fxStutter || id == fxTrails ? .8f : (id == fxBars || id == fxNegative || id == fxStrobe ? 1.0f : .75f), 0 } };
    Version one;
    one.clips = { v->clips[(size_t) i] };
    auto& c = one.clips[0];
    c.ownFx = false; c.transition = trCut; c.transitionFrames = 0; c.touch.cutout = cuNone; c.overlay = ovNone;
    sampler.render (p, one, bank, juce::jlimit (c.f0, c.f1 - 1, toFrame (t)), w, h, [this] (const Compositor::Ask& a) { return held_ (a); }, out, false);
}
void App::preview (double t, Frame& out, bool text, bool effects, int w, int h)
{
    out.size (w, h);
    const auto* v = project.version();
    if (v == nullptr || v->clips.empty()) { out.black(); return; }
    if (held.size() > 24) held.clear();
    auto fetch = [this] (const Compositor::Ask& a) { return held_ (a); };
    const int f = juce::jlimit (0, juce::jmax (0, project.totalFrames() - 1), (int) (t * fps + 0.001));
    if (effects) { compositor.render (project, *v, bank, f, w, h, fetch, out, text); return; }
    auto bare = project;
    bare.style.fx.clear();
    for (auto& b : bare.blocks) b.ownFx = false;
    auto plain = *v;
    for (auto& c : plain.clips) c.ownFx = false;
    Compositor c;
    c.render (bare, plain, bank, f, w, h, fetch, out, text);
}

//------------------------------------------------------------------------------ styles
void App::reloadStyles()
{
    styles = factoryStyles();
    for (const auto& e : juce::RangedDirectoryIterator (stylesFolder(), false, "*.pfstyle"))
    {
        juce::var v;
        if (juce::JSON::parse (e.getFile().loadFileAsString(), v).wasOk() && v.hasProperty ("recettes")) styles.push_back (Style::fromVar (v));
    }
    std::sort (styles.begin() + (long) factoryStyles().size(), styles.end(), [] (auto& a, auto& b) { return a.name.compareIgnoreCase (b.name) < 0; });
}
void App::saveStyle (const juce::String& name)
{
    auto s = project.style;
    s.name = name.trim();
    s.factory = false;
    if (s.name.isEmpty()) return;
    stylesFolder().createDirectory();
    stylesFolder().getChildFile (juce::File::createLegalFileName (s.name) + ".pfstyle").replaceWithText (juce::JSON::toString (s.toVar()));
    project.style = s;
    reloadStyles();
    say (tr ("Style enregistré : ") + s.name);
    changed();
}
void App::deleteStyle (const juce::String& name)
{
    stylesFolder().getChildFile (juce::File::createLegalFileName (name) + ".pfstyle").deleteFile();
    reloadStyles();
    sendChangeMessage();
}
}
