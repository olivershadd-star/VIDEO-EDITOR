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
    float sense = 0.5f;                  // reglage peu / beaucoup de coupes
};
constexpr int photoLength = 1 << 20;      // une photo dure aussi longtemps qu'on veut

enum class Status { ok = 0, verify = 1, rejected = 2, retired = 3 };       // retired : ancienne coupe, gardee pour les montages deja faits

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
    // Releves de la 0.2 : ou est le sujet, quand est le moment fort, vers ou ca bouge, quelles couleurs
    bool studied = false, faces = false;
    float focusX = 0, focusY = 0, focusW = 0, focusH = 0;     // centre de -1 a 1, taille en fraction de l'image
    float dirX = 0, dirY = 0, shake = 0;                       // mouvement moyen et tremblement, en largeur d'image par image
    int best = 0;                                              // image la plus forte, comptee depuis le debut du plan
    float aspect = 16.0f / 9.0f;                               // proportions de l'image (photos)
    float low = 0, high = 1;                                   // noirs et blancs reels
    float mean[3] { .4f, 0, 0 }, dev[3] { .2f, .05f, .05f };   // lumiere, bleu, rouge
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

struct Fx { int id = 0; float amount = 0; int follow = 0; float a = -1, b = -1; bool off = false; };     // follow : 0 fixe, 1 kick, 2 intensite, 3 basses, 4 aigus ; a et b : reglages propres (-1 = valeur d'origine)
constexpr int numFollows = 5;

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
// Le style dose des sortes de passages ; le passage precis est choisi d'apres les deux images.
enum PassageKind { pkCut, pkFade, pkLight, pkBlack, pkMove, pkSignal, numKinds };
juce::String kindName (int);
enum Transition { trCut, trFade, trFlash, trBlack, trSlide,       // les cinq de la 0.1
                  trLuma, trBlur, trBurn, trRed, trSweep, trIris, trBlink, trPush, trZoom, trSpin, trWipe, trBlinds, trGlitch, trPixels, trTear, trSnow, trMelt, trShake, numTransitions };
juce::String transitionName (int);
juce::String transitionHelp (int);
int transitionKind (int);

struct Recipe
{
    float minS = 1, maxS = 4;
    int cut = cutBar;
    float weights[numKinds] { 1, 0, 0, 0, 0, 0 };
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
enum OverlayMode { ovNone, ovScreen, ovMultiply, ovInset, ovBlend, ovDifference, ovHalf, numOverlays };
juce::String overlayName (int);
enum Cutout { cuNone, cuBlack, cuBlur, cuBackdrop, cuFill, cuColour, numCutouts };
juce::String cutoutName (int);

// Mouvement de camera sur une photo
enum CameraMove { mvNone, mvIn, mvOut, mvAcross, mvBack, mvPunch, numMoves };

// Retouche d'un plan. Tout a zero : le plan est laisse tel quel.
struct Touch
{
    float zoom = 0, x = 0, y = 0, angle = 0;                   // zoom 0 a 1 (= x4), position -1 a 1, angle -1 a 1 (= 45 degres)
    float light = 0, contrast = 0, shadows = 0, highlights = 0, saturation = 0, warmth = 0, tint = 0;    // -1 a 1
    float sharp = 0, blur = 0;                                  // 0 a 1
    bool flip = false, steady = false, autoColour = false;
    int cutout = cuNone;
    bool operator== (const Touch&) const = default;
    juce::var toVar() const;
    static Touch fromVar (const juce::var&);
};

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
    bool locked = false, freeze = false, passageByHand = false;
    Touch touch;
    bool ownFx = false;
    std::vector<Fx> fx;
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
    std::vector<float> bass, treble;     // force des basses et des aigus, par 1/25 s
    std::vector<Block> blocks;
    std::vector<Line> lines;
    Style style;
    std::vector<Version> versions;
    int current = 0;
    bool showText = true;
    // Outils automatiques
    float autoColour = 0;                // correction de lumiere et de couleur, 0 a 1
    bool aimSubject = true, bestMoment = true, steadyAll = false;
    bool smoothSlow = false;             // ralentis fluides : la carte dessine les images qui manquent, au rendu
    float balance = 0.5f;                // 0 : un long film domine ; 1 : les videos courtes passent bien plus souvent
    juce::String modelPhoto;             // image dont le clip prend les couleurs
    float modelMean[3] {}, modelDev[3] {}, modelAmount = 0;
    bool wholePhotos = true;             // photos en hauteur : entieres sur fond flou, ou recadrees
    std::set<int> thrown;                // plans jetes dans ce projet

    int totalFrames() const { return toFrame (duration); }
    int blockAt (double t) const;
    double beatLength() const { return 60.0 / juce::jmax (30.0, bpm); }
    double snapToBeat (double t) const;
    float kickAt (double t) const;       // 1 au coup, puis retombe
    float followAt (int follow, double t) const;
    Version* version() { return juce::isPositiveAndBelow (current, (int) versions.size()) ? &versions[(size_t) current] : nullptr; }
    juce::var toVar() const;
    static Project fromVar (const juce::var&);
    bool save (const juce::File&) const;
    static bool load (const juce::File&, Project&);
};

//============================================================================== Effets
enum FxId { fxUnify, fxBW, fxContrast, fxCold, fxRed, fxGrain, fxLines, fxDistort, fxShake, fxZoom, fxStutter, fxTrails, fxNegative, fxPixels, fxVignette,      // 0.1
            fxDuo, fxFaded, fxTinted, fxSolar, fxPoster, fxThreshold, fxKeep, fxHeat, fxNight, fxGlow, fxSoft, fxMotionBlur, fxZoomBlur, fxCrisp, fxEdges, fxRelief,
            fxSplit, fxWave, fxMirror, fxKaleido, fxLens, fxTunnel, fxTurn, fxTiles, fxBroken, fxSort, fxDots, fxDither, fxScratch, fxLeak, fxStrobe, fxBars, fxFog, fxSnow, fxInterlace, numFx };
struct FxInfo { const char *name, *family, *help, *a, *b; float da, db; };       // a, b : noms des deux reglages (nullptr : aucun), da, db : valeurs d'origine
const FxInfo& fxInfo (int);
juce::StringArray fxFamilies();
juce::String fxName (int);
juce::String fxHelp (int);
inline float fxA (const Fx& f) { return f.a < 0 ? fxInfo (f.id).da : f.a; }
inline float fxB (const Fx& f) { return f.b < 0 ? fxInfo (f.id).db : f.b; }
juce::String followName (int);

juce::var embeddingToVar (const Embedding&);
Embedding embeddingFromVar (const juce::var&);
}
