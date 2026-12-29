#include "SceneView.h"

namespace pf
{
static juce::String count (int n, const char* one, const char* many) { return juce::String (n) + " " + tr (n > 1 ? many : one); }

//============================================================================== videos
void VideoList::refresh()
{
    std::map<int, int> n;
    for (auto& s : app.bank.shots) if (app.bank.usable (s)) ++n[s.video];
    rows.clear();
    for (auto& v : app.bank.videos) if (! v.photo) rows.push_back ({ v.id, n[v.id] });
    if (std::none_of (rows.begin(), rows.end(), [this] (auto& r) { return r.first == selected; })) selected = rows.empty() ? -1 : rows.front().first;
    setSize (getWidth(), juce::jmax (1, (int) rows.size() * 46));
    repaint();
}
void VideoList::paint (juce::Graphics& g)
{
    for (size_t i = 0; i < rows.size(); ++i)
    {
        auto r = juce::Rectangle<int> (0, (int) i * 46, getWidth(), 42);
        if (! g.getClipBounds().intersects (r)) continue;
        const auto* v = app.bank.video (rows[i].first);
        if (v == nullptr) continue;
        const bool on = v->id == selected;
        g.setColour (on ? juce::Colour (0xff3a1a20) : Pal::panelHi); g.fillRect (r);
        g.setColour (on ? Pal::red : Pal::grid); g.drawRect (r, 1);
        const auto all = app.bank.scenes (v->id);
        drawShot (g, r.removeFromLeft (70).reduced (1), all.empty() ? juce::Image() : app.bank.thumb (all[all.size() / 2]));
        r.reduce (8, 4);
        g.setFont (Pal::sans (13)); g.setColour (Pal::text);
        g.drawFittedText (v->name, r.removeFromTop (18), juce::Justification::centredLeft, 1, .7f);
        g.setFont (Pal::sans (11.5f)); g.setColour (Pal::dim);
        g.drawFittedText (clockText (v->duration) + "   " + count (rows[i].second, "scène", "scènes"), r, juce::Justification::centredLeft, 1, .7f);
    }
}
void VideoList::mouseDown (const juce::MouseEvent& e)
{
    const int i = e.y / 46;
    if (! juce::isPositiveAndBelow (i, (int) rows.size())) return;
    selected = rows[(size_t) i].first;
    repaint();
    if (onPick) onPick();
}

//============================================================================== la bande
static constexpr int rulerH = 18, mapH = 16;
juce::Rectangle<int> SceneStrip::film() const { return getLocalBounds().withTrimmedTop (rulerH).withTrimmedBottom (mapH + 5); }
juce::Rectangle<int> SceneStrip::map() const { return getLocalBounds().removeFromBottom (mapH); }
void SceneStrip::setVideo (int id)
{
    if (id != video) { video = id; pictures.clear(); cursor = 0; const auto* v = app.bank.video (id); total = v ? v->frames : 0; showAll(); v1 = juce::jmin (v1, 90.0 * fps); }       // un long film s'ouvre sur sa premiere minute et demie
    refresh();
}
void SceneStrip::refresh() { scenes = app.bank.scenes (video); repaint(); }
void SceneStrip::showAll() { v0 = 0; v1 = juce::jmax (1, total); pictures.clear(); repaint(); }
void SceneStrip::select (const std::set<int>& ids, bool bring)
{
    chosen = ids;
    if (bring && ! ids.empty())
        if (const auto* s = app.bank.shot (*ids.begin()))
        {
            const double span = v1 - v0;
            if (s->start < v0 || s->start + s->length > v1) { v0 = s->middle() - span / 2; v1 = v0 + span; clampView(); }
            if (cursor < s->start || cursor >= s->start + s->length) cursor = s->start;
        }
    repaint();
}
void SceneStrip::clampView()
{
    const double span = juce::jlimit (juce::jmin (25.0, (double) juce::jmax (1, total)), (double) juce::jmax (1, total), v1 - v0);
    v0 = juce::jlimit (0.0, juce::jmax (0.0, total - span), v0);
    v1 = v0 + span;
}
std::vector<SceneStrip::Slot> SceneStrip::slots() const
{
    std::vector<Slot> v;
    const double wide = (v1 - v0) * (film().getHeight() * 16.0 / 9.0) / juce::jmax (1, getWidth());      // images de video dans une vignette
    std::vector<const Shot*> seen;
    for (int id : scenes) if (const auto* s = app.bank.shot (id); s && s->start + s->length > v0 && s->start < v1) seen.push_back (s);
    if (! seen.empty() && seen.size() <= 90)
    {
        for (auto* s : seen)
        {
            const int n = juce::jmax (1, (int) std::lround (s->length / wide));
            for (int k = 0; k < n; ++k) { const double a = s->start + (double) s->length * k / n, b = s->start + (double) s->length * (k + 1) / n; if (b > v0 && a < v1) v.push_back ({ a, b, (int) ((a + b) / 2) }); }
        }
        return v;
    }
    int step = 1;       // vue tres large : des images a intervalle regulier
    while (step * 2 <= wide) step *= 2;
    for (int k = (int) (v0 / step); k * step < v1; ++k) v.push_back ({ (double) k * step, (double) (k + 1) * step, juce::jmin (total - 1, k * step + step / 2) });
    return v;
}
int SceneStrip::sceneAt (double f) const { for (int id : scenes) if (const auto* s = app.bank.shot (id); s && f >= s->start && f < s->start + s->length) return id; return -1; }
int SceneStrip::cutAt (float x) const
{
    int best = -1;
    float d = 6;
    for (size_t i = 0; i + 1 < scenes.size(); ++i)
    {
        const auto *a = app.bank.shot (scenes[i]), *b = app.bank.shot (scenes[i + 1]);
        if (a == nullptr || b == nullptr) continue;
        const float c = xAt ((a->start + a->length + b->start) * .5);
        if (std::abs (c - x) < d && xAt (a->start + a->length) - xAt (a->start) > 8) { d = std::abs (c - x); best = (int) i; }
    }
    return best;
}
void SceneStrip::loadPictures()
{   // charge quelques vignettes a la fois : la bande reste fluide
    if (total <= 0) return;
    int left = 5;
    for (auto& q : slots())
    {
        if (left <= 0) break;
        if (pictures.count (q.frame)) continue;
        auto i = app.bank.picture (video, q.frame);
        if (i.isValid()) i = i.rescaled (142, 80);
        if (pictures.size() > 1500) pictures.clear();
        pictures[q.frame] = i;
        --left;
    }
    if (left < 5) repaint (film());
}
void SceneStrip::paint (juce::Graphics& g)
{
    const auto f = film(), m = map();
    g.setColour (juce::Colour (0xff0d0d0f)); g.fillAll();
    if (total <= 0) return;
    // la regle, en minutes
    const double seconds = (v1 - v0) / fps;
    double every = 1;
    for (double e : { 1.0, 2.0, 5.0, 10.0, 30.0, 60.0, 120.0, 300.0, 600.0, 1800.0 }) { every = e; if (seconds / e < getWidth() / 70.0) break; }
    g.setFont (Pal::mono (11));
    for (double t = std::ceil (v0 / fps / every) * every; t * fps < v1; t += every)
    {
        const float x = xAt (t * fps);
        g.setColour (Pal::edge); g.drawVerticalLine ((int) x, 0, (float) rulerH);
        g.setColour (Pal::dim); g.drawText (clockText (t), (int) x + 4, 0, 60, rulerH - 2, juce::Justification::centredLeft);
    }
    // les images
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (f);
        for (auto& q : slots())
        {
            const auto p = pictures.find (q.frame);
            const float x = xAt (q.a), w = xAt (q.b) - x;
            if (p != pictures.end() && p->second.isValid())
            {   // l'image remplit sa case, sans se deformer
                const float iw = (float) p->second.getWidth(), ih = (float) p->second.getHeight(), z = juce::jmax (w / iw, f.getHeight() / ih);
                juce::Graphics::ScopedSaveState one (g);
                g.reduceClipRegion (juce::Rectangle<float> (x, (float) f.getY(), w + 1, (float) f.getHeight()).getSmallestIntegerContainer());
                g.drawImageTransformed (p->second, juce::AffineTransform::scale (z).translated (x + (w - iw * z) / 2, f.getY() + (f.getHeight() - ih * z) / 2));
            }
        }
        // ce qui n'est dans aucune scene (fondus, noir) et ce qui est ecarte
        int from = 0;
        auto shade = [&] (int a, int b, float dark) { if (b > a && b > v0 && a < v1) { g.setColour (juce::Colours::black.withAlpha (dark)); g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xAt (a), (float) f.getY(), juce::jmax (xAt (a) + 1, xAt (b)), (float) f.getBottom())); } };
        for (int id : scenes)
            if (const auto* q = app.bank.shot (id))
            {
                shade (from, q->start, .85f);
                from = q->start + q->length;
                if (! app.bank.usable (*q)) shade (q->start, from, .72f);
            }
        shade (from, total, .85f);
        const bool tight = scenes.size() > 0 && (v1 - v0) / (double) juce::jmax (1, getWidth()) * 3 > (double) total / (double) scenes.size();
        for (int id : scenes)
            if (const auto* q = app.bank.shot (id); q && q->start + q->length > v0 && q->start < v1)
            {
                const auto r = juce::Rectangle<float>::leftTopRightBottom (xAt (q->start), (float) f.getY(), xAt (q->start + q->length), (float) f.getBottom());
                const bool on = chosen.count (id) > 0;
                if (on) { g.setColour (Pal::red.withAlpha (.22f)); g.fillRect (r); }
                g.setColour (on ? Pal::red : Pal::amber.withAlpha (tight ? .45f : .95f));
                g.fillRect (r.withWidth (tight ? 1.0f : 2.0f));
                if (on) g.drawRect (r, 2);
            }
        if (drag == cut) { g.setColour (juce::Colours::white); g.fillRect (xAt (moved) - 1, (float) f.getY(), 2.0f, (float) f.getHeight()); }
    }
    g.setColour (Pal::edge); g.drawRect (f, 1);
    const float x = xAt (cursor);
    if (x >= 0 && x <= getWidth()) { g.setColour (juce::Colours::white); g.fillRect (x - .5f, 0.0f, 1.5f, (float) f.getBottom()); juce::Path t; t.addTriangle (x - 5, 0, x + 5, 0, x, 7); g.fillPath (t); }
    // le plan general : toute la video, et la partie visible
    g.setColour (Pal::panelHi); g.fillRect (m);
    const float k = (float) m.getWidth() / (float) total;
    for (size_t i = 0; i < scenes.size(); ++i)
        if (const auto* q = app.bank.shot (scenes[i]))
        {
            const float a = (float) q->start * k, b = (float) (q->start + q->length) * k;
            g.setColour (chosen.count (scenes[i]) ? Pal::red : (app.bank.usable (*q) ? (i % 2 ? juce::Colour (0xff6d5230) : juce::Colour (0xff8a6a3c)) : Pal::grid));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (a, (float) m.getY() + 3, juce::jmax (a + .6f, b - .4f), (float) m.getBottom() - 3));
        }
    g.setColour (Pal::text); g.drawRect (juce::Rectangle<float>::leftTopRightBottom ((float) v0 * k, (float) m.getY(), juce::jmax ((float) v0 * k + 4, (float) v1 * k), (float) m.getBottom()), 1.0f);
}
void SceneStrip::mouseDown (const juce::MouseEvent& e)
{
    if (total <= 0) return;
    drag = none;
    if (map().contains (e.getPosition())) { drag = pan; mouseDrag (e); return; }
    if (film().contains (e.getPosition()) && ! e.mods.isAnyModifierKeyDown())
        if (const int c = cutAt ((float) e.x); c >= 0) { drag = cut; grabbed = c; const auto *a = app.bank.shot (scenes[(size_t) c]), *b = app.bank.shot (scenes[(size_t) c + 1]); moved = (a->start + a->length + b->start) / 2; repaint(); return; }
    drag = scrub;
    cursor = juce::jlimit (0, total - 1, (int) frameAt ((float) e.x));
    if (onPick) if (const int s = sceneAt (cursor); s >= 0) onPick (s, e.mods.isShiftDown(), e.mods.isCommandDown());
    if (onScrub) onScrub (cursor);
    repaint();
}
void SceneStrip::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == pan)
    {
        const double span = v1 - v0;
        v0 = (double) e.x / juce::jmax (1, getWidth()) * total - span / 2; v1 = v0 + span;
        clampView();
    }
    if (drag == scrub) { cursor = juce::jlimit (0, total - 1, (int) frameAt ((float) e.x)); if (onScrub) onScrub (cursor); }
    if (drag == cut)
    {
        const auto *a = app.bank.shot (scenes[(size_t) grabbed]), *b = app.bank.shot (scenes[(size_t) grabbed + 1]);
        if (a == nullptr || b == nullptr) { drag = none; return; }
        moved = juce::jlimit (a->start + Bank::shortestScene, juce::jmax (a->start + Bank::shortestScene, b->start + b->length - Bank::shortestScene), (int) std::lround (frameAt ((float) e.x)));
        if (onScrub) onScrub (moved);
    }
    repaint();
}
void SceneStrip::mouseUp (const juce::MouseEvent& e)
{
    const bool done = drag == cut && e.getDistanceFromDragStart() > 2;
    drag = none;
    if (done && juce::isPositiveAndBelow (grabbed + 1, (int) scenes.size()) && onMoveCut) onMoveCut (scenes[(size_t) grabbed], scenes[(size_t) grabbed + 1], moved);
    repaint();
}
void SceneStrip::mouseMove (const juce::MouseEvent& e)
{
    const bool onCutLine = film().contains (e.getPosition()) && cutAt ((float) e.x) >= 0;
    setMouseCursor (onCutLine ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}
void SceneStrip::mouseDoubleClick (const juce::MouseEvent& e) { if (film().contains (e.getPosition())) { const int f = (int) frameAt ((float) e.x), s = sceneAt (f); if (s >= 0 && onCut) onCut (s, f); } }
void SceneStrip::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (total <= 0) return;
    if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
    {
        const double d = -(std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY) * (v1 - v0) * .6;
        v0 += d; v1 += d;
    }
    else
    {
        const double f = frameAt ((float) e.x), z = std::pow (.4, (double) w.deltaY);
        const double span = juce::jlimit (juce::jmin (25.0, (double) total), (double) total, (v1 - v0) * z);
        v0 = f - (f - v0) * span / (v1 - v0); v1 = v0 + span;
    }
    clampView();
    repaint();
}

