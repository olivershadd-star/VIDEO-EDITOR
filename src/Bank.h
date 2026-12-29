#pragma once
#include "Study.h"
#include "Proc.h"
#include "Scenes.h"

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
    bool usable (const Shot& s) const { return s.status != Status::rejected && s.status != Status::retired; }

    juce::Image picture (int video, int frame) const;           // image allegee, decodee
    bool frame (int video, int index, Frame& out) const;
    juce::Image thumb (int shotId);                              // vignette gardee en memoire
    static juce::File pack (const juce::File& bank, int video) { return bank.getChildFile ("Images").getChildFile (juce::String (video) + ".pfi"); }

    static void dropImages (const juce::File& bank, int video);      // images allegees et mesures d'une video
    int newVideoId() { return nextVideo++; }
    struct Arrival { Video video; Shot shot; juce::String family; };        // une scene qui arrive avec un projet emporte
    std::vector<int> adopt (const std::vector<Arrival>&, const juce::File& imagesFolder);       // rend le numero de chaque plan dans cette banque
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

    // Les scenes d'une video, dans l'ordre. Changer une coupe cree de nouveaux plans ; les anciens restent caches, pour les montages deja faits.
    std::vector<int> scenes (int video) const;
    std::vector<int> replaceScenes (int video, const std::vector<int>& gone, std::vector<Shot> born, bool remember = true);
    std::vector<int> cutScene (int shotId, int frame);           // frame : image de la video
    std::vector<int> joinScenes (const std::vector<int>& ids);
    std::vector<int> moveCut (int left, int right, int frame);
    void rejectScenes (const std::vector<int>& ids, bool reject);
    bool undoScenes();
    bool canUndoScenes() const { return ! edits.empty(); }
    static constexpr int shortestScene = 8;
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
    struct Edit { std::vector<int> born; std::vector<std::tuple<int, Status, juce::String>> before; };
    std::vector<Edit> edits;
    void remember (Edit e) { edits.push_back (std::move (e)); if (edits.size() > 60) edits.erase (edits.begin()); }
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
    int resume();                                 // reprend un import interrompu ; rend le nombre de fichiers qui restaient
    void pause (bool);
    bool paused() const { return hold; }
    void cancel();
    struct State { int done = 0, total = 0; float progress = 0; juce::String name; int failed = 0; juce::String lastError; };
    State state() const;
    bool busy() const { return working; }
    static ImportResult read (const juce::File&, int id, const juce::File& bankFolder, Ai&, const std::function<bool (float)>& progress, float sense = 0.5f);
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
    juce::StringArray unsent;                     // photos lues mais pas encore rangees dans la banque
    juce::String doing;                           // le fichier en cours, son numero, et combien de fois on l'a deja commence
    int doingId = 0;
    std::map<juce::String, int> tries;
    juce::File notebook() const { return bank.folder().getChildFile ("import en cours.json"); }
    void note();                                  // lock deja pris
    std::atomic<bool> hold { false }, working { false }, abandon { false };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
};
}
