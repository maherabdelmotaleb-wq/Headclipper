#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cstdint>

class HeadclipperAudioProcessor final : public juce::AudioProcessor
{
public:
    HeadclipperAudioProcessor();
    ~HeadclipperAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    using Parameters = juce::AudioProcessorValueTreeState;
    Parameters parameters;

    struct DisplayFrame { float inputMin = 0, inputMax = 0, outputMin = 0, outputMax = 0; };
    struct AtomicDisplayFrame
    {
        std::atomic<float> inputMin{0}, inputMax{0}, outputMin{0}, outputMax{0};
    };
    static constexpr int displayCapacity = 8192;
    DisplayFrame getDisplayFrame (int age) const noexcept;
    float getClipDepthDb() const noexcept { return clipDepthDb.load(std::memory_order_relaxed); }
    float getClipDensity() const noexcept { return clipDensity.load(std::memory_order_relaxed); }
    float getDistortion() const noexcept { return distortion.load(std::memory_order_relaxed); }
    float getInputPeak() const noexcept { return inputPeak.load(std::memory_order_relaxed); }
    float getOutputPeak() const noexcept { return outputPeak.load(std::memory_order_relaxed); }

private:
    static Parameters::ParameterLayout createParameterLayout();
    static float shape (float x, float ceiling, float knee, int mode) noexcept;
    void pushDisplayFrame (const DisplayFrame& frame) noexcept;

    std::array<AtomicDisplayFrame, displayCapacity> displayFrames{};
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 4> oversamplingEngines;
    juce::AudioBuffer<float> dryBuffer;
    std::atomic<uint64_t> displayWrite{0};
    std::atomic<float> clipDepthDb{0}, clipDensity{0}, distortion{0}, inputPeak{0}, outputPeak{0};
    float smoothedAutoGain = 1.0f;
    float targetAutoGain = 1.0f;
    double currentSampleRate = 44100.0;
    int previousOversampling = -1;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HeadclipperAudioProcessor)
};
