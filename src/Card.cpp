#include "Card.h"
#include "Ai.h"
#include "Bank.h"
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <dxgi1_6.h>
 #include <wrl/client.h>
 #pragma comment (lib, "dxgi.lib")
#endif

namespace pf
{
Card& Card::get() { static Card c; return c; }
juce::File Card::file() const { return userFolder().getChildFile ("carte.json"); }

juce::String Card::taskName (int t)
{
    static const char* n[] { "Importer les vidéos", "Relire les plans au rendu", "Écrire le clip", "Trier les images", "Trouver les visages", "Détourer les personnes", "Détourer tout le reste", "Deuxième avis sur les coupes", "Ralentis fluides" };
    return tr (n[juce::jlimit (0, numTasks - 1, t)]);
}
juce::String Card::taskHelp (int t)
{
    static const char* n[] { "lecture complète d'un fichier", "beaucoup de petits morceaux", "encodage du fichier MP4", "ce que l'IA voit dans chaque scène", "pour cadrer le sujet", "suit une personne d'image en image", "animaux, objets, photos ; contours fins", "changements de décor difficiles à voir", "dessine les images manquantes" };
    return tr (n[juce::jlimit (0, numTasks - 1, t)]);
}
bool Card::allows (int t, int w)
{
    if (w == off) return t >= tPeople;
    return true;
}

static void defaults (Card::Row* r)
{   // tant que rien n'est mesure : comme avant la 0.3, plus ce que tout processeur sait faire vite
    for (int i = 0; i < Card::numTasks; ++i) r[i] = {};
    r[Card::tFine].where = r[Card::tCuts].where = Card::off;
}

void Card::look()
{
    juce::String n;
    double g = 0;
   #if JUCE_WINDOWS
    using Microsoft::WRL::ComPtr;
    ComPtr<IDXGIFactory6> factory;
    if (SUCCEEDED (CreateDXGIFactory1 (IID_PPV_ARGS (&factory))))
    {
        ComPtr<IDXGIAdapter1> a;
        for (UINT i = 0; factory->EnumAdapterByGpuPreference (i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS (&a)) != DXGI_ERROR_NOT_FOUND; ++i, a.Reset())
        {
            DXGI_ADAPTER_DESC1 d {};
            if (FAILED (a->GetDesc1 (&d)) || (d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0) continue;
            n = juce::String (d.Description).trim();
            g = (double) d.DedicatedVideoMemory / 1073741824.0;
            break;
        }
    }
   #endif
    if (juce::SystemStats::getEnvironmentVariable ("PICTUREFORGE_CARTE", {}) == "logicielle") { n = tr ("Carte simulée par Windows"); g = 0; }
    const juce::ScopedLock sl (lock);
    found = fake ? tr ("Carte d'essai") : n;
    giga = g;
    measured = false;
    defaults (rows);
    juce::var v;
    if (! juce::JSON::parse (file().loadFileAsString(), v).wasOk() || v["carte"].toString() != found) return;      // autre machine, autre carte : on repart de zero
    if (auto* a = v["travaux"].getArray(); a && a->size() == numTasks)
        for (int i = 0; i < numTasks; ++i)
        {
            const auto& x = (*a)[i];
            rows[i] = { juce::jlimit (0, 2, (int) x["ou"]), (double) x["processeur"], (double) x["carte"], x["methode"].toString(), x["note"].toString() };
            if (! allows (i, rows[i].where)) rows[i].where = cpu;
        }
    measured = (bool) v["teste"];
}
void Card::save() const
{
    auto* o = new juce::DynamicObject();
    juce::var keep (o);
    juce::Array<juce::var> a;
    for (auto& r : rows)
    {
        auto* q = new juce::DynamicObject();
        q->setProperty ("ou", r.where); q->setProperty ("processeur", r.cpuMs); q->setProperty ("carte", r.cardMs); q->setProperty ("methode", r.method); q->setProperty ("note", r.note);
        a.add (juce::var (q));
    }
    o->setProperty ("carte", found); o->setProperty ("teste", measured); o->setProperty ("travaux", a);
    userFolder().createDirectory();
    file().replaceWithText (juce::JSON::toString (keep));
}
void Card::rehearse (bool yes) { { const juce::ScopedLock sl (lock); fake = yes; } look(); }
bool Card::present() const { const juce::ScopedLock sl (lock); return found.isNotEmpty(); }
juce::String Card::name() const { const juce::ScopedLock sl (lock); return found; }
Card::Row Card::row (int t) const { const juce::ScopedLock sl (lock); return rows[juce::jlimit (0, numTasks - 1, t)]; }
void Card::choose (int t, int w)
{
    const juce::ScopedLock sl (lock);
    if (! juce::isPositiveAndBelow (t, (int) numTasks) || ! allows (t, w)) return;
    rows[t].where = w;
    save();
}
void Card::failed (int t, const juce::String& why)
{
    const juce::ScopedLock sl (lock);
    if (! juce::isPositiveAndBelow (t, (int) numTasks)) return;
    rows[t].where = t == tFine ? off : cpu;
    rows[t].note = tr ("la carte a lâché en plein travail") + (why.isEmpty() ? juce::String() : " : " + why.substring (0, 90));
    save();
}

juce::StringArray Card::reading (int t) const
{
    const auto r = row (t);
    if (! on (t) || r.method.isEmpty()) return {};
    return { "-hwaccel", r.method };
}
static juce::StringArray writerArgs (const juce::String& m)
{
    if (m == "h264_nvenc") return { "-c:v", m, "-preset", "p5", "-tune", "hq", "-rc", "vbr", "-cq", "18", "-b:v", "0", "-spatial-aq", "1", "-profile:v", "high" };
    if (m == "h264_amf")   return { "-c:v", m, "-quality", "quality", "-rc", "cqp", "-qp_i", "17", "-qp_p", "19", "-profile:v", "high" };
    if (m == "h264_qsv")   return { "-c:v", m, "-preset", "medium", "-global_quality", "18" };
    if (m == "essai")      return { "-c:v", "libx264", "-preset", "ultrafast", "-crf", "17" };
    if (m != "libx264") return { "-c:v", m };
    return { "-c:v", "libx264", "-preset", "veryfast", "-crf", "17" };
}
juce::StringArray Card::writing() const { return writerArgs (writer()); }

juce::String Card::summary() const
{
    if (! present()) return tr ("Pas de carte graphique utilisable : tout passe par le processeur.");
    if (! tested()) return tr ("Carte pas encore testée : tout passe par le processeur.");
    int n = 0;
    for (int i = 0; i < numTasks; ++i) n += on (i);
    return n == 0 ? tr ("Carte testée : ici, le processeur est aussi rapide partout.") : tr ("La carte s'occupe de ") + juce::String (n) + tr (" travaux sur ") + juce::String ((int) numTasks) + ".";
}

//============================================================================== le test
namespace
{
double nowMs() { return juce::Time::getMillisecondCounterHiRes(); }
juce::StringArray base() { return { ffmpegFile().getFullPathName(), "-hide_banner", "-nostdin", "-loglevel", "error" }; }

// Lit un morceau et garde une empreinte de quelques images, pour comparer les deux facons de lire
bool readPart (const juce::StringArray& extra, const juce::File& f, double at, int frames, int w, int h, std::vector<juce::uint8>& print, juce::String& error)
{
    auto a = base();
    a.addArray (extra);
    if (at > 0) a.addArray ({ "-ss", juce::String (at, 3) });
    a.addArray ({ "-i", f.getFullPathName(), "-an", "-vf", frameFilter (Video(), w, h), "-frames:v", juce::String (frames), "-f", "rawvideo", "-pix_fmt", "bgr24", "-" });
    Proc p;
    if (! p.start (a, Proc::read)) { error = tr ("FFmpeg n'a pas démarré"); return false; }
    std::vector<juce::uint8> px ((size_t) (w * h * 3));
    int n = 0;
    for (; n < frames && p.readFully (px.data(), px.size()); ++n)
        if (n % 10 == 0) for (size_t i = 0; i < px.size(); i += 997) print.push_back (px[i]);
    if (n < frames) { p.kill(); error = tr ("lecture incomplète"); return false; }
    p.kill();
    return true;
}
double gap (const std::vector<juce::uint8>& a, const std::vector<juce::uint8>& b)
{
    if (a.empty() || a.size() != b.size()) return 255;
    double s = 0;
    for (size_t i = 0; i < a.size(); ++i) s += std::abs ((int) a[i] - (int) b[i]);
    return s / (double) a.size();
}
bool writeTest (const juce::String& method, const std::vector<Frame>& film, int count, const juce::File& out, double& ms)
{
    auto a = base();
    a.addArray ({ "-y", "-f", "rawvideo", "-pix_fmt", "bgr24", "-s", juce::String (film[0].w) + "x" + juce::String (film[0].h), "-r", juce::String (fps), "-i", "-", "-an" });
    a.removeString ("-nostdin");
    a.addArray (writerArgs (method));
    a.addArray ({ "-pix_fmt", "yuv420p", "-vf", "scale=out_color_matrix=bt709:out_range=tv", "-g", "50", out.getFullPathName() });
    Proc p;
    const double t = nowMs();
    if (! p.start (a, Proc::write)) return false;
    for (int i = 0; i < count; ++i) { const auto& f = film[(size_t) i % film.size()]; if (! p.writeFully (f.px.data(), f.px.size())) { p.kill(); return false; } }
    if (p.wait() != 0) return false;
    ms = (nowMs() - t) / count;
    return out.getSize() > 1000;
}
}

bool Card::test (Ai& ai, const std::function<bool (const juce::String&, float)>& say)
{
    const auto dir = userFolder().getChildFile ("Test de la carte");
    dir.deleteRecursively(); dir.createDirectory();
    struct Clean { juce::File d; ~Clean() { d.deleteRecursively(); } } clean { dir };
    Row r[numTasks];
    defaults (r);
    const bool here = present();
    auto pick = [&] (int t, bool ok, double favour)
    {   // la carte ne gagne que si elle marche ET qu'elle va plus vite
        r[t].where = ok && (r[t].cpuMs <= 0 || r[t].cardMs < r[t].cpuMs * favour) ? card : cpu;
        if (ok && r[t].where == cpu) r[t].note = tr ("marche aussi sur la carte, mais pas plus vite");
    };
    const auto clip = dir.getChildFile ("mire.mp4");

    // 1. lire
    if (! say (tr ("Je fabrique une vidéo d'essai"), .02f)) return false;
    {
        auto a = base();
        a.addArray ({ "-y", "-f", "lavfi", "-i", "testsrc2=s=1920x1080:r=25:d=12,noise=alls=12:allf=t", "-c:v", "libx264", "-preset", "veryfast", "-crf", "20", "-g", "50", "-pix_fmt", "yuv420p", clip.getFullPathName() });
        Proc::runForText (a, false);
    }
    const juce::StringArray ways = ! here ? juce::StringArray() : (rehearsing() ? juce::StringArray { "none" } : juce::StringArray { "cuda", "d3d11va" });
    for (int t : { (int) tRead, (int) tSeek })
    {
        if (! say (taskName (t) + " : le processeur", t == tRead ? .06f : .16f)) return false;
        auto run = [&] (const juce::StringArray& extra, std::vector<juce::uint8>& print, double& ms)
        {
            juce::String e;
            const double s = nowMs();
            bool ok = true;
            if (t == tRead) { ok = readPart (extra, clip, 0, 290, proxyW, proxyH, print, e); ms = (nowMs() - s) / 290; }
            else { for (int k = 0; k < 6 && ok; ++k) ok = readPart (extra, clip, .4 + k * 1.7, 30, 1920, 1080, print, e); ms = (nowMs() - s) / 180; }
            return ok;
        };
        std::vector<juce::uint8> want;
        double ms = 0;
        if (! run ({}, want, ms)) { r[t].note = tr ("la vidéo d'essai n'a pas pu être lue"); continue; }
        r[t].cpuMs = ms;
        bool ok = false;
        for (auto& w : ways)
        {
            if (! say (taskName (t) + " : la carte", t == tRead ? .11f : .21f)) return false;
            std::vector<juce::uint8> got;
            double q = 0;
            if (! run ({ "-hwaccel", w }, got, q) || gap (want, got) > 2) continue;
            if (! ok || q < r[t].cardMs) { r[t].cardMs = q; r[t].method = w; }
            ok = true;
        }
        if (here && ! ok) r[t].note = tr ("la carte ne sait pas le faire ici");
        pick (t, ok, .95);
    }

    // 2. ecrire
    {
        if (! say (taskName (tWrite), .26f)) return false;
        std::vector<Frame> film (12);
        Dice d (5);
        for (size_t k = 0; k < film.size(); ++k)
        {
            film[k].size (1920, 1080);
            for (int y = 0; y < 1080; ++y) for (int x = 0; x < 1920; ++x) { auto* p = film[k].row (y) + x * 3; const int v = ((x + (int) k * 9) ^ y) & 255; p[0] = (juce::uint8) (v / 2 + 40); p[1] = (juce::uint8) (x * 200 / 1920); p[2] = (juce::uint8) (y * 200 / 1080 + (v & 31)); }
        }
        double ms = 0;
        if (writeTest ("libx264", film, 100, dir.getChildFile ("a.mp4"), ms)) r[tWrite].cpuMs = ms;
        bool ok = false;
        for (auto& w : ! here ? juce::StringArray() : (rehearsing() ? juce::StringArray { "essai" } : juce::StringArray { "h264_nvenc", "h264_amf", "h264_qsv" }))
        {
            const auto f = dir.getChildFile (w + ".mp4");
            juce::String e;
            std::vector<juce::uint8> want, got;
            if (! writeTest (w, film, 100, f, ms) || ! readPart ({}, f, 0, 100, 1920, 1080, got, e) || ! readPart ({}, dir.getChildFile ("a.mp4"), 0, 100, 1920, 1080, want, e) || gap (want, got) > 6) continue;
            r[tWrite].method = w; r[tWrite].cardMs = ms;
            ok = true;
            break;
        }
        if (here && ! ok) r[tWrite].note = tr ("la carte ne sait pas le faire ici");
        pick (tWrite, ok, 1.15);          // a vitesse egale, autant laisser le processeur aux effets
    }

    // 3. les IA
    for (int t : { (int) tSort, (int) tFaces, (int) tPeople, (int) tFine, (int) tCuts })
    {
        if (! say (taskName (t), .36f + .1f * (float) (t - tSort))) return false;
        const auto b = ai.bench (t, here);
        r[t].cpuMs = b.cpuMs; r[t].cardMs = b.cardMs;
        gaps[t] = b.gap;
        if (b.missing) { r[t].where = off; r[t].note = tr ("modèle absent du dossier IA"); if (! allows (t, off)) r[t].where = cpu; continue; }
        pick (t, b.cardOk, .9);
        if (here && ! b.cardOk) r[t].note = b.why.isNotEmpty() ? b.why.substring (0, 110) : tr ("la carte ne donne pas le même résultat");
        // trop lent sur le processeur : on s'en passe
        if (r[t].where == cpu && ((t == tFine && b.cpuMs > 700) || (t == tCuts && b.cpuMs > 250))) { r[t].where = off; r[t].note = (here && ! b.cardOk ? r[t].note + ", et " : juce::String()) + (b.cardOk ? tr ("trop lent ici, même sur la carte") : tr ("trop lent sur le processeur")); }
        if (t == tCuts) for (auto* v : { &r[t].cpuMs, &r[t].cardMs }) if (*v > 0) *v /= Ai::cutWindow / 2;      // il regarde les images par paquets
    }

    // 4. ralentis
    {
        if (! say (taskName (tSlow), .9f)) return false;
        auto& s = r[tSlow];
        if (! canSmooth()) { s.where = off; s.note = tr ("outil absent du dossier Outils"); }
        else
        {
            const auto in = dir.getChildFile ("avant");
            in.createDirectory();
            auto a = base();
            a.addArray ({ "-i", clip.getFullPathName(), "-vf", "scale=960:540", "-frames:v", "7", in.getChildFile ("%08d.png").getFullPathName() });
            Proc::runForText (a, false);
            bool ok[2] {};
            for (int w : { (int) card, (int) cpu })
            {
                if (w == card && ! here) continue;
                { const juce::ScopedLock sl (lock); rows[tSlow].where = w; }
                const auto out = dir.getChildFile ("apres" + juce::String (w));
                juce::String e;
                const double z = nowMs();
                ok[w == card] = smoothFrames (in, out, 14, [&] { return nowMs() - z < 60000; }, e);
                (w == card ? s.cardMs : s.cpuMs) = ok[w == card] ? (nowMs() - z) / 14 : -1;
                if (ok[1]) break;                // la carte y arrive : le processeur serait bien trop lent
            }
            s.where = ok[1] ? card : (ok[0] ? cpu : off);
            if (! ok[1] && ! ok[0]) s.note = tr ("ne démarre pas sur cette machine");
            else if (! ok[1]) s.note = tr ("très lent sur le processeur");
        }
    }
    {
        const juce::ScopedLock sl (lock);
        for (int i = 0; i < numTasks; ++i) rows[i] = r[i];
        measured = true;
        save();
    }
    ai.arrange();
    say (tr ("Test terminé"), 1);
    return true;
}

//============================================================================== ralentis fluides
static juce::File rife()
{
    const auto d = toolFile ("rife");
   #if JUCE_WINDOWS
    return d.getChildFile ("rife-ncnn-vulkan.exe");
   #else
    return d.getChildFile ("rife-ncnn-vulkan");
   #endif
}
bool canSmooth() { return rife().existsAsFile() && rife().getSiblingFile ("rife-v4.6").isDirectory(); }
bool smoothFrames (const juce::File& in, const juce::File& out, int count, const std::function<bool()>& goOn, juce::String& error)
{
    const int first = Card::get().where (Card::tSlow);
    if (! canSmooth() || first == Card::off) { error = tr ("ralentis fluides absents"); return false; }
    for (int w : { first, (int) Card::cpu })
    {
        out.deleteRecursively(); out.createDirectory();
        juce::StringArray a { rife().getFullPathName(), "-i", in.getFullPathName(), "-o", out.getFullPathName(), "-m", rife().getSiblingFile ("rife-v4.6").getFullPathName(), "-n", juce::String (count), "-f", "%08d.png" };
        if (w == Card::cpu || Card::get().rehearsing()) a.addArray ({ "-g", "-1" });
        Proc p;
        if (p.start (a, 0))
            while (! p.finished (100)) if (goOn && ! goOn()) { p.kill(); error = tr ("arrêté"); return false; }
        p.kill();
        if (out.getNumberOfChildFiles (juce::File::findFiles, "*.png") >= count) return true;
        if (w == Card::cpu) break;
    }
    error = tr ("les images intermédiaires n'ont pas pu être calculées");
    return false;
}
}
