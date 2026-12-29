#include "Pages.h"

namespace pf
{
// Toute l'interface est dessinee pour 1360 x 800 puis mise a l'echelle : elle reste lisible sur une tele 4K comme sur un portable.
class Holder : public juce::Component
{
public:
    explicit Holder (App& a) : view (a) { addAndMakeVisible (view); setSize (1360, 820); }
    void resized() override
    {
        const float s = juce::jmax (.4f, juce::jmin ((float) getWidth() / 1360.0f, (float) getHeight() / 800.0f));
        view.setTransform (juce::AffineTransform::scale (s));
        view.setBounds (0, 0, (int) std::ceil ((float) getWidth() / s), (int) std::ceil ((float) getHeight() / s));
    }
    MainView view;
};

class Window : public juce::DocumentWindow
{
public:
    explicit Window (App& a) : juce::DocumentWindow ("Picture Forge", Pal::bg, juce::DocumentWindow::allButtons), app (a)
    {
        setUsingNativeTitleBar (true);
        auto* h = new Holder (a);
        setContentOwned (h, true);
        setResizable (true, false);
        setResizeLimits (900, 540, 8000, 5000);
        const auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
        const float s = juce::jmin (1.6f, area.getWidth() * .94f / 1360, area.getHeight() * .9f / 820);
        centreWithSize ((int) (1360 * s), (int) (820 * s));
        setVisible (true);
        h->view.grabKeyboardFocus();
    }
    void closeButtonPressed() override
    {
        if (app.job.state().running) { askYes (tr ("Un rendu est en cours"), tr ("Il reprendra au dernier bloc fini la prochaine fois que tu le lanceras."), "Quitter", [] { juce::JUCEApplication::getInstance()->quit(); }); return; }
        juce::JUCEApplication::getInstance()->quit();
    }
    App& app;
};

class PictureForge : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Picture Forge"; }
    const juce::String getApplicationVersion() override { return PF_VERSION; }
    bool moreThanOneInstanceAllowed() override { return false; }
    void initialise (const juce::String& line) override
    {
        look = std::make_unique<Look>();
        juce::LookAndFeel::setDefaultLookAndFeel (look.get());
        app = std::make_unique<App>();
        window = std::make_unique<Window> (*app);
        const juce::File f (line.unquoted());
        if (line.isNotEmpty() && juce::File::isAbsolutePath (line.unquoted()) && f.hasFileExtension ("pforge")) app->openProject (f);
    }
    void shutdown() override
    {
        window.reset();
        app.reset();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        look.reset();
    }
    void systemRequestedQuit() override { quit(); }
private:
    std::unique_ptr<Look> look;
    std::unique_ptr<App> app;
    std::unique_ptr<Window> window;
};
}
START_JUCE_APPLICATION (pf::PictureForge)
