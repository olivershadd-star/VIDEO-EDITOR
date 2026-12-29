#include "Bank.h"
#include "Card.h"

namespace pf
{
juce::Image Frame::toImage() const
{
    juce::Image i;
    toImage (i);
    return i;
}
void Frame::toImage (juce::Image& i) const
{
    if (w <= 0) { i = {}; return; }
    if (i.getWidth() != w || i.getHeight() != h || i.getFormat() != juce::Image::RGB || i.getReferenceCount() > 1)
        i = juce::Image (juce::Image::RGB, w, h, false, juce::SoftwareImageType());
    juce::Image::BitmapData d (i, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < h; ++y)
    {
        const auto* s = row (y);
        if (d.pixelStride == 3) { std::memcpy (d.getLinePointer (y), s, (size_t) w * 3); continue; }
        for (int x = 0; x < w; ++x) d.setPixelColour (x, y, juce::Colour (s[x * 3 + 2], s[x * 3 + 1], s[x * 3]));
    }
}
Frame Frame::from (const juce::Image& source)
{
    Frame f;
    if (! source.isValid()) return f;
    const auto i = source.convertedToFormat (juce::Image::RGB);
    f.size (i.getWidth(), i.getHeight());
    juce::Image::BitmapData d (i, juce::Image::BitmapData::readOnly);
    for (int y = 0; y < f.h; ++y)
    {
        auto* o = f.row (y);
        if (d.pixelStride == 3) { std::memcpy (o, d.getLinePointer (y), (size_t) f.w * 3); continue; }
        for (int x = 0; x < f.w; ++x)
        {
            const auto c = d.getPixelColour (x, y);
            o[x * 3] = c.getBlue(); o[x * 3 + 1] = c.getGreen(); o[x * 3 + 2] = c.getRed();
        }
    }
    return f;
}

juce::String frameFilter (const Video& v, int w, int h)
{
    juce::String f;
    if (v.cw < 0.999f || v.ch < 0.999f || v.cx > 0.001f || v.cy > 0.001f)
        f << "crop=iw*" << juce::String (v.cw, 4) << ":ih*" << juce::String (v.ch, 4) << ":iw*" << juce::String (v.cx, 4) << ":ih*" << juce::String (v.cy, 4) << ",";
    f << "scale=" << w << ":" << h << ":force_original_aspect_ratio=increase:flags=bicubic,crop=" << w << ":" << h << ",setsar=1,fps=" << fps;
    return f;
}

//============================================================================== Banque
Bank::Bank (Ai& a) : ai (a) {}
juce::File Bank::folder() const { return userFolder().getChildFile ("Banque"); }

void Bank::rebuildIndex()
{
    index.clear();
    for (size_t i = 0; i < shots.size(); ++i) index[shots[i].id] = i;
}
const Shot* Bank::shot (int id) const { const auto i = index.find (id); return i == index.end() ? nullptr : &shots[i->second]; }
Shot* Bank::shot (int id) { const auto i = index.find (id); return i == index.end() ? nullptr : &shots[i->second]; }
const Video* Bank::video (int id) const { for (auto& v : videos) if (v.id == id) return &v; return nullptr; }
Family* Bank::family (int id) { for (auto& f : families) if (f.id == id) return &f; return nullptr; }
const Family* Bank::family (int id) const { for (auto& f : families) if (f.id == id) return &f; return nullptr; }
juce::String Bank::familyName (int id) const { const auto* f = family (id); return f ? f->name : tr ("Sans famille"); }
int Bank::countIn (int fam) const { int n = 0; for (auto& s : shots) n += s.family == fam && usable (s); return n; }
int Bank::countStatus (Status st) const { int n = 0; for (auto& s : shots) n += s.status == st; return n; }
int Bank::missing() const { int n = 0; for (auto& v : videos) n += ! juce::File (v.path).existsAsFile(); return n; }

void Bank::changed (bool alsoSave)
{
    if (alsoSave) save();
    sendChangeMessage();
}

bool Bank::save() const
{
    folder().createDirectory();
    auto* root = new juce::DynamicObject();
    juce::var keep (root);
    juce::Array<juce::var> vs, ss, fs;
    for (auto& v : videos)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", v.id); o->setProperty ("chemin", v.path); o->setProperty ("nom", v.name); o->setProperty ("duree", v.duration); o->setProperty ("images", v.frames); o->setProperty ("photo", v.photo); o->setProperty ("coupes", v.sense);
        juce::Array<juce::var> c { v.cx, v.cy, v.cw, v.ch };
        o->setProperty ("cadre", c);
        vs.add (juce::var (o));
    }
    for (auto& s : shots)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", s.id); o->setProperty ("video", s.video); o->setProperty ("a", s.start); o->setProperty ("n", s.length);
        juce::Array<juce::var> m { s.light, s.motion, s.sharp, s.warmth };
        o->setProperty ("mesures", m); o->setProperty ("famille", s.family); o->setProperty ("surete", s.confidence);
        o->setProperty ("main", s.byHand); o->setProperty ("coeur", s.favourite); o->setProperty ("etat", (int) s.status); o->setProperty ("raison", s.reason);
        if (s.studied)
        {
            juce::Array<juce::var> e { s.faces, s.focusX, s.focusY, s.focusW, s.focusH, s.dirX, s.dirY, s.shake, s.best, s.low, s.high, s.aspect };
            for (auto x : s.mean) e.add (x);
            for (auto x : s.dev) e.add (x);
            o->setProperty ("releves", e);
        }
        if (s.status != Status::retired) o->setProperty ("sens", embeddingToVar (s.meaning));
        ss.add (juce::var (o));
    }
    for (auto& f : families)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", f.id); o->setProperty ("nom", f.name); o->setProperty ("main", f.byHand);
        fs.add (juce::var (o));
    }
    root->setProperty ("format", 1); root->setProperty ("videos", vs); root->setProperty ("plans", ss); root->setProperty ("familles", fs);
    const auto f = folder().getChildFile ("banque.json");
    juce::TemporaryFile t (f);
    return t.getFile().replaceWithText (juce::JSON::toString (keep, true)) && t.overwriteTargetFileWithTemporary();
}

