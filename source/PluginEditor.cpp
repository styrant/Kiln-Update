#include "PluginEditor.h"

using namespace juce;

static constexpr int kWidth = 960;
static constexpr int kHeight = 704;

// Section geometry
static const Rectangle<int> kShape { 24, 106, 300, 130 };
static const Rectangle<int> kCircuit { 340, 106, 280, 296 };
static const Rectangle<int> kOut { 636, 106, 300, 130 };

static const char* kDescriptions[] = {
    "a valve tape preamp. pentodes into one output valve with feedback, so even hard clipping stays smooth.",
    "a british console channel. silicon class a, transformer weight below, air on top.",
    "an early germanium channel. thick and a little dark, its leakage means it never quite squares off.",
    "one valve, even harmonics. the bias moves with the signal, so the punch survives.",
    "the hungrier valve. bright and hot, and it breaks up when you lean on it.",
};

KilnAudioProcessorEditor::KilnAudioProcessorEditor (KilnAudioProcessor& p)
    : AudioProcessorEditor (&p),
      drive (p.apvts, ids::drive, {}, true),
      ripples (p, drive.slider),
      lowCut (p.apvts, ids::lowCut, "LOW CUT"),
      tone (p.apvts, ids::tone, "TONE", false, true),
      highCut (p.apvts, ids::highCut, "HIGH CUT"),
      mix (p.apvts, ids::mix, "MIX"),
      output (p.apvts, ids::output, "OUTPUT", false, true),
      slam (p.apvts, ids::slam, "SLAM", "Twenty more decibels into the circuit.", true),
      bump (p.apvts, ids::bump, "BUMP", "A tape-style head bump: a few dB of boost at the low cut frequency, before the circuit."),
      steep (p.apvts, ids::steep, "STEEP", "High cut slope: 6 dB per octave, or 30 with this on."),
      autoGain (p.apvts, ids::autoGain, "AUTO", "Keeps the loudness level as you drive. Output still trims on top."),
      shape (p.apvts),
      scope (p),
      meter (p),
      circuits (p.apvts),
      oversampling (p.apvts),
      character (p.apvts, ids::character, "CHARACTER"),
      unitTag (p),
      mains (p.apvts, ids::mains, "MAINS", { "60 Hz", "50 Hz" })
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (ripples);        // behind the drive knob
    for (auto* c : std::initializer_list<Component*> { &drive, &lowCut, &tone, &highCut, &mix, &output, &slam, &bump,
                                                       &steep, &autoGain, &shape, &scope, &meter, &circuits, &oversampling,
                                                       &character, &unitTag, &mains })
        addAndMakeVisible (c);

    drive.slider.setTooltip ("How hard the circuit is pushed. The ripples widen as it heats up.");
    lowCut.slider.setTooltip ("High-pass before the circuit, so less bass gets distorted.");
    tone.slider.setTooltip ("Tilt before the circuit: darker or brighter changes what distorts.");
    highCut.slider.setTooltip ("Low-pass after the circuit to tame fizz.");
    mix.slider.setTooltip ("Blend with the dry signal (time-aligned, so no phasing).");
    output.slider.setTooltip ("Output level.");
    character.slider.setTooltip ("How much of a real unit you hear: mismatched parts between the channels, thermal drift, "
                                 "a supply that sags under load and ripples at twice the mains, and the hiss and hum. "
                                 "At zero it is the fitted reference, exactly.");
    mains.setTooltip ("The mains frequency the unit hums at: 60 Hz in the Americas, 50 Hz in most of the world.");

    circuits.onChange = [this] (int) { repaint (24, 520, kWidth - 48, 24); };
    plate = vr::depth::faceplate (kWidth, kHeight);
    setBufferedToImage (true);
    setSize (kWidth, kHeight);
}

KilnAudioProcessorEditor::~KilnAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

