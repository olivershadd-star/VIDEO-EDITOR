#include "Pages.h"
#include "SceneView.h"
#include "Tools.h"

namespace pf
{
static constexpr int gap = 8, titleH = 30, bh = 26;
static juce::String secs (float v) { return juce::String (v, v < 1 ? 2 : 1).replaceCharacter ('.', ','); }

void chooseMusic (Page& p)
{
    p.chooser = std::make_unique<juce::FileChooser> ("Choisis ton morceau", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg;*.m4a");
    p.chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [&p] (const juce::FileChooser& c) { if (c.getResult().existsAsFile()) p.app.openMusic (c.getResult()); });
}

//============================================================================== 1. BANQUE
class FamilyList : public juce::Component, public juce::DragAndDropTarget
{
public:
    explicit FamilyList (App& a) : app (a) {}
    // -1 tout, -2 a verifier, -3 ecartes, sinon numero de famille
    int selected = -1, over = -9;
    std::function<void()> onPick;
    std::function<void (int, juce::Point<int>)> onMenu;
    std::vector<int> ids;
    void refresh()
    {
        ids = { -1 };
        std::vector<std::pair<int, int>> f;
        for (auto& x : app.bank.families) f.push_back ({ -app.bank.countIn (x.id), x.id });
        std::sort (f.begin(), f.end());
        for (auto& x : f) ids.push_back (x.second);
        if (std::find (ids.begin(), ids.end(), selected) == ids.end() && selected >= 0) selected = -1;
        setSize (getWidth(), juce::jmax (1, (int) ids.size() * 38));
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        for (size_t i = 0; i < ids.size(); ++i)
        {
            const int id = ids[i];
            auto r = juce::Rectangle<int> (0, (int) i * 38, getWidth(), 34);
            const bool on = id == selected;
            g.setColour (on ? juce::Colour (0xff3a1a20) : (id == over ? Pal::on : Pal::panelHi)); g.fillRect (r);
            g.setColour (on || id == over ? Pal::red : Pal::grid); g.drawRect (r, 1);
            const auto pic = r.removeFromLeft (58).reduced (1);
            const Shot* best = nullptr;
            int n = 0;
            for (auto& s : app.bank.shots)
                if (app.bank.usable (s) && (id == -1 || s.family == id)) { ++n; if (best == nullptr || s.confidence > best->confidence) best = &s; }
            if (best) drawShot (g, pic, app.bank.thumb (best->id));
            r.reduce (8, 0);
            g.setFont (Pal::sans (12)); g.setColour (Pal::dim);
            g.drawText (juce::String (n), r.removeFromRight (34), juce::Justification::centredRight);
            g.setFont (Pal::sans (13.5f)); g.setColour (Pal::text);
            g.drawFittedText (id == -1 ? tr ("Toute la banque") : app.bank.familyName (id), r, juce::Justification::centredLeft, 1, .75f);
        }
    }
    int at (int y) const { const int i = y / 38; return juce::isPositiveAndBelow (i, (int) ids.size()) ? ids[(size_t) i] : -9; }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = at (e.y);
        if (i == -9) return;
        selected = i;
        repaint();
        if (onPick) onPick();
        if (e.mods.isPopupMenu() && i >= 0 && onMenu) onMenu (i, e.getScreenPosition());
    }
    bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("plan:"); }
    void itemDragMove (const SourceDetails& d) override { over = at (d.localPosition.y); repaint(); }
    void itemDragExit (const SourceDetails&) override { over = -9; repaint(); }
    void itemDropped (const SourceDetails& d) override
    {
        const int f = at (d.localPosition.y);
        over = -9;
        if (f >= 0) { app.bank.moveShot (d.description.toString().fromFirstOccurrenceOf (":", false, false).getIntValue(), f); app.say (tr ("Plan rangé dans ") + app.bank.familyName (f)); }
        repaint();
    }
private:
    App& app;
};

