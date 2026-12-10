#include "VRComponents.h"
#include "VRGlyphs.h"
#include <complex>

namespace vr {

using juce::Colour;
using juce::Graphics;
using juce::Point;
using juce::Rectangle;
constexpr float kPiF = juce::MathConstants<float>::pi;
constexpr float kTwoPiF = juce::MathConstants<float>::twoPi;

// ───────────────────────────── Knob ─────────────────────────────
Knob::Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& name,
            bool big, bool bipolar)
    : title (name), isBig (big)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (kPiF * 1.25f, kPiF * 2.75f, true);
    slider.setMouseDragSensitivity (big ? 340 : 220);
    slider.getProperties().set ("big", big);
    slider.getProperties().set ("bipolar", bipolar);
    addAndMakeVisible (slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);
    slider.onValueChange = [this] { repaint(); };
    if (auto* p = state.getParameter (paramId))
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
}

void Knob::resized()
{
    auto r = getLocalBounds();
    if (title.isNotEmpty()) r.removeFromTop (18);
    if (! isBig) r.removeFromBottom (20);   // the big knob shows its value in its own centre
    slider.setBounds (r);
}

void Knob::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    if (title.isNotEmpty())
        text (g, title, r.removeFromTop (18.0f), fonts->label (10.5f, 0.16f), col::hair (0.62f));
    if (! isBig)
        text (g, slider.getTextFromValue (slider.getValue()), r.removeFromBottom (20.0f), fonts->mono (12.0f),
              col::bone.withAlpha (0.92f));
}

// ───────────────────────────── Toggle ─────────────────────────────
Toggle::Toggle (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& t,
                const juce::String& tip, bool stamp)
{
    button.setButtonText (t);
    button.setTooltip (tip);
    button.getProperties().set ("stamp", stamp);
    addAndMakeVisible (button);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, paramId, button);
}

// ───────────────────────────── Ripple field ─────────────────────────────
RippleField::RippleField (KilnAudioProcessor& p, juce::Slider& drive) : proc (p), driveSlider (drive)
{
    setInterceptsMouseClicks (false, false);
    startTimerHz (30);
}

void RippleField::timerCallback()
{
    const float target = juce::jlimit (0.0f, 1.0f, (proc.getHeatDb() + 30.0f) / 48.0f);
    heat += (target - heat) * (target > heat ? 0.30f : 0.05f);
    const float dt = 1.0f / 30.0f;
    time += dt;
    phase += dt * (0.08f + 0.50f * heat);          // patient drift, quicker when hot
    if (phase >= 1.0f) phase -= 1.0f;
    repaint();
}

void RippleField::paint (Graphics& g)
{
    const float drive = (float) driveSlider.valueToProportionOfLength (driveSlider.getValue());
    const bool slam = proc.apvts.getRawParameterValue (ids::slam)->load() > 0.5f;
    const float d = juce::jlimit (0.0f, 1.0f, drive + (slam ? 0.3f : 0.0f));
    const auto c = knobCentre;

    // warm at the centre, cooling outward; heat pushes the warm colours further out
    const Colour ramp[] = { col::honey, col::amber, col::claret, col::oxblood, col::teal };
    auto rampAt = [&] (float t)
    {
        t = juce::jlimit (0.0f, 1.0f, t) * 4.0f;
        const int i = juce::jmin (3, (int) t);
        return ramp[i].interpolatedWith (ramp[i + 1], t - (float) i);
    };

    const float sunR = knobRadius + 4.0f + 10.0f * d + 4.0f * heat;
    const int n = 7 + juce::roundToInt (9.0f * d);
    const float spacing = 10.0f + 7.0f * d;
    const float r0 = sunR + 6.0f;
    for (int k = n - 1; k >= 0; --k)
    {
        const float kk = (float) k + phase;
        const float t = kk / (float) n;
        float alpha = std::pow (1.0f - juce::jlimit (0.0f, 1.0f, t), 1.3f) * (0.30f + 0.62f * d);
        if (k == 0) alpha *= phase;
        const float width = 1.0f + 3.0f * d * (1.0f - t) + 1.5f * heat * (1.0f - t);
        const float wob = (0.4f + 2.5f * d * d + 7.0f * d * heat) * (0.25f + t);
        const float lobes = (float) (3 + (k % 3));
        const float rr = r0 + kk * spacing;
        juce::Path ring;
        constexpr int N = 96;
        for (int i = 0; i <= N; ++i)
        {
            const float a = kTwoPiF * (float) i / (float) N;
            const float rad = rr + wob * std::sin (a * lobes + time * (0.5f + 0.12f * (float) k) + (float) k * 0.9f);
            const Point<float> pt (c.x + rad * std::sin (a), c.y - rad * std::cos (a));
            if (i == 0) ring.startNewSubPath (pt); else ring.lineTo (pt);
        }
        ring.closeSubPath();
        g.setColour (rampAt (t * (1.55f - 1.05f * d) + 0.08f).withAlpha (alpha));
        g.strokePath (ring, juce::PathStrokeType (width));
    }

    // the sun the drive knob sits on
    g.setColour (col::honey);
    g.fillEllipse (Rectangle<float> (sunR * 2.0f, sunR * 2.0f).withCentre (c));
}

