// Essais automatiques de Picture Forge : fausses videos, faux morceau, import, montage, rendu, ecrans.
#include "Pixels.h"
#include "SceneView.h"
#include "Tools.h"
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
        if (i == 3) for (auto& q : r.shots) CHECK (q.length <= 250 && q.length >= 60, q.length);
        if (i == 3) CHECK (r.shots.size() >= 3, "les plans longs doivent etre partages : " << (int) r.shots.size());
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

template <class T, class F> static T* find (juce::Component& c, F&& ok)
{
    for (auto* k : c.getChildren())
    {
        if (auto* t = dynamic_cast<T*> (k)) if (ok (*t)) return t;
        if (auto* d = find<T> (*k, ok)) return d;
    }
    return nullptr;
}
// rien ne doit deborder, aucun bouton ne doit etre trop etroit
static void checkLayout (juce::Component& root, const juce::String& where)
{
    // rien ne doit deborder
    std::function<void (juce::Component&)> look = [&] (juce::Component& c)
    {
        for (auto* k : c.getChildren())
        {
            if (! k->isVisible()) continue;
            if (dynamic_cast<juce::Viewport*> (&c) == nullptr && dynamic_cast<juce::Viewport*> (c.getParentComponent()) == nullptr && k->getWidth() > 0)
                CHECK (c.getLocalBounds().expanded (1).contains (k->getBounds()), where << " : " << k->getName() << " " << k->getBounds().toString() << " dans " << c.getLocalBounds().toString());
            if (auto* b = dynamic_cast<juce::TextButton*> (k); b && ! b->getButtonText().contains ("\n"))
            {
                const float need = juce::GlyphArrangement::getStringWidth (Pal::sans (12.5f), b->getButtonText());
                const int linesOk = b->getHeight() >= 34 ? 2 : 1;
                CHECK (need * .8f <= (b->getWidth() - 10) * linesOk, where << " bouton trop etroit : " << b->getButtonText() << " " << b->getWidth());
            }
            if (dynamic_cast<juce::TextEditor*> (k) == nullptr && dynamic_cast<juce::ListBox*> (k) == nullptr && dynamic_cast<juce::ComboBox*> (k) == nullptr) look (*k);
        }
    };
    look (root);
}

static void snapshots (App& app, const juce::File& out)
{
    log ("- ecrans");
    MainView v (app);
    app.selectedShot = app.bank.shots[1].id; app.selectedLine = 1; app.selectedBlock = 3;
    app.player.setPosition (18.3);
    app.project.versions[0].clips[4].locked = true;
    for (auto size : { juce::Point<int> (1360, 800), juce::Point<int> (1700, 800), juce::Point<int> (1360, 1000) })
        for (int i = 0; i < 6; ++i)
        {
            v.setSize (size.x, size.y);
            v.showPage (i);
            v.refresh();
            const auto im = v.createComponentSnapshot (v.getLocalBounds(), true, 1.0f);
            const auto f = out.getChildFile ("ecran-" + juce::String (i + 1) + juce::String (size.x > 1400 ? "-large" : (size.y > 900 ? "-haut" : "")) + ".png");
            f.deleteFile();
            juce::FileOutputStream s (f);
            juce::PNGImageFormat().writeImageToStream (im, s);
            checkLayout (v.page (i), "ecran " + juce::String (i + 1) + " " + juce::String (size.x) + "x" + juce::String (size.y));
            if (i == 0)
            {   // la banque, video par video
                if (auto* on = find<juce::TextButton> (v.page (0), [] (auto& q) { return q.getButtonText() == tr ("Scènes"); }))
                {
                    on->onClick();
                    int most = -1; size_t n = 0;
                    for (auto& x : app.bank.videos) if (! x.photo && app.bank.scenes (x.id).size() > n) { n = app.bank.scenes (x.id).size(); most = x.id; }
                    if (auto* z = find<SceneView> (v.page (0), [] (auto&) { return true; }); z && most >= 0) z->open (most, app.bank.scenes (most)[n / 3]);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
                    const auto g = out.getChildFile ("scenes" + juce::String (size.x > 1400 ? "-large" : (size.y > 900 ? "-haut" : "")) + ".png");
                    if (auto* z = find<SceneStrip> (v.page (0), [] (auto&) { return true; })) for (int k = 0; k < 40; ++k) z->loadPictures();
                    g.deleteFile(); { juce::FileOutputStream z (g); juce::PNGImageFormat().writeImageToStream (v.createComponentSnapshot (v.getLocalBounds(), true, 1.0f), z); }
                    checkLayout (v.page (0), "scenes " + juce::String (size.x));
                    if (auto* off = find<juce::TextButton> (v.page (0), [] (auto& q) { return q.getButtonText() == "Familles"; })) off->onClick();
                }
                else CHECK (false, "bouton Scenes");
            }
            if (i != 2 && i != 3) continue;
            // la retouche, onglet par onglet, et le catalogue
            const juce::String tail (size.x > 1400 ? "-large" : (size.y > 900 ? "-haut" : ""));
            auto save = [&] (const juce::String& name) { const auto g = out.getChildFile (name + tail + ".png"); g.deleteFile(); juce::FileOutputStream z (g); juce::PNGImageFormat().writeImageToStream (v.createComponentSnapshot (v.getLocalBounds(), true, 1.0f), z); };
            auto pump = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
            if (i == 2)
            {
                auto* on = find<juce::TextButton> (v, [] (auto& q) { return q.getButtonText() == "RETOUCHER CE PLAN"; });
                CHECK (on != nullptr, "");
                on->onClick();
                auto* p = find<TouchPanel> (v, [] (auto&) { return true; });
                CHECK (p != nullptr && p->isVisible(), "");
                for (int t = 0; t < TouchPanel::numTabs; ++t)
                {
                    p->openTab (t);
                    if (t == TouchPanel::subjectTab) { app.editClip (app.clipAt (app.player.position()), [&] (Clip& c) { c.touch.cutout = cuFill; for (auto& q : app.bank.shots) if (q.id != c.shot && app.bank.usable (q)) c.overlayShot = q.id; }); pump (1200); }
                    if (t == TouchPanel::fxTab) { app.editClip (app.clipAt (app.player.position()), [] (Clip& c) { c.touch.cutout = cuNone; c.ownFx = true; c.fx = { { fxDuo, .8f, 0 }, { fxSplit, .5f, 1 }, { fxGrain, .3f, 0 } }; }); pump (100); if (auto* m = find<juce::TextButton> (*p, [] (auto& q) { return q.getButtonText() == "..."; })) { m->onClick(); pump (60); } }
                    v.refresh();
                    save ("retouche-" + juce::String (t + 1));
                    checkLayout (v.page (i), "retouche " + juce::String (t + 1) + tail);
                }
                app.undo(); app.undo();
                if (auto* off = find<juce::TextButton> (v, [] (auto& q) { return q.getButtonText() == "LE TIRAGE"; })) off->onClick();
            }
            else
            {
                auto* add = find<juce::TextButton> (v.page (i), [] (auto& q) { return q.getButtonText() == "+ Ajouter un effet"; });
                CHECK (add != nullptr, "");
                add->onClick();
                pump (900);
                save ("catalogue");
                checkLayout (v.page (i), "catalogue" + tail);
                if (auto* c = find<FxCatalogue> (v, [] (auto&) { return true; })) c->close();
            }
        }
}

