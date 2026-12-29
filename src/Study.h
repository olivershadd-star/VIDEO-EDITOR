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
    // index : image comptee depuis le debut de la video ; nullptr tant que le masque n'est pas pret.
    // full : au rendu, l'image d'origine en pleine taille, pour un contour plus fin
    std::shared_ptr<const Frame> mask (const Shot&, double index, bool wholePhoto, const Frame* full = nullptr);
    std::atomic<bool> wait { false };
    std::atomic<int> arrivals { 0 };           // augmente quand un nouveau masque est pret
private:
    using Key = std::pair<int, int>;
    enum Kind { light, people, fine };
    Kind kindOf (const Shot&) const;
    std::shared_ptr<Frame> get (const Shot&, int key, bool whole, const Frame* full = nullptr);
    std::shared_ptr<Frame> work (Kind, int video, int shot, double index, const Frame&, bool big);
    struct Trail { int video = -1; double index = 0; int used = 0; Ai::Memory memory; };      // la suite d'images d'une personne detouree
    std::vector<Trail> trails;
    std::set<int> nobody;                      // plans ou la recherche d'une personne n'a rien donne
    std::mutex working;
    int turn = 0;
    const Bank& bank;
    std::map<Key, std::shared_ptr<Frame>> ready;
    struct Job { Key key; std::shared_ptr<Frame> image; Kind kind; int shot; };
    std::vector<Job> queue;
    std::vector<Key> order;
    std::mutex m;
    std::condition_variable go;
    std::thread worker;
    bool stop = false;
};
}