// ───────────────────────────── Shape display ─────────────────────────────
static std::complex<double> respBiquad (const kiln::Biquad& b, std::complex<double> z1)
{
    const auto z2 = z1 * z1;
    return (b.b0 + b.b1 * z1 + b.b2 * z2) / (1.0 + b.a1 * z1 + b.a2 * z2);
}

static std::complex<double> respOnePole (const kiln::OnePole& o, std::complex<double> z1)
{
    return (o.b0 + o.b1 * z1) / (1.0 + o.a1 * z1);
}

ShapeDisplay::ShapeDisplay (juce::AudioProcessorValueTreeState& state)
{
    pLow = state.getParameter (ids::lowCut);
    pBump = state.getParameter (ids::bump);
    pTone = state.getParameter (ids::tone);
    pHigh = state.getParameter (ids::highCut);
    pSteep = state.getParameter (ids::steep);
    startTimerHz (30);
}

void ShapeDisplay::timerCallback()
{
    auto val = [] (juce::RangedAudioParameter* p) { return p->convertFrom0to1 (p->getValue()); };
    const float l = val (pLow), b = val (pBump), t = val (pTone), h = val (pHigh), s = val (pSteep);
    if (std::abs (l - vLow) + std::abs (b - vBump) + std::abs (t - vTone) + std::abs (h - vHigh) + std::abs (s - vSteep) > 1e-5f)
    {
        vLow = l; vBump = b; vTone = t; vHigh = h; vSteep = s;
        repaint();
    }
}

Rectangle<float> ShapeDisplay::plot() const
{
    return getLocalBounds().toFloat().reduced (12.0f, 10.0f).withTrimmedBottom (14.0f);
}

float ShapeDisplay::xForHz (float hz) const
{
    const auto p = plot();
    return p.getX() + p.getWidth() * std::log10 (juce::jlimit (20.0f, 20000.0f, hz) / 20.0f) / 3.0f;
}

float ShapeDisplay::hzForX (float x) const
{
    const auto p = plot();
    return 20.0f * std::pow (1000.0f, (x - p.getX()) / p.getWidth());
}

float ShapeDisplay::yForDb (float db) const
{
    const auto p = plot();
    return p.getBottom() - p.getHeight() * (juce::jlimit (-24.0f, 12.0f, db) + 24.0f) / 36.0f;
}

