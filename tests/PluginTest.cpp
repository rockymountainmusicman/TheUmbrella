// TheUmbrella's plugin in a DAW that isn't there.
//   PluginTest                       the routing, with an IR's sweep (13 seconds of audio, run as fast as it goes)
//   MDAW_TEST_SIGNAL=input.wav       two whole NAM captures instead (NAM's own signal; run it with a HOME of its own)
//   MDAW_PICTURES=folder             pictures of the window
#include "app/StripView.h"
#include "app/InsertHost.h"
#include "app/UmbrellaView.h"
#include "Plugin.h"

using namespace umbrella;
static int failures = 0;
static void check (bool ok, const juce::String& what) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what.toRawUTF8()); std::fflush (stdout); if (! ok) ++failures; }
static void runFor (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

// the song's position, for one track
struct Song final : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setIsPlaying (playing); p.setTimeInSamples (at); return p; }
    bool playing = false; juce::int64 at = 0;
};

// Two tracks. One copy: track 1 (TheUmbrella) > bus > track 2 (an amp) > bus > track 1's input, a block later, as DAWs that allow it do.
// Two copies on one track, the amp between them, or on two tracks: the first in front of the amp, the second after it, each run by its own thread and the first one's ahead by a changing number of blocks.
struct Daw final : juce::Thread
{
    static constexpr int kBlock = 256;
    Daw (double sampleRate, bool twoCopies, int channels = 2, bool oneTrack = false) : Thread ("daw"), rate (sampleRate), two (twoCopies), together (oneTrack)
    {
        for (auto* p : two ? std::vector<TheUmbrellaPlugin*> { &panelled, front.get() } : std::vector<TheUmbrellaPlugin*> { &panelled })
        {
            const auto set = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
            juce::AudioProcessor::BusesLayout l; l.inputBuses.add (set); l.outputBuses.add (set);
            ok = ok && p->setBusesLayout (l);
            p->setRateAndBufferSizeDetails (rate, kBlock);
            p->prepareToPlay (rate, kBlock);
        }
        panelled.setPlayHead (&here);
        if (two) front->setPlayHead (&there);
        if (two) front->updateTrackProperties ({ juce::String ("My amp"), {} });
        startThread();
    }
    ~Daw() override { stopThread (5000); }

    // a dark, driven amp, 40 samples late
    void amp (juce::AudioBuffer<float>& b)
    {
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            low += 0.5f * (0.5f * std::tanh (drive * b.getSample (0, i)) - low);
            line[w] = low; w = (w + 1) % line.size();
            for (int c = 0; c < b.getNumChannels(); ++c) b.setSample (c, i, line[w]);
        }
    }
    void run() override
    {
        const int ch = panelled.getTotalNumInputChannels();
        juce::MidiBuffer none; juce::AudioBuffer<float> bus (ch, kBlock); bus.clear();
        juce::int64 song = 48000;
        if (two && together)
        {
            for (int k = 0; ! threadShouldExit(); ++k)
            {
                here.playing = there.playing = playing; if (playing) { here.at = there.at = song; song += kBlock; }
                bus.clear();
                front->processBlock (bus, none); amp (bus); panelled.processBlock (bus, none);
                if (const float l = bus.getMagnitude (0, kBlock); l > loudest) loudest = l;
                if (k % 40 == 0) sleep (1);
            }
            return;
        }
        if (two)   // the front track, as far ahead as this one lets it be
        {
            struct Front final : juce::Thread
            {
                Front (Daw& d) : Thread ("front"), daw (d) { startThread(); }
                ~Front() override { stopThread (5000); }
                void run() override
                {
                    juce::MidiBuffer none; juce::Random rng (9); juce::int64 at = 48000; bool was = false;
                    while (! threadShouldExit())
                    {
                        { const juce::ScopedLock l (daw.lock); if ((int) daw.queue.size() > 1 + rng.nextInt (6)) { const juce::ScopedUnlock u (daw.lock); sleep (0); continue; } }
                        juce::AudioBuffer<float> b (daw.panelled.getTotalNumInputChannels(), kBlock); b.clear();
                        const bool on = daw.playing;
                        if (on && ! was) at = 48000; was = on;
                        daw.there.playing = on; daw.there.at = at; if (on) at += kBlock;
                        daw.front->processBlock (b, none);
                        daw.amp (b);
                        const juce::ScopedLock l (daw.lock); daw.queue.push_back ({ std::move (b), daw.there.at, on });
                    }
                }
                Daw& daw;
            } other (*this);
            while (! threadShouldExit())
            {
                if (asleep) { sleep (2); continue; }
                Passed p;
                { const juce::ScopedLock l (lock); if (queue.empty()) { const juce::ScopedUnlock u (lock); sleep (0); continue; } p = std::move (queue.front()); queue.pop_front(); }
                here.playing = p.playing; here.at = p.at + (jump ? 96000 : 0);
                if (const float l = p.sound.getMagnitude (0, kBlock); l > arrived) arrived = l;
                panelled.processBlock (p.sound, none);
                if (const float l = p.sound.getMagnitude (0, kBlock); l > loudest) loudest = l;
                if (slow) sleep (3);
            }
            return;
        }
        for (int k = 0; ! threadShouldExit(); ++k)
        {
            if (asleep) { sleep (2); continue; }
            here.playing = playing; if (playing) { here.at = song; song += kBlock; }
            panelled.processBlock (bus, none);   // what came back a block ago goes in, the signal comes out
            if (const float l = bus.getMagnitude (0, kBlock); l > loudest) loudest = l;
            amp (bus);
            if (tap) bus.applyGain (2.0f);       // more than one round the loop: it would run away if anything went through
            if (slow || k % 40 == 0) sleep (1);
        }
    }

    struct Passed { juce::AudioBuffer<float> sound; juce::int64 at = 0; bool playing = false; };
    double rate; bool two, together, ok = true;
    TheUmbrellaPlugin panelled;
    std::unique_ptr<TheUmbrellaPlugin> front { two ? std::make_unique<TheUmbrellaPlugin>() : nullptr };
    Song here, there;
    juce::CriticalSection lock; std::deque<Passed> queue;
    std::vector<float> line = std::vector<float> (40, 0.0f); size_t w = 0; float low = 0;
    std::atomic<bool> playing { false }, asleep { false }, jump { false }, slow { false }, tap { false };
    std::atomic<float> drive { 1.0f }, loudest { 0.0f }, arrived { 0.0f };   // what leaves the track, and what the front one brought to it
};