class BankPage : public Page, private juce::Timer
{
public:
    explicit BankPage (App& a) : Page (a), list (a), grid (a), play (a), scenes (a)
    {
        addAndMakeVisible (byFamily); addAndMakeVisible (byScene); addChildComponent (scenes);
        byFamily.setToggleState (true, juce::dontSendNotification);
        byFamily.onClick = [this] { showScenes (false); };
        byScene.onClick = [this] { showScenes (true); };
        grid.onDouble = [this] (int id) { if (const auto* s = app.bank.shot (id); s && ! s->photo) { showScenes (true); scenes.open (s->video, id); } };
        for (auto* c : std::initializer_list<juce::Component*> { &listView, &gridView, &search, &play, &dark, &calm, &wild, &fresh, &onlyFilms, &onlyPhotos, &verify, &rejected, &addFamily, &sort, &addFiles, &addFolder, &pause, &stop, &find, &family, &heart, &reject, &original })
            addAndMakeVisible (c);
        listView.setViewedComponent (&list, false); listView.setScrollBarsShown (true, false); listView.setScrollBarThickness (8);
        gridView.setViewedComponent (&grid, false); gridView.setScrollBarsShown (true, false); gridView.setScrollBarThickness (10);
        search.setTextToShowWhenEmpty (tr ("Chercher avec tes mots : un visage dans le noir…"), Pal::dim.withAlpha (.7f));
        search.setFont (Pal::sans (15)); search.setIndents (10, 6);
        search.onTextChange = [this] { startTimer (350); };
        search.onEscapeKey = [this] { search.clear(); show(); };
        for (auto* b : { &dark, &calm, &wild, &fresh }) { b->setClickingTogglesState (true); b->onClick = [this] { show(); }; }
        onlyFilms.setClickingTogglesState (true); onlyPhotos.setClickingTogglesState (true);
        onlyFilms.onClick = [this] { if (onlyFilms.getToggleState()) onlyPhotos.setToggleState (false, juce::dontSendNotification); show(); };
        onlyPhotos.onClick = [this] { if (onlyPhotos.getToggleState()) onlyFilms.setToggleState (false, juce::dontSendNotification); show(); };
        list.onPick = [this] { show(); };
        list.onMenu = [this] (int id, juce::Point<int>) { familyMenu (id); };
        grid.onPick = [this] (int id) { app.selectedShot = id; details(); };
        grid.onMenu = [this] (int id, juce::Point<int>) { shotMenu (id); };
        verify.onClick = [this] { list.selected = -2; list.repaint(); show(); };
        rejected.onClick = [this] { list.selected = -3; list.repaint(); show(); };
        addFamily.onClick = [this] { askText ("Nouvelle famille", tr ("Écris un nom simple : l'IA s'en sert pour y ranger les prochains plans."), {}, [this] (juce::String n) { list.selected = app.bank.createFamily (n); refresh(); }); };
        sort.onClick = [this]
        {
            app.bank.sortIntoFamilies (true);
            app.bank.changed();
            app.say (tr ("Familles refaites. Celles que tu as nommées et les plans que tu as déplacés n'ont pas bougé."));
        };
        addFiles.onClick = [this] { choose (false); };
        addFolder.onClick = [this] { choose (true); };
        pause.onClick = [this] { app.importer.pause (! app.importer.paused()); };
        stop.onClick = [this] { app.importer.cancel(); };
        find.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> (tr ("Dans quel dossier sont les fichiers ?"), juce::File::getSpecialLocation (juce::File::userHomeDirectory));
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& c)
            { if (c.getResult().isDirectory()) { const int n = app.bank.relink (c.getResult()); app.say (juce::String (n) + tr (" fichier(s) retrouvé(s)")); refresh(); } });
        };
        family.onChange = [this] { if (app.selectedShot >= 0 && family.getSelectedId() > 0) { const auto* s = app.bank.shot (app.selectedShot); if (s && s->family != family.getSelectedId() - 1) app.bank.moveShot (app.selectedShot, family.getSelectedId() - 1); } };
        family.setTextWhenNothingSelected (tr ("Ranger dans…"));
        heart.setClickingTogglesState (true);
        heart.onClick = [this] { if (auto* s = app.bank.shot (app.selectedShot)) { s->favourite = heart.getToggleState(); app.bank.changed(); } };
        reject.onClick = [this]
        {
            if (const auto* s = app.bank.shot (app.selectedShot))
            {
                if (s->status == Status::rejected || s->status == Status::verify) app.bank.setStatus (s->id, Status::ok);
                else app.bank.setStatus (s->id, Status::rejected, tr ("écarté par toi"));
                if (app.bank.shot (app.selectedShot)->family < 0) { app.bank.shot (app.selectedShot)->byHand = false; app.bank.sortIntoFamilies (false); app.bank.changed(); }
            }
        };
        original.onClick = [this] { if (const auto* s = app.bank.shot (app.selectedShot)) if (const auto* v = app.bank.video (s->video)) juce::File (v->path).revealToUser(); };
        startTimer (10);
    }
    bool key (const juce::KeyPress& k) override { return inScenes && scenes.key (k); }
    void showScenes (bool on)
    {
        inScenes = on;
        byFamily.setToggleState (! on, juce::dontSendNotification); byScene.setToggleState (on, juce::dontSendNotification);
        for (auto* c : std::initializer_list<juce::Component*> { &listView, &gridView, &search, &play, &dark, &calm, &wild, &fresh, &onlyFilms, &onlyPhotos, &verify, &rejected, &addFamily, &sort, &family, &heart, &reject, &original }) c->setVisible (! on);
        scenes.setVisible (on);
        refresh();
        repaint();
        if (auto* p = getParentComponent(); p && isShowing()) p->grabKeyboardFocus();
    }
    void choose (bool folder)
    {
        chooser = std::make_unique<juce::FileChooser> (folder ? tr ("Choisis un dossier de vidéos et de photos") : tr ("Choisis des vidéos et des photos"), juce::File::getSpecialLocation (juce::File::userMoviesDirectory),
                                                       folder ? juce::String() : juce::String ("*.mp4;*.mov;*.mkv;*.webm;*.avi;*.m4v;*.wmv;*.flv;*.mpg;*.mpeg;*.mts;*.m2ts;*.ts;*.ogv;*.3gp;*.gif;*.jpg;*.jpeg;*.png;*.webp;*.bmp;*.tif;*.tiff;*.avif"));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | (folder ? juce::FileBrowserComponent::canSelectDirectories : (juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems)),
                              [this] (const juce::FileChooser& c) { juce::StringArray f; for (auto& x : c.getResults()) f.add (x.getFullPathName()); app.importer.add (f); });
    }
    void familyMenu (int id)
    {
        juce::PopupMenu m, into;
        for (auto& f : app.bank.families) if (f.id != id) into.addItem (1000 + f.id, f.name);
        m.addItem (1, tr ("Renommer…"));
        m.addSubMenu ("Fusionner avec", into);
        m.showMenuAsync ({}, [this, id] (int r)
        {
            if (r == 1) askText ("Renommer la famille", {}, app.bank.familyName (id), [this, id] (juce::String n) { app.bank.renameFamily (id, n); });
            if (r >= 1000) { app.bank.mergeFamily (id, r - 1000); list.selected = r - 1000; refresh(); }
        });
    }
    void shotMenu (int id)
    {
        const auto* s = app.bank.shot (id);
        if (s == nullptr) return;
        juce::PopupMenu m, into;
        for (auto& f : app.bank.families) into.addItem (1000 + f.id, f.name, true, f.id == s->family);
        m.addSubMenu ("Ranger dans", into);
        m.addItem (1, s->favourite ? tr ("Enlever le coup de cœur") : tr ("Coup de cœur"));
        m.addItem (2, s->status == Status::rejected ? "Reprendre ce plan" : tr ("Écarter ce plan"));
        m.addSeparator();
        m.addItem (3, s->photo ? tr ("Enlever cette photo de la banque…") : tr ("Enlever toute cette vidéo de la banque…"));
        const int video = s->video;
        m.showMenuAsync ({}, [this, id, video] (int r)
        {
            auto* q = app.bank.shot (id);
            if (q == nullptr) return;
            if (r == 1) { q->favourite = ! q->favourite; app.bank.changed(); }
            if (r == 2) app.bank.setStatus (id, q->status == Status::rejected ? Status::ok : Status::rejected, q->status == Status::rejected ? juce::String() : tr ("écarté par toi"));
            if (r == 3) askYes (tr ("Enlever ce fichier ?"), tr ("Ses plans quittent la banque. Ton fichier d'origine n'est pas effacé."), "Enlever", [this, video] { app.bank.removeVideo (video); });
            if (r >= 1000) app.bank.moveShot (id, r - 1000);
        });
    }
    void timerCallback() override
    {
        if (isTimerRunning() && getTimerInterval() == 350) { startTimer (200); show(); return; }
        startTimer (200);
        const auto s = app.importer.state();
        const bool busy = app.importer.busy();
        juce::String t = busy ? (app.importer.paused() ? "En pause : " : (app.ai.ready() ? tr ("L'IA regarde : ") : "Lecture : ")) + s.name + "   (" + juce::String (juce::jmin (s.done + 1, s.total)) + " sur " + juce::String (s.total) + ")"
                              : countText() + (s.failed > 0 ? tr (".  Fichier refusé : ") + s.lastError : juce::String())
                                    + (! app.aiChecked ? tr (".  L'IA se réveille…") : (app.ai.ready() ? juce::String() : tr (".  IA absente")));
        float p = busy ? ((float) s.done + s.progress) / (float) juce::jmax (1, s.total) : 0;
        if (const auto other = scenes.status(); ! busy && other.isNotEmpty()) { t = other; p = scenes.progress(); }
        if (t != status || std::abs (p - progress) > .002f) { status = t; progress = p; repaint (bar); }
        pause.setEnabled (busy); stop.setEnabled (busy);
        pause.setButtonText (app.importer.paused() ? "Reprendre" : "Pause");
    }
    juce::String countText() const
    {
        int photos = 0;
        for (auto& v : app.bank.videos) photos += v.photo;
        const int films = (int) app.bank.videos.size() - photos;
        int plans = 0;
        for (auto& s : app.bank.shots) plans += ! s.photo && s.status != Status::retired;
        return juce::String (films) + tr (films > 1 ? " vidéos (" : " vidéo (") + juce::String (plans) + tr (" scènes), ") + juce::String (photos) + (photos > 1 ? " photos" : " photo");
    }
    void show()
    {
        std::set<int> used;
        if (fresh.getToggleState() && app.project.version()) for (auto& c : app.project.version()->clips) used.insert (c.shot);
        std::vector<int> ids;
        if (list.selected <= -2) { for (auto& s : app.bank.shots) if (s.status == (list.selected == -2 ? Status::verify : Status::rejected)) ids.push_back (s.id); }
        else for (auto& h : app.bank.search (search.getText(), list.selected, search.getText().trim().isEmpty() ? 5000 : 120)) ids.push_back (h.shot);
        ids.erase (std::remove_if (ids.begin(), ids.end(), [&] (int id)
        {
            const auto* s = app.bank.shot (id);
            return (onlyFilms.getToggleState() && s->photo) || (onlyPhotos.getToggleState() && ! s->photo) || (dark.getToggleState() && s->light > .3f) || (calm.getToggleState() && s->motion > .35f) || (wild.getToggleState() && s->motion < .45f) || used.count (id) > 0;
        }), ids.end());
        grid.setShots (ids);
        grid.selected = app.selectedShot;
        layoutGrid();
        details();
        verify.setToggleState (list.selected == -2, juce::dontSendNotification);
        rejected.setToggleState (list.selected == -3, juce::dontSendNotification);
        repaint();
    }
    void details()
    {
        const auto* s = app.bank.shot (app.selectedShot);
        play.setShot (s ? s->id : -1);
        family.clear (juce::dontSendNotification);
        for (auto& f : app.bank.families) family.addItem (f.name, f.id + 1);
        if (s && s->family >= 0) family.setSelectedId (s->family + 1, juce::dontSendNotification);
        for (auto* c : std::initializer_list<juce::Component*> { &family, &heart, &reject, &original }) c->setEnabled (s != nullptr);
        heart.setToggleState (s && s->favourite, juce::dontSendNotification);
        reject.setButtonText (s && s->status != Status::ok ? "Garder" : tr ("Écarter"));
        repaint();
    }
    void refresh() override
    {
        if (inScenes) { scenes.refresh(); find.setVisible (app.bank.missing() > 0); return; }
        list.refresh();
        verify.setButtonText (tr ("À vérifier : ") + juce::String (app.bank.countStatus (Status::verify)));
        rejected.setButtonText (tr ("Écartés : ") + juce::String (app.bank.countStatus (Status::rejected)));
        find.setVisible (app.bank.missing() > 0);
        show();
    }
    void layoutGrid()
    {
        const int w = gridView.getWidth() - 12;
        grid.columns = juce::jlimit (3, 9, w / 185);
        grid.setSize (w, juce::jmax (gridView.getHeight(), grid.heightFor (w)));
    }
    void resized() override
    {
        auto r = getLocalBounds();
        bar = r.removeFromBottom (42);
        r.removeFromBottom (gap);
        auto b = bar.reduced (8);
        addFiles.setBounds (b.removeFromLeft (100)); b.removeFromLeft (6);
        addFolder.setBounds (b.removeFromLeft (100)); b.removeFromLeft (14);
        byFamily.setBounds (b.removeFromLeft (82)); b.removeFromLeft (4);
        byScene.setBounds (b.removeFromLeft (76)); b.removeFromLeft (6);
        stop.setBounds (b.removeFromRight (70)); b.removeFromRight (6);
        pause.setBounds (b.removeFromRight (82)); b.removeFromRight (6);
        find.setBounds (b.removeFromRight (150));
        scenes.setBounds (r);
        a1 = r.removeFromLeft (232); r.removeFromLeft (gap);
        a3 = r.removeFromRight (290); r.removeFromRight (gap);
        a2 = r;
        auto l = a1.reduced (10).withTrimmedTop (titleH - 8);
        auto low = l.removeFromBottom (bh * 2 + 6);
        auto x = low.removeFromTop (bh);
        verify.setBounds (x.removeFromLeft (x.getWidth() / 2 - 3)); x.removeFromLeft (6); rejected.setBounds (x);
        low.removeFromTop (6);
        addFamily.setBounds (low.removeFromLeft (low.getWidth() / 2 - 3)); low.removeFromLeft (6); sort.setBounds (low);
        l.removeFromBottom (8);
        listView.setBounds (l);
        list.setSize (l.getWidth() - 10, list.getHeight());
        auto c = a2.reduced (10).withTrimmedTop (titleH - 8);
        auto top = c.removeFromTop (30);
        for (auto* q : { &fresh, &wild, &calm, &dark, &onlyPhotos, &onlyFilms }) { q->setBounds (top.removeFromRight (q == &fresh ? 84 : (q == &dark || q == &onlyFilms || q == &onlyPhotos ? 62 : 54))); top.removeFromRight (q == &dark ? 14 : 4); }
        search.setBounds (top);
        c.removeFromTop (8);
        gridView.setBounds (c);
        layoutGrid();
        auto d = a3.reduced (10).withTrimmedTop (titleH - 8);
        play.setBounds (d.removeFromTop (d.getWidth() * 9 / 16));
        infoArea = d.removeFromTop (150);
        family.setBounds (d.removeFromTop (28)); d.removeFromTop (6);
        auto e = d.removeFromTop (bh);
        heart.setBounds (e.removeFromLeft (e.getWidth() / 2 - 3)); e.removeFromLeft (6); reject.setBounds (e);
        d.removeFromTop (6);
        original.setBounds (d.removeFromTop (bh));
    }
    void paintBar (juce::Graphics& g)
    {
        drawPanel (g, bar, {});
        auto b = bar.withTrimmedLeft (398).withTrimmedRight (find.isVisible() ? 330 : 176);
        if (progress > 0) { auto l = b.removeFromBottom (12).withTrimmedBottom (7).toFloat(); g.setColour (Pal::grid); g.fillRect (l); g.setColour (Pal::red); g.fillRect (l.withWidth (l.getWidth() * juce::jlimit (0.0f, 1.0f, progress))); }
        g.setColour (Pal::text); g.setFont (Pal::sans (13)); g.drawFittedText (status, b, juce::Justification::centredLeft, 1, .8f);
    }
    void paint (juce::Graphics& g) override
    {
        if (inScenes) { paintBar (g); return; }
        drawPanel (g, a1, "FAMILLES", app.ai.ready() ? tr ("trouvées par l'IA") : juce::String());
        drawPanel (g, a2, list.selected == -2 ? tr ("À VÉRIFIER") : (list.selected == -3 ? tr ("ÉCARTÉS") : "PLANS"), juce::String (grid.getShots().size()) + " plans   |   glisse une vignette sur une famille pour la ranger");
        drawPanel (g, a3, "LE PLAN CHOISI");
        paintBar (g);
        if (app.bank.shots.empty())
        {
            g.setColour (Pal::dim); g.setFont (Pal::sans (16));
            g.drawFittedText (tr ("La banque est vide.\n\nDépose ici des vidéos, des photos ou un dossier entier, même en vrac.\nTout sera trié et rangé tout seul.\nTes fichiers d'origine ne sont jamais modifiés."), a2.reduced (40), juce::Justification::centred, 8);
        }
        if (const auto* s = app.bank.shot (app.selectedShot))
        {
            auto i = infoArea.withTrimmedTop (8);
            g.setFont (Pal::sans (13, true)); g.setColour (Pal::text);
            g.drawFittedText (s->status == Status::ok ? app.bank.familyName (s->family) + (s->byHand ? tr ("  (rangé par toi)") : (s->meaning.empty() ? juce::String() : tr ("  (IA sûre à ") + juce::String (juce::roundToInt (s->confidence * 100)) + " %)")) : (s->status == Status::verify ? tr ("À vérifier : ") : tr ("Écarté : ")) + s->reason, i.removeFromTop (18), juce::Justification::centredLeft, 1, .75f);
            g.setFont (Pal::sans (12)); g.setColour (Pal::dim);
            if (const auto* v = app.bank.video (s->video)) g.drawFittedText (v->photo ? v->name + ", photo" : v->name + ", " + tr ("à ") + clockText (toSeconds (s->start)) + ", dure " + secs ((float) toSeconds (s->length)) + " s", i.removeFromTop (18), juce::Justification::centredLeft, 1, .7f);
            i.removeFromTop (6);
            const std::pair<const char*, float> m[] { { "Lumière", s->light }, { "Mouvement", s->motion }, { "Netteté", s->sharp } };
            for (auto& q : m)
            {
                if (s->photo && q.first[0] == 'M') continue;
                auto l = i.removeFromTop (20);
                g.setColour (Pal::dim); g.drawText (tr (q.first), l.removeFromLeft (80), juce::Justification::centredLeft);
                g.setColour (Pal::text); g.drawText (juce::String (juce::roundToInt (q.second * 100)), l.removeFromRight (30), juce::Justification::centredRight);
                const auto f = l.reduced (4, 8).toFloat();
                g.setColour (Pal::grid); g.fillRect (f); g.setColour (Pal::amber); g.fillRect (f.withWidth (f.getWidth() * juce::jlimit (0.0f, 1.0f, q.second)));
            }
        }
    }
private:
    FamilyList list;
    ShotGrid grid;
    ShotPlayer play;
    juce::Viewport listView, gridView;
    juce::TextEditor search;
    Btn onlyFilms { tr ("Vidéos"), tr ("Ne montre que les plans vidéo") }, onlyPhotos { "Photos", "Ne montre que les photos" }, dark { "Sombre" }, calm { "Calme" }, wild { tr ("Agité") }, fresh { tr ("Pas utilisé"), tr ("Cache les plans déjà présents dans le montage") }, verify { {}, tr ("Plans flous, écrans de texte possibles, ou sur lesquels l'IA hésite") }, rejected { {}, tr ("Images noires, doublons, génériques. Rien n'est effacé.") },
        addFamily { "+ Famille" }, sort { "Reclasser", tr ("Refait les familles automatiques. Ce que tu as nommé ou déplacé ne bouge pas.") }, addFiles { "+ Fichiers", tr ("Vidéos et photos") }, addFolder { "+ Dossier" }, pause { "Pause" }, stop { "Stop" }, find { tr ("Retrouver les fichiers"), tr ("Des fichiers d'origine ont changé de place") },
        heart { tr ("Coup de cœur"), tr ("Ce plan sera choisi plus souvent") }, reject { tr ("Écarter") }, original { tr ("Montrer le fichier d'origine") };
    juce::ComboBox family;
    SceneView scenes;
    Btn byFamily { "Familles", tr ("Les scènes rangées par ce qu'elles montrent") }, byScene { tr ("Scènes"), tr ("Vidéo par vidéo : voir et corriger le découpage") };
    bool inScenes = false;
    juce::Rectangle<int> a1, a2, a3, bar, infoArea;
    juce::String status;
    float progress = 0;
};

