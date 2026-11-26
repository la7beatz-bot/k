#include "PluginEditor.h"

using namespace juce;

static const Colour purple { 0xff9a6bff };
static const Colour purpleDim { 0xff4a4560 };

void CleanLook::drawRotarySlider (Graphics& g, int x, int y, int w, int h,
                                  float pos, float startAngle, float endAngle, Slider&)
{
    auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (8.f);
    const float r = jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float angle = startAngle + pos * (endAngle - startAngle);

    // cuerpo
    g.setGradientFill (ColourGradient (Colour (0xff302d3a), c.x, c.y - r, Colour (0xff0e0d13), c.x, c.y + r, false));
    g.fillEllipse (c.x - r * 0.78f, c.y - r * 0.78f, r * 1.56f, r * 1.56f);

    // pista
    Path track;
    track.addCentredArc (c.x, c.y, r, r, 0.f, startAngle, endAngle, true);
    g.setColour (purpleDim);
    g.strokePath (track, PathStrokeType (4.f, PathStrokeType::curved, PathStrokeType::rounded));

    // valor con brillo
    Path val;
    val.addCentredArc (c.x, c.y, r, r, 0.f, startAngle, angle, true);
    g.setColour (purple.withAlpha (0.25f));
    g.strokePath (val, PathStrokeType (10.f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (purple);
    g.strokePath (val, PathStrokeType (4.f, PathStrokeType::curved, PathStrokeType::rounded));

    // aguja
    const float s = std::sin (angle), co = std::cos (angle);
    g.setColour (Colours::white.withAlpha (0.92f));
    g.drawLine (c.x + s * r * 0.25f, c.y - co * r * 0.25f,
                c.x + s * r * 0.68f, c.y - co * r * 0.68f, 3.f);
}

void HiddenToggle::paint (Graphics& g)
{
    // Se ve como el "grip" de redimensionar: discreto
    auto b = getLocalBounds().toFloat().reduced (6.f);
    g.setColour (Colours::white.withAlpha (0.14f));
    for (int k = 0; k < 3; ++k)
    {
        const float o = (float) k * 5.f;
        g.drawLine (b.getRight() - o, b.getBottom(), b.getRight(), b.getBottom() - o, 1.5f);
    }
}

CleanEditor::CleanEditor (CleanProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    const char* ids[3] = { "compression", "saturation", "fresh" };
    for (int i = 0; i < 3; ++i)
    {
        auto& k = knobs[(size_t) i];
        k.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        k.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        k.setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
        k.setLookAndFeel (&look);
        addAndMakeVisible (k);
        attachments[(size_t) i] = std::make_unique<SliderAttachment> (proc.apvts, ids[i], k);
    }

    const char* names[3] = { "Soft", "Medium", "Hard" };
    for (int i = 0; i < 3; ++i)
    {
        auto& b = modeButtons[(size_t) i];
        b.setButtonText (names[i]);
        b.setColour (TextButton::buttonColourId, Colour (0xff23212b));
        b.setColour (TextButton::buttonOnColourId, purple);
        b.setColour (TextButton::textColourOffId, Colours::white.withAlpha (0.8f));
        b.setColour (TextButton::textColourOnId, Colours::black);
        b.onClick = [this, i]
        {
            if (auto* prm = proc.apvts.getParameter ("mode"))
                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) i));
        };
        addAndMakeVisible (b);
    }

    hidden.onClick = [this]
    {
        if (auto* prm = proc.apvts.getParameter ("active"))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->getValue() > 0.5f ? 0.f : 1.f);
            prm->endChangeGesture();
        }
    };
    addAndMakeVisible (hidden);

    setSize (620, 430);
    startTimerHz (30);
}

CleanEditor::~CleanEditor()
{
    for (auto& k : knobs) k.setLookAndFeel (nullptr);
}

void CleanEditor::resized()
{
    spectrumArea = { 30, 80, 440, 125 };
    meterIn  = { 500, 80, 22, 125 };
    meterOut = { 540, 80, 22, 125 };

    for (int i = 0; i < 3; ++i)
        knobs[(size_t) i].setBounds (40 + i * 190, 235, 110, 110);

    for (int i = 0; i < 3; ++i)
        modeButtons[(size_t) i].setBounds (165 + i * 100, 375, 90, 28);

    hidden.setBounds (getWidth() - 34, getHeight() - 34, 30, 30);
}

