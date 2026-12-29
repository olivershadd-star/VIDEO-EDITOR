#include "Tools.h"

namespace pf
{
static juce::String percent (float v) { return juce::String (juce::roundToInt (v * 100)); }

//============================================================================== un reglage
Knurl::Knurl (const juce::String& n, float lo, float hi, const juce::String& tip) : name (n), show (percent)
{
    addAndMakeVisible (slider);
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    slider.setRange (lo, hi);
    slider.setColour (juce::Slider::rotarySliderFillColourId, Pal::amber);
    slider.setTooltip (tip); slider.setScrollWheelEnabled (false); slider.setWantsKeyboardFocus (false);
    slider.setDoubleClickReturnValue (true, lo < 0 ? 0 : lo);
    slider.onDragStart = [this] { fresh = true; };
    slider.onValueChange = [this] { if (onLive) onLive ((float) slider.getValue(), fresh); fresh = false; repaint(); if (! slider.isMouseButtonDown()) { if (onEnd) onEnd(); fresh = true; } };
    slider.onDragEnd = [this] { if (! fresh && onEnd) onEnd(); fresh = true; };
}
void Knurl::resized() { if (getHeight() >= 30) slider.setBounds (getLocalBounds().withTrimmedTop (14)); else slider.setBounds (getLocalBounds().withTrimmedLeft (nameWidth).withTrimmedRight (38)); }
void Knurl::paint (juce::Graphics& g)
{
    const float a = isEnabled() ? 1.0f : .4f;
    g.setFont (Pal::sans (12.5f)); g.setColour (Pal::text.withMultipliedAlpha (a));
    const bool two = getHeight() >= 30;       // nom et valeur au-dessus, curseur sur toute la largeur
    const auto top = two ? getLocalBounds().removeFromTop (15) : getLocalBounds();
    g.drawFittedText (name, juce::Rectangle<int> (top).removeFromLeft (two ? top.getWidth() - 50 : nameWidth - 4), juce::Justification::centredLeft, 1, .75f);
    g.setFont (Pal::sans (11.5f)); g.setColour (Pal::dim.withMultipliedAlpha (a));
    g.drawFittedText (show ((float) slider.getValue()), juce::Rectangle<int> (top).removeFromRight (two ? 48 : 36), juce::Justification::centredRight, 1, .7f);
}

//============================================================================== une ligne d'effet
int FxRow::heightFor (int id, bool open) { return open ? 28 + 28 + (fxInfo (id).a ? 26 : 0) + (fxInfo (id).b ? 26 : 0) + 8 : 28; }
FxRow::FxRow (App& x, std::function<std::vector<Fx>&()> l, int i, bool o, std::function<void()> b0, std::function<void()> a0)
    : app (x), list (std::move (l)), before (std::move (b0)), after (std::move (a0)), index (i), open (o)
{
    const auto f = list()[(size_t) i];
    id = f.id;
    const auto& info = fxInfo (id);
    for (auto* c : std::initializer_list<juce::Component*> { &amount, &follow, &more, &remove }) addAndMakeVisible (c);
    amount.setSliderStyle (juce::Slider::LinearHorizontal); amount.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0); amount.setRange (0, 1); amount.setValue (f.amount, juce::dontSendNotification);
    amount.setColour (juce::Slider::rotarySliderFillColourId, Pal::amber); amount.setTooltip (fxHelp (id)); amount.setScrollWheelEnabled (false);
    amount.onDragStart = [this] { before(); };
    amount.onValueChange = [this] { if (auto* q = mine()) q->amount = (float) amount.getValue(); repaint(); if (onLive) onLive(); };
    amount.onDragEnd = [this] { after(); };
    for (int k = 0; k < numFollows; ++k) follow.addItem (followName (k), k + 1);
    follow.setSelectedId (f.follow + 1, juce::dontSendNotification);
    follow.setTooltip (tr ("Ce que suit la force de l'effet : rien, le kick, les basses, les aigus ou l'intensité du bloc"));
    follow.onChange = [this] { before(); if (auto* q = mine()) q->follow = follow.getSelectedId() - 1; after(); };
    remove.setButtonText ("x"); remove.setTooltip ("Enlever cet effet");
    remove.onClick = [this] { before(); auto& v = list(); if (index < (int) v.size()) v.erase (v.begin() + index); after(); };
    more.setToggleState (open, juce::dontSendNotification);
    more.onClick = [this] { if (onOpen) onOpen(); };
    amount.setEnabled (! f.off);
    if (! open) return;
    auto knob = [&] (const char* n, float value, bool first)
    {
        auto k = std::make_unique<Knurl> (tr (n), 0.0f, 1.0f);
        k->nameWidth = 142;
        k->slider.setDoubleClickReturnValue (true, first ? info.da : info.db);
        k->set (value);
        k->onLive = [this, first] (float v, bool start) { if (start) before(); if (auto* q = mine()) (first ? q->a : q->b) = v; if (onLive) onLive(); };
        k->onEnd = [this] { after(); };
        addAndMakeVisible (*k);
        return k;
    };
    if (info.a) a = knob (info.a, fxA (f), true);
    if (info.b) b = knob (info.b, fxB (f), false);
    addAndMakeVisible (up); addAndMakeVisible (down); addAndMakeVisible (mute);
    mute.setToggleState (f.off, juce::dontSendNotification);
    mute.onClick = [this] { before(); if (auto* q = mine()) q->off = ! q->off; after(); };
    up.setEnabled (index > 0); down.setEnabled (index + 1 < (int) list().size());
    auto move = [this] (int d) { before(); auto& v = list(); const int j = index + d; if (juce::isPositiveAndBelow (index, (int) v.size()) && juce::isPositiveAndBelow (j, (int) v.size())) std::swap (v[(size_t) index], v[(size_t) j]); after(); };
    up.onClick = [move] { move (-1); };
    down.onClick = [move] { move (1); };
}
void FxRow::paint (juce::Graphics& g)
{
    const auto* f = mine();
    if (open) { g.setColour (Pal::panelHi); g.fillRect (getLocalBounds().withTrimmedBottom (4)); g.setColour (Pal::line); g.drawRect (getLocalBounds().withTrimmedBottom (4), 1); }
    g.setFont (Pal::sans (12.5f)); g.setColour (f && f->off ? Pal::dim.withAlpha (.6f) : Pal::text);
    g.drawFittedText (fxName (id), getLocalBounds().removeFromTop (28).withTrimmedLeft (open ? 6 : 0).removeFromLeft (104), juce::Justification::centredLeft, 1, .75f);
}
void FxRow::resized()
{
    auto all = getLocalBounds();
    auto r = all.removeFromTop (28).reduced (0, 3);
    if (open) r.removeFromRight (4);
    r.removeFromLeft (110);
    remove.setBounds (r.removeFromRight (22)); r.removeFromRight (3);
    more.setBounds (r.removeFromRight (24)); r.removeFromRight (3);
    follow.setBounds (r.removeFromRight (80)); r.removeFromRight (5);
    amount.setBounds (r);
    if (! open) return;
    all = all.reduced (6, 0);
    if (a) a->setBounds (all.removeFromTop (26));
    if (b) b->setBounds (all.removeFromTop (26));
    auto z = all.removeFromTop (26);
    const int w = (z.getWidth() - 12) / 3;
    up.setBounds (z.removeFromLeft (w)); z.removeFromLeft (6); down.setBounds (z.removeFromLeft (w)); z.removeFromLeft (6); mute.setBounds (z);
}

