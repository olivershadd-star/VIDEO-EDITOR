#include "Model.h"

namespace pf
{
juce::String blockName (int t)
{
    static const char* n[] { "INTRO", "COUPLET", "MONTÉE", "REFRAIN", "DROP", "BREAK", "PONT", "FIN" };
    return tr (n[juce::jlimit (0, numBlockTypes - 1, t)]);
}
juce::Colour blockColour (int t)
{
    static const juce::uint32 c[] { 0xff4a4148, 0xff7a2831, 0xffa8323d, 0xffe33d49, 0xffe8466f, 0xffffb347, 0xff6b5a3a, 0xff4a4148 };
    return juce::Colour (c[juce::jlimit (0, numBlockTypes - 1, t)]);
}
bool blockInkIsDark (int t) { return t == bChorus || t == bBreak || t == bDrop; }

juce::String cutName (int c)
{
    static const char* n[] { "libre", "au kick", "au temps", "à la mesure", "aux 4 mesures", "de plus en plus vite" };
    return tr (n[juce::jlimit (0, numCutOn - 1, c)]);
}
juce::String transitionName (int t)
{
    static const char* n[] { "Coupe", "Fondu", "Flash", "Noir", "Glisse" };
    return tr (n[juce::jlimit (0, numTransitions - 1, t)]);
}
juce::String knobName (int k)
{
    static const char* n[] { "HASARD", "VITESSE", "RETOURS", "TEXTE", "SUPERPOSER", "NOIR", "PHOTOS" };
    return n[juce::jlimit (0, numKnobs - 1, k)];
}
juce::String fxName (int f)
{
    static const char* n[] { "Couleur commune", "Noir et blanc", "Contraste", "Teinte froide", "Teinte rouge", "Grain", "Vieille cassette",
                             "Distorsion", "Tremblement", "Zoom", "Saccades", "Traînées", "Négatif", "Gros pixels", "Bords sombres" };
    return tr (n[juce::jlimit (0, numFx - 1, f)]);
}
juce::String fxHelp (int f)
{
    static const char* n[] { "Rapproche la lumière et la couleur de vidéos d'origines différentes", "Enlève la couleur", "Noirs plus noirs, blancs plus blancs",
                             "Tire l'image vers le bleu acier", "Tire l'image vers le rouge", "Grain de pellicule, plus il monte plus l'image est sale",
                             "Lignes d'écran et couleurs décalées", "Bandes d'image déplacées, comme un signal cassé", "L'image tremble", "L'image avance vers toi",
                             "L'image se fige et repart", "L'image précédente reste et s'efface lentement", "Couleurs inversées", "Image découpée en gros carrés", "Assombrit les bords" };
    return tr (n[juce::jlimit (0, numFx - 1, f)]);
}
juce::String followName (int f)
{
    static const char* n[] { "fixe", "kick", "intensité" };
    return tr (n[juce::jlimit (0, 2, f)]);
}

//==============================================================================
juce::var embeddingToVar (const Embedding& e)
{
    if (e.empty()) return {};
    float peak = 1.0e-9f;
    for (auto v : e) peak = juce::jmax (peak, std::abs (v));
    std::vector<juce::int8> q (e.size());
    for (size_t i = 0; i < e.size(); ++i) q[i] = (juce::int8) std::lround (e[i] / peak * 127.0f);
    return juce::Base64::toBase64 (q.data(), q.size());
}
Embedding embeddingFromVar (const juce::var& v)
{
    juce::MemoryOutputStream m;
    if (! v.isString() || ! juce::Base64::convertFromBase64 (m, v.toString()) || m.getDataSize() == 0) return {};
    auto* d = static_cast<const juce::int8*> (m.getData());
    Embedding e (m.getDataSize());
    for (size_t i = 0; i < e.size(); ++i) e[i] = (float) d[i];
    normalise (e);
    return e;
}

static juce::var obj (std::initializer_list<std::pair<const char*, juce::var>> items)
{
    auto* o = new juce::DynamicObject();
    for (auto& i : items) o->setProperty (i.first, i.second);
    return juce::var (o);
}
template <typename C, typename F> static juce::var list (const C& c, F f)
{
    juce::Array<juce::var> a;
    for (auto& x : c) a.add (f (x));
    return a;
}
static float num (const juce::var& v, const char* k, double d) { return v.hasProperty (k) ? (float) (double) v[k] : (float) d; }
static int whole (const juce::var& v, const char* k, int d) { return v.hasProperty (k) ? (int) v[k] : d; }

static juce::var fxToVar (const std::vector<Fx>& f) { return list (f, [] (const Fx& x) { return obj ({ { "id", x.id }, { "force", x.amount }, { "suit", x.follow } }); }); }
static std::vector<Fx> fxFromVar (const juce::var& v)
{
    std::vector<Fx> r;
    if (auto* a = v.getArray())
        for (auto& x : *a)
        {
            const int id = whole (x, "id", -1);
            if (juce::isPositiveAndBelow (id, (int) numFx)) r.push_back ({ id, juce::jlimit (0.0f, 1.0f, num (x, "force", 0)), juce::jlimit (0, 2, whole (x, "suit", 0)) });
        }
    return r;
}

juce::var Style::toVar() const
{
    juce::Array<juce::var> rs, ks;
    for (auto& r : recipes)
    {
        juce::Array<juce::var> w;
        for (auto x : r.weights) w.add (x);
        rs.add (obj ({ { "min", r.minS }, { "max", r.maxS }, { "coupe", r.cut }, { "passages", w }, { "energie", r.motion } }));
    }
    for (auto k : knobs) ks.add (k);
    return obj ({ { "nom", name }, { "recettes", rs }, { "potards", ks }, { "effets", fxToVar (fx) } });
}
Style Style::fromVar (const juce::var& v)
{
    Style s = factoryStyles().front();
    s.factory = false;
    s.name = v["nom"].toString();
    if (auto* a = v["recettes"].getArray())
        for (int i = 0; i < juce::jmin (a->size(), (int) numBlockTypes); ++i)
        {
            auto& r = s.recipes[i];
            const auto& x = a->getReference (i);
            r.minS = juce::jlimit (0.12f, 60.0f, num (x, "min", 1));
            r.maxS = juce::jlimit (r.minS, 60.0f, num (x, "max", 4));
            r.cut = juce::jlimit (0, numCutOn - 1, whole (x, "coupe", cutBar));
            r.motion = num (x, "energie", 0.5);
            if (auto* w = x["passages"].getArray())
                for (int k = 0; k < juce::jmin (w->size(), (int) numTransitions); ++k) r.weights[k] = juce::jmax (0.0f, (float) (double) w->getReference (k));
        }
    if (auto* a = v["potards"].getArray())
        for (int i = 0; i < juce::jmin (a->size(), (int) numKnobs); ++i) s.knobs[i] = juce::jlimit (0.0f, 1.0f, (float) (double) a->getReference (i));
    s.fx = fxFromVar (v["effets"]);
    return s;
}

//============================================================================== styles d'origine
std::vector<Style> factoryStyles()
{
    // duree mini, maxi, coupe, { coupe, fondu, flash, noir, glisse }, energie voulue
    auto r = [] (float a, float b, int c, std::initializer_list<float> w, float m)
    {
        Recipe x;
        x.minS = a; x.maxS = b; x.cut = c; x.motion = m;
        int i = 0;
        for (auto v : w) x.weights[i++] = v;
        return x;
    };
    auto make = [] (const char* n, std::initializer_list<Recipe> rs, std::initializer_list<float> ks, std::vector<Fx> fx)
    {
        Style s;
        s.name = tr (n);
        int i = 0;
        for (auto& x : rs) s.recipes[i++] = x;
        i = 0;
        for (auto k : ks) s.knobs[i++] = k;
        s.fx = std::move (fx);
        s.factory = true;
        return s;
    };
    std::vector<Style> v;
    //                                       INTRO  COUPLET  MONTEE  REFRAIN  DROP  BREAK  PONT  FIN
    v.push_back (make ("Industriel haché",
        { r (4, 8, cutFourBars, { 1, 4, 0, 1, 0 }, .2f), r (2, 5, cutBar, { 5, 1, 0, 0, 0 }, .45f), r (.5f, 3, cutAccelerate, { 6, 0, 1, 0, 0 }, .7f),
          r (.2f, 1.5f, cutKick, { 6, 0, 2, 0, 1 }, .95f), r (.2f, 1.2f, cutKick, { 6, 0, 3, 0, 1 }, 1.f), r (5, 12, cutFree, { 0, 5, 0, 1, 0 }, .15f),
          r (2, 6, cutBar, { 3, 2, 0, 0, 0 }, .4f), r (4, 10, cutFourBars, { 1, 3, 0, 2, 0 }, .2f) },
        { .45f, .6f, .3f, .8f, .4f, .15f },
        { { fxUnify, .5f, 0 }, { fxBW, .6f, 0 }, { fxContrast, .55f, 0 }, { fxGrain, .4f, 0 }, { fxStutter, .35f, 2 }, { fxDistort, .3f, 1 }, { fxVignette, .4f, 0 } }));
    v.push_back (make ("EBM martial",
        { r (3, 6, cutBar, { 3, 1, 0, 1, 0 }, .3f), r (1.8f, 2.2f, cutBar, { 1, 0, 0, 0, 0 }, .5f), r (.9f, 2, cutBeat, { 1, 0, 0, 0, 0 }, .7f),
          r (.4f, 1.f, cutBeat, { 6, 0, 1, 0, 0 }, .85f), r (.4f, 1.f, cutBeat, { 6, 0, 2, 0, 0 }, .95f), r (3, 6, cutBar, { 2, 1, 0, 2, 0 }, .25f),
          r (1.8f, 4, cutBar, { 1, 0, 0, 0, 0 }, .5f), r (3, 6, cutBar, { 2, 1, 0, 2, 0 }, .3f) },
        { .3f, .55f, .6f, .85f, .1f, .1f },
        { { fxUnify, .6f, 0 }, { fxBW, .9f, 0 }, { fxContrast, .8f, 0 }, { fxZoom, .3f, 1 }, { fxVignette, .5f, 0 } }));
    v.push_back (make ("Techno hypnotique",
        { r (6, 12, cutFourBars, { 1, 5, 0, 1, 0 }, .2f), r (3, 7, cutBar, { 2, 3, 0, 0, 0 }, .4f), r (1, 4, cutAccelerate, { 3, 1, 0, 0, 0 }, .6f),
          r (.9f, 2.f, cutBeat, { 4, 1, 1, 0, 0 }, .75f), r (.45f, 1.9f, cutBeat, { 4, 1, 1, 0, 0 }, .85f), r (6, 14, cutFree, { 0, 5, 0, 1, 0 }, .15f),
          r (3, 7, cutBar, { 1, 2, 0, 0, 0 }, .4f), r (6, 12, cutFourBars, { 0, 3, 0, 2, 0 }, .2f) },
        { .25f, .45f, .85f, .6f, .5f, .15f },
        { { fxUnify, .6f, 0 }, { fxCold, .45f, 0 }, { fxContrast, .45f, 0 }, { fxZoom, .35f, 1 }, { fxTrails, .45f, 0 }, { fxGrain, .2f, 0 } }));
    v.push_back (make ("Ambient lent",
        { r (8, 16, cutFourBars, { 0, 5, 0, 1, 0 }, .1f), r (6, 12, cutFourBars, { 0, 5, 0, 1, 0 }, .2f), r (4, 9, cutBar, { 0, 5, 0, 0, 0 }, .35f),
          r (4, 8, cutBar, { 0, 5, 0, 0, 0 }, .4f), r (4, 8, cutBar, { 0, 5, 0, 0, 0 }, .45f), r (9, 18, cutFree, { 0, 4, 0, 2, 0 }, .05f),
          r (6, 12, cutFourBars, { 0, 5, 0, 0, 0 }, .2f), r (8, 16, cutFourBars, { 0, 4, 0, 2, 0 }, .1f) },
        { .4f, .25f, .4f, .7f, .85f, .15f },
        { { fxUnify, .7f, 0 }, { fxCold, .55f, 0 }, { fxGrain, .25f, 0 }, { fxTrails, .6f, 0 }, { fxVignette, .55f, 0 } }));
    v.push_back (make ("IDM éclaté",
        { r (2, 9, cutFree, { 3, 3, 0, 1, 0 }, .25f), r (.3f, 5, cutBeat, { 5, 1, 0, 0, 1 }, .5f), r (.2f, 3, cutAccelerate, { 5, 0, 1, 0, 1 }, .7f),
          r (.12f, 3, cutKick, { 6, 0, 1, 0, 2 }, .8f), r (.12f, 2.5f, cutKick, { 6, 0, 2, 0, 2 }, .9f), r (2, 10, cutFree, { 1, 3, 0, 1, 0 }, .2f),
          r (.3f, 6, cutFree, { 3, 1, 0, 0, 1 }, .5f), r (2, 9, cutFree, { 1, 3, 0, 2, 0 }, .2f) },
        { .8f, .55f, .35f, .6f, .45f, .25f },
        { { fxUnify, .4f, 0 }, { fxStutter, .6f, 2 }, { fxDistort, .45f, 1 }, { fxPixels, .25f, 1 }, { fxCold, .3f, 0 }, { fxGrain, .3f, 0 } }));
    v.push_back (make ("Électro-indus chanté",
        { r (4, 8, cutFourBars, { 1, 4, 0, 1, 0 }, .2f), r (1.5f, 4, cutBar, { 5, 1, 0, 0, 0 }, .4f), r (.5f, 2.5f, cutAccelerate, { 6, 0, 1, 0, 0 }, .7f),
          r (.4f, 1.9f, cutBeat, { 6, 0, 1, 0, 0 }, .85f), r (.25f, 1.4f, cutKick, { 6, 0, 2, 0, 0 }, .95f), r (4, 10, cutFree, { 0, 5, 0, 1, 0 }, .15f),
          r (2, 5, cutBar, { 3, 2, 0, 0, 0 }, .4f), r (4, 10, cutFourBars, { 0, 3, 0, 2, 0 }, .2f) },
        { .35f, .5f, .45f, 1.f, .35f, .15f },
        { { fxUnify, .5f, 0 }, { fxRed, .4f, 0 }, { fxContrast, .6f, 0 }, { fxLines, .35f, 0 }, { fxShake, .3f, 1 }, { fxGrain, .35f, 0 }, { fxVignette, .4f, 0 } }));
    return v;
}

//============================================================================== Projet
int Project::blockAt (double t) const
{
    for (size_t i = 0; i < blocks.size(); ++i)
        if (t < blocks[i].t1) return (int) i;
    return (int) blocks.size() - 1;
}
double Project::snapToBeat (double t) const
{
    const double b = beatLength();
    return juce::jlimit (0.0, juce::jmax (0.0, duration), firstBeat + std::round ((t - firstBeat) / b) * b);
}
float Project::kickAt (double t) const
{
    auto it = std::upper_bound (kicks.begin(), kicks.end(), t + 0.02);
    if (it == kicks.begin()) return 0.0f;
    const double d = juce::jmax (0.0, t - *std::prev (it));
    return (float) std::exp (-d / 0.12);
}

static juce::var clipToVar (const Clip& c)
{
    return obj ({ { "a", c.f0 }, { "b", c.f1 }, { "plan", c.shot }, { "depart", c.offset }, { "vitesse", c.speed }, { "arriere", c.reverse }, { "miroir", c.mirror },
                  { "zoom", c.zoom }, { "passage", c.transition }, { "passageDuree", c.transitionFrames }, { "dessus", c.overlay }, { "dessusPlan", c.overlayShot },
                  { "dessusDepart", c.overlayOffset }, { "dessusForce", c.overlayAmount }, { "verrou", c.locked }, { "raison", c.why }, { "camera", c.move }, { "cameraForce", c.moveAmount }, { "viseX", c.aimX }, { "viseY", c.aimY } });
}
static Clip clipFromVar (const juce::var& v)
{
    Clip c;
    c.f0 = whole (v, "a", 0); c.f1 = whole (v, "b", 0); c.shot = whole (v, "plan", -1); c.offset = whole (v, "depart", 0);
    c.speed = juce::jlimit (0.1f, 8.0f, num (v, "vitesse", 1)); c.reverse = (bool) v["arriere"]; c.mirror = (bool) v["miroir"]; c.zoom = juce::jlimit (1.0f, 4.0f, num (v, "zoom", 1));
    c.transition = juce::jlimit (0, numTransitions - 1, whole (v, "passage", 0)); c.transitionFrames = juce::jmax (0, whole (v, "passageDuree", 0));
    c.overlay = juce::jlimit (0, 3, whole (v, "dessus", 0)); c.overlayShot = whole (v, "dessusPlan", -1); c.overlayOffset = whole (v, "dessusDepart", 0);
    c.move = juce::jlimit (0, numMoves - 1, whole (v, "camera", 0)); c.moveAmount = juce::jlimit (0.0f, 1.0f, num (v, "cameraForce", 0)); c.aimX = juce::jlimit (-1.0f, 1.0f, num (v, "viseX", 0)); c.aimY = juce::jlimit (-1.0f, 1.0f, num (v, "viseY", 0));
    c.overlayAmount = num (v, "dessusForce", 0); c.locked = (bool) v["verrou"]; c.why = v["raison"].toString();
    return c;
}

juce::var Project::toVar() const
{
    auto same = [] (auto x) { return juce::var (x); };
    juce::MemoryBlock w (wave.size());
    for (size_t i = 0; i < wave.size(); ++i) w[i] = (char) (juce::uint8) juce::jlimit (0, 255, (int) (wave[i] * 255.0f));
    return obj ({ { "programme", "Picture Forge" }, { "format", 1 }, { "nom", name }, { "son", audio }, { "duree", duration }, { "tempo", bpm }, { "premierTemps", firstBeat }, { "mesure", barPhase },
                  { "kicks", list (kicks, same) }, { "onde", juce::Base64::toBase64 (w.getData(), w.getSize()) },
                  { "blocs", list (blocks, [] (const Block& b) { return obj ({ { "a", b.t0 }, { "b", b.t1 }, { "type", b.type }, { "intensite", b.intensity }, { "effetsPropres", b.ownFx }, { "effets", fxToVar (b.fx) } }); }) },
                  { "texte", list (lines, [] (const Line& l) { return obj ({ { "t", l.text }, { "a", l.t0 }, { "b", l.t1 }, { "plan", l.shot }, { "famille", l.family } }); }) },
                  { "style", style.toVar() }, { "actuelle", current }, { "afficheTexte", showText }, { "photosEntieres", wholePhotos }, { "jetes", list (thrown, same) },
                  { "versions", list (versions, [] (const Version& x) { return obj ({ { "nom", x.name }, { "tirage", x.seed }, { "caractere", x.flavour }, { "gardee", x.kept }, { "plans", list (x.clips, clipToVar) } }); }) } });
}

Project Project::fromVar (const juce::var& v)
{
    Project p;
    p.name = v["nom"].toString();
    p.audio = v["son"].toString();
    p.duration = (double) v["duree"];
    p.bpm = juce::jlimit (30.0, 300.0, (double) v["tempo"]);
    p.firstBeat = (double) v["premierTemps"];
    p.barPhase = whole (v, "mesure", 0);
    p.showText = v.hasProperty ("afficheTexte") ? (bool) v["afficheTexte"] : true;
    p.wholePhotos = v.hasProperty ("photosEntieres") ? (bool) v["photosEntieres"] : true;
    p.current = whole (v, "actuelle", 0);
    if (auto* a = v["kicks"].getArray()) for (auto& x : *a) p.kicks.push_back ((double) x);
    juce::MemoryOutputStream m;
    if (juce::Base64::convertFromBase64 (m, v["onde"].toString()))
        for (size_t i = 0; i < m.getDataSize(); ++i) p.wave.push_back ((float) static_cast<const juce::uint8*> (m.getData())[i] / 255.0f);
    if (auto* a = v["blocs"].getArray())
        for (auto& x : *a)
        {
            Block b;
            b.t0 = (double) x["a"]; b.t1 = (double) x["b"]; b.type = juce::jlimit (0, numBlockTypes - 1, whole (x, "type", 1)); b.intensity = num (x, "intensite", .5);
            b.ownFx = (bool) x["effetsPropres"]; b.fx = fxFromVar (x["effets"]);
            p.blocks.push_back (b);
        }
    if (auto* a = v["texte"].getArray())
        for (auto& x : *a)
        {
            Line l;
            l.text = x["t"].toString(); l.t0 = (double) x["a"]; l.t1 = (double) x["b"]; l.shot = whole (x, "plan", -1); l.family = whole (x, "famille", -1);
            p.lines.push_back (l);
        }
    p.style = Style::fromVar (v["style"]);
    if (auto* a = v["jetes"].getArray()) for (auto& x : *a) p.thrown.insert ((int) x);
    if (auto* a = v["versions"].getArray())
        for (auto& x : *a)
        {
            Version q;
            q.name = x["nom"].toString(); q.seed = (juce::int64) x["tirage"]; q.kept = (bool) x["gardee"]; q.flavour = juce::jlimit (0, 2, whole (x, "caractere", 0));
            if (auto* c = x["plans"].getArray()) for (auto& y : *c) q.clips.push_back (clipFromVar (y));
            p.versions.push_back (std::move (q));
        }
    return p;
}

bool Project::save (const juce::File& f) const
{
    f.getParentDirectory().createDirectory();
    juce::TemporaryFile t (f);
    return t.getFile().replaceWithText (juce::JSON::toString (toVar(), true)) && t.overwriteTargetFileWithTemporary();
}
bool Project::load (const juce::File& f, Project& out)
{
    juce::var v;
    if (juce::JSON::parse (f.loadFileAsString(), v).failed() || v["programme"].toString() != "Picture Forge") return false;
    out = fromVar (v);
    if (! juce::File::isAbsolutePath (out.audio) || ! juce::File (out.audio).existsAsFile())
    {   // projet deplace sur un autre ordinateur : le morceau est peut-etre a cote du projet
        const auto beside = f.getSiblingFile (out.audio.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false));
        if (beside.existsAsFile()) out.audio = beside.getFullPathName();
    }
    return true;
}
}