float ShapeDisplay::responseDb (float hz) const
{
    constexpr double fs = 48000.0;
    kiln::Biquad hp;
    hp.highpass (fs, vLow, vBump > 0.5f ? kiln::kBumpQ : 0.7071);
    const double A = kiln::dbToGain (2.0 * vTone * kiln::kTiltMaxDb);
    kiln::OnePole tilt;
    tilt.highShelf (fs, kiln::kTiltPivotHz, A);
    const double hcHz = std::min ((double) vHigh, 0.45 * fs);
    kiln::OnePole hc1; hc1.lowpass (fs, hcHz);
    kiln::Biquad hc2, hc3;
    hc2.lowpass (fs, hcHz, 0.6180339887);
    hc3.lowpass (fs, hcHz, 1.6180339887);
    const double wet = 1.0 - kiln::clampd ((vHigh - kiln::kHighCutFadeStartHz) / (kiln::kHighCutMaxHz - kiln::kHighCutFadeStartHz), 0.0, 1.0);
    const auto z1 = std::polar (1.0, -2.0 * kiln::kPi * (double) hz / fs);
    auto hc = respOnePole (hc1, z1);
    if (vSteep > 0.5f) hc *= respBiquad (hc2, z1) * respBiquad (hc3, z1);
    const auto H = respBiquad (hp, z1) * respOnePole (tilt, z1) / std::sqrt (A) * (1.0 + (hc - 1.0) * wet);
    return (float) (20.0 * std::log10 (std::abs (H) + 1e-9));
}

Point<float> ShapeDisplay::handlePos (int h) const
{
    const auto p = plot();
    if (h == lowH) return { xForHz (vLow), yForDb (responseDb (vLow)) };
    if (h == toneH) return { xForHz ((float) kiln::kTiltPivotHz), yForDb (0.0f) - vTone * p.getHeight() * 0.30f };
    if (vHigh >= 21900.0f) return { p.getRight() - 4.0f, yForDb (0.0f) };
    return { xForHz (vHigh), yForDb (responseDb (vHigh)) };
}

int ShapeDisplay::handleAt (Point<float> pos) const
{
    int best = none;
    float bestD = 14.0f * 14.0f;
    for (int h = lowH; h <= highH; ++h)
    {
        const float dd = handlePos (h).getDistanceSquaredFrom (pos);
        if (dd < bestD) { bestD = dd; best = h; }
    }
    return best;
}

juce::RangedAudioParameter* ShapeDisplay::paramFor (int h) const
{
    return h == lowH ? pLow : (h == toneH ? pTone : pHigh);
}

