#pragma once
#include "Model.h"
#include "Proc.h"

namespace pf
{
// Lit n'importe quel fichier son (par FFmpeg) en stereo 44,1 kHz.
void measureBands (const juce::AudioBuffer<float>&, double rate, Project&);      // force des basses et des aigus, image par image
bool readAudio (const juce::File&, juce::AudioBuffer<float>& out, juce::String& error);
// Tempo, temps, kicks, blocs et intensite. Remplit le projet.
void analyseMusic (const juce::AudioBuffer<float>&, double sampleRate, Project&);
// Refait seulement les blocs sur une grille corrigee a la main.
void rebuildGrid (Project&, double bpm);
}
