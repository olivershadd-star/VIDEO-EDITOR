#include "Widgets.h"

namespace pf
{
juce::Font Pal::sans (float size, bool bold) { return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)); }
juce::Font Pal::mono (float size, bool bold) { return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size, bold ? juce::Font::bold : juce::Font::plain)); }

Look::Look()
{
    using namespace juce;
    setColourScheme ({ Pal::bg, Pal::panel, Pal::panel, Pal::edge, Pal::text, Pal::on, Pal::text, Pal::red, Pal::text });
    setColour (ScrollBar::thumbColourId, Pal::red.withAlpha (.55f));
    setColour (PopupMenu::backgroundColourId, Pal::bg);
    setColour (PopupMenu::textColourId, Pal::text);
    setColour (PopupMenu::headerTextColourId, Pal::gold);
    setColour (PopupMenu::highlightedBackgroundColourId, Colour (0xff5a2229));
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (TextEditor::backgroundColourId, Colour (0xff0d0d0f));
    setColour (TextEditor::textColourId, Pal::text);
    setColour (TextEditor::highlightColourId, Pal::red.withAlpha (.35f));
    setColour (TextEditor::highlightedTextColourId, Colours::white);
    setColour (CaretComponent::caretColourId, Pal::red);
    setColour (Label::textColourId, Pal::text);
    setColour (ComboBox::textColourId, Pal::text);
    setColour (TextButton::textColourOffId, Pal::text);
    setColour (TextButton::textColourOnId, Colours::white);
    setColour (AlertWindow::backgroundColourId, Pal::panel);
    setColour (AlertWindow::textColourId, Pal::text);
    setColour (AlertWindow::outlineColourId, Pal::red);
    setColour (Slider::rotarySliderFillColourId, Pal::red);
    setColour (Slider::textBoxTextColourId, Pal::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
}

void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos, float a0, float a1, juce::Slider& s)
{   // potard de MODULAR : disque noir, arc rouge fin, repere blanc casse
    const auto b = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (3);
    const float r = juce::jmin (b.getWidth(), b.getHeight(), 74.0f) * .5f - 4, cx = b.getCentreX(), cy = b.getCentreY(), rb = r - 5, angle = a0 + pos * (a1 - a0);
    if (r < 6) return;
    g.setColour (juce::Colour (0xff0d0d0f)); g.fillEllipse (cx - rb, cy - rb, rb * 2, rb * 2);
    g.setColour (Pal::grid); g.drawEllipse (cx - rb, cy - rb, rb * 2, rb * 2, 1);
    g.setColour (juce::Colour (0xff55464a));
    for (int i = 0; i <= 10; ++i)
    {
        const float a = a0 + (a1 - a0) * (float) i / 10, sn = std::sin (a), c = std::cos (a), r1 = r + (i % 5 == 0 ? 5.5f : 4.2f);
        g.drawLine (cx + sn * (r + 2.5f), cy - c * (r + 2.5f), cx + sn * r1, cy - c * r1, .8f);
    }
    juce::Path track, value;
    track.addCentredArc (cx, cy, r, r, 0, a0, a1, true);
    g.setColour (juce::Colour (0xff494047)); g.strokePath (track, juce::PathStrokeType (1.4f));
    value.addCentredArc (cx, cy, r, r, 0, a0, angle, true);
    g.setColour (s.findColour (juce::Slider::rotarySliderFillColourId)); g.strokePath (value, juce::PathStrokeType (2.4f));
    const float sn = std::sin (angle), c = std::cos (angle);
    g.setColour (Pal::text); g.drawLine (cx + sn * rb * .35f, cy - c * rb * .35f, cx + sn * rb * .88f, cy - c * rb * .88f, 1.8f);
}

