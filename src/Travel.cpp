#include "Travel.h"
#include "Card.h"

namespace pf
{
static constexpr juce::int64 packEnd = 0x31474D4946504B31LL;       // la meme signature que les images allegees de la banque

// Recopie une partie des images allegees, telles quelles
static bool copyPack (const juce::File& from, int start, int length, const juce::File& to)
{
    juce::FileInputStream in (from);
    if (! in.openedOk() || in.getTotalLength() < 16) return false;
    in.setPosition (in.getTotalLength() - 16);
    const auto count = in.readInt64();
    if (in.readInt64() != packEnd || count <= 0 || count > 10000000) return false;
    const int a = juce::jlimit (0, (int) count - 1, start), b = juce::jlimit (a + 1, (int) count, start + length);
    std::vector<juce::int64> at ((size_t) (b - a + 1));
    in.setPosition (in.getTotalLength() - 16 - (count + 1 - a) * 8);
    for (auto& x : at) x = in.readInt64();
    to.getParentDirectory().createDirectory();
    to.deleteFile();
    juce::FileOutputStream out (to);
    if (! out.openedOk()) return false;
    in.setPosition (at.front());
    if (out.writeFromInputStream (in, at.back() - at.front()) != at.back() - at.front()) return false;
    for (auto x : at) out.writeInt64 (x - at.front());
    out.writeInt64 (b - a); out.writeInt64 (packEnd);
    return true;
}

bool Traveller::start (const Project& p, const Bank& bank, const juce::File& where)
{
    if (isThreadRunning()) return false;
    project = p;
    items.clear();
    std::set<int> wanted;
    for (auto& v : p.versions) for (auto& c : v.clips) { wanted.insert (c.shot); if (c.overlayShot >= 0) wanted.insert (c.overlayShot); }
    for (auto& l : p.lines) if (l.shot >= 0) wanted.insert (l.shot);
    for (int id : wanted)
    {
        const auto* s = bank.shot (id);
        const auto* v = s ? bank.video (s->video) : nullptr;
        if (v != nullptr) items.push_back ({ *v, *s, bank.family (s->family) ? bank.familyName (s->family) : juce::String() });
    }
    bankFolder = bank.folder();
    auto name = juce::File::createLegalFileName (p.name.isEmpty() ? "Clip" : p.name).trim();
    const auto folder = where.getNonexistentChildFile (name + tr (" - à emporter"), {}, false);
    const juce::ScopedLock sl (lock);
    now = {};
    now.folder = folder;
    now.total = (int) items.size() + 1;
    if (! folder.createDirectory()) { now.error = tr ("impossible d'écrire dans ce dossier"); return false; }
    now.running = true;
    startThread (juce::Thread::Priority::low);
    return true;
}

void Traveller::run()
{
    const auto dir = state().folder;
    auto fail = [&] (const juce::String& e) { const juce::ScopedLock sl (lock); now.running = false; now.error = e; };
    auto step = [&] (bool lost) { const juce::ScopedLock sl (lock); ++now.done; now.missing += lost; };

    // 1. la musique, et l'image dont le clip prend les couleurs (ses couleurs sont deja dans le projet)
    if (const juce::File m (project.audio); m.existsAsFile())
    {
        const auto to = dir.getChildFile ("Musique").getChildFile (m.getFileName());
        to.getParentDirectory().createDirectory();
        if (! m.copyFileTo (to)) { fail (tr ("la musique n'a pas pu être copiée (disque plein ?)")); return; }
        project.audio = "Musique/" + m.getFileName();
        step (false);
    }
    else step (true);

    // 2. les scenes : seulement le morceau de video utile, a l'image pres
    juce::Array<juce::var> list;
    int number = 0;
    for (auto& i : items)
    {
        if (threadShouldExit()) { dir.deleteRecursively(); fail (tr ("arrêté")); return; }
        ++number;
        const juce::File source (i.video.path);
        const auto label = juce::String (number).paddedLeft ('0', 4);
        juce::String file;
        const int lead = i.shot.photo ? 0 : juce::jmin (5, i.shot.start);        // un peu d'elan avant la scene : la relecture tombe sur les memes images
        bool ok = false;
        if (source.existsAsFile() && i.shot.photo)
        {
            file = "Photos/" + label + source.getFileExtension().toLowerCase();
            const auto to = dir.getChildFile (file);
            to.getParentDirectory().createDirectory();
            ok = source.copyFileTo (to);
        }
        else if (source.existsAsFile())
        {
            file = "Scenes/" + label + ".mp4";
            const auto to = dir.getChildFile (file);
            to.getParentDirectory().createDirectory();
            juce::StringArray a { ffmpegFile().getFullPathName(), "-hide_banner", "-nostdin", "-loglevel", "error", "-y", "-ss", juce::String (toSeconds (i.shot.start - lead), 3), "-i", i.video.path, "-map", "0:v:0", "-an", "-sn", "-dn",
                                  "-t", juce::String (toSeconds (lead + i.shot.length + 3), 3), "-vf", "setpts=if(eq(N\\,0)\\,0\\,PTS),scale=trunc(iw/2)*2:trunc(ih/2)*2,setsar=1", "-fps_mode", "passthrough", "-enc_time_base", "1:90000", "-video_track_timescale", "90000", "-c:v", "libx264", "-preset", "veryfast", "-crf", "14", "-pix_fmt", "yuv420p", "-g", "25", "-movflags", "+faststart", to.getFullPathName() };
            int code = 1;
            Proc::runForText (a, true, &code);
            ok = code == 0 && to.getSize() > 500;
        }
        ok = ok && copyPack (Bank::pack (bankFolder, i.video.id), i.shot.photo ? 0 : i.shot.start - lead, i.shot.photo ? 1 : i.shot.length + lead, dir.getChildFile ("Images").getChildFile (juce::String (number) + ".pfi"));
        if (ok)
        {
            const auto& s = i.shot;
            const auto& v = i.video;
            auto* o = new juce::DynamicObject();
            o->setProperty ("plan", s.id); o->setProperty ("fichier", file); o->setProperty ("nom", v.name); o->setProperty ("photo", v.photo); o->setProperty ("images", s.photo ? 1 : s.length + lead); o->setProperty ("a", lead); o->setProperty ("n", s.length); o->setProperty ("famille", i.family);
            o->setProperty ("cadre", juce::Array<juce::var> { v.cx, v.cy, v.cw, v.ch });
            o->setProperty ("mesures", juce::Array<juce::var> { s.light, s.motion, s.sharp, s.warmth, s.confidence });
            juce::Array<juce::var> e { s.studied, s.faces, s.focusX, s.focusY, s.focusW, s.focusH, s.dirX, s.dirY, s.shake, s.best, s.low, s.high, s.aspect };
            for (auto x : s.mean) e.add (x);
            for (auto x : s.dev) e.add (x);
            o->setProperty ("releves", e); o->setProperty ("sens", embeddingToVar (s.meaning));
            list.add (juce::var (o));
        }
        step (! ok);
    }
    auto* root = new juce::DynamicObject();
    juce::var keep (root);
    root->setProperty ("format", 1); root->setProperty ("scenes", list);
    if (! dir.getChildFile ("voyage.json").replaceWithText (juce::JSON::toString (keep, true)) || ! project.save (dir.getChildFile ("projet.pforge"))) { fail (tr ("le projet n'a pas pu être écrit (disque plein ?)")); return; }
    dir.getChildFile ("LIS-MOI.txt").replaceWithText (tr ("Pour continuer sur une autre machine : copie tout ce dossier là-bas, puis dans Picture Forge fais Projet > Ouvrir et choisis « projet.pforge ».\r\nGarde le dossier : le rendu relit les scènes qui sont dedans.\r\n"));
    const juce::ScopedLock sl (lock);
    now.running = false; now.ok = true;
}

bool Traveller::unpack (const juce::File& file, Bank& bank, Project& p, juce::String& error, int& lost)
{
    const auto dir = file.getParentDirectory();
    juce::var v;
    if (juce::JSON::parse (dir.getChildFile ("voyage.json").loadFileAsString(), v).failed() || ! v["scenes"].isArray()) { error = tr ("La liste des scènes de ce projet est illisible"); return false; }
    if (! Project::load (file, p)) { error = tr ("Ce fichier n'est pas un projet Picture Forge"); return false; }
    std::vector<Bank::Arrival> all;
    std::vector<int> old;
    int number = 0;
    for (auto& x : *v["scenes"].getArray())
    {
        Bank::Arrival a;
        const auto name = x["fichier"].toString();
        const auto place = dir.getChildFile (name);
        if (juce::File::isAbsolutePath (name) || ! place.isAChildOf (dir)) continue;
        // le numero des images est celui du fichier
        number = name.fromLastOccurrenceOf ("/", false, false).upToFirstOccurrenceOf (".", false, false).getIntValue();
        a.video.id = number; a.video.path = place.getFullPathName(); a.video.name = x["nom"].toString(); a.video.photo = (bool) x["photo"]; a.video.frames = (int) x["images"];
        a.video.duration = a.video.photo ? 0 : toSeconds (a.video.frames);
        auto f = [] (const juce::var& l, int i) { auto* q = l.getArray(); return q != nullptr && i < q->size() ? (float) (double) (*q)[i] : 0.0f; };
        const auto c = x["cadre"], m = x["mesures"], e = x["releves"];
        if (f (c, 2) > 0.1f && f (c, 3) > 0.1f) { a.video.cx = f (c, 0); a.video.cy = f (c, 1); a.video.cw = f (c, 2); a.video.ch = f (c, 3); }
        auto& s = a.shot;
        s.photo = a.video.photo; s.start = juce::jlimit (0, 5, (int) x["a"]); s.length = juce::jmax (1, (int) x["n"]);
        s.light = f (m, 0); s.motion = f (m, 1); s.sharp = f (m, 2); s.warmth = f (m, 3); s.confidence = f (m, 4);
        s.studied = f (e, 0) > .5f; s.faces = f (e, 1) > .5f; s.focusX = f (e, 2); s.focusY = f (e, 3); s.focusW = f (e, 4); s.focusH = f (e, 5); s.dirX = f (e, 6); s.dirY = f (e, 7); s.shake = f (e, 8); s.best = (int) f (e, 9);
        s.low = f (e, 10); s.high = f (e, 11); s.aspect = f (e, 12);
        for (int i = 0; i < 3; ++i) { s.mean[i] = f (e, 13 + i); s.dev[i] = f (e, 16 + i); }
        s.meaning = embeddingFromVar (x["sens"]);
        s.status = Status::ok;
        a.family = x["famille"].toString();
        all.push_back (std::move (a)); old.push_back ((int) x["plan"]);
    }
    const auto ids = bank.adopt (all, dir.getChildFile ("Images"));
    std::map<int, int> to;
    for (size_t i = 0; i < ids.size(); ++i) to[old[i]] = ids[i];
    auto change = [&] (int& id) { if (id < 0) return; const auto it = to.find (id); if (it == to.end() || it->second < 0) { id = -1; ++lost; } else id = it->second; };
    for (auto& x : p.versions) for (auto& c : x.clips) { change (c.shot); change (c.overlayShot); }
    for (auto& l : p.lines) { change (l.shot); l.family = -1; }
    p.thrown.clear();
    if (p.audio.isNotEmpty() && ! juce::File::isAbsolutePath (p.audio)) p.audio = dir.getChildFile (p.audio).getFullPathName();
    return true;
}
}
