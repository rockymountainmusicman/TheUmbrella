// TheUmbrella as a plugin: the same panel as the program, with the DAW's track for its interface.
//
// One copy is a loop, as with TheCapture: the track's output carries the test signal to a bus (another channel, with an amp
// made of plugins) or to the audio card (real gear), and the track's input brings back what comes of it. It is silent when
// it isn't capturing, so the loop can't feed back.
//
// Some DAWs refuse a loop between channels. For those there can be two copies: one in front of the amp, that the signal
// comes out of, and one after it or on the bus it feeds, that records. Copies in the same process know each other.
#include "app/StripView.h"
#include "app/InsertHost.h"
#include "app/UmbrellaView.h"
#include "Plugin.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace
{
    // every copy in this process
    struct Copies
    {
        juce::SpinLock lock;   // held for a moment only: while the list changes, and while a track looks who is sending through it
        std::vector<TheUmbrellaPlugin*> all;
        int next = 1;
    };
    Copies& copies() { static Copies c; return c; }
    constexpr int kOwnOutputs = 2, kPartners = 8;
}

//======================================================================================================================
struct TheUmbrellaPlugin::Inner
{
    explicit Inner (TheUmbrellaPlugin& p) : plugin (p)
    {
        io.elsewhere = [this] (int out) { return umbrella::DevicePass::Elsewhere { out >= kOwnOutputs, rolling.load() }; };
    }

    // the track, dressed as an interface for the panel
    struct Track final : juce::AudioIODevice
    {
        explicit Track (Inner& i) : AudioIODevice ("Your DAW", "Your DAW"), inner (i) {}
        juce::StringArray getOutputChannelNames() override
        {
            juce::StringArray v { "This track", "This track, right side only" };
            for (auto& [id, name] : inner.others()) v.add (name);
            return v;
        }
        juce::StringArray getInputChannelNames() override
        { return inner.plugin.getTotalNumInputChannels() > 1 ? juce::StringArray { "Input, left", "Input, right" } : juce::StringArray { "Input" }; }
        juce::Array<double> getAvailableSampleRates() override { return { getCurrentSampleRate() }; }
        juce::Array<int> getAvailableBufferSizes() override { return { getCurrentBufferSizeSamples() }; }
        int getDefaultBufferSize() override { return getCurrentBufferSizeSamples(); }
        juce::String open (const juce::BigInteger&, const juce::BigInteger&, double, int) override { opened = true; return {}; }
        void close() override { opened = false; }
        bool isOpen() override { return opened; }
        void start (juce::AudioIODeviceCallback*) override { going = true; }
        void stop() override { going = false; }
        bool isPlaying() override { return going; }
        juce::String getLastError() override { return {}; }
        int getCurrentBufferSizeSamples() override { return inner.plugin.getBlockSize() > 0 ? inner.plugin.getBlockSize() : 512; }
        double getCurrentSampleRate() override { return inner.plugin.getSampleRate() > 0 ? inner.plugin.getSampleRate() : 48000.0; }
        int getCurrentBitDepth() override { return 32; }
        juce::BigInteger getActiveOutputChannels() const override { return first (kOwnOutputs + kPartners); }
        juce::BigInteger getActiveInputChannels() const override { return first (2); }
        int getOutputLatencyInSamples() override { return 0; }
        int getInputLatencyInSamples() override { return 0; }
        int getXRunCount() const noexcept override { return 0; }
        static juce::BigInteger first (int n) { juce::BigInteger b; b.setRange (0, n, true); return b; }
        Inner& inner;
        bool opened = false, going = false;
    };
    struct Tracks final : juce::AudioIODeviceType
    {
        explicit Tracks (Inner& i) : AudioIODeviceType ("Your DAW"), inner (i) {}
        void scanForDevices() override {}
        juce::StringArray getDeviceNames (bool) const override { return { "Your DAW" }; }
        int getDefaultDeviceIndex (bool) const override { return 0; }
        int getIndexOfDevice (juce::AudioIODevice* d, bool) const override { return d != nullptr ? 0 : -1; }
        bool hasSeparateInputsAndOutputs() const override { return false; }
        juce::AudioIODevice* createDevice (const juce::String&, const juce::String&) override { return new Track (inner); }
        Inner& inner;
    };

