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
    bank.load();
    reloadStyles();
    project.style = styles.front();
    helpers.emplace_back ([this, flag = alive]
    {
        prepareAi (ai);
        juce::MessageManager::callAsync ([this, flag] { if (*flag) { aiChecked = true; if (! ai.ready()) say (tr ("IA absente : ") + ai.error() + tr (". Le rangement se fait par lumière et mouvement.")); bank.sendChangeMessage(); } });
    });
    startTimer (1000);
}
App::~App()
{
    *alive = false;
    stopTimer();
    player.play (false);
    job.stop();
    for (auto& t : helpers) if (t.joinable()) t.join();
    if (dirty && project.duration > 0) project.save (safetyFile());
}
void App::timerCallback()
{
    if (dirty && ++sinceSafety >= 45 && project.duration > 0) { sinceSafety = 0; project.save (safetyFile()); }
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
    if (! Project::load (f, p)) { say (tr ("Ce fichier n'est pas un projet Picture Forge")); return; }
    past.clear(); future.clear();
    project = std::move (p);
    projectFile = f == safetyFile() ? juce::File() : f;
    selectedLine = selectedBlock = -1;
    dirty = false;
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
            juce::MessageManager::callAsync ([this, flag, b, ok, e] { if (! *flag) return; analysing = false; if (ok) player.setAudio (std::move (*b)); else say (e); sendChangeMessage(); });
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
            project.kicks = p->kicks; project.wave = p->wave; project.blocks = p->blocks;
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
    q.speed = 1; q.mirror = false; q.zoom = 1;
    Engine (bank, project).place (q, shot, d);
    q.why = tr ("choisi à la main");
    q.locked = true;
    changed();
}
int App::clipAt (double t) const
{
    if (! juce::isPositiveAndBelow (project.current, (int) project.versions.size())) return -1;
    const auto& c = project.versions[(size_t) project.current].clips;
    const int f = (int) (t * fps + 0.001);
    for (size_t i = 0; i < c.size(); ++i) if (f >= c[i].f0 && f < c[i].f1) return (int) i;
    return -1;
}
void App::preview (double t, Frame& out, bool text, bool effects, int w, int h)
{
    out.size (w, h);
    const auto* v = project.version();
    if (v == nullptr || v->clips.empty()) { out.black(); return; }
    if (held.size() > 24) held.clear();
    auto fetch = [this] (const Compositor::Ask& a) -> const Frame*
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
    };
    const int f = juce::jlimit (0, juce::jmax (0, project.totalFrames() - 1), (int) (t * fps + 0.001));
    if (effects) { compositor.render (project, *v, bank, f, w, h, fetch, out, text); return; }
    auto bare = project;
    bare.style.fx.clear();
    for (auto& b : bare.blocks) b.ownFx = false;
    Compositor c;
    c.render (bare, *v, bank, f, w, h, fetch, out, text);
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