static juce::TextButton* button (juce::Component& v, const juce::String& text)
{
    for (auto* c : v.getChildren()) if (auto* b = dynamic_cast<juce::TextButton*> (c); b != nullptr && b->isVisible() && b->isEnabled() && b->getButtonText() == text) return b;
    return nullptr;
}
static bool waitFor (juce::Component& v, const juce::String& text, double seconds)
{
    const auto end = juce::Time::getMillisecondCounterHiRes() + seconds * 1000;
    while (juce::Time::getMillisecondCounterHiRes() < end) { runFor (30); if (button (v, text) != nullptr) return true; }
    return false;
}
static bool press (juce::Component& v, const juce::String& text) { auto* b = button (v, text); if (b != nullptr) b->onClick(); return b != nullptr; }
// the plugin's window, closed as a DAW closes it
struct Close { void operator() (juce::AudioProcessorEditor* e) const { e->processor.editorBeingDeleted (e); delete e; } };
static std::unique_ptr<juce::AudioProcessorEditor, Close> window (TheUmbrellaPlugin& p) { return std::unique_ptr<juce::AudioProcessorEditor, Close> (p.createEditorIfNeeded()); }
static juce::ComboBox* sender (juce::Component& v) { for (auto* c : v.getChildren()) if (auto* b = dynamic_cast<juce::ComboBox*> (c); b != nullptr && b->getNumItems() > 0 && b->getItemText (0) == "This track") return b; return nullptr; }
static void picture (juce::Component& v, const juce::String& name)
{
    const auto dir = juce::SystemStats::getEnvironmentVariable ("MDAW_PICTURES", {});
    if (dir.isEmpty()) return;
    auto f = juce::File (dir).getChildFile (name + ".png"); f.deleteFile();
    juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (v.createComponentSnapshot (v.getLocalBounds(), true, 1.5f), o);
}