static double apart (const Frame&, const Frame&);
// Le decoupage en scenes : des decors dessines au hasard, montes avec toutes sortes de coupes
static void testScenes (Ai& ai, const juce::File& out)
{
    log ("- decoupage des scenes");
    const auto dir = out.getChildFile ("scenes");
    dir.deleteRecursively(); dir.createDirectory();
    auto path = [&] (const juce::String& n) { return dir.getChildFile (n).getFullPathName(); };
    auto ffmpeg = [] (juce::StringArray a) { a.insert (0, ff()); a.insert (1, "-y"); a.insert (2, "-nostdin"); a.insert (3, "-loglevel"); a.insert (4, "error"); int code = 1; const auto t = Proc::runForText (a, true, &code); CHECK (code == 0, t); };
    for (int k = 0; k < 4; ++k)
    {   // quatre decors differents, camera en mouvement lent, un peu de grain
        Frame w; w.size (1100, 620); Dice d (11 + k * 7);
        const int base[3] { 30 + d.i (140), 30 + d.i (140), 30 + d.i (140) };
        for (size_t i = 0; i < w.px.size(); ++i) w.px[i] = (juce::uint8) base[i % 3];
        for (int q = 0; q < 60; ++q) { const int x0 = d.i (1050), y0 = d.i (580), ww = 30 + d.i (320), hh = 30 + d.i (240); int c[3]; for (auto& v : c) v = 20 + d.i (220); for (int y = y0; y < juce::jmin (620, y0 + hh); ++y) for (int x = x0; x < juce::jmin (1100, x0 + ww); ++x) for (int z = 0; z < 3; ++z) w.row (y)[x * 3 + z] = (juce::uint8) c[z]; }
        { juce::FileOutputStream z (juce::File (path ("d" + juce::String (k) + ".png"))); juce::PNGImageFormat().writeImageToStream (w.toImage(), z); }
        ffmpeg ({ "-loop", "1", "-i", path ("d" + juce::String (k) + ".png"), "-f", "lavfi", "-i", "sine=frequency=220:duration=4", "-t", "4", "-r", "25", "-vf", "crop=960:540:20+t*24:20+t*8,noise=alls=6:allf=t,settb=1/25,fps=25", "-c:v", "libx264", "-preset", "veryfast", "-pix_fmt", "yuv420p", path ("p" + juce::String (k) + ".mp4") });
    }
    auto fade = [&] (int a, int b, const juce::String& kind, double length, const juce::String& name) { ffmpeg ({ "-i", path ("p" + juce::String (a) + ".mp4"), "-i", path ("p" + juce::String (b) + ".mp4"), "-filter_complex", "[0:v][1:v]xfade=transition=" + kind + ":duration=" + juce::String (length, 1) + ":offset=" + juce::String (4 - length, 1), "-c:v", "libx264", "-preset", "veryfast", "-pix_fmt", "yuv420p", path (name) }); };
    fade (0, 1, "fade", 1, "fondu.mp4"); fade (2, 3, "fade", .4, "fondu court.mp4"); fade (1, 2, "fadeblack", 1, "noir.mp4"); fade (3, 0, "fadewhite", 1, "blanc.mp4");
    ffmpeg ({ "-i", path ("p0.mp4"), "-vf", "eq=brightness=0.7:enable='between(n,40,42)+between(n,70,71)'", "-c:v", "libx264", "-pix_fmt", "yuv420p", path ("flash.mp4") });
    ffmpeg ({ "-i", path ("p1.mp4"), "-vf", "eq=brightness='0.35*sin(2*PI*n/7)':eval=frame", "-c:v", "libx264", "-pix_fmt", "yuv420p", path ("stroboscope.mp4") });
    juce::File (path ("liste.txt")).replaceWithText ("file 'p0.mp4'\nfile 'p1.mp4'\nfile 'p2.mp4'\nfile 'p3.mp4'\n");
    ffmpeg ({ "-f", "concat", "-safe", "0", "-i", path ("liste.txt"), "-c:v", "libx264", "-c:a", "aac", "-preset", "veryfast", "-pix_fmt", "yuv420p", path ("quatre.mp4") });
    ffmpeg ({ "-stream_loop", "3", "-i", path ("p0.mp4"), "-c", "copy", path ("longue.mp4") });
    setUserFolderForTests (dir.getChildFile ("Documents"));
    Bank bank (ai);
    auto in = [&] (const juce::String& name, float sense = .5f)
    {
        auto r = Importer::read (juce::File (path (name)), bank.newVideoId(), bank.folder(), ai, {}, sense);
        const int id = r.video.id;
        CHECK (r.error.isEmpty(), r.error);
        bank.add (std::move (r));
        juce::String l = "  " + name.paddedRight (' ', 17);
        for (int s : bank.scenes (id)) l << bank.shot (s)->start << "-" << bank.shot (s)->start + bank.shot (s)->length << "  ";
        log (l);
        return id;
    };
    auto cutsNear = [&] (int id, std::vector<int> wanted, int slack)
    {
        const auto v = bank.scenes (id);
        CHECK (v.size() == wanted.size() + 1, bank.video (id)->name << " : " << (int) v.size() << " scenes");
        for (size_t i = 0; i + 1 < v.size() && i < wanted.size(); ++i) { const auto *a = bank.shot (v[i]), *b = bank.shot (v[i + 1]); CHECK (a->start + a->length <= wanted[i] + slack && b->start >= wanted[i] - slack && b->start >= a->start + a->length, bank.video (id)->name << " coupe " << a->start + a->length << " " << b->start); }
    };
    cutsNear (in ("fondu.mp4"), { 88 }, 15); cutsNear (in ("fondu court.mp4"), { 95 }, 9); cutsNear (in ("noir.mp4"), { 88 }, 15); cutsNear (in ("blanc.mp4"), { 88 }, 15);
    cutsNear (in ("flash.mp4"), {}, 0); cutsNear (in ("stroboscope.mp4"), {}, 0);
    const int four = in ("quatre.mp4");
    cutsNear (four, { 100, 200, 300 }, 2);
    // gestes a la main : couper, deplacer, recoller, ecarter, et tout annuler
    auto shape = [&] { juce::String s; for (int id : bank.scenes (four)) { const auto* q = bank.shot (id); s << q->start << "+" << q->length << (bank.usable (*q) ? "" : "x") << " "; } return s; };
    auto places = [&] { return shape().removeCharacters ("x"); };
    const auto first = bank.scenes (four);
    bank.moveShot (first[1], bank.createFamily ("Ma famille"));
    const auto start = shape();
    bank.shot (first[1])->favourite = true;
    CHECK (bank.cutScene (first[1], bank.shot (first[1])->start + 3).empty(), "trop pres du bord");
    const auto halves = bank.cutScene (first[1], 150);
    CHECK (halves.size() == 2 && bank.scenes (four).size() == 5, shape());
    if (halves.size() != 2) return;
    CHECK (bank.shot (halves[0])->favourite && bank.familyName (bank.shot (halves[1])->family) == "Ma famille", "les deux moities gardent le rangement");
    CHECK (bank.shot (first[1])->status == Status::retired && ! bank.usable (*bank.shot (first[1])), "l'ancien plan reste, cache");
    const auto moved = bank.moveCut (halves[0], halves[1], 170);
    CHECK (moved.size() == 2 && bank.shot (moved[1])->start == 170, shape());
    CHECK (bank.moveCut (moved[0], moved[1], 5).empty(), "une coupe ne passe pas par-dessus sa voisine");
    const auto one = bank.joinScenes ({ bank.scenes (four).front(), moved[1] });
    CHECK (one.size() == 1 && bank.scenes (four).size() == 3 && bank.shot (one[0])->start == 0, shape());
    bank.rejectScenes ({ one[0] }, true);
    CHECK (! bank.usable (*bank.shot (one[0])), "");
    for (int i = 0; i < 4; ++i) CHECK (bank.undoScenes(), "");
    CHECK (shape() == start && ! bank.canUndoScenes(), shape());
    // la banque relue est la meme
    { bank.changed(); Bank again (ai); again.load(); CHECK (again.scenes (four) == bank.scenes (four) && again.shots.size() == bank.shots.size(), ""); }
    // redecouper depuis la banque : une video sans mesures (importee en 0.2.2), sans jamais laisser de trou ni de doublon
    auto wait = [] (auto&& busy) { const auto t0 = juce::Time::getMillisecondCounter(); while (busy() && juce::Time::getMillisecondCounter() - t0 < 60000) juce::MessageManager::getInstance()->runDispatchLoopUntil (30); juce::MessageManager::getInstance()->runDispatchLoopUntil (120); };
    {
        SceneWorker work (bank);
        const auto keep = bank.scenes (four);
        bank.cutScene (keep[2], 250);
        CHECK (traceFile (bank.folder(), four).deleteFile(), "");
        work.recut ({ four }, .5f);
        CHECK (work.cutting(), "");
        wait ([&] { return work.busy(); });
        CHECK (! work.cutting() && places() == start.removeCharacters ("x") && traceFile (bank.folder(), four).existsAsFile(), shape());
        const auto cut = bank.cutScene (bank.scenes (four)[0], 50);
        for (int id : cut) CHECK (! bank.shot (id)->studied, "");
        work.look ({ *bank.shot (cut[0]), *bank.shot (cut[1]) });
        wait ([&] { return work.busy(); });
        for (int id : cut) CHECK (bank.shot (id)->studied, "une scene coupee a la main doit etre etudiee");
        const int much = in ("longue.mp4", 1.0f), few = in ("longue.mp4", 0.0f);
        CHECK (bank.scenes (much).size() >= bank.scenes (few).size() && bank.scenes (few).size() >= 1, "");
        int covered = 0; for (int id : bank.scenes (few)) covered += bank.shot (id)->length;
        CHECK (covered > 360, covered);
    }
    // un fichier par scene : bonne duree, bonne image, avec le son
    {
        SceneExporter x;
        std::vector<SceneExporter::Item> items;
        const auto v = bank.scenes (four);
        for (size_t i = 0; i < v.size(); ++i) { const auto* q = bank.shot (v[i]); items.push_back ({ path ("quatre.mp4"), "00" + juce::String ((int) i + 1) + tr (" - scène"), toSeconds (q->start), toSeconds (q->length) }); }
        const auto to = dir.getChildFile (tr ("quatre - scènes"));
        CHECK (x.start (items, to), "");
        wait ([&] { return x.busy(); });
        const auto st = x.state();
        CHECK (st.finished && st.done == (int) items.size() && st.failed == 0, st.error);
        for (size_t i = 0; i < items.size(); ++i)
        {
            const auto f = to.getChildFile (items[i].name + ".mp4");
            const auto text = Proc::runForText ({ ff(), "-hide_banner", "-i", f.getFullPathName() }, true);
            const double dur = text.fromFirstOccurrenceOf ("Duration: ", false, false).substring (6, 11).getDoubleValue();
            CHECK (std::abs (dur - items[i].length) < .12 && text.contains ("960x540") && text.contains ("Audio: aac"), items[i].name << " " << dur << " pour " << items[i].length);
            const auto back = Importer::read (f, 700 + (int) i, bank.folder(), ai, {});
            Frame a, b; Pack p (Bank::pack (bank.folder(), 700 + (int) i));
            bank.frame (four, toFrame (items[i].start) + 5, a); p.frame (5, b);
            CHECK (apart (a, b) < 6, "image " << apart (a, b));
        }
        log ("  export : " + juce::String (st.done) + " fichiers");
    }
    // l'equilibre : un film de 60 scenes face a une video de 3
    {
        Bank b2 (ai);
        for (int v = 1; v <= 2; ++v)
        {
            Video q; q.id = v; q.frames = 9000; q.name = "v" + juce::String (v); b2.videos.push_back (q);
            for (int i = 0; i < (v == 1 ? 60 : 3); ++i) { Shot s; s.id = v * 1000 + i; s.video = v; s.start = i * 100; s.length = 100; s.light = .4f; s.motion = .1f + .012f * (float) (i % 60); s.sharp = .6f; b2.shots.push_back (s); }
        }
        b2.reindex();
        Project p;
        p.duration = 90; p.bpm = 120; Block k; k.t1 = 90; k.type = bChorus; k.intensity = .6f; p.blocks = { k }; p.style = factoryStyles()[0];
        float part[2] {};
        for (int on = 0; on < 2; ++on)
        {
            p.balance = (float) on;
            int small = 0, all = 0;
            for (int seed = 1; seed <= 6; ++seed) for (auto& c : Engine (b2, p).make (seed, 1).clips) if (c.shot >= 0) { ++all; small += c.shot >= 2000; }
            part[on] = (float) small / (float) juce::jmax (1, all);
        }
        log ("  part de la petite video : " + juce::String (part[0] * 100, 0) + " % sans equilibre, " + juce::String (part[1] * 100, 0) + " % avec");
        CHECK (part[1] > part[0] * 1.8f && part[1] < .6f, part[1]);
    }
}