void KilnAudioProcessorEditor::paint (Graphics& g)
{
    using namespace vr;
    const auto& f = *fonts;
    // the faceplate: powder-coated steel, a screw in each corner
    g.drawImage (plate, getLocalBounds().toFloat());
    for (auto pt : { Point<float> (14.0f, 35.0f), Point<float> ((float) kWidth - 14.0f, 35.0f),
                     Point<float> (14.0f, (float) kHeight - 14.0f), Point<float> ((float) kWidth - 14.0f, (float) kHeight - 14.0f) })
        depth::screw (g, pt, 5.0f, pt.x * 0.01f + pt.y * 0.02f);

    // the nameplate: a bone enamel plate, lettering stamped into it
    const auto plateR = Rectangle<float> (30.0f, 8.0f, (float) kWidth - 60.0f, 54.0f);
    depth::raised (g, plateR, depth::mat::enamel, 4.0f, 4.0f, 0.06f);
    for (auto pt : { Point<float> (plateR.getX() + 11.0f, plateR.getCentreY()), Point<float> (plateR.getRight() - 11.0f, plateR.getCentreY()) })
        depth::screw (g, pt, 4.0f, 0.3f);
    auto stamped = [&] (const juce::String& s, Rectangle<float> r, const juce::Font& font, juce::Colour c, Justification j)
    {
        text (g, s, r.translated (0.0f, 1.0f), font, juce::Colours::white.withAlpha (0.7f), j);   // lit lower edge of the stamp
        text (g, s, r, font, c, j);
    };
    stamped ("Kiln", { 62.0f, 8.0f, 110.0f, 54.0f }, f.display (42.0f), col::ink, Justification::centredLeft);
    stamped ("five-circuit saturator", { 160.0f, 28.0f, 220.0f, 22.0f }, f.body (14.5f), col::ink.withAlpha (0.72f), Justification::centredLeft);
    stamped ("VELVET RIPPLE", { (float) kWidth - 410.0f, 23.0f, 260.0f, 24.0f }, f.label (11.0f, 0.34f), col::ink, Justification::centredRight);
    drawEmblem (g, f, { (float) kWidth - 100.0f, 36.0f }, 16.0f, juce::Colours::white.withAlpha (0.6f));
    drawEmblem (g, f, { (float) kWidth - 100.0f, 35.0f }, 16.0f, col::ink);

    // section rules: number, name, hairline, caption
    auto section = [&] (Rectangle<int> area, const juce::String& label, const juce::String& caption, float y = 84.0f)
    {
        const float x0 = (float) area.getX(), x1 = (float) area.getRight();
        text (g, label, { x0, y - 7.0f, 140.0f, 14.0f }, f.mono (10.0f, 0.06f), col::hair (0.55f), Justification::centredLeft);
        const float tw = GlyphArrangement::getStringWidth (f.mono (10.0f, 0.06f), label) + 10.0f;
        const float cw = GlyphArrangement::getStringWidth (f.body (10.5f), caption) + 10.0f;
        g.setColour (col::hair (0.16f));
        g.drawHorizontalLine ((int) y, x0 + tw, x1 - cw);
        text (g, caption, { x1 - cw, y - 7.0f, cw, 14.0f }, f.body (10.5f), col::hair (0.45f), Justification::centredRight);
    };
    section (kShape, juce::String::fromUTF8 ("01 \xc2\xb7 SHAPE"), "pre and post");
    section (kCircuit, juce::String::fromUTF8 ("02 \xc2\xb7 DRIVE"), "the circuit");
    section (kOut, juce::String::fromUTF8 ("03 \xc2\xb7 OUT"), "what comes out");

    // the drive bay is let into the panel; the screens and the meter sit in screwed bezels
    depth::recess (g, kCircuit.toFloat(), juce::Colour (0xff0f0c0b), 6.0f, 12.0f);
    depth::bezel (g, kShape.toFloat(), 7.0f);
    depth::bezel (g, kOut.toFloat(), 7.0f);
    depth::bezel (g, meter.getBounds().toFloat(), 6.0f, false);
    depth::recess (g, unitTag.getBounds().toFloat().withTrimmedLeft (30.0f).reduced (-2.0f, 2.0f), juce::Colour (0xff120f0d), 4.0f, 8.0f);

    // selected circuit, in the brand's voice
    text (g, kDescriptions[circuits.selected()], { 24.0f, 520.0f, (float) kWidth - 48.0f, 24.0f }, f.body (13.0f),
          col::bone.withAlpha (0.72f));

    // 04 · character
    section ({ 24, 0, kWidth - 48, 0 }, juce::String::fromUTF8 ("04 \xc2\xb7 CHARACTER"), "the unit in front of you", 566.0f);

    // footer
    text (g, juce::String::fromUTF8 ("VR \xc2\xb7 KILN \xc2\xb7 MMXXVI"), { (float) kWidth - 260.0f, 670.0f, 236.0f, 20.0f },
          f.mono (9.5f, 0.08f), col::hair (0.4f), Justification::centredRight);
    text (g, "designed in arizona.", { 640.0f, 670.0f, 200.0f, 20.0f }, f.body (11.0f), col::hair (0.35f), Justification::centredLeft);
}

void KilnAudioProcessorEditor::resized()
{
    // 01 · SHAPE
    shape.setBounds (kShape);
    const int ky = 250, kw = 96, kh = 122;
    lowCut.setBounds (kShape.getX(), ky, kw, kh);
    tone.setBounds (kShape.getCentreX() - kw / 2, ky, kw, kh);
    highCut.setBounds (kShape.getRight() - kw, ky, kw, kh);
    bump.setBounds (lowCut.getX() + 14, ky + kh + 6, kw - 28, 24);
    steep.setBounds (highCut.getX() + 14, ky + kh + 6, kw - 28, 24);

    // 02 · DRIVE
    ripples.setBounds (kCircuit.reduced (1));
    const int dSize = 196;
    drive.setBounds (kCircuit.getCentreX() - dSize / 2, kCircuit.getY() + 22, dSize, dSize);
    {
        const auto knob = drive.slider.getBounds().toFloat() + drive.getPosition().toFloat() - ripples.getPosition().toFloat();
        ripples.setKnob (knob.getCentre(), juce::jmin (knob.getWidth(), knob.getHeight()) * 0.5f - 4.0f);
    }
    slam.setBounds (kCircuit.getCentreX() - 62, kCircuit.getBottom() - 54, 124, 42);

    // 03 · OUT
    scope.setBounds (kOut);
    meter.setBounds (kOut.getX(), ky + 6, 128, 96);
    mix.setBounds (kOut.getRight() - 2 * 82 - 6, ky, 82, kh);
    output.setBounds (kOut.getRight() - 82, ky, 82, kh);
    autoGain.setBounds (output.getX() + 10, ky + kh + 6, 62, 24);

    // circuits + footer
    circuits.setBounds (24, 424, kWidth - 48, 88);
    // 04 · character
    character.setBounds (24, 578, 96, 112);
    unitTag.setBounds (136, 584, 480, 100);
    mains.setBounds (640, 594, 240, 20);
    oversampling.setBounds (640, 626, 240, 20);
}