void Look::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float lo, float hi, juce::Slider::SliderStyle style, juce::Slider& s)
{
    const float cy = (float) y + (float) h * .5f, a = s.isEnabled() ? 1.0f : .3f;
    const bool two = style == juce::Slider::TwoValueHorizontal;
    g.setColour (Pal::grid); g.fillRect ((float) x, cy - 2, (float) w, 4.0f);
    g.setColour (s.findColour (juce::Slider::rotarySliderFillColourId).withMultipliedAlpha (a));
    if (two) g.fillRect (lo, cy - 2, hi - lo, 4.0f); else if (s.getMinimum() < 0) { const float mid = (float) x + (float) w * .5f; g.fillRect (juce::jmin (mid, pos), cy - 2, std::abs (pos - mid), 4.0f); g.fillRect (mid - .5f, cy - 5, 1.0f, 10.0f); }      // reglage a deux sens : le zero est au milieu
    else g.fillRect ((float) x, cy - 2, pos - (float) x, 4.0f);
    g.setColour (Pal::text.withMultipliedAlpha (a));
    if (two) { g.fillRect (lo - 1.5f, cy - 6, 3.0f, 12.0f); g.fillRect (hi - 1.5f, cy - 6, 3.0f, 12.0f); }
    else g.fillRect (pos - 1.5f, cy - 6, 3.0f, 12.0f);
}

void Look::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (.5f);
    g.setColour (Pal::panelHi); g.fillRect (r);
    g.setColour (box.isMouseOver (true) ? Pal::red : Pal::edge); g.drawRect (r, 1);
    const float ax = r.getRight() - 11, ay = r.getCentreY();
    juce::Path c;
    c.startNewSubPath (ax - 3.5f, ay - 1.8f); c.lineTo (ax, ay + 1.8f); c.lineTo (ax + 3.5f, ay - 1.8f);
    g.setColour (Pal::red); g.strokePath (c, juce::PathStrokeType (1.5f));
}
void Look::positionComboBoxText (juce::ComboBox& b, juce::Label& l) { l.setBounds (6, 1, b.getWidth() - 24, b.getHeight() - 2); l.setFont (getComboBoxFont (b)); l.setMinimumHorizontalScale (.75f); }

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hot, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (.5f);
    const bool on = b.getToggleState();
    const float a = b.isEnabled() ? 1.0f : .4f;
    const auto* mine = dynamic_cast<Btn*> (&b);
    const auto accent = mine && mine->amber ? Pal::amber : Pal::red;
    const auto fill = on ? Pal::on.interpolatedWith (Pal::red, .22f) : Pal::panelHi;
    g.setColour (fill.brighter (down ? .18f : (hot ? .08f : 0)).withMultipliedAlpha (a)); g.fillRect (r);
    g.setColour ((on || hot || (mine && mine->amber) ? accent : Pal::edge).withMultipliedAlpha (a)); g.drawRect (r, 1);
}
void Look::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const auto* mine = dynamic_cast<Btn*> (&b);
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour ((mine && mine->amber ? Pal::amber : (b.getToggleState() ? juce::Colours::white : Pal::text)).withMultipliedAlpha (b.isEnabled() ? 1.0f : .45f));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (5, 1), juce::Justification::centred, 2, .8f);
}
void Look::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& e)
{
    g.setColour (e.hasKeyboardFocus (true) ? Pal::red : Pal::edge);
    g.drawRect (0, 0, w, h, 1);
}
juce::Rectangle<int> Look::getTooltipBounds (const juce::String& t, juce::Point<int> p, juce::Rectangle<int> area)
{
    juce::AttributedString s;
    s.append (t, Pal::sans (13), Pal::text);
    juce::TextLayout l;
    l.createLayout (s, 320);
    const int w = (int) std::ceil (l.getWidth()) + 18, h = (int) std::ceil (l.getHeight()) + 12;
    return juce::Rectangle<int> (p.x > area.getCentreX() ? p.x - w - 12 : p.x + 16, p.y > area.getCentreY() ? p.y - h - 6 : p.y + 16, w, h).constrainedWithin (area);
}
void Look::drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h)
{
    g.fillAll (Pal::bg);
    g.setColour (Pal::red); g.drawRect (0, 0, w, h, 1);
    juce::AttributedString s;
    s.append (t, Pal::sans (13), Pal::text);
    juce::TextLayout l;
    l.createLayout (s, (float) w - 16);
    l.draw (g, { 9, 6, (float) w - 16, (float) h - 8 });
}

