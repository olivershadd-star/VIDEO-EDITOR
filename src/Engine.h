#pragma once
#include "Bank.h"

namespace pf
{
// Le monteur : place les images du texte, decoupe les trous selon la recette du bloc, tire les images, pose passages et superpositions.
class Engine
{
public:
    Engine (const Bank& b, const Project& p) : bank (b), project (p) {}

    // Fabrique [f0, f1[ ; ce qui est verrouille ou en dehors est garde tel quel.
    Version make (juce::int64 seed, int flavour, const Version* base = nullptr, int f0 = 0, int f1 = -1) const;
    void rerollClip (Version&, int clip, juce::int64 seed, bool avoidCurrent) const;
    void redoPassage (Version&, int clip, juce::int64 seed) const;
    std::vector<int> alternatives (const Version&, int clip, int count) const;
    std::vector<int> suggestions (const juce::String& phrase, int count, juce::int64 turn) const;     // la derniere est une surprise
    void place (Clip&, int shot, Dice&) const;                    // met ce plan dans cette case
    static juce::String check (const Bank&, const Project&, const Version&, juce::StringArray& good, juce::StringArray& watch);
    static juce::String flavourName (int);

private:
    struct Cell { int f0, f1; int line = -1; bool fixed = false; Clip clip; bool burst = false; };
    struct Memory { std::map<int, int> last, uses; };
    struct Pool { std::vector<const Shot*> shots; std::vector<float> energy, chance; float longest = 0, longestFilm = 0; int photos = 0; };
    Pool pool() const;
    std::vector<float> scores (const Pool&, int f0, int f1, const juce::String& phrase, const Shot* before, const Shot* after, const Memory&, const float* knobs) const;
    int pick (const Pool&, const std::vector<float>&, float randomness, Dice&) const;
    void film (Clip&, const Shot&, Dice&) const;                  // choisit le mouvement de camera d'une photo
    int passageFor (int kind, const Clip& before, const Clip& now, int type, Dice&) const;      // le passage qui convient a ces deux images
    void chooseTransition (std::vector<Clip>&, int index, Dice&) const;
    void aim (Clip&, const Shot&, Dice&) const;                   // garde le sujet dans le cadre
    int nextCut (int from, int limit, const float* knobs, Dice&) const;
    void dress (std::vector<Clip>&, int first, int last, const float* knobs, const Pool&, Dice&) const;
    int lineAt (int frame) const;
    const Bank& bank;
    const Project& project;
};
}