//============================================================================== 2. MORCEAU
class LineList : public juce::Component
{
public:
    explicit LineList (App& a) : app (a) {}
    std::function<void()> onPick;
    int next = -1;
    void refresh() { setSize (getWidth(), juce::jmax (1, (int) app.project.lines.size() * 28)); repaint(); }
    void paint (juce::Graphics& g) override
    {
        for (size_t i = 0; i < app.project.lines.size(); ++i)
        {
            const auto& l = app.project.lines[i];
            auto r = juce::Rectangle<int> (0, (int) i * 28, getWidth(), 25);
            const bool on = (int) i == app.selectedLine;
            g.setColour (on ? juce::Colour (0xff5a2229) : juce::Colour (0xff0d0d0f)); g.fillRect (r);
            g.setColour ((int) i == next ? Pal::amber : (on ? Pal::red : Pal::grid)); g.drawRect (r, 1);
            g.setFont (Pal::mono (12.5f, true)); g.setColour (l.t0 >= 0 ? Pal::amber : Pal::dim);
            g.drawText (l.t0 >= 0 ? clockText (l.t0) : "--:--", r.removeFromLeft (52).withTrimmedLeft (8), juce::Justification::centredLeft);
            if (l.shot >= 0) { drawShot (g, r.removeFromRight (42).reduced (1), app.bank.thumb (l.shot)); }
            g.setFont (Pal::sans (13.5f)); g.setColour (l.isNote() ? Pal::amberLight : Pal::text);
            g.drawFittedText (l.text, r.reduced (4, 0), juce::Justification::centredLeft, 1, .75f);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = e.y / 28;
        if (! juce::isPositiveAndBelow (i, (int) app.project.lines.size())) return;
        app.selectedLine = i;
        if (app.project.lines[(size_t) i].t0 >= 0) app.player.setPosition (app.project.lines[(size_t) i].t0);
        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu m;
            m.addItem (1, "Enlever du morceau", app.project.lines[(size_t) i].t0 >= 0);
            m.addItem (2, tr ("Oublier l'image choisie"), app.project.lines[(size_t) i].shot >= 0);
            m.showMenuAsync ({}, [this, i] (int r) { if (r == 0 || ! juce::isPositiveAndBelow (i, (int) app.project.lines.size())) return; app.remember(); auto& l = app.project.lines[(size_t) i]; if (r == 1) l.t0 = l.t1 = -1; else l.shot = -1; app.changed(); });
        }
        repaint();
        if (onPick) onPick();
    }
private:
    App& app;
};

class SongPage : public Page, private juce::Timer
{
public:
    explicit SongPage (App& a) : Page (a), time (a, Timeline::blocks | Timeline::wave | Timeline::text | Timeline::intensity), lines (a), grid (a)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &time, &open, &play, &cut, &join, &analyse, &tempo, &half, &twice, &shift, &editor, &apply, &tap, &slow, &undoTap, &again, &lineView, &grid, &other, &free, &clear }) addAndMakeVisible (c);
        for (int i = 0; i < numBlockTypes; ++i)
        {
            auto* b = types.add (new Btn (blockName (i)));
            addAndMakeVisible (b);
            b->onClick = [this, i] { if (auto* q = block()) { if (q->type == i) return; app.remember(); block()->type = i; app.changed(); } };
        }
        open.onClick = [this] { chooseMusic (*this); };
        play.onClick = [this] { app.player.setLoop (0, 0); app.player.play (! app.player.playing()); };
        cut.onClick = [this]
        {
            auto& p = app.project;
            const double t = p.snapToBeat (app.player.position());
            const int i = p.blockAt (t + .01);
            if (i < 0 || t - p.blocks[(size_t) i].t0 < p.beatLength() || p.blocks[(size_t) i].t1 - t < p.beatLength()) { app.say (tr ("Place le curseur au milieu d'un bloc pour le couper")); return; }
            app.remember();
            auto b = p.blocks[(size_t) i];
            b.t0 = t;
            p.blocks[(size_t) i].t1 = t;
            p.blocks.insert (p.blocks.begin() + i + 1, b);
            app.selectedBlock = i + 1;
            app.changed();
        };
        join.onClick = [this]
        {
            auto& p = app.project;
            const int i = app.selectedBlock;
            if (i < 0 || i + 1 >= (int) p.blocks.size()) return;
            app.remember();
            p.blocks[(size_t) i].t1 = p.blocks[(size_t) i + 1].t1;
            p.blocks.erase (p.blocks.begin() + i + 1);
            app.changed();
        };
        analyse.onClick = [this] { if (app.project.audio.isNotEmpty()) app.openMusic (juce::File (app.project.audio)); };
        tempo.setInputRestrictions (7, "0123456789.,"); tempo.setJustification (juce::Justification::centred); tempo.setFont (Pal::mono (14, true)); tempo.setColour (juce::TextEditor::textColourId, Pal::amber);
        tempo.onReturnKey = tempo.onFocusLost = [this] { const double v = tempo.getText().replaceCharacter (',', '.').getDoubleValue(); if (v >= 30 && v <= 300 && std::abs (v - app.project.bpm) > .004) setTempo (v); };
        half.onClick = [this] { setTempo (app.project.bpm / 2); };
        twice.onClick = [this] { setTempo (app.project.bpm * 2); };
        shift.onClick = [this] { app.remember(); app.project.barPhase = (app.project.barPhase + 1) % 4; app.changed(); };
        editor.setMultiLine (true); editor.setReturnKeyStartsNewLine (true); editor.setFont (Pal::sans (14)); editor.setIndents (8, 6);
        editor.setTextToShowWhenEmpty (tr ("Colle ici ton texte, une phrase par ligne.\n\nPour une simple indication, mets-la entre parenthèses :\n(tout noir)\n(foule qui saute)"), Pal::dim.withAlpha (.7f));
        apply.onClick = [this] { applyText(); };
        tap.amber = true;
        tap.onClick = [this] { tapLine(); };
        slow.setClickingTogglesState (true);
        slow.onClick = [this] { app.player.setSpeed (slow.getToggleState() ? .7 : 1); };
        undoTap.onClick = [this]
        {
            int i = nextLine() < 0 ? (int) app.project.lines.size() - 1 : nextLine() - 1;
            if (i < 0) return;
            app.remember();
            auto& l = app.project.lines[(size_t) i];
            app.player.setPosition (juce::jmax (0.0, l.t0 - 3));
            l.t0 = l.t1 = -1;
            app.changed();
        };
        again.onClick = [this] { if (app.project.lines.empty()) return; app.remember(); for (auto& l : app.project.lines) l.t0 = l.t1 = -1; app.player.setPosition (0); app.changed(); };
        lineView.setViewedComponent (&lines, false); lineView.setScrollBarsShown (true, false); lineView.setScrollBarThickness (8);
        lines.onPick = [this] { turn = 0; suggest(); };
        time.onSelect = [this] { turn = 0; refreshButtons(); lines.repaint(); suggest(); };
        grid.columns = 2;
        grid.onPick = [this] (int id) { if (auto* l = line()) { if (l->shot == id) return; app.remember(); line()->shot = id; app.say (tr ("Image choisie. Elle sera posée au prochain tirage.")); app.changed(); } };
        other.onClick = [this] { ++turn; suggest(); };
        free.onClick = [this] { if (auto* l = line(); l && l->shot >= 0) { app.remember(); line()->shot = -1; app.changed(); } };
        clear.onClick = [this] { go (0); };
        startTimerHz (12);
    }
    Block* block() { return juce::isPositiveAndBelow (app.selectedBlock, (int) app.project.blocks.size()) ? &app.project.blocks[(size_t) app.selectedBlock] : nullptr; }
    Line* line() { return juce::isPositiveAndBelow (app.selectedLine, (int) app.project.lines.size()) ? &app.project.lines[(size_t) app.selectedLine] : nullptr; }
    int nextLine() const { for (size_t i = 0; i < app.project.lines.size(); ++i) if (app.project.lines[i].t0 < 0) return (int) i; return -1; }
    void setTempo (double v) { if (v < 30 || v > 300 || app.project.duration <= 0) return; app.remember(); rebuildGrid (app.project, v); app.changed(); }
    void applyText()
    {
        juce::StringArray t;
        t.addLines (editor.getText());
        t.trim();
        t.removeEmptyStrings();
        app.remember();
        auto old = app.project.lines;
        app.project.lines.clear();
        size_t from = 0;
        for (auto& s : t)
        {
            Line l;
            l.text = s;
            for (size_t i = from; i < old.size(); ++i) if (old[i].text == s) { l = old[i]; from = i + 1; break; }       // les phrases deja calees gardent leur place
            app.project.lines.push_back (l);
        }
        app.selectedLine = -1;
        app.changed();
        app.say (tr ("Texte prêt. Lance la lecture et appuie sur Espace au début de chaque phrase."));
        apply.giveAwayKeyboardFocus();
        editor.giveAwayKeyboardFocus();
    }
    void tapLine()
    {
        const int i = nextLine();
        if (i < 0) return;
        if (! app.player.playing()) { app.player.play (true); return; }
        if (i == 0 || app.project.lines[(size_t) i - 1].t0 >= 0) app.remember();
        const double t = app.player.position();
        auto& ls = app.project.lines;
        if (i > 0 && ls[(size_t) i - 1].t0 >= 0 && ls[(size_t) i - 1].t0 < t) ls[(size_t) i - 1].t1 = juce::jlimit (ls[(size_t) i - 1].t0 + .3, juce::jmax (ls[(size_t) i - 1].t0 + .3, t), ls[(size_t) i - 1].t0 + 1.2 + ls[(size_t) i - 1].clean().length() * .16);
        ls[(size_t) i].t0 = t;
        ls[(size_t) i].t1 = juce::jmin (app.project.duration, t + 1.2 + ls[(size_t) i].clean().length() * .16);
        app.selectedLine = i;
        app.changed();
    }
    bool key (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::spaceKey && nextLine() >= 0) { tapLine(); return true; }
        return false;
    }
    void suggest()
    {
        const auto* l = line();
        const auto phrase = l ? l->clean() : juce::String();
        std::vector<int> ids;
        if (l && ! app.bank.shots.empty()) { ids = Engine (app.bank, app.project).suggestions (phrase, 4, turn); if (l->shot >= 0 && std::find (ids.begin(), ids.end(), l->shot) == ids.end() && ! ids.empty()) ids[0] = l->shot; }
        grid.setShots (ids);
        grid.selected = l ? l->shot : -1;
        for (auto* b : { &other, &free }) b->setEnabled (l != nullptr);
        repaint();
    }
    void refreshButtons()
    {
        const auto* b = block();
        for (int i = 0; i < types.size(); ++i) { types[i]->setToggleState (b && b->type == i, juce::dontSendNotification); types[i]->setEnabled (b != nullptr); }
        join.setEnabled (b && app.selectedBlock + 1 < (int) app.project.blocks.size());
    }
    void refresh() override
    {
        time.refresh();
        refreshButtons();
        if (! tempo.hasKeyboardFocus (true)) tempo.setText (app.project.duration > 0 ? juce::String (app.project.bpm, 2) : juce::String(), false);
        for (auto* b : { &cut, &analyse, &half, &twice, &shift, &play }) b->setEnabled (app.project.duration > 0);
        if (! editor.hasKeyboardFocus (true))
        {
            juce::StringArray t;
            for (auto& l : app.project.lines) t.add (l.text);
            if (editor.getText().trim() != t.joinIntoString ("\n")) editor.setText (t.joinIntoString ("\n"), false);
        }
        lines.next = nextLine();
        lines.refresh();
        suggest();
        timerCallback();
    }
    void timerCallback() override
    {
        if (! isShowing()) return;
        play.setButtonText (app.player.playing() ? "Pause" : "Lecture");
        const int n = nextLine();
        const auto t = app.project.lines.empty() ? tr ("Colle d'abord ton texte à gauche") : (n < 0 ? tr ("Tout est calé") : (app.player.playing() ? tr ("ESPACE au début de : ") : tr ("ESPACE pour démarrer, puis à chaque phrase\n")) + (app.player.playing() ? "\n" : "") + app.project.lines[(size_t) n].clean());
        if (tap.getButtonText() != t) tap.setButtonText (t);
        tap.setEnabled (n >= 0 && app.project.duration > 0);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        a1 = r.removeFromTop (juce::jmax (250, getHeight() * 44 / 100));
        r.removeFromTop (gap);
        time.setBounds (a1.reduced (12, 10).withTrimmedTop (titleH + 2));
        auto h = a1.reduced (12, 6).removeFromTop (bh).withTrimmedLeft (110);
        open.setBounds (h.removeFromLeft (130)); h.removeFromLeft (6);
        play.setBounds (h.removeFromLeft (74)); h.removeFromLeft (20);
        tempoLabel = h.removeFromLeft (50);
        tempo.setBounds (h.removeFromLeft (72)); h.removeFromLeft (4);
        half.setBounds (h.removeFromLeft (32)); h.removeFromLeft (4);
        twice.setBounds (h.removeFromLeft (32)); h.removeFromLeft (4);
        shift.setBounds (h.removeFromLeft (96));
        bar = r.removeFromTop (40);
        r.removeFromTop (gap);
        auto b = bar.reduced (10, 7);
        b.removeFromLeft (84);
        for (auto* t : types) { t->setBounds (b.removeFromLeft (76)); b.removeFromLeft (5); }
        analyse.setBounds (b.removeFromRight (130)); b.removeFromRight (6);
        join.setBounds (b.removeFromRight (120)); b.removeFromRight (6);
        cut.setBounds (b.removeFromRight (90));
        a4 = r.removeFromRight (400); r.removeFromRight (gap);
        a2 = r.removeFromLeft (juce::jmin (360, r.getWidth() / 2)); r.removeFromLeft (gap);
        a3 = r;
        auto e = a2.reduced (10).withTrimmedTop (titleH - 8);
        apply.setBounds (e.removeFromBottom (bh)); e.removeFromBottom (6);
        editor.setBounds (e);
        auto c = a3.reduced (10).withTrimmedTop (titleH - 8);
        auto k = c.removeFromTop (46);
        slow.setBounds (k.removeFromRight (84).removeFromTop (20));
        undoTap.setBounds (k.withX (slow.getX()).withWidth (84).removeFromBottom (22));
        k.removeFromRight (6);
        tap.setBounds (k);
        c.removeFromTop (8);
        again.setBounds (c.removeFromBottom (22).removeFromRight (150)); c.removeFromBottom (6);
        lineView.setBounds (c);
        lines.setSize (c.getWidth() - 10, lines.getHeight());
        auto q = a4.reduced (10).withTrimmedTop (titleH - 8);
        phraseArea = q.removeFromTop (22);
        auto z = q.removeFromBottom (bh);
        q.removeFromBottom (6);
        other.setBounds (z.removeFromLeft (100)); z.removeFromLeft (6);
        free.setBounds (z.removeFromLeft (130)); z.removeFromLeft (6);
        clear.setBounds (z);
        int w = q.getWidth();
        while (w > 120 && grid.heightFor (w) > q.getHeight() && ! grid.getShots().empty()) w -= 8;
        const int cellH = (q.getHeight() - 6) / 2 - 20, cw = juce::jmin (q.getWidth(), cellH * 16 / 9 * 2 + 6);
        grid.setBounds (q.withSizeKeepingCentre (juce::jmax (120, cw), q.getHeight()));
    }
    void paint (juce::Graphics& g) override
    {
        drawPanel (g, a1, "LE MORCEAU", app.project.audio.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false) + (app.project.duration > 0 ? ", " + clockText (app.project.duration) : juce::String()));
        g.setFont (Pal::sans (12.5f)); g.setColour (Pal::dim); g.drawText ("Tempo", tempoLabel, juce::Justification::centredLeft);
        drawPanel (g, bar, {});
        g.setFont (Pal::sans (12.5f)); g.setColour (Pal::dim); g.drawText ("Bloc choisi", bar.reduced (10, 0), juce::Justification::centredLeft);
        drawPanel (g, a2, "LE TEXTE", "une phrase par ligne");
        drawPanel (g, a3, "CALER LE TEXTE", tr ("ou glisse les phrases sur la frise"));
        drawPanel (g, a4, "QUELLE IMAGE POUR CETTE PHRASE ?");
        const auto* l = line();
        g.setFont (Pal::sans (14.5f)); g.setColour (l ? juce::Colours::white : Pal::dim);
        g.drawFittedText (l ? tr ("« ") + l->clean() + tr (" »") : tr ("Choisis une phrase dans la liste ou sur la frise"), phraseArea, juce::Justification::centredLeft, 1, .75f);
    }