FxList::FxList (App& a, std::function<std::vector<Fx>&()> l, std::function<void()> b, std::function<void()> c) : app (a), list (std::move (l)), before (std::move (b)), after (std::move (c))
{
    addAndMakeVisible (view);
    view.setViewedComponent (&box, false); view.setScrollBarsShown (true, false); view.setScrollBarThickness (8);
}
void FxList::refresh()
{
    const auto at = view.getViewPosition();
    rows.clear();
    const int n = (int) list().size();
    if (opened >= n) opened = -1;
    for (int i = 0; i < n; ++i)
    {
        auto* r = rows.add (new FxRow (app, list, i, i == opened, before, after));
        r->onLive = [this] { if (onLive) onLive(); };
        r->onOpen = [this, i] { juce::Component::SafePointer<FxList> me (this); juce::MessageManager::callAsync ([me, i] { if (me) { me->opened = me->opened == i ? -1 : i; me->refresh(); } }); };
        box.addAndMakeVisible (r);
    }
    resized();
    view.setViewPosition (at);
}
void FxList::resized()
{
    view.setBounds (getLocalBounds());
    const int w = juce::jmax (10, getWidth() - 10);
    int y = 0;
    const auto& l = list();
    for (int i = 0; i < rows.size() && i < (int) l.size(); ++i) { const int h = FxRow::heightFor (l[(size_t) i].id, i == opened); rows[i]->setBounds (0, y, w, h); y += h; }
    box.setSize (w, juce::jmax (1, y));
}

