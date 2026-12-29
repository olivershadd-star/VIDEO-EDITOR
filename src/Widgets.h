#pragma once
#include "App.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace pf
{
// Couleurs de MORPHOR et MODULAR
namespace Pal
{
    const juce::Colour bg { 0xff111114 }, panel { 0xff17161a }, panelHi { 0xff1b1b20 }, line { 0xff3d3036 }, grid { 0xff2a2328 }, edge { 0xff44353a },
        text { 0xffded6c7 }, dim { 0xffa59992 }, red { 0xffe33d49 }, gold { 0xffd7b75d }, amber { 0xffffb347 }, amberLight { 0xffffd08a },
        screenBack { 0xff14100a }, screenEdge { 0xff3a2c14 }, on { 0xff342026 };
    juce::Font sans (float size, bool bold = false);
    juce::Font mono (float size, bool bold = false);
}

class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawTextEditorOutline (juce::Graphics&, int, int, juce::TextEditor&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return Pal::sans (13); }
    juce::Font getPopupMenuFont() override { return Pal::sans (14); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return Pal::sans (12.5f); }
    juce::Font getAlertWindowMessageFont() override { return Pal::sans (14); }
    juce::Font getAlertWindowTitleFont() override { return Pal::sans (17, true); }
    juce::Font getAlertWindowFont() override { return Pal::sans (13); }
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int, int) override;
};

void drawLogo (juce::Graphics&, juce::Rectangle<float>);
void drawPanel (juce::Graphics&, juce::Rectangle<int>, const juce::String& title, const juce::String& note = {});
void drawShot (juce::Graphics&, juce::Rectangle<int>, const juce::Image&);

class Btn : public juce::TextButton
{
public:
    explicit Btn (const juce::String& t = {}, const juce::String& tip = {}) { setButtonText (t); setTooltip (tip); setWantsKeyboardFocus (false); setMouseClickGrabsKeyboardFocus (false); }
    bool amber = false;
};

class Dial : public juce::Component
{
public:
    Dial (const juce::String& n, const juce::String& tip);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider slider;
    juce::String name;
};

// Grille de vignettes ; une vignette s'anime quand on passe dessus.
class ShotGrid : public juce::Component, private juce::Timer, public juce::SettableTooltipClient
{
public:
    explicit ShotGrid (App& a) : app (a) {}
    void setShots (std::vector<int> ids);
    const std::vector<int>& getShots() const { return shots; }
    int columns = 5;
    bool captions = true, times = false;           // times : l'heure de la scene a la place de sa famille
    int selected = -1;
    std::set<int> marked;                          // selection de plusieurs plans
    std::function<void (int, bool, bool)> onMark;  // plan, majuscule, ctrl
    std::function<void (int)> onPick, onDouble;
    std::function<void (int, juce::Point<int>)> onMenu;
    int heightFor (int width) const;
    juce::Rectangle<int> placeOf (int shot) const { for (size_t i = 0; i < shots.size(); ++i) if (shots[i] == shot) return cell ((int) i); return {}; }
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
private:
    void timerCallback() override;
    juce::Rectangle<int> cell (int) const;
    int at (juce::Point<int>) const;
    App& app;
    std::vector<int> shots;
    int over = -1, tick = 0;
};

// Lit un seul plan de la banque en boucle
class ShotPlayer : public juce::Component, private juce::Timer
{
public:
    explicit ShotPlayer (App& a) : app (a) {}
    void setShot (int id);
    void showFrame (int video, int frame);         // une image fixe, pendant qu'on parcourt la bande
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { moving = ! moving; }
    bool moving = true;
private:
    void timerCallback() override;
    App& app;
    int shot = -1, frame = 0;
    juce::Image image;
};

// La frise du morceau : blocs, son, texte, intensite, images, effets.
class Timeline : public juce::Component, private juce::Timer
{
public:
    enum Lane { blocks = 1, wave = 2, text = 4, intensity = 8, images = 16, effects = 32 };
    Timeline (App&, int lanes);
    ~Timeline() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    int idealHeight() const;
    void refresh();
    std::function<void()> onSelect;
    std::function<void (int)> onPassage;          // clic entre deux plans
private:
    struct Row { int lane, y, h; };
    void timerCallback() override;
    std::vector<Row> rows() const;
    double timeAt (float x) const;
    float xAt (double t) const;
    int laneAt (int y) const;
    int edgeAt (float x) const;
    void showAll();
    App& app;
    int lanes;
    double v0 = 0, v1 = 0, lastDuration = -1, lastPlay = -1;
    enum { none, seek, edge, lineMove, lineEnd, level } drag = none;
    int dragged = -1;
    double grab = 0;
    bool remembered = false;
    juce::Image cache;
};

// L'image du montage a l'endroit du curseur
class Screen : public juce::Component
{
public:
    explicit Screen (App& a) : app (a) { setOpaque (true); }
    void show (double t, bool force = false);
    void paint (juce::Graphics&) override;
    bool withEffects = true;
    juce::String empty;
    // cadrage a la souris : glisser deplace l'image, la molette zoome
    bool handles = false;
    std::function<void (float, float, bool)> onMove;      // en fractions de l'image, debut du geste
    std::function<void()> onMoved;
    std::function<void (float)> onZoom;
    void mouseDown (const juce::MouseEvent& e) override { from = e.position; first = true; }
    void mouseDrag (const juce::MouseEvent& e) override { if (! handles || ! onMove || (first && e.getDistanceFromDragStart() < 3)) return; onMove ((e.position.x - from.x) / (float) getWidth(), (e.position.y - from.y) / (float) getHeight(), first); first = false; from = e.position; }
    void mouseUp (const juce::MouseEvent&) override { if (handles && ! first && onMoved) onMoved(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { if (handles && onZoom) onZoom (w.deltaY); }
    void mouseMove (const juce::MouseEvent&) override { setMouseCursor (handles ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor); }
private:
    App& app;
    juce::Point<float> from;
    bool first = true;
    int last = -1, masks = 0;
    Frame frame;
    juce::Image image;
};

void askText (const juce::String& title, const juce::String& message, const juce::String& start, std::function<void (juce::String)>);
void askYes (const juce::String& title, const juce::String& message, const juce::String& yes, std::function<void()>);
}
