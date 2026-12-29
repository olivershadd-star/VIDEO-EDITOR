#pragma once
#include "Study.h"
#include "Proc.h"

namespace pf
{
// Une image brute, bleu-vert-rouge, sans marge : le format commun a l'apercu et au rendu.
struct Frame
{
    int w = 0, h = 0;
    std::vector<juce::uint8> px;
    void size (int ww, int hh) { w = ww; h = hh; px.resize ((size_t) (ww * hh * 3)); }
    void black() { std::fill (px.begin(), px.end(), (juce::uint8) 0); }
    juce::uint8* row (int y) { return px.data() + (size_t) (y * w * 3); }
    const juce::uint8* row (int y) const { return px.data() + (size_t) (y * w * 3); }
    juce::Image toImage() const;
    void toImage (juce::Image&) const;
    static Frame from (const juce::Image&);
};

// Filtre FFmpeg commun a l'import et au rendu : meme cadrage des deux cotes.
juce::String frameFilter (const Video&, int w, int h);

void prepareAi (Ai&);     // charge l'IA et son vocabulaire (a appeler hors du fil principal)

// Photos : lecture de n'importe quel format, a la bonne taille pour un ecran w x h, redressee.
bool readPhoto (const juce::File&, int w, int h, Frame& out, juce::String& error);
// Photo en hauteur posee entiere sur elle-meme floutee ; les autres sont rendues telles quelles.
void photoCanvas (Frame&, int w, int h, bool whole);
Frame resized (const Frame&, juce::Rectangle<int> part, int w, int h);

struct ImportResult
{
    Video video;
    std::vector<Shot> shots;
    juce::String error;
};

class Bank : public juce::ChangeBroadcaster
{
public:
    explicit Bank (Ai&);
    juce::File folder() const;
    void load();
    bool save() const;

    std::vector<Video> videos;
    std::vector<Shot> shots;
    std::vector<Family> families;

    const Shot* shot (int id) const;
    Shot* shot (int id);
    const Video* video (int id) const;
    Family* family (int id);
    const Family* family (int id) const;
    juce::String familyName (int id) const;
    int countIn (int family) const;
    int countStatus (Status) const;
    bool usable (const Shot& s) const { return s.status != Status::rejected; }

    juce::Image picture (int video, int frame) const;           // image allegee, decodee
    bool frame (int video, int index, Frame& out) const;
    juce::Image thumb (int shotId);                              // vignette gardee en memoire
    static juce::File pack (const juce::File& bank, int video) { return bank.getChildFile ("Images").getChildFile (juce::String (video) + ".pfi"); }

    int newVideoId() { return nextVideo++; }
    void add (ImportResult&&);
    void addMany (std::vector<ImportResult>&&);
    void removeVideo (int id);
    void sortIntoFamilies (bool everything);
    int createFamily (const juce::String& name);
    void renameFamily (int id, const juce::String& name);
    void mergeFamily (int from, int into);
    void moveShot (int shotId, int family);
    void setStatus (int shotId, Status, const juce::String& reason = {});
    void changed (bool alsoSave = true);
    int relink (const juce::File& folder);                       // retrouve les videos deplacees
    int missing() const;
    void reindex() { rebuildIndex(); }

    struct Hit { int shot; float score; };
    std::vector<Hit> search (const juce::String& phrase, int family = -1, int maximum = 400) const;
    Ai& ai;
    const std::vector<juce::Point<float>>& steady (const Shot&) const;     // de combien deplacer chaque image du plan pour qu'il ne tremble plus
    std::shared_ptr<Cutter> cutter { std::make_shared<Cutter> (*this) };
    int study (const std::vector<Shot>&);                        // reprend les releves faits en arriere-plan

private:
    int nextVideo = 1, nextShot = 1, nextFamily = 1;
    std::map<int, size_t> index;
    std::map<int, juce::Image> thumbs;
    struct Reader { std::unique_ptr<juce::FileInputStream> in; std::vector<juce::int64> at; };
    mutable std::map<int, Reader> readers;
    mutable std::map<int, std::vector<juce::Point<float>>> paths;
    void rebuildIndex();
    void sortByLook (std::vector<Shot*>&);
};

// Import en arriere-plan : coupe les videos en plans, fabrique les images allegees, demande a l'IA ce qu'elle voit.
class Importer : private juce::Thread
{
public:
    explicit Importer (Bank&);
    ~Importer() override;
    void add (const juce::StringArray& files);
    void pause (bool);
    bool paused() const { return hold; }
    void cancel();
    struct State { int done = 0, total = 0; float progress = 0; juce::String name; int failed = 0; juce::String lastError; };
    State state() const;
    bool busy() const { return working; }
    static ImportResult read (const juce::File&, int id, const juce::File& bankFolder, Ai&, const std::function<bool (float)>& progress);
    static ImportResult readStill (const juce::File&, int id, const juce::File& bankFolder, Ai&);
    static bool isVideo (const juce::File&);
    static bool isPhoto (const juce::File&);
    static bool accepts (const juce::File& f) { return isVideo (f) || isPhoto (f); }

private:
    void run() override;
    Bank& bank;
    juce::CriticalSection lock;
    juce::StringArray queue;
    State now;
    std::atomic<bool> hold { false }, working { false }, abandon { false };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
};
}
