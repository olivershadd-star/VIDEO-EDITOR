#pragma once
#include "Bank.h"

namespace pf
{
// Partage le travail entre les coeurs du processeur, ligne par ligne.
class Crew
{
public:
    static Crew& get();
    void rows (int count, const std::function<void (int, int)>&);
private:
    Crew();
    ~Crew();
    struct Impl;
    std::unique_ptr<Impl> impl;
};

// Fabrique une image du clip final. Le meme code sert a l'apercu et au rendu : ce que tu vois est ce que tu auras.
class Compositor
{
public:
    // Donne l'image numero "index" de la portion demandee (0 = premiere image lue). layer distingue les images superposees.
    struct Ask { int layer; int shot; int start; int span; bool reverse; int index; };
    using Fetch = std::function<const Frame* (const Ask&)>;

    void render (const Project&, const Version&, const Bank&, int frame, int w, int h, const Fetch&, Frame& out, bool withText);
    void forget() { lastFrame = -10; }
    static int span (const Shot&, int offset, int length, float speed);
    static std::vector<Fx> fxAt (const Project&, double t);

private:
    struct Now { float amount[numFx] {}; float kick = 0, intensity = 0; double t = 0; int frame = 0; };
    bool layer (const Clip&, int clipIndex, bool overlay, const Bank&, const Now&, int w, int h, const Fetch&, Frame& out);
    void grade (Frame&, const Now&);
    void finish (Frame&, const Now&);
    static void text (Frame&, const Project&, double t);
    Frame a, b, over, trail;
    int lastFrame = -10;
};
}