private:
    Timeline time;
    LineList lines;
    ShotGrid grid;
    juce::Viewport lineView;
    juce::OwnedArray<Btn> types;
    Btn open { "Ouvrir un morceau" }, play { "Lecture" }, cut { "Couper ici", tr ("Coupe le bloc à l'endroit du curseur, sur le temps le plus proche") }, join { "Coller au suivant" }, analyse { tr ("Refaire l'analyse") }, half { tr ("÷2"), tr ("Tempo deux fois plus lent") }, twice { tr ("×2"), tr ("Tempo deux fois plus rapide") },
        shift { tr ("Décaler d'1 temps"), tr ("Si le début des mesures tombe à côté") }, apply { "Mettre sur le morceau" }, tap, slow { "Ralenti", tr ("Écoute à 70 % pour caler plus facilement") }, undoTap { "Phrase d'avant", tr ("Annule la dernière phrase calée et revient 3 secondes en arrière") }, again { tr ("Tout recaler") }, other { tr ("Autres idées") }, free { "Laisser le hasard" }, clear { "Chercher dans la banque" };
    juce::TextEditor tempo, editor;
    juce::Rectangle<int> a1, a2, a3, a4, bar, tempoLabel, phraseArea;
    juce::int64 turn = 0;
};

//============================================================================== 3. MONTAGE
class MontagePage : public Page, private juce::Timer
{
public:
    explicit MontagePage (App& a) : Page (a), screen (a), time (a, Timeline::blocks | Timeline::wave | Timeline::text | Timeline::images | Timeline::effects), others (a), touch (a), catalogue (a)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &screen, &time, &play, &loop, &back, &next, &full, &words, &lock, &drop, &others, &all, &one, &bloc, &style, &edit, &draw, &retouch }) addAndMakeVisible (c);
        addChildComponent (touch);
        draw.onClick = [this] { setTouching (false); };
        retouch.onClick = [this] { setTouching (true); };
        touch.onLive = [this] { screen.show (app.player.position(), true); };
        touch.onTab = [this] { screen.handles = touching && touch.tab() == TouchPanel::frameTab; };
        touch.onCatalogue = [this] { catalogue.open (*this, touch.fx(), [this] (int id) { touch.addFx (id); }); };
        touch.onPreview = [this] (double from, double to) { app.player.setPosition (from); stopAt = to; app.player.play (true); };
        screen.onMove = [this] (float dx, float dy, bool start) { app.editClip (clip, [&] (Clip& c) { const float z = std::pow (4.0f, c.touch.zoom); const float side = c.mirror != c.touch.flip ? -1.0f : 1.0f; c.touch.x = juce::jlimit (-1.0f, 1.0f, c.touch.x - side * dx * 2.4f / z); c.touch.y = juce::jlimit (-1.0f, 1.0f, c.touch.y - dy * 2.4f / z); }, start, false); screen.show (app.player.position(), true); touch.refresh(); };
        screen.onMoved = [this] { app.editClip (clip, [] (Clip&) {}, false); };
        screen.onZoom = [this] (float d) { app.editClip (clip, [d] (Clip& c) { c.touch.zoom = juce::jlimit (0.0f, 1.0f, c.touch.zoom + d * .18f); }, juce::Time::getMillisecondCounter() - wheel > 800); wheel = juce::Time::getMillisecondCounter(); };
        time.onPassage = [this] (int) { sync (true); setTouching (true); touch.openTab (TouchPanel::passageTab); };
        for (int i = 0; i < 3; ++i) { auto* b = versions.add (new Btn ("Version " + juce::String (i + 1), Engine::flavourName (i))); addAndMakeVisible (b); b->onClick = [this, i] { if (i < (int) app.project.versions.size()) { app.project.current = i; app.changed(); } }; }
        static const char* tips[] { "À zéro, toujours l'image la plus logique. À fond, presque n'importe laquelle.", "Rythme des coupes", "Combien de fois les images d'un premier bloc reviennent", "Poids du sens des phrases dans le choix des images", "Images posées les unes sur les autres", "Respirations noires", "À gauche, que des vidéos. Au milieu, selon ce que contient la banque. À droite, que des photos." };
        for (int i = 0; i < numKnobs; ++i)
        {
            auto* d = dials.add (new Dial (knobName (i), tr (tips[i])));
            addAndMakeVisible (d);
            d->slider.onDragStart = [this] { app.remember(); };
            d->slider.onValueChange = [this, d, i] { app.project.style.knobs[i] = (float) d->slider.getValue(); app.dirty = true; d->repaint(); };
        }
        screen.empty = tr ("Il faut un morceau (écran 2) et des vidéos ou des photos (écran 1).\nEnsuite, appuie sur TIRER LES 3 VERSIONS.");
        play.onClick = [this] { app.player.play (! app.player.playing()); };
        loop.setClickingTogglesState (true);
        loop.onClick = [this] { setLoop(); };
        back.onClick = [this] { step (-1); };
        next.onClick = [this] { step (1); };
        words.setClickingTogglesState (true);
        words.onClick = [this] { app.project.showText = words.getToggleState(); app.changed(); };
        full.onClick = [this] { big = ! big; resized(); repaint(); };
        lock.setClickingTogglesState (true); lock.amber = true;
        lock.onClick = [this] { app.lockClip (clip, lock.getToggleState()); };
        drop.onClick = [this] { app.throwClip (clip); };
        others.columns = 4; others.captions = false;
        others.onPick = [this] (int id) { app.replaceClip (clip, id); };
        all.onClick = [this] { if (app.project.versions.empty()) app.drawVersions(); else app.redrawAll(); };
        bloc.onClick = [this] { app.redrawBlock (app.project.blockAt (app.player.position())); };
        one.onClick = [this] { app.redrawClip (clip); };
        edit.onClick = [this] { go (3); };
        style.onChange = [this] { const int i = style.getSelectedId() - 1; if (juce::isPositiveAndBelow (i, (int) app.styles.size()) && app.styles[(size_t) i].name != app.project.style.name) { app.remember(); app.project.style = app.styles[(size_t) i]; if (! app.project.versions.empty() && app.canDraw()) { auto& v = *app.project.version(); v = Engine (app.bank, app.project).make (juce::Time::currentTimeMillis() & 0xffffff, v.flavour, &v); } app.changed(); } };
        time.onSelect = [this] { sync (true); };
        draw.setToggleState (true, juce::dontSendNotification);
        startTimerHz (50);
    }
    void setTouching (bool on)
    {
        touching = on;
        draw.setToggleState (! on, juce::dontSendNotification);
        retouch.setToggleState (on, juce::dontSendNotification);
        screen.handles = on && touch.tab() == TouchPanel::frameTab;
        if (on) { app.player.play (false); touch.show (clip); touch.refresh(); }
        resized();
        repaint();
    }
    void setLoop()
    {
        const int b = app.project.blockAt (app.player.position());
        if (loop.getToggleState() && b >= 0) app.player.setLoop (app.project.blocks[(size_t) b].t0, app.project.blocks[(size_t) b].t1);
        else app.player.setLoop (0, 0);
    }
    void step (int d)
    {
        const auto* v = app.project.version();
        if (v == nullptr) return;
        const int i = juce::jlimit (0, juce::jmax (0, (int) v->clips.size() - 1), app.clipAt (app.player.position()) + d);
        if (i < (int) v->clips.size()) app.player.setPosition (toSeconds (v->clips[(size_t) i].f0) + .005);
        sync (true);
    }
    bool key (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::leftKey) { step (-1); return true; }
        if (k == juce::KeyPress::rightKey) { step (1); return true; }
        const auto c = juce::CharacterFunctions::toLowerCase (k.getTextCharacter());
        if (c == 'v') { if (const auto* q = now()) app.lockClip (clip, ! q->locked); return true; }
        if (c == 'x') { app.throwClip (clip); return true; }
        if (c == 'r') { app.redrawClip (clip); return true; }
        if (c == 'e') { setTouching (! touching); return true; }
        if (k == juce::KeyPress::escapeKey && big) { big = false; resized(); repaint(); return true; }
        return false;
    }
    const Clip* now() const { const auto i = app.project.current; if (! juce::isPositiveAndBelow (i, (int) app.project.versions.size())) return nullptr; const auto& c = app.project.versions[(size_t) i].clips; return juce::isPositiveAndBelow (clip, (int) c.size()) ? &c[(size_t) clip] : nullptr; }
    void sync (bool force)
    {
        const double t = app.player.position();
        screen.show (t, force);
        const int c = app.clipAt (t);
        if (c != clip || force)
        {
            clip = c;
            const auto* q = now();
            lock.setToggleState (q && q->locked, juce::dontSendNotification);
            for (auto* b : { &lock, &drop, &one }) b->setEnabled (q != nullptr);
            if (touching) { touch.show (clip); if (force) touch.refresh(); }
            if (! app.player.playing() || force) others.setShots (q ? Engine (app.bank, app.project).alternatives (*app.project.version(), clip, 4) : std::vector<int>());
            repaint (a2);
        }
        repaint (clock);
    }
    void timerCallback() override
    {
        if (! isShowing()) return;
        if (stopAt > 0 && (app.player.position() >= stopAt || ! app.player.playing())) { if (app.player.playing()) app.player.play (false); stopAt = -1; }
        const bool p = app.player.playing();
        play.setButtonText (p ? "Pause" : "Lecture");
        sync (false);
        if (! p && was) sync (true);
        was = p;
    }
    void refresh() override
    {
        time.refresh();
        const int n = (int) app.project.versions.size();
        for (int i = 0; i < 3; ++i)
        {
            versions[i]->setEnabled (i < n);
            versions[i]->setToggleState (i == app.project.current && i < n, juce::dontSendNotification);
        }
        for (int i = 0; i < numKnobs; ++i) if (! dials[i]->slider.isMouseButtonDown()) { dials[i]->slider.setValue (app.project.style.knobs[i], juce::dontSendNotification); dials[i]->repaint(); }
        all.setButtonText (n == 0 ? "TIRER LES 3 VERSIONS" : "RELANCER CETTE VERSION");
        all.setEnabled (app.canDraw());
        bloc.setEnabled (n > 0);
        words.setToggleState (app.project.showText, juce::dontSendNotification);
        style.clear (juce::dontSendNotification);
        for (size_t i = 0; i < app.styles.size(); ++i) style.addItem (app.styles[i].name, (int) i + 1);
        style.setText (app.project.style.name, juce::dontSendNotification);
        sync (true);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        if (big)
        {
            const int w = juce::jmin (r.getWidth(), (r.getHeight() - 40) * 16 / 9);
            screen.setBounds (r.withTrimmedBottom (40).withSizeKeepingCentre (w, w * 9 / 16));
            auto t = r.removeFromBottom (32).withSizeKeepingCentre (600, bh);
            transport (t);
        }
        for (auto* c : getChildren()) if (c != &screen && c != &play && c != &loop && c != &back && c != &next && c != &words && c != &full && c != &catalogue) c->setVisible (! big);
        touch.setVisible (! big && touching);
        for (auto* d : dials) d->setVisible (! big && ! touching);
        for (auto* c : std::initializer_list<juce::Component*> { &style, &edit, &all, &bloc }) c->setVisible (! big && ! touching);
        full.setButtonText (big ? "Retour" : tr ("Plein écran"));
        if (big) return;
        a4 = r.removeFromBottom (juce::jlimit (230, 330, getHeight() * 34 / 100));
        r.removeFromBottom (gap);
        time.setBounds (a4.reduced (12, 10).withTrimmedTop (titleH - 10));
        a2 = r.removeFromRight (380); r.removeFromRight (gap);
        a1 = r;
        auto s = a1.reduced (10).withTrimmedTop (titleH - 8);
        transport (s.removeFromBottom (bh).withSizeKeepingCentre (juce::jmin (620, s.getWidth()), bh));
        s.removeFromBottom (8);
        const int w = juce::jmin (s.getWidth(), s.getHeight() * 16 / 9);
        screen.setBounds (s.withSizeKeepingCentre (w, w * 9 / 16));
        auto h = a1.reduced (12, 5).removeFromTop (22);
        for (int i = 2; i >= 0; --i) { versions[i]->setBounds (h.removeFromRight (80)); h.removeFromRight (5); }

        auto x = a2;
        const int half = juce::jlimit (150, 200, x.getHeight() * 36 / 100);
        a2 = x.removeFromTop (half); x.removeFromTop (gap);
        a3 = x;
        auto d = a2.reduced (10).withTrimmedTop (titleH - 8);
        auto o = d.removeFromBottom ((d.getWidth() - 18) / 4 * 9 / 16);
        others.setBounds (o);
        d.removeFromBottom (6);
        auto b = d.removeFromBottom (bh);
        lock.setBounds (b.removeFromLeft (b.getWidth() / 3 - 4)); b.removeFromLeft (6);
        drop.setBounds (b.removeFromLeft (b.getWidth() / 2 - 3)); b.removeFromLeft (6);
        one.setBounds (b);
        d.removeFromBottom (6);
        why = d;
        auto e = a3.reduced (10);
        auto m0 = e.removeFromTop (24);
        draw.setBounds (m0.removeFromLeft (m0.getWidth() / 2 - 3)); m0.removeFromLeft (6); retouch.setBounds (m0);
        e.removeFromTop (8);
        touch.setBounds (e);
        auto y = e.removeFromTop (26);
        edit.setBounds (y.removeFromRight (80)); y.removeFromRight (6); style.setBounds (y);
        auto z = e.removeFromBottom (30);
        bloc.setBounds (z.removeFromRight (120)); z.removeFromRight (6); all.setBounds (z);
        e.reduce (0, 6);
        const int k = e.getWidth() / 4, m = juce::jmin (96, e.getHeight() / 2);
        for (int i = 0; i < numKnobs; ++i) dials[i]->setBounds (e.getX() + (i % 4) * k + (i > 3 ? k / 2 : 0), e.getY() + (i / 4) * m + (e.getHeight() - 2 * m) / 2, k, m);
    }
    void transport (juce::Rectangle<int> t)
    {
        back.setBounds (t.removeFromLeft (34)); t.removeFromLeft (5);
        play.setBounds (t.removeFromLeft (84)); t.removeFromLeft (5);
        next.setBounds (t.removeFromLeft (34)); t.removeFromLeft (10);
        clock = t.removeFromLeft (118); t.removeFromLeft (8);
        loop.setBounds (t.removeFromLeft (110)); t.removeFromLeft (5);
        words.setBounds (t.removeFromLeft (70)); t.removeFromLeft (5);
        full.setBounds (t.removeFromLeft (96));
    }
    void paint (juce::Graphics& g) override
    {
        if (! big)
        {
            drawPanel (g, a1, juce::isPositiveAndBelow (app.project.current, (int) app.project.versions.size()) ? tr ("APERÇU   ") : tr ("APERÇU"));
            drawPanel (g, a2, "LE PLAN SOUS LE CURSEUR");
            drawPanel (g, a3, {});
            drawPanel (g, a4, "LE CLIP", tr ("molette = zoom   |   clic entre deux plans = passage   |   V verrouiller, X jeter, R relancer, E retoucher, flèches = plan suivant"));
            auto w = why;
            if (const auto* q = now())
            {
                const auto* s = app.bank.shot (q->shot);
                g.setFont (Pal::sans (13, true)); g.setColour (juce::Colours::white);
                g.drawFittedText ((s ? app.bank.familyName (s->family) : juce::String ("Noir")) + ", " + secs ((float) toSeconds (q->length())) + " s", w.removeFromTop (17), juce::Justification::centredLeft, 1);
                g.setFont (Pal::sans (12.5f)); g.setColour (Pal::dim);
                g.drawFittedText (q->why, w, juce::Justification::topLeft, 2, .8f);
            }
        }
        g.setFont (Pal::mono (15, true)); g.setColour (Pal::amber);
        g.drawText (clockText (app.player.position()) + " / " + clockText (app.project.duration), clock, juce::Justification::centred);
    }
