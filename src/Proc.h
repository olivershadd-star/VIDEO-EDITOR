#pragma once
#include "Common.h"

namespace pf
{
// Lance un outil (FFmpeg) sans fenetre noire, avec lecture de sa sortie et/ou ecriture dans son entree.
class Proc
{
public:
    enum Mode { read = 1, write = 2, readErrors = 4 };
    Proc() = default;
    ~Proc();
    bool start (const juce::StringArray& args, int mode);
    int readSome (void* dest, int maxBytes);          // 0 = fini
    bool readFully (void* dest, size_t bytes);
    bool writeFully (const void* data, size_t bytes);
    void closeWrite();
    int wait();                                        // code de sortie
    bool finished (int ms);                            // attend un peu ; vrai quand l'outil a fini
    void kill();
    static juce::String runForText (const juce::StringArray& args, bool errors, int* exitCode = nullptr);

private:
    void closeRead();
    bool running = false;
   #if JUCE_WINDOWS
    void *process = nullptr, *readEnd = nullptr, *writeEnd = nullptr;
   #else
    int pid = -1, readEnd = -1, writeEnd = -1;
   #endif
    JUCE_DECLARE_NON_COPYABLE (Proc)
};
}