static double apart (const Frame& a, const Frame& b)
{
    if (a.w != b.w || a.h != b.h) return 999;
    double d = 0;
    for (size_t i = 0; i < a.px.size(); ++i) d += std::abs ((int) a.px[i] - (int) b.px[i]);
    return d / (double) juce::jmax ((size_t) 1, a.px.size());
}

// Avec le deuxieme avis : les memes videos doivent donner les memes scenes, et les coupes discretes en plus
static void testSecond (Ai& ai, const juce::File& out)
{
    if (! ai.folderHas (Ai::nCuts)) { log ("  (deuxieme avis absent ici)"); return; }
    log ("- deuxieme avis sur les coupes");
    auto& card = Card::get();
    const int was = card.where (Card::tCuts);
    card.choose (Card::tCuts, Card::cpu);
    const auto dir = out.getChildFile ("scenes");
    const auto bank = dir.getChildFile ("banque avis");
    // deux moities du meme mur : memes couleurs, meme lumiere
    Frame w; w.size (2000, 540); Dice d (77);
    for (int y = 0; y < 540; ++y) for (int x = 0; x < 2000; ++x) { auto* p = w.row (y) + x * 3; const int v = ((x / 40 + y / 40) % 2) * 26 + d.i (14); p[0] = (juce::uint8) (70 + v); p[1] = (juce::uint8) (80 + v); p[2] = (juce::uint8) (96 + v); }
    for (int q = 0; q < 46; ++q) { const int x0 = d.i (1960), y0 = d.i (500), r = 14 + d.i (34), c = 60 + d.i (70); for (int y = juce::jmax (0, y0 - r); y < juce::jmin (540, y0 + r); ++y) for (int x = juce::jmax (0, x0 - r); x < juce::jmin (2000, x0 + r); ++x) if ((x - x0) * (x - x0) + (y - y0) * (y - y0) < r * r) for (int k = 0; k < 3; ++k) w.row (y)[x * 3 + k] = (juce::uint8) (c + k * 8); }
    const auto png = dir.getChildFile ("mur.png"), wall2 = dir.getChildFile ("mur.mp4");
    png.deleteFile(); { juce::FileOutputStream z (png); juce::PNGImageFormat().writeImageToStream (w.toImage(), z); }
    CHECK (shell ({ "-loop", "1", "-i", png.getFullPathName(), "-t", "5", "-r", "25", "-vf", "crop=960:540:if(lt(n\\,60)\\,n\\,1000+(n-60)):0,setsar=1", "-c:v", "libx264", "-crf", "18", "-pix_fmt", "yuv420p", wall2.getFullPathName() }), "");
    int id = 1;
    auto cuts = [&] (const juce::String& name, float sense = .5f)
    {
        const auto r = Importer::read (dir.getChildFile (name), id, bank, ai, {}, sense);
        CHECK (r.error.isEmpty(), r.error);
        const auto t = loadTraces (traceFile (bank, id++));
        CHECK (! t.empty() && t[0].cut >= 0, name << " : le deuxieme avis doit etre enregistre");
        juce::String l = "  " + name.paddedRight (' ', 17);
        for (auto& s : r.shots) l << s.start << "-" << s.start + s.length << "  ";
        std::vector<Trace> bare (t);
        for (auto& x : bare) x.cut = -1;
        l << "   avant/apres : " << (r.shots.size() > 1 ? juce::String (r.shots[1].start) : juce::String ("-")) << "   seul : " << (int) findScenes (bare, sense).size() << " scene(s)";
        log (l);
        return r.shots;
    };
    for (auto& [name, n] : { std::pair<const char*, int> { "fondu.mp4", 2 }, { "fondu court.mp4", 2 }, { "noir.mp4", 2 }, { "blanc.mp4", 2 }, { "flash.mp4", 1 }, { "stroboscope.mp4", 1 }, { "quatre.mp4", 4 } }) CHECK ((int) cuts (name).size() == n, name);
    const auto v = cuts ("mur.mp4");
    CHECK (v.size() == 2 && std::abs (v[1].start - 60) <= 2, "deux moities du meme mur");
    card.choose (Card::tCuts, was);
}

