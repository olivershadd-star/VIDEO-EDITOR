#pragma once
#include "Common.h"

namespace pf
{
class Ai;

// La carte graphique. Chaque travail est fait par la carte, par le processeur, ou pas du tout ;
// « Tester la carte » essaie les deux, verifie que le resultat est le meme et garde le plus rapide.
class Card
{
public:
    enum Task { tRead, tSeek, tWrite, tSort, tFaces, tPeople, tFine, tCuts, tSlow, numTasks };
    enum Where { off, cpu, card };
    struct Row
    {
        int where = cpu;
        double cpuMs = -1, cardMs = -1;            // -1 : pas mesure
        juce::String method, note = {};                 // methode : le nom que FFmpeg donne a ce que sait faire la carte
    };
    static Card& get();
    static juce::String taskName (int);
    static juce::String taskHelp (int);
    static bool allows (int task, int where);

    void look();                                    // cherche la carte et relit les reglages ; sans risque si rien n'est trouve
    bool present() const;
    juce::String name() const;
    double memory() const { return giga; }
    bool tested() const { return measured; }
    Row row (int task) const;
    void choose (int task, int where);
    void failed (int task, const juce::String& why);     // la carte a lache en plein travail : le processeur prend la suite
    int where (int task) const { return row (task).where; }
    bool on (int task) const { return present() && where (task) == card; }
    juce::StringArray reading (int task) const;     // ce qu'il faut ajouter a FFmpeg avant le fichier a lire
    juce::StringArray writing() const;              // l'encodeur, et ses reglages
    juce::String writer() const { return on (tWrite) ? row (tWrite).method : juce::String ("libx264"); }

    // Le test complet. A lancer hors du fil principal. say : ce qui se passe, de 0 a 1 ; rend false pour arreter
    bool test (Ai&, const std::function<bool (const juce::String&, float)>& say);
    juce::String summary() const;
    std::map<int, double> gaps;                     // dernier test : ecart entre le resultat de la carte et celui du processeur

    void rehearse (bool);                           // essais automatiques : le processeur joue le role de la carte
    bool rehearsing() const { return fake; }

private:
    void save() const;
    juce::File file() const;
    mutable juce::CriticalSection lock;
    Row rows[numTasks];
    juce::String found;
    double giga = 0;
    bool measured = false, fake = false;
};

// Images intermediaires dessinees par RIFE : "in" et "out" sont des dossiers d'images numerotees.
bool canSmooth();
bool smoothFrames (const juce::File& in, const juce::File& out, int count, const std::function<bool()>& goOn, juce::String& error);
}
