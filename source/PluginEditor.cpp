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
constexpr int kFooterY = 524;
const Rectangle<int> kSettingsPanel { 24, kFooterY - 2 - vr::SettingsOverlay::kPanelHeight, 340, vr::SettingsOverlay::kPanelHeight };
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
      circuits (p.apvts),
      eqTab ({ "PRE", "POST" }, "Two EQs, set independently. PRE sits before the circuit and changes what distorts; "
                                "POST sits after it and shapes the result. The dashed curve is the one not shown."),
      eqLink (p.apvts, ids::eqLink, "LINK", "Link: one EQ instead of two, placed PRE, SPLIT or POST like the original Kiln. "
                                           "SPLIT puts low cut and tone before the circuit and high cut after. "
                                           "Unlink to get the separate pre and post EQs back as you left them."),
      linkPlace (p.apvts, ids::eqLinkPlace, { "PRE", "SPLIT", "POST" },
                 "Where the linked EQ sits. Pre: it all shapes what distorts. Split: low cut and tone before, high cut after. "
                 "Post: the circuit sees the raw signal and the EQ shapes the result."),
      settingsButton (p.apvts),
      settings (p.apvts)
{
    addAndMakeVisible (ripples);
    for (auto* c : std::initializer_list<Component*> { &drive, &preLow, &preTone, &preHigh, &postLow, &postTone, &postHigh, &mix, &output,
                                                       &slam, &preBump, &preSteep, &postBump, &postSteep, &delta, &autoGain, &shape, &scope, &inputMeter, &outputMeter,
                                                       &circuits, &eqTab, &eqLink, &linkPlace, &input, &settingsButton })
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

    grain = vr::makeGrain (kWidth, kHeight, 11);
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
    g.fillAll (col::ink);

    const auto header = Rectangle<float> (0.0f, 0.0f, (float) kWidth, 68.0f);
    g.setColour (col::bone);
    g.fillRect (header);
    text (g, "Kiln", { 26.0f, 8.0f, 110.0f, 52.0f }, f.display (42.0f), col::ink, Justification::centredLeft);
    text (g, "five-circuit saturator", { 128.0f, 27.0f, 220.0f, 22.0f }, f.body (14.5f), col::ink.withAlpha (0.72f),
          Justification::centredLeft);
    text (g, "VELVET RIPPLE", { (float) kWidth - 360.0f, 22.0f, 260.0f, 24.0f }, f.label (11.0f, 0.34f), col::ink,
          Justification::centredRight);
    drawEmblem (g, f, { (float) kWidth - 46.0f, 34.0f }, 17.0f, col::ink);

    auto section = [&] (Rectangle<int> area, const juce::String& label)
    {
        const float y = 84.0f;
        const float x0 = (float) area.getX(), x1 = (float) area.getRight();
        text (g, label, { x0, y - 7.0f, 140.0f, 14.0f }, f.mono (10.0f, 0.06f), col::hair (0.55f), Justification::centredLeft);
        const float tw = GlyphArrangement::getStringWidth (f.mono (10.0f, 0.06f), label) + 10.0f;
        g.setColour (col::hair (0.16f));
        g.drawHorizontalLine ((int) y, x0 + tw, area == kShape ? x1 - 58.0f : x1);   // SHAPE: room for LINK
    };
    section (kInStrip, "IN");
    section (kShape, "SHAPE");
    section (kDrive, "DRIVE");
    section (kMix, "MIX");
    section (kOutStrip, "OUT");

    // the two meter strips get a hairline frame; the drive field has none, its rings fade out instead
    g.setColour (col::hair (0.10f));
    g.drawRect (kInStrip.toFloat(), 1.0f);
    g.drawRect (kOutStrip.toFloat(), 1.0f);

    g.setColour (col::hair (0.16f));
    g.drawHorizontalLine (kFooterY, 24.0f, (float) kWidth - 24.0f);
    text (g, juce::String::fromUTF8 ("VR \xc2\xb7 KILN \xc2\xb7 MMXXVI"), { (float) kWidth - 260.0f, kFooterY + 10.0f, 236.0f, 24.0f },
          f.mono (9.5f, 0.08f), col::hair (0.4f), Justification::centredRight);
    text (g, "made by hand, in arizona.", { (float) kWidth * 0.5f - 150.0f, kFooterY + 10.0f, 300.0f, 24.0f }, f.body (11.0f), col::hair (0.35f));
    g.drawImageAt (grain, 0, 0, false);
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

    // MIX: scope, mix, delta and auto
    scope.setBounds (kMix);
    mix.setBounds (kMix.getCentreX() - kw / 2, ky, kw, kh);
    delta.setBounds (kMix.getCentreX() - 8 - 62, ky + kh + 6, 62, 24);
    autoGain.setBounds (kMix.getCentreX() + 8, ky + kh + 6, 62, 24);

    // OUT strip
    outputMeter.setBounds (kOutStrip.getX(), kOutStrip.getY(), kOutStrip.getWidth(), 172);
    output.setBounds (kOutStrip.getX(), kOutStrip.getBottom() - kh - 4, kOutStrip.getWidth(), kh);

    settingsButton.setBounds (24, kFooterY + 10, 120, 24);
    circuits.setBounds (kCircuits);
    settings.setBounds (getLocalBounds());
    settings.setPanel (kSettingsPanel);
}
