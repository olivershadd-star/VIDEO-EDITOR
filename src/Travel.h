#pragma once
#include "Bank.h"

namespace pf
{
// Emporter un projet sur une autre machine : un seul dossier avec la musique, le montage et seulement les scenes utilisees.
class Traveller : private juce::Thread
{
public:
    Traveller() : juce::Thread ("emporter") {}
    ~Traveller() override { stopThread (60000); }
    // folder : cree a l'interieur de "where", jamais ecrase
    bool start (const Project&, const Bank&, const juce::File& where);
    void cancel() { signalThreadShouldExit(); }
    struct State { bool running = false, ok = false; int done = 0, total = 0, missing = 0; juce::String error; juce::File folder; };
    State state() const { const juce::ScopedLock sl (lock); return now; }

    static bool isTravelling (const juce::File& project) { return project.getSiblingFile ("voyage.json").existsAsFile(); }
    // Arrivee : les scenes entrent dans la banque d'ici, et le projet les retrouve
    static bool unpack (const juce::File& project, Bank&, Project&, juce::String& error, int& lost);

private:
    void run() override;
    struct Item { Video video; Shot shot; juce::String family; };
    std::vector<Item> items;
    Project project;
    juce::File bankFolder;
    mutable juce::CriticalSection lock;
    State now;
};
}