void ShapeDisplay::paint (Graphics& g)
{
    g.fillAll (col::teal);
    const auto p = plot();

    // grid
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const bool major = f == 100.0f || f == 1000.0f || f == 10000.0f;
        g.setColour (col::hair (major ? 0.16f : 0.07f));
        g.drawVerticalLine (juce::roundToInt (xForHz (f)), p.getY(), p.getBottom());
    }
    g.setColour (col::hair (0.24f));
    g.drawHorizontalLine (juce::roundToInt (yForDb (0.0f)), p.getX(), p.getRight());
    const auto labelY = p.getBottom() + 2.0f;
    for (auto [f, s] : { std::pair<float, const char*> { 100.0f, "100" }, { 1000.0f, "1k" }, { 10000.0f, "10k" } })
        text (g, s, Rectangle<float> (30.0f, 12.0f).withCentre ({ xForHz (f), labelY + 6.0f }), fonts->mono (9.0f), col::hair (0.45f));

    // response curve
    juce::Path curve, fill;
    constexpr int N = 160;
    for (int i = 0; i <= N; ++i)
    {
        const float x = p.getX() + p.getWidth() * (float) i / (float) N;
        const float y = yForDb (responseDb (hzForX (x)));
        if (i == 0) { curve.startNewSubPath (x, y); fill.startNewSubPath (x, p.getBottom()); }
        else curve.lineTo (x, y);
        fill.lineTo (x, y);
    }
    fill.lineTo (p.getRight(), p.getBottom());
    fill.closeSubPath();
    g.setColour (col::bone.withAlpha (0.08f));
    g.fillPath (fill);
    g.setColour (col::bone.withAlpha (0.9f));
    g.strokePath (curve, juce::PathStrokeType (1.8f));

    // handles
    const char* names[] = { "low cut", "tone", "high cut" };
    const char* stage[] = { "pre", "pre", "post" };
    for (int h = lowH; h <= highH; ++h)
    {
        const auto hp = handlePos (h);
        const bool active = h == hover || h == dragging;
        const bool off = h == highH && vHigh >= 21900.0f;
        const float rad = active ? 7.0f : 5.5f;
        // callout: label in a row along the top, hairline down to the handle
        const auto label = juce::String (names[h]) + juce::String::fromUTF8 (" \xc2\xb7 ") + stage[h];
        const float lw = juce::GlyphArrangement::getStringWidth (fonts->body (10.0f), label) + 8.0f;
        auto lbl = Rectangle<float> (lw, 12.0f).withCentre ({ hp.x, p.getY() + 6.0f });
        lbl = lbl.withX (juce::jlimit (p.getX(), p.getRight() - lw, lbl.getX()));
        if (h == toneH)  // keep the three callouts from colliding
        {
            const auto lowX = handlePos (lowH).x, highX = handlePos (highH).x;
            if (std::abs (lowX - hp.x) < lw || std::abs (highX - hp.x) < lw) lbl.setY (p.getY() + 20.0f);
        }
        g.setColour (col::hair (active ? 0.45f : 0.22f));
        g.drawVerticalLine (juce::roundToInt (hp.x), lbl.getBottom() + 1.0f, hp.y - rad - 1.0f);
        g.setColour (col::teal);
        g.fillRect (lbl);
        g.setColour (col::bone.withAlpha (active ? 0.95f : 0.66f));
        g.setFont (fonts->body (10.0f));
        g.drawText (label, lbl, juce::Justification::centred, false);

        auto box = Rectangle<float> (rad * 2.0f, rad * 2.0f).withCentre (hp);
        g.setColour (col::ink);
        if (h == toneH) g.fillRect (box); else if (! off) g.fillEllipse (box);
        g.setColour (col::honey);
        if (h == toneH) g.drawRect (box, active ? 2.2f : 1.6f);
        else g.drawEllipse (box, active ? 2.2f : 1.6f);
    }
}

void ShapeDisplay::mouseMove (const juce::MouseEvent& e)
{
    const int h = handleAt (e.position);
    if (h != hover)
    {
        hover = h;
        setMouseCursor (h != none ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
        juce::String tip;
        if (h == lowH) tip = "Drag sideways: high-pass before the circuit, so less bass gets distorted. Double-click to reset.";
        if (h == toneH) tip = "Drag up for brighter, down for darker. This tilt hits the circuit, so it changes what distorts.";
        if (h == highH) tip = "Drag sideways: low-pass after the circuit to tame fizz. All the way right is off.";
        setTooltip (tip);
        repaint();
    }
}

void ShapeDisplay::mouseExit (const juce::MouseEvent&)
{
    if (dragging == none && hover != none) { hover = none; repaint(); }
}

void ShapeDisplay::mouseDown (const juce::MouseEvent& e)
{
    dragging = handleAt (e.position);
    if (dragging == none) return;
    paramFor (dragging)->beginChangeGesture();
    dragStartTone = vTone;
    dragStartY = e.position.y;
}

void ShapeDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging == none) return;
    auto* prm = paramFor (dragging);
    if (dragging == lowH)
        prm->setValueNotifyingHost (prm->convertTo0to1 (juce::jlimit (10.0f, 1000.0f, hzForX (e.position.x))));
    else if (dragging == highH)
    {
        const float hz = e.position.x >= plot().getRight() - 2.0f ? 22000.0f : juce::jlimit (1000.0f, 22000.0f, hzForX (e.position.x));
        prm->setValueNotifyingHost (prm->convertTo0to1 (hz));
    }
    else
    {
        const float t = juce::jlimit (-1.0f, 1.0f, dragStartTone - (e.position.y - dragStartY) / (plot().getHeight() * 0.30f));
        prm->setValueNotifyingHost (prm->convertTo0to1 (t));
    }
}