void Bank::load()
{
    videos.clear(); shots.clear(); families.clear(); thumbs.clear(); readers.clear(); edits.clear();
    nextVideo = nextShot = nextFamily = 1;
    juce::var v;
    if (juce::JSON::parse (folder().getChildFile ("banque.json").loadFileAsString(), v).wasOk())
    {
        if (auto* a = v["videos"].getArray())
            for (auto& x : *a)
            {
                Video q;
                q.id = (int) x["id"]; q.path = x["chemin"].toString(); q.name = x["nom"].toString(); q.duration = (double) x["duree"]; q.frames = (int) x["images"]; q.photo = (bool) x["photo"]; q.sense = x.hasProperty ("coupes") ? juce::jlimit (0.0f, 1.0f, (float) (double) x["coupes"]) : .5f;
                if (auto* c = x["cadre"].getArray(); c && c->size() == 4) { q.cx = (float) (double) (*c)[0]; q.cy = (float) (double) (*c)[1]; q.cw = (float) (double) (*c)[2]; q.ch = (float) (double) (*c)[3]; }
                nextVideo = juce::jmax (nextVideo, q.id + 1);
                videos.push_back (q);
            }
        if (auto* a = v["familles"].getArray())
            for (auto& x : *a)
            {
                Family f;
                f.id = (int) x["id"]; f.name = x["nom"].toString(); f.byHand = (bool) x["main"];
                nextFamily = juce::jmax (nextFamily, f.id + 1);
                families.push_back (f);
            }
        if (auto* a = v["plans"].getArray())
            for (auto& x : *a)
            {
                Shot s;
                s.id = (int) x["id"]; s.video = (int) x["video"]; s.start = (int) x["a"]; s.length = (int) x["n"]; s.family = (int) x["famille"]; s.confidence = (float) (double) x["surete"];
                s.byHand = (bool) x["main"]; s.favourite = (bool) x["coeur"]; s.status = (Status) juce::jlimit (0, 3, (int) x["etat"]); s.reason = x["raison"].toString();
                if (auto* m = x["mesures"].getArray(); m && m->size() == 4) { s.light = (float) (double) (*m)[0]; s.motion = (float) (double) (*m)[1]; s.sharp = (float) (double) (*m)[2]; s.warmth = (float) (double) (*m)[3]; }
                if (auto* e = x["releves"].getArray(); e && e->size() == 18)
                {
                    auto f = [&] (int i) { return (float) (double) (*e)[i]; };
                    s.studied = true; s.faces = (bool) (*e)[0]; s.focusX = f (1); s.focusY = f (2); s.focusW = f (3); s.focusH = f (4); s.dirX = f (5); s.dirY = f (6); s.shake = f (7); s.best = (int) (*e)[8]; s.low = f (9); s.high = f (10); s.aspect = juce::jlimit (.1f, 10.0f, f (11));
                    for (int i = 0; i < 3; ++i) { s.mean[i] = f (12 + i); s.dev[i] = f (15 + i); }
                }
                s.meaning = embeddingFromVar (x["sens"]);
                nextShot = juce::jmax (nextShot, s.id + 1);
                if (const auto* q = video (s.video); q != nullptr && s.length > 0) { s.photo = q->photo; shots.push_back (std::move (s)); }
            }
    }
    rebuildIndex();
    sendChangeMessage();
}

//------------------------------------------------------------------------------ images allegees
static constexpr juce::int64 packMagic = 0x31474D4946504B31LL;

juce::Image Bank::picture (int vid, int f) const
{
    auto& r = readers[vid];
    if (r.in == nullptr)
    {
        if (readers.size() > 48) { readers.clear(); return picture (vid, f); }
        const auto file = pack (folder(), vid);
        auto in = std::make_unique<juce::FileInputStream> (file);
        if (! in->openedOk() || in->getTotalLength() < 16) return {};
        in->setPosition (in->getTotalLength() - 16);
        const auto count = in->readInt64();
        if (in->readInt64() != packMagic || count <= 0 || count > 10000000) return {};
        in->setPosition (in->getTotalLength() - 16 - (count + 1) * 8);
        r.at.resize ((size_t) count + 1);
        for (auto& a : r.at) a = in->readInt64();
        r.in = std::move (in);
    }
    const int n = (int) r.at.size() - 1;
    if (n <= 0) return {};
    const auto i = (size_t) juce::jlimit (0, n - 1, f);
    const auto bytes = r.at[i + 1] - r.at[i];
    if (bytes <= 0 || bytes > 8000000) return {};
    juce::MemoryBlock data ((size_t) bytes);
    r.in->setPosition (r.at[i]);
    if (r.in->read (data.getData(), (int) bytes) != (int) bytes) return {};
    juce::MemoryInputStream m (data, false);
    return juce::JPEGImageFormat().decodeImage (m);
}
bool Bank::frame (int vid, int f, Frame& out) const
{
    const auto i = picture (vid, f);
    if (! i.isValid()) return false;
    out = Frame::from (i);
    return true;
}
const std::vector<juce::Point<float>>& Bank::steady (const Shot& s) const
{
    const auto known = paths.find (s.id);
    if (known != paths.end()) return known->second;
    if (paths.size() > 400) paths.clear();
    auto& out = paths[s.id];
    if (s.photo || s.length < 4) return out;
    std::vector<juce::Point<float>> way { {} };
    Frame a, b;
    frame (s.video, s.start, a);
    for (int i = 1; i < s.length; ++i)
    {
        auto d = juce::Point<float>();
        if (frame (s.video, s.start + i, b) && a.w == b.w && a.h == b.h) d = globalMove (a, b);
        way.push_back (way.back() + d);
        std::swap (a, b);
    }
    for (int i = 0; i < (int) way.size(); ++i)
    {   // le chemin voulu : le meme, sans les tremblements
        juce::Point<float> t; float n = 0;
        for (int k = -20; k <= 20; ++k)
        {
            const float w = std::exp (-(float) (k * k) / 160.0f);
            t += way[(size_t) juce::jlimit (0, (int) way.size() - 1, i + k)] * w; n += w;
        }
        const auto d = t / n - way[(size_t) i];
        out.push_back ({ juce::jlimit (-.045f, .045f, d.x), juce::jlimit (-.026f, .026f, d.y) });
    }
    return out;
}
int Bank::study (const std::vector<Shot>& done)
{
    int n = 0;
    for (auto& d : done)
        if (auto* s = shot (d.id); s != nullptr && ! s->studied && s->start == d.start && s->length == d.length)
        {
            s->studied = true; s->faces = d.faces; s->focusX = d.focusX; s->focusY = d.focusY; s->focusW = d.focusW; s->focusH = d.focusH; s->dirX = d.dirX; s->dirY = d.dirY; s->shake = d.shake; s->best = d.best;
            s->aspect = d.aspect; s->low = d.low; s->high = d.high;
            std::copy (std::begin (d.mean), std::end (d.mean), s->mean); std::copy (std::begin (d.dev), std::end (d.dev), s->dev);
            if (! d.meaning.empty()) s->meaning = d.meaning;
            ++n;
        }
    return n;
}
juce::Image Bank::thumb (int id)
{
    const auto t = thumbs.find (id);
    if (t != thumbs.end()) return t->second;
    const auto* s = shot (id);
    if (s == nullptr) return {};
    auto i = picture (s->video, s->middle());
    if (i.isValid())
    {
        const float k = juce::jmax (240.0f / (float) i.getWidth(), 135.0f / (float) i.getHeight());      // garde les proportions des photos
        i = i.rescaled (juce::jmax (1, juce::roundToInt ((float) i.getWidth() * k)), juce::jmax (1, juce::roundToInt ((float) i.getHeight() * k)));
    }
    if (thumbs.size() > 1500) thumbs.clear();
    return thumbs[id] = i;
}

//------------------------------------------------------------------------------ gestes
void Bank::add (ImportResult&& r)
{
    std::vector<ImportResult> v;
    v.push_back (std::move (r));
    addMany (std::move (v));
}
void Bank::addMany (std::vector<ImportResult>&& all)
{
  for (auto& r : all)
  {
    videos.push_back (r.video);
    for (auto& s : r.shots)
    {
        s.id = nextShot++;
        s.video = r.video.id;
        for (auto& o : shots)     // la meme scene deja presente dans une autre video
            if (s.status == Status::ok && o.video != s.video && ! s.meaning.empty() && usable (o) && dot (s.meaning, o.meaning) > 0.985f
                && std::abs (s.light - o.light) < 0.04f && std::abs (s.motion - o.motion) < 0.08f)
            {
                s.status = Status::rejected;
                s.reason = "doublon";
                break;
            }
        shots.push_back (std::move (s));
    }
  }
    rebuildIndex();
    sortIntoFamilies (false);
    changed();
}
void Bank::dropImages (const juce::File& bank, int video)
{
    pack (bank, video).deleteFile();
    traceFile (bank, video).deleteFile();
    traceFile (bank, video).withFileExtension ("pfc").deleteFile();
}
std::vector<int> Bank::adopt (const std::vector<Arrival>& all, const juce::File& images)
{
    std::vector<int> ids;
    for (auto& a : all)
    {
        int here = -1;
        for (auto& v : videos) if (juce::File (v.path) == juce::File (a.video.path)) here = v.id;      // deja ouvert ici
        if (here >= 0) { int id = -1; for (auto& s : shots) if (s.video == here && s.status != Status::retired) { id = s.id; break; } ids.push_back (id); continue; }
        auto v = a.video;
        auto s = a.shot;
        v.id = nextVideo++;
        const auto file = pack (folder(), v.id);
        file.getParentDirectory().createDirectory();
        if (! pack (images.getParentDirectory(), a.video.id).copyFileTo (file)) { ids.push_back (-1); continue; }
        s.id = nextShot++; s.video = v.id; s.family = -1;
        if (a.family.isNotEmpty())
        {
            for (auto& f : families) if (f.name == a.family) s.family = f.id;
            if (s.family < 0) { Family f; f.id = s.family = nextFamily++; f.name = a.family; families.push_back (f); }
        }
        videos.push_back (v); shots.push_back (s);
        ids.push_back (s.id);
    }
    rebuildIndex();
    changed();
    return ids;
}

