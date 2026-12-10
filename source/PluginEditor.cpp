#include "PluginEditor.h"

using namespace juce;

static constexpr int kWidth = KilnView::kWidth;
static constexpr int kHeight = KilnView::kHeight;
static constexpr double kMinScale = 0.6, kMaxScale = 2.0;
static const juce::Identifier kUiScaleProp { "uiScale" };

// Section geometry. Signal flow, left to right, meter to meter:
//   IN strip | SHAPE | DRIVE | MIX | OUT strip, the circuit tiles underneath.
namespace
{
constexpr int kW = KilnView::kWidth;
constexpr int kTop = 100;                  // panels start under the section rules
constexpr int kPanelH = 300;
const Rectangle<int> kInStrip  { 24, kTop, 96, kPanelH };
const Rectangle<int> kShape    { 136, kTop, 280, 130 };
const Rectangle<int> kDrive    { 432, kTop, 300, kPanelH };
const Rectangle<int> kRipples   { 418, 94, 328, 318 };   // past the drive frame: the rings dissolve into the gutters
const Rectangle<int> kMix      { 748, kTop, 280, 130 };
const Rectangle<int> kOutStrip { 1044, kTop, 96, kPanelH };
const Rectangle<int> kCircuits { 24, kTop + kPanelH + 20, kW - 48, 88 };
constexpr float kDescY = 514.0f;            // the selected circuit, in the brand's voice
constexpr float kCharRuleY = 560.0f;        // 04 · CHARACTER
const Rectangle<int> kGear { 660, 652, 140, 24 };
const Rectangle<int> kSettingsPanel { kGear.getX(), kGear.getY() - 4 - vr::SettingsOverlay::kPanelHeight, 340, vr::SettingsOverlay::kPanelHeight };
constexpr float kFooterY = 688.0f;

const char* kDescriptions[] = {
    "a valve tape preamp. pentodes into one output valve with feedback, so even hard clipping stays smooth.",
    "a british console channel. silicon class a, transformer weight below, air on top.",
    "an early germanium channel. thick and a little dark, its leakage means it never quite squares off.",
    "one valve, even harmonics. the bias moves with the signal, so the punch survives.",
    "the hungrier valve. bright and hot, and it breaks up when you lean on it.",
};
}