void drawLogo (juce::Graphics& g, juce::Rectangle<float> r)
{   // la marque ANKS, la meme que sur MODULAR
    juce::Path m;
    m.startNewSubPath (14, 38); m.lineTo (29, 6); m.lineTo (36, 6); m.lineTo (23, 38); m.closeSubPath();
    m.startNewSubPath (32, 38); m.lineTo (44, 12); m.lineTo (58, 38); m.lineTo (49, 38); m.lineTo (44, 27); m.lineTo (40, 38); m.closeSubPath();
    g.setColour (Pal::red);
    g.fillPath (m, m.getTransformToScaleToFit (r, true));
}
void drawPanel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, const juce::String& note)
{
    g.setColour (Pal::panel); g.fillRect (r);
    g.setColour (Pal::line); g.drawRect (r, 1);
    if (title.isEmpty()) return;
    auto t = r.reduced (12, 0).withTrimmedTop (7).withHeight (18);
    g.setFont (Pal::sans (13, true)); g.setColour (Pal::red);
    g.drawText (title, t, juce::Justification::centredLeft);
    if (note.isNotEmpty())
    {
        t.removeFromLeft (juce::GlyphArrangement::getStringWidthInt (Pal::sans (13, true), title) + 12);
        g.setFont (Pal::sans (12)); g.setColour (Pal::dim);
        g.drawFittedText (note, t, juce::Justification::centredRight, 1, .8f);
    }
}
void drawShot (juce::Graphics& g, juce::Rectangle<int> r, const juce::Image& i)
{
    g.setColour (juce::Colour (0xff060607)); g.fillRect (r);
    if (! i.isValid()) return;
    const juce::Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (r);
    g.drawImageWithin (i, r.getX(), r.getY(), r.getWidth(), r.getHeight(), juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);
}

//============================================================================== potard
Dial::Dial (const juce::String& n, const juce::String& tip) : name (n)
{
    addAndMakeVisible (slider);
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    slider.setRange (0, 1);
    slider.setTooltip (tip);
    slider.setWantsKeyboardFocus (false);
    slider.setScrollWheelEnabled (true);
    slider.onValueChange = [this] { repaint(); };
}
void Dial::resized() { slider.setBounds (getLocalBounds().withTrimmedTop (15).withTrimmedBottom (15)); }
void Dial::paint (juce::Graphics& g)
{
    g.setFont (Pal::sans (11.5f)); g.setColour (Pal::dim);
    g.drawFittedText (name, getLocalBounds().removeFromTop (15), juce::Justification::centred, 1);
    g.setColour (Pal::text);
    g.drawText (juce::String (juce::roundToInt (slider.getValue() * 100)) + " %", getLocalBounds().removeFromBottom (15), juce::Justification::centred);
}