void Bank::removeVideo (int id)
{
    readers.erase (id);
    dropImages (folder(), id);
    edits.clear();
    shots.erase (std::remove_if (shots.begin(), shots.end(), [id] (auto& s) { return s.video == id; }), shots.end());
    videos.erase (std::remove_if (videos.begin(), videos.end(), [id] (auto& v) { return v.id == id; }), videos.end());
    thumbs.clear();
    rebuildIndex();
    changed();
}
int Bank::createFamily (const juce::String& name)
{
    Family f;
    f.id = nextFamily++;
    f.name = name;
    f.byHand = true;
    families.push_back (f);
    changed();
    return f.id;
}
void Bank::renameFamily (int id, const juce::String& name)
{
    if (auto* f = family (id); f && name.trim().isNotEmpty()) { f->name = name.trim(); f->byHand = true; changed(); }
}
void Bank::mergeFamily (int from, int into)
{
    if (from == into || family (into) == nullptr) return;
    for (auto& s : shots) if (s.family == from) { s.family = into; s.byHand = true; }
    families.erase (std::remove_if (families.begin(), families.end(), [from] (auto& f) { return f.id == from; }), families.end());
    if (auto* f = family (into)) f->byHand = true;
    changed();
}
void Bank::moveShot (int id, int fam)
{
    if (auto* s = shot (id)) { s->family = fam; s->byHand = true; s->status = Status::ok; s->confidence = 1; s->reason.clear(); changed(); }
}
void Bank::setStatus (int id, Status st, const juce::String& reason)
{
    if (auto* s = shot (id)) { s->status = st; s->reason = reason; if (st != Status::verify) s->byHand = s->byHand || st == Status::ok; changed(); }
}
int Bank::relink (const juce::File& where)
{
    std::map<juce::String, juce::File> found;
    for (const auto& e : juce::RangedDirectoryIterator (where, true, "*", juce::File::findFiles)) found[e.getFile().getFileName().toLowerCase()] = e.getFile();
    int n = 0;
    for (auto& v : videos)
        if (! juce::File (v.path).existsAsFile())
        {
            const auto it = found.find (v.path.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false).toLowerCase());
            if (it != found.end()) { v.path = it->second.getFullPathName(); ++n; }
        }
    if (n > 0) changed();
    return n;
}

//------------------------------------------------------------------------------ scenes
std::vector<int> Bank::scenes (int vid) const
{
    std::vector<const Shot*> v;
    for (auto& s : shots) if (s.video == vid && s.status != Status::retired) v.push_back (&s);
    std::sort (v.begin(), v.end(), [] (auto* a, auto* b) { return a->start < b->start; });
    std::vector<int> ids;
    for (auto* s : v) ids.push_back (s->id);
    return ids;
}
std::vector<int> Bank::replaceScenes (int vid, const std::vector<int>& gone, std::vector<Shot> born, bool keepTrack)
{
    Edit e;
    std::vector<Shot> old;
    for (int id : gone)
        if (auto* s = shot (id); s && s->video == vid && s->status != Status::retired) { old.push_back (*s); e.before.push_back ({ id, s->status, s->reason }); }
    for (auto& b : born)
    {   // la nouvelle scene herite de ce que tu avais decide pour l'ancienne qu'elle recouvre le plus
        const Shot* from = nullptr;
        int most = 0;
        for (auto& o : old) { const int c = juce::jmin (o.start + o.length, b.start + b.length) - juce::jmax (o.start, b.start); if (c > most) { most = c; from = &o; } }
        b.video = vid;
        b.id = nextShot++;
        if (from && most * 2 > b.length)
        {
            b.favourite = b.favourite || from->favourite;
            if (from->byHand) { b.byHand = true; b.family = from->family; b.confidence = from->confidence; }
            if (from->status == Status::rejected && (from->reason == tr ("écarté par toi") || from->reason == "doublon")) { b.status = Status::rejected; b.reason = from->reason; }
            else if (from->byHand && from->status == Status::ok) { b.status = Status::ok; b.reason.clear(); }
        }
        e.born.push_back (b.id);
    }
    for (int id : gone) if (auto* s = shot (id)) s->status = Status::retired;
    for (auto& b : born) shots.push_back (std::move (b));
    const auto ids = e.born;
    if (keepTrack) remember (std::move (e));
    rebuildIndex();
    sortIntoFamilies (false);
    changed();
    return ids;
}
std::vector<int> Bank::cutScene (int id, int f)
{
    const auto* s = shot (id);
    if (s == nullptr || s->photo || s->status == Status::retired || f < s->start + shortestScene || f > s->start + s->length - shortestScene) return {};
    auto a = *s, b = *s;
    a.studied = b.studied = false;
    a.length = f - s->start; b.start = f; b.length = s->start + s->length - f;
    return replaceScenes (s->video, { id }, { a, b });
}
std::vector<int> Bank::joinScenes (const std::vector<int>& ids)
{
    std::vector<Shot> v;
    for (int id : ids) if (const auto* s = shot (id); s && ! s->photo && s->status != Status::retired) v.push_back (*s);
    if (v.size() < 2) return {};
    std::sort (v.begin(), v.end(), [] (auto& a, auto& b) { return a.start < b.start; });
    const int vid = v.front().video, a = v.front().start, b = v.back().start + v.back().length;
    std::vector<int> gone;
    for (int id : scenes (vid)) if (const auto* s = shot (id); s->start >= a && s->start < b) gone.push_back (id);      // tout ce qui est entre les deux
    auto j = *std::max_element (v.begin(), v.end(), [] (auto& x, auto& y) { return x.length < y.length; });
    if (j.status == Status::rejected) for (auto& x : v) if (x.status != Status::rejected) { j = x; break; }
    j.start = a; j.length = b - a; j.studied = false;
    return replaceScenes (vid, gone, { j });
}
std::vector<int> Bank::moveCut (int left, int right, int f)
{
    const auto *l = shot (left), *r = shot (right);
    if (l == nullptr || r == nullptr || l->video != r->video || f < l->start + shortestScene || f > r->start + r->length - shortestScene) return {};
    auto a = *l, b = *r;
    a.studied = b.studied = false;
    a.length = f - a.start; b.length = b.start + b.length - f; b.start = f;
    return replaceScenes (a.video, { left, right }, { a, b });
}
void Bank::rejectScenes (const std::vector<int>& ids, bool reject)
{
    Edit e;
    for (int id : ids)
        if (auto* s = shot (id); s && s->status != Status::retired)
        {
            e.before.push_back ({ id, s->status, s->reason });
            s->status = reject ? Status::rejected : Status::ok;
            s->reason = reject ? tr ("écarté par toi") : juce::String();
        }
    if (e.before.empty()) return;
    remember (std::move (e));
    sortIntoFamilies (false);
    changed();
}
bool Bank::undoScenes()
{
    if (edits.empty()) return false;
    const auto e = std::move (edits.back());
    edits.pop_back();
    for (int id : e.born) if (auto* s = shot (id)) s->status = Status::retired;
    for (auto& [id, st, why] : e.before) if (auto* s = shot (id)) { s->status = st; s->reason = why; }
    changed();
    return true;
}