// the amp's IR, by both ways round: it must be the same one, whichever way the sound went
static Mono captured (Daw& d, View& v, const juce::String& what)
{
    const auto before = ir::home().getNumberOfChildFiles (juce::File::findFiles, "*.wav");
    for (auto* c : v.getChildren()) if (auto* s = dynamic_cast<juce::Slider*> (c); s != nullptr && s->isVisible() && s->getMinimum() == -40.0) s->setValue (-6.0, juce::sendNotificationSync);
    press (v, "Check");
    const bool checked = waitFor (v, "Capture", 40);
    if (checked) picture (v, what + ", checked");
    press (v, "Capture");
    const bool saved = waitFor (v, "Play", 60) && ir::home().getNumberOfChildFiles (juce::File::findFiles, "*.wav") == before + 1;
    if (! saved) picture (v, what + ", FAILED");
    check (d.ok && checked && saved, what + ": checked, captured and saved");
    juce::File newest;
    for (auto& f : ir::home().findChildFiles (juce::File::findFiles, false, "*.wav")) if (newest == juce::File() || f.getLastModificationTime() >= newest.getLastModificationTime()) newest = f;
    double rate = 0;
    auto y = readWav (newest, rate);
    if (saved) newest.deleteFile();
    press (v, "New capture");
    waitFor (v, "Check", 5);
    return y;
}
// how different they are, after the best gain, and after the best move in time of up to 3 samples: at 44.1 kHz a round trip
// isn't a whole number of 48 kHz samples, so two ways of different length leave the same IR a fraction of one apart
static double unlike (Mono a, Mono b)
{
    a.resize (std::min ({ a.size(), b.size(), (size_t) 4000 })); b.resize (a.size());
    juce::dsp::FFT fft (13);
    using C = std::complex<float>;
    std::vector<C> x (8192), X (8192), y (8192), Y (8192);
    double best = 1.0, aa = 0, bb = 0;
    for (size_t i = 0; i < a.size(); ++i) { x[i] = a[i]; y[i] = b[i]; aa += (double) a[i] * a[i]; bb += (double) b[i] * b[i]; }
    fft.perform (x.data(), X.data(), false); fft.perform (y.data(), Y.data(), false);
    for (double move = -3; move <= 3.001; move += 0.01)
    {
        double ab = 0;   // the correlation at that move, straight from the spectra
        for (int k = 0; k <= 4096; ++k) ab += (k == 0 || k == 4096 ? 1.0 : 2.0) * (std::complex<double> (X[(size_t) k]) * std::conj (std::complex<double> (Y[(size_t) k])) * std::polar (1.0, juce::MathConstants<double>::twoPi * k * move / 8192)).real() / 8192;
        best = std::min (best, 1.0 - ab * ab / std::max (1e-20, aa * bb));
    }
    return best;
}
static double unlikeAsTheyAre (Mono a, Mono b)
{
    const auto n = std::min ({ a.size(), b.size(), (size_t) 4000 });
    if (n == 0) return 1.0;
    double ab = 0, aa = 0, bb = 0;
    for (size_t i = 0; i < n; ++i) { ab += (double) a[i] * b[i]; aa += (double) a[i] * a[i]; bb += (double) b[i] * b[i]; }
    return 1.0 - ab * ab / std::max (1e-20, aa * bb);
}