//============================================================================== catalogue
FxCatalogue::FxCatalogue (App& a) : app (a)
{
    addAndMakeVisible (view); addAndMakeVisible (shut);
    view.setViewedComponent (&grid, false); view.setScrollBarsShown (true, false); view.setScrollBarThickness (9);
    shut.onClick = [this] { close(); };
    auto f = fxFamilies();
    f.insert (0, "Tous");
    for (auto& n : f) { auto* b = families.add (new Btn (n)); addAndMakeVisible (b); b->onClick = [this, n] { filter (n); }; }
    setWantsKeyboardFocus (true);
}
void FxCatalogue::open (juce::Component& over, const std::vector<Fx>& present, std::function<void (int)> onPick)
{
    used.clear();
    for (auto& f : present) used.insert (f.id);
    pick = std::move (onPick);
    pictures.clear();
    time = app.player.position();
    over.addAndMakeVisible (this);
    setBounds (over.getLocalBounds());
    toFront (true);
    filter ("Tous");
    resized();
    startTimerHz (25);
}
void FxCatalogue::close() { stopTimer(); setVisible (false); if (auto* p = getParentComponent()) p->removeChildComponent (this); }
void FxCatalogue::filter (const juce::String& family)
{
    shown.clear();
    for (int i = 0; i < numFx; ++i) if (family == "Tous" || tr (fxInfo (i).family) == family) shown.push_back (i);
    for (auto* b : families) b->setToggleState (b->getButtonText() == family, juce::dontSendNotification);
    grid.over = -1;
    resized();
    view.setViewPosition (0, 0);
    repaint();
}
void FxCatalogue::timerCallback()
{
    ++tick;
    Frame f;
    // d'abord ce qu'on voit, quelques vignettes a la fois
    int left = 4;
    const auto area = view.getViewArea();
    for (int i = 0; i < (int) shown.size() && left > 0; ++i)
        if (! pictures.count (shown[(size_t) i]) && grid.cell (i).intersects (area)) { app.catalogue (time, shown[(size_t) i], f); pictures[shown[(size_t) i]] = f.toImage(); --left; grid.repaint (grid.cell (i)); }
    if (juce::isPositiveAndBelow (grid.over, (int) shown.size()) && tick % 2 == 0)
    {   // la vignette survolee s'anime
        app.catalogue (time + tick / 25.0 - std::floor (tick / 50.0) * 2, shown[(size_t) grid.over], f);
        pictures[shown[(size_t) grid.over]] = f.toImage();
        grid.repaint (grid.cell (grid.over));
    }
}
void FxCatalogue::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (.72f));
    drawPanel (g, panel, "TOUS LES EFFETS", tr ("essayés sur ton image ; survole pour les voir bouger, clique pour ajouter"));
}
void FxCatalogue::resized()
{
    panel = getLocalBounds().withSizeKeepingCentre (juce::jmin (getWidth() - 40, 1080), juce::jmin (getHeight() - 30, 760));
    auto r = panel.reduced (12).withTrimmedTop (22);
    auto top = r.removeFromTop (26);
    shut.setBounds (top.removeFromRight (80)); top.removeFromRight (10);
    const int n = juce::jmax (1, families.size()), w = juce::jmin (104, (top.getWidth() - 5 * (n - 1)) / n);
    for (auto* b : families) { b->setBounds (top.removeFromLeft (w)); top.removeFromLeft (5); }
    r.removeFromTop (10);
    view.setBounds (r);
    grid.columns = r.getWidth() > 900 ? 6 : 5;
    grid.setSize (r.getWidth() - 12, grid.heightFor (r.getWidth() - 12));
}
juce::Rectangle<int> FxCatalogue::Grid::cell (int i) const { const int w = (getWidth() - 8 * (columns - 1)) / columns, h = w * 9 / 16 + 20; return { i % columns * (w + 8), i / columns * (h + 8), w, h }; }
int FxCatalogue::Grid::heightFor (int width) const { const int w = (width - 8 * (columns - 1)) / columns, h = w * 9 / 16 + 20; return juce::jmax (1, ((int) owner.shown.size() + columns - 1) / columns * (h + 8)); }
int FxCatalogue::Grid::at (juce::Point<int> p) const { for (int i = 0; i < (int) owner.shown.size(); ++i) if (cell (i).contains (p)) return i; return -1; }
void FxCatalogue::Grid::paint (juce::Graphics& g)
{
    for (int i = 0; i < (int) owner.shown.size(); ++i)
    {
        auto c = cell (i);
        if (! g.getClipBounds().intersects (c)) continue;
        const int id = owner.shown[(size_t) i];
        const bool there = owner.used.count (id) > 0;
        g.setColour (Pal::panelHi); g.fillRect (c);
        const auto p = owner.pictures.find (id);
        drawShot (g, c.withTrimmedBottom (20), p != owner.pictures.end() ? p->second : juce::Image());
        g.setColour (there ? Pal::amber : (i == over ? juce::Colours::white : Pal::text)); g.setFont (Pal::sans (12.5f));
        g.drawFittedText (there ? fxName (id) + tr (" (déjà là)") : fxName (id), c.removeFromBottom (20).reduced (5, 0), juce::Justification::centred, 1, .7f);
        g.setColour (i == over ? Pal::red : (there ? Pal::amber : Pal::edge)); g.drawRect (cell (i), 1);
    }
}
void FxCatalogue::Grid::mouseMove (const juce::MouseEvent& e)
{
    const int i = at (e.getPosition());
    if (i == over) return;
    over = i;
    setTooltip (i >= 0 ? fxHelp (owner.shown[(size_t) i]) : juce::String());
    repaint();
}
void FxCatalogue::Grid::mouseUp (const juce::MouseEvent& e)
{
    const int i = at (e.getPosition());
    if (i < 0 || owner.used.count (owner.shown[(size_t) i])) return;
    const int id = owner.shown[(size_t) i];
    const auto f = owner.pick;
    owner.close();
    if (f) f (id);
}