    // the other copies: message thread. Their order is their place in the list of outputs, which must stand still during a pass.
    std::vector<std::pair<int, juce::String>> others()
    {
        if (! io.active())
        {
            std::vector<std::pair<int, juce::String>> v; v.reserve ((size_t) kPartners);
            {
                const juce::SpinLock::ScopedLockType hold (copies().lock);
                for (auto* p : copies().all) if (p != &plugin && v.size() < (size_t) kPartners) v.emplace_back (p->inner->id, p->inner->trackName);
            }
            for (auto& [n, name] : v) name = "TheUmbrella on " + (name.isEmpty() ? "another track (" + juce::String (n) + ")" : name);
            for (size_t i = 0; i < (size_t) kPartners; ++i) partner[i] = i < v.size() ? v[i].first : 0;
            known = v;
        }
        return known;
    }

    void makePanel()
    {
        if (view != nullptr) return;
        devices.addAudioDeviceType (std::make_unique<Tracks> (*this));
        devices.setCurrentAudioDeviceType ("Your DAW", true);
        devices.initialise (2, kOwnOutputs + kPartners, nullptr, true, "Your DAW");
        host = std::make_unique<InsertHost>();
        view = std::make_unique<umbrella::View> (*host, devices, io);
        view->followDevice();   // its inputs and outputs have to be there before the setup can choose among them
        if (setup != nullptr) view->applyTemplate (*setup);
    }

    TheUmbrellaPlugin& plugin;
    int id = 0;
    juce::String trackName;
    std::array<std::atomic<int>, (size_t) kPartners> partner {};   // the copies behind the outputs after our own
    std::vector<std::pair<int, juce::String>> known;
    std::atomic<bool> rolling { false };                  // the song is playing
    std::unique_ptr<juce::XmlElement> setup;              // from the session, until there is a panel to put it in

    umbrella::DevicePass io;
    juce::AudioDeviceManager devices;
    std::unique_ptr<InsertHost> host;
    std::unique_ptr<umbrella::View> view;                 // outlives the plugin's window, so a capture goes on when that is closed
    juce::Point<int> size { umbrella::look::kWidth * 4 / 5, umbrella::look::kHeight * 4 / 5 };
};

//======================================================================================================================
class TheUmbrellaEditor final : public juce::AudioProcessorEditor
{
public:
    explicit TheUmbrellaEditor (TheUmbrellaPlugin& p) : AudioProcessorEditor (p), inner (*p.inner)
    {
        setOpaque (true);
        inner.makePanel();
        addAndMakeVisible (*inner.view);
        const auto start = inner.size;
        setResizable (true, true);
        setResizeLimits (umbrella::look::kWidth / 2, umbrella::look::kHeight / 2, umbrella::look::kWidth * 3, umbrella::look::kHeight * 3);
        getConstrainer()->setFixedAspectRatio ((double) umbrella::look::kWidth / umbrella::look::kHeight);
        setSize (start.x, start.y);
    }
    ~TheUmbrellaEditor() override
    {
        if (inner.io.active() && ! inner.io.isRecording()) inner.view->leave();   // nothing plays on behind a closed window
        removeChildComponent (inner.view.get());
    }
    void paint (juce::Graphics& g) override { g.fillAll (umbrella::look::paper); }
    void resized() override
    {
        inner.size = { getWidth(), getHeight() };
        const float s = std::min ((float) getWidth() / (float) umbrella::look::kWidth, (float) getHeight() / (float) umbrella::look::kHeight);
        inner.view->setTransform (juce::AffineTransform::scale (s).translated (((float) getWidth() - s * (float) umbrella::look::kWidth) / 2, ((float) getHeight() - s * (float) umbrella::look::kHeight) / 2));
    }

private:
    TheUmbrellaPlugin::Inner& inner;
};

//======================================================================================================================
TheUmbrellaPlugin::TheUmbrellaPlugin()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      inner (std::make_unique<Inner> (*this))
{
    const juce::SpinLock::ScopedLockType hold (copies().lock);
    inner->id = copies().next++;
    copies().all.push_back (this);
}

TheUmbrellaPlugin::~TheUmbrellaPlugin()
{
    {
        const juce::SpinLock::ScopedLockType hold (copies().lock);
        auto& all = copies().all;
        all.erase (std::remove (all.begin(), all.end(), this), all.end());
    }
    inner->view.reset();   // its chain goes first, then the plugins' own windows
    if (inner->host != nullptr) inner->host->closeAll();
}

