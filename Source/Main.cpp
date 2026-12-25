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
        window->view.audioSettings = [this] { showSettings(); };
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

    struct Window final : juce::DocumentWindow
    {
        Window (InsertHost& h, juce::AudioDeviceManager& d, umbrella::DevicePass& p)
            : DocumentWindow (edition::title(), umbrella::look::paper, allButtons), view (h, d, p), stage (view)
        {
            setUsingNativeTitleBar (true);
            setContentNonOwned (&stage, true);
            setResizable (true, false);
            // never larger than the screen it is on, so its corner stays within reach
            const auto* s = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
            const auto most = s != nullptr ? s->userArea : juce::Rectangle<int> (umbrella::look::kWidth, umbrella::look::kHeight);
            setResizeLimits (umbrella::look::kWidth / 2, umbrella::look::kHeight / 2, std::max (umbrella::look::kWidth, most.getWidth()), std::max (umbrella::look::kHeight, most.getHeight()));
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
            darkTitleBar (*this);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
        umbrella::View view;
        Stage stage;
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