//------------------------------------------------------------------------------ familles
struct Word { const char* name; const char* phrase; bool reject; };
static const Word vocabulary[] {
    { "Usine", "une usine, des cheminées industrielles", false }, { "Machines", "une machine industrielle en mouvement", false }, { "Engrenages", "des engrenages en métal", false },
    { "Robots", "un robot", false }, { "Chantier", "un chantier avec des grues", false }, { "Ruines", "un bâtiment abandonné en ruine", false }, { "Tuyaux", "des tuyaux et des câbles", false },
    { "Soudure", "des étincelles de soudure", false }, { "Métal", "une surface de métal rouillé", false }, { "Béton", "un mur en béton", false },
    { "Visages", "un visage en gros plan", false }, { "Yeux", "un œil en très gros plan", false }, { "Bouches", "une bouche qui parle ou qui crie", false }, { "Mains", "des mains", false },
    { "Silhouettes", "une silhouette humaine dans l'ombre", false }, { "Corps", "un corps humain", false }, { "Masques", "une personne avec un masque", false }, { "Danse", "une personne qui danse", false },
    { "Foule", "une foule de gens", false }, { "Concert", "un concert avec des lumières", false }, { "Femmes", "une femme", false }, { "Hommes", "un homme", false }, { "Enfants", "des enfants", false },
    { "Soldats", "des soldats", false }, { "Sport", "des sportifs", false }, { "Marche", "des gens qui marchent dans la rue", false },
    { "Ville", "une ville avec des immeubles", false }, { "Ville la nuit", "une ville la nuit avec des néons", false }, { "Rues", "une rue", false }, { "Architecture", "l'architecture d'un bâtiment", false },
    { "Couloirs", "un couloir vide", false }, { "Escaliers", "un escalier", false }, { "Tunnels", "un tunnel", false }, { "Intérieurs", "l'intérieur d'une maison", false }, { "Fenêtres", "une fenêtre", false }, { "Églises", "une église ou une cathédrale", false },
    { "Voitures", "des voitures sur la route", false }, { "Trains", "un train ou un métro", false }, { "Avions", "un avion", false }, { "Bateaux", "un bateau", false }, { "Routes", "une route vue depuis une voiture", false },
    { "Eau", "de l'eau en mouvement", false }, { "Mer", "la mer avec des vagues", false }, { "Pluie", "la pluie", false }, { "Sous l'eau", "une scène sous l'eau", false }, { "Neige", "un paysage de neige", false },
    { "Feu", "du feu et des flammes", false }, { "Fumée", "de la fumée", false }, { "Explosions", "une explosion", false }, { "Orage", "des éclairs d'orage", false }, { "Nuages", "un ciel avec des nuages", false },
    { "Forêt", "une forêt avec des arbres", false }, { "Fleurs", "des fleurs", false }, { "Plantes", "des plantes et des feuilles", false }, { "Montagnes", "des montagnes", false }, { "Désert", "un désert de sable", false }, { "Paysages", "un paysage de campagne", false }, { "Coucher de soleil", "un coucher de soleil", false },
    { "Animaux", "un animal sauvage", false }, { "Oiseaux", "des oiseaux qui volent", false }, { "Insectes", "un insecte en gros plan", false }, { "Chats", "un chat", false }, { "Chiens", "un chien", false }, { "Poissons", "des poissons", false },
    { "Espace", "l'espace et les étoiles", false }, { "Planètes", "une planète vue de l'espace", false }, { "Lune", "la lune", false }, { "Vue du ciel", "une vue aérienne filmée par un drone", false },
    { "Écrans", "un écran d'ordinateur ou de télévision", false }, { "Code", "des lignes de code informatique", false }, { "Circuits", "un circuit électronique", false }, { "Laboratoire", "un laboratoire scientifique", false }, { "Microscope", "des cellules vues au microscope", false }, { "Médical", "un hôpital, une opération", false },
    { "Instruments", "un instrument de musique", false }, { "Synthétiseurs", "un synthétiseur avec des boutons", false }, { "Objets", "un objet posé sur une table", false }, { "Horloges", "une horloge", false }, { "Livres", "un livre", false }, { "Nourriture", "de la nourriture", false }, { "Armes", "une arme", false },
    { "Lumières", "des lumières floues dans la nuit", false }, { "Néons", "des tubes de néon", false }, { "Lasers", "des rayons laser", false }, { "Ombres", "des ombres sur un mur", false }, { "Formes abstraites", "des formes abstraites en mouvement", false }, { "Géométrie", "des formes géométriques", false }, { "Encre", "de l'encre qui se mélange dans l'eau", false }, { "Particules", "des particules de poussière lumineuses", false }, { "Textures", "une texture de matière en gros plan", false }, { "Parasites", "des parasites de télévision, image brouillée", false },
    { "Dessin animé", "un dessin animé", false }, { "Images de synthèse", "des images de synthèse en 3D", false }, { "Noir et blanc ancien", "un vieux film en noir et blanc", false }, { "Statues", "une statue", false }, { "Peinture", "un tableau peint", false }, { "Crânes", "un crâne", false }, { "Sang", "du sang", false },
    { "texte", "un écran avec seulement du texte écrit", true }, { "générique", "le générique d'un film avec des noms", true }, { "logo", "un logo sur un fond uni", true }
};

void prepareAi (Ai& ai)
{
    static juce::CriticalSection once;
    const juce::ScopedLock sl (once);
    if (! ai.seesFaces() || ! ai.cuts()) ai.loadEyes (modelFolder());
    if (! ai.ready() && ! ai.load (modelFolder())) return;
    for (auto& w : vocabulary) ai.text (tr (w.phrase));   // garde en memoire : le rangement devient instantane
}

void Bank::sortByLook (std::vector<Shot*>& todo)
{   // sans IA : on range au moins par lumiere et par mouvement
    static const char* names[] { "Sombres et calmes", "Sombres et agités", "Clairs et calmes", "Clairs et agités" };
    for (auto* s : todo)
    {
        const auto name = s->photo ? juce::String (s->light > 0.38f ? "Photos claires" : "Photos sombres") : tr (names[(s->light > 0.38f ? 2 : 0) + (s->motion > 0.35f ? 1 : 0)]);
        int id = -1;
        for (auto& f : families) if (f.name == name) id = f.id;
        if (id < 0) { Family f; f.id = id = nextFamily++; f.name = name; families.push_back (f); }
        s->family = id;
        s->confidence = 0.5f;
    }
}

