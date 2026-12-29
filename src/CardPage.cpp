#include "Pages.h"

namespace pf
{
// L'ecran « Carte » : ce que la carte graphique sait faire, mesure sur cette machine.
class CardPage : public Page, private juce::Timer
{
public:
    explicit CardPage (App& a) : Page (a)
    {
        addAndMakeVisible (go2); addAndMakeVisible (stop);
        go2.amber = true;
        go2.onClick = [this]
        {
            if (app.job.state().running || app.importer.busy()) { app.say (tr ("Attends la fin de l'import ou du rendu : sinon les durées seraient fausses")); return; }
            app.testCard();
            refresh();
        };
        stop.onClick = [this] { app.stopCardTest(); };
        for (int i = 0; i < Card::numTasks; ++i)
        {
            auto* c = boxes.add (new juce::ComboBox());
            addAndMakeVisible (c);
            c->onChange = [this, i, c] { if (c->getSelectedId() > 0) { Card::get().choose (i, c->getSelectedId() - 1); rearrange(); } };
        }
        startTimerHz (8);
    }
    ~CardPage() override { if (helper.joinable()) helper.join(); }
    void rearrange()
    {   // rouvrir un modele peut prendre quelques secondes : jamais sur le fil de l'ecran
        if (helper.joinable()) helper.join();
        helper = std::thread ([this] { app.ai.arrange(); });
        app.bank.cutter = std::make_shared<Cutter> (app.bank);
        app.sendChangeMessage();
    }
    void refresh() override
    {
        const auto& card = Card::get();
        const bool busy = app.cardTest().running;
        for (int i = 0; i < Card::numTasks; ++i)
        {
            auto& c = *boxes[i];
            const auto r = card.row (i);
            c.clear (juce::dontSendNotification);
            if (card.present()) c.addItem ("Carte", Card::card + 1);
            c.addItem ("Processeur", Card::cpu + 1);
            if (Card::allows (i, Card::off)) c.addItem (tr ("Éteint"), Card::off + 1);
            c.setSelectedId (r.where + 1, juce::dontSendNotification);
            c.setEnabled (! busy);
        }
        go2.setEnabled (! busy); stop.setVisible (busy);
        repaint();
    }
    void timerCallback() override
    {
        if (! isShowing()) return;
        const bool busy = app.cardTest().running;
        if (busy != was) { was = busy; refresh(); }
        if (busy) repaint (a1);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        a1 = r.removeFromLeft (juce::jmin (400, getWidth() * 3 / 10)); r.removeFromLeft (8);
        a2 = r;
        auto q = a1.reduced (14).withTrimmedTop (30);
        q.removeFromTop (124);
        go2.setBounds (q.removeFromTop (36));
        q.removeFromTop (8);
        progress = q.removeFromTop (74);
        stop.setBounds (progress.withTrimmedTop (46).withHeight (26).withWidth (100));
        words = q.withTrimmedTop (10);
        auto t = a2.reduced (14, 10).withTrimmedTop (30);
        head = t.removeFromTop (24);
        const int h = juce::jmin (64, t.getHeight() / Card::numTasks);
        for (int i = 0; i < Card::numTasks; ++i)
        {
            lines[i] = t.removeFromTop (h);
            boxes[i]->setBounds (lines[i].withLeft (lines[i].getRight() - 124).withSizeKeepingCentre (124, 27));
        }
    }
    static juce::String duration (double ms) { return ms < 0 ? juce::String ("-") : (ms < 10 ? juce::String (ms, 1).replaceCharacter ('.', ',') + " ms" : (ms < 1500 ? juce::String (juce::roundToInt (ms)) + " ms" : juce::String (ms / 1000, 1).replaceCharacter ('.', ',') + " s")); }
    void paint (juce::Graphics& g) override
    {
        const auto& card = Card::get();
        const auto test = app.cardTest();
        drawPanel (g, a1, "LA CARTE GRAPHIQUE");
        auto q = a1.reduced (14).withTrimmedTop (32);
        g.setColour (card.present() ? juce::Colours::white : Pal::dim); g.setFont (Pal::sans (18, true));
        g.drawFittedText (card.present() ? card.name() : tr ("Aucune carte trouvée"), q.removeFromTop (28), juce::Justification::centredLeft, 1, .7f);
        g.setColour (Pal::dim); g.setFont (Pal::sans (13));
        g.drawText (card.memory() >= .5 ? juce::String (card.memory(), 0) + tr (" Go de mémoire") : (card.present() ? tr ("mémoire partagée avec l'ordinateur") : tr ("le processeur fait tout, comme avant")), q.removeFromTop (20), juce::Justification::centredLeft);
        q.removeFromTop (8);
        g.setColour (card.tested() ? Pal::amberLight : Pal::text); g.setFont (Pal::sans (13.5f));
        g.drawFittedText (card.summary(), q.removeFromTop (44), juce::Justification::topLeft, 2, .9f);
        if (test.running || test.message.isNotEmpty())
        {
            auto p = progress;
            g.setColour (Pal::text); g.setFont (Pal::sans (13));
            if (test.running)
            {
                g.drawFittedText (test.message, p.removeFromTop (20), juce::Justification::centredLeft, 1, .8f);
                p.removeFromTop (6);
                const auto bar = p.removeFromTop (8).toFloat();
                g.setColour (Pal::grid); g.fillRect (bar); g.setColour (Pal::red); g.fillRect (bar.withWidth (bar.getWidth() * test.progress));
            }
        }
        g.setColour (Pal::dim); g.setFont (Pal::sans (13));
        g.drawFittedText (tr ("Le test dure une ou deux minutes. Chaque travail est fait deux fois, par le processeur puis par la carte. La carte n'est choisie que si elle donne le même résultat, plus vite.\n\n"
                              "À refaire quand tu changes de machine : les réglages sont gardés avec le nom de la carte.\n\nSi la carte lâche en plein travail, le processeur prend la suite et rien n'est perdu."), words, juce::Justification::topLeft, 14, 1);

        drawPanel (g, a2, "QUI FAIT QUOI", tr ("durée par image"));
        auto cells = [&] (juce::Rectangle<int> l, const juce::String& a, const juce::String& b, juce::Colour ca, juce::Colour cb)
        {
            l.removeFromRight (142);
            g.setColour (cb); g.drawText (b, l.removeFromRight (90), juce::Justification::centredRight);
            g.setColour (ca); g.drawText (a, l.removeFromRight (100), juce::Justification::centredRight);
        };
        g.setFont (Pal::sans (12)); cells (head, "processeur", "carte", Pal::dim, Pal::dim);
        for (int i = 0; i < Card::numTasks; ++i)
        {
            auto l = lines[i];
            const auto r = card.row (i);
            g.setColour (Pal::grid); g.fillRect (l.removeFromTop (1));
            g.setFont (Pal::mono (13.5f));
            cells (l, duration (r.cpuMs), duration (r.cardMs), r.where == Card::cpu ? Pal::amberLight : Pal::dim, r.where == Card::card ? Pal::amberLight : Pal::dim);
            auto t = l.withTrimmedRight (142 + 190 + 10);
            t = t.withSizeKeepingCentre (t.getWidth(), juce::jmin (44, t.getHeight()));
            g.setColour (r.where == Card::off ? Pal::dim : juce::Colours::white); g.setFont (Pal::sans (14, true));
            g.drawFittedText (Card::taskName (i), t.removeFromTop (t.getHeight() / 2), juce::Justification::bottomLeft, 1, .8f);
            g.setColour (r.note.isNotEmpty() ? Pal::amber.withAlpha (.8f) : Pal::dim); g.setFont (Pal::sans (12.5f));
            g.drawFittedText (r.note.isNotEmpty() ? r.note : Card::taskHelp (i), t, juce::Justification::topLeft, 1, .7f);
        }
    }
private:
    Btn go2 { "TESTER LA CARTE" }, stop { tr ("Arrêter") };
    juce::OwnedArray<juce::ComboBox> boxes;
    juce::Rectangle<int> a1, a2, progress, words, head, lines[Card::numTasks];
    std::thread helper;
    bool was = false;
};
std::unique_ptr<Page> makeCardPage (App& a) { return std::make_unique<CardPage> (a); }
}
