#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

CleanProcessor::CleanProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

AudioProcessorValueTreeState::ParameterLayout CleanProcessor::createLayout()
{
    using P = ParameterID;
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterFloat> (P { "compression", 1 }, "Compression", NormalisableRange<float> (0.f, 1.f), 0.4f));
    l.add (std::make_unique<AudioParameterFloat> (P { "saturation",  1 }, "Saturation",  NormalisableRange<float> (0.f, 1.f), 0.3f));
    l.add (std::make_unique<AudioParameterFloat> (P { "fresh",       1 }, "Fresh",       NormalisableRange<float> (0.f, 1.f), 0.3f));
    l.add (std::make_unique<AudioParameterChoice> (P { "mode", 1 }, "Mode", StringArray { "Soft", "Medium", "Hard" }, 1));
    l.add (std::make_unique<AudioParameterBool>   (P { "active", 1 }, "Active", true));
    return l;
}

void CleanProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    dsp::ProcessSpec spec { sampleRate, (uint32) samplesPerBlock, 2 };
    shelf.prepare (spec);
    shelf.reset();
    lastFresh = -1.f;
    env = 0.f;
    dry.setSize (2, samplesPerBlock);
    mix.reset (sampleRate, 0.02);
    mix.setCurrentAndTargetValue (apvts.getRawParameterValue ("active")->load() > 0.5f ? 1.f : 0.f);
}

bool CleanProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    auto out = l.getMainOutputChannelSet();
    return (out == AudioChannelSet::mono() || out == AudioChannelSet::stereo())
           && out == l.getMainInputChannelSet();
}

void CleanProcessor::pushSample (float s)
{
    if (fifoIndex == fftSize)
    {
        if (! fftReady.load())
        {
            std::copy (fifo.begin(), fifo.end(), fftData.begin());
            std::fill (fftData.begin() + fftSize, fftData.end(), 0.f);
            fftReady = true;
        }
        fifoIndex = 0;
    }
    fifo[(size_t) fifoIndex++] = s;
}

static float shape (float x, int mode)
{
    switch (mode)
    {
        case 0:  return x / (1.f + std::abs (x));       // Soft
        case 1:  return std::tanh (x);                  // Medium
        default: return jlimit (-1.f, 1.f, x);          // Hard
    }
}

void CleanProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int nCh = buffer.getNumChannels();
    const int nS  = buffer.getNumSamples();
    if (nCh == 0 || nS == 0) return;

    inLevel = buffer.getMagnitude (0, nS);

    const float comp  = apvts.getRawParameterValue ("compression")->load();
    const float sat   = apvts.getRawParameterValue ("saturation")->load();
    const float fresh = apvts.getRawParameterValue ("fresh")->load();
    const int   mode  = jlimit (0, 2, (int) apvts.getRawParameterValue ("mode")->load());
    const bool  active = apvts.getRawParameterValue ("active")->load() > 0.5f;

    mix.setTargetValue (active ? 1.f : 0.f);

    if (! active && ! mix.isSmoothing() && mix.getCurrentValue() == 0.f)
    {
        outLevel = inLevel.load();
        for (int i = 0; i < nS; ++i)
            pushSample (buffer.getSample (0, i));
        return;
    }

    dry.setSize (nCh, nS, false, false, true);
    for (int c = 0; c < nCh; ++c)
        dry.copyFrom (c, 0, buffer, c, 0, nS);

    // Parámetros por modo
    const float ratios[3] = { 2.f, 4.f, 8.f };
    const float atkMs[3]  = { 30.f, 15.f, 5.f };
    const float relMs[3]  = { 250.f, 150.f, 70.f };
    const float driveMax[3] = { 3.f, 6.f, 14.f };

    const double sr = getSampleRate();
    const float atkC = std::exp (-1.f / (atkMs[mode] * 0.001f * (float) sr));
    const float relC = std::exp (-1.f / (relMs[mode] * 0.001f * (float) sr));
    const float ratio = ratios[mode];
    const float thr = -4.f - comp * 26.f;
    const float makeupDb = comp * (-thr) * (1.f - 1.f / ratio) * 0.35f;
    const float drive = 1.f + sat * driveMax[mode];
    const float satComp = 1.f / std::sqrt (drive);

    float* data[2] = { buffer.getWritePointer (0), nCh > 1 ? buffer.getWritePointer (1) : nullptr };

    for (int i = 0; i < nS; ++i)
    {
        float lvl = 0.f;
        for (int c = 0; c < nCh; ++c) lvl = jmax (lvl, std::abs (data[c][i]));

        env = lvl > env ? atkC * env + (1.f - atkC) * lvl
                        : relC * env + (1.f - relC) * lvl;

        float g = 1.f;
        if (comp > 0.001f)
        {
            const float db = Decibels::gainToDecibels (env + 1e-9f);
            const float over = db - thr;
            const float gr = over > 0.f ? over * (1.f - 1.f / ratio) : 0.f;
            g = Decibels::decibelsToGain (makeupDb - gr);
        }

        for (int c = 0; c < nCh; ++c)
        {
            float x = data[c][i] * g;
            if (sat > 0.001f)
            {
                const float w = shape (x * drive, mode) * satComp;
                x = x + (w - x) * sat;
            }
            data[c][i] = x;
        }
    }

    // Fresh: realce de agudos (shelf a 8 kHz)
    if (std::abs (fresh - lastFresh) > 1e-4f)
    {
        lastFresh = fresh;
        *shelf.state = *dsp::IIR::Coefficients<float>::makeHighShelf (
            sr, 8000.f, 0.7f, Decibels::decibelsToGain (fresh * 9.f));
    }
    dsp::AudioBlock<float> block (buffer);
    shelf.process (dsp::ProcessContextReplacing<float> (block));

    // Mezcla suave activo/inactivo (evita clics)
    for (int i = 0; i < nS; ++i)
    {
        const float m = mix.getNextValue();
        for (int c = 0; c < nCh; ++c)
        {
            const float d = dry.getSample (c, i);
            const float w = buffer.getSample (c, i);
            buffer.setSample (c, i, d + (w - d) * m);
        }
    }

    outLevel = buffer.getMagnitude (0, nS);
    for (int i = 0; i < nS; ++i)
        pushSample (buffer.getSample (0, i));
}

AudioProcessorEditor* CleanProcessor::createEditor() { return new CleanEditor (*this); }

void CleanProcessor::getStateInformation (MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void CleanProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CleanProcessor(); }
