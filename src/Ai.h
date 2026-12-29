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

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    juce::String problem;
    std::map<juce::String, Embedding> memory;
    juce::CriticalSection lock;
};
}