void ShapeDisplay::mouseUp (const juce::MouseEvent&)
{
    if (dragging != none) paramFor (dragging)->endChangeGesture();
    dragging = none;
    repaint();
}

void ShapeDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int h = handleAt (e.position);
    if (h == none) return;
    auto* prm = paramFor (h);
    prm->beginChangeGesture();
    prm->setValueNotifyingHost (prm->getDefaultValue());
    prm->endChangeGesture();
}

// ───────────────────────────── Circuit scope ─────────────────────────────
CircuitScope::CircuitScope (KilnAudioProcessor& p) : proc (p)
{
    engine.prepare (48000.0, 512, 1);
    buf.resize (9600);
    wave.resize (400);
    setTooltip ("A sine through the circuit at the current settings. The faint line is its fundamental; "
                "the bars are the harmonics it adds (even in honey, odd in bone).");
    startTimerHz (12);
}

static bool sameParams (const kiln::Params& a, const kiln::Params& b)
{
    return a.style == b.style && std::abs (a.drive - b.drive) < 1e-4 && a.slam == b.slam && std::abs (a.tone - b.tone) < 1e-4
        && std::abs (a.lowCutHz - b.lowCutHz) < 0.05 && a.bump == b.bump && std::abs (a.highCutHz - b.highCutHz) < 0.5
        && a.steep == b.steep && std::abs (a.mix - b.mix) < 1e-4;
}

void CircuitScope::timerCallback()
{
    auto q = proc.currentParams();
    q.outputDb = 0.0;
    q.autoGain = false;
    if (hasLast && sameParams (q, last)) return;
    recompute (q);
    last = q;
    hasLast = true;
    repaint();
}

void CircuitScope::recompute (const kiln::Params& q)
{
    engine.setParams (q);
    engine.reset();
    constexpr double fs = 48000.0, f0 = 240.0;       // 200 samples per cycle: exact DFT bins
    const double amp = std::pow (10.0, -12.0 / 20.0);
    for (size_t n = 0; n < buf.size(); ++n)
        buf[n] = (float) (amp * std::sin (2.0 * kiln::kPi * f0 * (double) n / fs));
    float* ptr = buf.data();
    engine.process (&ptr, 1, (int) buf.size());

    constexpr int N = 2400, P = 200;
    const int start = (int) buf.size() - N;
    for (int k = 1; k <= 8; ++k)
    {
        double re = 0.0, im = 0.0;
        for (int n = 0; n < N; ++n)
        {
            const double th = 2.0 * kiln::kPi * k * n / P;
            re += buf[(size_t) (start + n)] * std::cos (th);
            im += buf[(size_t) (start + n)] * std::sin (th);
        }
        harm[k - 1] = (float) (2.0 / N * std::hypot (re, im));
        if (k == 1) fundPhase = (float) std::atan2 (im, re);
    }
    double sum = 0.0;
    for (int k = 2; k <= 8; ++k) sum += (double) harm[k - 1] * harm[k - 1];
    fundAmp = harm[0];
    thd = harm[0] > 1e-9f ? (float) std::sqrt (sum) / harm[0] : 0.0f;
    peak = 1e-9f;
    for (size_t i = 0; i < wave.size(); ++i)
    {
        wave[i] = buf[(size_t) (start + N - (int) wave.size()) + i];
        peak = juce::jmax (peak, std::abs (wave[i]));
    }
}

