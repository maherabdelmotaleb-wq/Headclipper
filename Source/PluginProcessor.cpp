#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
constexpr auto stateId = "HEADCLIPPER_STATE";
float dbToGain (float db) noexcept { return juce::Decibels::decibelsToGain (db); }
}

HeadclipperAudioProcessor::HeadclipperAudioProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, stateId, createParameterLayout())
{
}

HeadclipperAudioProcessor::Parameters::ParameterLayout HeadclipperAudioProcessor::createParameterLayout()
{
    using Float = juce::AudioParameterFloat;
    using Choice = juce::AudioParameterChoice;
    Parameters::ParameterLayout layout;
    const auto dbAttributes = juce::AudioParameterFloatAttributes().withLabel ("dB");
    layout.add (std::make_unique<Float> ("input", "Input", juce::NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f, dbAttributes));
    layout.add (std::make_unique<Float> ("ceiling", "Ceiling", juce::NormalisableRange<float> (-12.0f, 0.0f, 0.01f), -1.0f, dbAttributes));
    layout.add (std::make_unique<Float> ("knee", "Knee", juce::NormalisableRange<float> (0.0f, 12.0f, 0.01f), 3.0f, dbAttributes));
    layout.add (std::make_unique<Float> ("output", "Output", juce::NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f, dbAttributes));
    layout.add (std::make_unique<Choice> ("curve", "Curve", juce::StringArray { "Hard", "Soft", "Sine", "Tube" }, 1));
    layout.add (std::make_unique<Choice> ("oversampling", "Oversampling", juce::StringArray { "Off", "2x", "4x", "8x", "16x" }, 0));
    layout.add (std::make_unique<juce::AudioParameterBool> ("autogain", "Auto Gain", true));
    layout.add (std::make_unique<juce::AudioParameterBool> ("delta", "Delta Listen", false));
    layout.add (std::make_unique<Float> ("sensitivity", "Meter Sensitivity", juce::NormalisableRange<float> (0.25f, 2.0f, 0.01f), 1.0f));
    return layout;
}

void HeadclipperAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    smoothedAutoGain = 1.0f;
    targetAutoGain = 1.0f;
    const int preparedBlockSize = juce::jmax (8192, samplesPerBlock);
    dryBuffer.setSize (2, preparedBlockSize, false, false, true);
    for (int stage = 1; stage <= 4; ++stage)
    {
        oversamplingEngines[static_cast<size_t> (stage - 1)] = std::make_unique<juce::dsp::Oversampling<float>> (
            2, stage, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
        oversamplingEngines[static_cast<size_t> (stage - 1)]->initProcessing (static_cast<size_t> (preparedBlockSize));
        oversamplingEngines[static_cast<size_t> (stage - 1)]->reset();
    }
    previousOversampling = static_cast<int> (parameters.getRawParameterValue ("oversampling")->load());
    const int initialLatency = previousOversampling == 0 ? 0 : static_cast<int> (std::ceil (oversamplingEngines[static_cast<size_t> (previousOversampling - 1)]->getLatencyInSamples()));
    setLatencySamples (initialLatency);
    displayWrite.store (0, std::memory_order_relaxed);
    for (auto& frame : displayFrames)
    {
        frame.inputMin.store (0.0f, std::memory_order_relaxed); frame.inputMax.store (0.0f, std::memory_order_relaxed);
        frame.outputMin.store (0.0f, std::memory_order_relaxed); frame.outputMax.store (0.0f, std::memory_order_relaxed);
    }
}

void HeadclipperAudioProcessor::releaseResources() {}

bool HeadclipperAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    return (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo()) && in == out;
}

float HeadclipperAudioProcessor::shape (float x, float ceiling, float knee, int mode) noexcept
{
    const float sign = std::copysign (1.0f, x);
    const float a = std::abs (x);
    const float kneeStart = ceiling * dbToGain (-knee);
    if (mode == 0 || knee <= 0.0001f) return sign * std::min (a, ceiling);
    if (a <= kneeStart) return x;
    const float t = juce::jlimit (0.0f, 1.0f, (a - kneeStart) / juce::jmax (ceiling - kneeStart, 0.00001f));
    float y = t;
    if (mode == 1) y = t * (2.0f - t);
    else if (mode == 2) y = std::sin (t * juce::MathConstants<float>::halfPi);
    else y = (t * (1.0f + t)) / (1.0f + t * t);
    return sign * (kneeStart + (ceiling - kneeStart) * y);
}

void HeadclipperAudioProcessor::pushDisplayFrame (const DisplayFrame& frame) noexcept
{
    const auto index = displayWrite.load (std::memory_order_relaxed);
    auto& destination = displayFrames[index % displayCapacity];
    destination.inputMin.store (frame.inputMin, std::memory_order_relaxed);
    destination.inputMax.store (frame.inputMax, std::memory_order_relaxed);
    destination.outputMin.store (frame.outputMin, std::memory_order_relaxed);
    destination.outputMax.store (frame.outputMax, std::memory_order_relaxed);
    displayWrite.store (index + 1, std::memory_order_release);
}

