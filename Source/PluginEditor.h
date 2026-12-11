#pragma once
#include "PluginProcessor.h"

class HeadclipperAudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit HeadclipperAudioProcessorEditor (HeadclipperAudioProcessor&);
    ~HeadclipperAudioProcessorEditor() override = default;
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    class WaveformView final : public juce::Component
    {
    public:
        explicit WaveformView (HeadclipperAudioProcessor& p) : processor (p) {}
        void paint (juce::Graphics&) override;
        void setZoom (float value) noexcept { zoom = value; repaint(); }
    private:
        HeadclipperAudioProcessor& processor;
        float zoom = 1.0f;
    };
    void timerCallback() override;
    void styleSlider (juce::Slider&, const juce::String&);
    HeadclipperAudioProcessor& processor;
    juce::Label title, subtitle, meterText, inputLabel, ceilingLabel, kneeLabel, outputLabel, curveLabel, osLabel, sensitivityLabel, zoomLabel;
    juce::Slider input, ceiling, knee, output, sensitivity, zoom;
    juce::ComboBox curve, oversampling;
    juce::ToggleButton autoGain { "Auto gain" }, delta { "Delta listen" };
    WaveformView waveform;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> inputAttach, ceilingAttach, kneeAttach, outputAttach, sensitivityAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> curveAttach, oversamplingAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoGainAttach, deltaAttach;
    float depth = 0, density = 0, distortion = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HeadclipperAudioProcessorEditor)
};
