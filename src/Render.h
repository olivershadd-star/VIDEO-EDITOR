#pragma once
#include "Fx.h"

namespace pf
{
// Sort le clip fini : les videos d'origine sont relues en pleine qualite, le montage est calcule image par image.
class RenderJob : private juce::Thread
{
public:
    struct Options { int w = 1920, h = 1080; bool text = true; juce::File out; int f0 = 0, f1 = -1; };
    struct State { bool running = false, ok = false; float progress = 0; double secondsLeft = -1; juce::String message; juce::File file; };
    RenderJob() : juce::Thread ("Rendu") {}
    ~RenderJob() override { stop(); }
    void start (const Project&, const Version&, const Bank&, const Options&);
    void stop();
    State state() const { const juce::ScopedLock sl (lock); return now; }
    bool runNow (const Project&, const Version&, const Bank&, const Options&);      // pour les essais automatiques

private:
    // Copie des seules choses utiles de la banque : l'import peut continuer pendant le rendu
    struct Source { Ai ai; Bank bank { ai }; };
    void run() override;
    bool work();
    void say (const juce::String&, float progress = -1);
    std::unique_ptr<Source> source;
    Project project;
    Version version;
    Options options;
    mutable juce::CriticalSection lock;
    State now;
    bool again = false, rough = false;          // rough : ralentis fluides demandes, mais impossibles ici
};
}
