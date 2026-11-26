#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

class CleanProcessor : public juce::AudioProcessor
{
public:
    CleanProcessor();
    ~CleanProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Clean 1.0"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    // Datos para la interfaz (medidores y espectro)
    std::atomic<float> inLevel { 0.f }, outLevel { 0.f };
    static constexpr int fftOrder = 11;
    static constexpr int fftSize = 1 << fftOrder;
    std::array<float, fftSize * 2> fftData {};
    std::atomic<bool> fftReady { false };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void pushSample (float s);

    std::array<float, fftSize> fifo {};
    int fifoIndex = 0;

    float env = 0.f;
    float lastFresh = -1.f;
    juce::AudioBuffer<float> dry;
    juce::SmoothedValue<float> mix { 1.f };
    juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>,
                                   juce::dsp::IIR::Coefficients<float>> shelf;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CleanProcessor)
};