static void testTools (App& app, const juce::File& out)
{
    log ("- outils d'edition");
    auto& p = app.project;
    Frame A, B;
    app.bank.frame (app.bank.shots[0].video, app.bank.shots[0].middle(), A);
    app.bank.frame (app.bank.shots[1].video, app.bank.shots[1].middle(), B);
    // un effet a zero ne touche a rien ; en grand et en petit, il donne la meme chose
    Frame big;
    enlarged (A, 1280, 720, big);
    double worst = 0; juce::String who;
    for (int id = fxDuo; id < numFx; ++id)
    {
        const Fx x { id, 0 };
        auto f = A;
        applyEffect (f, id, 0, fxA (x), fxB (x), { 2, 50, 0 });
        CHECK (apart (f, A) == 0, fxName (id));
        for (float a : { 0.0f, 1.0f }) for (float b : { 0.0f, 1.0f }) for (float k : { .3f, 1.0f }) { f = A; applyEffect (f, id, k, a, b, { 2.4, 60, .5f }); CHECK (f.w == A.w && f.px.size() == A.px.size(), fxName (id)); }
        if (id == fxNight || id == fxScratch || id == fxSnow || id == fxDither || id == fxDots || id == fxBroken) continue;      // faits de points tires au sort
        auto g = big; f = A;
        applyEffect (f, id, .8f, fxA (x), fxB (x), { 2, 50, 0 }); applyEffect (g, id, .8f, fxA (x), fxB (x), { 2, 50, 0 });
        const double d = apart (f, shrunk (g, A.w, A.h));
        if (d > worst) { worst = d; who = fxName (id); }
        CHECK (d < 22, fxName (id) << " : l'apercu et le rendu different de " << d);
    }
    log ("  " + juce::String (numFx) + " effets ; plus gros ecart entre petit et grand : " + who + " " + juce::String (worst, 1));
    Frame decor;
    {
        auto& w = decor; w.size (1100, 620); w.black(); Dice d (3);      // un decor fait de formes au hasard
          for (int k = 0; k < 140; ++k) { const int x0 = d.i (1050), y0 = d.i (580), ww = 20 + d.i (220), hh = 20 + d.i (160), c0 = 20 + d.i (220), c1 = 20 + d.i (220), c2 = 20 + d.i (220); for (int y = y0; y < juce::jmin (620, y0 + hh); ++y) for (int x = x0; x < juce::jmin (1100, x0 + ww); ++x) { auto* o = w.row (y) + x * 3; o[0] = (juce::uint8) c0; o[1] = (juce::uint8) c1; o[2] = (juce::uint8) c2; } }
    }
    const auto scene = shrunk (decor, 480, 270);
    B = scene;
    // un passage part de l'ancienne image et arrive sur la nouvelle
    for (int k = 1; k < numTransitions; ++k)
    {
        if (k == trFlash || k == trRed || k == trBlack || k == trShake) continue;
        auto f = B, g = B, h = B;
        applyPassage (k, .001f, A, f, 1, 40, { 2, 50, 0 }); applyPassage (k, .999f, A, g, 1, 40, { 2, 50, 0 }); applyPassage (k, .5f, A, h, -1, 41, { 2, 50, 0 });
        CHECK (apart (f, A) < 6, transitionName (k) << " depart " << apart (f, A)); CHECK (apart (g, B) < 6, transitionName (k) << " arrivee " << apart (g, B));
        CHECK (apart (h, A) > 2 && apart (h, B) > 2, transitionName (k) << " milieu");
    }
    // deplacement mesure, puis stabilisation
    for (auto d : { juce::Point<int> (5, 0), juce::Point<int> (-7, 4), juce::Point<int> (0, -6) })
    {
        Frame u, v; u.size (400, 225); v.size (400, 225);
        for (int y = 0; y < 225; ++y) for (int x = 0; x < 400; ++x) for (int c = 0; c < 3; ++c) { u.row (y)[x * 3 + c] = scene.row (y + 20)[(x + 40) * 3 + c]; v.row (y)[x * 3 + c] = scene.row (y + 20 - d.y)[(x + 40 - d.x) * 3 + c]; }
        const auto m = globalMove (u, v);
        log ("  deplacement " + d.toString() + " mesure " + juce::String (m.x * 400, 1) + ", " + juce::String (m.y * 400, 1));
        CHECK (std::abs (m.x * 400 - (float) d.x) < 1.6f && std::abs (m.y * 400 - (float) d.y) < 1.6f, m.x * 400 << " " << m.y * 400);
    }
    // le meme sur un motif qui se repete tous les 16 points, comme une grille ou un mur de briques
    for (int k = -6; k <= 6; k += 2)
    {
        Frame u, v; u.size (400, 225); v.size (400, 225);
        auto wall = [] (int x, int y) { return (juce::uint8) (((y + 160) % 16 < 3 || (x + 320) % 32 < 3) ? 30 : 170); };
        for (int y = 0; y < 225; ++y) for (int x = 0; x < 400; ++x) for (int c = 0; c < 3; ++c) { u.row (y)[x * 3 + c] = wall (x, y); v.row (y)[x * 3 + c] = wall (x - k, y - k); }
        const auto m = globalMove (u, v);
        CHECK (std::abs (m.x * 400 - (float) k) < 1.6f && std::abs (m.y * 400 - (float) k) < 1.6f, "motif " << k << " : " << m.x * 400 << " " << m.y * 400);
    }
    // la stabilisation ne sort jamais du cadre
    {
        for (auto& s : app.bank.shots)
        {
            if (s.photo || s.length < 40) continue;
            const auto& fix = app.bank.steady (s);
            CHECK ((int) fix.size() == s.length, (int) fix.size());
            for (auto& q : fix) CHECK (std::abs (q.x) <= .0451f && std::abs (q.y) <= .0261f, "");
            break;
        }
    }
    // une vraie video qui tremble : la stabilisation doit enlever l'essentiel du tremblement
    {
        const auto shaky = out.getChildFile ("tremble.mp4"), photo = out.getChildFile ("decor.png");
        { const auto& w = decor;
          photo.deleteFile(); juce::FileOutputStream z (photo); juce::PNGImageFormat().writeImageToStream (w.toImage(), z); }
        int code = 1;
        Proc::runForText ({ ff(), "-y", "-nostdin", "-loglevel", "error", "-loop", "1", "-i", photo.getFullPathName(), "-t", "4", "-r", "25", "-vf", "crop=960:540:70+t*6+9*sin(n*2.1):40+7*sin(n*1.7+1)", "-c:v", "libx264", "-pix_fmt", "yuv420p", shaky.getFullPathName() }, true, &code);
        CHECK (code == 0, code);
        auto got = Importer::read (shaky, app.bank.newVideoId(), app.bank.folder(), app.bank.ai, {});
        const int id = got.video.id;
        CHECK (! got.shots.empty(), got.error);
        app.bank.add (std::move (got));
        for (auto& s : app.bank.shots)
            if (s.video == id && s.length > 60)
            {
                const auto& fix = app.bank.steady (s);
                Frame u, v;
                app.bank.frame (id, s.start, u);
                float raw = 0, calm = 0;
                juce::Point<float> was, wasCalm;
                for (int i = 1; i < s.length - 1; ++i)
                {
                    app.bank.frame (id, s.start + i, v);
                    const auto d = globalMove (u, v), c = d + fix[(size_t) i] - fix[(size_t) i - 1];
                    if (i > 1) { raw += d.getDistanceFrom (was); calm += c.getDistanceFrom (wasCalm); }
                    was = d; wasCalm = c;
                    std::swap (u, v);
                }
                log ("  tremblement : " + juce::String (raw / (float) s.length * 960, 1) + " points avant, " + juce::String (calm / (float) s.length * 960, 1) + " apres ; mesure a l'import " + juce::String (s.shake * 960, 1));
                CHECK (raw * 960 / (float) s.length > 5, raw); CHECK (calm < raw * .35f, calm / raw);
                // et sur les images affichees : meme plan, sans puis avec
                const auto keep = app.project;
                float seen[2] {};
                for (int on = 0; on < 2; ++on)
                {
                    app.project.style.fx.clear(); for (auto& b : app.project.blocks) b.ownFx = false;
                    app.project.showText = false;
                    Version one; Clip k; k.f0 = 50; k.f1 = 50 + s.length - 2; k.shot = s.id; k.touch.steady = on == 1;
                    one.clips = { k }; app.project.versions = { one }; app.project.current = 0;
                    Frame x, y; juce::Point<float> before;
                    for (int i = 50; i < k.f1; ++i)
                    {
                        app.preview (toSeconds (i) + .005, y, false);
                        if (i > 50) { const auto d = globalMove (x, y); if (i > 51) seen[on] += d.getDistanceFrom (before); before = d; }
                        std::swap (x, y);
                    }
                }
                app.project = keep;
                log ("  a l'ecran : " + juce::String (seen[0] / (float) s.length * 960, 1) + " points sans, " + juce::String (seen[1] / (float) s.length * 960, 1) + " avec");
                CHECK (seen[1] < seen[0] * .3f, seen[1] / seen[0]);
                break;
            }
        app.bank.removeVideo (id);
    }
    // retouche : neutre = image intacte ; chaque reglage change quelque chose
    p.current = 0;
    auto& clips = p.versions[0].clips;
    int c = -1;
    for (int i = 1; i < (int) clips.size(); ++i) if (const auto* s = app.bank.shot (clips[(size_t) i].shot); s && ! s->photo && clips[(size_t) i].length() > 14) { c = i; break; }
    CHECK (c > 0, "");
    if (c < 0) return;
    const auto before = clips[(size_t) c];
    clips[(size_t) c].transition = trCut; clips[(size_t) c].transitionFrames = 0; clips[(size_t) c].overlay = ovNone;
    const double t = toSeconds (clips[(size_t) c].f0 + 8) + .005;
    p.style.fx.clear(); for (auto& b : p.blocks) b.ownFx = false;
    Frame plain, f;
    app.preview (t, plain, false);
    const std::vector<std::pair<const char*, std::function<void (Clip&)>>> moves {
        { "zoom", [] (Clip& q) { q.touch.zoom = .4f; } }, { "x", [] (Clip& q) { q.touch.x = .8f; } }, { "y", [] (Clip& q) { q.touch.y = -.8f; } }, { "angle", [] (Clip& q) { q.touch.angle = .4f; } }, { "lumiere", [] (Clip& q) { q.touch.light = .5f; } },
        { "contraste", [] (Clip& q) { q.touch.contrast = .7f; } }, { "ombres", [] (Clip& q) { q.touch.shadows = 1; } }, { "clairs", [] (Clip& q) { q.touch.highlights = -1; } }, { "saturation", [] (Clip& q) { q.touch.saturation = -1; } }, { "chaleur", [] (Clip& q) { q.touch.warmth = 1; } },
        { "teinte", [] (Clip& q) { q.touch.tint = -1; } }, { "nettete", [] (Clip& q) { q.touch.sharp = 1; } }, { "flou", [] (Clip& q) { q.touch.blur = 1; } }, { "miroir", [] (Clip& q) { q.touch.flip = true; } }, { "stable", [] (Clip& q) { q.touch.steady = true; } },
        { "arret", [] (Clip& q) { q.freeze = true; q.offset += 9; } }, { "effets", [] (Clip& q) { q.ownFx = true; q.fx = { { fxEdges, 1, 0 } }; } } };
    for (auto& m : moves)
    {
        const auto keep = clips[(size_t) c];
        m.second (clips[(size_t) c]);
        app.preview (t, f, false);
        CHECK (apart (f, plain) > .15, m.first << " " << apart (f, plain));
        clips[(size_t) c] = keep;
    }
    app.preview (t, f, false);
    CHECK (apart (f, plain) == 0, "remis a zero, le plan redevient comme avant");
    for (int o = 1; o < numOverlays; ++o) { const auto keep = clips[(size_t) c]; auto& q = clips[(size_t) c]; q.overlay = o; q.overlayShot = app.bank.shots[0].id == q.shot ? app.bank.shots[1].id : app.bank.shots[0].id; q.overlayAmount = .6f; app.preview (t, f, false); CHECK (apart (f, plain) > .5, overlayName (o)); clips[(size_t) c] = keep; }
    // couleurs d'une image modele
    p.modelPhoto = "essai"; p.modelAmount = 1; p.modelMean[0] = .2f; p.modelMean[1] = .1f; p.modelMean[2] = -.1f; p.modelDev[0] = .1f; p.modelDev[1] = p.modelDev[2] = .03f;
    for (auto& s : app.bank.shots) CHECK (s.studied || s.status == Status::rejected, "tout plan importe doit etre etudie");
    app.preview (t, f, false);
    Shot look; studyColours (f, look);
    log ("  couleurs du modele : lumiere " + juce::String (look.mean[0], 2) + " pour 0.20, bleu " + juce::String (look.mean[1], 2) + " pour 0.10");
    CHECK (std::abs (look.mean[0] - .2f) < .09f, look.mean[0]);
    {   // une image posee dessus prend la meme ambiance
        const auto keep = clips[(size_t) c];
        auto& q = clips[(size_t) c];
        for (auto& s : app.bank.shots) if (s.id != q.shot && s.status == Status::ok && s.mean[0] > .3f) q.overlayShot = s.id;
        q.overlay = ovBlend; q.overlayAmount = 1;
        app.preview (t, f, false); studyColours (f, look);
        log ("  image posee dessus : lumiere " + juce::String (look.mean[0], 2) + " pour 0.20, bleu " + juce::String (look.mean[1], 2));
        CHECK (std::abs (look.mean[0] - .2f) < .09f, look.mean[0]);
        clips[(size_t) c] = keep;
    }
    p.modelPhoto.clear();
    // gestes : retoucher verrouille, copier-coller, deplacer une coupe, annuler
    clips[(size_t) c] = before;
    const auto count = clips.size();
    app.editClip (c, [] (Clip& q) { q.touch.zoom = .3f; q.touch.warmth = -.5f; });
    CHECK (p.versions[0].clips[(size_t) c].locked, "");
    app.copyTouch (c);
    const int pasted = app.pasteTouch (c, App::onBlock);
    CHECK (pasted >= 1, pasted);
    CHECK (app.pasteTouch (c, App::onAll) == (int) count, "");
    app.moveCut (c, 1); covers (p.versions[0], p.totalFrames()); app.moveCut (c, -1); app.moveCut (c, -1); covers (p.versions[0], p.totalFrames());
    for (int i = 0; i < 6; ++i) app.undo();
    CHECK (app.project.versions[0].clips[(size_t) c].touch == before.touch, "annuler une retouche");
    // tout empiler, enregistrer, relire, rendre : le clip doit ressembler a l'apercu
    auto& q = app.project.versions[0].clips[(size_t) c];
    q.touch.zoom = .3f; q.touch.angle = .1f; q.touch.steady = true; q.touch.warmth = .4f; q.touch.sharp = .3f; q.touch.cutout = app.ai.cuts() ? cuBlur : cuNone; q.locked = true;
    q.ownFx = true; q.fx = { { fxDuo, .5f, 0 }, { fxGlow, .4f, 2 }, { fxTrails, .4f, 0, 1 }, { fxVignette, .5f, 0 } };
    app.project.versions[0].clips[(size_t) c + 1].transition = trZoom; app.project.versions[0].clips[(size_t) c + 1].transitionFrames = 10; app.project.versions[0].clips[(size_t) c + 1].passageByHand = true;
    app.project.autoColour = .6f; app.project.bass = std::vector<float> (2000, .4f);
    const auto file = out.getChildFile ("outils.pforge");
    Project again;
    CHECK (app.project.save (file) && Project::load (file, again), "");
    CHECK (juce::JSON::toString (again.toVar()) == juce::JSON::toString (app.project.toVar()), "tout doit revenir a l'identique");
    RenderJob job;
    RenderJob::Options o;
    o.w = 960; o.h = 540; o.f0 = juce::jmax (0, q.f0 - 10); o.f1 = q.f1 + 16; o.text = false; o.out = out.getChildFile ("outils.mp4");
    const int f0 = q.f0, f1 = q.f1;
    CHECK (job.runNow (app.project, app.project.versions[0], app.bank, o), job.state().message);
    app.bank.cutter->wait = true;
    for (int k : { f0 + (f1 - f0) / 2, f1 - 2, f1 + 5 })
    {
        for (int i = juce::jmax (0, k - 14); i <= k; ++i) app.preview (toSeconds (i) + .005, f, false);
        Proc r; Frame z; z.size (proxyW, proxyH);
        CHECK (r.start ({ ff(), "-nostdin", "-loglevel", "error", "-ss", juce::String (toSeconds (k - o.f0) - .02), "-i", o.out.getFullPathName(), "-frames:v", "1", "-vf", "scale=480:270:in_color_matrix=bt709", "-f", "rawvideo", "-pix_fmt", "bgr24", "-" }, Proc::read) && r.readFully (z.px.data(), z.px.size()), "");
        r.wait();
        const double d = apart (f, z);
        log ("  retouche, ecart apercu / rendu : " + juce::String (d, 1));
        CHECK (d < 22, d);                 // une des videos d'essai est un bruit tres fin, que la petite taille lisse
    }
    app.bank.cutter->wait = false;
}

