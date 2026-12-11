#include "PluginEditor.h"
#include <BinaryData.h>

namespace
{
const juce::Colour bg { 0xfff4f7f5 }, panel { 0xffffffff }, ink { 0xff20322d }, muted { 0xff71827a }, green { 0xff38a779 }, yellow { 0xffe8ad3a }, orange { 0xffed7b3a }, red { 0xffdb514b }, line { 0xffdce6e1 };
juce::Font montserrat (float height, int style = juce::Font::plain)
{
    static const auto face = juce::Typeface::createSystemTypefaceFor (BinaryData::MontserratVariable_ttf, static_cast<size_t> (BinaryData::MontserratVariable_ttfSize));
    return juce::Font (juce::FontOptions().withTypeface (face).withHeight (height)).withStyle (style);
}
}

HeadclipperAudioProcessorEditor::HeadclipperAudioProcessorEditor (HeadclipperAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), waveform (p)
{
    setSize (760, 580);
    title.setText ("Headclipper", juce::dontSendNotification); title.setFont (montserrat (27, juce::Font::bold)); title.setColour (juce::Label::textColourId, ink); addAndMakeVisible (title);
    subtitle.setText ("PRECISION CLIPPER - VST3", juce::dontSendNotification); subtitle.setFont (montserrat (11, juce::Font::bold)); subtitle.setColour (juce::Label::textColourId, muted); addAndMakeVisible (subtitle);
    meterText.setFont (montserrat (13, juce::Font::bold)); meterText.setColour (juce::Label::textColourId, ink); addAndMakeVisible (meterText);
    addAndMakeVisible (waveform);
    zoom.setSliderStyle (juce::Slider::LinearHorizontal); zoom.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    zoom.setRange (1.0, 8.0, 0.1); zoom.setValue (1.0); zoom.setColour (juce::Slider::trackColourId, green); zoom.setColour (juce::Slider::thumbColourId, green);
    zoom.onValueChange = [this] { waveform.setZoom (static_cast<float> (zoom.getValue())); };
    addAndMakeVisible (zoom);
    zoomLabel.setText ("ZOOM", juce::dontSendNotification); zoomLabel.setFont (montserrat (10, juce::Font::bold)); zoomLabel.setColour (juce::Label::textColourId, muted); addAndMakeVisible (zoomLabel);
    sensitivityLabel.setText ("SENSITIVITY", juce::dontSendNotification); sensitivityLabel.setFont (montserrat (10, juce::Font::bold)); sensitivityLabel.setColour (juce::Label::textColourId, muted); addAndMakeVisible (sensitivityLabel);
    const std::array<std::pair<juce::Slider*, const char*>, 5> sliders {{ { &input, "INPUT" }, { &ceiling, "CEILING" }, { &knee, "KNEE" }, { &output, "OUTPUT" }, { &sensitivity, "SENSITIVITY" } }};
    for (auto [slider, name] : sliders) { styleSlider (*slider, name); addAndMakeVisible (*slider); }
    const std::array<std::pair<juce::Label*, const char*>, 6> labels {{ { &inputLabel, "Input" }, { &ceilingLabel, "Ceiling" }, { &kneeLabel, "Knee" }, { &outputLabel, "Output" }, { &curveLabel, "CLIP CURVE" }, { &osLabel, "OVERSAMPLING" } }};
    for (auto [label, text] : labels) { label->setText (text, juce::dontSendNotification); label->setFont (montserrat (11, juce::Font::bold)); label->setColour (juce::Label::textColourId, muted); addAndMakeVisible (*label); }
    curve.addItemList ({ "Hard", "Soft", "Sine", "Tube" }, 1); oversampling.addItemList ({ "Off", "2x", "4x", "8x", "16x" }, 1);
    for (auto* box : { &curve, &oversampling }) { box->setColour (juce::ComboBox::backgroundColourId, panel); box->setColour (juce::ComboBox::textColourId, ink); box->setColour (juce::ComboBox::outlineColourId, line); addAndMakeVisible (*box); }
    for (auto* button : { &autoGain, &delta }) { button->setColour (juce::ToggleButton::textColourId, ink); button->setFont (montserrat (12)); addAndMakeVisible (*button); }
    auto& state = processor.parameters;
    inputAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, "input", input);
    ceilingAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, "ceiling", ceiling);
    kneeAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, "knee", knee);
    outputAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, "output", output);
    sensitivityAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, "sensitivity", sensitivity);
    curveAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, "curve", curve);
    oversamplingAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, "oversampling", oversampling);
    autoGainAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, "autogain", autoGain);
    deltaAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, "delta", delta);
    startTimerHz (60);
}

