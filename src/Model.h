#pragma once
#include "Common.h"

namespace pf
{
using Embedding = std::vector<float>;   // 512 nombres : le "sens" d'une image ou d'une phrase
inline float dot (const Embedding& a, const Embedding& b)
{
    if (a.size() != b.size()) return 0.0f;
    float s = 0;
    for (size_t i = 0; i < a.size(); ++i) s += a[i] * b[i];
    return s;
}
inline void normalise (Embedding& e)
{
    const float n = std::sqrt (dot (e, e));
    if (n > 1.0e-9f) for (auto& v : e) v /= n;
}

//============================================================================== Banque
struct Video
{
    int id = 0;
    juce::String path, name;
    double duration = 0;
    float cx = 0, cy = 0, cw = 1, ch = 1;   // partie utile (bandes noires enlevees), en fractions
    int frames = 0;
    bool photo = false;
};
constexpr int photoLength = 1 << 20;      // une photo dure aussi longtemps qu'on veut

enum class Status { ok = 0, verify = 1, rejected = 2 };

struct Shot
{
    int id = 0, video = 0, start = 0, length = 0;    // en images de la video, a 25 par seconde
    float light = 0, motion = 0, sharp = 0, warmth = 0;
    int family = -1;
    float confidence = 0;
    bool byHand = false, favourite = false, photo = false;
    Status status = Status::ok;
    juce::String reason;
    Embedding meaning;
    int middle() const { return start + length / 2; }
};

struct Family
{
    int id = 0;
    juce::String name;
    bool byHand = false;
    Embedding centre;
};

//============================================================================== Morceau
enum BlockType { bIntro, bVerse, bRise, bChorus, bDrop, bBreak, bBridge, bEnd, numBlockTypes };
juce::String blockName (int);
juce::Colour blockColour (int);
bool blockInkIsDark (int);

struct Fx { int id = 0; float amount = 0; int follow = 0; };     // follow : 0 fixe, 1 kick, 2 intensite

struct Block
{
    double t0 = 0, t1 = 0;
    int type = bVerse;
    float intensity = 0.5f;
    bool ownFx = false;
    std::vector<Fx> fx;
};

struct Line
{
    juce::String text;
    double t0 = -1, t1 = -1;             // -1 : pas encore calee
    int shot = -1, family = -1;          // choix faits a la main
    bool isNote() const { return text.startsWithChar ('(') || text.startsWithChar ('#'); }
    juce::String clean() const { return text.trimCharactersAtStart ("(#").replace ("(note)", "", true).replaceCharacters ("()", "  ").replace ("note  ", "", true).trim(); }
};

//============================================================================== Style
enum CutOn { cutFree, cutKick, cutBeat, cutBar, cutFourBars, cutAccelerate, numCutOn };
juce::String cutName (int);
enum Transition { trCut, trFade, trFlash, trBlack, trSlide, numTransitions };
juce::String transitionName (int);

struct Recipe
{
    float minS = 1, maxS = 4;
    int cut = cutBar;
    float weights[numTransitions] { 1, 0, 0, 0, 0 };
    float motion = 0.5f;                 // energie voulue
};

enum Knob { kRandom, kSpeed, kReturns, kText, kOverlay, kBlack, kPhotos, numKnobs };
juce::String knobName (int);

struct Style
{
    juce::String name;
    Recipe recipes[numBlockTypes];
    float knobs[numKnobs] { 0.45f, 0.5f, 0.3f, 0.8f, 0.3f, 0.1f, 0.5f };
    std::vector<Fx> fx;
    bool factory = false;
    juce::var toVar() const;
    static Style fromVar (const juce::var&);
};
std::vector<Style> factoryStyles();

//============================================================================== Montage
enum OverlayMode { ovNone, ovScreen, ovMultiply, ovInset };

// Mouvement de camera sur une photo
enum CameraMove { mvNone, mvIn, mvOut, mvAcross, mvBack, mvPunch, numMoves };

struct Clip
{
    int f0 = 0, f1 = 0;                  // place dans le clip final, en images
    int shot = -1;                       // -1 : noir
    int offset = 0;                      // depart dans le plan
    float speed = 1;
    bool reverse = false, mirror = false;
    float zoom = 1;
    int move = mvNone;                   // photos seulement
    float moveAmount = 0, aimX = 0, aimY = 0; // force, et point vise de -1 a 1
    int transition = trCut, transitionFrames = 0;
    int overlay = ovNone, overlayShot = -1, overlayOffset = 0;
    float overlayAmount = 0;
    bool locked = false;
    juce::String why;
    int length() const { return f1 - f0; }
};

struct Version
{
    juce::String name;
    juce::int64 seed = 0;
    int flavour = 0;                     // 0 equilibree, 1 plus de surprises, 2 plus nerveuse
    std::vector<Clip> clips;
    bool kept = false;
};

struct Project
{
    juce::String name { "Sans titre" };
    juce::String audio;
    double duration = 0;
    double bpm = 120, firstBeat = 0;
    int barPhase = 0;
    std::vector<double> kicks;
    std::vector<float> wave;             // crete par 1/50 s
    std::vector<Block> blocks;
    std::vector<Line> lines;
    Style style;
    std::vector<Version> versions;
    int current = 0;
    bool showText = true;
    bool wholePhotos = true;             // photos en hauteur : entieres sur fond flou, ou recadrees
    std::set<int> thrown;                // plans jetes dans ce projet

    int totalFrames() const { return toFrame (duration); }
    int blockAt (double t) const;
    double beatLength() const { return 60.0 / juce::jmax (30.0, bpm); }
    double snapToBeat (double t) const;
    float kickAt (double t) const;       // 1 au coup, puis retombe
    Version* version() { return juce::isPositiveAndBelow (current, (int) versions.size()) ? &versions[(size_t) current] : nullptr; }
    juce::var toVar() const;
    static Project fromVar (const juce::var&);
    bool save (const juce::File&) const;
    static bool load (const juce::File&, Project&);
};

//============================================================================== Effets
enum FxId { fxUnify, fxBW, fxContrast, fxCold, fxRed, fxGrain, fxLines, fxDistort, fxShake, fxZoom, fxStutter, fxTrails, fxNegative, fxPixels, fxVignette, numFx };
juce::String fxName (int);
juce::String fxHelp (int);
juce::String followName (int);

juce::var embeddingToVar (const Embedding&);
Embedding embeddingFromVar (const juce::var&);
}