private:
    Screen screen;
    Timeline time;
    ShotGrid others;
    juce::OwnedArray<Btn> versions;
    juce::OwnedArray<Dial> dials;
    Btn play { "Lecture", "Espace" }, loop { "Boucler ce bloc" }, back { "<", tr ("Plan précédent") }, next { ">", "Plan suivant" }, full { tr ("Plein écran") }, words { "Texte", tr ("Affiche les phrases dans le clip") }, lock { "Verrouiller", tr ("Ce plan ne bougera plus aux prochains tirages") }, drop { "Jeter", tr ("Remplace ce plan, et il ne reviendra plus dans ce projet") }, all, one { "Relancer", "Tire une autre image ici" }, bloc { "Ce bloc seulement" }, edit { "Modifier" };
    juce::ComboBox style;
    TouchPanel touch;
    FxCatalogue catalogue;
    Btn draw { "LE TIRAGE", tr ("Les réglages du hasard, pour tout le clip") }, retouch { "RETOUCHER CE PLAN", tr ("Cadre, temps, couleur, superposition, passage, effets (touche E)") };
    bool touching = false;
    double stopAt = -1;
    juce::uint32 wheel = 0;
    juce::Rectangle<int> a1, a2, a3, a4, clock, why;
    int clip = -1;
    bool was = false, big = false;
};

//============================================================================== 4. STYLE
class WeightBars : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit WeightBars (std::function<Recipe&()> r, std::function<void (bool)> c) : recipe (std::move (r)), change (std::move (c)) { setTooltip (tr ("Tire chaque barre : plus elle est haute, plus ce passage sort au tirage")); }
    void paint (juce::Graphics& g) override
    {
        const auto& r = recipe();
        float top = 1;
        for (auto w : r.weights) top = juce::jmax (top, w);
        const int n = numKinds, w = getWidth() / n;
        for (int i = 0; i < n; ++i)
        {
            auto c = juce::Rectangle<int> (i * w, 0, w - 4, getHeight());
            g.setFont (Pal::sans (10.5f)); g.setColour (r.weights[i] > 0 ? Pal::text : Pal::dim.withAlpha (.6f));
            g.drawFittedText (i == pkLight ? juce::String ("Flash") : (i == pkMove ? juce::String ("Bouge") : kindName (i)), c.removeFromBottom (13), juce::Justification::centred, 1, .75f);
            g.setColour (Pal::grid); g.fillRect (c);
            g.setColour (Pal::amber); g.fillRect (c.removeFromBottom ((int) (c.getHeight() * r.weights[i] / top)));
        }
    }
    void mouseDown (const juce::MouseEvent& e) override { change (true); mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.mouseWasClicked() || true)
        {
            const int i = juce::jlimit (0, numKinds - 1, e.getMouseDownX() * numKinds / juce::jmax (1, getWidth()));
            recipe().weights[i] = std::round (juce::jlimit (0.0f, 1.0f, 1 - (float) e.y / (float) (getHeight() - 13)) * 6);
            repaint();
        }
    }
    void mouseUp (const juce::MouseEvent&) override { change (false); }
private:
    std::function<Recipe&()> recipe;
    std::function<void (bool)> change;
};

struct RecipeRow : public juce::Component
{
    RecipeRow (App& a, int t) : app (a), type (t), bars ([this] () -> Recipe& { return app.project.style.recipes[type]; }, [this] (bool start) { if (start) app.remember(); else app.changed(); })
    {
        addAndMakeVisible (range); addAndMakeVisible (cut); addAndMakeVisible (bars); addAndMakeVisible (energy);
        range.setSliderStyle (juce::Slider::TwoValueHorizontal); range.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        range.setRange (.12, 18, .01); range.setSkewFactorFromMidPoint (2.5);
        range.setTooltip (tr ("Durée des plans : le hasard tire entre les deux repères")); range.setScrollWheelEnabled (false);
        range.onDragStart = [this] { app.remember(); };
        range.onValueChange = [this] { auto& r = app.project.style.recipes[type]; r.minS = (float) range.getMinValue(); r.maxS = (float) range.getMaxValue(); repaint(); };
        range.onDragEnd = [this] { app.changed(); };
        for (int i = 0; i < numCutOn; ++i) cut.addItem (cutName (i), i + 1);
        cut.onChange = [this] { auto& r = app.project.style.recipes[type]; if (r.cut != cut.getSelectedId() - 1) { app.remember(); app.project.style.recipes[type].cut = cut.getSelectedId() - 1; app.changed(); } };
        energy.setSliderStyle (juce::Slider::LinearHorizontal); energy.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0); energy.setRange (0, 1); energy.setScrollWheelEnabled (false);
        energy.setTooltip (tr ("À gauche des images calmes, à droite des images agitées"));
        energy.onDragStart = [this] { app.remember(); };
        energy.onValueChange = [this] { app.project.style.recipes[type].motion = (float) energy.getValue(); };
        energy.onDragEnd = [this] { app.changed(); };
    }
    void refresh()
    {
        const auto& r = app.project.style.recipes[type];
        if (! range.isMouseButtonDown()) range.setMinAndMaxValues (r.minS, r.maxS, juce::dontSendNotification);
        cut.setSelectedId (r.cut + 1, juce::dontSendNotification);
        if (! energy.isMouseButtonDown()) energy.setValue (r.motion, juce::dontSendNotification);
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (Pal::panelHi); g.fillRect (getLocalBounds());
        auto n = getLocalBounds().removeFromLeft (86);
        g.setColour (blockColour (type)); g.fillRect (n);
        g.setColour (blockInkIsDark (type) ? juce::Colour (0xff111114) : juce::Colours::white); g.setFont (Pal::sans (12.5f, true)); g.drawText (blockName (type), n, juce::Justification::centred);
        const auto& r = app.project.style.recipes[type];
        g.setColour (Pal::text); g.setFont (Pal::sans (12)); g.drawText (secs (r.minS) + tr (" à ") + secs (r.maxS) + " s", label, juce::Justification::centredLeft);
    }
    void resized() override
    {
        auto r = getLocalBounds().withTrimmedLeft (96).withTrimmedRight (8);
        const int w = r.getWidth();
        auto a = r.removeFromLeft (w * 30 / 100);
        label = a.removeFromRight (84).withTrimmedLeft (6);
        range.setBounds (a.withSizeKeepingCentre (a.getWidth(), 22));
        r.removeFromLeft (8);
        cut.setBounds (r.removeFromLeft (w * 21 / 100).withSizeKeepingCentre (w * 21 / 100, 24));
        r.removeFromLeft (12);
        energy.setBounds (r.removeFromRight (w * 13 / 100).withSizeKeepingCentre (w * 13 / 100, 22));
        r.removeFromRight (12);
        bars.setBounds (r.reduced (0, 4));
    }
    App& app;
    int type;
    juce::Slider range, energy;
    juce::ComboBox cut;
    WeightBars bars;
    juce::Rectangle<int> label;
};

class StylePage : public Page, private juce::Timer
{
public:
    explicit StylePage (App& a) : Page (a), before (a), after (a),
        effects (a, [this] () -> std::vector<Fx>& { return fx(); }, [this] { app.remember(); }, [this] { app.changed(); }), catalogue (a)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &search, &list, &saveAs, &dice, &before, &after, &whole, &block, &add, &back, &effects, &redraw, &whole2, &subject, &moment, &steady, &autoColour, &balance, &mood, &modelForce, &noModel }) addAndMakeVisible (c);
        list.setModel (&model); list.setRowHeight (30); list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        search.setTextToShowWhenEmpty ("Chercher un style", Pal::dim.withAlpha (.7f)); search.setIndents (8, 5); search.setFont (Pal::sans (13.5f)); search.onTextChange = [this] { refresh(); };
        for (int i = 0; i < numBlockTypes; ++i) addAndMakeVisible (recipes.add (new RecipeRow (a, i)));
        for (int i = 0; i < numKnobs; ++i)
        {
            auto* d = dials.add (new Dial (knobName (i), {}));
            addAndMakeVisible (d);
            d->slider.onDragStart = [this] { app.remember(); };
            d->slider.onValueChange = [this, d, i] { app.project.style.knobs[i] = (float) d->slider.getValue(); app.dirty = true; d->repaint(); };
        }
        saveAs.onClick = [this] { askText ("Enregistrer ce style", tr ("Donne-lui un nom. Il sera disponible dans tous tes projets."), app.project.style.factory ? "Mon " + app.project.style.name.toLowerCase() : app.project.style.name, [this] (juce::String n) { app.saveStyle (n); }); };
        dice.onClick = [this] { randomStyle(); };
        before.withEffects = false;
        before.empty = after.empty = tr ("Tire d'abord un montage");
        whole.setClickingTogglesState (false);
        whole.onClick = [this] { ownBlock = false; refresh(); };
        block.onClick = [this]
        {
            const int i = here();
            if (i < 0) return;
            ownBlock = true;
            auto& b = app.project.blocks[(size_t) i];
            if (! b.ownFx) { app.remember(); app.project.blocks[(size_t) i].fx = app.project.style.fx; app.project.blocks[(size_t) i].ownFx = true; app.changed(); } else refresh();
        };
        add.onClick = [this] { catalogue.open (*this, fx(), [this] (int id) { app.remember(); fx().push_back ({ id, .5f, 0 }); app.changed(); }); };
        back.onClick = [this] { const int i = here(); if (i < 0) return; app.remember(); app.project.blocks[(size_t) i].ownFx = false; ownBlock = false; app.changed(); };
        effects.onLive = [this] { after.show (app.player.position(), true); };
        for (auto& [b, flag] : { std::pair<Btn*, bool Project::*> { &subject, &Project::aimSubject }, { &moment, &Project::bestMoment }, { &steady, &Project::steadyAll } })
            b->onClick = [this, f = flag] { app.remember(); app.project.*f = ! (app.project.*f); app.changed(); };
        for (auto& [k, value] : { std::pair<Knurl*, float Project::*> { &autoColour, &Project::autoColour }, { &modelForce, &Project::modelAmount }, { &balance, &Project::balance } })
        {
            k->onLive = [this, f = value] (float v, bool start) { if (start) app.remember(); app.project.*f = v; after.show (app.player.position(), true); };
            k->onEnd = [this] { app.changed(); };
        }
        autoColour.nameWidth = 96; balance.nameWidth = 104; modelForce.nameWidth = 44;
        mood.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> (tr ("Une image dont tu aimes les couleurs"), juce::File::getSpecialLocation (juce::File::userPicturesDirectory), "*.jpg;*.jpeg;*.png;*.webp;*.bmp;*.tif;*.tiff");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c) { if (c.getResult().existsAsFile()) app.setModelPhoto (c.getResult()); });
        };
        noModel.onClick = [this] { app.remember(); app.project.modelPhoto.clear(); app.changed(); };
        whole2.setClickingTogglesState (true);
        whole2.onClick = [this] { app.remember(); app.project.wholePhotos = whole2.getToggleState(); app.changed(); };
        redraw.onClick = [this] { app.redrawAll(); go (2); };
        startTimerHz (12);
    }
    int here() const { return app.project.blockAt (app.player.position()); }
    std::vector<Fx>& fx() { const int i = here(); return ownBlock && i >= 0 && app.project.blocks[(size_t) i].ownFx ? app.project.blocks[(size_t) i].fx : app.project.style.fx; }
    void randomStyle()
    {   // melange : la recette d'un style, les effets d'un autre, les potards tires
        Dice d (juce::Time::currentTimeMillis());
        const auto f = factoryStyles();
        app.remember();
        auto s = f[(size_t) d.i ((int) f.size())];
        s.fx = f[(size_t) d.i ((int) f.size())].fx;
        for (auto& r : s.recipes) if (d.chance (.4f)) r = f[(size_t) d.i ((int) f.size())].recipes[&r - s.recipes];
        for (auto& k : s.knobs) k = juce::jlimit (0.0f, 1.0f, k + d.range (-.25f, .25f));
        for (int k = 0; k < 2; ++k) { const int id = d.i (numFx); if (std::none_of (s.fx.begin(), s.fx.end(), [id] (auto& q) { return q.id == id; })) if (id != fxStrobe) s.fx.push_back ({ id, d.range (.15f, .5f), d.i (numFollows) }); }
        s.name = "Style au hasard";
        s.factory = false;
        app.project.style = s;
        app.changed();
    }
    void refresh() override
    {
        model.items.clear();
        for (auto& s : app.styles) if (search.getText().trim().isEmpty() || s.name.containsIgnoreCase (search.getText().trim())) model.items.push_back (&s);
        model.owner = this;
        list.updateContent(); list.repaint();
        for (auto* r : recipes) r->refresh();
        for (int i = 0; i < numKnobs; ++i) if (! dials[i]->slider.isMouseButtonDown()) { dials[i]->slider.setValue (app.project.style.knobs[i], juce::dontSendNotification); dials[i]->repaint(); }
        const int b = here();
        if (ownBlock && (b < 0 || ! app.project.blocks[(size_t) b].ownFx)) ownBlock = false;
        whole.setToggleState (! ownBlock, juce::dontSendNotification);
        block.setToggleState (ownBlock, juce::dontSendNotification);
        block.setEnabled (b >= 0);
        block.setButtonText (b >= 0 ? "Ce bloc : " + blockName (app.project.blocks[(size_t) b].type).toLowerCase() : "Un bloc");
        shown = b;
        effects.refresh();
        back.setVisible (ownBlock);
        subject.setToggleState (app.project.aimSubject, juce::dontSendNotification);
        moment.setToggleState (app.project.bestMoment, juce::dontSendNotification);
        steady.setToggleState (app.project.steadyAll, juce::dontSendNotification);
        autoColour.set (app.project.autoColour);
        modelForce.set (app.project.modelAmount);
        balance.set (app.project.balance);
        const bool has = app.project.modelPhoto.isNotEmpty();
        modelForce.setEnabled (has); noModel.setEnabled (has);
        mood.setButtonText (has ? app.project.modelPhoto.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false) : tr ("Couleurs d'une image…"));
        redraw.setEnabled (app.canDraw());
        whole2.setToggleState (app.project.wholePhotos, juce::dontSendNotification);
        before.show (app.player.position(), true);
        after.show (app.player.position(), true);
        repaint();
    }
    void timerCallback() override { if (! isShowing()) return; before.show (app.player.position()); after.show (app.player.position()); if (here() != shown && ! juce::Component::isMouseButtonDownAnywhere()) refresh(); }
    void resized() override
    {
        auto r = getLocalBounds();
        a1 = r.removeFromLeft (232); r.removeFromLeft (gap);
        a3 = r.removeFromRight (380); r.removeFromRight (gap);
        a4 = r.removeFromBottom (136); r.removeFromBottom (gap);
        a5 = r.removeFromBottom (124); r.removeFromBottom (gap);
        a2 = r;
        auto l = a1.reduced (10).withTrimmedTop (titleH - 8);
        search.setBounds (l.removeFromTop (28)); l.removeFromTop (8);
        dice.setBounds (l.removeFromBottom (bh)); l.removeFromBottom (6);
        saveAs.setBounds (l.removeFromBottom (bh)); l.removeFromBottom (8);
        list.setBounds (l);
        auto c = a2.reduced (10).withTrimmedTop (titleH - 8);
        heads = c.removeFromTop (18);
        const int h = juce::jmin (58, c.getHeight() / numBlockTypes);
        for (auto* q : recipes) q->setBounds (c.removeFromTop (h).withTrimmedBottom (4));
        auto k = a4.reduced (10).withTrimmedTop (titleH - 10);
        auto right = k.removeFromRight (142).withSizeKeepingCentre (142, 78); k.removeFromRight (10);
        redraw.setBounds (right.removeFromTop (36)); right.removeFromTop (6); whole2.setBounds (right);
        for (int i = 0; i < numKnobs; ++i) dials[i]->setBounds (k.getX() + i * k.getWidth() / numKnobs, k.getY(), k.getWidth() / numKnobs, k.getHeight());
        auto d = a3.reduced (10).withTrimmedTop (titleH - 8);
        auto p = d.removeFromTop ((d.getWidth() - 8) / 2 * 9 / 16);
        before.setBounds (p.removeFromLeft (p.getWidth() / 2 - 4)); p.removeFromLeft (8); after.setBounds (p);
        names = d.removeFromTop (18);
        auto z = d.removeFromTop (bh);
        whole.setBounds (z.removeFromLeft (z.getWidth() / 2 - 3)); z.removeFromLeft (6); block.setBounds (z);
        d.removeFromTop (8);
        auto low = d.removeFromBottom (bh); d.removeFromBottom (6);
        if (ownBlock) { back.setBounds (low.removeFromRight (low.getWidth() / 2 - 3)); low.removeFromRight (6); }
        add.setBounds (low);
        effects.setBounds (d);
        auto u = a5.reduced (10).withTrimmedTop (titleH - 10);
        auto u1 = u.removeFromTop (24); u.removeFromTop (6);
        auto u2 = u.removeFromTop (24);
        const int w3 = (u1.getWidth() - 12) / 3;
        subject.setBounds (u1.removeFromLeft (w3)); u1.removeFromLeft (6); moment.setBounds (u1.removeFromLeft (w3)); u1.removeFromLeft (6); steady.setBounds (u1);
        u.removeFromTop (5);
        auto u3 = u.removeFromTop (24);
        autoColour.setBounds (u2.removeFromLeft (u2.getWidth() * 42 / 100)); u2.removeFromLeft (10);
        balance.setBounds (u3);
        noModel.setBounds (u2.removeFromRight (24)); u2.removeFromRight (4);
        modelForce.setBounds (u2.removeFromRight (u2.getWidth() / 2 - 4)); u2.removeFromRight (6);
        mood.setBounds (u2);
    }
    void paint (juce::Graphics& g) override
    {
        drawPanel (g, a1, "STYLES");
        drawPanel (g, a2, "LA RECETTE : " + app.project.style.name, "le hasard tire dans ces plages");
        drawPanel (g, a3, "COULEUR ET EFFETS", tr ("au curseur, ") + clockText (app.player.position()));
        drawPanel (g, a4, tr ("RÉGLAGES GÉNÉRAUX"));
        drawPanel (g, a5, "OUTILS AUTOMATIQUES", tr ("sujet, moment fort et équilibre : au prochain tirage"));
        g.setFont (Pal::sans (11.5f)); g.setColour (Pal::dim);
        if (! recipes.isEmpty())
        {
            const auto* r = recipes[0];
            auto head = [&] (const juce::Component& c, const char* t) { g.drawText (tr (t), r->getX() + c.getX(), heads.getY(), juce::jmax (90, c.getWidth()), heads.getHeight(), juce::Justification::centredLeft); };
            head (r->range, "Durée d'un plan"); head (r->cut, "Il coupe"); head (r->bars, "Passages"); head (r->energy, "Énergie voulue");
        }
        g.drawText ("Avant", names.removeFromLeft (names.getWidth() / 2), juce::Justification::centred);
        g.drawText (tr ("Après"), names, juce::Justification::centred);
        names = juce::Rectangle<int> (a3.getX() + 10, before.getBottom(), a3.getWidth() - 20, 18);
    }