static void testEyes (Ai& ai, const juce::File& picture, bool person)
{
    Frame f; juce::String e;
    if (! readPhoto (picture, proxyW, proxyH, f, e)) { CHECK (false, e); return; }
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    const auto faces = ai.faces (f.px.data(), f.w, f.h, f.w * 3);
    const auto t1 = juce::Time::getMillisecondCounterHiRes();
    std::vector<juce::uint8> m;
    const bool cut = ai.mask (f.px.data(), f.w, f.h, f.w * 3, m);
    int white = 0;
    for (auto v : m) white += v > 128;
    log ("  " + picture.getFileName() + " : " + juce::String (faces.size()) + " visage(s)" + (faces.empty() ? juce::String() : " en " + juce::String (faces[0].x, 2) + ", " + juce::String (faces[0].y, 2)) + " (" + juce::String (t1 - t0, 0) + " ms), sujet = " + juce::String (100 * white / juce::jmax (1, (int) m.size())) + " % de l'image (" + juce::String (juce::Time::getMillisecondCounterHiRes() - t1, 0) + " ms)");
    CHECK (cut && white > 200 && white < 13500, white);
    CHECK (faces.empty() != person, (person ? "visage manque" : "visage vu a tort"));
    if (person && ! faces.empty()) { CHECK (faces[0].x > .33f && faces[0].x < .55f && faces[0].y > .1f && faces[0].y < .4f, faces[0].x << " " << faces[0].y); CHECK (m[(size_t) ((int) (faces[0].y * Ai::maskH) * Ai::maskW + (int) (faces[0].x * Ai::maskW))] > 128, "le visage doit faire partie du sujet"); }
}

//------------------------------------------------------------------------------ 0.3 : la carte, les detourages fins, les ralentis, le voyage
static double gapOf2 (const Frame& a, const Frame& b)
{
    if (a.px.empty() || a.px.size() != b.px.size()) return 255;
    double d = 0;
    for (size_t i = 0; i < a.px.size(); ++i) d += std::abs ((int) a.px[i] - (int) b.px[i]);
    return d / (double) a.px.size();
}
static double wall() { return juce::Time::getMillisecondCounterHiRes(); }
static bool grab (const juce::File& film, double at, Frame& f)
{
    f.size (proxyW, proxyH);
    Proc r;
    return r.start ({ ff(), "-nostdin", "-loglevel", "error", "-ss", juce::String (at, 3), "-i", film.getFullPathName(), "-frames:v", "1", "-vf", "scale=480:270:in_color_matrix=bt709", "-f", "rawvideo", "-pix_fmt", "bgr24", "-" }, Proc::read) && r.readFully (f.px.data(), f.px.size());
}
static void saveMask (const std::vector<juce::uint8>& m, int w, int h, const juce::File& to)
{
    Frame f; f.size (w, h);
    for (size_t i = 0; i < m.size(); ++i) f.px[i * 3] = f.px[i * 3 + 1] = f.px[i * 3 + 2] = m[i];
    to.deleteFile(); juce::FileOutputStream z (to); juce::PNGImageFormat().writeImageToStream (f.toImage(), z);
}
// Les nouveaux detourages : la personne, puis le chat en gros plan que l'ancien detourage ratait
static void testFine (Ai& ai, const juce::File& person, const juce::File& cat, const juce::File& out)
{
    log ("- detourages fins");
    auto& card = Card::get();
    const int was = card.where (Card::tFine);
    if (was == Card::off) card.choose (Card::tFine, Card::cpu);
    CHECK (ai.has (Ai::nPeople) && ai.has (Ai::nFine), "modeles de detourage absents");
    auto part = [] (const std::vector<juce::uint8>& m) { double n = 0; for (auto v : m) n += v > 128; return m.empty() ? 0.0 : n / (double) m.size(); };
    for (auto& [file, human] : { std::pair<juce::File, bool> { person, true }, { cat, false } })
    {
        Frame f; juce::String e;
        CHECK (readPhoto (file, proxyW, proxyH, f, e), e);
        std::vector<juce::uint8> m, q, old;
        int w = 0, h = 0;
        Ai::Memory mem;
        auto t = wall();
        const bool a = ai.people (f.px.data(), f.w, f.h, f.w * 3, false, mem, m, w, h);
        const double tp = wall() - t;
        saveMask (m, w, h, out.getChildFile (file.getFileNameWithoutExtension() + "-personne.png"));
        t = wall();
        const bool b = ai.subject (f.px.data(), f.w, f.h, f.w * 3, true, q, w, h);
        const double ts = wall() - t;
        saveMask (q, w, h, out.getChildFile (file.getFileNameWithoutExtension() + "-fin.png"));
        ai.mask (f.px.data(), f.w, f.h, f.w * 3, old);
        log ("  " + file.getFileName() + " : personne " + juce::String (part (m) * 100, 1) + " % (" + juce::String (tp, 0) + " ms pour 3 passages), fin " + juce::String (part (q) * 100, 1) + " % (" + juce::String (ts, 0) + " ms), ancien " + juce::String (part (old) * 100, 1) + " %");
        CHECK (a && b, "detourage impossible");
        if (human) { CHECK (part (m) > .12 && part (m) < .7, part (m)); CHECK (part (q) > .15 && part (q) < .8, part (q)); }
        else { CHECK (part (m) < .02, part (m)); CHECK (part (q) > .5, part (q)); }
        CHECK (q[(size_t) (w * (h / 2) + w / 2)] > 128, "le centre est le sujet");
    }
    card.choose (Card::tFine, was);
}

// Les memes detourages dans un vrai rendu : le sujet reste, le decor devient noir
static void testCutRender (App& app, const juce::File& person, const juce::File& cat, const juce::File& out)
{
    auto& card = Card::get();
    const int was = card.where (Card::tFine);
    const auto keep = app.project;
    auto& p = app.project;
    p.style.fx.clear(); p.showText = false; p.autoColour = 0; for (auto& z : p.blocks) z.ownFx = false;
    for (auto& [picture, human] : { std::pair<juce::File, bool> { person, true }, { cat, false } })
    {
        const auto film = out.getChildFile (picture.getFileNameWithoutExtension() + "-bouge.mp4");
        CHECK (shell ({ "-loop", "1", "-i", picture.getFullPathName(), "-t", "2", "-r", "25", "-vf", human ? "crop=iw*0.94:iw*0.94*9/16:n*0.4:n*0.3,scale=1280:720,setsar=1" : "scale=1280:-2,crop=1280:720,setsar=1", "-c:v", "libx264", "-crf", "16", "-pix_fmt", "yuv420p", film.getFullPathName() }), "");
        const int id = app.bank.newVideoId();
        app.bank.add (Importer::read (film, id, app.bank.folder(), app.ai, {}));
        auto* s = app.bank.shot (app.bank.scenes (id)[0]);
        if (app.ai.seesFaces()) log ("  visage vu a l'import : " + juce::String (s->faces ? "oui" : "non"));
        s->faces = human; s->studied = true;
        card.choose (Card::tFine, human ? Card::off : Card::cpu);
        auto v = p.versions[0];
        Clip c;
        c.f0 = 0; c.f1 = p.totalFrames(); c.shot = s->id; c.touch.cutout = cuBlack;
        v.clips = { c };
        RenderJob job;
        RenderJob::Options o;
        o.w = 1280; o.h = 720; o.f0 = 8; o.f1 = human ? 33 : 11; o.out = out.getChildFile (film.getFileNameWithoutExtension() + "-detoure.mp4");
        const auto t = wall();
        CHECK (job.runNow (p, v, app.bank, o), job.state().message);
        Frame f;
        CHECK (grab (o.out, human ? .6 : .04, f), "");
        auto light = [&] (float x, float y) { int n = 0; for (int j = -6; j <= 6; ++j) for (int i = -6; i <= 6; ++i) { const auto* q = f.row ((int) (y * 269) + j) + ((int) (x * 479) + i) * 3; n += q[0] + q[1] + q[2]; } return n / (169 * 3); };
        log ("  " + film.getFileName() + " : " + juce::String (o.f1 - o.f0) + " images en " + juce::String ((wall() - t) / 1000, 1) + " s ; sujet " + juce::String (light (.3f, .85f)) + ", coin " + juce::String (light (.97f, .06f)));
        CHECK (light (.3f, .85f) > 40 && light (.97f, .06f) < 12, "");
        app.bank.removeVideo (id);
    }
    card.choose (Card::tFine, was);
    p = keep;
}