KilnView::KilnView (KilnAudioProcessor& p)
    : proc (p),
      drive (p.apvts, ids::drive, {}, true),
      ripples (p, drive.slider),
      input (p.apvts, ids::input, "INPUT", false, true),
      preLow (p.apvts, ids::lowCut, "LOW CUT"),
      preTone (p.apvts, ids::tone, "TONE", false, true),
      preHigh (p.apvts, ids::preHighCut, "HIGH CUT"),
      postLow (p.apvts, ids::postLowCut, "LOW CUT"),
      postTone (p.apvts, ids::postTone, "TONE", false, true),
      postHigh (p.apvts, ids::highCut, "HIGH CUT"),
      mix (p.apvts, ids::mix, "MIX"),
      output (p.apvts, ids::output, "OUTPUT", false, true),
      slam (p.apvts, ids::slam, "SLAM", "Twenty more decibels into the circuit.", true),
      preBump (p.apvts, ids::bump, "BUMP", "A tape-style head bump: a few dB of boost at the pre low cut frequency, before the circuit."),
      preSteep (p.apvts, ids::preSteep, "STEEP", "Pre high cut slope: 6 dB per octave, or 30 with this on."),
      postBump (p.apvts, ids::postBump, "BUMP", "A head bump at the post low cut frequency, after the circuit."),
      postSteep (p.apvts, ids::steep, "STEEP", "Post high cut slope: 6 dB per octave, or 30 with this on."),
      delta (p.apvts, ids::delta, "DELTA", "Hear only what Kiln adds or takes away: the output minus the time-aligned input. "
                                          "Turn AUTO on to hear the colour without the level change."),
      autoGain (p.apvts, ids::autoGain, "AUTO", "Keeps the loudness level as you drive. Output still trims on top."),
      shape (p.apvts),
      scope (p),
      inputMeter (p, false),
      outputMeter (p, true),
      heat (p),
      circuits (p.apvts),
      eqTab ({ "PRE", "POST" }, "Two EQs, set independently. PRE sits before the circuit and changes what distorts; "
                                "POST sits after it and shapes the result. The dashed curve is the one not shown."),
      eqLink (p.apvts, ids::eqLink, "LINK", "Link: one EQ instead of two, placed PRE, SPLIT or POST like the original Kiln. "
                                           "SPLIT puts low cut and tone before the circuit and high cut after. "
                                           "Unlink to get the separate pre and post EQs back as you left them."),
      linkPlace (p.apvts, ids::eqLinkPlace, { "PRE", "SPLIT", "POST" },
                 "Where the linked EQ sits. Pre: it all shapes what distorts. Split: low cut and tone before, high cut after. "
                 "Post: the circuit sees the raw signal and the EQ shapes the result."),
      character (p.apvts, ids::character, "CHARACTER"),
      unitTag (p),
      mains (p.apvts, ids::mains, "MAINS", { "60 Hz", "50 Hz" }),
      oversampling (p.apvts),
      settingsButton (p.apvts),
      settings (p.apvts)
{
    addAndMakeVisible (ripples);
    for (auto* c : std::initializer_list<Component*> { &drive, &preLow, &preTone, &preHigh, &postLow, &postTone, &postHigh, &mix, &output,
                                                       &slam, &preBump, &preSteep, &postBump, &postSteep, &delta, &autoGain, &shape, &scope, &inputMeter, &outputMeter,
                                                       &circuits, &eqTab, &eqLink, &linkPlace, &input, &heat, &character, &unitTag,
                                                       &mains, &oversampling, &settingsButton })
        addAndMakeVisible (c);

    drive.slider.setTooltip ("How hard the circuit is pushed. The ripples widen as it heats up.");
    preLow.slider.setTooltip ("Pre EQ high-pass: less bass gets distorted. All the way down is off.");
    preTone.slider.setTooltip ("Pre EQ tilt: darker or brighter changes what distorts.");
    preHigh.slider.setTooltip ("Pre EQ low-pass: less treble gets distorted. All the way up is off.");
    postLow.slider.setTooltip ("Post EQ high-pass: trims the low end of the result. All the way down is off.");
    postTone.slider.setTooltip ("Post EQ tilt: darker or brighter result.");
    postHigh.slider.setTooltip ("Post EQ low-pass: tames fizz. All the way up is off.");
    mix.slider.setTooltip ("Blend with the dry signal (time-aligned, so no phasing).");
    output.slider.setTooltip ("Final output level, after the mix.");
    input.slider.setTooltip ("Input level, before everything else. Pushes the whole chain harder or softer.");
    character.slider.setTooltip ("How much of a real unit you hear: mismatched parts between the channels, thermal drift, "
                                 "a supply that sags under load and ripples at twice the mains, and the hiss and hum. "
                                 "At zero it is the fitted reference, exactly.");
    mains.setTooltip ("The mains frequency the unit hums at: 60 Hz in the Americas, 50 Hz in most of the world.");
    circuits.onChange = [this] (int) { repaint (24, (int) kDescY, kWidth - 48, 24); };

    addChildComponent (settings);
    settingsButton.onClick = [this] { showSettings (! settings.isVisible()); };
    settings.onClose = [this] { showSettings (false); };
    settings.onTooltipsChanged = [this] (bool on) { setTooltipsEnabled (on); };
    setTooltipsEnabled (prefs->tooltipsEnabled());

    // Tone reads "dark 25" / "bright 25" / "-25" / "-0.25"; percentages become -1..1.
    preTone.parseText = postTone.parseText = vr::parseTone;
    // the EQ tab is a view choice, kept with the session
    eqTab.onChange = [this] (int i) { showEq (i); };
    linkWatch = std::make_unique<juce::ParameterAttachment> (*p.apvts.getParameter (ids::eqLink), [this] (float) { updateEqView(); });
    showEq ((int) p.apvts.state.getProperty ("eqTab", 0));

    plate = vr::depth::faceplate (kWidth, kHeight);
    setBufferedToImage (true);
    setSize (kWidth, kHeight);
}

void KilnView::setTooltipsEnabled (bool on)
{
    if (on && tooltips == nullptr) tooltips = std::make_unique<juce::TooltipWindow> (this, 700);
    if (! on) tooltips.reset();
}

void KilnView::showEq (int eq)
{
    eq = juce::jlimit (0, 1, eq);
    proc.apvts.state.setProperty ("eqTab", eq, nullptr);
    eqTab.setSelected (eq);
    shape.setSelected (eq);
    updateEqView();
}