HeadclipperAudioProcessor::DisplayFrame HeadclipperAudioProcessor::getDisplayFrame (int age) const noexcept
{
    const auto end = displayWrite.load (std::memory_order_acquire);
    if (age < 0 || age >= displayCapacity || static_cast<uint64_t> (age) >= end) return {};
    const auto& source = displayFrames[(end - 1u - static_cast<uint64_t> (age)) % displayCapacity];
    return { source.inputMin.load (std::memory_order_relaxed), source.inputMax.load (std::memory_order_relaxed),
             source.outputMin.load (std::memory_order_relaxed), source.outputMax.load (std::memory_order_relaxed) };
}

void HeadclipperAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();
    const int channels = buffer.getNumChannels(), samples = buffer.getNumSamples();
    const int workBlockSize = dryBuffer.getNumSamples();
    const float inGain = dbToGain (parameters.getRawParameterValue ("input")->load());
    const float outGain = dbToGain (parameters.getRawParameterValue ("output")->load());
    const float ceiling = dbToGain (parameters.getRawParameterValue ("ceiling")->load());
    const float knee = parameters.getRawParameterValue ("knee")->load();
    const int curve = static_cast<int> (parameters.getRawParameterValue ("curve")->load());
    const bool autoGain = parameters.getRawParameterValue ("autogain")->load() > 0.5f;
    const bool delta = parameters.getRawParameterValue ("delta")->load() > 0.5f;
    const int oversamplingChoice = static_cast<int> (parameters.getRawParameterValue ("oversampling")->load());
    if (oversamplingChoice != previousOversampling)
    {
        const int latency = oversamplingChoice == 0 ? 0 : static_cast<int> (std::ceil (oversamplingEngines[static_cast<size_t> (oversamplingChoice - 1)]->getLatencyInSamples()));
        setLatencySamples (latency);
        previousOversampling = oversamplingChoice;
    }

    float inPeak = 0, outPeak = 0, deepest = 0;
    double inEnergy = 0, differenceEnergy = 0;
    uint64_t clippedSamples = 0;
    auto processRange = [&] (float* left, float* right, int frameCount, bool oversampled)
    {
        constexpr int displayStride = 32;
        const float kneeStart = ceiling * dbToGain (-knee);
        const float oversamplingRate = oversampled ? static_cast<float> (1 << oversamplingChoice) : 1.0f;
        const float attackCoefficient = 1.0f - std::exp (-1.0f / (0.03f * static_cast<float> (currentSampleRate) * oversamplingRate));
        const float releaseCoefficient = 1.0f - std::exp (-1.0f / (0.30f * static_cast<float> (currentSampleRate) * oversamplingRate));
        double rawEnergy = 0.0, shapedEnergy = 0.0;
        bool shapeActive = false;
        for (int base = 0; base < frameCount; base += displayStride)
        {
            DisplayFrame frame;
            frame.inputMin = frame.outputMin = 1.0f;
            frame.inputMax = frame.outputMax = -1.0f;
            const int end = juce::jmin (frameCount, base + displayStride);
            for (int i = base; i < end; ++i)
            {
                const float xL = left[i] * inGain, xR = channels > 1 ? right[i] * inGain : left[i] * inGain;
                const float yL = shape (xL, ceiling, knee, curve), yR = shape (xR, ceiling, knee, curve);
                differenceEnergy += (static_cast<double> (xL - yL) * (xL - yL)
                    + (channels > 1 ? static_cast<double> (xR - yR) * (xR - yR) : 0.0)) / channels;
                shapedEnergy += (static_cast<double> (yL) * yL + (channels > 1 ? static_cast<double> (yR) * yR : 0.0)) / channels;
                rawEnergy += (static_cast<double> (xL) * xL + (channels > 1 ? static_cast<double> (xR) * xR : 0.0)) / channels;
                shapeActive = shapeActive || std::abs (xL) > (curve == 0 ? ceiling : kneeStart)
                    || (channels > 1 && std::abs (xR) > (curve == 0 ? ceiling : kneeStart));
                const float clipL = std::max (0.0f, std::abs (xL) - ceiling), clipR = std::max (0.0f, std::abs (xR) - ceiling);
                deepest = std::max (deepest, std::max (clipL, clipR));
                if (clipL > 0.00001f) ++clippedSamples;
                if (channels > 1 && clipR > 0.00001f) ++clippedSamples;
                inPeak = std::max (inPeak, std::max (std::abs (xL), std::abs (xR)));
                inEnergy += (static_cast<double> (xL) * xL + (channels > 1 ? static_cast<double> (xR) * xR : 0.0)) / channels;
                float compensated = outGain;
                if (autoGain)
                {
                    const float target = juce::jlimit (0.25f, 4.0f, targetAutoGain);
                    const float smoothing = target < smoothedAutoGain ? attackCoefficient : releaseCoefficient;
                    smoothedAutoGain += (target - smoothedAutoGain) * smoothing;
                    compensated *= smoothedAutoGain;
                }
                const float processedL = yL * compensated, processedR = yR * compensated;
                if (! oversampled)
                    outPeak = std::max (outPeak, std::max (std::abs (processedL), std::abs (processedR)));
                frame.inputMin = std::min (frame.inputMin, xL); frame.inputMax = std::max (frame.inputMax, xL);
                const float shownL = delta ? xL - processedL : processedL;
                frame.outputMin = std::min (frame.outputMin, shownL); frame.outputMax = std::max (frame.outputMax, shownL);
                left[i] = processedL;
                if (channels > 1)
                {
                    frame.inputMin = std::min (frame.inputMin, xR); frame.inputMax = std::max (frame.inputMax, xR);
                    const float shownR = delta ? xR - processedR : processedR;
                    frame.outputMin = std::min (frame.outputMin, shownR); frame.outputMax = std::max (frame.outputMax, shownR);
                    right[i] = processedR;
                }
            }
            if (! oversampled) pushDisplayFrame (frame);
        }
        targetAutoGain = autoGain && shapeActive && shapedEnergy > 1.0e-12
            ? juce::jlimit (0.25f, 4.0f, static_cast<float> (std::sqrt (rawEnergy / shapedEnergy))) : 1.0f;
    };

    for (int chunkStart = 0; chunkStart < samples; chunkStart += workBlockSize)
    {
        const int chunkSamples = juce::jmin (workBlockSize, samples - chunkStart);
        for (int ch = 0; ch < channels; ++ch) dryBuffer.copyFrom (ch, 0, buffer, ch, chunkStart, chunkSamples);
        if (oversamplingChoice == 0)
        {
            auto* left = buffer.getWritePointer (0, chunkStart);
            auto* right = channels > 1 ? buffer.getWritePointer (1, chunkStart) : left;
            processRange (left, right, chunkSamples, false);
        }
        else
        {
            auto& engine = *oversamplingEngines[static_cast<size_t> (oversamplingChoice - 1)];
            juce::dsp::AudioBlock<float> wholeBlock (buffer);
            auto block = wholeBlock.getSubBlock (static_cast<size_t> (chunkStart), static_cast<size_t> (chunkSamples));
            auto oversampled = engine.processSamplesUp (block);
            float* left = oversampled.getChannelPointer (0);
            float* right = channels > 1 ? oversampled.getChannelPointer (1) : left;
            processRange (left, right, static_cast<int> (oversampled.getNumSamples()), true);
            engine.processSamplesDown (block);
            for (int i = 0; i < chunkSamples; ++i)
            {
                const float leftSample = buffer.getSample (0, chunkStart + i);
                const float rightSample = channels > 1 ? buffer.getSample (1, chunkStart + i) : leftSample;
                outPeak = std::max (outPeak, std::max (std::abs (leftSample), std::abs (rightSample)));
            }
            for (int base = 0; base < chunkSamples; base += 32)
            {
                DisplayFrame frame; frame.inputMin = frame.outputMin = 1.0f; frame.inputMax = frame.outputMax = -1.0f;
                for (int i = base; i < juce::jmin (chunkSamples, base + 32); ++i)
                {
                    const float xL = dryBuffer.getSample (0, i) * inGain, yL = buffer.getSample (0, chunkStart + i);
                    frame.inputMin = std::min (frame.inputMin, xL); frame.inputMax = std::max (frame.inputMax, xL);
                    const float shownL = delta ? xL - yL : yL;
                    frame.outputMin = std::min (frame.outputMin, shownL); frame.outputMax = std::max (frame.outputMax, shownL);
                    if (channels > 1)
                    {
                        const float xR = dryBuffer.getSample (1, i) * inGain, yR = buffer.getSample (1, chunkStart + i);
                        frame.inputMin = std::min (frame.inputMin, xR); frame.inputMax = std::max (frame.inputMax, xR);
                        const float shownR = delta ? xR - yR : yR;
                        frame.outputMin = std::min (frame.outputMin, shownR); frame.outputMax = std::max (frame.outputMax, shownR);
                    }
                }
                pushDisplayFrame (frame);
            }
        }
    }
    clipDepthDb.store (deepest > 0 ? juce::Decibels::gainToDecibels (1.0f + deepest / ceiling) : 0.0f, std::memory_order_relaxed);
    const int oversamplingFactor = oversamplingChoice == 0 ? 1 : (1 << oversamplingChoice);
    clipDensity.store (samples > 0 ? static_cast<float> (clippedSamples) / static_cast<float> (samples * channels * oversamplingFactor) : 0.0f, std::memory_order_relaxed);
    const float distortionRatio = inEnergy > 1.0e-12 ? static_cast<float> (std::sqrt (differenceEnergy / inEnergy)) : 0.0f;
    distortion.store (juce::jlimit (0.0f, 1.0f, distortionRatio), std::memory_order_relaxed);
    inputPeak.store (inPeak, std::memory_order_relaxed);
    outputPeak.store (outPeak, std::memory_order_relaxed);
}

juce::AudioProcessorEditor* HeadclipperAudioProcessor::createEditor() { return new HeadclipperAudioProcessorEditor (*this); }

void HeadclipperAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = parameters.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void HeadclipperAudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (parameters.state.getType()))
        parameters.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HeadclipperAudioProcessor(); }
