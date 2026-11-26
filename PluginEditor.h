#pragma once
#include "PluginProcessor.h"
#include <array>

struct CleanLook : public juce::LookAndFeel_V4
{
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h,
                           float pos, float startAngle, float endAngle, juce::Slider&) override;
};

// Botón escondido (esquina inferior derecha): activa / desactiva todos los efectos
class HiddenToggle : public juce::Component
{
public:
    std::function<void()> onClick;
    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }
};

class CleanEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit CleanEditor (CleanProcessor&);
    ~CleanEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    CleanProcessor& proc;
    CleanLook look;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::array<juce::Slider, 3> knobs;
    std::array<std::unique_ptr<SliderAttachment>, 3> attachments;
    std::array<juce::TextButton, 3> modeButtons;
    HiddenToggle hidden;

    juce::dsp::FFT fft { CleanProcessor::fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) CleanProcessor::fftSize,
                                                 juce::dsp::WindowingFunction<float>::hann };
    static constexpr int numBands = 48;
    std::array<float, numBands> bands {};
    float inL = 0.f, outL = 0.f;
    bool active = true;

    juce::Rectangle<int> spectrumArea, meterIn, meterOut;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CleanEditor)
};