void CircuitScope::paint (Graphics& g)
{
    g.fillAll (col::moss);
    auto r = getLocalBounds().toFloat().reduced (12.0f, 10.0f);
    auto caption = r.removeFromBottom (14.0f);
    auto bars = r.removeFromRight (92.0f);
    r.removeFromRight (10.0f);

    // waveform against its own fundamental
    const float mid = r.getCentreY(), half = r.getHeight() * 0.5f * 0.86f;
    g.setColour (col::hair (0.16f));
    g.drawHorizontalLine (juce::roundToInt (mid), r.getX(), r.getRight());
    juce::Path ref, out;
    const int n = (int) wave.size();
    for (int i = 0; i < n; ++i)
    {
        const float x = r.getX() + r.getWidth() * (float) i / (float) (n - 1);
        const float fv = fundAmp * std::cos (kTwoPiF * (float) i / 200.0f - fundPhase);
        const float yRef = mid - fv / peak * half, yOut = mid - wave[(size_t) i] / peak * half;
        if (i == 0) { ref.startNewSubPath (x, yRef); out.startNewSubPath (x, yOut); }
        else { ref.lineTo (x, yRef); out.lineTo (x, yOut); }
    }
    g.setColour (col::bone.withAlpha (0.32f));
    g.strokePath (ref, juce::PathStrokeType (1.2f));
    g.setColour (col::honey);
    g.strokePath (out, juce::PathStrokeType (2.0f));

    // harmonic stack, 2nd to 7th
    auto legend = bars.removeFromTop (12.0f);
    text (g, "even", legend.removeFromLeft (legend.getWidth() * 0.5f), fonts->body (9.5f), col::honey, juce::Justification::centredLeft);
    text (g, "odd", legend, fonts->body (9.5f), col::bone.withAlpha (0.85f), juce::Justification::centredRight);
    auto nums = bars.removeFromBottom (12.0f);
    const float bw = bars.getWidth() / 6.0f;
    for (int k = 2; k <= 7; ++k)
    {
        const float db = harm[0] > 1e-9f ? 20.0f * std::log10 (harm[k - 1] / harm[0] + 1e-9f) : -90.0f;
        const float hgt = bars.getHeight() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        auto bar = Rectangle<float> (bars.getX() + bw * (float) (k - 2) + 2.0f, bars.getBottom() - hgt, bw - 4.0f, hgt);
        g.setColour (k % 2 == 0 ? col::honey : col::bone.withAlpha (0.85f));
        g.fillRect (bar);
        text (g, juce::String (k), Rectangle<float> (bw, 12.0f).withPosition (bars.getX() + bw * (float) (k - 2), nums.getY()),
              fonts->mono (9.0f), col::hair (0.55f));
    }
    g.setColour (col::hair (0.18f));
    g.drawHorizontalLine (juce::roundToInt (bars.getBottom()), bars.getX(), bars.getRight());

    text (g, "a sine, after the circuit", caption, fonts->body (10.0f), col::hair (0.6f), juce::Justification::centredLeft);
    const auto thdText = thd < 0.1f ? juce::String (thd * 100.0f, 1) : juce::String (juce::roundToInt (thd * 100.0f));
    text (g, "thd " + thdText + "%", caption, fonts->mono (10.5f),
          col::bone.withAlpha (0.9f), juce::Justification::centredRight);
}

// ───────────────────────────── Needle meter ─────────────────────────────
NeedleMeter::NeedleMeter (KilnAudioProcessor& p) : proc (p)
{
    setTooltip ("Heat: how far past its clip rail the circuit is being driven. Past 0 it saturates.");
    startTimerHz (30);
}

void NeedleMeter::timerCallback()
{
    const float target = juce::jlimit (-24.0f, 24.0f, proc.getHeatDb());
    needleDb += (target - needleDb) * 0.16f;
    repaint();
}

