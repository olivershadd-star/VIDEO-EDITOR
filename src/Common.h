#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_events/juce_events.h>
#include <juce_graphics/juce_graphics.h>
#include <atomic>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <vector>

// Texte francais accentue dans le code source (fichiers en UTF-8)
inline juce::String tr (const char* s) { return juce::String::fromUTF8 (s); }

namespace pf
{
constexpr int fps = 25;                 // cadence de travail et du clip final
constexpr int proxyW = 480, proxyH = 270; // image allegee de la banque et de l'apercu

inline int toFrame (double seconds) { return (int) std::lround (seconds * fps); }
inline double toSeconds (int frame) { return (double) frame / fps; }

// Emplacements : tout est a cote du programme (outils, modeles) ou dans Documents (banque, projets)
juce::File appFolder();
juce::File toolFile (const juce::String& name);
juce::File modelFolder();
juce::File userFolder();                // Documents/ANKS Labs/Picture Forge
void setUserFolderForTests (const juce::File&);
juce::File ffmpegFile();

inline juce::String clockText (double s)
{
    const int t = juce::jmax (0, (int) s);
    return juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2);
}

// Tirage au sort reproductible (memes reglages + meme numero = meme montage)
struct Dice
{
    explicit Dice (juce::int64 seed) : r (seed) {}
    float f() { return r.nextFloat(); }
    float range (float a, float b) { return a + (b - a) * r.nextFloat(); }
    int i (int n) { return n > 0 ? r.nextInt (n) : 0; }
    bool chance (float p) { return r.nextFloat() < p; }
    juce::Random r;
};
}