static void routing()
{
    Mono loop;
    {
        Daw d (48000, false);
        auto editor = window (d.panelled);
        auto& v = d.panelled.panel();
        d.tap = true; runFor (300);
        check (d.loudest.load() == 0.0f, "while it isn't capturing it is silent, so the loop can't feed back");
        d.tap = false;
        picture (*editor, "1 window");
        v.setMake (View::Make::cabinet);
        check (sender (v) != nullptr && sender (v)->getSelectedItemIndex() == 0 && sender (v)->getNumItems() == 2, "alone, it sends from its own track");
        loop = captured (d, v, "One copy in a loop");
        d.playing = true;
        const auto rolling = captured (d, v, "The same while the song plays");
        check (unlike (loop, rolling) < 1e-3, "and it is the same IR: " + juce::String (unlike (loop, rolling), 6));
        d.playing = false;
        // the window closed in the middle
        press (v, "Check"); waitFor (v, "Capture", 40); d.slow = true; press (v, "Capture"); runFor (300);
        editor.reset();
        const bool going = button (v, "Stop") != nullptr && d.loudest.load() > 0.0f; d.slow = false;
        check (going && waitFor (v, "Play", 60), "a capture goes on when the window is closed");
        for (auto& f : ir::home().findChildFiles (juce::File::findFiles, false, "*.wav")) f.deleteFile();
        editor = window (d.panelled);
        press (v, "Play"); runFor (300);
        d.loudest = 0; runFor (200);
        check (d.loudest.load() > 0.01f, "it plays through its track");
        editor.reset(); runFor (100); d.loudest = 0; runFor (200);
        check (d.loudest.load() == 0.0f, "and closing the window stops that: " + juce::String (d.loudest.load(), 6));
        press (v, "New capture"); waitFor (v, "Check", 5);
        d.asleep = true;
        press (v, "Check");
        check (waitFor (v, "Check", 20), "a track the DAW doesn't run is explained, not waited for");
        picture (v, "2 asleep");
        d.asleep = false;
        // the session
        v.setMic (0, "Room mic", 1);
        juce::MemoryBlock m; d.panelled.getStateInformation (m);
        TheUmbrellaPlugin again; again.setStateInformation (m.getData(), (int) m.getSize());
        juce::MemoryBlock unopened; again.getStateInformation (unopened);
        check (again.panel().currentSetup()->toString().contains ("Room mic") && juce::String::fromUTF8 ((const char*) unopened.getData() + 8, (int) unopened.getSize() - 9).contains ("Room mic"), "the setup is kept in the session, opened or not");
        check (waitFor (v, "Check", 5) && (runFor (300), sender (v)->getNumItems() == 3), "a second copy is seen as soon as it is there");
    }
    Mono loop441;
    {
        Daw d (44100, false, 1);
        auto& v = d.panelled.panel();
        v.setMake (View::Make::cabinet);
        loop441 = captured (d, v, "One copy in a loop, 44100 Hz, mono");
    }
    for (bool playing : { false, true })   // neither needs a bus, and the first copy's window is never opened
    {
        Daw d (48000, true, 2, true);
        d.playing = playing;
        auto editor = window (d.panelled);
        auto& v = d.panelled.panel();
        v.setMake (View::Make::cabinet);
        runFor (300);
        const auto y = captured (d, v, juce::String ("Two copies on one track, song ") + (playing ? "playing" : "stopped"));
        check (sender (v)->getText() == "TheUmbrella on My amp" && unlike (loop, y) < 1e-3, "and it is the loop's IR: " + juce::String (unlike (loop, y), 6));
        d.loudest = 0; runFor (300); check (d.loudest.load() == 0.0f, "and the track is silent again");
    }
    for (double rate : { 48000.0, 44100.0 }) for (bool playing : { false, true })
    {
        Daw d (rate, true, rate < 48000 ? 1 : 2);
        d.playing = playing;
        auto editor = window (d.panelled);
        auto& v = d.panelled.panel();
        v.setMake (View::Make::cabinet);
        runFor (300);
        const auto what = juce::String ("Two copies, ") + (playing ? "song playing, " : "song stopped, ") + juce::String (juce::roundToInt (rate)) + " Hz";
        check (sender (v)->getText() == "TheUmbrella on My amp", what + ": it sends from the one on the other track, by name");
        const auto y = captured (d, v, what);
        const double off = unlike (rate < 48000 ? loop441 : loop, y);
        check (off < 1e-3, "and it is the loop's IR: " + juce::String (off, 6));
        if (! playing) continue;
        d.arrived = 0; d.slow = true; press (v, "Check");
        for (int i = 0; i < 400 && d.arrived.load() < 0.01f; ++i) runFor (50);   // in the middle: once it can be heard, however slow the computer
        d.jump = true; d.slow = false;
        check (waitFor (v, "Check", 20), "a song that jumps in the middle spoils the take, and it says so");
        picture (v, "3 jumped");
        editor.reset();
    }
}

static void wholeNams (const juce::File& real)
{
    {
        check (TestSignal::adopt (real), "NAM's signal is in place");
        {
            Daw d (44100, false);
            auto& v = d.panelled.panel();
            waitFor (v, "Check", 20);
            press (v, "Check"); runFor (300);
            check (d.loudest.load() == 0.0f && button (v, "Check") != nullptr, "in a 44.1 kHz project it warns before a NAM's check, and sends nothing");
            picture (v, "6 not at 48 kHz");
        }
        const auto before = Package::all().size();
        for (bool two : { false, true })
        {
            Daw d (48000, two);
            d.drive = 8.0f; d.playing = two;
            auto& v = d.panelled.panel();
            waitFor (v, "Check", 20);
            for (auto* c : v.getChildren()) if (auto* s = dynamic_cast<juce::Slider*> (c); s != nullptr && s->isVisible() && s->getMinimum() == -40.0) s->setValue (-6.0, juce::sendNotificationSync);
            press (v, "Check");
            const bool ok = waitFor (v, "Capture", 40);
            press (v, "Capture");
            const bool saved = waitFor (v, "Load the .nam", 200);
            picture (v, two ? "5 NAM, two copies" : "4 NAM, loop");
            check (ok && saved, juce::String ("a whole NAM capture, ") + (two ? "with two copies" : "round the loop"));
        }
        const auto all = Package::all();
        if (all.size() == before + 2)
        {
            double rate = 0;
            const auto a = readWav (all[0].recording(), rate), b = readWav (all[1].recording(), rate);
            Mono x (a.begin() + (long) at (20), a.begin() + (long) at (20) + 4000), y (b.begin() + (long) at (20), b.begin() + (long) at (20) + 4000);
            check (unlikeAsTheyAre (x, y) < 1e-4, "and both ways give the same recording: " + juce::String (unlikeAsTheyAre (x, y), 7));
        }
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto real = juce::SystemStats::getEnvironmentVariable ("MDAW_TEST_SIGNAL", {});
    if (real.isEmpty()) routing(); else wholeNams (juce::File (real));
    std::printf (failures == 0 ? "\nAll passed\n" : "\n%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