private:
    struct Model : public juce::ListBoxModel
    {
        std::vector<const Style*> items;
        StylePage* owner = nullptr;
        int getNumRows() override { return (int) items.size(); }
        void paintListBoxItem (int i, juce::Graphics& g, int w, int h, bool) override
        {
            if (! juce::isPositiveAndBelow (i, (int) items.size())) return;
            const auto& s = *items[(size_t) i];
            const bool on = s.name == owner->app.project.style.name;
            const auto r = juce::Rectangle<int> (0, 0, w, h - 4);
            g.setColour (on ? juce::Colour (0xff5a2229) : Pal::panelHi); g.fillRect (r);
            g.setColour (on ? Pal::red : Pal::grid); g.drawRect (r, 1);
            g.setColour (Pal::text); g.setFont (Pal::sans (13)); g.drawFittedText (s.name, r.reduced (10, 0), juce::Justification::centredLeft, 1, .8f);
            if (! s.factory) { g.setColour (Pal::amber); g.setFont (Pal::sans (11)); g.drawText (tr ("à moi"), r.reduced (8, 0), juce::Justification::centredRight); }
        }
        void listBoxItemClicked (int i, const juce::MouseEvent& e) override
        {
            if (! juce::isPositiveAndBelow (i, (int) items.size())) return;
            const auto s = *items[(size_t) i];
            auto& app = owner->app;
            if (e.mods.isPopupMenu() && ! s.factory) { askYes ("Effacer ce style ?", s.name, "Effacer", [&app, s] { app.deleteStyle (s.name); }); return; }
            app.remember();
            app.project.style = s;
            app.changed();
        }
    } model;
    juce::TextEditor search;
    juce::ListBox list;
    juce::OwnedArray<RecipeRow> recipes;
    juce::OwnedArray<Dial> dials;
    Btn saveAs { tr ("Enregistrer sous…") }, dice { "Style au hasard", tr ("Mélange les recettes et les effets") }, whole { "Tout le clip" }, block, add { "+ Ajouter un effet" }, redraw { "Tirer avec ce style" }, whole2 { tr ("Photos en hauteur\nentières"), tr ("Allumé : la photo entière, sur elle-même floutée. Éteint : elle remplit l'écran et la caméra la parcourt de haut en bas.") };
    Screen before, after;
    FxList effects;
    FxCatalogue catalogue;
    Btn back { "Comme le clip", tr ("Ce bloc reprend les effets de tout le clip") }, subject { "Viser le sujet", tr ("Les cadrages gardent les visages et les sujets dans l'image") }, moment { "Moment fort", tr ("Chaque vidéo démarre là où il se passe quelque chose") }, steady { tr ("Stabiliser les vidéos"), tr ("Enlève les tremblements partout. L'image est un peu resserrée.") },
        mood { {}, tr ("Le clip prend l'ambiance de couleurs de cette image") }, noModel { "x", tr ("Oublier cette image") };
    Knurl autoColour { "Correction auto", 0, 1, tr ("Rattrape les images trop sombres, trop claires ou trop colorées, dans tout le clip") }, modelForce { "Force", 0, 1 }, balance { tr ("Équilibre vidéos"), 0, 1, tr ("À gauche, un long film prend presque toute la place. À droite, les vidéos courtes passent beaucoup plus souvent.") };
    juce::Rectangle<int> a1, a2, a3, a4, a5, heads, names;
    bool ownBlock = false;
    int shown = -2;
};

//============================================================================== 5. RENDU
class Ribbon : public juce::Component
{
public:
    Ribbon (App& a, int i) : app (a), index (i) {}
    void paint (juce::Graphics& g) override
    {
        g.setColour (juce::Colour (0xff0d0d0f)); g.fillRect (getLocalBounds());
        if (! juce::isPositiveAndBelow (index, (int) app.project.versions.size())) return;
        const double k = getWidth() / (double) juce::jmax (1, app.project.totalFrames());
        for (auto& c : app.project.versions[(size_t) index].clips)
        {
            const juce::Rectangle<int> r ((int) (c.f0 * k), 0, juce::jmax (1, (int) (c.f1 * k) - (int) (c.f0 * k)), getHeight());
            if (c.shot >= 0) drawShot (g, r, app.bank.thumb (c.shot)); else { g.setColour (juce::Colours::black); g.fillRect (r); }
            g.setColour (c.locked ? Pal::amber : juce::Colour (0xff111114)); g.drawRect (r, 1);
        }
        g.setColour (juce::Colours::white); g.fillRect ((float) (toFrame (app.player.position()) * k), 0.0f, 1.5f, (float) getHeight());
    }
    void mouseDown (const juce::MouseEvent& e) override { app.project.current = juce::jlimit (0, juce::jmax (0, (int) app.project.versions.size() - 1), index); app.player.setPosition (e.x / (double) getWidth() * app.project.duration); app.sendChangeMessage(); }
private:
    App& app;
    int index;
};

class RenderPage : public Page, private juce::Timer
{
public:
    explicit RenderPage (App& a) : Page (a), screen (a)
    {
        addAndMakeVisible (screen);
        for (int i = 0; i < 3; ++i)
        {
            addAndMakeVisible (ribbons.add (new Ribbon (a, i)));
            auto* r = listen.add (new Btn ("Lire")); addAndMakeVisible (r);
            r->onClick = [this, i] { if (i >= (int) app.project.versions.size()) return; const bool same = app.project.current == i && app.player.playing(); app.project.current = i; app.player.setLoop (0, 0); app.player.play (! same); app.sendChangeMessage(); };
            auto* k = keep.add (new Btn ("Garder", tr ("Une version gardée ne change plus aux prochains tirages"))); addAndMakeVisible (k);
            k->onClick = [this, i] { if (i < (int) app.project.versions.size()) { app.remember(); auto& v = app.project.versions[(size_t) i]; v.kept = ! v.kept; app.changed(); } };
            auto* t = toss.add (new Btn ("Jeter", tr ("Tire une autre version à la place"))); addAndMakeVisible (t);
            t->setTooltip (tr ("Tire une autre version à la place"));
            t->onClick = [this, i] { if (i < (int) app.project.versions.size()) { app.project.current = i; app.redrawAll(); } };
        }
        for (auto* c : std::initializer_list<juce::Component*> { &again, &size, &text, &slow, &draft, &start, &stop, &open }) addAndMakeVisible (c);
        again.onClick = [this] { app.drawVersions(); };
        size.addItem ("1920 x 1080 (publier)", 1); size.addItem ("1280 x 720 (plus rapide)", 2); size.addItem ("3840 x 2160 (4K, bien plus long)", 3); size.setSelectedId (1, juce::dontSendNotification);
        text.setClickingTogglesState (true);
        text.onClick = [this] { app.project.showText = text.getToggleState(); app.changed(); };
        slow.onClick = [this]
        {
            if (! canSmooth()) { app.say (tr ("Les ralentis fluides ont besoin du dossier « Outils/rife », absent ici")); return; }
            if (Card::get().where (Card::tSlow) == Card::off && ! app.project.smoothSlow) { app.say (tr ("Les ralentis fluides sont éteints dans l'écran Carte")); return; }
            app.remember(); app.project.smoothSlow = ! app.project.smoothSlow; app.changed();
        };
        start.amber = true;
        start.onClick = [this] { launch (false); };
        draft.onClick = [this] { launch (true); };
        stop.onClick = [this] { app.job.stop(); };
        open.onClick = [this] { app.job.state().file.revealToUser(); };
        startTimerHz (25);
    }
    void launch (bool excerpt)
    {
        const auto* v = app.project.version();
        if (v == nullptr) { app.say ("Tire d'abord un montage"); return; }
        const auto folder = juce::File::getSpecialLocation (juce::File::userMoviesDirectory).getChildFile ("Picture Forge");
        const auto name = juce::File::createLegalFileName (app.project.name.isEmpty() ? "Clip" : app.project.name) + " - version " + juce::String (app.project.current + 1) + (excerpt ? " - essai" : "") + ".mp4";
        auto go2 = [this, excerpt] (juce::File f)
        {
            RenderJob::Options o;
            if (size.getSelectedId() == 2) { o.w = 1280; o.h = 720; }
            if (size.getSelectedId() == 3) { o.w = 3840; o.h = 2160; }
            o.text = app.project.showText;
            o.out = f.withFileExtension ("mp4");
            if (excerpt) { const int a = juce::jlimit (0, juce::jmax (0, app.project.totalFrames() - 20 * fps), toFrame (app.player.position())); o.f0 = a; o.f1 = juce::jmin (app.project.totalFrames(), a + 20 * fps); }
            app.player.play (false);
            app.job.start (app.project, *app.project.version(), app.bank, o);
        };
        folder.createDirectory();
        if (excerpt) { go2 (folder.getChildFile (name)); return; }
        chooser = std::make_unique<juce::FileChooser> (tr ("Où enregistrer le clip ?"), folder.getChildFile (name), "*.mp4");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [go2] (const juce::FileChooser& c) { if (c.getResult() != juce::File()) go2 (c.getResult()); });
    }
    void refresh() override
    {
        const int n = (int) app.project.versions.size();
        for (int i = 0; i < 3; ++i)
        {
            const bool on = i < n;
            for (auto* b : { listen[i], keep[i], toss[i] }) b->setEnabled (on);
            keep[i]->setToggleState (on && app.project.versions[(size_t) i].kept, juce::dontSendNotification);
            keep[i]->setButtonText (on && app.project.versions[(size_t) i].kept ? tr ("Gardée") : "Garder");
            ribbons[i]->repaint();
        }
        good.clear(); watch.clear(); summary.clear();
        if (const auto* v = app.project.version()) summary = Engine::check (app.bank, app.project, *v, good, watch);
        text.setToggleState (app.project.showText, juce::dontSendNotification);
        slow.setToggleState (app.project.smoothSlow, juce::dontSendNotification);
        again.setEnabled (app.canDraw());
        screen.show (app.player.position(), true);
        repaint();
    }
    void timerCallback() override
    {
        if (! isShowing()) return;
        screen.show (app.player.position());
        for (int i = 0; i < 3; ++i) { listen[i]->setButtonText (app.player.playing() && app.project.current == i ? "Pause" : "Lire"); if (app.player.playing()) ribbons[i]->repaint(); }
        const auto s = app.job.state();
        const bool ready = ! app.project.versions.empty();
        start.setEnabled (ready && ! s.running); draft.setEnabled (ready && ! s.running); stop.setEnabled (s.running); open.setEnabled (s.ok && s.file.existsAsFile());
        repaint (a4);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        a1 = r.removeFromTop (juce::jmax (330, getHeight() * 56 / 100)); r.removeFromTop (gap);
        auto v = a1.reduced (10).withTrimmedTop (titleH - 8);
        again.setBounds (a1.reduced (12, 5).removeFromTop (22).removeFromRight (150));
        const int w = juce::jmin (v.getWidth() * 36 / 100, v.getHeight() * 16 / 9);
        auto s = v.removeFromLeft (w); v.removeFromLeft (12);
        screen.setBounds (s.withSizeKeepingCentre (w, w * 9 / 16));
        const int h = v.getHeight() / 3;
        for (int i = 0; i < 3; ++i)
        {
            auto q = v.removeFromTop (h).reduced (0, 4);
            cards[i] = q;
            q.reduce (10, 8);
            auto t = q.removeFromTop (24);
            toss[i]->setBounds (t.removeFromRight (64)); t.removeFromRight (5);
            keep[i]->setBounds (t.removeFromRight (72)); t.removeFromRight (5);
            listen[i]->setBounds (t.removeFromRight (64));
            titles[i] = t;
            q.removeFromTop (6);
            ribbons[i]->setBounds (q);
        }
        const int k = (r.getWidth() - 2 * gap) / 3;
        a2 = r.removeFromLeft (k); r.removeFromLeft (gap);
        a3 = r.removeFromLeft (k); r.removeFromLeft (gap);
        a4 = r;
        auto f = a3.reduced (12).withTrimmedTop (titleH - 8);
        auto line = [&] { auto x = f.removeFromTop (28); f.removeFromTop (8); return x.withTrimmedLeft (90); };
        size.setBounds (line()); { auto l = line(); const int w = (l.getWidth() - 6) / 2; text.setBounds (l.removeFromLeft (w)); l.removeFromLeft (6); slow.setBounds (l); }
        fileInfo = f;
        auto z = a4.reduced (12).withTrimmedTop (titleH - 8);
        auto b = z.removeFromTop (30);
        start.setBounds (b.removeFromLeft (b.getWidth() * 55 / 100)); b.removeFromLeft (6); draft.setBounds (b);
        z.removeFromTop (8);
        auto y = z.removeFromBottom (bh);
        stop.setBounds (y.removeFromLeft (90)); y.removeFromLeft (6); open.setBounds (y.removeFromLeft (170));
        z.removeFromBottom (6);
        jobArea = z;
    }
    void paint (juce::Graphics& g) override
    {
        drawPanel (g, a1, "LES VERSIONS");
        for (int i = 0; i < 3; ++i)
        {
            const bool on = i == app.project.current && i < (int) app.project.versions.size();
            g.setColour (on ? juce::Colour (0xff2a171b) : Pal::panelHi); g.fillRect (cards[i]);
            g.setColour (on ? Pal::red : Pal::grid); g.drawRect (cards[i], 1);
            g.setFont (Pal::sans (14, true)); g.setColour (juce::Colours::white);
            g.drawText ("Version " + juce::String (i + 1), titles[i], juce::Justification::centredLeft);
            g.setFont (Pal::sans (13)); g.setColour (Pal::dim);
            g.drawText (i < (int) app.project.versions.size() ? Engine::flavourName (app.project.versions[(size_t) i].flavour) + ", " + juce::String (app.project.versions[(size_t) i].clips.size()) + " plans" : tr ("pas encore tirée"), titles[i].withTrimmedLeft (84), juce::Justification::centredLeft);
        }
        drawPanel (g, a2, "AVANT DE LANCER");
        auto c = a2.reduced (12).withTrimmedTop (titleH - 10);
        auto dot = [&] (const juce::String& t, juce::Colour k) { auto l = c.removeFromTop (22); g.setColour (k); g.fillRect (l.removeFromLeft (9).withSizeKeepingCentre (9, 9)); g.setColour (Pal::text); g.setFont (Pal::sans (13)); g.drawFittedText (t, l.withTrimmedLeft (8), juce::Justification::centredLeft, 1, .7f); };
        if (app.project.versions.empty()) { g.setFont (Pal::sans (13)); g.setColour (Pal::dim); g.drawFittedText (tr ("Rien à vérifier pour l'instant : tire d'abord un montage."), c.removeFromTop (40), juce::Justification::topLeft, 2); }
        else
        {
            g.setFont (Pal::sans (12.5f)); g.setColour (Pal::dim); g.drawFittedText (summary, c.removeFromTop (20), juce::Justification::centredLeft, 1, .8f);
            for (auto& t : watch) dot (t, Pal::amber);
            for (auto& t : good) dot (t, juce::Colour (0xff7d8a6a));
        }
        drawPanel (g, a3, "LE FICHIER");
        g.setFont (Pal::sans (13)); g.setColour (Pal::dim);
        g.drawText ("Taille", a3.getX() + 12, size.getY(), 80, 28, juce::Justification::centredLeft);
        g.drawText ("Texte", a3.getX() + 12, text.getY(), 80, 28, juce::Justification::centredLeft);
        g.drawFittedText (tr ("Fichier MP4, 25 images par seconde, son en haute qualité (320 kb/s) pris dans ton fichier d'origine. ") + (app.project.smoothSlow ? tr ("Ralentis fluides : les images qui manquent sont dessinées pendant le rendu, l'aperçu ne les montre pas.") : Card::get().summary()), fileInfo, juce::Justification::topLeft, 5, .9f);
        drawPanel (g, a4, "LANCER", "version " + juce::String (app.project.current + 1));
        const auto s = app.job.state();
        auto j = jobArea;
        g.setFont (Pal::sans (13)); g.setColour (Pal::text);
        juce::String m = s.message;
        if (s.running) m << "   " << juce::String (juce::roundToInt (s.progress * 100)) << " %" << (s.secondsLeft > 0 ? tr (", encore ") + (s.secondsLeft > 90 ? juce::String (juce::roundToInt (s.secondsLeft / 60)) + " min" : juce::String (juce::roundToInt (s.secondsLeft)) + " s") : juce::String());
        g.drawFittedText (m.isEmpty() ? tr ("L'essai calcule 20 secondes à partir du curseur.") : m, j.removeFromTop (20), juce::Justification::centredLeft, 1, .75f);
        j.removeFromTop (4);
        const auto p = j.removeFromTop (8).toFloat();
        g.setColour (Pal::grid); g.fillRect (p); g.setColour (s.ok ? Pal::amber : Pal::red); g.fillRect (p.withWidth (p.getWidth() * juce::jlimit (0.0f, 1.0f, s.progress)));
        if (s.running) { j.removeFromTop (6); g.setColour (Pal::dim); g.setFont (Pal::sans (12)); g.drawFittedText (tr ("Tu peux faire autre chose. Si le rendu est interrompu, il reprend au dernier bloc fini."), j, juce::Justification::topLeft, 2, .9f); }
    }
