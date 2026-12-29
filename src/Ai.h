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

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    juce::String problem;
    std::map<juce::String, Embedding> memory;
    juce::CriticalSection lock;
};
}