static void testCard (App& app, const juce::File& out, bool real)
{
    auto& card = Card::get();
    auto& p = app.project;
    if (real)
    {   // sur la vraie carte, ou celle que Windows simule
        log ("- la carte, pour de vrai : " + (card.present() ? card.name() : juce::String ("aucune")));
        const auto t = wall();
        CHECK (card.test (app.ai, [] (const juce::String&, float) { return true; }), "");
        log ("  test complet en " + juce::String ((wall() - t) / 1000, 0) + " s. " + card.summary());
        for (int i = 0; i < Card::numTasks; ++i) { const auto r = card.row (i); log ("  " + Card::taskName (i).paddedRight (' ', 30) + juce::String (r.cpuMs, 1).paddedLeft (' ', 9) + juce::String (r.cardMs, 1).paddedLeft (' ', 9) + "  " + (r.where == Card::card ? "carte " : (r.where == Card::cpu ? "proc. " : "eteint")) + "  " + r.method + " " + r.note + (card.gaps.count (i) ? "   ecart " + juce::String (card.gaps[i] * 100, 3) + " %" : juce::String())); }
        for (int i : { (int) Card::tFaces, (int) Card::tPeople, (int) Card::tFine, (int) Card::tCuts }) CHECK (card.row (i).cardMs > 0 && card.gaps[i] >= 0 && card.gaps[i] < .04, Card::taskName (i) << " : " << card.row (i).note);
        return;
    }
    log ("- la carte (repetition : le processeur joue son role)");
    RenderJob::Options o;
    o.w = 1280; o.h = 720; o.f0 = toFrame (14); o.f1 = toFrame (20);
    auto render = [&] (const juce::String& name, const Version& v) { RenderJob job; o.out = out.getChildFile (name); o.out.deleteFile(); const bool ok = job.runNow (p, v, app.bank, o); CHECK (ok, name << " : " << job.state().message); return o.out; };
    const auto plain = render ("carte-sans.mp4", p.versions[0]);
    CHECK (! card.on (Card::tWrite), "sans test, rien ne passe par la carte");
    card.rehearse (true);
    CHECK (card.present() && ! card.tested(), "");
    CHECK (! card.test (app.ai, [n = 0] (const juce::String&, float) mutable { return ++n < 3; }) && ! card.tested(), "un test arrete ne change rien");
    CHECK (card.test (app.ai, [] (const juce::String&, float) { return true; }), "");
    CHECK (card.tested(), "");
    for (int i = 0; i < Card::numTasks; ++i) { const auto r = card.row (i); log ("  " + Card::taskName (i).paddedRight (' ', 30) + juce::String (r.cpuMs, 1).paddedLeft (' ', 9) + juce::String (r.cardMs, 1).paddedLeft (' ', 9) + "  " + (r.where == Card::card ? "carte " : (r.where == Card::cpu ? "proc. " : "eteint")) + "  " + r.method + " " + r.note); }
    CHECK (userFolder().getChildFile ("Test de la carte").exists() == false, "le test range derriere lui");
    for (int i : { (int) Card::tRead, (int) Card::tSeek, (int) Card::tWrite }) { CHECK (card.row (i).cardMs > 0, Card::taskName (i)); card.choose (i, Card::card); }
    if (app.ai.has (Ai::nPeople)) card.choose (Card::tPeople, Card::card);
    app.ai.arrange();
    card.look();
    CHECK (card.tested() && card.on (Card::tWrite) && card.writer() == "essai", "les choix doivent rester apres un redemarrage");
    const auto by = render ("carte-avec.mp4", p.versions[0]);
    Frame a, b;
    for (double at : { .5, 2.2, 4.9 }) { CHECK (grab (plain, at, a) && grab (by, at, b), ""); CHECK (gapOf2 (a, b) < 4, at << " : " << gapOf2 (a, b)); }
    // la carte lache : le rendu va quand meme au bout
    {
        const auto f = userFolder().getChildFile ("carte.json");
        f.replaceWithText (f.loadFileAsString().replace ("\"essai\"", "\"h264_inexistant\"").replace ("\"none\"", "\"carte_inexistante\""));
        card.look();
        CHECK (card.writer() == "h264_inexistant" && card.reading (Card::tSeek)[1] == "carte_inexistante", card.writer());
        const auto broken = render ("carte-panne.mp4", p.versions[0]);
        CHECK (! card.on (Card::tWrite), "l'encodeur en panne doit etre mis de cote");
        for (double at : { .5, 2.2, 4.9 }) { CHECK (grab (broken, at, b) && grab (plain, at, a), ""); CHECK (gapOf2 (a, b) < 4, "panne " << at << " : " << gapOf2 (a, b)); }
        auto r = Importer::read (juce::File (app.bank.videos[0].path), 9001, app.bank.folder(), app.ai, {});
        CHECK (r.error.isEmpty() && r.video.frames == app.bank.videos[0].frames, r.error << " " << r.video.frames);
        Bank::dropImages (app.bank.folder(), 9001);
    }
    userFolder().getChildFile ("carte.json").deleteFile();
    card.rehearse (false);
    app.ai.arrange();

    // une camera qui glisse regulierement sur un decor : on sait exactement ou doit etre chaque image
    {
        Frame w; w.size (2560, 700); Dice d (29);
        for (size_t i = 0; i < w.px.size(); ++i) w.px[i] = (juce::uint8) (i % 3 == 0 ? 90 : 60);
        for (int q = 0; q < 150; ++q) { const int x0 = d.i (2500), y0 = d.i (660), ww = 20 + d.i (200), hh = 20 + d.i (160), c[3] { 20 + d.i (220), 20 + d.i (220), 20 + d.i (220) }; for (int y = y0; y < juce::jmin (700, y0 + hh); ++y) for (int x = x0; x < juce::jmin (2560, x0 + ww); ++x) for (int k = 0; k < 3; ++k) w.row (y)[x * 3 + k] = (juce::uint8) c[k]; }
        const auto png = out.getChildFile ("glisse.png"), film = out.getChildFile ("glisse.mp4");
        png.deleteFile(); { juce::FileOutputStream z (png); juce::PNGImageFormat().writeImageToStream (w.toImage(), z); }
        CHECK (shell ({ "-loop", "1", "-i", png.getFullPathName(), "-t", "4", "-r", "25", "-vf", "crop=1280:700:n*12:0,scale=1280:720,setsar=1", "-c:v", "libx264", "-crf", "14", "-pix_fmt", "yuv420p", film.getFullPathName() }), "");
        const int id = app.bank.newVideoId();
        app.bank.add (Importer::read (film, id, app.bank.folder(), app.ai, {}));
        const auto scenes = app.bank.scenes (id);
        CHECK (scenes.size() == 1, (int) scenes.size());
        auto v = p.versions[0];
        Clip c;
        c.f0 = 0; c.f1 = p.totalFrames(); c.shot = scenes[0];
        v.clips = { c };
        const auto keep = p;
        p.style.fx.clear(); p.showText = false; p.autoColour = 0; for (auto& z : p.blocks) z.ownFx = false;
        p.versions[0] = v; p.current = 0;

        o.w = 3840; o.h = 2160; o.f0 = 30; o.f1 = 40;
        auto t = wall();
        const auto big = render ("4k.mp4", v);
        log ("- 4K : 10 images en " + juce::String ((wall() - t) / 1000, 1) + " s");
        CHECK (Proc::runForText ({ ff(), "-hide_banner", "-i", big.getFullPathName() }, true).contains ("3840x2160"), "");
        app.preview (toSeconds (34) + .001, a);
        CHECK (grab (big, .15, b) && gapOf2 (a, b) < 6, "4K et apercu : " << gapOf2 (a, b));

        if (! canSmooth()) log ("  (outil des ralentis absent ici)");
        else
        {
            log ("- ralentis fluides");
            v.clips[0].speed = .4f;
            o.w = 640; o.h = 360; o.f0 = 30; o.f1 = 60;
            // de combien la camera avance d'une image a l'autre : le but est toujours pareil, soit 0,4 fois 4,5 points
            auto steps = [&] (const juce::File& f, float& mean, float& worst)
            {
                Proc r; Frame x, y; x.size (proxyW, proxyH); y.size (proxyW, proxyH); std::vector<float> m;
                CHECK (r.start ({ ff(), "-nostdin", "-loglevel", "error", "-i", f.getFullPathName(), "-vf", "scale=480:270", "-f", "rawvideo", "-pix_fmt", "bgr24", "-" }, Proc::read), "");
                for (int n = 0; r.readFully (x.px.data(), x.px.size()); ++n) { if (n > 0) m.push_back (std::abs (globalMove (y, x).x) * proxyW); std::swap (x, y); }
                mean = worst = 0;
                for (float q : m) mean += q / (float) m.size();
                for (float q : m) worst = juce::jmax (worst, std::abs (q - mean));
                log ("  " + f.getFileName() + " : avance de " + juce::String (mean, 2) + " points par image, a " + juce::String (worst, 2) + " pres");
                CHECK (m.size() == 29, (int) m.size());
            };
            float m0, w0, m1, w1;
            steps (render ("ralenti-ordinaire.mp4", v), m0, w0);
            p.smoothSlow = true;
            CHECK ((bool) Project::fromVar (p.toVar()).smoothSlow && ! Project::fromVar (keep.toVar()).smoothSlow, "le choix s'enregistre");
            t = wall();
            steps (render ("ralenti-fluide.mp4", v), m1, w1);
            log ("  calcule en " + juce::String ((wall() - t) / 1000, 1) + " s");
            CHECK (std::abs (m0 - m1) < .35f && w1 < w0 * .3f, m0 << " " << w0 << " / " << m1 << " " << w1);
        }
        p = keep;
        app.bank.removeVideo (id);
    }
}