void Bank::sortIntoFamilies (bool everything)
{
    if (everything)
    {   // les familles renommees ou creees a la main, et les plans deplaces a la main, ne bougent pas
        std::set<int> automatic;
        for (auto& f : families) if (! f.byHand) automatic.insert (f.id);
        for (auto& s : shots)
        {
            if (automatic.count (s.family) && ! s.byHand) s.family = -1;
            if (automatic.count (s.family)) automatic.erase (s.family);
        }
        families.erase (std::remove_if (families.begin(), families.end(), [&] (auto& f) { return automatic.count (f.id) > 0; }), families.end());
    }
    std::vector<Shot*> todo, look;
    for (auto& s : shots)
        if (s.family < 0 && ! s.byHand && usable (s)) (s.meaning.empty() || ! ai.ready() ? look : todo).push_back (&s);
    if (! look.empty()) sortByLook (look);
    if (todo.empty()) return;

    struct Label { juce::String name; Embedding e; int family = -1; bool reject = false; float bias = 0; int count = 0; bool kept = false; };
    std::vector<Label> labels;
    for (auto& f : families)
    {
        Label l;
        l.name = f.name; l.family = f.id; l.kept = true;
        l.e = ai.text (f.name);
        for (auto& w : vocabulary) if (tr (w.name) == f.name) l.e = ai.text (tr (w.phrase));
        labels.push_back (l);
    }
    for (auto& w : vocabulary)
    {
        const auto name = tr (w.name);
        if (std::any_of (labels.begin(), labels.end(), [&] (auto& l) { return l.name == name; })) continue;
        Label l;
        l.name = name; l.e = ai.text (tr (w.phrase)); l.reject = w.reject; l.kept = w.reject;
        labels.push_back (l);
    }
    // Certains mots "ressemblent a tout" : on retire cette tendance, d'autant plus que la banque est grande
    std::vector<const Shot*> all;
    for (auto& s : shots) if (! s.meaning.empty() && s.status != Status::retired) all.push_back (&s);
    const float trust = (float) all.size() / ((float) all.size() + 60.0f);
    for (auto& l : labels)
    {
        double m = 0;
        for (auto* s : all) m += dot (s->meaning, l.e);
        l.bias = trust * (float) (m / juce::jmax ((size_t) 1, all.size()));
    }
    auto best = [&] (const Shot& s, bool keptOnly, float* sure, bool allowReject = true)
    {
        int b = -1;
        float top = -9, sum = 0;
        std::vector<float> v (labels.size(), -9.0f);
        for (size_t i = 0; i < labels.size(); ++i)
        {
            if ((keptOnly && ! labels[i].kept) || (! allowReject && labels[i].reject)) continue;
            v[i] = dot (s.meaning, labels[i].e) - labels[i].bias;
            if (v[i] > top) { top = v[i]; b = (int) i; }
        }
        for (auto x : v) if (x > -8) sum += std::exp ((x - top) * 60.0f);
        if (sure) *sure = 1.0f / juce::jmax (1.0f, sum);
        return b;
    };
    for (auto* s : todo) { const int b = best (*s, false, nullptr); if (b >= 0) ++labels[(size_t) b].count; }
    std::vector<size_t> order;
    for (size_t i = 0; i < labels.size(); ++i) if (! labels[i].kept && labels[i].count > 0) order.push_back (i);
    std::stable_sort (order.begin(), order.end(), [&] (size_t a, size_t b) { return labels[a].count > labels[b].count; });
    const int room = juce::jlimit (3, 24, 3 + (int) std::sqrt ((float) all.size()));
    int have = (int) families.size();
    const int enough = juce::jmax (1, (int) (all.size() / 90));
    for (auto i : order)
        if (have < room && (labels[i].count >= enough || have < 3)) { labels[i].kept = true; ++have; }

    for (auto* s : todo)
    {
        float sure = 0;
        const int b = best (*s, true, &sure);
        if (b < 0) continue;
        auto& l = labels[(size_t) b];
        s->confidence = sure;
        if (l.reject)
        {
            if (sure > 0.45f) { s->status = Status::rejected; s->reason = l.name; continue; }
            s->status = Status::verify;
            s->reason = tr ("peut-être un écran de texte");
            int c = best (*s, true, nullptr, false);            // sa famille, s'il est garde quand meme
            if (c < 0) c = best (*s, false, nullptr, false);
            if (c < 0) continue;
            labels[(size_t) c].kept = true;
            if (labels[(size_t) c].family < 0) { Family f; f.id = nextFamily++; f.name = labels[(size_t) c].name; families.push_back (f); labels[(size_t) c].family = f.id; }
            s->family = labels[(size_t) c].family;
            continue;
        }
        if (l.family < 0) { Family f; f.id = nextFamily++; f.name = l.name; families.push_back (f); l.family = f.id; }
        s->family = l.family;
        if (sure < 0.22f && s->status == Status::ok) { s->status = Status::verify; s->reason = tr ("l'IA hésite"); }
    }
}

std::vector<Bank::Hit> Bank::search (const juce::String& phrase, int fam, int maximum) const
{
    std::vector<Hit> hits;
    const auto p = phrase.trim();
    const auto e = p.isEmpty() ? Embedding() : ai.text (p);
    const auto low = p.toLowerCase();
    for (auto& s : shots)
    {
        if (! usable (s) || (fam >= 0 && s.family != fam)) continue;
        float score = 0;
        if (p.isNotEmpty())
        {
            const auto name = familyName (s.family).toLowerCase();
            const bool named = name.length() > 2 && (low.contains (name.trimCharactersAtEnd ("s")) || name.contains (low));
            const auto* v = video (s.video);
            const bool file = low.length() > 2 && v && v->name.toLowerCase().contains (low);
            if (! e.empty() && ! s.meaning.empty()) score = dot (e, s.meaning);
            else if (! named && ! file) continue;
            score += named ? 0.04f : 0.0f;
            score += file ? 0.03f : 0.0f;
        }
        hits.push_back ({ s.id, score });
    }
    if (p.isNotEmpty()) std::stable_sort (hits.begin(), hits.end(), [] (auto& a, auto& b) { return a.score > b.score; });
    if ((int) hits.size() > maximum) hits.resize ((size_t) maximum);
    return hits;
}

//============================================================================== Import
bool Importer::isVideo (const juce::File& f)
{
    return f.hasFileExtension ("mp4;mov;mkv;webm;avi;m4v;wmv;flv;mpg;mpeg;mts;m2ts;ts;ogv;3gp;gif;vob");
}

bool Importer::isPhoto (const juce::File& f) { return f.hasFileExtension ("jpg;jpeg;jpe;jfif;png;webp;bmp;tif;tiff;tga;avif"); }

static juce::StringArray base() { return { ffmpegFile().getFullPathName(), "-hide_banner", "-nostdin" }; }