private:
    Screen screen;
    juce::OwnedArray<Ribbon> ribbons;
    juce::OwnedArray<Btn> listen, keep, toss;
    Btn again { "3 nouvelles versions", tr ("Les versions gardées et les plans verrouillés ne bougent pas") }, text { tr ("Phrases affichées") }, slow { "Ralentis fluides", tr ("Dessine des images entre les images des plans ralentis. Éteint, rien n'est inventé.") }, start { "RENDU FINAL" }, draft { "Essai de 20 s" }, stop { tr ("Arrêter") }, open { "Montrer le fichier" };
    juce::ComboBox size;
    juce::Rectangle<int> a1, a2, a3, a4, cards[3], titles[3], jobArea, fileInfo;
    juce::StringArray good, watch;
    juce::String summary;
};

std::unique_ptr<Page> makeBankPage (App& a) { return std::make_unique<BankPage> (a); }
std::unique_ptr<Page> makeSongPage (App& a) { return std::make_unique<SongPage> (a); }
std::unique_ptr<Page> makeMontagePage (App& a) { return std::make_unique<MontagePage> (a); }
std::unique_ptr<Page> makeStylePage (App& a) { return std::make_unique<StylePage> (a); }
std::unique_ptr<Page> makeRenderPage (App& a) { return std::make_unique<RenderPage> (a); }

//============================================================================== cadre general
MainView::MainView (App& a) : app (a)
{
    pages.push_back (makeBankPage (a)); pages.push_back (makeSongPage (a)); pages.push_back (makeMontagePage (a)); pages.push_back (makeStylePage (a)); pages.push_back (makeRenderPage (a)); pages.push_back (makeCardPage (a));
    static const char* names[] { "1  BANQUE", "2  MORCEAU", "3  MONTAGE", "4  STYLE", "5  RENDU" };
    for (int i = 0; i < 5; ++i)
    {
        addChildComponent (*pages[(size_t) i]);
        pages[(size_t) i]->go = [this] (int k) { showPage (k); };
        auto* t = tabs.add (new Btn (names[i]));
        addAndMakeVisible (t);
        t->onClick = [this, i] { showPage (i); };
    }
    addChildComponent (*pages[5]);
    addAndMakeVisible (cardButton);
    cardButton.onClick = [this] { showPage (current == 5 ? back : 5); };
    addAndMakeVisible (projectButton); addAndMakeVisible (undoButton); addAndMakeVisible (redoButton);
    projectButton.onClick = [this] { openMenu(); };
    undoButton.onClick = [this] { app.undo(); };
    redoButton.onClick = [this] { app.redo(); };
    app.addChangeListener (this);
    app.bank.addChangeListener (this);
    app.onMessage = [this] { repaint(); startTimer (9000); };
    setWantsKeyboardFocus (true);
    showPage (0);
}
MainView::~MainView() { app.onMessage = nullptr; app.removeChangeListener (this); app.bank.removeChangeListener (this); }
void MainView::timerCallback() { stopTimer(); app.message.clear(); repaint(); }
void MainView::showPage (int i)
{
    if (i != 5) back = i;
    current = i;
    for (int k = 0; k < 6; ++k) pages[(size_t) k]->setVisible (k == i);
    for (int k = 0; k < 5; ++k) tabs[k]->setToggleState (k == i, juce::dontSendNotification);
    cardButton.setToggleState (i == 5, juce::dontSendNotification);
    pages[(size_t) i]->refresh();
    if (isShowing()) grabKeyboardFocus();
}
void MainView::refresh() { pages[(size_t) current]->refresh(); repaint(); }
void MainView::paint (juce::Graphics& g)
{
    g.fillAll (Pal::bg);
    g.setColour (Pal::panel); g.fillRect (0, 0, getWidth(), 50);
    g.setColour (Pal::line); g.fillRect (0, 50, getWidth(), 1);
    drawLogo (g, { 12, 9, 44, 32 });
    g.setColour (Pal::text); g.setFont (Pal::sans (19, true)); g.drawText ("PICTURE FORGE", 66, 7, 160, 22, juce::Justification::centredLeft);
    g.setColour (Pal::dim); g.setFont (Pal::sans (10)); g.drawText ("ANKS LABS  /  v" PF_VERSION, 67, 28, 160, 14, juce::Justification::centredLeft);
    g.setFont (Pal::sans (13)); g.setColour (Pal::dim);
    const int r = cardButton.getX() - 10, l = tabs.getLast()->getRight() + 12;
    g.drawFittedText (app.project.name + (app.dirty ? " *" : ""), l, 12, juce::jmax (10, r - l), 26, juce::Justification::centredRight, 1, .7f);
    g.setFont (Pal::sans (12.5f)); g.setColour (app.message.isNotEmpty() ? Pal::amberLight : Pal::dim);
    static const char* hints[] { "Dépose tes vidéos et tes photos n'importe où dans la fenêtre. Clic droit sur une famille ou une vignette : plus d'options.", "Glisse le bord d'un bloc pour le recaler. Molette : zoom. Double-clic : tout revoir.", "Espace : lecture. Tu gardes, tu jettes, tu relances.", "Clic droit sur un de tes styles pour l'effacer.", "Les vidéos d'origine sont relues en pleine qualité : le clip final est plus net que l'aperçu.", "Une ligne par travail. Le menu de droite force un choix ; le test remet le meilleur partout." };
    g.drawFittedText (app.message.isNotEmpty() ? app.message : tr (hints[current]), 14, getHeight() - 24, getWidth() - 28, 20, juce::Justification::centredLeft, 1, .8f);
}
void MainView::resized()
{
    auto r = getLocalBounds();
    auto h = r.removeFromTop (50).reduced (0, 11);
    h.removeFromLeft (236);
    for (auto* t : tabs) { t->setBounds (h.removeFromLeft (104)); h.removeFromLeft (6); }
    h.removeFromRight (12);
    redoButton.setBounds (h.removeFromRight (74)); h.removeFromRight (6);
    undoButton.setBounds (h.removeFromRight (74)); h.removeFromRight (6);
    projectButton.setBounds (h.removeFromRight (78)); h.removeFromRight (6);
    cardButton.setBounds (h.removeFromRight (68));
    r.removeFromBottom (24);
    r.reduce (8, 8);
    r.setBottom (juce::jmax (r.getY() + 100, getHeight() - 28));
    for (auto& p : pages) p->setBounds (r);
}
void MainView::openMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Nouveau projet");
    m.addItem (2, tr ("Ouvrir…        Ctrl + O"));
    m.addItem (3, "Enregistrer        Ctrl + S");
    m.addItem (4, tr ("Enregistrer sous…"));
    m.addSeparator();
    m.addItem (7, tr ("Emporter le projet…"), app.project.version() != nullptr && ! app.traveller.state().running);
    m.addSeparator();
    m.addItem (5, tr ("Reprendre le travail non enregistré"), app.safetyFile().existsAsFile());
    m.addItem (6, tr ("Ouvrir le dossier de Picture Forge"));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (projectButton), [this] (int r)
    {
        if (r == 1) { if (app.dirty && app.project.duration > 0) askYes ("Nouveau projet", tr ("Le projet en cours n'est pas enregistré. Continuer quand même ?"), "Continuer", [this] { app.newProject(); }); else app.newProject(); }
        if (r == 2)
        {
            app.projectsFolder().createDirectory();
            chooser = std::make_unique<juce::FileChooser> ("Ouvrir un projet", app.projectsFolder(), "*.pforge");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c) { if (c.getResult().existsAsFile()) app.openProject (c.getResult()); });
        }
        if (r == 3) save (false);
        if (r == 7) carry();
        if (r == 4) save (true);
        if (r == 5) app.openProject (app.safetyFile());
        if (r == 6) { userFolder().createDirectory(); userFolder().revealToUser(); }
    });
}
void MainView::carry()
{
    chooser = std::make_unique<juce::FileChooser> (tr ("Où créer le dossier à emporter ? (clé USB, dossier synchronisé…)"), juce::File::getSpecialLocation (juce::File::userDesktopDirectory));
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& c) { if (c.getResult().isDirectory()) app.carry (c.getResult()); });
}
void MainView::save (bool as)
{
    if (! as && app.projectFile != juce::File()) { app.saveProject (app.projectFile); return; }
    app.projectsFolder().createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Enregistrer le projet", app.projectsFolder().getChildFile (juce::File::createLegalFileName (app.project.name) + ".pforge"), "*.pforge");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& c) { if (c.getResult() != juce::File()) app.saveProject (c.getResult().withFileExtension ("pforge")); });
}
bool MainView::keyPressed (const juce::KeyPress& k)
{
    const auto cmd = juce::ModifierKeys::commandModifier;
    if (k == juce::KeyPress ('z', cmd, 0)) { app.undo(); return true; }
    if (k == juce::KeyPress ('y', cmd, 0)) { app.redo(); return true; }
    if (k == juce::KeyPress ('s', cmd, 0)) { save (false); return true; }
    if (k == juce::KeyPress ('o', cmd, 0)) { openMenu(); return true; }
    if (pages[(size_t) current]->key (k)) return true;
    if (k == juce::KeyPress::spaceKey) { app.player.play (! app.player.playing()); return true; }
    return false;
}
void MainView::filesDropped (const juce::StringArray& files, int, int)
{
    juce::StringArray videos;
    bool heic = false;
    for (auto& f : files)
    {
        const juce::File x (f);
        if (x.hasFileExtension ("pforge")) { app.openProject (x); return; }
        if (x.hasFileExtension ("wav;mp3;flac;aif;aiff;ogg;m4a;aac;wma")) { app.openMusic (x); showPage (1); return; }
        if (x.isDirectory() || Importer::accepts (x)) videos.add (f);
        else if (x.hasFileExtension ("heic;heif")) heic = true;
    }
    if (heic) app.say (tr ("Les photos HEIC (iPhone) ne sont pas encore lues : convertis-les en JPG"));
    if (videos.isEmpty()) { if (! heic) app.say (tr ("Ce type de fichier n'est pas reconnu")); return; }
    app.importer.add (videos);
    showPage (0);
}
}