bool TheUmbrellaPlugin::isBusesLayoutSupported (const BusesLayout& l) const
{
    auto ok = [] (const juce::AudioChannelSet& s) { return s == juce::AudioChannelSet::mono() || s == juce::AudioChannelSet::stereo(); };
    return ok (l.getMainInputChannelSet()) && ok (l.getMainOutputChannelSet());
}

void TheUmbrellaPlugin::updateTrackProperties (const TrackProperties& t)
{
    const juce::SpinLock::ScopedLockType hold (copies().lock);
    inner->trackName = t.name.value_or (juce::String());
}

void TheUmbrellaPlugin::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals quick;
    auto song = umbrella::DevicePass::kNoTime;
    if (auto* h = getPlayHead())
        if (const auto p = h->getPosition(); p.hasValue() && p->getIsPlaying())
            if (const auto t = p->getTimeInSamples(); t.hasValue()) song = (long long) *t;
    inner->rolling = song != umbrella::DevicePass::kNoTime;

    const int n = b.getNumSamples(), ins = std::min (2, getTotalNumInputChannels()), outs = std::min (2, getTotalNumOutputChannels());
    // our own pass. It clears the outputs as it goes, and they are the inputs' memory too.
    if (heard.getNumSamples() < n) heard.setSize (2, n, false, false, true);
    for (int c = 0; c < ins; ++c) heard.copyFrom (c, 0, b, c, 0, n);
    const int target = inner->io.output();
    float* const mine[2] { outs > 1 || target != 1 ? b.getWritePointer (0) : nullptr, outs > 1 ? b.getWritePointer (1) : target == 1 ? b.getWritePointer (0) : nullptr };
    if (inner->io.process (heard.getArrayOfReadPointers(), ins, mine, 2, n, song))
    {
        if (target == 0 && outs > 1 && inner->io.isRecording()) b.copyFrom (1, 0, b, 0, 0, n);   // "This track" is both sides
        return;
    }
    // someone else's
    {
        const juce::SpinLock::ScopedLockType hold (copies().lock);
        for (auto* p : copies().all)
        {
            if (p == this) continue;
            const int out = p->inner->io.output() - kOwnOutputs;
            if (out >= 0 && out < kPartners && p->inner->partner[(size_t) out].load() == inner->id && p->inner->io.send (b.getArrayOfWritePointers(), outs, n, song)) return;
        }
    }
    b.clear();
}

juce::AudioProcessorEditor* TheUmbrellaPlugin::createEditor() { return new TheUmbrellaEditor (*this); }

void TheUmbrellaPlugin::getStateInformation (juce::MemoryBlock& to)
{
    juce::XmlElement x ("TheUmbrella");
    x.setAttribute ("width", inner->size.x); x.setAttribute ("height", inner->size.y);
    if (inner->view != nullptr && juce::MessageManager::existsAndIsCurrentThread()) x.addChildElement (inner->view->currentSetup().release());
    else if (inner->setup != nullptr) x.addChildElement (new juce::XmlElement (*inner->setup));
    copyXmlToBinary (x, to);
}

void TheUmbrellaPlugin::setStateInformation (const void* data, int bytes)
{
    const auto x = getXmlFromBinary (data, bytes);
    if (x == nullptr || ! x->hasTagName ("TheUmbrella")) return;
    inner->size = { juce::jlimit (umbrella::look::kWidth / 2, umbrella::look::kWidth * 3, x->getIntAttribute ("width", inner->size.x)),
                    juce::jlimit (umbrella::look::kHeight / 2, umbrella::look::kHeight * 3, x->getIntAttribute ("height", inner->size.y)) };
    if (auto* s = x->getChildByName ("UmbrellaTemplate"))
    {
        inner->setup = std::make_unique<juce::XmlElement> (*s);
        if (inner->view != nullptr && juce::MessageManager::existsAndIsCurrentThread()) inner->view->applyTemplate (*inner->setup);
    }
}

umbrella::View& TheUmbrellaPlugin::panel() { inner->makePanel(); return *inner->view; }

#ifndef THEUMBRELLA_TEST
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TheUmbrellaPlugin(); }
#endif
