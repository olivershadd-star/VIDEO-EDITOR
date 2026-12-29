#pragma once
#include "Widgets.h"

namespace pf
{
struct Page : public juce::Component
{
    explicit Page (App& a) : app (a) {}
    virtual void refresh() = 0;
    virtual bool key (const juce::KeyPress&) { return false; }
    std::function<void (int)> go;                 // change d'ecran
    std::unique_ptr<juce::FileChooser> chooser;
    App& app;
};
std::unique_ptr<Page> makeBankPage (App&);
std::unique_ptr<Page> makeSongPage (App&);
std::unique_ptr<Page> makeMontagePage (App&);
std::unique_ptr<Page> makeStylePage (App&);
std::unique_ptr<Page> makeRenderPage (App&);
void chooseMusic (Page&);

class MainView : public juce::Component, public juce::FileDragAndDropTarget, public juce::DragAndDropContainer, private juce::ChangeListener, private juce::Timer
{
public:
    explicit MainView (App&);
    ~MainView() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray&, int, int) override;
    void showPage (int);
    void refresh();
    Page& page (int i) { return *pages[(size_t) i]; }
    void openMenu();
    void save (bool as);

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void timerCallback() override;
    App& app;
    std::vector<std::unique_ptr<Page>> pages;
    juce::OwnedArray<Btn> tabs;
    Btn projectButton { "Projet", tr ("Nouveau, ouvrir, enregistrer") }, undoButton { "Annuler", "Ctrl + Z" }, redoButton { tr ("Rétablir"), "Ctrl + Y" };
    int current = 0;
    juce::TooltipWindow tips { this, 600 };
    std::unique_ptr<juce::FileChooser> chooser;
};
}