void NeedleMeter::paint (Graphics& g)
{
    auto face = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (col::bone);
    g.fillRect (face);
    g.setColour (col::ink);
    g.drawRect (face, 1.0f);

    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (face.toNearestInt());
    const Point<float> pivot (face.getCentreX(), face.getBottom() + face.getHeight() * 0.32f);
    const float R = face.getHeight() * 1.02f;
    auto angleFor = [] (float db) { return -0.84f + (juce::jlimit (-20.0f, 20.0f, db) + 20.0f) / 40.0f * 1.68f; };
    auto polar = [&] (float rad, float a) { return Point<float> (pivot.x + rad * std::sin (a), pivot.y - rad * std::cos (a)); };

    juce::Path scale, hot;
    scale.addCentredArc (pivot.x, pivot.y, R, R, 0.0f, angleFor (-20.0f), angleFor (0.0f), true);
    hot.addCentredArc (pivot.x, pivot.y, R, R, 0.0f, angleFor (0.0f), angleFor (20.0f), true);
    g.setColour (col::ink.withAlpha (0.7f));
    g.strokePath (scale, juce::PathStrokeType (1.0f));
    g.setColour (col::oxblood);
    g.strokePath (hot, juce::PathStrokeType (4.0f));

    for (int db = -20; db <= 20; db += 5)
    {
        const float a = angleFor ((float) db);
        const bool major = db % 10 == 0;
        g.setColour (db > 0 ? col::oxblood : col::ink.withAlpha (0.8f));
        g.drawLine ({ polar (R + 1.0f, a), polar (R + (major ? 8.0f : 5.0f), a) }, 1.0f);
        if (major)
            text (g, (db > 0 ? "+" : "") + juce::String (db), Rectangle<float> (26.0f, 11.0f).withCentre (polar (R + 16.0f, a)),
                  fonts->mono (8.5f), db > 0 ? col::oxblood : col::ink.withAlpha (0.85f));
    }
    text (g, "HEAT", Rectangle<float> (face.getWidth(), 14.0f).withPosition (face.getX(), face.getBottom() - 18.0f),
          fonts->label (9.5f, 0.2f), col::ink.withAlpha (0.8f));

    g.setColour (col::ink);
    g.drawLine ({ pivot, polar (R + 10.0f, angleFor (needleDb)) }, 1.4f);
}

// ───────────────────────────── Circuit selector ─────────────────────────────
static const char* kCircuitNames[] = { "Tape", "Desk", "Germanium", "Triode", "Pentode" };
static const char* kCircuitTraits[] = { "smooth \xc2\xb7 odd", "weight \xc2\xb7 air", "thick \xc2\xb7 dark", "even \xc2\xb7 punch", "hot \xc2\xb7 bright" };

CircuitSelector::CircuitSelector (juce::AudioProcessorValueTreeState& state)
{
    attachment = std::make_unique<juce::ParameterAttachment> (*state.getParameter (ids::style), [this] (float v)
    {
        current = juce::jlimit (0, kiln::kNumStyles - 1, juce::roundToInt (v));
        repaint();
        if (onChange) onChange (current);
    });
    attachment->sendInitialUpdate();
}

Rectangle<float> CircuitSelector::tile (int i) const
{
    const float gap = 10.0f;
    const float w = ((float) getWidth() - gap * 4.0f) / 5.0f;
    return { (float) i * (w + gap), 0.0f, w, (float) getHeight() };
}

int CircuitSelector::tileAt (Point<float> p) const
{
    for (int i = 0; i < kiln::kNumStyles; ++i)
        if (tile (i).contains (p)) return i;
    return -1;
}

void CircuitSelector::mouseDown (const juce::MouseEvent& e)
{
    const int i = tileAt (e.position);
    if (i >= 0) attachment->setValueAsCompleteGesture ((float) i);
}

void CircuitSelector::mouseMove (const juce::MouseEvent& e)
{
    const int i = tileAt (e.position);
    if (i != hover) { hover = i; setMouseCursor (i >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); repaint(); }
}

void CircuitSelector::mouseExit (const juce::MouseEvent&) { hover = -1; repaint(); }

