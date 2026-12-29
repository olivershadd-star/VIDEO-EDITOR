// Essais automatiques de Picture Forge : fausses videos, faux morceau, import, montage, rendu, ecrans.
#include "../src/Pages.h"
#include <iostream>

using namespace pf;
static int failures = 0;
#define CHECK(x, ...) do { if (! (x)) { ++failures; std::cout << "ECHEC ligne " << __LINE__ << " : " #x "  " << [&] { juce::MemoryOutputStream mo; mo << __VA_ARGS__; return mo.toUTF8(); }() << std::endl; } } while (0)
static void log (const juce::String& s) { std::cout << s << std::endl; }
static juce::String ff() { return ffmpegFile().getFullPathName(); }

static bool shell (juce::StringArray a) { int c = 0; a.insert (0, ff()); a.insert (1, "-y"); a.insert (2, "-loglevel"); a.insert (3, "error"); const auto e = Proc::runForText (a, true, &c); if (c != 0) log ("ffmpeg : " + e); return c == 0; }

// Une video faite de scenes bien differentes
static juce::File makeVideo (const juce::File& dir, const juce::String& name, const juce::StringArray& scenes, double each, const juce::String& size, const juce::String& after = {})
{
    juce::StringArray a;
    for (auto& s : scenes) a.addArray ({ "-f", "lavfi", "-t", juce::String (each), "-i", s + (s.contains ("=") ? ":" : "=") + "s=" + size + ":r=30" });
    juce::String f;
    for (int i = 0; i < scenes.size(); ++i) f << "[" << i << ":v]setsar=1,format=yuv420p[v" << i << "];";
    for (int i = 0; i < scenes.size(); ++i) f << "[v" << i << "]";
    f << "concat=n=" << scenes.size() << ":v=1:a=0" << (after.isEmpty() ? juce::String() : "," + after) << "[o]";
    const auto out = dir.getChildFile (name);
    a.addArray ({ "-filter_complex", f, "-map", "[o]", "-c:v", "libx264", "-preset", "ultrafast", "-pix_fmt", "yuv420p", out.getFullPathName() });
    CHECK (shell (a), name);
    return out;
}

static juce::AudioBuffer<float> makeMusic (double bpm, double offset, std::vector<double>& bounds)
{   // intro 16 temps, couplet 32, break 16, refrain 32, fin 16
    const double beat = 60 / bpm;
    const int parts[] { 16, 32, 16, 32, 16 };
    int beats = 0;
    for (auto p : parts) { bounds.push_back (offset + beats * beat); beats += p; }
    const int n = (int) ((offset + beats * beat + .5) * 44100);
    juce::AudioBuffer<float> b (2, n);
    b.clear();
    juce::Random r (3);
    auto add = [&] (int i, float v) { if (i >= 0 && i < n) { b.addSample (0, i, v); b.addSample (1, i, v); } };
    int k = 0;
    for (int s = 0; s < 5; ++s)
        for (int q = 0; q < parts[s]; ++q, ++k)
        {
            const int at = (int) ((offset + k * beat) * 44100), len = (int) (beat * 44100);
            const bool kick = s == 1 || s == 3, full = s == 3;
            if (kick) for (int i = 0; i < 9000; ++i) add (at + i, .7f * std::exp (-i / 2600.f) * std::sin (6.283f * (48.f * i / 44100.f + 2.2f * (1 - std::exp (-i / 700.f)))));
            if (full) for (int h = 0; h < 4; ++h) for (int i = 0; i < 1500; ++i) add (at + h * len / 4 + i, .16f * std::exp (-i / 380.f) * (r.nextFloat() * 2 - 1));
            const float pad = s == 0 || s == 4 ? .05f : (s == 2 ? .07f : .1f);
            for (int i = 0; i < len; ++i) { const float t = (at + i) / 44100.f; add (at + i, pad * (std::sin (6.283f * 110 * t) + .6f * std::sin (6.283f * 164.8f * t) + (full ? .5f * std::sin (6.283f * 880 * t) : 0))); }
        }
    return b;
}
static void writeWav (const juce::File& f, const juce::AudioBuffer<float>& b)
{
    f.deleteFile();
    juce::WavAudioFormat w;
    std::unique_ptr<juce::AudioFormatWriter> o (w.createWriterFor (new juce::FileOutputStream (f), 44100, 2, 24, {}, 0));
    o->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

struct Kit { juce::File dir; std::vector<juce::File> videos, photos; juce::File music; std::vector<double> bounds; };
static Kit makeKit (const juce::File& root)
{
    Kit k;
    k.dir = root;
    root.createDirectory();
    const auto v = root.getChildFile (tr ("Vidéos d'essai (é & 100%)"));      // nom volontairement penible
    v.createDirectory();
    const juce::String M = "mandelbrot=maxiter=60", T = "testsrc2", L = "life=mold=10:ratio=.2:death_color=#C83232:life_color=#00ff00", C = "cellauto=rule=30", S = "smptebars", G = "gradients=c0=red:c1=blue:speed=.05", Y = "yuvtestsrc", H = "haldclutsrc=level=4";
    k.videos.push_back (makeVideo (v, "usine rouge.mp4", { G, T, C, S }, 3, "640x360"));
    k.videos.push_back (makeVideo (v, "bandes noires.mp4", { T, M, L }, 4, "640x360", "scale=640:272,pad=640:360:0:44"));
    k.videos.push_back (makeVideo (v, "vertical.mp4", { L, T, G }, 3, "360x640"));
    k.videos.push_back (makeVideo (v, tr ("machine été.mkv"), { C, M }, 14, "1280x720"));
    k.videos.push_back (makeVideo (v, "noir puis image.mp4", { "color=c=black", S, "color=c=0x303030" }, 2, "640x360"));
    auto still = [&] (const juce::String& name, const juce::String& source, const juce::String& after = {})
    {
        const auto f = v.getChildFile (name);
        juce::StringArray a { "-f", "lavfi", "-i", source, "-frames:v", "1" };
        if (after.isNotEmpty()) a.addArray ({ "-vf", after });
        a.add (f.getFullPathName());
        CHECK (shell (a), name);
        k.photos.push_back (f);
        return f;
    };
    still (tr ("paysage été.jpg"), "testsrc2=s=1600x1000");
    still ("portrait.png", "mandelbrot=s=900x1400:maxiter=60");
    const auto turned = still ("telephone couche.jpg", "smptehdbars=s=1200x800");
    still ("panorama.webp", "gradients=s=3000x500:c0=orange:c1=navy:n=2", "drawgrid=w=60:h=60:t=4");
    still ("petite.bmp", "testsrc=s=320x240");
    still ("toute noire.jpg", "color=c=black:s=800x600");
    still ("trou.png", "testsrc2=s=800x600", "format=rgba,colorchannelmixer=aa=0");
    {   // note "appareil tourne" dans le JPEG, comme un telephone
        juce::MemoryBlock d;
        turned.loadFileAsData (d);
        const juce::uint8 exif[] { 0xff, 0xe1, 0, 34, 'E', 'x', 'i', 'f', 0, 0, 'M', 'M', 0, 42, 0, 0, 0, 8, 0, 1, 1, 0x12, 0, 3, 0, 0, 0, 1, 0, 6, 0, 0, 0, 0, 0, 0 };
        d.insert (exif, sizeof (exif), 2);
        turned.replaceWithData (d.getData(), d.getSize());
    }
    k.music = root.getChildFile ("morceau d'essai.wav");
    writeWav (k.music, makeMusic (132, .37, k.bounds));
    return k;
}

static void testMusic (const Kit& k)
{
    log ("- morceau");
    juce::AudioBuffer<float> b;
    juce::String e;
    CHECK (readAudio (k.music, b, e), e);
    Project p;
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    analyseMusic (b, 44100, p);
    log ("  analyse en " + juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 0) + " ms ; " + juce::String (p.bpm, 3) + " BPM, premier temps " + juce::String (p.firstBeat, 3) + ", " + juce::String (p.kicks.size()) + " kicks");
    CHECK (std::abs (p.bpm - 132) < .05, p.bpm);
    double d = std::fmod (p.firstBeat - .37 + 10 * p.beatLength(), p.beatLength());
    d = juce::jmin (d, p.beatLength() - d);
    CHECK (d < .03, d);
    CHECK (std::abs ((int) p.kicks.size() - 64) <= 3, (int) p.kicks.size());
    juce::String s;
    for (auto& q : p.blocks) s << "  " << blockName (q.type) << " " << juce::String (q.t0, 2) << " (" << juce::String (q.intensity, 2) << ")";
    log (s);
    CHECK (p.blocks.size() == 5, (int) p.blocks.size());
    for (size_t i = 1; i < k.bounds.size() && i < p.blocks.size(); ++i) CHECK (std::abs (p.blocks[i].t0 - k.bounds[i]) < .1, p.blocks[i].t0 << " / " << k.bounds[i]);
    if (p.blocks.size() == 5) { CHECK (p.blocks[0].type == bIntro, ""); CHECK (p.blocks[1].type == bVerse, blockName (p.blocks[1].type)); CHECK (p.blocks[2].type == bBreak, ""); CHECK (p.blocks[3].type == bChorus || p.blocks[3].type == bDrop, ""); CHECK (p.blocks[4].type == bEnd, ""); CHECK (p.blocks[3].intensity > p.blocks[1].intensity, ""); }
    CHECK (std::abs (p.kickAt (p.kicks[3] + .01) - 1) < .15, p.kickAt (p.kicks[3] + .01));
    // aller-retour du projet
    p.lines.push_back ({ tr ("l'été « brûlé »"), 3, 5, 2, -1 });
    p.style = factoryStyles()[4];
    const auto f = k.dir.getChildFile ("essai.pforge");
    CHECK (p.save (f), "");
    Project q;
    CHECK (Project::load (f, q), "");
    CHECK (juce::JSON::toString (p.toVar()) == juce::JSON::toString (q.toVar()), "");
    rebuildGrid (q, 66);
    CHECK (std::abs (q.bpm - 66) < .001, "");
}

