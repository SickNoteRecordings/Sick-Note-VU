#include <juce_audio_utils/juce_audio_utils.h>
#include "BinaryData.h"

// Classic VU: full-wave rectified average into a second-order "needle"
// (about 300 ms to reach 99%, slight overshoot).
struct VuBallistics
{
    double pos = 0, vel = 0, dt = 1.0 / 48000.0;
    static constexpr double zeta = 0.81, wn = 13.5;

    float process (double target)
    {
        vel += (wn * wn * (target - pos) - 2.0 * zeta * wn * vel) * dt;
        pos += vel * dt;
        return (float) pos;
    }
};

class VuProcessor : public juce::AudioProcessor
{
public:
    VuProcessor()
        : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
    {
        addParameter (reference = new juce::AudioParameterFloat (juce::ParameterID { "ref", 1 },
                      "0 VU = dBFS", juce::NormalisableRange<float> (-24.0f, -8.0f, 1.0f), -18.0f));
    }

    std::atomic<float> level { 0.0f };   // 1.0 == 0 VU
    juce::AudioParameterFloat* reference;

    void prepareToPlay (double sr, int) override { needle = {}; needle.dt = 1.0 / sr; level = 0; }
    void releaseResources() override {}

    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        const auto out = l.getMainOutputChannelSet();
        return out == l.getMainInputChannelSet()
            && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
    }

    // Audio passes through untouched; we only read it.
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        const int channels = getTotalNumInputChannels();
        if (channels == 0) return;

        // Calibrated with a sine wave: peak at the reference level reads 0 VU.
        const double gain = juce::MathConstants<double>::halfPi
                          / juce::Decibels::decibelsToGain ((double) reference->get());
        float value = level.load();

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            double sum = 0;
            for (int c = 0; c < channels; ++c)
                sum += std::abs (buffer.getSample (c, i));
            value = needle.process (sum / channels * gain);
        }
        level = value;
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Studio VU"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& dest) override
    {
        juce::XmlElement xml ("StudioVU");
        xml.setAttribute ("ref", (double) reference->get());
        copyXmlToBinary (xml, dest);
    }

    void setStateInformation (const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary (data, size))
        {
            *reference = (float) xml->getDoubleAttribute ("ref", -18.0);
        }
    }

private:
    VuBallistics needle;
};

class VuEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit VuEditor (VuProcessor& p) : AudioProcessorEditor (p), proc (p)
    {
        logo = juce::ImageFileFormat::loadFrom (BinaryData::logo_png, BinaryData::logo_pngSize);
        presents = juce::ImageFileFormat::loadFrom (BinaryData::presents_png, BinaryData::presents_pngSize);

        ref.setSliderStyle (juce::Slider::LinearHorizontal);
        ref.setTextBoxStyle (juce::Slider::TextBoxRight, false, 110, 22);
        attachment = std::make_unique<juce::SliderParameterAttachment> (*proc.reference, ref);
        ref.textFromValueFunction = [] (double v) { return "0 VU = " + juce::String ((int) v) + " dB"; };
        ref.updateText();
        addChildComponent (ref);

        setResizable (true, true);
        setResizeLimits (400, 260, 7680, 4320);
        setSize (800, 520);
        startTimerHz (60);
    }

    void resized() override
    {
        ref.setBounds (10, 10, juce::jmin (300, getWidth() - 20), 26);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff0b231b));

        // Everything is drawn on an 800 x 520 canvas, then scaled to fit.
        const float s = juce::jmin (getWidth() / 800.0f, getHeight() / 520.0f);
        g.addTransform (juce::AffineTransform::scale (s)
                        .translated ((getWidth() - 800.0f * s) * 0.5f, (getHeight() - 520.0f * s) * 0.5f));

        drawCabinet (g);
        const juce::Rectangle<float> face (44, 44, 712, 432);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffbf0cf), 400, 80,
                                                 juce::Colour (0xffe3c988), 400, 486, false));
        g.fillRoundedRectangle (face, 34);
        g.setColour (juce::Colour (0xffc9a14a));
        g.drawRoundedRectangle (face, 34, 5);

        const juce::Point<float> pivot (400, 500);
        const float radius = 370;
        const juce::Colour ink (0xff00664a), red (0xffbf5700);

        auto arc = [&] (float from, float to, juce::Colour c, float thickness, float r)
        {
            juce::Path path;
            path.addCentredArc (pivot.x, pivot.y, r, r, 0, angleFor (from), angleFor (to), true);
            g.setColour (c);
            g.strokePath (path, juce::PathStrokeType (thickness));
        };
        arc (dbToPos (-20), dbToPos (0), ink, 3, radius);
        arc (dbToPos (0), 1.0f, red, 12, radius + 4.5f);

        // Thin rainbow following the arch, under the readings.
        arc (dbToPos (-20), 1.0f, ink, 4, radius - 13);
        arc (dbToPos (-20), 1.0f, red, 4, radius - 20);
        arc (dbToPos (-20), 1.0f, juce::Colour (0xffd99a1e), 4, radius - 27);

        g.setFont (retroFont (26.0f));
        for (int db : { -20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3 })
        {
            const float a = angleFor (dbToPos ((float) db));
            g.setColour (db > 0 ? red : ink);
            g.drawLine ({ pivot.getPointOnCircumference (radius, a),
                          pivot.getPointOnCircumference (radius + 22, a) }, 3);
            const auto at = pivot.getPointOnCircumference (radius + 46, a);
            g.drawText (juce::String (std::abs (db)), juce::Rectangle<float> (44, 28).withCentre (at),
                        juce::Justification::centred);
        }

        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (logo,     { 190, 231, 420, 67 }, juce::RectanglePlacement::centred);
        g.drawImage (presents, { 250, 312, 300, 28 }, juce::RectanglePlacement::centred);

        static const auto seventies = juce::Typeface::createSystemTypefaceFor (
            BinaryData::ShrikhandRegular_ttf, (size_t) BinaryData::ShrikhandRegular_ttfSize);
        g.setColour (red);
        g.setFont (juce::FontOptions (seventies).withHeight (60.0f).withHorizontalScale (1.12f));
        g.drawFittedText ("Adventures in Analogue", 130, 359, 540, 66, juce::Justification::centred, 1);

        // Needle, clipped to the face; it rests just left of -20.
        {
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (face.reduced (3).toNearestInt());
            const float a = angleFor (juce::jlimit (-0.02f, 1.06f, shown));
            g.setColour (ink);
            g.drawLine ({ pivot, pivot.getPointOnCircumference (radius + 30, a) }, 4);
            g.fillEllipse (juce::Rectangle<float> (110, 110).withCentre (pivot));
        }
    }

    // Controls only appear while the mouse is over the meter, so video stays clean.
    void timerCallback() override
    {
        const bool over = isMouseOverOrDragging (true);
        ref.setVisible (over);
        shown = proc.level.load() / juce::Decibels::decibelsToGain (3.0f);
        repaint();
    }

private:
    // Cooper Black if this computer has it, otherwise the standard bold font.
    static juce::FontOptions retroFont (float height)
    {
        static const bool found = juce::Font::findAllTypefaceNames().contains ("Cooper Black");
        return found ? juce::FontOptions ("Cooper Black", height, juce::Font::plain)
                     : juce::FontOptions (height, juce::Font::bold);
    }

    static void drawCabinet (juce::Graphics& g)
    {
        const juce::Rectangle<float> box (8, 8, 784, 504);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff7a4a26), 0, 8,
                                                 juce::Colour (0xff45250f), 0, 512, false));
        g.fillRoundedRectangle (box, 48);

        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (box, 48);
        g.reduceClipRegion (clip);

        // Wood grain: fixed seed so it doesn't shimmer between frames.
        juce::Random random (1974);
        for (int i = 0; i < 90; ++i)
        {
            const float y = 8 + random.nextFloat() * 504;
            const float bend = random.nextFloat() * 24 - 12;
            juce::Path grain;
            grain.startNewSubPath (8, y);
            grain.cubicTo (260, y + bend, 540, y - bend, 792, y + bend * 0.5f);
            g.setColour (juce::Colour (random.nextBool() ? 0xff2a1307 : 0xffa76c3a).withAlpha (0.35f));
            g.strokePath (grain, juce::PathStrokeType (0.6f + random.nextFloat() * 2.2f));
        }
    }

    // 0..1 across the scale; linear in voltage like a real VU, +3 = 1.
    static float dbToPos (float db) { return juce::Decibels::decibelsToGain (db - 3.0f); }
    static float angleFor (float pos) { return juce::degreesToRadians (-48.0f + 96.0f * pos); }

    VuProcessor& proc;
    juce::Image logo, presents;
    float shown = 0;
    juce::Slider ref;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
};

juce::AudioProcessorEditor* VuProcessor::createEditor() { return new VuEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VuProcessor(); }