//============================================================================== retouche d'un plan
static juce::String times (float v) { return tr ("×") + juce::String (v, 2).replaceCharacter ('.', ','); }
TouchPanel::TouchPanel (App& a) : app (a), overlays (a),
    effects (a, [this] () -> std::vector<Fx>& { return fx(); }, [this] { app.remember(); }, [this] { app.editClip (clip, [] (Clip&) {}, false); })
{
    static const char* names[] { "Cadre", "Temps", "Couleur", "Dessus", "Sujet", "Passage", "Effets" };
    static const char* tips[] { "Zoom, position, rotation, stabilisation", "Départ, vitesse, longueur, arrêt sur image", "Lumière, contraste, couleurs, netteté", "Une autre image posée sur celle-ci", "Détacher le sujet de son fond", "Comment on arrive sur ce plan", "Des effets rien que pour ce plan" };
    for (int i = 0; i < numTabs; ++i) { auto* b = tabs.add (new Btn (tr (names[i]), tr (tips[i]))); addAndMakeVisible (b); b->onClick = [this, i] { openTab (i); }; }
    auto signedPercent = [] (float v) { const int n = juce::roundToInt (v * 100); return (n > 0 ? "+" : "") + juce::String (n); };

    // Cadre
    knob (frameTab, "Zoom", 0, 1, tr ("Jusqu'à quatre fois"), [] (const Clip& c) { return c.touch.zoom; }, [] (Clip& c, float v) { c.touch.zoom = v; }, [] (float v) { return times (std::pow (4.0f, v)); });
    knob (frameTab, "Inclinaison", -1, 1, {}, [] (const Clip& c) { return c.touch.angle; }, [] (Clip& c, float v) { c.touch.angle = v; }, [] (float v) { return juce::String (juce::roundToInt (v * 45)) + tr ("°"); });
    knob (frameTab, "Gauche/droite", -1, 1, {}, [] (const Clip& c) { return c.touch.x; }, [] (Clip& c, float v) { c.touch.x = v; }, signedPercent);
    knob (frameTab, "Haut/bas", -1, 1, {}, [] (const Clip& c) { return c.touch.y; }, [] (Clip& c, float v) { c.touch.y = v; }, signedPercent);
    button (frameTab, "Miroir", "Gauche et droite s'inversent", [] (const Clip& c) { return c.touch.flip; }, [] (Clip& c) { c.touch.flip = ! c.touch.flip; });
    button (frameTab, "Stabiliser", tr ("Enlève les tremblements d'une vidéo filmée à la main. L'image est un peu resserrée."), [] (const Clip& c) { return c.touch.steady; }, [] (Clip& c) { c.touch.steady = ! c.touch.steady; });
    button (frameTab, "Serrer sur le sujet", tr ("Cadre le visage, ou ce qui ressort de l'image"), nullptr, [this] (Clip& c)
    {
        const auto* s = app.bank.shot (c.shot);
        if (s == nullptr || ! s->studied || s->focusW <= 0) { app.say (tr ("Je ne vois pas de sujet net dans cette image")); return; }
        const float part = juce::jmax (s->focusW, s->focusH);
        c.touch.x = c.touch.y = 0;
        c.touch.zoom = juce::jlimit (.12f, .75f, std::log (juce::jlimit (1.1f, 3.0f, (s->faces ? .42f : .7f) / juce::jmax (.05f, part))) / std::log (4.0f));
        const float room = 1 - 1 / std::pow (4.0f, c.touch.zoom);
        c.aimX = juce::jlimit (-1.0f, 1.0f, s->focusX / room); c.aimY = juce::jlimit (-1.0f, 1.0f, (s->focusY + (s->faces ? .08f : 0)) / room);
    });
    // Temps
    knob (timeTab, tr ("Départ"), 0, 1, tr ("Où commence la vidéo d'origine"), [this] (const Clip& c) { const auto* s = app.bank.shot (c.shot); const int room = s ? s->length - (int) (c.length() * c.speed) - 1 : 0; return room > 0 ? juce::jlimit (0.0f, 1.0f, (float) c.offset / (float) room) : 0.0f; },
          [this] (Clip& c, float v) { const auto* s = app.bank.shot (c.shot); const int room = s ? s->length - (int) (c.length() * c.speed) - 1 : 0; c.offset = juce::jmax (0, (int) std::lround (v * (float) juce::jmax (0, room))); });
    knob (timeTab, "Vitesse", -2, 1.6f, tr ("À gauche ralenti, à droite accéléré"), [] (const Clip& c) { return std::log2 (juce::jmax (.25f, c.speed)); }, [] (Clip& c, float v) { c.speed = std::abs (v) < .04f ? 1.0f : std::pow (2.0f, v); }, [] (float v) { return times (std::abs (v) < .04f ? 1.0f : std::pow (2.0f, v)); });
    button (timeTab, tr ("À l'envers"), tr ("Lecture en marche arrière"), [] (const Clip& c) { return c.reverse; }, [] (Clip& c) { c.reverse = ! c.reverse; });
    button (timeTab, tr ("Arrêt sur image"), {}, [] (const Clip& c) { return c.freeze; }, [] (Clip& c) { c.freeze = ! c.freeze; });
    button (timeTab, "Moment fort", tr ("Démarre là où il se passe quelque chose"), nullptr, [this] (Clip& c) { const auto* s = app.bank.shot (c.shot); if (s == nullptr || ! s->studied || s->photo) return; c.offset = juce::jlimit (0, juce::jmax (0, s->length - (int) (c.length() * c.speed) - 1), s->best - (int) (c.length() * c.speed * .25f)); });
    auto& shorter = button (timeTab, "Plus court", tr ("Avance la coupe d'un demi-temps"), nullptr, nullptr);
    shorter.onClick = [this] { app.moveCut (clip, -1); };
    auto& longer = button (timeTab, "Plus long", tr ("Recule la coupe d'un demi-temps"), nullptr, nullptr);
    longer.onClick = [this] { app.moveCut (clip, 1); };
    // Couleur
    const struct { const char* n; float Touch::* f; float lo; } tones[] { { "Lumière", &Touch::light, -1 }, { "Contraste", &Touch::contrast, -1 }, { "Ombres", &Touch::shadows, -1 }, { "Clairs", &Touch::highlights, -1 }, { "Saturation", &Touch::saturation, -1 }, { "Froid/chaud", &Touch::warmth, -1 }, { "Vert/rose", &Touch::tint, -1 }, { "Netteté", &Touch::sharp, 0 }, { "Flou", &Touch::blur, 0 } };
    for (auto& t : tones) knob (colourTab, tr (t.n), t.lo, 1, {}, [f = t.f] (const Clip& c) { return c.touch.*f; }, [f = t.f] (Clip& c, float v) { c.touch.*f = std::abs (v) < .02f ? 0.0f : v; }, t.lo < 0 ? std::function<juce::String (float)> (signedPercent) : std::function<juce::String (float)> (percent));
    button (colourTab, "Correction auto", tr ("Rattrape une image trop sombre, trop claire ou trop colorée"), [] (const Clip& c) { return c.touch.autoColour; }, [] (Clip& c) { c.touch.autoColour = ! c.touch.autoColour; });
    // Dessus
    addChildComponent (overlayMode);
    for (int i = 0; i < numOverlays; ++i) overlayMode.addItem (overlayName (i), i + 1);
    items.push_back ({ overTab, &overlayMode, false, [this] (const Clip& c) { overlayMode.setSelectedId (c.overlay + 1, juce::dontSendNotification); } });
    overlayMode.onChange = [this] { const int m = overlayMode.getSelectedId() - 1; app.editClip (clip, [&] (Clip& c) { c.overlay = m; if (m != ovNone && c.overlayShot < 0 && ! ideas.empty()) c.overlayShot = ideas.front(); if (c.overlayAmount < .05f) c.overlayAmount = m == ovInset ? .36f : .6f; }); };
    knob (overTab, "Force", .05f, 1, tr ("Pour un médaillon : sa taille"), [] (const Clip& c) { return c.overlayAmount; }, [] (Clip& c, float v) { c.overlayAmount = v; });
    addChildComponent (overlays); addChildComponent (other);
    overlays.columns = 4; overlays.captions = false;
    overlays.setTooltip (tr ("Choisis l'image à poser"));
    overlays.onPick = [this] (int id) { app.editClip (clip, [&] (Clip& c) { c.overlayShot = id; c.overlayOffset = 0; if (current == overTab && c.overlay == ovNone) { c.overlay = ovScreen; c.overlayAmount = .6f; } }); };
    other.onClick = [this] { ++turn; ideasFor = -2; refresh(); };
    // Sujet
    addChildComponent (cutout);
    for (int i = 0; i < numCutouts; ++i) cutout.addItem (cutoutName (i), i + 1);
    items.push_back ({ subjectTab, &cutout, true, [this] (const Clip& c) { cutout.setSelectedId (c.touch.cutout + 1, juce::dontSendNotification); } });
    cutout.onChange = [this] { const int m = cutout.getSelectedId() - 1; app.editClip (clip, [&] (Clip& c) { c.touch.cutout = m; if ((m == cuBackdrop || m == cuFill) && c.overlayShot < 0 && ! ideas.empty()) c.overlayShot = ideas.front(); }); };
    // Passage
    addChildComponent (passage);
    for (int k = 0; k < numKinds; ++k)
    {
        if (k > 0) passage.addSectionHeading (kindName (k));
        for (int i = 0; i < numTransitions; ++i) if (transitionKind (i) == k) passage.addItem (transitionName (i), i + 1);
    }
    items.push_back ({ passageTab, &passage, false, [this] (const Clip& c) { passage.setSelectedId (c.transition + 1, juce::dontSendNotification); } });
    passage.onChange = [this] { const int m = passage.getSelectedId() - 1; app.editClip (clip, [&] (Clip& c) { c.transition = m; c.passageByHand = true; if (m == trCut) c.transitionFrames = 0; else if (c.transitionFrames < 2) c.transitionFrames = juce::jlimit (2, juce::jmax (2, c.length()), 12); }); };
    knob (passageTab, tr ("Durée"), 2, 50, {}, [] (const Clip& c) { return (float) juce::jmax (2, c.transitionFrames); }, [] (Clip& c, float v) { if (c.transition != trCut) { c.transitionFrames = juce::jlimit (2, juce::jmax (2, c.length()), (int) v); c.passageByHand = true; } }, [] (float v) { return juce::String (v / fps, 2).replaceCharacter ('.', ',') + " s"; });
    addChildComponent (listen);
    items.push_back ({ passageTab, &listen, false, nullptr });
    listen.onClick = [this] { if (const auto* c = now(); c && onPreview) onPreview (juce::jmax (0.0, toSeconds (c->f0) - 1), toSeconds (juce::jmin (c->f1, c->f0 + c->transitionFrames)) + .8); };
    button (passageTab, "Automatique", tr ("Le programme choisit d'après les deux images, le kick et le bloc"), [] (const Clip& c) { return ! c.passageByHand; }, [this] (Clip& c)
    {
        auto* v = app.project.version();
        c.passageByHand = false;
        if (v) Engine (app.bank, app.project).redoPassage (*v, clip, juce::Time::currentTimeMillis());
    });
    // Effets
    addChildComponent (effects);
    addChildComponent (add);
    button (fxTab, tr ("Effets propres à ce plan"), tr ("Éteint : ce plan suit les effets du bloc ou du clip"), [] (const Clip& c) { return c.ownFx; }, [this] (Clip& c) { c.ownFx = ! c.ownFx; if (c.ownFx && c.fx.empty()) c.fx = Compositor::fxAt (app.project, toSeconds (c.f0) + .02); });
    items.push_back ({ fxTab, &add, false, [this] (const Clip& c) { add.setEnabled (c.ownFx); } });
    add.onClick = [this] { if (onCatalogue) onCatalogue(); };
    effects.onLive = [this] { if (onLive) onLive(); };

    for (auto* b : { &copy, &paste, &reset }) addAndMakeVisible (b);
    copy.onClick = [this] { app.copyTouch (clip); };
    paste.onClick = [this] { pasteMenu(); };
    reset.onClick = [this] { app.editClip (clip, [] (Clip& c) { c.touch = {}; c.freeze = false; c.reverse = false; c.speed = 1; c.ownFx = false; c.fx.clear(); }); };
}
const Clip* TouchPanel::now() const
{
    const auto i = app.project.current;
    if (! juce::isPositiveAndBelow (i, (int) app.project.versions.size())) return nullptr;
    const auto& c = app.project.versions[(size_t) i].clips;
    return juce::isPositiveAndBelow (clip, (int) c.size()) ? &c[(size_t) clip] : nullptr;
}
std::vector<Fx>& TouchPanel::fx()
{
    if (auto* v = app.project.version(); v && juce::isPositiveAndBelow (clip, (int) v->clips.size()) && v->clips[(size_t) clip].ownFx) return v->clips[(size_t) clip].fx;
    nothing.clear();
    return nothing;
}
void TouchPanel::addFx (int id) { app.editClip (clip, [&] (Clip& c) { if (! c.ownFx) { c.ownFx = true; c.fx = Compositor::fxAt (app.project, toSeconds (c.f0) + .02); } c.fx.push_back ({ id, .6f, 0 }); }); }
Knurl& TouchPanel::knob (int t, const juce::String& n, float lo, float hi, const juce::String& tip, std::function<float (const Clip&)> get, std::function<void (Clip&, float)> set, std::function<juce::String (float)> text)
{
    auto* k = knobs.add (new Knurl (n, lo, hi, tip));
    if (text) k->show = std::move (text);
    k->onLive = [this, set] (float v, bool start) { app.editClip (clip, [&] (Clip& c) { set (c, v); }, start, false); if (onLive) onLive(); };
    k->onEnd = [this] { app.editClip (clip, [] (Clip&) {}, false); };
    addChildComponent (k);
    items.push_back ({ t, k, false, [k, get] (const Clip& c) { k->set (get (c)); } });
    return *k;
}
Btn& TouchPanel::button (int t, const juce::String& n, const juce::String& tip, std::function<bool (const Clip&)> lit, std::function<void (Clip&)> click)
{
    auto* b = buttons.add (new Btn (n, tip));
    if (click) b->onClick = [this, click] { app.editClip (clip, click); };
    addChildComponent (b);
    items.push_back ({ t, b, false, [b, lit] (const Clip& c) { b->setToggleState (lit && lit (c), juce::dontSendNotification); } });
    return *b;
}
void TouchPanel::pasteMenu()
{
    const auto* s = source();
    juce::PopupMenu m;
    m.addItem (1, "Sur ce plan");
    m.addItem (2, tr ("Sur toute la famille : ") + (s ? app.bank.familyName (s->family) : juce::String ("-")), s != nullptr);
    m.addItem (3, "Sur tous les plans de ce bloc");
    m.addItem (4, "Sur tout le clip");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (paste), [this] (int r) { if (r > 0) app.pasteTouch (clip, (App::PasteOn) (r - 1)); });
}
void TouchPanel::show (int c) { if (c == clip) return; clip = c; refresh(); }
void TouchPanel::openTab (int t) { current = t; refresh(); if (onTab) onTab(); }
void TouchPanel::refresh()
{
    const auto* c = now();
    const auto* s = source();
    const bool picture = c && c->shot >= 0, photo = s && s->photo;
    for (int i = 0; i < tabs.size(); ++i) tabs[i]->setToggleState (i == current, juce::dontSendNotification);
    for (auto& i : items)
    {
        i.c->setVisible (i.tab == current);
        i.c->setEnabled (c != nullptr && (picture || current == passageTab || current == fxTab));
        if (c && i.update && i.tab == current) i.update (*c);
    }
    if (photo && current == timeTab) for (auto& i : items) if (i.tab == timeTab) if (auto* b = dynamic_cast<Btn*> (i.c); b == nullptr || (b->getButtonText() != "Plus court" && b->getButtonText() != "Plus long")) i.c->setEnabled (false);
    const bool needs = c && (current == overTab || (current == subjectTab && (c->touch.cutout == cuBackdrop || c->touch.cutout == cuFill)));
    overlays.setVisible (needs); other.setVisible (needs);
    if (c && ideasFor != clip && (current == overTab || current == subjectTab))
    {
        ideas = Engine (app.bank, app.project).alternatives (*app.project.version(), clip, 4);
        std::vector<int> all;
        for (auto& q : app.bank.shots) if (app.bank.usable (q) && q.id != c->shot && std::find (ideas.begin(), ideas.end(), q.id) == ideas.end()) all.push_back (q.id);
        Dice d (clip * 77 + turn);
        if (turn > 0) ideas.clear();
        while (ideas.size() < 8 && ! all.empty()) { const int k = d.i ((int) all.size()); ideas.push_back (all[(size_t) k]); all.erase (all.begin() + k); }
        ideasFor = clip;
    }
    if (needs)
    {
        auto list = ideas;
        if (c->overlayShot >= 0) { list.erase (std::remove (list.begin(), list.end(), c->overlayShot), list.end()); list.insert (list.begin(), c->overlayShot); }
        if (list.size() > 8) list.resize (8);
        overlays.selected = c->overlayShot;
        overlays.setShots (list);
    }
    effects.setVisible (current == fxTab);
    if (current == fxTab) effects.refresh();
    copy.setEnabled (c != nullptr); reset.setEnabled (c != nullptr); paste.setEnabled (c != nullptr && app.hasCopy());
    hint.clear();
    if (c == nullptr) hint = tr ("Tire d'abord un montage, puis pose le curseur sur un plan.");
    else if (! picture && current != passageTab && current != fxTab) hint = tr ("Ce plan est noir : il n'y a rien à régler ici.");
    else if (current == frameTab) hint = tr ("Dans l'aperçu : glisse l'image pour la déplacer, molette pour zoomer.");
    else if (current == timeTab) hint = photo ? tr ("Une photo n'a ni départ ni vitesse. La caméra s'y promène toute seule.") : juce::String();
    else if (current == subjectTab) hint = c->touch.cutout == cuNone ? tr ("Le programme cherche la personne ou l'objet principal et le détache du fond.") : (! app.ai.cuts() ? tr ("L'IA de détourage manque dans le dossier IA.") : (photo ? tr ("Calculé une fois pour cette photo.") : tr ("Vidéo : le contour se calcule peu à peu.")));
    else if (current == passageTab) hint = clip == 0 ? tr ("Le premier plan n'a pas de passage.") : transitionHelp (c->transition) + (c->passageByHand ? tr (". Choisi à la main.") : tr (". Choisi par le programme."));
    else if (current == fxTab && ! c->ownFx) hint = tr ("Ce plan suit les effets du bloc ou du clip.");
    if (clip == 0 && current == passageTab) for (auto& i : items) if (i.tab == passageTab) i.c->setEnabled (false);
    resized();
    repaint();
}
void TouchPanel::resized()
{
    auto r = getLocalBounds();
    auto t = r.removeFromTop (24);
    static const int widths[] { 46, 48, 54, 52, 44, 56, 46 };
    int total = 0;
    for (auto w : widths) total += w;
    for (int i = 0; i < tabs.size(); ++i) tabs[i]->setBounds (i == tabs.size() - 1 ? t : t.removeFromLeft (widths[i] * (r.getWidth()) / total).withTrimmedRight (3));
    r.removeFromTop (8);
    auto b = r.removeFromBottom (26);
    r.removeFromBottom (6);
    const int third = (b.getWidth() - 12) / 3;
    copy.setBounds (b.removeFromLeft (third)); b.removeFromLeft (6); paste.setBounds (b.removeFromLeft (third)); b.removeFromLeft (6); reset.setBounds (b);
    // deux colonnes
    const int half = (r.getWidth() - 12) / 2;
    std::vector<Item*> line;
    auto flush = [&]
    {
        if (line.empty()) return;
        bool tall = false;
        for (auto* i : line) tall = tall || dynamic_cast<Knurl*> (i->c) != nullptr;
        auto row = r.removeFromTop (tall ? 33 : 28);
        for (auto* i : line)
        {
            auto q = i->wide ? row : row.removeFromLeft (half);
            row.removeFromLeft (12);
            i->c->setBounds (dynamic_cast<Knurl*> (i->c) ? q.withHeight (32) : q.withHeight (24).translated (0, tall ? 5 : 0));
        }
        line.clear();
    };
    for (auto& i : items)
    {
        if (i.tab != current) continue;
        if (i.wide) flush();
        line.push_back (&i);
        if (i.wide || line.size() == 2) flush();
    }
    flush();
    if (current == fxTab) { effects.setBounds (r); hintArea = r.removeFromTop (24); return; }
    if (overlays.isVisible())
    {
        other.setBounds (r.removeFromBottom (24).removeFromRight (110));
        hintArea = other.getBounds().withX (r.getX()).withWidth (juce::jmax (10, other.getX() - r.getX() - 8));
        r.removeFromBottom (5);
        int w = r.getWidth();
        while (w > 100 && overlays.heightFor (w) > r.getHeight()) w -= 8;
        overlays.setBounds (r.withSizeKeepingCentre (w, juce::jmin (r.getHeight(), overlays.heightFor (w))));
    }
    else hintArea = r;
}
void TouchPanel::paint (juce::Graphics& g)
{
    g.setFont (Pal::sans (12)); g.setColour (Pal::dim);
    g.drawFittedText (hint, hintArea.withTrimmedTop (hintArea.getHeight() > 26 ? 4 : 0), hintArea.getHeight() > 26 ? juce::Justification::topLeft : juce::Justification::centredLeft, hintArea.getHeight() > 26 ? 3 : 1, .75f);
}
}