void CircuitSelector::paint (Graphics& g)
{
    for (int i = 0; i < kiln::kNumStyles; ++i)
    {
        auto r = tile (i).reduced (0.5f);
        const bool sel = i == current, hov = i == hover;
        if (sel) { g.setColour (col::oxblood); g.fillRect (r); }
        else if (hov) { g.setColour (col::ink2); g.fillRect (r); }
        g.setColour (sel ? col::oxblood.brighter (0.35f) : (hov ? col::oxblood.brighter (0.6f) : col::hair (0.18f)));
        g.drawRect (r, 1.0f);

        text (g, "0" + juce::String (i + 1), Rectangle<float> (30.0f, 12.0f).withPosition (r.getX() + 8.0f, r.getY() + 6.0f),
              fonts->mono (9.0f), col::bone.withAlpha (sel ? 0.75f : 0.42f), juce::Justification::centredLeft);
        const float gs = r.getHeight() - 30.0f;
        auto glyph = Rectangle<float> (gs, gs).withPosition (r.getX() + 10.0f, r.getY() + 20.0f);
        drawCircuitGlyph (g, i, glyph, sel ? col::honey : col::bone.withAlpha (hov ? 0.85f : 0.6f), 1.4f);

        auto words = r.withTrimmedLeft (gs + 18.0f).withTrimmedRight (6.0f);
        auto name = words.withHeight (26.0f).withY (r.getCentreY() - 20.0f);
        g.setColour (col::bone.withAlpha (sel ? 1.0f : (hov ? 0.95f : 0.84f)));
        g.setFont (fonts->display (19.0f));
        g.drawFittedText (kCircuitNames[i], name.toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
        text (g, juce::String::fromUTF8 (kCircuitTraits[i]), words.withHeight (14.0f).withY (name.getBottom() + 1.0f), fonts->body (11.0f),
              col::bone.withAlpha (sel ? 0.8f : 0.52f), juce::Justification::centredLeft);
    }
}

// ───────────────────────────── Oversampling selector ─────────────────────────────
OversamplingSelector::OversamplingSelector (juce::AudioProcessorValueTreeState& state)
{
    attachment = std::make_unique<juce::ParameterAttachment> (*state.getParameter (ids::oversampling), [this] (float v)
    {
        current = juce::jlimit (0, 3, juce::roundToInt (v));
        repaint();
    });
    attachment->sendInitialUpdate();
    setTooltip ("Oversampling. Higher is cleaner when you drive hard; each step adds a little latency and CPU.");
}

Rectangle<float> OversamplingSelector::cell (int i) const
{
    return { 104.0f + (float) i * 34.0f, 1.0f, 30.0f, (float) getHeight() - 2.0f };
}

void OversamplingSelector::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < 4; ++i)
        if (cell (i).contains (e.position)) { attachment->setValueAsCompleteGesture ((float) i); return; }
}

void OversamplingSelector::paint (Graphics& g)
{
    text (g, "OVERSAMPLING", Rectangle<float> (100.0f, (float) getHeight()), fonts->label (9.5f, 0.16f), col::hair (0.5f),
          juce::Justification::centredLeft);
    const char* labels[] = { "1x", "2x", "4x", "8x" };
    for (int i = 0; i < 4; ++i)
    {
        auto c = cell (i);
        const bool sel = i == current;
        if (sel) { g.setColour (col::honey); g.fillRect (c); }
        g.setColour (sel ? col::honey : col::hair (0.3f));
        g.drawRect (c, 1.0f);
        text (g, labels[i], c, fonts->mono (10.5f), sel ? col::ink : col::hair (0.65f));
    }
}

// ───────────────────────────── Emblem ─────────────────────────────
void drawEmblem (Graphics& g, const BrandFonts& fonts, Point<float> centre, float radius, Colour c)
{
    g.setColour (c);
    g.drawEllipse (Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre), 1.0f);
    g.setFont (fonts.stamp (radius * 0.62f));
    g.drawText ("VR", Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre.translated (0.0f, radius * 0.06f)),
                juce::Justification::centred, false);
    const juce::String orbit = juce::String::fromUTF8 ("\xc2\xb7 VELVET RIPPLE \xc2\xb7 MMXXVI ");
    const int n = orbit.length();
    g.setFont (fonts.mono (6.5f));
    for (int i = 0; i < n; ++i)
    {
        Graphics::ScopedSaveState ss (g);
        g.addTransform (juce::AffineTransform::rotation (kTwoPiF * (float) i / (float) n, centre.x, centre.y));
        g.drawText (juce::String::charToString (orbit[i]), Rectangle<float> (8.0f, 8.0f).withCentre ({ centre.x, centre.y - radius - 6.0f }),
                    juce::Justification::centred, false);
    }
}

} // namespace vr
