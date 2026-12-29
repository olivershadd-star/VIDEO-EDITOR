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
    struct Ask { int layer; int shot; int start; int span; bool reverse; int index; double exact = 0; bool smooth = false; };      // exact : position entre deux images, pour les ralentis fluides
    static bool wantsSmooth (const Project& p, const Clip& c, const Shot& s) { return p.smoothSlow && ! s.photo && ! c.freeze && c.speed < .93f; }
    using Fetch = std::function<const Frame* (const Ask&)>;

    void render (const Project&, const Version&, const Bank&, int frame, int w, int h, const Fetch&, Frame& out, bool withText);
    void forget() { lastFrame = -10; }
    static int span (const Shot&, int offset, int length, float speed);
    static std::vector<Fx> fxAt (const Project&, double t);
    static std::vector<Fx> fxFor (const Project&, const Clip*, double t);       // reglages du plan, sinon du bloc, sinon du style
    static bool needsOverlay (const Clip& c) { return c.overlayShot >= 0 && (c.overlay != ovNone || c.touch.cutout == cuBackdrop || c.touch.cutout == cuFill); }

private:
    struct Now { float amount[numFx] {}, a[numFx] {}, b[numFx] {}; float kick = 0; double t = 0; int frame = 0; std::vector<Fx> chain; };
    Now nowFor (const Project&, const Clip*, int frame) const;
    bool layer (const Project&, const Clip&, int clipIndex, bool overlay, const Bank&, const Now&, int w, int h, const Fetch&, Frame& out);
    void whole (const Project&, const Clip&, int clipIndex, const Bank&, const Now&, int w, int h, const Fetch&, Frame& out);
    static void grade (Frame&, const Now&);
    static void finish (Frame&, const Now&);
    void trails (Frame&, const Now&);
    void chain (Frame&, const Now&, bool withTrails, const std::function<void (Frame&)>& light);
    static void tone (Frame&, const Project&, const Clip&, const Shot&);
    static void text (Frame&, const Project&, double t);
    Frame a, over, trail, cut;
    int lastFrame = -10;
    bool trailed = false;
};
}