// Emporter un projet, l'ouvrir dans une banque vide sans les videos d'origine, et retrouver les memes images
static void testTravel (App& app, const juce::File& out)
{
    log ("- emporter le projet");
    const auto here = userFolder();
    const auto bag = out.getChildFile ("valise");
    bag.deleteRecursively(); bag.createDirectory();
    // une version de plus, sur un decor ou chaque image est reconnaissable : decalee, acceleree, a l'envers
    const auto keep = app.project;
    const int film = app.bank.newVideoId();
    app.bank.add (Importer::read (out.getChildFile ("glisse.mp4"), film, app.bank.folder(), app.ai, {}));
    const auto cut = app.bank.cutScene (app.bank.scenes (film)[0], 41);
    CHECK (cut.size() == 2, (int) cut.size());
    app.project.versions.push_back (app.project.versions[0]);
    {
        auto& v = app.project.versions.back();
        v.clips.clear();
        for (int f = 0, i = 0; f < app.project.totalFrames(); f += 25, ++i)
        {
            Clip c;
            c.f0 = f; c.f1 = juce::jmin (app.project.totalFrames(), f + 25); c.shot = cut[(size_t) (i % 2)]; c.offset = i * 3 % 9; c.speed = i % 3 == 1 ? 1.3f : 1.0f; c.reverse = i % 4 == 2;
            v.clips.push_back (c);
        }
    }
    const size_t which = app.project.versions.size() - 1;
    Traveller t;
    app.project.name = tr ("Été / nuit");
    CHECK (t.start (app.project, app.bank, bag), t.state().error);
    while (t.state().running) juce::Thread::sleep (50);
    const auto s = t.state();
    CHECK (s.ok && s.missing == 0, s.error << " " << s.missing);
    double weight = 0;
    for (auto& f : s.folder.findChildFiles (juce::File::findFiles, true)) weight += (double) f.getSize();
    log ("  " + s.folder.getFileName() + " : " + juce::String (s.total) + " elements, " + juce::String (weight / 1e6, 1) + " Mo");
    RenderJob::Options o;
    o.w = 1280; o.h = 720; o.f0 = toFrame (24); o.f1 = toFrame (34);
    { RenderJob j; o.out = out.getChildFile ("voyage-avant.mp4"); CHECK (j.runNow (app.project, app.project.versions[which], app.bank, o), j.state().message); }
    const auto there = out.getChildFile ("Documents ailleurs");
    there.deleteRecursively();
    const auto moved = there.getChildFile ("cle usb");
    there.createDirectory();
    CHECK (s.folder.moveFileTo (moved), "");
    setUserFolderForTests (there.getChildFile ("Documents"));
    {
        App far;
        far.openProject (moved.getChildFile ("projet.pforge"));
        CHECK (far.project.versions.size() == app.project.versions.size() && far.project.versions[0].clips.size() == app.project.versions[0].clips.size(), "");
        int lost = 0;
        for (auto& v : far.project.versions) for (size_t i = 0; i < v.clips.size(); ++i) { const auto& c = v.clips[i]; lost += c.shot < 0; if (const auto* q = far.bank.shot (c.shot)) CHECK (juce::File (far.bank.video (q->video)->path).isAChildOf (moved), ""); else ++lost; }
        for (auto& v : app.project.versions) for (auto& c : v.clips) lost -= (c.shot < 0) * 2;
        CHECK (lost == 0, lost);
        CHECK (juce::File (far.project.audio).existsAsFile() && far.projectFile == juce::File(), far.project.audio);
        const auto n = far.bank.shots.size();
        { RenderJob j; o.out = out.getChildFile ("voyage-apres.mp4"); CHECK (j.runNow (far.project, far.project.versions[which], far.bank, o), j.state().message); }
        double worst = 0;
        for (double at = .3; at < 9.8; at += .7) { Frame a, b; CHECK (grab (out.getChildFile ("voyage-avant.mp4"), at, a) && grab (out.getChildFile ("voyage-apres.mp4"), at, b), ""); worst = juce::jmax (worst, gapOf2 (a, b)); }
        log ("  apres le voyage : ecart le plus fort " + juce::String (worst, 2) + " sur 255");
        CHECK (worst < 5, worst);
        far.openProject (moved.getChildFile ("projet.pforge"));
        CHECK (far.bank.shots.size() == n, "rouvrir ne double pas les scenes");
        far.dirty = false;
    }
    setUserFolderForTests (here);
    app.bank.removeVideo (film);
    app.project = keep;
}

// Le programme s'arrete en plein import : au demarrage suivant, il reprend
static void testResume (const Kit& k, const juce::File& home)
{
    log ("- import interrompu");
    const auto here = userFolder();
    setUserFolderForTests (home.getSiblingFile ("Documents reprise"));
    userFolder().deleteRecursively();
    auto pump = [] (std::function<bool()> done, int seconds) { const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) seconds * 1000; while (! done() && juce::Time::getMillisecondCounter() < end) juce::MessageManager::getInstance()->runDispatchLoopUntil (20); return done(); };
    juce::StringArray files;
    for (int i = 0; i < 3; ++i) files.add (k.videos[(size_t) i].getFullPathName());
    for (auto& f : k.photos) files.add (f.getFullPathName());
    const auto book = userFolder().getChildFile ("Banque").getChildFile ("import en cours.json");
    size_t had = 0;
    {
        App app;
        pump ([&] { return app.aiChecked; }, 60);
        app.importer.add (files);
        CHECK (pump ([&] { return app.bank.videos.size() >= 1 && app.importer.state().progress > .02f; }, 120), "");
        had = app.bank.videos.size();
    }
    CHECK (book.existsAsFile(), "le carnet doit rester");
    CHECK (had < (size_t) files.size(), (int) had);
    {
        App app;
        CHECK (pump ([&] { return app.bank.videos.size() == (size_t) files.size() && ! app.importer.busy(); }, 240), (int) app.bank.videos.size() << " sur " << files.size());
        pump ([] { return false; }, 1);
        CHECK (! book.existsAsFile(), "import fini : plus de carnet");
        std::set<juce::String> packs;
        for (auto& f : app.bank.folder().getChildFile ("Images").findChildFiles (juce::File::findFiles, false, "*.pfi")) packs.insert (f.getFileNameWithoutExtension());
        for (auto& v : app.bank.videos) CHECK (packs.erase (juce::String (v.id)) == 1, v.name);
        CHECK (packs.empty(), "images orphelines : " << (int) packs.size());
        log ("  " + juce::String ((int) had) + " fichiers avant l'arret, " + juce::String ((int) app.bank.videos.size()) + " a la fin");
    }
    // un fichier qui fait tomber le programme trois fois est laisse de cote
    book.replaceWithText ("{ \"reste\": [], \"encours\": " + juce::JSON::toString (files[0]) + ", \"numero\": 0, \"essais\": 3 }");
    { App app; pump ([&] { return app.aiChecked; }, 60); pump ([] { return false; }, 1); CHECK (! app.importer.busy() && app.importer.state().failed == 1 && ! book.existsAsFile(), app.importer.state().failed); }
    setUserFolderForTests (here);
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
    CHECK (ai.seesFaces() && ai.cuts(), "visages et detourage doivent etre livres");
    testEyes (ai, folder.getChildFile ("astronaute.png"), true);
    testEyes (ai, folder.getChildFile ("chat.png"), false);
    testFine (ai, folder.getChildFile ("astronaute.png"), folder.getChildFile ("chat.png"), folder.getSiblingFile ("essais"));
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

