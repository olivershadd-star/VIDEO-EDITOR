#pragma once
#include "Engine.h"
#include "Music.h"
#include "Render.h"
#include "Card.h"
#include "Travel.h"
#include <thread>

namespace pf
{
// Joue le morceau et donne l'heure a l'image.
class Player : private juce::AudioIODeviceCallback
{
public:
    Player();
    ~Player() override;
    void open();                                 // ouvre la carte son (au premier besoin)
    void setAudio (juce::AudioBuffer<float>&&);
    const juce::AudioBuffer<float>& audio() const { return buffer; }
    void play (bool);
    bool playing() const { return running; }
    double position() const { return pos.load() / 44100.0; }
    void setPosition (double s) { pos = juce::jlimit (0.0, (double) juce::jmax (0, buffer.getNumSamples() - 1), s * 44100.0); }
    void setLoop (double a, double b) { loopA = a * 44100.0; loopB = b * 44100.0; }
    void setSpeed (double v) { speed = v; }
    double length() const { return buffer.getNumSamples() / 44100.0; }

private:
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* d) override { rate = d->getCurrentSampleRate(); }
    void audioDeviceStopped() override {}
    juce::AudioDeviceManager device;
    juce::AudioBuffer<float> buffer;
    juce::SpinLock swap;
    std::atomic<bool> running { false };
    std::atomic<double> pos { 0 }, loopA { 0 }, loopB { 0 }, speed { 1 };
    double rate = 44100;
    bool opened = false;
};

// Tout l'etat du programme, partage par les cinq ecrans.
class App : public juce::ChangeBroadcaster, private juce::Timer
{
public:
    App();
    ~App() override;

    Ai ai;
    Bank bank { ai };
    Importer importer { bank };
    SceneWorker scenes { bank };
    SceneExporter exporter;
    Project project;
    Player player;
    RenderJob job;
    Traveller traveller;
    void carry (const juce::File& where);        // emporte le projet dans un dossier cree la
    // Test de la carte, en arriere-plan
    void testCard();
    void stopCardTest() { cardStop = true; }
    struct CardTest { bool running = false; juce::String message; float progress = 0; };
    CardTest cardTest() const { const juce::ScopedLock sl (cardLock); return cardNow; }
    std::vector<Style> styles;

    // Projet
    void newProject();
    void openProject (const juce::File&);
    bool saveProject (const juce::File&);
    juce::File projectFile;
    juce::File projectsFolder() const { return userFolder().getChildFile ("Projets"); }
    juce::File safetyFile() const { return projectsFolder().getChildFile ("Reprise automatique.pforge"); }
    void openMusic (const juce::File&);
    bool listening() const { return analysing; }
    void remember();                             // avant chaque geste : permet d'annuler
    void undo();
    void redo();
    void changed();                              // apres chaque geste
    bool dirty = false;

    // Montage
    void drawVersions();                         // trois versions neuves
    void redrawAll();
    void redrawBlock (int block);
    void redrawClip (int clip);
    void lockClip (int clip, bool);
    void throwClip (int clip);
    void replaceClip (int clip, int shot);
    int clipAt (double t) const;
    // Retouche d'un plan. "start" : retenir l'etat d'avant (une fois par geste)
    void editClip (int clip, const std::function<void (Clip&)>&, bool start = true, bool finished = true);
    void moveCut (int clip, int halfBeats);          // avance ou recule la fin de ce plan
    void copyTouch (int clip);
    bool hasCopy() const { return copied != nullptr; }
    enum PasteOn { onClip, onFamily, onBlock, onAll };
    int pasteTouch (int clip, PasteOn);
    bool setModelPhoto (const juce::File&);      // le clip prend les couleurs de cette image
    void catalogue (double t, int id, Frame&);     // cette image avec un seul effet, en petit
    bool canDraw() const { return project.duration > 1 && std::any_of (bank.shots.begin(), bank.shots.end(), [this] (auto& s) { return bank.usable (s); }); }
    void preview (double t, Frame&, bool text = true, bool effects = true, int w = proxyW, int h = proxyH);

    // Styles
    void reloadStyles();
    void saveStyle (const juce::String& name);
    void deleteStyle (const juce::String& name);
    juce::File stylesFolder() const { return userFolder().getChildFile ("Styles"); }

    int selectedLine = -1, selectedBlock = -1, selectedShot = -1;
    void say (const juce::String&);
    juce::String message;
    std::function<void()> onMessage;
    bool aiChecked = false;

private:
    mutable juce::CriticalSection cardLock;
    CardTest cardNow;
    std::atomic<bool> cardStop { false };
    bool carrying = false;
    void timerCallback() override;
    std::vector<Project> past, future;
    Compositor compositor;
    struct Held { int video = -1, index = -1; bool whole = true; Frame frame; };
    std::map<int, Held> held;
    bool analysing = false;
    int sinceSafety = 0;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    std::vector<std::thread> helpers;
    std::unique_ptr<Clip> copied;
    void studyOldShots();                        // releves de la 0.2 sur les plans deja importes
    std::shared_ptr<std::atomic<bool>> closing = std::make_shared<std::atomic<bool>> (false);
    Compositor sampler;
    const Frame* held_ (const Compositor::Ask&);
};
}
