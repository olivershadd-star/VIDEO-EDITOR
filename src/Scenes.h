#pragma once
#include "Ai.h"
#include <thread>

namespace pf
{
struct Frame;
class Bank;
class Pack;

// Ce qu'on garde de chaque image d'une video pour savoir ou couper, sans relire la video
struct Trace
{
    static constexpr int gw = 12, gh = 7, cells = gw * gh * 3;
    float diff = 0, light = 0, sharp = 0, warm = 0;       // ecart avec l'image d'avant, puis mesures de l'image
    juce::uint8 sig[cells] {};                            // l'image en tout petit
    float cut = -1;                                       // deuxieme avis : chance que la scene finisse sur cette image ; -1, pas demande
};
using Traces = std::vector<Trace>;

Trace traceOf (const Frame&, std::vector<float>& last);     // last : memoire de l'image d'avant, vide au debut
juce::File traceFile (const juce::File& bankFolder, int video);
bool saveTraces (const juce::File&, const Traces&);
Traces loadTraces (const juce::File&);

// Deuxieme avis sur les coupes (TransNetV2) : on lui montre les images une par une
class CutEye
{
public:
    explicit CutEye (Ai& a) : ai (a), on (a.has (Ai::nCuts)) {}
    bool active() const { return on; }
    void push (const Frame&);
    void finish (Traces&);                       // ecrit l'avis dans chaque mesure
private:
    struct Tiny { std::vector<float> rgb, colours; };
    void add (std::shared_ptr<Tiny>);
    Ai& ai;
    bool on;
    int seen = 0;
    std::vector<std::shared_ptr<Tiny>> window;
    std::vector<float> said;
};

struct Scene { int start = 0, length = 0; };
// sense : 0 = peu de coupes, 0.5 = normal, 1 = beaucoup
std::vector<Scene> findScenes (const Traces&, float sense = 0.5f);
void measureShot (const Traces&, Shot&);                    // lumiere, mouvement, nettete ; ecarte les images noires ou unies
void lookAt (Pack&, Ai&, Shot&);                            // ce que l'IA voit, le sujet, le moment fort

// Redecoupe des videos deja dans la banque, et regarde les scenes coupees a la main. En arriere-plan.
class SceneWorker : private juce::Thread
{
public:
    explicit SceneWorker (Bank&);
    ~SceneWorker() override;
    void recut (const std::vector<int>& videos, float sense);
    void look (const std::vector<Shot>&);
    void cancel();
    struct State { int done = 0, total = 0; float progress = 0; juce::String name; };
    State state() const { const juce::ScopedLock sl (lock); return now; }
    bool busy() const { return working; }
    bool cutting() const { return cuts > 0; }       // un redecoupage est en cours ou attend
    std::function<void (juce::String)> onMessage;
private:
    void run() override;
    struct Job { int video = 0; float sense = .5f; juce::String name; std::vector<Shot> shots; bool cut = false; };
    void push (std::vector<Job>);
    Bank& bank;
    juce::CriticalSection lock;
    std::vector<Job> queue;
    State now;
    std::atomic<bool> working { false }, abandon { false };
    std::atomic<int> cuts { 0 };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
};

// Ecrit chaque scene dans son propre fichier video
class SceneExporter : private juce::Thread
{
public:
    struct Item { juce::String path, name; double start = 0, length = 0; };
    SceneExporter() : juce::Thread ("export des scenes") {}
    ~SceneExporter() override { abandon = true; stopThread (60000); }
    bool start (std::vector<Item>, const juce::File& folder);       // folder : cree, jamais ecrase
    void cancel() { abandon = true; }
    struct State { int done = 0, total = 0, failed = 0; juce::File folder; juce::String error; bool finished = false; };
    State state() const { const juce::ScopedLock sl (lock); return now; }
    bool busy() const { return isThreadRunning(); }
    static bool write (const Item&, const juce::File& out, juce::String& error);
private:
    void run() override;
    std::vector<Item> items;
    juce::CriticalSection lock;
    State now;
    std::atomic<bool> abandon { false };
};
}