//============================================================================== l'ecran
SceneView::SceneView (App& a) : app (a), list (a), grid (a), strip (a), play (a)
{
    for (auto* c : std::initializer_list<juce::Component*> { &listView, &gridView, &strip, &play, &cutButton, &joinButton, &rejectButton, &undoButton, &wholeButton, &recutButton, &recutAll, &exportChosen, &exportAll, &sense }) addAndMakeVisible (c);
    addChildComponent (stopButton);
    listView.setViewedComponent (&list, false); listView.setScrollBarsShown (true, false); listView.setScrollBarThickness (8);
    gridView.setViewedComponent (&grid, false); gridView.setScrollBarsShown (true, false); gridView.setScrollBarThickness (10);
    grid.times = true;
    sense.nameWidth = 50;
    sense.show = [] (float v) { return tr (v < .3f ? "peu" : (v > .7f ? "bcp" : "moyen")); };
    sense.slider.setDoubleClickReturnValue (true, .5);
    list.onPick = [this] { open (list.selected); };
    grid.onMark = [this] (int id, bool shift, bool ctrl) { pick (id, shift, ctrl, true); };
    strip.onPick = [this] (int id, bool shift, bool ctrl) { pick (id, shift, ctrl, false); };
    strip.onScrub = [this] (int f) { play.showFrame (list.selected, f); };
    strip.onCut = [this] (int id, int f) { if (app.scenes.cutting()) return; const auto b = app.bank.cutScene (id, f); if (b.empty()) app.say (tr ("Trop près d'une coupe : une scène dure au moins un tiers de seconde")); else after (b, tr ("Scène coupée en deux")); };
    strip.onMoveCut = [this] (int l, int r, int f) { if (app.scenes.cutting()) return; const auto b = app.bank.moveCut (l, r, f); if (! b.empty()) after (b, tr ("Coupe déplacée")); };
    cutButton.onClick = [this] { cutHere(); };
    joinButton.onClick = [this] { join(); };
    rejectButton.onClick = [this] { reject(); };
    undoButton.onClick = [this] { if (app.bank.undoScenes()) { chosen.clear(); update(); app.say (tr ("Coupe annulée")); } };
    wholeButton.onClick = [this] { strip.showAll(); };
    recutButton.onClick = [this] { if (list.selected >= 0) { app.scenes.recut ({ list.selected }, (float) sense.slider.getValue()); update(); } };
    recutAll.onClick = [this]
    {
        std::vector<int> v;
        for (auto& x : app.bank.videos) if (! x.photo) v.push_back (x.id);
        askYes (tr ("Redécouper toute la banque ?"), tr ("Les coupes de ") + count ((int) v.size(), "vidéo", "vidéos") + tr (" seront refaites, y compris celles que tu as faites à la main. Tes montages déjà tirés gardent leurs plans."), tr ("Redécouper"), [this, v] { app.scenes.recut (v, (float) sense.slider.getValue()); update(); });
    };
    stopButton.onClick = [this] { app.scenes.cancel(); app.exporter.cancel(); };
    exportChosen.onClick = [this] { exportScenes (false); };
    exportAll.onClick = [this] { exportScenes (true); };
    app.scenes.onMessage = [this] (juce::String m) { app.say (m); };
    startTimerHz (5);
}
void SceneView::open (int v, int s)
{
    if (v != list.selected || strip.cursor < 0) { chosen.clear(); anchor = -1; }
    list.selected = v;
    if (s >= 0) chosen = { s };
    update();
    if (s >= 0) { strip.select (chosen, true); strip.repaint(); }
    if (s >= 0) bringInGrid (s); else gridView.setViewPosition (0, 0);
}
void SceneView::bringInGrid (int id)
{
    const auto c = grid.placeOf (id), seen = gridView.getViewArea();
    if (! c.isEmpty() && (c.getY() < seen.getY() || c.getBottom() > seen.getBottom())) gridView.setViewPosition (0, juce::jmax (0, c.getCentreY() - seen.getHeight() / 2));
}
void SceneView::refresh() { list.refresh(); update(); }
void SceneView::update()
{
    const auto all = app.bank.scenes (list.selected);
    for (auto i = chosen.begin(); i != chosen.end();) i = std::find (all.begin(), all.end(), *i) == all.end() ? chosen.erase (i) : std::next (i);
    grid.setShots (all);
    grid.marked = chosen;
    grid.selected = -1;
    const int w = gridView.getWidth() - 12;
    grid.columns = juce::jlimit (4, 12, w / 130);
    grid.setSize (juce::jmax (10, w), juce::jmax (gridView.getHeight(), grid.heightFor (juce::jmax (10, w))));
    strip.setVideo (list.selected);
    strip.select (chosen, false);
    if (chosen.size() == 1) play.setShot (*chosen.begin());
    else if (chosen.empty()) play.setShot (-1);
    const auto* v = app.bank.video (list.selected);
    if (senseFor != list.selected) { senseFor = list.selected; sense.set (v ? v->sense : .5f); }
    const bool some = v != nullptr, working = app.scenes.cutting(), writing = app.exporter.busy();
    bool out = ! chosen.empty();
    for (int id : chosen) if (const auto* s = app.bank.shot (id); s && app.bank.usable (*s)) out = false;
    rejectButton.setButtonText (out ? "Garder" : tr ("Écarter"));
    cutButton.setEnabled (some && ! working); joinButton.setEnabled (! chosen.empty() && ! working); rejectButton.setEnabled (! chosen.empty());
    undoButton.setEnabled (app.bank.canUndoScenes() && ! working); wholeButton.setEnabled (some);
    recutButton.setEnabled (some && ! working); recutAll.setEnabled (some && ! working); sense.setEnabled (some);
    exportChosen.setEnabled (! chosen.empty() && ! writing); exportAll.setEnabled (some && ! writing);
    repaint();
}
std::vector<int> SceneView::chosenList() const { std::vector<int> v; for (int id : app.bank.scenes (list.selected)) if (chosen.count (id)) v.push_back (id); return v; }
void SceneView::pick (int id, bool shift, bool ctrl, bool bring)
{
    if (shift && anchor >= 0)
    {
        const auto all = app.bank.scenes (list.selected);
        auto a = std::find (all.begin(), all.end(), anchor), b = std::find (all.begin(), all.end(), id);
        if (a != all.end() && b != all.end()) { if (b < a) std::swap (a, b); chosen = std::set<int> (a, b + 1); }
    }
    else if (ctrl) { if (! chosen.erase (id)) chosen.insert (id); anchor = id; }
    else { chosen = { id }; anchor = id; }
    if (chosen.size() == 1) app.selectedShot = *chosen.begin();
    update();
    if (bring) { strip.select ({ id }, true); strip.select (chosen, false); }
    bringInGrid (id);
}
void SceneView::after (const std::vector<int>& born, const juce::String& message)
{   // l'IA regarde les nouvelles scenes pendant qu'on continue
    std::vector<Shot> look;
    for (int id : born) if (const auto* s = app.bank.shot (id); s && s->status != Status::rejected) look.push_back (*s);
    app.scenes.look (look);
    chosen = born.empty() ? std::set<int>() : std::set<int> { born.front() };
    anchor = born.empty() ? -1 : born.front();
    app.say (message);
    refresh();
    if (! born.empty()) bringInGrid (born.front());
}
int SceneView::here() const { for (int id : app.bank.scenes (list.selected)) if (const auto* s = app.bank.shot (id); s && strip.cursor >= s->start && strip.cursor < s->start + s->length) return id; return -1; }
void SceneView::cutHere()
{
    const int id = here();
    const auto b = id >= 0 ? app.bank.cutScene (id, strip.cursor) : std::vector<int>();
    if (b.empty()) app.say (tr ("Place d'abord le trait blanc au milieu d'une scène, dans la bande"));
    else after (b, tr ("Scène coupée en deux"));
}
void SceneView::join()
{
    auto v = chosenList();
    const auto all = app.bank.scenes (list.selected);
    if (v.size() == 1) { const auto i = std::find (all.begin(), all.end(), v.front()); if (i != all.end() && i + 1 != all.end()) v.push_back (*(i + 1)); }
    const auto b = app.bank.joinScenes (v);
    if (b.empty()) app.say (tr ("Il n'y a pas de scène après celle-ci")); else after (b, tr ("Scènes recollées"));
}
void SceneView::reject()
{
    const auto v = chosenList();
    bool out = ! v.empty();
    for (int id : v) if (app.bank.usable (*app.bank.shot (id))) out = false;
    app.bank.rejectScenes (v, ! out);
    app.say (count ((int) v.size(), "scène", "scènes") + (out ? (v.size() > 1 ? tr (" gardées") : tr (" gardée")) : (v.size() > 1 ? tr (" écartées") : tr (" écartée"))));
    refresh();
}
void SceneView::exportScenes (bool all)
{
    const auto* v = app.bank.video (list.selected);
    if (v == nullptr) return;
    if (! juce::File (v->path).existsAsFile()) { app.say (tr ("La vidéo d'origine est introuvable")); return; }
    std::vector<SceneExporter::Item> items;
    int n = 0;
    const auto ids = app.bank.scenes (v->id);
    for (int id : ids)
    {
        const auto* s = app.bank.shot (id);
        ++n;
        if (all ? ! app.bank.usable (*s) : ! chosen.count (id)) continue;
        const int t = (int) toSeconds (s->start);
        const auto place = juce::String (t / 60).paddedLeft ('0', 2) + "m" + juce::String (t % 60).paddedLeft ('0', 2) + "s";
        items.push_back ({ v->path, juce::File::createLegalFileName (juce::String (n).paddedLeft ('0', 3) + " - " + place + (s->family >= 0 ? " - " + app.bank.familyName (s->family) : juce::String())), toSeconds (s->start), toSeconds (s->length) });
    }
    if (items.empty()) { app.say (tr ("Aucune scène à exporter")); return; }
    chooser = std::make_unique<juce::FileChooser> (tr ("Où mettre les ") + count ((int) items.size(), "scène ?", "scènes ?"), juce::File::getSpecialLocation (juce::File::userMoviesDirectory));
    const auto name = juce::File::createLegalFileName (v->name) + tr (" - scènes");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this, items, name] (const juce::FileChooser& c)
    {
        if (! c.getResult().isDirectory()) return;
        auto folder = c.getResult().getChildFile (name);
        for (int k = 2; folder.exists(); ++k) folder = c.getResult().getChildFile (name + " " + juce::String (k));      // on n'ecrase jamais rien
        exporting = app.exporter.start (items, folder);
        if (! exporting) app.say (tr ("Impossible d'écrire dans ce dossier"));
        update();
    });
}
bool SceneView::key (const juce::KeyPress& k)
{
    const auto c = juce::CharacterFunctions::toLowerCase (k.getTextCharacter());
    if (k.getModifiers().isCommandDown()) return false;
    if (c == 'c') { if (cutButton.isEnabled()) cutHere(); return true; }
    if (c == 'm') { if (joinButton.isEnabled()) join(); return true; }
    if (c == 'x' || k == juce::KeyPress::deleteKey) { if (rejectButton.isEnabled()) reject(); return true; }
    if (c == 'z') { if (undoButton.isEnabled()) undoButton.onClick(); return true; }
    if (k.isKeyCode (juce::KeyPress::leftKey) || k.isKeyCode (juce::KeyPress::rightKey))
    {
        const auto all = app.bank.scenes (list.selected);
        const auto i = std::find (all.begin(), all.end(), chosen.empty() ? -1 : (k.isKeyCode (juce::KeyPress::leftKey) ? *chosen.begin() : anchor));
        const int at = i == all.end() ? 0 : juce::jlimit (0, (int) all.size() - 1, (int) (i - all.begin()) + (k.isKeyCode (juce::KeyPress::leftKey) ? -1 : 1));
        if (! all.empty()) pick (all[(size_t) at], false, false, true);
        return true;
    }
    return false;
}
juce::String SceneView::status() const
{
    if (app.exporter.busy()) { const auto s = app.exporter.state(); return tr ("Export des scènes : ") + juce::String (juce::jmin (s.done + 1, s.total)) + " sur " + juce::String (s.total); }
    if (app.scenes.busy()) { const auto s = app.scenes.state(); return tr ("Je regarde les scènes de ") + s.name + "   (" + juce::String (juce::jmin (s.done + 1, s.total)) + " sur " + juce::String (s.total) + ")"; }
    return {};
}
float SceneView::progress() const
{
    if (app.exporter.busy()) { const auto s = app.exporter.state(); return (float) s.done / (float) juce::jmax (1, s.total); }
    if (app.scenes.busy()) { const auto s = app.scenes.state(); return ((float) s.done + s.progress) / (float) juce::jmax (1, s.total); }
    return 0;
}
void SceneView::timerCallback()
{
    const bool busy = app.exporter.busy() || app.scenes.busy();
    if (busy != stopButton.isVisible()) { stopButton.setVisible (busy); update(); }
    if (exporting && ! app.exporter.busy())
    {
        exporting = false;
        const auto s = app.exporter.state();
        const int ok = s.done - s.failed;
        app.say (count (ok, "scène exportée dans ", "scènes exportées dans ") + s.folder.getFileName() + (s.failed > 0 ? tr (".  Ratées : ") + juce::String (s.failed) + " (" + s.error + ")" : juce::String()));
        if (ok > 0) s.folder.revealToUser();
        update();
    }
}
static constexpr int head = 34, high = 26, space = 8;
void SceneView::resized()
{
    auto r = getLocalBounds();
    a1 = r.removeFromLeft (232); r.removeFromLeft (space);
    a3 = r.removeFromRight (290); r.removeFromRight (space);
    a4 = r.removeFromBottom (juce::jlimit (206, 260, r.getHeight() * 34 / 100)); r.removeFromBottom (space);
    a2 = r;
    listView.setBounds (a1.reduced (10).withTrimmedTop (head - 8));
    list.setSize (listView.getWidth() - 10, list.getHeight());
    gridView.setBounds (a2.reduced (10).withTrimmedTop (head - 8));
    auto s = a4.reduced (10).withTrimmedTop (head - 8);
    auto t = s.removeFromBottom (high); s.removeFromBottom (8);
    strip.setBounds (s);
    auto put = [&t] (juce::Component& c, int w) { c.setBounds (t.removeFromLeft (w)); t.removeFromLeft (5); };
    put (cutButton, 82); put (joinButton, 72); put (rejectButton, 66); put (undoButton, 66); put (wholeButton, 70);
    auto put2 = [&t] (juce::Component& c, int w) { c.setBounds (t.removeFromRight (w)); t.removeFromRight (5); };
    put2 (recutAll, 108); put2 (recutButton, 84);
    t.removeFromLeft (8);
    sense.setBounds (t.removeFromRight (juce::jmin (t.getWidth(), 220)));
    auto d = a3.reduced (10).withTrimmedTop (head - 8);
    play.setBounds (d.removeFromTop (d.getWidth() * 9 / 16));
    auto low = d.removeFromBottom (high * 2 + 6);
    exportChosen.setBounds (low.removeFromTop (high)); low.removeFromTop (6); exportAll.setBounds (low);
    d.removeFromBottom (8);
    stopButton.setBounds (d.removeFromBottom (high));
    info = d.withTrimmedTop (8);
    update();
}
void SceneView::paint (juce::Graphics& g)
{
    const auto all = app.bank.scenes (list.selected);
    const auto* v = app.bank.video (list.selected);
    int kept = 0;
    for (int id : all) kept += app.bank.usable (*app.bank.shot (id));
    drawPanel (g, a1, tr ("VIDÉOS"));
    drawPanel (g, a2, tr ("SCÈNES"), v ? count (kept, "gardée", "gardées") + tr (" sur ") + juce::String (all.size()) + tr ("   |   Maj + clic : tout un passage, Ctrl + clic : une de plus") : juce::String());
    drawPanel (g, a4, "LA BANDE", tr ("molette : zoom   |   glisse une coupe pour la déplacer   |   double-clic : couper"));
    drawPanel (g, a3, chosen.size() > 1 ? count ((int) chosen.size(), "SCÈNE CHOISIE", "SCÈNES CHOISIES") : tr ("LA SCÈNE CHOISIE"));
    if (v == nullptr)
    {
        g.setColour (Pal::dim); g.setFont (Pal::sans (16));
        g.drawFittedText (tr ("Pas encore de vidéo.\n\nDépose un fichier ici : il sera découpé en scènes tout seul."), a2.reduced (40), juce::Justification::centred, 5);
        return;
    }
    auto i = info;
    auto line = [&] (const juce::String& a, const juce::String& b) { auto l = i.removeFromTop (20); g.setFont (Pal::sans (12.5f)); g.setColour (Pal::dim); g.drawText (a, l.removeFromLeft (76), juce::Justification::centredLeft); g.setColour (Pal::text); g.drawFittedText (b, l, juce::Justification::centredLeft, 1, .75f); };
    double length = 0;
    for (int id : chosen) if (const auto* s = app.bank.shot (id)) length += toSeconds (s->length);
    const auto secs = [] (double x) { return juce::String (x, 1).replaceCharacter ('.', ',') + " s"; };
    if (chosen.size() == 1)
    {
        const auto* s = app.bank.shot (*chosen.begin());
        line (tr ("Début"), clockText (toSeconds (s->start))); line (tr ("Durée"), secs (length));
        line ("Famille", app.bank.familyName (s->family));
        if (s->status != Status::ok) line (tr ("État"), s->reason);
    }
    else if (chosen.size() > 1) line (tr ("Durée"), secs (length));
    else { g.setFont (Pal::sans (12.5f)); g.setColour (Pal::dim); g.drawFittedText (tr ("Clique sur une scène, ou promène-toi dans la bande."), i.removeFromTop (40), juce::Justification::topLeft, 2); }
    i.removeFromTop (14);
    static const char* keys[][2] { { "C", "couper au trait blanc" }, { "M", "recoller" }, { "X", "écarter ou garder" }, { "Z", "annuler la coupe" }, { "← →", "scène voisine" } };
    for (auto& k : keys)
    {
        if (i.getHeight() < 20) break;
        auto l = i.removeFromTop (20);
        g.setFont (Pal::mono (12, true)); g.setColour (Pal::amber); g.drawText (tr (k[0]), l.removeFromLeft (40), juce::Justification::centredLeft);
        g.setFont (Pal::sans (12.5f)); g.setColour (Pal::dim); g.drawText (tr (k[1]), l, juce::Justification::centredLeft);
    }
}
}