void CleanEditor::timerCallback()
{
    const int mode = (int) proc.apvts.getRawParameterValue ("mode")->load();
    for (int i = 0; i < 3; ++i)
        modeButtons[(size_t) i].setToggleState (i == mode, dontSendNotification);

    active = proc.apvts.getRawParameterValue ("active")->load() > 0.5f;

    inL  = jmax (proc.inLevel.load(),  inL  * 0.9f);
    outL = jmax (proc.outLevel.load(), outL * 0.9f);

    if (proc.fftReady.load())
    {
        std::array<float, CleanProcessor::fftSize * 2> tmp = proc.fftData;
        proc.fftReady = false;

        window.multiplyWithWindowingTable (tmp.data(), (size_t) CleanProcessor::fftSize);
        fft.performFrequencyOnlyForwardTransform (tmp.data());

        const float sr = (float) jmax (8000.0, proc.getSampleRate());
        const float binHz = sr / (float) CleanProcessor::fftSize;
        for (int b = 0; b < numBands; ++b)
        {
            const float f0 = 20.f * std::pow (1000.f, (float) b / numBands);
            const float f1 = 20.f * std::pow (1000.f, (float) (b + 1) / numBands);
            const int i0 = jlimit (1, CleanProcessor::fftSize / 2 - 1, (int) (f0 / binHz));
            const int i1 = jlimit (i0, CleanProcessor::fftSize / 2 - 1, (int) (f1 / binHz));
            float m = 0.f;
            for (int i = i0; i <= i1; ++i) m = jmax (m, tmp[(size_t) i]);
            const float db = Decibels::gainToDecibels (m / (CleanProcessor::fftSize * 0.25f), -80.f);
            const float v = jlimit (0.f, 1.f, (db + 80.f) / 80.f);
            bands[(size_t) b] = jmax (v, bands[(size_t) b] * 0.85f);
        }
    }
    repaint();
}

void CleanEditor::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const float h = b.getHeight();

    g.setGradientFill (ColourGradient (Colour (0xff3d2275), 0.f, 0.f, Colour (0xff17151d), 0.f, h * 0.5f, false));
    g.fillRect (b.withHeight (h * 0.5f));
    g.setColour (Colour (0xff1b1a21));
    g.fillRect (b.withTrimmedTop (h * 0.5f));

    const float a = active ? 1.f : 0.35f;

    // título
    g.setColour (purple.withAlpha (a));
    g.setFont (Font (FontOptions (34.f, Font::bold | Font::italic)));
    g.drawText ("Clean 1.0", getLocalBounds().removeFromTop (60), Justification::centred);

    // espectro
    g.setColour (Colours::white.withAlpha (0.06f));
    g.fillRoundedRectangle (spectrumArea.toFloat(), 6.f);
    const float bw = (float) spectrumArea.getWidth() / numBands;
    for (int i = 0; i < numBands; ++i)
    {
        const float v = bands[(size_t) i] * (float) spectrumArea.getHeight();
        g.setColour (purple.withAlpha (0.8f * a));
        g.fillRect ((float) spectrumArea.getX() + i * bw + 1.f,
                    (float) spectrumArea.getBottom() - v, bw - 2.f, v);
    }
    g.setColour (Colours::white.withAlpha (0.5f));
    g.setFont (13.f);
    g.drawText ("SPECTRUM", spectrumArea.withY (spectrumArea.getY() - 20).withHeight (18), Justification::centredLeft);

    // medidores
    auto drawMeter = [&] (Rectangle<int> r, float level, const String& label)
    {
        g.setColour (Colours::white.withAlpha (0.06f));
        g.fillRoundedRectangle (r.toFloat(), 4.f);
        const float db = Decibels::gainToDecibels (level, -60.f);
        const float v = jlimit (0.f, 1.f, (db + 60.f) / 60.f) * (float) r.getHeight();
        g.setColour (purple.withAlpha (a));
        g.fillRoundedRectangle ((float) r.getX(), (float) r.getBottom() - v, (float) r.getWidth(), v, 4.f);
        g.setColour (Colours::white.withAlpha (0.5f));
        g.setFont (13.f);
        g.drawText (label, r.withY (r.getY() - 20).withHeight (18), Justification::centred);
    };
    drawMeter (meterIn, inL, "IN");
    drawMeter (meterOut, outL, "OUT");

    // etiquetas de perillas
    const char* labels[3] = { "Compression", "Saturation", "Fresh" };
    g.setColour (Colours::white.withAlpha (0.9f * a));
    g.setFont (Font (FontOptions (17.f)));
    for (int i = 0; i < 3; ++i)
        g.drawText (labels[i], knobs[(size_t) i].getBounds().withY (345).withHeight (22), Justification::centred);
}
