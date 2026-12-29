#pragma once
#include "Widgets.h"

namespace pf
{
// Un reglage : nom, curseur, valeur. Double-clic = retour a zero.
class Knurl : public juce::Component
{
public:
    Knurl (const juce::String& name, float lo, float hi, const juce::String& tip = {});
    void set (float v) { if (! slider.isMouseButtonDown()) slider.setValue (v, juce::dontSendNotification); repaint(); }
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::Slider slider;
    juce::String name;
    int nameWidth = 74;
    std::function<juce::String (float)> show;
    std::function<void (float, bool)> onLive;         // valeur, premier mouvement
    std::function<void()> onEnd;
private:
    bool fresh = true;
};

// Une ligne d'effet : force, ce qu'il suit, et en depliant ses reglages propres et sa place
class FxRow : public juce::Component
{
public:
    FxRow (App&, std::function<std::vector<Fx>&()> list, int index, bool open, std::function<void()> before, std::function<void()> after);
    void paint (juce::Graphics&) override;
    void resized() override;
    static int heightFor (int id, bool open);
    std::function<void()> onLive, onOpen;
private:
    Fx* mine() { auto& l = list(); return index < (int) l.size() ? &l[(size_t) index] : nullptr; }
    App& app;
    std::function<std::vector<Fx>&()> list;
    std::function<void()> before, after;
    int index, id = 0;
    bool open;
    juce::Slider amount;
    juce::ComboBox follow;
    std::unique_ptr<Knurl> a, b;
    Btn more { "...", tr ("Les réglages de cet effet") }, up { "Monter", tr ("Cet effet passera avant le précédent") }, down { "Descendre", tr ("Cet effet passera après le suivant") }, mute { "Couper", tr ("Éteint l'effet sans perdre ses réglages") }, remove { "Enlever" };
};

// Liste d'effets avec defilement
class FxList : public juce::Component
{
public:
    FxList (App&, std::function<std::vector<Fx>&()> list, std::function<void()> before, std::function<void()> after);
    void refresh();
    void resized() override;
    std::function<void()> onLive;
private:
    App& app;
    std::function<std::vector<Fx>&()> list;
    std::function<void()> before, after;
    juce::Viewport view;
    juce::Component box;
    juce::OwnedArray<FxRow> rows;
    int opened = -1;
};

// Tous les effets, essayes sur l'image du curseur. Se pose par-dessus un ecran.
class FxCatalogue : public juce::Component, private juce::Timer
{
public:
    explicit FxCatalogue (App&);
    void open (juce::Component& over, const std::vector<Fx>& present, std::function<void (int)> onPick);
    void close();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override { if (! panel.contains (e.getPosition())) close(); }
    bool keyPressed (const juce::KeyPress& k) override { if (k == juce::KeyPress::escapeKey) { close(); return true; } return false; }
private:
    struct Grid : public juce::Component, public juce::SettableTooltipClient
    {
        explicit Grid (FxCatalogue& o) : owner (o) {}
        void paint (juce::Graphics&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override { over = -1; repaint(); }
        void mouseUp (const juce::MouseEvent&) override;
        juce::Rectangle<int> cell (int) const;
        int at (juce::Point<int>) const;
        int heightFor (int width) const;
        FxCatalogue& owner;
        int over = -1, columns = 6;
    };
    void timerCallback() override;
    void filter (const juce::String& family);
    App& app;
    Grid grid { *this };
    juce::Viewport view;
    juce::OwnedArray<Btn> families;
    Btn shut { "Fermer" };
    std::vector<int> shown;
    std::set<int> used;
    std::map<int, juce::Image> pictures;
    std::function<void (int)> pick;
    juce::Rectangle<int> panel;
    double time = 0;
    int tick = 0;
};

// Tout ce qu'on peut regler sur le plan du curseur
class TouchPanel : public juce::Component
{
public:
    explicit TouchPanel (App&);
    void show (int clip);
    void refresh();
    void openTab (int);
    int tab() const { return current; }
    void paint (juce::Graphics&) override;
    void resized() override;
    std::function<void()> onLive;                    // redessine l'image pendant le geste
    std::function<void()> onTab;
    std::function<void()> onCatalogue;
    std::function<void (double, double)> onPreview;  // joue ce morceau du clip
    std::vector<Fx>& fx();
    void addFx (int id);
    enum { frameTab, timeTab, colourTab, overTab, subjectTab, passageTab, fxTab, numTabs };
private:
    const Clip* now() const;
    const Shot* source() const { const auto* c = now(); return c ? app.bank.shot (c->shot) : nullptr; }
    Knurl& knob (int tab, const juce::String& name, float lo, float hi, const juce::String& tip, std::function<float (const Clip&)> get, std::function<void (Clip&, float)> set, std::function<juce::String (float)> text = {});
    Btn& button (int tab, const juce::String& name, const juce::String& tip, std::function<bool (const Clip&)> lit, std::function<void (Clip&)> click);
    void pasteMenu();
    struct Item { int tab; juce::Component* c; bool wide; std::function<void (const Clip&)> update; };
    App& app;
    int clip = -1, current = 0;
    juce::OwnedArray<Btn> tabs, buttons;
    juce::OwnedArray<Knurl> knobs;
    std::vector<Item> items;
    juce::ComboBox overlayMode, cutout, passage, scope;
    ShotGrid overlays;
    std::vector<int> ideas;
    int ideasFor = -2;
    FxList effects;
    std::vector<Fx> nothing;
    Btn copy { "Copier", tr ("Retient la retouche et les effets de ce plan") }, paste { "Coller", tr ("Sur ce plan, sa famille, son bloc ou tout le clip") }, reset { tr ("Remettre à zéro"), tr ("Ce plan redevient comme au tirage") }, add { "+ Ajouter un effet" }, listen { "Voir le passage" }, other { "Autres images" };
    juce::String hint;
    juce::Rectangle<int> hintArea;
    juce::int64 turn = 0;
};
}
