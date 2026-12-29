#pragma once
#include "Ai.h"
#include <condition_variable>
#include <mutex>
#include <thread>

namespace pf
{
struct Frame;
class Bank;

// Lit les images allegees d'un fichier de la banque, sans passer par la banque (utilisable hors du fil principal)
class Pack
{
public:
    explicit Pack (const juce::File&);
    bool frame (int index, Frame&);
    int count() const { return (int) at.size() - 1; }
private:
    std::unique_ptr<juce::FileInputStream> in;
    std::vector<juce::int64> at { 0 };
};

// Ou est le sujet, quand est le moment fort, dans quel sens ca bouge, est-ce que ca tremble, quelles couleurs
void studyShot (Pack&, Ai&, Shot&);
void studyColours (const Frame&, Shot&);
// Deplacement de l'image entre a et b, en largeurs d'image
juce::Point<float> globalMove (const Frame& a, const Frame& b);

// Le sujet detoure d'un plan. A l'ecran le calcul se fait en arriere-plan ; au rendu, on attend.
class Cutter
{
public:
    explicit Cutter (const Bank& b) : bank (b) {}
    ~Cutter();
    std::shared_ptr<const Frame> mask (const Shot&, int index, bool wholePhoto);     // index : image comptee depuis le debut de la video ; nullptr tant qu'il n'est pas pret
    std::atomic<bool> wait { false };
    std::atomic<int> arrivals { 0 };           // augmente quand un nouveau masque est pret
private:
    using Key = std::pair<int, int>;
    std::shared_ptr<Frame> get (const Shot&, int key, bool whole);
    const Bank& bank;
    std::map<Key, std::shared_ptr<Frame>> ready;
    std::vector<std::pair<Key, std::shared_ptr<Frame>>> queue;
    std::vector<Key> order;
    std::mutex m;
    std::condition_variable go;
    std::thread worker;
    bool stop = false;
};
}
