#include "Render.h"

namespace pf
{
namespace
{
// Une video d'origine en train d'etre lue pour un plan du montage
struct Stream
{
    Proc proc;
    Frame frame;
    int index = -1, shot = -1, start = -1;
    bool dead = false;
    std::shared_ptr<Frame> still;       // photo
    int layer = 0;
};
}

void RenderJob::start (const Project& p, const Version& v, const Bank& b, const Options& o)
{
    stop();
    project = p; version = v; options = o;
    source = std::make_unique<Source>();
    source->bank.videos = b.videos;
    source->bank.shots = b.shots;
    source->bank.reindex();
    { const juce::ScopedLock sl (lock); now = {}; now.running = true; now.message = tr ("Préparation"); now.file = o.out; }
    startThread (juce::Thread::Priority::low);
}
bool RenderJob::runNow (const Project& p, const Version& v, const Bank& b, const Options& o)
{
    start (p, v, b, o);
    while (isThreadRunning()) juce::Thread::sleep (50);
    return state().ok;
}
void RenderJob::stop() { stopThread (30000); const juce::ScopedLock sl (lock); now.running = false; }
void RenderJob::say (const juce::String& m, float p) { const juce::ScopedLock sl (lock); now.message = m; if (p >= 0) now.progress = p; }

void RenderJob::run()
{
    const bool ok = work();
    const juce::ScopedLock sl (lock);
    now.running = false;
    now.ok = ok;
    now.secondsLeft = -1;
    if (ok) { now.progress = 1; now.message = tr ("Clip terminé"); }
    else if (threadShouldExit()) now.message = tr ("Rendu arrêté : il reprendra au dernier bloc fini");
}

bool RenderJob::work()
{
    const auto& bank = source->bank;
    const auto ff = ffmpegFile();
    if (! ff.existsAsFile()) { say (tr ("FFmpeg est introuvable (dossier Outils)")); return false; }
    const int total = project.totalFrames(), W = options.w, H = options.h;
    const int first = juce::jlimit (0, total, options.f0), last = options.f1 < 0 ? total : juce::jlimit (first, total, options.f1);
    if (last - first < 2 || version.clips.empty()) { say (tr ("Rien à calculer")); return false; }

    // Dossier de travail : il porte l'empreinte du montage, pour reprendre exactement la ou on s'est arrete
    project.versions.clear();
    Project print = project;
    print.name.clear();
    Project one = print;
    one.versions = { version };
    const auto id = juce::String::toHexString ((juce::JSON::toString (one.toVar(), true) + juce::String (W) + (options.text ? "t" : "-") + juce::String (first) + "-" + juce::String (last)).hashCode64());
    const auto workDir = userFolder().getChildFile ("Rendu en cours").getChildFile (id);
    if (! workDir.createDirectory()) { say (tr ("Écriture impossible dans Documents")); return false; }

    std::vector<std::pair<int, int>> parts;
    for (int a = first; a < last;)
    {
        const int b = project.blockAt (toSeconds (a) + 0.021);
        int e = b >= 0 ? toFrame (project.blocks[(size_t) b].t1) : last;
        e = juce::jlimit (a + 1, last, juce::jmax (e, a + 1));
        if (e - a > 40 * fps) e = a + 30 * fps;
        if (last - e < fps) e = last;
        parts.push_back ({ a, e });
        a = e;
    }

    const auto& clips = version.clips;
    if (std::any_of (clips.begin(), clips.end(), [] (auto& c) { return c.touch.cutout != cuNone; })) { say (tr ("Je prépare le détourage")); source->ai.loadEyes (modelFolder()); }
    bank.cutter->wait = true;
    const double began = juce::Time::getMillisecondCounterHiRes();
    int computed = 0, skipped = 0, lost = 0;
    juce::StringArray files;
    // Photos relues en pleine taille ; les dernieres restent pretes, elles reviennent souvent
    std::map<int, std::pair<int, std::shared_ptr<Frame>>> album;
    int turn = 0;
    auto photo = [&] (const Shot& s) -> std::shared_ptr<Frame>
    {
        auto& p = album[s.id];
        p.first = ++turn;
        if (p.second == nullptr)
        {
            p.second = std::make_shared<Frame>();
            const auto* v = bank.video (s.video);
            juce::String e;
            if (v == nullptr || ! readPhoto (juce::File (v->path), W, H, *p.second, e)) { ++lost; p.second->size (W, H); p.second->black(); }
            else photoCanvas (*p.second, W, H, project.wholePhotos);
        }
        const auto result = p.second;
        while (album.size() > 8) album.erase (std::min_element (album.begin(), album.end(), [] (auto& a, auto& b) { return a.second.first < b.second.first; }));
        return result;
    };
    for (size_t k = 0; k < parts.size(); ++k)
    {
        const auto file = workDir.getChildFile ("bloc_" + juce::String (k).paddedLeft ('0', 3) + ".mkv");
        files.add (file.getFullPathName());
        if (file.existsAsFile()) { skipped += parts[k].second - parts[k].first; continue; }
        const auto draft = file.withFileExtension ("tmp.mkv");
        draft.deleteFile();

        Proc encoder;
        if (! encoder.start ({ ff.getFullPathName(), "-hide_banner", "-loglevel", "error", "-y", "-f", "rawvideo", "-pix_fmt", "bgr24", "-s", juce::String (W) + "x" + juce::String (H), "-r", juce::String (fps), "-i", "-",
                               "-an", "-c:v", "libx264", "-preset", "veryfast", "-crf", "17", "-pix_fmt", "yuv420p", "-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709",
                               "-vf", "scale=out_color_matrix=bt709:out_range=tv", "-g", "50", draft.getFullPathName() }, Proc::write))
        {
            say (tr ("L'encodeur n'a pas démarré"));
            return false;
        }
        std::map<int, std::unique_ptr<Stream>> streams;
        auto open = [&] (const Compositor::Ask& a)
        {
            auto& s = streams[a.layer];
            if (s && s->shot == a.shot && s->start == a.start) return s.get();
            s = std::make_unique<Stream>();
            s->shot = a.shot; s->start = a.start; s->layer = a.layer;
            const auto* q = bank.shot (a.shot);
            if (q != nullptr && q->photo) { s->still = photo (*q); s->dead = true; return s.get(); }
            s->frame.size (W, H);
            s->frame.black();
            const auto* v = q ? bank.video (q->video) : nullptr;
            if (v == nullptr || ! juce::File (v->path).existsAsFile()) { s->dead = true; ++lost; return s.get(); }
            auto filter = frameFilter (*v, W, H);
            if (a.reverse) filter << ",trim=end_frame=" << a.span << ",reverse";
            if (! s->proc.start ({ ff.getFullPathName(), "-hide_banner", "-nostdin", "-loglevel", "error", "-threads", "2", "-ss", juce::String (toSeconds (a.start), 3), "-i", v->path, "-an", "-sn",
                                   "-vf", filter, "-frames:v", juce::String (a.span), "-f", "rawvideo", "-pix_fmt", "bgr24", "-" }, Proc::read)) { s->dead = true; ++lost; }
            return s.get();
        };
        auto fetch = [&] (const Compositor::Ask& a) -> const Frame*
        {
            auto* s = open (a);
            while (! s->dead && s->index < a.index)
            {
                if (! s->proc.readFully (s->frame.px.data(), s->frame.px.size())) { s->dead = true; if (s->index < 0) { s->frame.black(); ++lost; } break; }
                ++s->index;
            }
            return s->still ? s->still.get() : &s->frame;
        };
        auto prepare = [&] (int i)
        {   // demarre a l'avance la lecture des plans suivants : les coupes rapides ne font plus attendre
            if (i < 0 || i >= (int) clips.size()) return;
            const auto& c = clips[(size_t) i];
            if (const auto* s = bank.shot (c.shot)) open ({ i * 2, s->id, s->start + c.offset, Compositor::span (*s, c.offset, c.length(), c.speed), c.reverse, 0 });
            if (Compositor::needsOverlay (c)) if (const auto* s = bank.shot (c.overlayShot)) open ({ i * 2 + 1, s->id, s->start + c.overlayOffset, Compositor::span (*s, c.overlayOffset, c.length(), 1.0f), false, 0 });
        };
        Compositor compositor;
        Frame image;
        int current = -1;
        // les trainees ont besoin de quelques images d'elan avant le bloc
        const int run = juce::jmax (first, parts[k].first - 12);
        for (int f = run; f < parts[k].second; ++f)
        {
            if (threadShouldExit()) { encoder.kill(); draft.deleteFile(); return false; }
            const auto it = std::upper_bound (clips.begin(), clips.end(), f, [] (int x, const Clip& c) { return x < c.f0; });
            const int i = (int) (it - clips.begin()) - 1;
            if (i != current)
            {
                current = i;
                for (auto s = streams.begin(); s != streams.end();) s = s->first / 2 < i - 1 ? streams.erase (s) : std::next (s);
                for (int n = i; n <= i + 2; ++n) if (n >= 0 && n < (int) clips.size() && clips[(size_t) n].f0 < parts[k].second) prepare (n);
            }
            compositor.render (project, version, bank, f, W, H, fetch, image, options.text);
            if (f < parts[k].first) continue;
            if (! encoder.writeFully (image.px.data(), image.px.size())) { say (tr ("L'écriture du clip s'est interrompue (disque plein ?)")); encoder.kill(); draft.deleteFile(); return false; }
            ++computed;
            if ((computed % 5) == 0)
            {
                const double each = (juce::Time::getMillisecondCounterHiRes() - began) / 1000.0 / computed;
                const int done = skipped + computed;
                const juce::ScopedLock sl (lock);
                now.progress = 0.97f * (float) done / (float) (last - first);
                now.secondsLeft = each * (last - first - done);
                now.message = "Bloc " + juce::String (k + 1) + " sur " + juce::String (parts.size());
            }
        }
        streams.clear();
        if (encoder.wait() != 0 || ! draft.moveFileTo (file)) { say (tr ("L'encodeur a échoué")); return false; }
    }

    // Assemblage avec le morceau
    say ("Assemblage avec le son", 0.98f);
    juce::String list;
    for (auto& f : files) list << "file '" << f.replaceCharacter ('\\', '/').replace ("'", "'\\''") << "'\n";
    const auto listFile = workDir.getChildFile ("liste.txt");
    listFile.replaceWithText (list, false, false, "\n");
    options.out.getParentDirectory().createDirectory();
    const auto draft = options.out.getSiblingFile (options.out.getFileNameWithoutExtension() + ".en-cours.mp4");
    juce::StringArray a { ff.getFullPathName(), "-hide_banner", "-nostdin", "-loglevel", "error", "-y", "-f", "concat", "-safe", "0", "-i", listFile.getFullPathName() };
    const bool sound = juce::File (project.audio).existsAsFile();
    if (sound) a.addArray ({ "-ss", juce::String (toSeconds (first), 3), "-t", juce::String (toSeconds (last - first), 3), "-i", project.audio, "-map", "0:v:0", "-map", "1:a:0", "-c:a", "aac", "-b:a", "320k" });
    a.addArray ({ "-c:v", "copy", "-t", juce::String (toSeconds (last - first), 3), "-movflags", "+faststart", draft.getFullPathName() });
    int code = 0;
    const auto errors = Proc::runForText (a, true, &code);
    if (code != 0 || draft.getSize() < 1000) { draft.deleteFile(); say (tr ("L'assemblage a échoué : ") + errors.substring (0, 160)); return false; }
    options.out.deleteFile();
    if (! draft.moveFileTo (options.out)) { say (tr ("Le fichier final est ouvert ailleurs : ferme-le puis relance")); return false; }
    workDir.deleteRecursively();
    juce::ignoreUnused (lost);
    return true;
}
}