//============================================================================== vignettes
void ShotGrid::setShots (std::vector<int> ids) { shots = std::move (ids); over = -1; repaint(); }
juce::Rectangle<int> ShotGrid::cell (int i) const
{
    const int gap = 6, w = (getWidth() - gap * (columns - 1)) / juce::jmax (1, columns), h = w * 9 / 16 + (captions ? 20 : 0);
    return { (i % columns) * (w + gap), (i / columns) * (h + gap), w, h };
}
int ShotGrid::heightFor (int width) const
{
    const int gap = 6, w = (width - gap * (columns - 1)) / juce::jmax (1, columns), h = w * 9 / 16 + (captions ? 20 : 0), n = ((int) shots.size() + columns - 1) / columns;
    return juce::jmax (0, n * (h + gap) - gap);
}
int ShotGrid::at (juce::Point<int> p) const
{
    for (int i = 0; i < (int) shots.size(); ++i) { const auto c = cell (i); if (c.contains (p)) return i; if (c.getY() > p.y) break; }
    return -1;
}
void ShotGrid::paint (juce::Graphics& g)
{
    const auto clip = g.getClipBounds();
    for (int i = 0; i < (int) shots.size(); ++i)
    {
        auto c = cell (i);
        if (c.getBottom() < clip.getY()) continue;
        if (c.getY() > clip.getBottom()) break;
        const auto* s = app.bank.shot (shots[(size_t) i]);
        if (s == nullptr) continue;
        const bool mine = s->id == selected || marked.count (s->id) > 0;
        g.setColour (Pal::panelHi); g.fillRect (c);
        auto pic = c.withTrimmedBottom (captions ? 20 : 0);
        drawShot (g, pic, i == over && tick > 0 ? app.bank.picture (s->video, s->start + (tick * 2) % juce::jmax (1, s->length)) : app.bank.thumb (s->id));
        if (captions)
        {
            auto t = c.removeFromBottom (20).reduced (6, 0);
            g.setFont (Pal::sans (12)); g.setColour (Pal::dim);
            g.drawText (s->photo ? juce::String ("photo") : juce::String (s->length / (double) fps, 1).replaceCharacter ('.', ',') + " s", t.removeFromRight (38), juce::Justification::centredRight);
            g.setColour (Pal::text);
            g.drawFittedText (times ? clockText (toSeconds (s->start)) + (s->status == Status::ok ? juce::String() : "  " + s->reason) : (s->status == Status::ok ? app.bank.familyName (s->family) : s->reason), t, juce::Justification::centredLeft, 1, .8f);
        }
        if (s->favourite) { g.setColour (Pal::amber); g.fillEllipse (pic.toFloat().removeFromRight (16).removeFromTop (16).reduced (4)); }
        g.setColour (mine ? juce::Colours::white : (i == over ? Pal::red : Pal::edge));
        g.drawRect (cell (i), mine ? 2 : 1);
    }
}
void ShotGrid::mouseMove (const juce::MouseEvent& e)
{
    const int i = at (e.getPosition());
    if (i != over) { over = i; tick = 0; if (i >= 0) startTimerHz (12); else stopTimer(); repaint(); }
}
void ShotGrid::mouseExit (const juce::MouseEvent&) { over = -1; stopTimer(); repaint(); }
void ShotGrid::timerCallback() { ++tick; if (over >= 0) repaint (cell (over)); }
void ShotGrid::mouseDown (const juce::MouseEvent& e)
{
    const int i = at (e.getPosition());
    if (i < 0) return;
    selected = shots[(size_t) i];
    repaint();
    if (e.mods.isPopupMenu() && onMenu) onMenu (selected, e.getScreenPosition());
    else if (onMark) onMark (selected, e.mods.isShiftDown(), e.mods.isCommandDown());
    else if (onPick) onPick (selected);
}
void ShotGrid::mouseDoubleClick (const juce::MouseEvent& e) { const int i = at (e.getPosition()); if (i >= 0 && onDouble) onDouble (shots[(size_t) i]); }
void ShotGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (e.getDistanceFromDragStart() < 8 || selected < 0) return;
    if (auto* d = juce::DragAndDropContainer::findParentDragContainerFor (this))
        if (! d->isDragAndDropActive()) d->startDragging ("plan:" + juce::String (selected), this, juce::ScaledImage (app.bank.thumb (selected).rescaled (120, 68)));
}

void ShotPlayer::setShot (int id) { if (id == shot) return; shot = id; frame = 0; image = {}; if (const auto* s = app.bank.shot (id)) image = app.bank.picture (s->video, s->start); if (id >= 0) startTimerHz (fps); else stopTimer(); repaint(); }
void ShotPlayer::showFrame (int video, int f) { stopTimer(); shot = -2; image = app.bank.picture (video, f); repaint(); }
void ShotPlayer::timerCallback()
{
    if (! isShowing() || ! moving) return;
    if (const auto* s = app.bank.shot (shot); s && ! s->photo) { frame = (frame + 1) % juce::jmax (1, s->length); image = app.bank.picture (s->video, s->start + frame); repaint(); }
}
void ShotPlayer::paint (juce::Graphics& g)
{
    const auto* s = app.bank.shot (shot);
    if (s && s->photo && image.isValid()) { g.fillAll (juce::Colour (0xff060607)); g.drawImage (image, getLocalBounds().toFloat(), juce::RectanglePlacement::centred); }
    else drawShot (g, getLocalBounds(), image);
    g.setColour (Pal::edge); g.drawRect (getLocalBounds(), 1);
}