static void testBank (Kit& k, Bank& bank)
{
    log ("- banque");
    for (size_t i = 0; i < k.videos.size(); ++i)
    {
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto r = Importer::read (k.videos[i], bank.newVideoId(), bank.folder(), bank.ai, {});
        CHECK (r.error.isEmpty(), r.error);
        juce::String s;
        for (auto& q : r.shots) s << " " << q.start << "+" << q.length << juce::String (q.status == Status::ok ? "" : (q.status == Status::verify ? "?" : "x"));
        log ("  " + k.videos[i].getFileName() + " : " + juce::String (r.video.frames) + " images en " + juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 0) + " ms, cadre " + juce::String (r.video.cy, 3) + "/" + juce::String (r.video.ch, 3) + ", plans" + s);
        if (i == 0) { CHECK (r.shots.size() == 4, (int) r.shots.size()); if (r.shots.size() == 4) CHECK (std::abs (r.shots[1].start - 76) <= 2, r.shots[1].start); }
        if (i == 1) { CHECK (std::abs (r.video.ch - .755f) < .04f, r.video.ch); CHECK (r.video.cw > .97f, r.video.cw); }
        if (i == 3) CHECK (r.shots.size() >= 4, "les plans longs doivent etre partages : " << (int) r.shots.size());
        if (i == 4) CHECK (std::any_of (r.shots.begin(), r.shots.end(), [] (auto& q) { return q.status == Status::rejected; }), "");
        bank.add (std::move (r));
    }
    CHECK (! bank.families.empty(), "");
    for (auto& s : bank.shots) if (bank.usable (s)) CHECK (bank.family (s.family) != nullptr, s.id);
    Frame f;
    CHECK (bank.frame (bank.shots[0].video, bank.shots[0].middle(), f) && f.w == proxyW && f.h == proxyH, "");
    const auto n = bank.shots.size();
    bank.save();
    Bank again (bank.ai);
    again.load();
    CHECK (again.shots.size() == n && again.videos.size() == bank.videos.size() && again.families.size() == bank.families.size(), "");
    const int fam = bank.createFamily ("Essai");
    bank.moveShot (bank.shots[0].id, fam);
    bank.sortIntoFamilies (true);
    CHECK (bank.shots[0].family == fam, "un plan range a la main ne doit pas bouger");
    for (auto& s : bank.shots) if (bank.usable (s)) CHECK (bank.family (s.family) != nullptr, s.id);
    CHECK (! bank.search ("machine", -1).empty(), "");
}

static void covers (const Version& v, int total)
{
    int at = 0;
    for (auto& c : v.clips) { CHECK (c.f0 == at, c.f0 << " / " << at); CHECK (c.f1 > c.f0, ""); at = c.f1; }
    CHECK (at == total, at << " / " << total);
}

static void testEngine (const Kit& k, Bank& bank, Project& p)
{
    log ("- montage");
    juce::AudioBuffer<float> b;
    juce::String e;
    readAudio (k.music, b, e);
    analyseMusic (b, 44100, p);
    p.audio = k.music.getFullPathName();
    p.name = "Essai";
    p.lines = { { "les murs respirent", 8.2, 11, -1, -1 }, { "la machine avale le jour", 12.1, 15.5, bank.shots[1].id, -1 }, { "(tout noir)", 23, 26, -1, -1 }, { "rien ne s'arrete", 30.2, 33, -1, -1 } };
    for (auto& s : factoryStyles())
    {
        p.style = s;
        Engine en (bank, p);
        int least = 1 << 30, most = 0;
        for (int i = 0; i < 25; ++i)
        {
            const auto v = en.make (100 + i, i % 3);
            covers (v, p.totalFrames());
            least = juce::jmin (least, (int) v.clips.size()); most = juce::jmax (most, (int) v.clips.size());
            for (auto& c : v.clips) if (c.shot >= 0) { const auto* q = bank.shot (c.shot); CHECK (q != nullptr, ""); if (q) CHECK (c.offset >= 0 && c.offset < q->length, ""); }
        }
        log ("  " + s.name + " : " + juce::String (least) + " a " + juce::String (most) + " plans");
    }
    p.style = factoryStyles()[0];
    Engine en (bank, p);
    auto v = en.make (7, 0);
    CHECK (juce::JSON::toString (Project (p).toVar()) == juce::JSON::toString (p.toVar()), "");
    const auto same = en.make (7, 0);
    CHECK (same.clips.size() == v.clips.size(), "meme tirage = meme montage");
    bool found = false, black = false;
    for (auto& c : v.clips) { found = found || (c.shot == bank.shots[1].id && std::abs (toSeconds (c.f0) - 12.1) < .3); black = black || (c.shot < 0 && std::abs (toSeconds (c.f0) - 23) < .3); }
    CHECK (found, "l'image choisie pour une phrase doit etre posee"); CHECK (black, "la note (tout noir) doit donner du noir");
    // verrou
    const int L = (int) v.clips.size() / 2;
    v.clips[(size_t) L].locked = true;
    const auto keep = v.clips[(size_t) L];
    const auto w = en.make (99, 0, &v);
    covers (w, p.totalFrames());
    CHECK (std::any_of (w.clips.begin(), w.clips.end(), [&] (auto& c) { return c.locked && c.f0 == keep.f0 && c.f1 == keep.f1 && c.shot == keep.shot && c.offset == keep.offset; }), "");
    // un seul bloc
    const int a = toFrame (p.blocks[2].t0), z = toFrame (p.blocks[2].t1);
    const auto x = en.make (55, 0, &w, a, z);
    covers (x, p.totalFrames());
    for (auto& c : w.clips) if (c.f1 <= a) CHECK (std::any_of (x.clips.begin(), x.clips.end(), [&] (auto& q) { return q.f0 == c.f0 && q.shot == c.shot; }), "");
    // plan jete
    p.thrown.insert (bank.shots[2].id);
    const auto y = Engine (bank, p).make (5, 0);
    for (auto& c : y.clips) CHECK (c.shot != bank.shots[2].id || c.shot < 0, "");
    p.thrown.clear();
    CHECK (en.suggestions ("la machine", 4, 0).size() == 4, "");
    juce::StringArray good, watch;
    log ("  " + Engine::check (bank, p, v, good, watch) + " | " + good.joinIntoString (" ; ") + " | " + watch.joinIntoString (" ; "));
    p.versions = { v, en.make (8, 1), en.make (9, 2) };
}