void HeadclipperAudioProcessorEditor::styleSlider (juce::Slider& s, const juce::String& suffix)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag); s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 82, 22);
    s.setTextValueSuffix (suffix == "SENSITIVITY" ? "x" : " dB");
    s.setColour (juce::Slider::rotarySliderFillColourId, green); s.setColour (juce::Slider::rotarySliderOutlineColourId, line);
    s.setColour (juce::Slider::thumbColourId, green); s.setColour (juce::Slider::textBoxTextColourId, ink);
    s.setColour (juce::Slider::textBoxBackgroundColourId, panel); s.setColour (juce::Slider::textBoxOutlineColourId, line);
}

void HeadclipperAudioProcessorEditor::timerCallback()
{
    depth = processor.getClipDepthDb(); density = processor.getClipDensity(); distortion = processor.getDistortion();
    const float sensitivity = processor.parameters.getRawParameterValue ("sensitivity")->load();
    const float aggression = (depth + 6.0f * density) * sensitivity;
    const auto color = density < 0.001f ? green : aggression < 1.0f ? green : aggression < 3.0f ? yellow : aggression < 6.0f ? orange : red;
    meterText.setColour (juce::Label::textColourId, color);
    meterText.setText (juce::String ("DEPTH ") + juce::String (depth, 1) + " dB | CLIP " + juce::String (density * 100.0f, 1) + "% | DIST " + juce::String (distortion * 100.0f, 0) + "%", juce::dontSendNotification);
    waveform.repaint(); repaint();
}

void HeadclipperAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    g.setColour (panel); g.fillRoundedRectangle (20.0f, 102.0f, 720.0f, 260.0f, 16.0f);
    g.setColour (panel); g.fillRoundedRectangle (20.0f, 378.0f, 720.0f, 182.0f, 16.0f);
    g.setColour (line); g.drawRoundedRectangle (20.0f, 102.0f, 720.0f, 260.0f, 16.0f, 1.0f);
    g.setColour (line); g.drawRoundedRectangle (20.0f, 378.0f, 720.0f, 182.0f, 16.0f, 1.0f);
    g.setColour (muted); g.setFont (montserrat (10, juce::Font::bold)); g.drawText ("AGGRESSION", 40, 111, 105, 20, juce::Justification::left);
    const float sensitivity = processor.parameters.getRawParameterValue ("sensitivity")->load();
    const float aggression = (processor.getClipDepthDb() + 6.0f * processor.getClipDensity()) * sensitivity;
    const juce::Rectangle<float> meterBounds (435.0f, 115.0f, 280.0f, 10.0f);
    const std::array<juce::Colour, 4> meterColors { green, yellow, orange, red };
    const float segmentWidth = meterBounds.getWidth() / static_cast<float> (meterColors.size());
    for (int i = 0; i < static_cast<int> (meterColors.size()); ++i)
    {
        const float x = meterBounds.getX() + segmentWidth * static_cast<float> (i);
        g.setColour (meterColors[static_cast<size_t> (i)].withAlpha (0.16f));
        g.fillRoundedRectangle (x, meterBounds.getY(), segmentWidth - 3.0f, meterBounds.getHeight(), 4.0f);
    }
    const float fillWidth = meterBounds.getWidth() * juce::jlimit (0.0f, 1.0f, aggression / 12.0f);
    g.setColour (aggression < 1.0f ? green : aggression < 3.0f ? yellow : aggression < 6.0f ? orange : red);
    if (fillWidth > 1.0f) g.fillRoundedRectangle (meterBounds.getX(), meterBounds.getY(), fillWidth, meterBounds.getHeight(), 4.0f);
}