ImportResult Importer::read (const juce::File& file, int id, const juce::File& bankFolder, Ai& ai, const std::function<bool (float)>& progress, float sense)
{
    ImportResult r;
    auto& v = r.video;
    v.id = id; v.path = file.getFullPathName(); v.name = file.getFileNameWithoutExtension(); v.sense = sense;

    // 1. Que contient ce fichier ?
    auto a = base();
    a.addArray ({ "-i", v.path });
    int code = 0;
    const auto info = Proc::runForText (a, true, &code);
    if (code == -1) { r.error = tr ("FFmpeg est introuvable (dossier Outils)"); return r; }
    const auto d = info.fromFirstOccurrenceOf ("Duration: ", false, false).upToFirstOccurrenceOf (",", false, false);
    v.duration = d.substring (0, 2).getIntValue() * 3600 + d.substring (3, 5).getIntValue() * 60 + d.substring (6).getDoubleValue();
    if (! info.contains ("Video:") || v.duration <= 0.2) { r.error = tr ("pas de vidéo lisible"); return r; }

    // 2. Bandes noires : on regarde quelques images reparties dans la video
    {
        constexpr int n = 128;
        std::vector<int> cols (n, 0), rows (n, 0);
        int seen = 0;
        for (int k = 0; k < 8; ++k)
        {
            auto b = base();
            b.addArray ({ "-loglevel", "error", "-ss", juce::String (v.duration * (k + 0.5) / 8.0, 3), "-i", v.path, "-frames:v", "1", "-vf", "scale=128:128:flags=area", "-f", "rawvideo", "-pix_fmt", "gray", "-" });
            Proc p;
            std::vector<juce::uint8> g (n * n);
            if (! p.start (b, Proc::read) || ! p.readFully (g.data(), g.size())) continue;
            p.wait();
            double mean = 0;
            for (auto x : g) mean += x;
            if (mean / (n * n) < 18) continue;       // image presque noire : elle n'apprend rien
            ++seen;
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x)
                    if (g[(size_t) (y * n + x)] > 26) { ++cols[(size_t) x]; ++rows[(size_t) y]; }
        }
        if (seen >= 2)
        {
            const int need = seen * 3;
            int x0 = 0, x1 = n, y0 = 0, y1 = n;
            while (x0 < n / 2 && cols[(size_t) x0] < need) ++x0;
            while (x1 > n / 2 && cols[(size_t) x1 - 1] < need) --x1;
            while (y0 < n / 2 && rows[(size_t) y0] < need) ++y0;
            while (y1 > n / 2 && rows[(size_t) y1 - 1] < need) --y1;
            auto edge = [] (int e, bool cut) { return cut ? e + 1 : 0; };
            const int l = edge (x0, x0 > 1), rr = edge (n - x1, x1 < n - 1), t = edge (y0, y0 > 1), bb = edge (n - y1, y1 < n - 1);
            if (l + rr < n * 7 / 10 && t + bb < n * 7 / 10)
            {
                v.cx = l / (float) n; v.cw = 1 - (l + rr) / (float) n;
                v.cy = t / (float) n; v.ch = 1 - (t + bb) / (float) n;
            }
        }
    }

    // 3. Lecture complete en image allegee : mesures + fichier d'images
    const auto packFile = Bank::pack (bankFolder, id);
    packFile.getParentDirectory().createDirectory();
    Traces ms;
    bool stopped = false;
    const auto byCard = Card::get().reading (Card::tRead);
    for (const auto& extra : byCard.isEmpty() ? std::vector<juce::StringArray> { {} } : std::vector<juce::StringArray> { byCard, {} })
    {
        auto b = base();
        b.addArray ({ "-loglevel", "error" });
        b.addArray (extra);
        b.addArray ({ "-i", v.path, "-an", "-sn", "-vf", frameFilter (v, proxyW, proxyH), "-f", "rawvideo", "-pix_fmt", "bgr24", "-" });
        Proc p;
        if (! p.start (b, Proc::read)) { r.error = tr ("lecture impossible"); return r; }
        packFile.deleteFile();
        std::vector<juce::int64> at { 0 };
        ms.clear();
        CutEye eye (ai);
        Frame f;
        f.size (proxyW, proxyH);
        std::vector<float> last;
        juce::Image image;
        juce::JPEGImageFormat jpeg;
        jpeg.setQuality (0.62f);
        {
            juce::FileOutputStream out (packFile, 1 << 20);
            if (! out.openedOk()) { r.error = tr ("écriture impossible dans la banque"); return r; }
            while (p.readFully (f.px.data(), f.px.size()))
            {
                f.toImage (image);
                jpeg.writeImageToStream (image, out);
                at.push_back (out.getPosition());
                ms.push_back (traceOf (f, last));
                if (eye.active()) eye.push (f);
                if (progress && (ms.size() % 25) == 0 && ! progress ((float) juce::jmin (0.9, ms.size() / (v.duration * fps) * 0.9))) { stopped = true; break; }
            }
            for (auto x : at) out.writeInt64 (x);
            out.writeInt64 ((juce::int64) ms.size());
            out.writeInt64 (packMagic);
        }
        if (stopped) p.kill(); else p.wait();
        if (stopped) break;
        eye.finish (ms);
        // la carte a pu s'arreter en route sur un format qu'elle ne connait pas : le processeur relit tout
        if (extra.isEmpty() || (double) ms.size() > v.duration * fps * 0.9) break;
    }
    v.frames = (int) ms.size();
    if (stopped || v.frames < 6)
    {
        packFile.deleteFile();
        r.error = stopped ? tr ("arrêté") : tr ("aucune image lisible");
        return r;
    }

    saveTraces (traceFile (bankFolder, id), ms);

    // 4. Les scenes, puis ce que l'IA voit dans chacune
    for (auto& q : findScenes (ms, sense))
    {
        Shot s;
        s.start = q.start; s.length = q.length;
        measureShot (ms, s);
        r.shots.push_back (std::move (s));
    }
    Pack pack (packFile);
    for (size_t i = 0; i < r.shots.size(); ++i)
    {
        if (r.shots[i].status != Status::rejected) lookAt (pack, ai, r.shots[i]);
        if (progress && ! progress (0.9f + 0.1f * (float) (i + 1) / (float) r.shots.size())) { Bank::dropImages (bankFolder, id); r.error = tr ("arrêté"); return r; }
    }
    if (r.shots.empty()) { Bank::dropImages (bankFolder, id); r.error = "aucun plan utilisable"; }
    return r;
}

//============================================================================== Photos
// Sens de la photo, note par l'appareil dans le fichier JPEG (1 = droite, 3, 6, 8 = tournee)
static int jpegTurn (const juce::File& f)
{
    juce::FileInputStream in (f);
    if (! in.openedOk() || (juce::uint16) in.readShortBigEndian() != 0xffd8) return 1;
    for (int guard = 0; guard < 40 && ! in.isExhausted(); ++guard)
    {
        const auto mark = (juce::uint16) in.readShortBigEndian();
        const int size = (juce::uint16) in.readShortBigEndian();
        if ((mark >> 8) != 0xff || mark == 0xffda || size < 2) return 1;
        const auto next = in.getPosition() + size - 2;
        if (mark == 0xffe1 && size > 20)
        {
            juce::MemoryBlock m;
            in.readIntoMemoryBlock (m, size - 2);
            const auto* d = static_cast<const juce::uint8*> (m.getData());
            const int n = (int) m.getSize();
            if (n > 14 && std::memcmp (d, "Exif\0\0", 6) == 0)
            {
                const auto* t = d + 6;
                const int z = n - 6;
                const bool little = t[0] == 'I';
                auto u16 = [&] (int i) { return i + 2 > z ? 0 : (little ? t[i] | t[i + 1] << 8 : t[i] << 8 | t[i + 1]); };
                auto u32 = [&] (int i) { return little ? u16 (i) | u16 (i + 2) << 16 : u16 (i) << 16 | u16 (i + 2); };
                const int ifd = u32 (4);
                if (ifd > 0 && ifd < z)
                    for (int k = 0, c = juce::jmin (200, u16 (ifd)); k < c; ++k)
                        if (u16 (ifd + 2 + k * 12) == 0x0112) return juce::jlimit (1, 8, u16 (ifd + 2 + k * 12 + 8));
            }
        }
        in.setPosition (next);
    }
    return 1;
}

bool readPhoto (const juce::File& file, int w, int h, Frame& out, juce::String& error)
{
    juce::StringArray f;
    auto a = base();
    a.addArray ({ "-loglevel", "error" });
    if (file.hasFileExtension ("jpg;jpeg;jpe;jfif"))
    {   // on redresse nous-memes : le resultat ne depend pas de la version de FFmpeg
        a.add ("-noautorotate");
        static const char* turn[] { "", "", "hflip", "hflip,vflip", "vflip", "transpose=0", "transpose=1", "transpose=3", "transpose=2" };
        const auto t = juce::String (turn[jpegTurn (file)]);
        if (t.isNotEmpty()) f.add (t);
    }
    else if (file.hasFileExtension ("png;webp;tif;tiff;tga;gif;avif")) f.add ("format=gbrap,premultiply=inplace=1");   // le transparent devient noir
    // un panorama tres long est borne, puis l'image couvre l'ecran avec un peu de marge pour les mouvements
    f.add ("crop=min(iw\\,ih*3.4):min(ih\\,iw*2.4)");
    f.add ("scale=" + juce::String (w * 13 / 10) + ":" + juce::String (h * 13 / 10) + ":force_original_aspect_ratio=increase:flags=bicubic+accurate_rnd");
    f.add ("setsar=1,format=rgb24");
    a.addArray ({ "-i", file.getFullPathName(), "-frames:v", "1", "-vf", f.joinIntoString (","), "-f", "image2pipe", "-c:v", "ppm", "-" });
    Proc p;
    if (! p.start (a, Proc::read)) { error = tr ("FFmpeg est introuvable (dossier Outils)"); return false; }
    int v[3] {}, k = 0;
    char c[2];
    bool head = p.readFully (c, 2) && c[0] == 'P' && c[1] == '6';
    bool digit = false;
    while (head && k < 3)
    {
        char q = 0;
        if (! p.readFully (&q, 1)) { head = false; break; }
        if (q >= '0' && q <= '9') { v[k] = v[k] * 10 + q - '0'; digit = true; }
        else if (digit) { ++k; digit = false; }
    }
    if (! head || v[0] < 2 || v[1] < 2 || v[0] > 20000 || v[1] > 20000) { error = tr ("photo illisible"); return false; }
    out.size (v[0], v[1]);
    if (! p.readFully (out.px.data(), out.px.size())) { error = tr ("photo incomplète"); return false; }
    p.wait();
    for (size_t i = 0; i < out.px.size(); i += 3) std::swap (out.px[i], out.px[i + 2]);
    return true;
}

Frame resized (const Frame& s, juce::Rectangle<int> part, int w, int h)
{
    Frame o;
    o.size (w, h);
    part = part.getIntersection ({ 0, 0, s.w, s.h });
    if (part.isEmpty()) { o.black(); return o; }
    const float kx = (float) part.getWidth() / (float) w, ky = (float) part.getHeight() / (float) h;
    for (int y = 0; y < h; ++y)
    {
        auto* d = o.row (y);
        if (kx <= 1.0f || ky <= 1.0f)
        {   // agrandir : interpolation
            const float fy = juce::jlimit (0.0f, (float) part.getHeight() - 1.0f, (y + .5f) * ky - .5f);
            const int y0 = (int) fy, y1 = juce::jmin (part.getHeight() - 1, y0 + 1);
            const auto *a = s.row (part.getY() + y0), *b = s.row (part.getY() + y1);
            for (int x = 0; x < w; ++x)
            {
                const float fx = juce::jlimit (0.0f, (float) part.getWidth() - 1.0f, (x + .5f) * kx - .5f);
                const int x0 = (int) fx, x1 = juce::jmin (part.getWidth() - 1, x0 + 1);
                const float u = fx - x0, v = fy - y0;
                for (int c = 0; c < 3; ++c)
                {
                    const float p = a[(part.getX() + x0) * 3 + c] * (1 - u) + a[(part.getX() + x1) * 3 + c] * u, q = b[(part.getX() + x0) * 3 + c] * (1 - u) + b[(part.getX() + x1) * 3 + c] * u;
                    d[x * 3 + c] = (juce::uint8) (p * (1 - v) + q * v + .5f);
                }
            }
            continue;
        }
        const int y0 = (int) (y * ky), y1 = juce::jmax (y0 + 1, (int) ((y + 1) * ky));
        for (int x = 0; x < w; ++x)
        {
            const int x0 = (int) (x * kx), x1 = juce::jmax (x0 + 1, (int) ((x + 1) * kx));
            int t[3] {}, n = 0;
            for (int yy = y0; yy < juce::jmin (y1, part.getHeight()); ++yy)
            {
                const auto* q = s.row (part.getY() + yy) + (part.getX() + x0) * 3;
                for (int xx = x0; xx < juce::jmin (x1, part.getWidth()); ++xx, q += 3, ++n) { t[0] += q[0]; t[1] += q[1]; t[2] += q[2]; }
            }
            for (int c = 0; c < 3; ++c) d[x * 3 + c] = (juce::uint8) (t[c] / juce::jmax (1, n));
        }
    }
    return o;
}

void photoCanvas (Frame& f, int w, int h, bool whole)
{
    if (! whole || f.w <= 0 || (float) f.w / (float) f.h >= 1.25f) return;
    const int W = w * 13 / 10, H = h * 13 / 10;
    // fond : la meme photo, tres floue et assombrie
    const int part = juce::jmin (f.h, f.w * H / W);
    auto tiny = resized (f, { 0, (f.h - part) / 2, f.w, part }, 32, 18);
    for (int turn = 0; turn < 3; ++turn)
    {
        const auto s = tiny;
        for (int y = 0; y < 18; ++y)
            for (int x = 0; x < 32; ++x)
                for (int c = 0; c < 3; ++c)
                {
                    int t = 0;
                    for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) t += s.row (juce::jlimit (0, 17, y + j))[juce::jlimit (0, 31, x + i) * 3 + c];
                    tiny.row (y)[x * 3 + c] = (juce::uint8) (t / 9);
                }
    }
    auto canvas = resized (tiny, { 0, 0, 32, 18 }, W, H);
    for (auto& v : canvas.px) v = (juce::uint8) (v * 115 / 256);
    const int iw = juce::jmin (W, H * f.w / f.h), left = (W - iw) / 2;
    const auto front = resized (f, { 0, 0, f.w, f.h }, iw, H);
    for (int y = 0; y < H; ++y) std::memcpy (canvas.row (y) + left * 3, front.row (y), (size_t) iw * 3);
    f = std::move (canvas);
}

ImportResult Importer::readStill (const juce::File& file, int id, const juce::File& bankFolder, Ai& ai)
{
    ImportResult r;
    auto& v = r.video;
    v.id = id; v.path = file.getFullPathName(); v.name = file.getFileNameWithoutExtension(); v.photo = true; v.frames = 1;
    Frame f;
    if (! readPhoto (file, proxyW, proxyH, f, r.error)) return r;
    const auto packFile = Bank::pack (bankFolder, id);
    packFile.getParentDirectory().createDirectory();
    packFile.deleteFile();
    {
        juce::FileOutputStream out (packFile);
        if (! out.openedOk()) { r.error = tr ("écriture impossible dans la banque"); return r; }
        juce::JPEGImageFormat jpeg;
        jpeg.setQuality (0.82f);
        jpeg.writeImageToStream (f.toImage(), out);
        const auto end = out.getPosition();
        out.writeInt64 (0); out.writeInt64 (end); out.writeInt64 (1); out.writeInt64 (packMagic);
    }
    Shot s;
    s.photo = true;
    s.length = photoLength;
    double light = 0, warm = 0, lap = 0;
    int n = 0;
    for (int y = 2; y < f.h - 2; y += 3)
    {
        const auto *u = f.row (y - 1), *c = f.row (y), *w = f.row (y + 1);
        for (int x = 2; x < f.w - 2; x += 3, ++n)
        {
            light += (c[x * 3] * .114 + c[x * 3 + 1] * .587 + c[x * 3 + 2] * .299) / 255.0;
            warm += (c[x * 3 + 2] - c[x * 3]) / 255.0;
            const int k = x * 3 + 1, l = 4 * c[k] - c[k - 3] - c[k + 3] - u[k] - w[k];
            lap += l * l;
        }
    }
    n = juce::jmax (1, n);
    const auto sharp = (float) std::sqrt (lap / n);
    s.light = (float) (light / n); s.warmth = (float) (warm / n); s.sharp = juce::jlimit (0.0f, 1.0f, std::sqrt (sharp / 40.0f));
    if (s.light < 0.02f) { s.status = Status::rejected; s.reason = "image noire"; }
    else if (sharp < 0.5f) { s.status = Status::rejected; s.reason = tr ("image unie"); }
    else if (sharp < 1.8f) { s.status = Status::verify; s.reason = tr ("très floue"); }
    if (ai.ready() && s.status != Status::rejected) s.meaning = ai.image (f.px.data(), f.w, f.h, f.w * 3);
    { Pack pack (packFile); studyShot (pack, ai, s); }
    r.shots.push_back (std::move (s));
    return r;
}