static double seconds (const juce::File& f) { int c; const auto s = Proc::runForText ({ ff(), "-hide_banner", "-i", f.getFullPathName() }, true, &c).fromFirstOccurrenceOf ("Duration: ", false, false); return s.substring (3, 5).getDoubleValue() * 60 + s.substring (6, 11).getDoubleValue(); }

static void testRender (App& app, const juce::File& out)
{
    log ("- rendu");
    auto& p = app.project;
    // vitesse de l'apercu
    Frame f;
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    const int n = 200;
    for (int i = 0; i < n; ++i) app.preview (18 + i / 25.0, f);
    log ("  apercu : " + juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / n, 1) + " ms par image");
    // chaque effet doit changer l'image, sans planter
    auto keep = p.style.fx;
    p.style.fx.clear();
    Frame plain;
    app.preview (34.2, plain, false);
    for (int i = 0; i < numFx; ++i)
    {
        p.style.fx = { { i, 1, 0 } };
        double diff = 0;
        for (double t : { 34.2, 35.0, 36.3, 18.4 })
        {
            Frame a, b;
            app.preview (t - .04, a, false); app.preview (t, a, false);
            p.style.fx.clear(); app.preview (t, b, false); p.style.fx = { { i, 1, 0 } };
            for (size_t q = 0; q < a.px.size(); q += 7) diff += std::abs ((int) a.px[q] - b.px[q]);
        }
        CHECK (diff > 1000, fxName (i) << " " << diff);
    }
    p.style.fx = keep;
    RenderJob job;
    RenderJob::Options o;
    o.w = 1280; o.h = 720; o.f0 = toFrame (12); o.f1 = toFrame (22);
    o.out = out.getChildFile (tr ("essai rendu é.mp4"));
    const auto t1 = juce::Time::getMillisecondCounterHiRes();
    CHECK (job.runNow (p, p.versions[0], app.bank, o), job.state().message);
    log ("  10 s en 720p calculees en " + juce::String ((juce::Time::getMillisecondCounterHiRes() - t1) / 1000, 1) + " s ; duree du fichier " + juce::String (seconds (o.out), 2));
    CHECK (std::abs (seconds (o.out) - 10) < .1, seconds (o.out));
    // l'image du rendu doit etre celle de l'apercu
    for (double at : { 1.0, 3.3, 6.0, 8.7 })
    {
        Proc r;
        Frame q;
        q.size (proxyW, proxyH);
        CHECK (r.start ({ ff(), "-nostdin", "-loglevel", "error", "-ss", juce::String (at - .02), "-i", o.out.getFullPathName(), "-frames:v", "1", "-vf", "scale=480:270:in_color_matrix=bt709", "-f", "rawvideo", "-pix_fmt", "bgr24", "-" }, Proc::read) && r.readFully (q.px.data(), q.px.size()), "");
        r.wait();
        double best = 1e9;
        int shift = 0;
        for (int k = -2; k <= 2; ++k)
        {
            app.preview (12 + at + k / 25.0, f);
            double d = 0;
            for (size_t i = 0; i < f.px.size(); ++i) d += std::abs ((int) f.px[i] - q.px[i]);
            if (d / f.px.size() < best) { best = d / f.px.size(); shift = k; }
        }
        CHECK (std::abs (shift) <= 1 || best < 12, "decalage de " << shift << " image(s)");
        log ("  ecart apercu / rendu a " + juce::String (at) + " s : " + juce::String (best, 1) + " sur 255, decalage " + juce::String (shift));
        app.preview (12 + at + shift / 25.0, f);
        for (auto* z : { &f, &q }) { juce::FileOutputStream s (out.getChildFile ("compare-" + juce::String (at) + (z == &f ? "-apercu.png" : "-rendu.png"))); s.setPosition (0); s.truncate(); juce::PNGImageFormat().writeImageToStream (z->toImage(), s); }
        CHECK (best < 40, best);
    }
}

static void snapshots (App& app, const juce::File& out)
{
    log ("- ecrans");
    MainView v (app);
    app.selectedShot = app.bank.shots[1].id; app.selectedLine = 1; app.selectedBlock = 3;
    app.player.setPosition (18.3);
    app.project.versions[0].clips[4].locked = true;
    for (auto size : { juce::Point<int> (1360, 800), juce::Point<int> (1700, 800), juce::Point<int> (1360, 1000) })
        for (int i = 0; i < 5; ++i)
        {
            v.setSize (size.x, size.y);
            v.showPage (i);
            v.refresh();
            const auto im = v.createComponentSnapshot (v.getLocalBounds(), true, 1.0f);
            const auto f = out.getChildFile ("ecran-" + juce::String (i + 1) + juce::String (size.x > 1400 ? "-large" : (size.y > 900 ? "-haut" : "")) + ".png");
            f.deleteFile();
            juce::FileOutputStream s (f);
            juce::PNGImageFormat().writeImageToStream (im, s);
            // rien ne doit deborder
            std::function<void (juce::Component&)> look = [&] (juce::Component& c)
            {
                for (auto* k : c.getChildren())
                {
                    if (! k->isVisible()) continue;
                    if (dynamic_cast<juce::Viewport*> (&c) == nullptr && dynamic_cast<juce::Viewport*> (c.getParentComponent()) == nullptr && k->getWidth() > 0)
                        CHECK (c.getLocalBounds().expanded (1).contains (k->getBounds()), "ecran " << i + 1 << " " << size.x << "x" << size.y << " : " << k->getName() << " " << k->getBounds().toString() << " dans " << c.getLocalBounds().toString());
                    if (auto* b = dynamic_cast<juce::TextButton*> (k); b && ! b->getButtonText().contains ("\n"))
                    {
                        const float need = juce::GlyphArrangement::getStringWidth (Pal::sans (12.5f), b->getButtonText());
                        const int linesOk = b->getHeight() >= 34 ? 2 : 1;
                        CHECK (need * .8f <= (b->getWidth() - 10) * linesOk, "bouton trop etroit : " << b->getButtonText() << " " << b->getWidth());
                    }
                    if (dynamic_cast<juce::TextEditor*> (k) == nullptr && dynamic_cast<juce::ListBox*> (k) == nullptr && dynamic_cast<juce::ComboBox*> (k) == nullptr) look (*k);
                }
            };
            look (*v.getChildComponent (i));
        }
}

static void testAi (Ai& ai, const juce::File& folder)
{
    log ("- IA");
    CHECK (ai.ready(), ai.error());
    if (! ai.ready()) return;
    const auto ref = juce::JSON::parse (folder.getChildFile ("verification.json").loadFileAsString());
    double worst = 1;
    if (auto* a = ref["phrases"].getArray())
        for (auto& x : *a)
        {
            const auto t = x["texte"].toString();
            const auto ids = ai.tokens (t);
            juce::String mine, theirs;
            for (auto i : ids) mine << juce::String (i) << " ";
            for (auto& i : *x["mots"].getArray()) theirs << i.toString() << " ";
            CHECK (mine == theirs, t << "\n   ici    : " << mine << "\n   modele : " << theirs);
            Embedding e;
            for (auto& i : *x["sens"].getArray()) e.push_back ((float) (double) i);
            normalise (e);
            worst = juce::jmin (worst, (double) dot (e, ai.text (t)));
        }
    log ("  phrases : accord avec le modele d'origine " + juce::String (worst, 4));
    CHECK (worst > .97, worst);
    if (auto* a = ref["images"].getArray())
    {
        for (auto& x : *a)
        {
            const auto im = juce::ImageFileFormat::loadFrom (folder.getChildFile (x["fichier"].toString()));
            CHECK (im.isValid(), x["fichier"].toString());
            const auto f = Frame::from (im);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const auto e = ai.image (f.px.data(), f.w, f.h, f.w * 3);
            const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
            Embedding r;
            for (auto& i : *x["sens"].getArray()) r.push_back ((float) (double) i);
            normalise (r);
            const auto d = dot (e, r);
            float best = -1;
            juce::String name;
            for (auto& w : *x["choix"].getArray()) { const float s = dot (e, ai.text (w.toString())); if (s > best) { best = s; name = w.toString(); } }
            log ("  " + x["fichier"].toString() + " : accord " + juce::String (d, 3) + ", " + juce::String (ms, 0) + " ms, vu comme : " + name);
            CHECK (d > .9, d);
            CHECK (name == x["attendu"].toString(), name << " au lieu de " << x["attendu"].toString());
        }
    }
}

static void testPhotos (const Kit& k, const juce::File& home)
{
    log ("- photos");
    setUserFolderForTests (home.getSiblingFile ("Documents photos"));
    userFolder().deleteRecursively();
    App app;
    std::vector<ImportResult> all;
    for (size_t i = 0; i < k.photos.size(); ++i)
    {
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto r = Importer::readStill (k.photos[i], app.bank.newVideoId(), app.bank.folder(), app.ai);
        CHECK (r.error.isEmpty() && r.shots.size() == 1, k.photos[i].getFileName() << " " << r.error);
        const auto im = [&] { juce::FileInputStream in (Bank::pack (app.bank.folder(), r.video.id)); return juce::JPEGImageFormat().decodeImage (in); }();
        log ("  " + k.photos[i].getFileName() + " : " + juce::String (im.getWidth()) + "x" + juce::String (im.getHeight()) + " en " + juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 0) + " ms" + (r.shots[0].status == Status::ok ? juce::String() : ", " + r.shots[0].reason));
        CHECK (im.getWidth() >= 620 && im.getHeight() >= 348, "la photo doit couvrir l'ecran");
        if (i == 2) CHECK (im.getHeight() > im.getWidth(), "photo de telephone a redresser");
        if (i >= 5) CHECK (r.shots[0].status == Status::rejected, k.photos[i].getFileName());
        all.push_back (std::move (r));
    }
    app.bank.addMany (std::move (all));
    CHECK (app.bank.shots.size() == k.photos.size() && app.bank.shots[0].photo, "");
    app.bank.load();
    CHECK (app.bank.shots[0].photo && app.bank.shots[0].length == photoLength, "relecture de la banque");
    // photo entiere : l'ecran est rempli, le centre montre la photo
    Frame f;
    CHECK (app.bank.frame (app.bank.shots[1].video, 0, f), "");
    auto w = f;
    photoCanvas (w, proxyW, proxyH, true);
    CHECK (w.w == proxyW * 13 / 10 && w.h == proxyH * 13 / 10, w.w << "x" << w.h);
    photoCanvas (f, proxyW, proxyH, false);
    CHECK (f.h > f.w, "");

    juce::AudioBuffer<float> b;
    juce::String e;
    readAudio (k.music, b, e);
    analyseMusic (b, 44100, app.project);
    app.project.audio = k.music.getFullPathName();
    // un clip sans une seule video
    int bursts = 0;
    for (auto& s : factoryStyles())
        for (int i = 0; i < 12; ++i)
        {
            app.project.style = s;
            const auto v = Engine (app.bank, app.project).make (300 + i, i % 3);
            covers (v, app.project.totalFrames());
            for (auto& c : v.clips) { if (c.shot >= 0) CHECK (c.move != mvNone && ! c.reverse, "toute photo doit bouger"); bursts += c.why.startsWith ("rafale"); }
        }
    // le potard PHOTOS, avec les deux sortes d'images
    for (int i = 0; i < 4; ++i) app.bank.add (Importer::read (k.videos[(size_t) i], app.bank.newVideoId(), app.bank.folder(), app.ai, {}));
    app.project.style = factoryStyles()[0];
    float part[3] {};
    for (int q = 0; q < 3; ++q)
    {
        app.project.style.knobs[kPhotos] = q * .5f;
        int photos = 0, films = 0;
        for (int i = 0; i < 20; ++i)
        {
            const auto v = Engine (app.bank, app.project).make (500 + i, 0);
            covers (v, app.project.totalFrames());
            for (auto& c : v.clips) if (const auto* s = app.bank.shot (c.shot)) { (s->photo ? photos : films) += 1; if (! s->photo) CHECK (c.offset + (int) (c.length() * c.speed) <= s->length + 2, "video figee"); }
        }
        part[q] = (float) photos / (float) juce::jmax (1, photos + films);
    }
    log ("  part de photos selon le potard : " + juce::String (part[0], 2) + " / " + juce::String (part[1], 2) + " / " + juce::String (part[2], 2) + " ; rafales : " + juce::String (bursts));
    CHECK (part[0] < .001f && part[1] > .1f && part[1] < .7f && part[2] > .999f, "");
    // chaque mouvement bouge, sans a-coup dans les plans lents
    Version v;
    Clip c;
    c.f0 = 0; c.f1 = 200; c.shot = app.bank.shots[0].id; c.moveAmount = .5f; c.aimX = .3f; c.aimY = -.3f;
    app.project.style.fx.clear();
    app.project.lines.clear();
    for (int whole = 0; whole < 2; ++whole)
        for (int s : { 0, 1 })
            for (int m = mvIn; m < numMoves; ++m)
            {
                c.move = m; c.shot = app.bank.shots[(size_t) s].id;
                v.clips = { c };
                app.project.versions = { v }; app.project.current = 0; app.project.wholePhotos = whole;
                Frame x, y;
                double total = 0, worst = 0;
                app.preview (1.2, x);
                for (int i = 1; i < 60; ++i)
                {
                    app.preview (1.2 + i / 25.0, y);
                    double d = 0;
                    for (size_t q = 0; q < x.px.size(); q += 5) d += std::abs ((int) x.px[q] - y.px[q]);
                    d /= (double) x.px.size() / 5;
                    total += d; worst = juce::jmax (worst, d);
                    std::swap (x, y);
                }
                CHECK (total > 5, "mouvement " << m << " immobile");
                if (m != mvPunch) CHECK (worst < 14, "mouvement " << m << " saccade : " << worst);
            }
    // le rendu montre la meme chose que l'apercu
    app.project.style = factoryStyles()[0];
    app.project.style.fx = { { fxContrast, .5f, 0 } };
    app.project.style.knobs[kPhotos] = 1;
    app.project.wholePhotos = true;
    app.project.versions = { Engine (app.bank, app.project).make (12, 0) };
    RenderJob job;
    RenderJob::Options o;
    o.w = 1920; o.h = 1080; o.f0 = 0; o.f1 = 200; o.out = home.getSiblingFile ("photos.mp4");
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    CHECK (job.runNow (app.project, app.project.versions[0], app.bank, o), job.state().message);
    log ("  8 s en 1080p calculees en " + juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000, 1) + " s");
    for (double at : { 2.0, 5.5, 7.5 })
    {
        Proc p;
        Frame q;
        q.size (proxyW, proxyH);
        CHECK (p.start ({ ff(), "-nostdin", "-loglevel", "error", "-ss", juce::String (at - .02), "-i", o.out.getFullPathName(), "-frames:v", "1", "-vf", "scale=480:270:flags=area:in_color_matrix=bt709", "-f", "rawvideo", "-pix_fmt", "bgr24", "-" }, Proc::read) && p.readFully (q.px.data(), q.px.size()), "");
        p.wait();
        app.preview (at, f);
        double d = 0;
        for (size_t i = 0; i < f.px.size(); ++i) d += std::abs ((int) f.px[i] - q.px[i]);
        log ("  ecart apercu / rendu a " + juce::String (at) + " s : " + juce::String (d / f.px.size(), 1));
        CHECK (d / f.px.size() < 14, d / f.px.size());
        for (auto* z : { &f, &q }) { juce::FileOutputStream s (home.getSiblingFile ("photo-" + juce::String (at) + (z == &f ? "-apercu.png" : "-rendu.png"))); s.setPosition (0); s.truncate(); juce::PNGImageFormat().writeImageToStream (z->toImage(), s); }
    }
    app.dirty = false;
}