//============================================================================== frise
static constexpr int left = 78;
Timeline::Timeline (App& a, int l) : app (a), lanes (l) { startTimerHz (30); setOpaque (false); }
Timeline::~Timeline() = default;
std::vector<Timeline::Row> Timeline::rows() const
{
    std::vector<Row> r;
    int fixed = 0, n = 0;
    for (int l : { blocks, text, intensity, images, effects }) if (lanes & l) { fixed += l == images ? 0 : (l == effects ? 22 : (l == intensity ? 44 : 28)); ++n; }
    const int spare = juce::jmax (40, getHeight() - fixed - n * 5);
    const int im = (lanes & images) ? spare * 55 / 100 : 0;
    int y = 0;
    for (int l : { blocks, wave, text, intensity, images, effects })
        if (lanes & l)
        {
            const int h = l == wave ? spare - im : (l == images ? im : (l == effects ? 22 : (l == intensity ? 44 : 28)));
            r.push_back ({ l, y, h });
            y += h + 5;
        }
    return r;
}
int Timeline::idealHeight() const { return 0; }
void Timeline::showAll() { v0 = 0; v1 = juce::jmax (1.0, app.project.duration); }
double Timeline::timeAt (float x) const { return v0 + (x - left) / juce::jmax (1.0f, (float) getWidth() - left) * (v1 - v0); }
float Timeline::xAt (double t) const { return left + (float) ((t - v0) / juce::jmax (.01, v1 - v0)) * ((float) getWidth() - left); }
int Timeline::laneAt (int y) const { for (auto& r : rows()) if (y >= r.y && y < r.y + r.h) return r.lane; return 0; }
int Timeline::edgeAt (float x) const
{
    const auto& b = app.project.blocks;
    for (size_t i = 1; i < b.size(); ++i) if (std::abs (xAt (b[i].t0) - x) < 6) return (int) i;
    return -1;
}
void Timeline::refresh()
{
    if (app.project.duration != lastDuration) { lastDuration = app.project.duration; showAll(); }
    cache = {};
    repaint();
}
void Timeline::timerCallback()
{
    if (! isShowing()) return;
    const double t = app.player.position();
    if (std::abs (t - lastPlay) < .001) return;
    // la vue suit la lecture quand on est zoome
    if (app.player.playing() && drag == none && v1 - v0 < app.project.duration - .5 && (t > v1 || t < v0)) { const double w = v1 - v0; v0 = juce::jlimit (0.0, juce::jmax (0.0, app.project.duration - w), t - w * .05); v1 = v0 + w; cache = {}; repaint(); }
    const float a = xAt (lastPlay), b = xAt (t);
    lastPlay = t;
    repaint ((int) a - 3, 0, 7, getHeight());
    repaint ((int) b - 3, 0, 7, getHeight());
}
void Timeline::paint (juce::Graphics& g)
{
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (! cache.isValid() || cache.getWidth() != juce::roundToInt ((float) getWidth() * scale))
    {
        cache = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt ((float) getWidth() * scale)), juce::jmax (1, juce::roundToInt ((float) getHeight() * scale)), true);
        juce::Graphics c (cache);
        c.addTransform (juce::AffineTransform::scale (scale));
        const auto& p = app.project;
        static const std::map<int, const char*> names { { blocks, "BLOCS" }, { wave, "SON" }, { text, "TEXTE" }, { intensity, "INTENSITÉ" }, { images, "IMAGES" }, { effects, "EFFETS" } };
        for (auto& r : rows())
        {
            c.setFont (Pal::sans (12)); c.setColour (Pal::dim);
            c.drawText (tr (names.at (r.lane)), 0, r.y, left - 8, r.h, juce::Justification::centredLeft);
            const juce::Rectangle<int> area (left, r.y, getWidth() - left, r.h);
            c.setColour (r.lane == wave ? Pal::screenBack : juce::Colour (0xff0d0d0f)); c.fillRect (area);
            const juce::Graphics::ScopedSaveState s (c);
            c.reduceClipRegion (area);
            if (p.duration <= 0) continue;
            auto box = [&] (double a, double b) { return juce::Rectangle<float> (xAt (a), (float) r.y, juce::jmax (1.0f, xAt (b) - xAt (a)), (float) r.h); };
            if (r.lane == blocks)
                for (size_t i = 0; i < p.blocks.size(); ++i)
                {
                    const auto& b = p.blocks[i];
                    const auto q = box (b.t0, b.t1).withTrimmedRight (1);
                    c.setColour (blockColour (b.type)); c.fillRect (q);
                    if ((int) i == app.selectedBlock) { c.setColour (juce::Colours::white); c.drawRect (q, 2); }
                    c.setColour (blockInkIsDark (b.type) ? juce::Colour (0xff111114) : juce::Colours::white); c.setFont (Pal::sans (12.5f, true));
                    c.drawFittedText (blockName (b.type), q.toNearestInt().reduced (3, 0), juce::Justification::centred, 1, .6f);
                }
            else if (r.lane == wave)
            {
                const double beat = p.beatLength(), bar = beat * 4;
                const double step = xAt (beat) - xAt (0) > 9 ? beat : (xAt (bar) - xAt (0) > 9 ? bar : bar * 4);
                for (double t = p.firstBeat + p.barPhase * beat - (step >= bar ? 0 : p.barPhase * beat); t < p.duration; t += step)
                    if (t >= v0 && t <= v1) { c.setColour (Pal::screenEdge); c.drawVerticalLine ((int) xAt (t), (float) r.y, (float) (r.y + r.h)); }
                c.setColour (Pal::amber);
                const int w = getWidth() - left;
                for (int x = 0; x < w; x += 2)
                {
                    const int a = (int) (timeAt ((float) (left + x)) * 50), b = juce::jmax (a + 1, (int) (timeAt ((float) (left + x + 2)) * 50));
                    float m = 0;
                    for (int k = juce::jmax (0, a); k < juce::jmin ((int) p.wave.size(), b); ++k) m = juce::jmax (m, p.wave[(size_t) k]);
                    const float h = juce::jmax (1.0f, m * (float) (r.h - 6));
                    c.fillRect ((float) (left + x), (float) r.y + ((float) r.h - h) / 2, 1.4f, h);
                }
                if (xAt (beat) - xAt (0) > 5) { c.setColour (Pal::red); for (auto k : p.kicks) if (k >= v0 && k <= v1) c.fillRect (xAt (k) - 1, (float) (r.y + r.h - 5), 2.0f, 5.0f); }
            }
            else if (r.lane == text)
                for (size_t i = 0; i < p.lines.size(); ++i)
                {
                    const auto& l = p.lines[i];
                    if (l.t0 < 0) continue;
                    const auto q = box (l.t0, l.t1).reduced (1, 2);
                    const bool mine = (int) i == app.selectedLine;
                    c.setColour (l.isNote() ? juce::Colour (0xff2a1d0c) : (mine ? juce::Colour (0xff8d2a35) : juce::Colour (0xff3a1a20))); c.fillRect (q);
                    c.setColour (mine ? juce::Colours::white : (l.isNote() ? Pal::amber : Pal::red)); c.drawRect (q, 1);
                    c.setColour (juce::Colours::white); c.setFont (Pal::sans (12));
                    if (q.getWidth() > 18) c.drawFittedText (l.clean(), q.toNearestInt().reduced (4, 0), juce::Justification::centredLeft, 2, .7f);
                }
            else if (r.lane == intensity)
                for (auto& b : p.blocks)
                {
                    auto q = box (b.t0, b.t1);
                    q = q.removeFromBottom (juce::jmax (2.0f, q.getHeight() * b.intensity));
                    c.setColour (Pal::red.withAlpha (.28f)); c.fillRect (q);
                    c.setColour (Pal::red); c.fillRect (q.removeFromTop (2));
                }
            else if (r.lane == images && juce::isPositiveAndBelow (p.current, (int) p.versions.size()))
                for (auto& k : p.versions[(size_t) p.current].clips)
                {
                    const auto q = box (toSeconds (k.f0), toSeconds (k.f1));
                    if (q.getRight() < left || q.getX() > getWidth()) continue;
                    if (k.shot >= 0 && q.getWidth() >= 2) drawShot (c, q.toNearestInt(), app.bank.thumb (k.shot));
                    else { c.setColour (juce::Colours::black); c.fillRect (q); }
                    c.setColour (k.locked ? Pal::amber : juce::Colour (0xff111114)); c.drawRect (q, k.locked ? 2 : 1);
                    if (k.transition != trCut && q.getWidth() > 7)
                    {   // un passage : petit coin au debut du plan
                        juce::Path t; t.addTriangle (q.getX(), q.getBottom(), q.getX(), q.getBottom() - 9, q.getX() + 9, q.getBottom());
                        c.setColour (k.passageByHand ? Pal::amber : Pal::text.withAlpha (.75f)); c.fillPath (t);
                    }
                }
            else if (r.lane == effects)
                for (auto& b : p.blocks)
                {
                    const auto q = box (b.t0, b.t1).reduced (1, 2);
                    c.setColour (b.ownFx ? juce::Colour (0xff5a2229) : juce::Colour (0xff2f262b)); c.fillRect (q);
                    juce::StringArray n;
                    auto fx = b.ownFx ? b.fx : p.style.fx;
                    std::sort (fx.begin(), fx.end(), [] (auto& x, auto& y) { return x.amount > y.amount; });
                    for (auto& e : fx) if (e.amount > .02f && e.id != fxUnify && e.id != fxVignette && n.size() < 2) n.add (fxName (e.id));
                    c.setColour (Pal::text); c.setFont (Pal::sans (11.5f));
                    if (q.getWidth() > 40) c.drawText (n.joinIntoString (", "), q.reduced (5, 0), juce::Justification::centredLeft, true);
                }
        }
        if (p.duration <= 0) { c.setColour (Pal::dim); c.setFont (Pal::sans (15)); c.drawText (app.listening() ? tr ("J'écoute le morceau…") : tr ("Dépose un morceau ici, ou bouton Ouvrir un morceau"), getLocalBounds().withTrimmedLeft (left), juce::Justification::centred); }
    }
    g.drawImage (cache, getLocalBounds().toFloat());
}
void Timeline::paintOverChildren (juce::Graphics& g)
{
    if (app.project.duration <= 0) return;
    const float x = xAt (app.player.position());
    if (x >= left - 1) { g.setColour (juce::Colours::white); g.fillRect (x - .75f, 0.0f, 1.5f, (float) getHeight()); }
}
void Timeline::mouseMove (const juce::MouseEvent& e)
{
    const int l = laneAt (e.y);
    auto c = juce::MouseCursor::NormalCursor;
    if (l == blocks && edgeAt ((float) e.x) > 0) c = juce::MouseCursor::LeftRightResizeCursor;
    if (l == intensity) c = juce::MouseCursor::UpDownResizeCursor;
    if (l == images && onPassage && juce::isPositiveAndBelow (app.project.current, (int) app.project.versions.size())) for (auto& k : app.project.versions[(size_t) app.project.current].clips) if (k.f0 > 0 && std::abs (xAt (toSeconds (k.f0)) - (float) e.x) < 4) c = juce::MouseCursor::PointingHandCursor;
    if (l == text) for (auto& k : app.project.lines) if (k.t0 >= 0 && std::abs (xAt (k.t1) - (float) e.x) < 5) c = juce::MouseCursor::LeftRightResizeCursor;
    setMouseCursor (c);
}
void Timeline::mouseDown (const juce::MouseEvent& e)
{
    if (app.project.duration <= 0 || e.x < left) return;
    const double t = juce::jlimit (0.0, app.project.duration, timeAt ((float) e.x));
    const int l = laneAt (e.y);
    remembered = false;
    drag = seek;
    dragged = -1;
    if (l == blocks || l == intensity || l == effects)
    {
        app.selectedBlock = app.project.blockAt (t);
        if (l == blocks) { const int k = edgeAt ((float) e.x); if (k > 0) { drag = edge; dragged = k; } }
        if (l == intensity) { drag = level; dragged = app.selectedBlock; }
    }
    if (l == text)
        for (size_t i = 0; i < app.project.lines.size(); ++i)
        {
            const auto& k = app.project.lines[i];
            if (k.t0 < 0) continue;
            if (std::abs (xAt (k.t1) - (float) e.x) < 5) { drag = lineEnd; dragged = (int) i; app.selectedLine = (int) i; break; }
            if (t >= k.t0 && t < k.t1) { drag = lineMove; dragged = (int) i; grab = t - k.t0; app.selectedLine = (int) i; }
        }
    int passage = -1;
    if (l == images && juce::isPositiveAndBelow (app.project.current, (int) app.project.versions.size()))
    {   // clic entre deux plans
        const auto& c = app.project.versions[(size_t) app.project.current].clips;
        float best = 7;
        for (size_t i = 1; i < c.size(); ++i)
        {
            const float x = xAt (toSeconds (c[i].f0)), d = std::abs (x - (float) e.x);
            if (d < best && (d < 4 || xAt (toSeconds (c[i].f1)) - x > 20)) { best = d; passage = (int) i; }
        }
    }
    if (drag == seek || drag == lineMove) app.player.setPosition (passage > 0 ? toSeconds (app.project.versions[(size_t) app.project.current].clips[(size_t) passage].f0) + .005 : t);
    refresh();
    if (onSelect) onSelect();
    if (passage > 0 && onPassage) onPassage (passage);
}
void Timeline::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == none) return;
    const double t = juce::jlimit (0.0, app.project.duration, timeAt ((float) e.x));
    if (drag == seek) { app.player.setPosition (t); return; }
    if (! remembered) { if (e.getDistanceFromDragStart() < 3) return; app.remember(); remembered = true; }
    auto& p = app.project;
    if (drag == edge && juce::isPositiveAndBelow (dragged, (int) p.blocks.size()))
    {
        const double beat = p.beatLength(), s = e.mods.isAltDown() ? t : p.snapToBeat (t);
        const double k = juce::jlimit (p.blocks[(size_t) dragged - 1].t0 + beat, juce::jmax (p.blocks[(size_t) dragged - 1].t0 + beat, p.blocks[(size_t) dragged].t1 - beat), s);
        p.blocks[(size_t) dragged].t0 = p.blocks[(size_t) dragged - 1].t1 = k;
    }
    if (drag == level && juce::isPositiveAndBelow (dragged, (int) p.blocks.size()))
        for (auto& r : rows()) if (r.lane == intensity) p.blocks[(size_t) dragged].intensity = juce::jlimit (.03f, 1.0f, 1 - (float) (e.y - r.y) / (float) r.h);
    if (juce::isPositiveAndBelow (dragged, (int) p.lines.size()))
    {
        auto& k = p.lines[(size_t) dragged];
        if (drag == lineMove) { const double len = k.t1 - k.t0; k.t0 = juce::jlimit (0.0, juce::jmax (0.0, p.duration - len), t - grab); k.t1 = k.t0 + len; }
        if (drag == lineEnd) k.t1 = juce::jlimit (k.t0 + .2, p.duration, t);
    }
    cache = {};
    repaint();
}
void Timeline::mouseUp (const juce::MouseEvent&) { const bool moved = remembered; drag = none; remembered = false; if (moved) app.changed(); }
void Timeline::mouseDoubleClick (const juce::MouseEvent&) { showAll(); refresh(); }
void Timeline::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (app.project.duration <= 0) return;
    const double d = app.project.duration, span = v1 - v0;
    if (std::abs (w.deltaX) > std::abs (w.deltaY) || e.mods.isShiftDown())
    {
        const double m = -(std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY) * span * .4;
        v0 = juce::jlimit (0.0, juce::jmax (0.0, d - span), v0 + m);
        v1 = v0 + span;
    }
    else
    {
        const double t = timeAt ((float) e.x), k = std::pow (.75, w.deltaY * 4), s = juce::jlimit (juce::jmin (2.0, d), d, span * k);
        v0 = juce::jlimit (0.0, juce::jmax (0.0, d - s), t - (t - v0) * s / span);
        v1 = v0 + s;
    }
    cache = {};
    repaint();
}