Importer::Importer (Bank& b) : juce::Thread ("Import"), bank (b) {}
Importer::~Importer()
{
    *alive = false;
    abandon = true;
    hold = false;
    stopThread (20000);
}
void Importer::add (const juce::StringArray& files)
{
    {
        const juce::ScopedLock sl (lock);
        if (! working) now = {};
        std::set<juce::String> known;
        for (auto& v : bank.videos) known.insert (v.path);
        for (auto& f : files)
        {
            const juce::File file (f);
            juce::Array<juce::File> found;
            if (file.isDirectory()) file.findChildFiles (found, juce::File::findFiles, true);
            else found.add (file);
            for (auto& x : found)
                if (accepts (x) && ! known.count (x.getFullPathName()) && ! queue.contains (x.getFullPathName())) { queue.add (x.getFullPathName()); ++now.total; }
        }
        if (queue.isEmpty()) return;
        note();
    }
    abandon = false;
    if (! working) waitForThreadToExit (5000);
    working = true;
    startThread (juce::Thread::Priority::low);
}
// Le carnet : ce qui reste a importer. S'il est encore la au demarrage, c'est que le programme ou la machine s'est arrete en route.
void Importer::note()
{
    if (queue.isEmpty() && doing.isEmpty() && unsent.isEmpty()) { notebook().deleteFile(); return; }
    auto* o = new juce::DynamicObject();
    juce::var keep (o);
    juce::Array<juce::var> q;
    for (auto& f : unsent) q.add (f);
    for (auto& f : queue) q.add (f);
    o->setProperty ("reste", q); o->setProperty ("encours", doing); o->setProperty ("numero", doingId); o->setProperty ("essais", doing.isEmpty() ? 0 : tries[doing]);
    bank.folder().createDirectory();
    juce::TemporaryFile t (notebook());
    if (t.getFile().replaceWithText (juce::JSON::toString (keep))) t.overwriteTargetFileWithTemporary();
}
int Importer::resume()
{
    juce::var v;
    if (working || ! notebook().existsAsFile() || juce::JSON::parse (notebook().loadFileAsString(), v).failed()) return 0;
    juce::StringArray files;
    const auto last = v["encours"].toString();
    if (last.isNotEmpty())
    {
        if (const int id = (int) v["numero"]; id > 0 && bank.video (id) == nullptr) Bank::dropImages (bank.folder(), id);       // images a moitie faites
        tries[last] = (int) v["essais"];
        if (tries[last] < 3) files.add (last);              // trois arrets sur le meme fichier : on le laisse de cote
    }
    if (auto* q = v["reste"].getArray()) for (auto& f : *q) files.add (f.toString());
    notebook().deleteFile();
    for (int i = files.size(); --i >= 0;) if (! juce::File (files[i]).existsAsFile()) files.remove (i);
    add (files);
    const juce::ScopedLock sl (lock);
    if (last.isNotEmpty() && tries[last] >= 3) { ++now.failed; now.lastError = juce::File (last).getFileName() + tr (" : l'import s'est arrêté trois fois dessus, je le laisse de côté"); }
    return queue.size() + (doing.isNotEmpty() ? 1 : 0);
}
void Importer::pause (bool p) { hold = p; }
void Importer::cancel()
{
    const juce::ScopedLock sl (lock);
    now.total -= queue.size();
    queue.clear();
    doing.clear();
    note();
    hold = false;
    abandon = true;
}
Importer::State Importer::state() const { const juce::ScopedLock sl (lock); return now; }

void Importer::run()
{
    prepareAi (bank.ai);
    auto waiting = std::make_shared<std::vector<ImportResult>>();
    auto sent = juce::Time::getMillisecondCounter();
    auto send = [&]
    {
        sent = juce::Time::getMillisecondCounter();
        { const juce::ScopedLock sl (lock); unsent.clear(); }
        juce::MessageManager::callAsync ([this, flag = alive, waiting]
        {
            if (! *flag) return;
            if (waiting->empty()) bank.sendChangeMessage();
            else bank.addMany (std::move (*waiting));
        });
        waiting = std::make_shared<std::vector<ImportResult>>();
    };
    for (;;)
    {
        juce::String path;
        {
            const juce::ScopedLock sl (lock);
            if (queue.isEmpty() || threadShouldExit()) { if (! threadShouldExit() && *alive) note(); working = false; break; }
            path = queue[0];
            queue.remove (0);
            doing = path; doingId = 0; ++tries[path];
            note();
            now.name = juce::File (path).getFileName();
            now.progress = 0;
            abandon = false;
        }
        // le numero de la video est pris sur le fil principal, comme tout ce qui touche a la banque
        int id = 0;
        auto flag = alive;
        auto shared = std::make_shared<std::pair<juce::WaitableEvent, int>>();
        juce::MessageManager::callAsync ([this, flag, shared] { if (*flag) { shared->second = bank.newVideoId(); shared->first.signal(); } });
        while (! shared->first.wait (200)) if (threadShouldExit()) return;
        id = shared->second;
        { const juce::ScopedLock sl (lock); doingId = id; note(); }
        const juce::File file (path);
        auto result = std::make_shared<ImportResult>();
        if (isPhoto (file)) *result = readStill (file, id, bank.folder(), bank.ai);
        else *result = read (file, id, bank.folder(), bank.ai, [this] (float p)
        {
            { const juce::ScopedLock sl (lock); now.progress = p; }
            while (hold && ! threadShouldExit() && ! abandon) sleep (100);
            return ! threadShouldExit() && ! abandon;
        });
        if (result->error.isNotEmpty() && file.hasFileExtension ("gif") && ! abandon) *result = readStill (file, id, bank.folder(), bank.ai);     // GIF immobile
        while (hold && ! threadShouldExit() && ! abandon) sleep (100);
        const bool ok = result->error.isEmpty();
        {
            const juce::ScopedLock sl (lock);
            ++now.done;
            if (! ok && ! abandon) { ++now.failed; now.lastError = juce::File (path).getFileName() + " : " + result->error; }
        }
        if (ok) waiting->push_back (std::move (*result));
        if (! threadShouldExit() && *alive) { const juce::ScopedLock sl (lock); tries.erase (path); if (ok) unsent.add (path); doing.clear(); }       // programme ferme en plein import : le carnet reste
        // les photos arrivent vite : on les range par paquets pour que l'ecran reste fluide
        bool last;
        { const juce::ScopedLock sl (lock); last = queue.isEmpty(); }
        if (last || ! ok || ! isPhoto (file) || juce::Time::getMillisecondCounter() - sent > 1500) send();
    }
    if (! threadShouldExit() && ! waiting->empty()) send();       // arret demande : ce qui est deja lu est garde
}
}