void KilnView::updateEqView()
{
    const bool linked = proc.apvts.getParameter (ids::eqLink)->getValue() > 0.5f;
    const int eq = eqTab.selected();
    // linked: the Kiln 1.0 controls (low cut, tone, bump from the pre EQ; high cut, steep from the post EQ)
    for (auto [c, pre, post] : { std::tuple<Component*, bool, bool> { &preLow, true, false }, { &preTone, true, false },
                                 { &preBump, true, false }, { &preHigh, false, false }, { &preSteep, false, false },
                                 { &postLow, false, false }, { &postTone, false, false }, { &postBump, false, false },
                                 { &postHigh, false, true }, { &postSteep, false, true } })
    {
        const bool isPre = c == &preLow || c == &preTone || c == &preBump || c == &preHigh || c == &preSteep;
        c->setVisible (linked ? (pre || post) : (isPre ? eq == 0 : eq == 1));
    }
    eqTab.setVisible (! linked);
    linkPlace.setVisible (linked);
}

void KilnView::showSettings (bool shouldShow)
{
    settings.setVisible (shouldShow);
    if (shouldShow) settings.toFront (false);
    settingsButton.setOpen (shouldShow);
}


KilnAudioProcessorEditor::KilnAudioProcessorEditor (KilnAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), view (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (view);           // before setResizable, so the corner grip sits on top

    // Read the saved size first: setResizeLimits() resizes the (still 0 x 0) editor up to the
    // minimum, and that intermediate size must not overwrite what the session remembered.
    const double scale = jlimit (kMinScale, kMaxScale, (double) p.apvts.state.getProperty (kUiScaleProp, 1.0));

    setResizable (true, true);          // host edges where the host allows it, plus our own corner grip
    setResizeLimits (roundToInt (kWidth * kMinScale), roundToInt (kHeight * kMinScale),
                     roundToInt (kWidth * kMaxScale), roundToInt (kHeight * kMaxScale));
    getConstrainer()->setFixedAspectRatio ((double) kWidth / (double) kHeight);
    setSize (roundToInt (kWidth * scale), roundToInt (kHeight * scale));

    restoringSize = false;
}

KilnAudioProcessorEditor::~KilnAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

void KilnAudioProcessorEditor::resized()
{
    const float scale = (float) getWidth() / (float) kWidth;
    view.setTransform (AffineTransform::scale (scale));
    if (! restoringSize)
        proc.apvts.state.setProperty (kUiScaleProp, scale, nullptr);
}

void KilnView::paint (Graphics& g)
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

    // section rules: number, name, hairline
    auto section = [&] (Rectangle<int> area, const juce::String& label, float y = 84.0f, float rightGap = 0.0f)
    {
        const float x0 = (float) area.getX(), x1 = (float) area.getRight();
        text (g, label, { x0, y - 7.0f, 160.0f, 14.0f }, f.mono (10.0f, 0.06f), col::hair (0.55f), Justification::centredLeft);
        const float tw = GlyphArrangement::getStringWidth (f.mono (10.0f, 0.06f), label) + 10.0f;
        g.setColour (col::hair (0.16f));
        g.drawHorizontalLine ((int) y, x0 + tw, x1 - rightGap);
    };
    section (kInStrip, "IN");
    section (kShape, juce::String::fromUTF8 ("01 \xc2\xb7 SHAPE"), 84.0f, 58.0f);   // room for LINK
    section (kDrive, juce::String::fromUTF8 ("02 \xc2\xb7 DRIVE"));
    section (kMix, juce::String::fromUTF8 ("03 \xc2\xb7 MIX"));
    section (kOutStrip, "OUT");

    // the screens and meters sit in screwed bezels; the drive field has none, its rings fade into the plate
    depth::bezel (g, kShape.toFloat(), 7.0f);
    depth::bezel (g, kMix.toFloat(), 7.0f);
    depth::bezel (g, heat.getBounds().toFloat(), 6.0f, false);
    depth::bezel (g, inputMeter.getBounds().toFloat(), 6.0f, false);
    depth::bezel (g, outputMeter.getBounds().toFloat(), 6.0f, false);

    // selected circuit, in the brand's voice
    text (g, kDescriptions[juce::jlimit (0, 4, circuits.selected())], { 24.0f, kDescY, (float) kWidth - 48.0f, 24.0f },
          f.body (13.0f), col::bone.withAlpha (0.72f));

    // 04 · character
    section ({ 24, 0, kWidth - 48, 0 }, juce::String::fromUTF8 ("04 \xc2\xb7 CHARACTER"), kCharRuleY);
    depth::recess (g, unitTag.getBounds().toFloat().withTrimmedLeft (30.0f).reduced (-2.0f, 2.0f), juce::Colour (0xff120f0d), 4.0f, 8.0f);

    // footer
    text (g, juce::String::fromUTF8 ("VR \xc2\xb7 KILN \xc2\xb7 MMXXVI"), { (float) kWidth - 260.0f, kFooterY, 236.0f, 20.0f },
          f.mono (9.5f, 0.08f), col::hair (0.4f), Justification::centredRight);
    text (g, "made by hand, in arizona.", { (float) kWidth - 470.0f, kFooterY, 200.0f, 20.0f }, f.body (11.0f), col::hair (0.35f),
          Justification::centredLeft);
}

void KilnView::resized()
{
    const int ky = 246, kw = 92, kh = 122;

    // IN strip: tall meter, trim under it
    inputMeter.setBounds (kInStrip.getX(), kInStrip.getY(), kInStrip.getWidth(), 172);
    input.setBounds (kInStrip.getX(), kInStrip.getBottom() - kh - 4, kInStrip.getWidth(), kh);

    // SHAPE
    shape.setBounds (kShape);
    for (auto [low, tn, high, bmp, stp] : { std::tuple { &preLow, &preTone, &preHigh, &preBump, &preSteep },
                                            std::tuple { &postLow, &postTone, &postHigh, &postBump, &postSteep } })
    {
        low->setBounds (kShape.getX(), ky, kw, kh);
        tn->setBounds (kShape.getCentreX() - kw / 2, ky, kw, kh);
        high->setBounds (kShape.getRight() - kw, ky, kw, kh);
        bmp->setBounds (low->getBounds().getCentreX() - 29, ky + kh + 6, 58, 24);
        stp->setBounds (high->getBounds().getCentreX() - 29, ky + kh + 6, 58, 24);
    }
    eqTab.setBounds (kShape.getCentreX() - 44, ky + kh + 6, 88, 24);
    linkPlace.setBounds (kShape.getCentreX() - 56, ky + kh + 6, 112, 24);
    eqLink.setBounds (kShape.getRight() - 50, 84 - 10, 50, 20);   // in the SHAPE header line

    // DRIVE: dial and slam
    ripples.setBounds (kRipples);
    ripples.setFeather (24.0f, 44.0f);
    const int dSize = 210;
    drive.setBounds (kDrive.getCentreX() - dSize / 2, kDrive.getY() + 36, dSize, dSize);
    {
        const auto knob = drive.slider.getBounds().toFloat() + drive.getPosition().toFloat() - ripples.getPosition().toFloat();
        ripples.setKnob (knob.getCentre(), juce::jmin (knob.getWidth(), knob.getHeight()) * 0.5f - 4.0f);
    }
    slam.setBounds (kDrive.getCentreX() - 50, kDrive.getBottom() - 46, 100, 32);

    // MIX: scope, the heat meter beside the mix knob, delta and auto
    scope.setBounds (kMix);
    heat.setBounds (kMix.getX(), ky + 8, 150, 100);
    mix.setBounds (kMix.getRight() - kw - 14, ky, kw, kh);
    delta.setBounds (heat.getBounds().getCentreX() - 31, ky + kh + 6, 62, 24);
    autoGain.setBounds (mix.getBounds().getCentreX() - 31, ky + kh + 6, 62, 24);

    // OUT strip
    outputMeter.setBounds (kOutStrip.getX(), kOutStrip.getY(), kOutStrip.getWidth(), 172);
    output.setBounds (kOutStrip.getX(), kOutStrip.getBottom() - kh - 4, kOutStrip.getWidth(), kh);

    circuits.setBounds (kCircuits);

    // 04 · CHARACTER: amount, the unit's tag, mains and oversampling, the settings gear
    character.setBounds (24, (int) kCharRuleY + 12, 96, 112);
    unitTag.setBounds (136, (int) kCharRuleY + 18, 480, 100);
    mains.setBounds (kGear.getX(), (int) kCharRuleY + 28, 260, 20);
    oversampling.setBounds (kGear.getX(), (int) kCharRuleY + 60, 260, 20);
    settingsButton.setBounds (kGear);
    settings.setBounds (getLocalBounds());
    settings.setPanel (kSettingsPanel);
}
