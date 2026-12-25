// TheUmbrella by Umberfield Audio: captures amps, pedals, cabinets, rooms and plugin chains as NAMs and IRs.
// The panel and everything behind it are Modular DAW's own (Source/app/Umbrella*.h there); this is the program around
// them: the interface, its settings, and the window.
#include "app/StripView.h"
#include "app/InsertHost.h"
#include "app/UmbrellaView.h"
#include "app/CrashLog.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace
{
    juce::File deviceFile() { return edition::dataFolder().getChildFile ("audio-device.xml"); }
}

class TheUmbrellaApp final : public juce::JUCEApplication, private juce::AudioIODeviceCallback, private juce::ChangeListener
{
public:
    const juce::String getApplicationName() override    { return edition::name(); }
    const juce::String getApplicationVersion() override { return MDAW_VERSION; }
    bool moreThanOneInstanceAllowed() override          { return false; }
    void anotherInstanceStarted (const juce::String&) override
    {
        if (window == nullptr) return;
        if (window->isMinimised()) window->setMinimised (false);
        window->toFront (true);
    }

    void initialise (const juce::String&) override
    {
        crashlog::install();
        const auto last = crashlog::takeLastReport();
        fitScreen();
        {
            using namespace umbrella;   // the settings page, in the panel's colours
            settingsLook.setColour (juce::ListBox::backgroundColourId, look::sheet);
            settingsLook.setColour (juce::ListBox::textColourId, look::ink);
            settingsLook.setColour (juce::ListBox::outlineColourId, look::ink);
            settingsLook.setColour (juce::ScrollBar::thumbColourId, look::soft);
        }

        const auto saved = juce::parseXML (deviceFile());
        devices.initialise (kChannels, kChannels, saved.get(), true);
        devices.addAudioCallback (this);
        devices.addChangeListener (this);

        host = std::make_unique<InsertHost>();
        window = std::make_unique<Window> (*host, devices, io);
        window->settingsB.onClick = [this] { showSettings(); };
        if (last.isNotEmpty())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "TheUmbrella closed unexpectedly last time",
                last + "\nThe full report is crash-previous.txt in " + crashlog::folder().getFullPathName() + ".");
    }

    void shutdown() override
    {
        settings.deleteAndZero();
        window.reset();   // its chain goes first, then the plugins' own windows, then the interface
        if (host != nullptr) host->closeAll();
        devices.removeChangeListener (this);
        devices.removeAudioCallback (this);
        saveDevice();
        devices.closeAudioDevice();
        host.reset();
    }
    void systemRequestedQuit() override { quit(); }

