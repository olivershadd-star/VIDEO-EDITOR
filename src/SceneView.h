#pragma once
#include "Tools.h"

namespace pf
{
// La bande d'une video : ses images a la suite, ses coupes, ses scenes
class SceneStrip : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit SceneStrip (App& a) : app (a) { startTimerHz (25); }
    void setVideo (int id);
    void refresh();                                // les coupes ont change
    void select (const std::set<int>&, bool bring);
    void showAll();
    int cursor = 0;
    void loadPictures();
    std::function<void (int shot, bool shift, bool ctrl)> onPick;
    std::function<void (int frame)> onScrub;
    std::function<void (int left, int right, int frame)> onMoveCut;
    std::function<void (int shot, int frame)> onCut;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
private:
    void timerCallback() override { if (isShowing()) loadPictures(); }
    float xAt (double f) const { return (float) ((f - v0) / (v1 - v0) * getWidth()); }
    double frameAt (float x) const { return v0 + x / juce::jmax (1, getWidth()) * (v1 - v0); }
    void clampView();
    struct Slot { double a, b; int frame; };
    std::vector<Slot> slots() const;               // les vignettes a dessiner : chaque scene montre ses propres images
    int sceneAt (double f) const;
    int cutAt (float x) const;                     // numero de la scene a gauche de la coupe
    juce::Rectangle<int> film() const, map() const;
    App& app;
    int video = -1, total = 0;
    double v0 = 0, v1 = 1;
    std::vector<int> scenes;
    std::set<int> chosen;
    std::map<int, juce::Image> pictures;
    enum { none, scrub, cut, pan } drag = none;
    int grabbed = -1, moved = 0;
};

class VideoList : public juce::Component
{
public:
    explicit VideoList (App& a) : app (a) {}
    int selected = -1;
    std::function<void()> onPick;
    void refresh();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    App& app;
    std::vector<std::pair<int, int>> rows;         // video, nombre de scenes gardees
};

// L'ecran Scenes de la banque
class SceneView : public juce::Component, private juce::Timer
{
public:
    explicit SceneView (App&);
    void refresh();
    bool key (const juce::KeyPress&);
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::String status() const;                   // redecoupage ou export en cours, sinon vide
    float progress() const;
    void open (int video, int shot = -1);
private:
    void timerCallback() override;
    void bringInGrid (int shot);
    void pick (int shot, bool shift, bool ctrl, bool bring);
    void update();
    std::vector<int> chosenList() const;
    void after (const std::vector<int>& born, const juce::String& message);
    void cutHere();
    void join();
    void reject();
    void exportScenes (bool all);
    int here() const;                              // scene sous le curseur de la bande
    App& app;
    VideoList list;
    ShotGrid grid;
    SceneStrip strip;
    ShotPlayer play;
    juce::Viewport listView, gridView;
    Btn cutButton { "Couper ici", tr ("Coupe la scène au trait blanc de la bande (touche C, ou double-clic sur la bande)") }, joinButton { "Recoller", tr ("Réunit les scènes choisies, ou celle-ci avec la suivante (touche M)") },
        rejectButton { tr ("Écarter"), tr ("Les scènes choisies ne seront plus tirées (touche X)") }, undoButton { "Annuler", tr ("Revient sur la dernière coupe (touche Z)") }, wholeButton { "Tout voir", tr ("Toute la vidéo dans la bande") },
        recutButton { tr ("Redécouper"), tr ("Refait toutes les coupes de cette vidéo avec ce réglage") }, recutAll { "Toute la banque", tr ("Refait les coupes de toutes les vidéos avec ce réglage") }, stopButton { tr ("Arrêter") },
        exportChosen { tr ("Exporter la sélection…"), tr ("Chaque scène choisie devient un fichier vidéo") }, exportAll { tr ("Exporter toute la vidéo…"), tr ("Toutes les scènes gardées, un fichier chacune") };
    Knurl sense { "Coupes", 0, 1, tr ("À gauche peu de coupes, à droite beaucoup") };
    std::set<int> chosen;
    int anchor = -1, senseFor = -1;
    bool exporting = false;
    juce::Rectangle<int> a1, a2, a3, a4, info;
    std::unique_ptr<juce::FileChooser> chooser;
};
}