void HeadclipperAudioProcessorEditor::resized()
{
    title.setBounds (22, 17, 290, 40); subtitle.setBounds (24, 58, 280, 20); meterText.setBounds (155, 109, 270, 22);
    zoomLabel.setBounds (600, 31, 48, 20); zoom.setBounds (644, 30, 94, 22);
    waveform.setBounds (38, 138, 684, 204);
    const int yLabel = 398, ySlider = 416;
    inputLabel.setBounds (40, yLabel, 95, 18); ceilingLabel.setBounds (160, yLabel, 95, 18); kneeLabel.setBounds (280, yLabel, 95, 18); outputLabel.setBounds (400, yLabel, 95, 18);
    input.setBounds (35, ySlider, 105, 112); ceiling.setBounds (155, ySlider, 105, 112); knee.setBounds (275, ySlider, 105, 112); output.setBounds (395, ySlider, 105, 112);
    curveLabel.setBounds (520, yLabel, 190, 18); curve.setBounds (520, 420, 190, 30); osLabel.setBounds (520, 460, 190, 18); oversampling.setBounds (520, 480, 190, 30);
    autoGain.setBounds (40, 530, 130, 22); delta.setBounds (175, 530, 130, 22); sensitivityLabel.setBounds (310, 480, 100, 18); sensitivity.setBounds (300, 497, 95, 61);
}

void HeadclipperAudioProcessorEditor::WaveformView::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    const float center = bounds.getCentreY(), half = bounds.getHeight() * 0.43f;
    g.setColour (line); g.drawHorizontalLine (juce::roundToInt (center), 0, bounds.getWidth());
    const float ceiling = juce::Decibels::decibelsToGain (processor.parameters.getRawParameterValue ("ceiling")->load());
    g.setColour (juce::Colour (0xfff1c3a9)); g.drawHorizontalLine (juce::roundToInt (center - ceiling * half), 0, bounds.getWidth()); g.drawHorizontalLine (juce::roundToInt (center + ceiling * half), 0, bounds.getWidth());
    const int count = juce::jmax (1, juce::jmin (processor.displayCapacity, juce::roundToInt (static_cast<float> (getWidth()) / zoom)));
    const float clipDensity = processor.getClipDensity();
    const float clipDepth = processor.getClipDepthDb();
    const float meterSensitivity = processor.parameters.getRawParameterValue ("sensitivity")->load();
    const float aggression = (clipDepth + 6.0f * clipDensity) * meterSensitivity;
    const auto outputColor = clipDensity < 0.001f ? green : aggression < 1.0f ? green : aggression < 3.0f ? yellow : aggression < 6.0f ? orange : red;
    for (int x = 0; x < count; ++x)
    {
        const int age = count - 1 - x; const auto frame = processor.getDisplayFrame (age);
        const float px = static_cast<float> (x) * bounds.getWidth() / static_cast<float> (juce::jmax (1, count - 1));
        g.setColour (juce::jmax (std::abs (frame.inputMax), std::abs (frame.inputMin)) >= 0.98f ? red : green.withAlpha (0.42f));
        g.drawVerticalLine (juce::roundToInt (px), center - frame.inputMax * half, center - frame.inputMin * half);
        g.setColour (outputColor);
        g.drawVerticalLine (juce::roundToInt (px), center - frame.outputMax * half, center - frame.outputMin * half);
    }
    g.setColour (green.withAlpha (0.6f)); g.drawText ("IN", 8, 2, 30, 15, juce::Justification::left);
    g.setColour (yellow); g.drawText ("OUT", 42, 2, 34, 15, juce::Justification::left);
}