// Empreinte d'un projet : une image toutes les 0,4 s. Sert a prouver qu'un ancien projet donne toujours la meme chose.
static void fingerprint (const Kit& k, const juce::File& dir, bool compare)
{
    log (compare ? "- ancien projet, meme resultat ?" : "- empreinte");
    setUserFolderForTests (dir.getChildFile ("Documents"));
    App app;
    const auto f = dir.getChildFile ("ancien.pforge"), frames = dir.getChildFile ("images.bin");
    if (! compare)
    {
        for (size_t i = 0; i < 4; ++i) app.bank.add (Importer::read (k.videos[i], app.bank.newVideoId(), app.bank.folder(), app.ai, {}));
        for (size_t i = 0; i < 4; ++i) app.bank.add (Importer::readStill (k.photos[i], app.bank.newVideoId(), app.bank.folder(), app.ai));
        juce::AudioBuffer<float> b; juce::String e;
        readAudio (k.music, b, e);
        analyseMusic (b, 44100, app.project);
        app.project.audio = k.music.getFullPathName();
        app.project.lines = { { "les murs respirent", 8.2, 11, -1, -1 }, { "(tout noir)", 23, 25, -1, -1 } };
        for (int i = 0; i < 6; ++i) { app.project.style = factoryStyles()[(size_t) i]; app.project.versions.push_back (Engine (app.bank, app.project).make (40 + i, i % 3)); }
        for (int i = 0; i < 5; ++i) { app.project.blocks[(size_t) i].ownFx = true; app.project.blocks[(size_t) i].fx = factoryStyles()[(size_t) i].fx; }
        app.project.save (f);
    }
    CHECK (Project::load (f, app.project), "");
    app.bank.load();
    frames.getParentDirectory().createDirectory();
    juce::MemoryBlock old;
    if (compare) frames.loadFileAsData (old); else frames.deleteFile();
    juce::FileOutputStream out (compare ? dir.getChildFile ("poubelle.bin") : frames);
    size_t at = 0;
    double worst = 0, sum = 0; int n = 0;
    for (int v = 0; v < (int) app.project.versions.size(); ++v)
    {
        app.project.current = v;
        for (double t = .3; t < app.project.duration - .5; t += .4)
        {
            Frame q;
            app.preview (t, q);
            const auto s = resized (q, { 0, 0, q.w, q.h }, 96, 54);
            if (! compare) { out.write (s.px.data(), s.px.size()); continue; }
            double d = 0;
            for (size_t i = 0; i < s.px.size(); ++i) d += std::abs ((int) s.px[i] - (int) static_cast<const juce::uint8*> (old.getData())[at + i]);
            at += s.px.size(); d /= (double) s.px.size();
            if (d > 6) log ("    version " + juce::String (v) + " a " + juce::String (t, 1) + " s : " + juce::String (d, 1));
            worst = juce::jmax (worst, d); sum += d; ++n;
        }
    }
    if (compare) { log ("  ecart moyen " + juce::String (sum / juce::jmax (1, n), 2) + ", pire " + juce::String (worst, 2) + " sur " + juce::String (n) + " images"); CHECK (n > 500, n); CHECK (sum / juce::jmax (1, n) < 1.5 && worst < 12, worst); }
    app.dirty = false;
}

// Planches d'images : tous les effets, tous les passages, tous les detourages (pour les regarder)
static void sheets (const juce::File& a, const juce::File& b, const juce::File& out)
{
    auto read = [] (const juce::File& f) { Frame q; juce::String e; readPhoto (f, proxyW, proxyH, q, e); photoCanvas (q, proxyW, proxyH, true); return resized (q, { 0, 0, q.w, q.h }, proxyW, proxyH); };
    const auto A = read (a), B = read (b);
    auto sheet = [&] (const juce::String& name, int n, int cols, const std::function<Frame (int, juce::String&)>& make)
    {
        const int w = 240, h = 135, rows = (n + cols - 1) / cols;
        juce::Image im (juce::Image::RGB, cols * (w + 6), rows * (h + 24), true, juce::SoftwareImageType());
        juce::Graphics g (im);
        g.fillAll (juce::Colours::black);
        for (int i = 0; i < n; ++i)
        {
            juce::String t;
            const auto f = make (i, t);
            const int x = i % cols * (w + 6), y = i / cols * (h + 24);
            g.drawImage (f.toImage(), juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h));
            g.setColour (juce::Colours::white); g.setFont (juce::FontOptions (14)); g.drawText (t, x, y + h, w, 20, juce::Justification::centred);
        }
        const auto file = out.getChildFile (name + ".png");
        file.deleteFile();
        juce::FileOutputStream s (file);
        juce::PNGImageFormat().writeImageToStream (im, s);
    };
    sheet ("planche-effets", numFx - fxDuo, 6, [&] (int i, juce::String& t) { const int id = fxDuo + i; auto f = A; const Fx x { id, 0 }; applyEffect (f, id, id == fxStrobe || id == fxBars ? 1.0f : .8f, fxA (x), fxB (x), { 3.0, 75, 1 }); t = fxName (id); return f; });
    Ai ai;
    if (ai.loadEyes (modelFolder()))
    {
        std::vector<juce::uint8> m;
        sheet ("planche-sujet", 4, 2, [&] (int i, juce::String& t)
        {
            const auto& S = i < 2 ? A : B; const auto& Z = i < 2 ? B : A;
            CHECK (ai.mask (S.px.data(), S.w, S.h, S.w * 3, m), "");
            Frame g, h; g.size (Ai::maskW, Ai::maskH);
            for (size_t k = 0; k < m.size(); ++k) g.px[k * 3] = g.px[k * 3 + 1] = g.px[k * 3 + 2] = m[k];
            enlarged (g, S.w, S.h, h);
            auto f = S;
            each (f, [&] (juce::uint8* o, int x, int y) { const float k = smooth ((h.row (y)[x * 3] / 255.0f - .28f) / .44f); const auto* q = Z.row (y) + x * 3; if (i % 2) towards (o, q[0], q[1], q[2], k); else towards (o, q[0], q[1], q[2], 1 - k); });
            t = i % 2 ? "Silhouette remplie" : tr ("Autre image derrière");
            return f;
        });
    }
    sheet ("planche-passages", (numTransitions - 1) * 3, 6, [&] (int i, juce::String& t) { const int k = 1 + i / 3; auto f = B; const float x = .25f + .25f * (float) (i % 3); applyPassage (k, x, A, f, 1, 40, { 2.0, 50 + i % 3, 0 }); t = transitionName (k) + " " + juce::String (x, 2); return f; });
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::ArgumentList args (argc, argv);
    if (args.containsOption ("--avis"))
    {   // le deuxieme avis sur une video, image par image, pour le comparer a l'original
        Ai ai; ai.loadEyes (modelFolder());
        Card::get().choose (Card::tCuts, Card::cpu);
        CutEye eye (ai);
        Proc r; Frame f; f.size (proxyW, proxyH); Traces t;
        r.start ({ ff(), "-nostdin", "-loglevel", "error", "-i", args.getValueForOption ("--avis"), "-vf", "scale=480:270", "-f", "rawvideo", "-pix_fmt", "bgr24", "-" }, Proc::read);
        std::vector<float> last;
        while (r.readFully (f.px.data(), f.px.size())) { eye.push (f); t.push_back (traceOf (f, last)); }
        eye.finish (t);
        for (auto& x : t) std::cout << x.cut << "\n";
        auto bare = t;
        for (auto& x : bare) x.cut = -1;
        auto say = [&] (const char* n, const Traces& q)
        {
            std::cerr << n;
            for (auto& z : findScenes (q)) std::cerr << " " << z.start;
            std::cerr << std::endl;
        };
        say ("seul", bare); say ("avec", t);
        return 0;
    }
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
            prepareAi (app.ai);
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
        if (args.containsOption ("--planches")) { sheets (juce::File (args.getValueForOption ("--planches")).getChildFile ("a.png"), juce::File (args.getValueForOption ("--planches")).getChildFile ("b.png"), juce::File (args.getValueForOption ("--planches"))); return failures; }
        if (args.containsOption ("--empreinte")) { fingerprint (kit, juce::File (args.getValueForOption ("--empreinte")), false); return failures; }
        if (args.containsOption ("--comparer")) { fingerprint (kit, juce::File (args.getValueForOption ("--comparer")), true); return failures; }
        App app;
        prepareAi (app.ai);
        log (app.ai.ready() ? juce::String ("IA presente") : "IA absente : " + app.ai.error());
        if (args.containsOption ("--ia")) testAi (app.ai, modelFolder().getSiblingFile ("verification"));
        testMusic (kit);
        testBank (kit, app.bank);
        testEngine (kit, app.bank, app.project);
        if (args.containsOption ("--avis2")) { testScenes (app.ai, out); testSecond (app.ai, out); juce::LookAndFeel::setDefaultLookAndFeel (nullptr); log (juce::String (failures) + " ECHEC(S)"); return failures; }
        if (args.containsOption ("--detoure")) { const juce::File d (args.getValueForOption ("--photos")); testCutRender (app, d.getChildFile ("astronaute.png"), d.getChildFile ("chat.png"), out); juce::LookAndFeel::setDefaultLookAndFeel (nullptr); log (juce::String (failures) + " ECHEC(S)"); return failures; }
        if (args.containsOption ("--carte")) { testCard (app, out, true); juce::LookAndFeel::setDefaultLookAndFeel (nullptr); log (juce::String (failures) + " ECHEC(S)"); return failures; }
        if (args.containsOption ("--trois")) { testCard (app, out, false); testTravel (app, out); testResume (kit, home); app.dirty = false; juce::LookAndFeel::setDefaultLookAndFeel (nullptr); log (juce::String (failures) + " ECHEC(S)"); return failures; }
        app.player.setAudio ([&] { juce::AudioBuffer<float> b; juce::String e; readAudio (kit.music, b, e); return b; }());
        testRender (app, out);
        if (args.containsOption ("--photos")) { const juce::File d (args.getValueForOption ("--photos")); testFine (app.ai, d.getChildFile ("astronaute.png"), d.getChildFile ("chat.png"), out); testCutRender (app, d.getChildFile ("astronaute.png"), d.getChildFile ("chat.png"), out); }
        else if (args.containsOption ("--ia")) { const auto d = modelFolder().getSiblingFile ("verification"); testCutRender (app, d.getChildFile ("astronaute.png"), d.getChildFile ("chat.png"), out); }
        testCard (app, out, false);
        testTravel (app, out);
        snapshots (app, out);
        testTools (app, out);
        app.dirty = false;
        testPhotos (kit, home);
        testLikeUser (kit, home);
        testResume (kit, home);
        { Ai eye; prepareAi (eye); testScenes (eye, out); testSecond (eye, out); }
    }
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    log (failures == 0 ? juce::String ("TOUT EST BON") : juce::String (failures) + " ECHEC(S)");
    return failures == 0 ? 0 : 1;
}