static void testLikeUser (const Kit& k, const juce::File& home)
{   // le trajet complet, comme avec la souris : deposer, ecouter, tirer, jeter, annuler, enregistrer, rouvrir, rendre
    log ("- trajet complet");
    setUserFolderForTests (home.getSiblingFile ("Documents trajet"));
    userFolder().deleteRecursively();
    App app;
    MainView v (app);
    v.setSize (1360, 800);
    auto wait = [] (std::function<bool()> done, int seconds) { const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) seconds * 1000; while (! done() && juce::Time::getMillisecondCounter() < end) juce::MessageManager::getInstance()->runDispatchLoopUntil (20); return done(); };
    juce::StringArray files { k.videos[0].getFullPathName(), k.videos[1].getFullPathName(), k.videos[2].getFullPathName(), k.dir.getChildFile ("pas une video.mp4").getFullPathName() };
    juce::File (files[3]).replaceWithText ("rien");
    for (auto& f : k.photos) files.add (f.getFullPathName());
    v.filesDropped (files, 0, 0);
    CHECK (wait ([&] { return ! app.importer.busy() && app.bank.videos.size() == 3 + k.photos.size(); }, 240), (int) app.bank.videos.size());
    CHECK (app.importer.state().failed == 1, app.importer.state().failed);
    app.importer.add (files);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
    CHECK (app.bank.videos.size() == 3 + k.photos.size(), "une video deja la ne doit pas revenir");
    v.filesDropped ({ k.music.getFullPathName() }, 0, 0);
    CHECK (wait ([&] { return app.project.duration > 10; }, 60), "");
    CHECK (app.player.length() > 10, "");
    app.drawVersions();
    CHECK (app.project.versions.size() == 3, "");
    covers (app.project.versions[0], app.project.totalFrames());
    const int n = (int) app.project.versions[0].clips.size(), old = app.project.versions[0].clips[2].shot;
    app.throwClip (2);
    CHECK (app.project.thrown.count (old) == 1 || old < 0, "");
    app.lockClip (3, true);
    app.redrawBlock (1); covers (*app.project.version(), app.project.totalFrames());
    app.redrawAll(); covers (*app.project.version(), app.project.totalFrames());
    for (int i = 0; i < 4; ++i) app.undo();
    CHECK ((int) app.project.versions[0].clips.size() == n && app.project.versions[0].clips[2].shot == old && app.project.thrown.empty(), "annuler");
    app.redo();
    for (int i = 0; i < 5; ++i) { v.showPage (i); juce::MessageManager::getInstance()->runDispatchLoopUntil (150); }
    app.saveStyle ("Mon style");
    CHECK (app.styles.size() == factoryStyles().size() + 1, "");
    const auto f = app.projectsFolder().getChildFile (tr ("Mon clip à moi.pforge"));
    CHECK (app.saveProject (f), "");
    const auto shots = app.project.versions[1].clips.size();
    app.newProject();
    CHECK (app.project.versions.empty(), "");
    app.openProject (f);
    CHECK (wait ([&] { return app.player.length() > 10; }, 60), "");
    CHECK (app.project.versions.size() == 3 && app.project.versions[1].clips.size() == shots, "");
    RenderJob::Options o;
    o.w = 640; o.h = 360;
    o.out = home.getSiblingFile ("trajet.mp4");
    app.job.start (app.project, *app.project.version(), app.bank, o);
    CHECK (wait ([&] { return app.job.state().progress > .3f; }, 200), "");
    app.job.stop();                                            // coupure de courant : le rendu doit reprendre
    CHECK (! app.job.state().ok, "");
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    CHECK (app.job.runNow (app.project, *app.project.version(), app.bank, o), app.job.state().message);
    log ("  clip entier de " + juce::String (seconds (o.out), 2) + " s, reprise terminee en " + juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000, 1) + " s");
    CHECK (std::abs (seconds (o.out) - app.project.duration) < .1, seconds (o.out) << " / " << app.project.duration);
    app.bank.removeVideo (app.bank.videos[0].id);
    CHECK (app.bank.videos.size() == 2 + k.photos.size(), "");
    app.drawVersions();
    covers (app.project.versions[0], app.project.totalFrames());
    app.dirty = false;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::ArgumentList args (argc, argv);
    const auto out = juce::File::getCurrentWorkingDirectory().getChildFile (args.size() > 0 ? args[0].text : juce::String ("essais"));
    out.createDirectory();
    const auto home = out.getChildFile ("Documents d'essai");
    home.deleteRecursively();
    setUserFolderForTests (home);
    if (! ffmpegFile().existsAsFile()) { log ("FFmpeg introuvable : " + ffmpegFile().getFullPathName()); return 2; }
    Look look;
    juce::LookAndFeel::setDefaultLookAndFeel (&look);
    {
        const auto demo = args.getValueForOption ("--demo");         // photos d'ecran avec une banque choisie
        auto kit = makeKit (out.getChildFile ("matiere"));
        if (demo.isNotEmpty())
        {
            kit.videos.clear();
            for (auto& f : juce::File::getCurrentWorkingDirectory().getChildFile (demo).findChildFiles (juce::File::findFiles, false, "*.mp4")) kit.videos.push_back (f);
            App app;
            for (auto& f : kit.videos) app.bank.add (Importer::read (f, app.bank.newVideoId(), app.bank.folder(), app.bank.ai, {}));
            for (auto& f : juce::File::getCurrentWorkingDirectory().getChildFile (demo).findChildFiles (juce::File::findFiles, false, "*.jpg")) app.bank.add (Importer::readStill (f, app.bank.newVideoId(), app.bank.folder(), app.bank.ai));
            for (auto& s : app.bank.shots)
            {
                s.status = Status::ok; s.family = -1;
                const auto n = app.bank.video (s.video)->name.upToFirstOccurrenceOf (" ", false, false);
                for (auto& f : app.bank.families) if (f.name == n) s.family = f.id;
                if (s.family < 0) s.family = app.bank.createFamily (n);
                s.confidence = .5f + .04f * (float) (s.id % 11);
            }
            app.bank.families.erase (std::remove_if (app.bank.families.begin(), app.bank.families.end(), [&] (auto& f) { return app.bank.countIn (f.id) == 0; }), app.bank.families.end());
            juce::AudioBuffer<float> b; juce::String e;
            readAudio (kit.music, b, e);
            analyseMusic (b, 44100, app.project);
            app.project.audio = kit.music.getFullPathName(); app.project.name = "Clip d'essai";
            app.project.lines = { { "les murs respirent", 8.2, 11, -1, -1 }, { "la machine avale le jour", 14.4, 18.9, -1, -1 }, { "(tout noir)", 23, 25, -1, -1 }, { tr ("rien ne s'arrête"), 30.2, 33, -1, -1 } };
            app.project.style = app.styles[0];
            Engine en (app.bank, app.project);
            app.project.versions = { en.make (21, 0), en.make (22, 1), en.make (23, 2) };
            app.player.setAudio (std::move (b));
            snapshots (app, out);
            juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
            return 0;
        }
        App app;
        prepareAi (app.ai);
        log (app.ai.ready() ? juce::String ("IA presente") : "IA absente : " + app.ai.error());
        if (args.containsOption ("--ia")) testAi (app.ai, modelFolder().getSiblingFile ("verification"));
        testMusic (kit);
        testBank (kit, app.bank);
        testEngine (kit, app.bank, app.project);
        app.player.setAudio ([&] { juce::AudioBuffer<float> b; juce::String e; readAudio (kit.music, b, e); return b; }());
        testRender (app, out);
        snapshots (app, out);
        app.dirty = false;
        testPhotos (kit, home);
        testLikeUser (kit, home);
    }
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    log (failures == 0 ? juce::String ("TOUT EST BON") : juce::String (failures) + " ECHEC(S)");
    return failures == 0 ? 0 : 1;
}
