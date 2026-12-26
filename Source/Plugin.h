#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace umbrella { class View; }

class TheUmbrellaPlugin final : public juce::AudioProcessor
{
public:
    TheUmbrellaPlugin();
    ~TheUmbrellaPlugin() override;

    void prepareToPlay (double, int block) override { heard.setSize (2, std::max (1, block)); }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void updateTrackProperties (const TrackProperties&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "TheUmbrella"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }   // or a DAW puts the copy that sends to sleep, since nothing goes into it
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    umbrella::View& panel();   // for the tests

    struct Inner;
private:
    friend class TheUmbrellaEditor;
    friend struct Inner;
    std::unique_ptr<Inner> inner;
    juce::AudioBuffer<float> heard;
};
