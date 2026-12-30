#pragma once
#include "Model.h"

namespace pf
{
// L'oeil du programme : transforme une image ou une phrase en 512 nombres comparables entre eux.
// Tourne sur le processeur, sans internet. Modele : CLIP ViT-B/32 et son texte multilingue.
class Ai
{
public:
    Ai();
    ~Ai();
    bool load (const juce::File& folder);
    bool ready() const;
    juce::String error() const { return problem; }
    Embedding image (const juce::uint8* bgr, int w, int h, int stride);
    Embedding text (const juce::String&);
    std::vector<juce::int64> tokens (const juce::String&) const;
    // Visages et detourage : deux petits modeles a part, utiles meme si le reste manque
    bool loadEyes (const juce::File& folder);
    bool seesFaces() const;
    bool cuts() const;
    struct Face { float x, y, w, h, score; };                   // en fractions de l'image, x et y au centre
    std::vector<Face> faces (const juce::uint8* bgr, int w, int h, int stride);
    static constexpr int maskW = 160, maskH = 90;
    bool mask (const juce::uint8* bgr, int w, int h, int stride, std::vector<juce::uint8>& out);      // le sujet en blanc

    // Depuis la 0.3 : detourages fins. grand : pour le rendu ; l'image rendue fait ow x oh
    enum Net { nVision, nText, nFace, nCut, nPeople, nFine, nCuts, numNets };
    bool folderHas (int net) const;
    bool has (int net) const;                                   // le modele est la, et la carte ou le processeur s'en charge
    struct Memory { std::vector<float> r[4]; bool started = false; };       // ce que le detourage des personnes retient d'une image a l'autre
    bool people (const juce::uint8* bgr, int w, int h, int stride, bool big, Memory&, std::vector<juce::uint8>& out, int& ow, int& oh);
    bool subject (const juce::uint8* bgr, int w, int h, int stride, bool big, std::vector<juce::uint8>& out, int& ow, int& oh);
    // Changements de scene : 100 images de 48 x 27 (rouge, vert, bleu, plan par plan) et la ressemblance de leurs couleurs (100 x 101)
    static constexpr int cutWindow = 100, cutAround = 101;
    bool cutsIn (std::vector<float>& pictures, std::vector<float>& colours, std::vector<float>& out);

    void arrange();                                             // remet chaque modele la ou "Tester la carte" l'a place
    struct Bench { double cpuMs = -1, cardMs = -1; bool cardOk = false, missing = false; double gap = -1; juce::String why; };      // gap : ecart entre les deux resultats, en part du total
    Bench bench (int cardTask, bool withCard);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    juce::String problem;
    juce::File folder;
    std::map<juce::String, Embedding> memory;
    juce::CriticalSection lock;
};
}