private:
    static constexpr int kChannels = 32;   // the most inputs and outputs it uses

    // the panel as large as the window allows, in the middle of it, always in its own proportions
    struct Stage final : juce::Component
    {
        explicit Stage (juce::Component& c) : panel (c) { setOpaque (true); addAndMakeVisible (panel); setSize (panel.getWidth(), panel.getHeight()); }
        void paint (juce::Graphics& g) override { g.fillAll (umbrella::look::paper); }
        void resized() override
        {
            const float w = (float) panel.getWidth(), h = (float) panel.getHeight(), s = std::min ((float) getWidth() / w, (float) getHeight() / h);
            if (s > 0) panel.setTransform (juce::AffineTransform::scale (s).translated (((float) getWidth() - w * s) / 2, ((float) getHeight() - h * s) / 2));
        }
        juce::Component& panel;
    };

    // One of the three buttons in the upper right corner, as in the other Umberfield standalones: a line, a square (two of
    // them when it restores) or a cross.
    struct CornerButton final : juce::Button
    {
        CornerButton (const juce::String& name, int kindToDraw) : Button (name), kind (kindToDraw) { setTitle (name); }
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto area = getLocalBounds().toFloat();
            const juce::Colour cream { kCream };
            const bool close = kind == juce::DocumentWindow::closeButton;
            if (over || down) { g.setColour (close ? juce::Colour (0xffa3271f) : cream.withAlpha (down ? 0.32f : 0.2f)); g.fillRect (area); }
            const auto box = area.withSizeKeepingCentre (10, 10);
            g.setColour (cream);
            if (close) { g.drawLine ({ box.getTopLeft(), box.getBottomRight() }, 1.5f); g.drawLine ({ box.getTopRight(), box.getBottomLeft() }, 1.5f); }
            else if (kind == juce::DocumentWindow::minimiseButton) g.fillRect (box.withSizeKeepingCentre (10, 1.5f));
            else if (! getToggleState()) g.drawRect (box, 1.5f);
            else
            {
                g.drawRect (box.withTrimmedTop (2.5f).withTrimmedRight (2.5f), 1.5f);
                g.fillRect (box.getX() + 2.5f, box.getY(), 7.5f, 1.5f); g.fillRect (box.getRight() - 1.5f, box.getY(), 1.5f, 7.5f);
            }
        }
        int kind;
    };
    static constexpr juce::uint32 kCream = 0xfff3e6c8;

    // the title bar; the panel keeps its own look
    struct BarLook final : juce::LookAndFeel_V4
    {
        BarLook()
        {
            auto scheme = getCurrentColourScheme();
            scheme.setUIColour (ColourScheme::widgetBackground, juce::Colour (0xff2b211a));
            scheme.setUIColour (ColourScheme::defaultText, juce::Colour (kCream));
            setColourScheme (scheme);
            setColour (juce::TextButton::buttonColourId, juce::Colour (0xff4a3a2d));
            setColour (juce::TextButton::textColourOffId, juce::Colour (kCream));
            setColour (juce::ComboBox::outlineColourId, juce::Colour (kCream).withAlpha (0.45f));   // round a button
        }
        juce::Button* createDocumentWindowButton (int kind) override
        {
            return new CornerButton (kind == juce::DocumentWindow::closeButton ? "Close" : kind == juce::DocumentWindow::minimiseButton ? "Minimize" : "Maximize", kind);
        }
        void positionDocumentWindowButtons (juce::DocumentWindow&, int x, int y, int w, int h, juce::Button* minimise, juce::Button* maximise, juce::Button* close, bool) override
        {
            const int width = juce::roundToInt ((float) h * 1.5f); int right = x + w;
            for (auto* b : { close, maximise, minimise }) if (b != nullptr) { right -= width; b->setBounds (right, y, width, h); }
        }
    };

    // the screen without the taskbar
    static juce::Rectangle<int> screenOf (juce::Rectangle<int> bounds)
    {
        const auto& all = juce::Desktop::getInstance().getDisplays();
        if (auto* d = all.getDisplayForRect (bounds)) return d->userArea;
        return {};
    }
    // an edge that is dragged stops at the edge of the screen
    struct Edges final : juce::ComponentBoundsConstrainer
    {
        void checkBounds (juce::Rectangle<int>& b, const juce::Rectangle<int>& old, const juce::Rectangle<int>& limits, bool top, bool left, bool bottom, bool right) override
        {
            ComponentBoundsConstrainer::checkBounds (b, old, limits, top, left, bottom, right);
            const auto a = screenOf (old);
            if (a.isEmpty()) return;
            if (right && b.getRight() > a.getRight()) b.setRight (std::max (old.getRight(), a.getRight()));
            if (bottom && b.getBottom() > a.getBottom()) b.setBottom (std::max (old.getBottom(), a.getBottom()));
            if (left && b.getX() < a.getX()) b.setLeft (std::min (old.getX(), a.getX()));
            if (top && b.getY() < a.getY()) b.setTop (std::min (old.getY(), a.getY()));
        }
    };
    struct WindowParts { Edges edges; BarLook barLook; };   // a base, so that these outlive the window that points to them

    struct Window final : private WindowParts, juce::DocumentWindow
    {
        Window (InsertHost& h, juce::AudioDeviceManager& d, umbrella::DevicePass& p)
            : DocumentWindow (edition::title(), umbrella::look::paper, allButtons), view (h, d, p), stage (view)
        {
            setUsingNativeTitleBar (false);   // it is drawn here, so that Audio settings can sit in it
            setLookAndFeel (&barLook);
            setTitleBarHeight (30);
            stage.setLookAndFeel (&juce::LookAndFeel::getDefaultLookAndFeel());
            settingsB.setTooltip ("Your interface, its inputs and outputs, and the buffer size");
            Component::addAndMakeVisible (settingsB);
            setContentNonOwned (&stage, true);
            setResizable (true, false);
            edges.setMinimumSize (umbrella::look::kWidth / 2, umbrella::look::kHeight / 2);
            edges.setMinimumOnscreenAmounts (0xffffff, 48, 24, 48);   // the title bar stays within reach
            setConstrainer (&edges);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        ~Window() override { setLookAndFeel (nullptr); setConstrainer (nullptr); }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
        void maximiseButtonPressed() override
        {
           #if JUCE_MAC   // fill the desktop below the menu bar, rather than moving to a full-screen space of its own
            if (! zoomed) { before = getBounds(); zoomed = true; setBounds (screenOf (before)); }
            else          { zoomed = false; setBounds (before); }
           #else
            DocumentWindow::maximiseButtonPressed();
           #endif
        }
        void resized() override
        {
            DocumentWindow::resized();
            const auto bar = getTitleBarArea();
            settingsB.setBounds (bar.getX() + 6, bar.getY() + 4, 112, bar.getHeight() - 8);
            if (auto* b = getMaximiseButton()) { const bool big = zoomed || isFullScreen(); b->setToggleState (big, juce::dontSendNotification); b->setTitle (big ? "Restore" : "Maximize"); }
        }
        juce::TextButton settingsB { "Audio settings" };
        umbrella::View view;
        Stage stage;
        bool zoomed = false;
        juce::Rectangle<int> before;
    };

    // the size it opens at: on a small screen everything is drawn a little smaller, so its bottom line stays in view
    static void fitScreen()
    {
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto a = d->userArea.toFloat();
            const float s = std::min (a.getWidth() / (float) (umbrella::look::kWidth + 12), a.getHeight() / (float) (umbrella::look::kHeight + 44));
            if (s < 1.0f) juce::Desktop::getInstance().setGlobalScaleFactor (std::max (0.6f, s));
        }
    }

    void showSettings()
    {
        if (settings != nullptr) { settings->toFront (true); return; }
        if (io.active()) window->view.leave();   // nothing plays or records while the interface changes
        auto* page = new juce::AudioDeviceSelectorComponent (devices, 0, kChannels, 0, kChannels, false, false, false, false);
        page->setLookAndFeel (&settingsLook);
        page->setSize (540, 520);
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (page);
        o.dialogTitle = "Audio settings";
        o.dialogBackgroundColour = umbrella::look::paper;
        o.componentToCentreAround = window.get();
        o.useNativeTitleBar = true;
        o.resizable = false;
        settings = o.launchAsync();
        if (settings != nullptr) darkTitleBar (*settings);
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override { saveDevice(); }
    void saveDevice()
    {
        if (const auto xml = devices.createStateXml()) { deviceFile().getParentDirectory().createDirectory(); xml->writeTo (deviceFile()); }
    }

    // the interface: TheUmbrella has it while it captures or plays, and it is silent the rest of the time
    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n, const juce::AudioIODeviceCallbackContext&) override
    {
        if (io.process (in, numIn, out, numOut, n)) return;
        for (int c = 0; c < numOut; ++c) if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);
    }
    void audioDeviceAboutToStart (juce::AudioIODevice*) override {}
    void audioDeviceStopped() override {}

    umbrella::look::Style settingsLook;
    juce::AudioDeviceManager devices;
    umbrella::DevicePass io;
    std::unique_ptr<InsertHost> host;
    std::unique_ptr<Window> window;
    juce::Component::SafePointer<juce::DialogWindow> settings;
};

START_JUCE_APPLICATION (TheUmbrellaApp)