//============================================================================== ecran
void Screen::show (double t, bool force)
{
    const int f = (int) (t * fps + .001), a = app.bank.cutter->arrivals;
    if (f == last && a == masks && ! force) return;      // un detourage vient d'arriver : on redessine
    last = f; masks = a;
    if (app.project.version() == nullptr) { image = {}; repaint(); return; }
    app.preview (t, frame, true, withEffects);
    frame.toImage (image);
    repaint();
}
void Screen::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff060607));
    if (image.isValid())
    {
        g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
        g.drawImage (image, getLocalBounds().toFloat(), juce::RectanglePlacement::centred);
    }
    else { g.setColour (Pal::dim); g.setFont (Pal::sans (15)); g.drawFittedText (empty, getLocalBounds().reduced (30), juce::Justification::centred, 5); }
    g.setColour (Pal::edge); g.drawRect (getLocalBounds(), 1);
}

//============================================================================== questions
void askText (const juce::String& title, const juce::String& message, const juce::String& start, std::function<void (juce::String)> done)
{
    auto* w = new juce::AlertWindow (title, message, juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("t", start);
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Annuler", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([w, done] (int r) { const auto t = w->getTextEditorContents ("t"); if (r == 1 && t.trim().isNotEmpty()) done (t.trim()); }), true);
}
void askYes (const juce::String& title, const juce::String& message, const juce::String& yes, std::function<void()> done)
{
    auto* w = new juce::AlertWindow (title, message, juce::MessageBoxIconType::NoIcon);
    w->addButton (yes, 1);
    w->addButton ("Annuler", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([done] (int r) { if (r == 1) done(); }), true);
}
}
