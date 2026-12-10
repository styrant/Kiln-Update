#include "VRComponents.h"
#include "VRGlyphs.h"
#include <complex>

namespace vr {

using juce::Colour;
using juce::Graphics;
using juce::Point;
using juce::Rectangle;
using juce::Path;
constexpr float kPiF = juce::MathConstants<float>::pi;
constexpr float kTwoPiF = juce::MathConstants<float>::twoPi;

// ───────────────────────────── UI preferences ─────────────────────────────
UiPrefs::UiPrefs()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Kiln";
    o.filenameSuffix = "settings";
    o.folderName = "Velvet Ripple";
    o.osxLibrarySubFolder = "Application Support";
    file = std::make_unique<juce::PropertiesFile> (o);
}

bool UiPrefs::tooltipsEnabled() const { return file->getBoolValue ("tooltips", true); }

void UiPrefs::setTooltipsEnabled (bool on)
{
    file->setValue ("tooltips", on);
    file->saveIfNeeded();
}

// ───────────────────────────── Host parameter menu ─────────────────────────────
bool showParameterMenu (juce::Component& source, const juce::MouseEvent& e, juce::RangedAudioParameter* param,
                        std::function<void()> typeValue)
{
    if (! e.mods.isPopupMenu()) return false;
    if (param == nullptr) return true;

    // The host's menu: its item callbacks point into this object, so keep it until the next one.
    static std::unique_ptr<juce::HostProvidedContextMenu> hostMenu;
    if (auto* editor = source.findParentComponentOfClass<juce::AudioProcessorEditor>())
        if (auto* host = editor->getHostContext())
            if (auto menu = host->getContextMenuForParameter (param))
            {
                hostMenu = std::move (menu);
                if (typeValue) hostMenu->addPluginItem ("Type value", typeValue);
                hostMenu->showNativeMenu (editor->getLocalPoint (&source, e.position).roundToInt());
                return true;
            }

    // no host menu (standalone, or a host that doesn't offer one)
    juce::PopupMenu m;
    if (typeValue) m.addItem ("Type value", typeValue);
    m.addItem ("Reset to default", [param]
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->getDefaultValue());
        param->endChangeGesture();
    });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea ({ e.getScreenX(), e.getScreenY(), 1, 1 }));
    return true;
}

// ───────────────────────────── Knob slider ─────────────────────────────
void KnobSlider::mouseDown (const juce::MouseEvent& e)
{
    typing = false;
    if (e.mods.isPopupMenu() && onContextMenu)
    {
        typing = true;          // swallow the drag and release that follow
        onContextMenu (e);
        return;
    }
    if (e.mods.isLeftButtonDown() && (e.mods.isCtrlDown() || e.mods.isCommandDown()) && onTypeRequest)
    {
        typing = true;          // no drag, no gesture: just open the value box
        onTypeRequest();
        return;
    }
    lastPos = virtualPos = e.position;
    juce::Slider::mouseDown (e);
}

void KnobSlider::mouseDoubleClick (const juce::MouseEvent& e)
{
    // the press that started this double-click still ends normally in mouseUp (closing its gesture)
    if (onTypeRequest) onTypeRequest();
}

void KnobSlider::mouseDrag (const juce::MouseEvent& e)
{
    if (typing) return;
    // Feed the slider a virtual pointer that moves at a tenth of the speed while Shift is held.
    // Because only the pointer's movement is scaled, Shift can come and go mid-drag smoothly.
    const auto d = e.position - lastPos;
    lastPos = e.position;
    virtualPos += d * (e.mods.isShiftDown() ? 0.1f : 1.0f);
    juce::Slider::mouseDrag (e.withNewPosition (virtualPos));
}

void KnobSlider::mouseUp (const juce::MouseEvent& e)
{
    if (typing) { typing = false; return; }
    juce::Slider::mouseUp (e.withNewPosition (virtualPos));
}

void KnobSlider::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    auto fine = w;
    if (e.mods.isShiftDown()) { fine.deltaX *= 0.1f; fine.deltaY *= 0.1f; }
    juce::Slider::mouseWheelMove (e, fine);
}

// ───────────────────────────── Knob ─────────────────────────────
double parseNumber (const juce::String& text)
{
    const auto t = text.trim().toLowerCase();
    const double v = t.retainCharacters ("0123456789.-+").getDoubleValue();
    return t.containsChar ('k') ? v * 1000.0 : v;
}

double parseTone (const juce::String& text)
{
    const auto t = text.trim().toLowerCase();
    double v = t.retainCharacters ("0123456789.-+").getDoubleValue();
    if (t.contains ("dark")) v = -std::abs (v);
    if (t.contains ("%") || std::abs (v) > 1.0 || t.contains ("dark") || t.contains ("bright")) v *= 0.01;
    return v;
}

ValueEntry::ValueEntry()
{
    juce::SharedResourcePointer<BrandFonts> fonts;
    setJustification (juce::Justification::centred);
    setFont (fonts->mono (12.0f));
    setColour (juce::TextEditor::backgroundColourId, col::ink);
    setColour (juce::TextEditor::textColourId, col::bone);
    setColour (juce::TextEditor::highlightColourId, col::honey.withAlpha (0.4f));
    setColour (juce::TextEditor::outlineColourId, col::honey);
    setColour (juce::TextEditor::focusedOutlineColourId, col::honey);
    setColour (juce::CaretComponent::caretColourId, col::honey);
    setSelectAllWhenFocused (true);
    setVisible (false);
    onReturnKey = [this] { commit(); };
    onEscapeKey = [this] { cancel(); };
    onFocusLost = [this] { commit(); };
}

ValueEntry::~ValueEntry()
{
    if (listening) juce::Desktop::getInstance().removeGlobalMouseListener (&clickAway);
}

// A click anywhere that isn't the box itself ends typing and keeps what was typed.
void ValueEntry::ClickAway::mouseDown (const juce::MouseEvent& e) { owner.outsideClick (e); }

void ValueEntry::outsideClick (const juce::MouseEvent& e)
{
    if (! isVisible()) return;
    if (e.eventComponent == this || isParentOf (e.eventComponent)) return;
    // the click that opened the box (Ctrl-click) arrives here too: ignore it
    if (e.eventTime <= openedAt) return;
    commit();
}

void ValueEntry::close()
{
    if (listening) { juce::Desktop::getInstance().removeGlobalMouseListener (&clickAway); listening = false; }
    setVisible (false);
}

void ValueEntry::cancel() { close(); }

void ValueEntry::commit()
{
    if (! isVisible()) return;
    const auto text = getText();
    close();
    if (param == nullptr || ! text.containsAnyOf ("0123456789")) return;
    const auto& range = param->getNormalisableRange();
    const float v = juce::jlimit (range.start, range.end, (float) parser (text));
    param->beginChangeGesture();
    param->setValueNotifyingHost (param->convertTo0to1 (v));
    param->endChangeGesture();
}

void ValueEntry::open (juce::RangedAudioParameter* p, juce::Rectangle<int> where,
                       std::function<double (const juce::String&)> parse)
{
    if (p == nullptr) return;
    param = p;
    parser = std::move (parse);
    setText (p->getCurrentValueAsText(), false);
    setBounds (where.constrainedWithin (getParentComponent() != nullptr ? getParentComponent()->getLocalBounds() : where));
    openedAt = juce::Time::getCurrentTime();
    if (! listening) { juce::Desktop::getInstance().addGlobalMouseListener (&clickAway); listening = true; }
    setVisible (true);
    toFront (true);
    grabKeyboardFocus();
    selectAll();
}

Knob::Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& name,
            bool big, bool bipolar)
    : title (name), isBig (big)
{
    setTitle (name);            // accessibility name (and how tools find a knob)
    param = state.getParameter (paramId);
    parseText = parseNumber;
    slider.onTypeRequest = [this] { showEditor(); };
    slider.onContextMenu = [this, safe = juce::Component::SafePointer<Knob> (this)] (const juce::MouseEvent& e)
    {
        showParameterMenu (slider, e, param, [safe] { if (safe != nullptr) safe->showEditor(); });
    };
    addChildComponent (editor);
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (kPiF * 1.25f, kPiF * 2.75f, true);
    slider.setMouseDragSensitivity (big ? 340 : 220);
    slider.getProperties().set ("big", big);
    slider.getProperties().set ("bipolar", bipolar);
    addAndMakeVisible (slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);
    slider.onValueChange = [this] { repaint(); };
    // the slider's "return value" now serves Alt-click (reset); double-click types instead
    if (auto* p = state.getParameter (paramId))
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()), juce::ModifierKeys::altModifier);
}

void Knob::showEditor()
{
    auto r = getLocalBounds();
    editor.open (param, isBig ? r.withSizeKeepingCentre (96, 26) : r.removeFromBottom (22).reduced (6, 0),
                 [this] (const juce::String& t) { return parseText (t); });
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
        text (g, title, r.removeFromTop (18.0f), fonts->label (10.5f, 0.16f), col::hair (0.70f));
    if (! isBig)
        depth::readout (g, Rectangle<float> (juce::jmin (r.getWidth() - 8.0f, 72.0f), 17.0f).withCentre ({ r.getCentreX(), r.getBottom() - 9.0f }),
                        slider.getTextFromValue (slider.getValue()), fonts->mono (11.0f));
}

// ───────────────────────────── Toggle ─────────────────────────────
Toggle::Toggle (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& t,
                const juce::String& tip, bool stamp)
{
    button.setButtonText (t);
    button.setTooltip (tip);
    button.getProperties().set ("stamp", stamp);
    button.param = state.getParameter (paramId);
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
    if (! isShowing()) return;                      // minimised / hidden: draw nothing

    const float target = juce::jlimit (0.0f, 1.0f, (proc.getHeatDb() + 30.0f) / 48.0f);
    heat += (target - heat) * (target > heat ? 0.30f : 0.05f);
    const float drive = (float) driveSlider.valueToProportionOfLength (driveSlider.getValue());
    const bool slam = proc.apvts.getRawParameterValue (ids::slam)->load() > 0.5f;

    // always drifting, like the original: slowly at rest, quicker as the circuit heats up
    (void) drive; (void) slam;
    const float dt = 1.0f / 30.0f;
    time += dt;
    phase += dt * (0.08f + 0.50f * heat);
    if (phase >= 1.0f) phase -= 1.0f;
    drawnDrive = drive;
    drawnSlam = slam;
    repaint();
}

void RippleField::paint (Graphics& g)
{
    const float drive = (float) driveSlider.valueToProportionOfLength (driveSlider.getValue());
    const bool slam = proc.apvts.getRawParameterValue (ids::slam)->load() > 0.5f;
    const float d = juce::jlimit (0.0f, 1.0f, drive + (slam ? 0.3f : 0.0f));

    if (featherTop <= 0.0f && featherSides <= 0.0f) { drawRings (g, d); }
    else
    {
        // draw at the screen's pixel density, then fade every pixel by its distance to the edges
        const float sc = juce::jlimit (1.0f, 3.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        const int w = juce::jmax (1, juce::roundToInt ((float) getWidth() * sc)), h = juce::jmax (1, juce::roundToInt ((float) getHeight() * sc));
        if (! rings.isValid() || rings.getWidth() != w || rings.getHeight() != h)
            rings = juce::Image (juce::Image::ARGB, w, h, true);
        if (maskW != w || maskH != h || maskTop != featherTop || maskSides != featherSides)
        {
            maskW = w; maskH = h; maskTop = featherTop; maskSides = featherSides;
            mask.assign ((size_t) (w * h), 1.0f);
            auto ramp = [] (float dist, float len)
            {
                if (len <= 0.0f) return 1.0f;
                const float t = juce::jlimit (0.0f, 1.0f, dist / len);
                return t * t * (3.0f - 2.0f * t);
            };
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    const float px = ((float) x + 0.5f) / sc, py = ((float) y + 0.5f) / sc;
                    const float a = ramp (px, featherSides) * ramp ((float) getWidth() - px, featherSides)
                                  * ramp ((float) getHeight() - py, featherSides) * ramp (py, featherTop);
                    mask[(size_t) (y * w + x)] = a;
                }
        }
        rings.clear (rings.getBounds());
        {
            juce::Graphics ig (rings);
            ig.addTransform (juce::AffineTransform::scale (sc));
            drawRings (ig, d);
        }
        {
            juce::Image::BitmapData bd (rings, juce::Image::BitmapData::readWrite);
            for (int y = 0; y < h; ++y)
            {
                auto* row = bd.getLinePointer (y);
                const float* m = mask.data() + (size_t) (y * w);
                for (int x = 0; x < w; ++x)
                    if (m[x] < 1.0f)
                        reinterpret_cast<juce::PixelARGB*> (row + x * bd.pixelStride)->multiplyAlpha (m[x]);
            }
        }
        g.drawImage (rings, getLocalBounds().toFloat());
    }

    // the sun the drive knob sits on (never faded)
    const float sunR = knobRadius + 4.0f + 10.0f * d + 4.0f * heat;
    g.setColour (col::honey);
    g.fillEllipse (Rectangle<float> (sunR * 2.0f, sunR * 2.0f).withCentre (knobCentre));
}

void RippleField::drawRings (Graphics& g, float d)
{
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
    // [2] is the linked EQ: the controls Kiln 1.0 had, one EQ placed Pre / Split / Post
    const char* idsFor[3][kFields] = { { ids::lowCut, ids::bump, ids::tone, ids::preHighCut, ids::preSteep },
                                       { ids::postLowCut, ids::postBump, ids::postTone, ids::highCut, ids::steep },
                                       { ids::lowCut, ids::bump, ids::tone, ids::highCut, ids::steep } };
    pLink = state.getParameter (ids::eqLink);
    for (int q = 0; q < 3; ++q)
        for (int f = 0; f < kFields; ++f)
        {
            prm[q][f] = state.getParameter (idsFor[q][f]);
            v[q][f] = -1000.0f;
        }
    addChildComponent (entry);
    startTimerHz (30);
}

void ShapeDisplay::typeValue (int h)
{
    if (h < lowH || h > highH) return;
    const auto pos = handlePos (h).toInt();
    entry.open (paramFor (h), juce::Rectangle<int> (84, 22).withCentre ({ pos.x, pos.y + 22 }),
                h == toneH ? parseTone : parseNumber);
}

void ShapeDisplay::timerCallback()
{
    bool changed = false;
    if (const bool l = pLink->getValue() > 0.5f; l != linked) { linked = l; hover = none; changed = true; }
    for (int q = 0; q < 3; ++q)
        for (int f = 0; f < kFields; ++f)
        {
            const float x = prm[q][f]->convertFrom0to1 (prm[q][f]->getValue());
            if (std::abs (x - v[q][f]) > 1e-5f) { v[q][f] = x; changed = true; }
        }
    if (changed) repaint();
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

// Same filters and the same "off" fades as the engine, at 48 kHz.
float ShapeDisplay::responseDb (int q, float hz) const
{
    constexpr double fs = 48000.0;
    const float lowHz = v[q][fLow], highHz = v[q][fHigh];
    kiln::Biquad hp;
    hp.highpass (fs, std::max (1.0, (double) lowHz), v[q][fBump] > 0.5f ? kiln::kBumpQ : 0.7071);
    const double lowWet = kiln::clampd (std::log (lowHz / kiln::kLowCutMinHz) / std::log (kiln::kLowCutFullHz / kiln::kLowCutMinHz), 0.0, 1.0);
    const double A = kiln::dbToGain (2.0 * v[q][fTone] * kiln::kTiltMaxDb);
    kiln::OnePole tilt;
    tilt.highShelf (fs, kiln::kTiltPivotHz, A);
    const double hcHz = std::min ((double) highHz, 0.45 * fs);
    kiln::OnePole hc1; hc1.lowpass (fs, hcHz);
    kiln::Biquad hc2, hc3;
    hc2.lowpass (fs, hcHz, 0.6180339887);
    hc3.lowpass (fs, hcHz, 1.6180339887);
    const double wet = 1.0 - kiln::clampd ((highHz - kiln::kHighCutFadeStartHz) / (kiln::kHighCutMaxHz - kiln::kHighCutFadeStartHz), 0.0, 1.0);
    const auto z1 = std::polar (1.0, -2.0 * kiln::kPi * (double) hz / fs);
    auto hc = respOnePole (hc1, z1);
    if (v[q][fSteep] > 0.5f) hc *= respBiquad (hc2, z1) * respBiquad (hc3, z1);
    const auto lc = 1.0 + (respBiquad (hp, z1) - 1.0) * lowWet;
    const auto H = lc * respOnePole (tilt, z1) / std::sqrt (A) * (1.0 + (hc - 1.0) * wet);
    return (float) (20.0 * std::log10 (std::abs (H) + 1e-9));
}

juce::Path ShapeDisplay::curvePath (int q) const
{
    const auto p = plot();
    juce::Path curve;
    constexpr int N = 160;
    for (int i = 0; i <= N; ++i)
    {
        const float x = p.getX() + p.getWidth() * (float) i / (float) N;
        const float y = yForDb (responseDb (q, hzForX (x)));
        if (i == 0) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
    }
    return curve;
}

Point<float> ShapeDisplay::handlePos (int h) const
{
    const auto p = plot();
    const float lowHz = v[cur()][fLow], highHz = v[cur()][fHigh], tone = v[cur()][fTone];
    if (h == lowH)
    {
        if (lowHz < 10.5f) return { p.getX() + 4.0f, yForDb (0.0f) };   // off: parked at the left edge
        return { xForHz (lowHz), yForDb (responseDb (cur(), lowHz)) };
    }
    if (h == toneH) return { xForHz ((float) kiln::kTiltPivotHz), yForDb (0.0f) - tone * p.getHeight() * 0.30f };
    if (highHz >= 21900.0f) return { p.getRight() - 4.0f, yForDb (0.0f) };   // off: parked at the right edge
    return { xForHz (highHz), yForDb (responseDb (cur(), highHz)) };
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
    return prm[cur()][h == lowH ? fLow : (h == toneH ? fTone : fHigh)];
}

void ShapeDisplay::paint (Graphics& g)
{
    // a teal screen behind glass, slightly brighter in the middle like a lit panel
    const auto bounds = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (col::teal.brighter (0.18f), bounds.getCentreX(), bounds.getCentreY(),
                                             col::teal.darker (0.45f), bounds.getRight(), bounds.getBottom(), true));
    g.fillRect (bounds);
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

    // the other EQ, faint and dashed, so you can see both at once
    if (! linked)
    {
        const auto other = curvePath (1 - sel);
        juce::Path dashed;
        const float dashes[] = { 4.0f, 3.0f };
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, other, dashes, 2);
        g.setColour (col::bone.withAlpha (0.38f));
        g.fillPath (dashed);
    }

    // the EQ being edited
    const auto curve = curvePath (cur());
    juce::Path fill (curve);
    fill.lineTo (p.getRight(), p.getBottom());
    fill.lineTo (p.getX(), p.getBottom());
    fill.closeSubPath();
    g.setColour (col::bone.withAlpha (0.08f));
    g.fillPath (fill);
    g.setColour (col::bone.withAlpha (0.9f));
    g.strokePath (curve, juce::PathStrokeType (1.8f));

    // handles
    const char* names[] = { "low cut", "tone", "high cut" };
    for (int h = lowH; h <= highH; ++h)
    {
        const auto hp = handlePos (h);
        const bool active = h == hover || h == dragging;
        const bool off = (h == highH && v[cur()][fHigh] >= 21900.0f) || (h == lowH && v[cur()][fLow] < 10.5f);
        const float rad = active ? 7.0f : 5.5f;
        // callout: label in a row along the top, hairline down to the handle
        const juce::String label (names[h]);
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
        g.setColour (col::teal.darker (0.15f));
        g.fillRoundedRectangle (lbl, 2.0f);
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
    depth::glass (g, bounds, 3.0f);
}

void ShapeDisplay::mouseMove (const juce::MouseEvent& e)
{
    const int h = handleAt (e.position);
    if (h != hover)
    {
        hover = h;
        setMouseCursor (h != none ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
        const bool pre = sel == 0;
        juce::String tip;
        if (h == lowH) tip = pre ? "Drag sideways: high-pass before the circuit, so less bass gets distorted. All the way left is off."
                                 : "Drag sideways: high-pass after the circuit, trimming the low end of the result. All the way left is off.";
        if (h == toneH) tip = pre ? "Drag up for brighter, down for darker. This tilt hits the circuit, so it changes what distorts."
                                  : "Drag up for brighter, down for darker. This tilt is after the circuit, so it shapes the result.";
        if (h == highH) tip = pre ? "Drag sideways: low-pass before the circuit, so less treble gets distorted. All the way right is off."
                                  : "Drag sideways: low-pass after the circuit to tame fizz. All the way right is off.";
        if (h != none && linked) tip = "Linked: one EQ, placed by PRE / SPLIT / POST below. Drag to set it.";
        else if (h != none) tip += " The dashed line is the other EQ.";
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
    if (e.mods.isPopupMenu())
    {
        dragging = none;
        if (const int h = handleAt (e.position); h != none)
            showParameterMenu (*this, e, paramFor (h),
                               [safe = juce::Component::SafePointer<ShapeDisplay> (this), h] { if (safe != nullptr) safe->typeValue (h); });
        return;
    }
    if (e.mods.isLeftButtonDown() && (e.mods.isCtrlDown() || e.mods.isCommandDown()))
    {
        dragging = none;
        typeValue (handleAt (e.position));
        return;
    }
    if (e.mods.isAltDown())   // Alt-click: reset the handle
    {
        dragging = none;
        if (const int h = handleAt (e.position); h != none)
        {
            auto* p = paramFor (h);
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->getDefaultValue());
            p->endChangeGesture();
        }
        return;
    }
    dragging = handleAt (e.position);
    if (dragging == none) return;
    paramFor (dragging)->beginChangeGesture();
    dragStartTone = v[cur()][fTone];
    dragStartY = e.position.y;
}

void ShapeDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging == none) return;
    auto* prm_ = paramFor (dragging);
    if (dragging == lowH)
    {
        const float hz = e.position.x <= plot().getX() + 2.0f ? 10.0f : juce::jlimit (10.0f, 1000.0f, hzForX (e.position.x));
        prm_->setValueNotifyingHost (prm_->convertTo0to1 (hz));
    }
    else if (dragging == highH)
    {
        const float hz = e.position.x >= plot().getRight() - 2.0f ? 22000.0f : juce::jlimit (1000.0f, 22000.0f, hzForX (e.position.x));
        prm_->setValueNotifyingHost (prm_->convertTo0to1 (hz));
    }
    else
    {
        const float t = juce::jlimit (-1.0f, 1.0f, dragStartTone - (e.position.y - dragStartY) / (plot().getHeight() * 0.30f));
        prm_->setValueNotifyingHost (prm_->convertTo0to1 (t));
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
    if (dragging != none) paramFor (dragging)->endChangeGesture();
    dragging = none;
    typeValue (handleAt (e.position));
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
    auto sameEq = [] (const kiln::EqParams& x, const kiln::EqParams& y)
    {
        return std::abs (x.tone - y.tone) < 1e-4 && std::abs (x.lowCutHz - y.lowCutHz) < 0.05 && x.bump == y.bump
            && std::abs (x.highCutHz - y.highCutHz) < 0.5 && x.steep == y.steep;
    };
    return a.style == b.style && std::abs (a.drive - b.drive) < 1e-4 && a.slam == b.slam && sameEq (a.pre, b.pre)
        && sameEq (a.post, b.post) && std::abs (a.mix - b.mix) < 1e-4;
}

void CircuitScope::timerCallback()
{
    auto q = proc.currentParams();
    q.outputDb = 0.0;
    q.autoGain = false;
    q.delta = false;   // the scope always shows the processed sine, not the difference
    q.stereoMode = kiln::kStereoLR;
    q.focus = 0.0;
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
    const auto bounds = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (col::moss.brighter (0.2f), bounds.getCentreX(), bounds.getCentreY(),
                                             col::moss.darker (0.5f), bounds.getRight(), bounds.getBottom(), true));
    g.fillRect (bounds);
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
    g.setColour (col::honey.withAlpha (0.18f));
    g.strokePath (out, juce::PathStrokeType (6.0f));
    g.setColour (col::honey.brighter (0.15f));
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

    const auto thdText = thd < 0.1f ? juce::String (thd * 100.0f, 1) : juce::String (juce::roundToInt (thd * 100.0f));
    text (g, "thd " + thdText + "%", caption, fonts->mono (10.5f),
          col::bone.withAlpha (0.9f), juce::Justification::centredRight);
    depth::glass (g, bounds, 3.0f);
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
    auto face = getLocalBounds().toFloat();
    // aged paper face, lit from above, with the lamp behind it warming the middle
    g.setGradientFill (juce::ColourGradient (col::bone.brighter (0.05f), face.getCentreX(), face.getY() + face.getHeight() * 0.35f,
                                             col::bone.darker (0.28f).withRotatedHue (-0.01f), face.getRight(), face.getBottom(), true));
    g.fillRect (face);

    g.saveState();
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

    // needle with its shadow on the face, then the pivot cover and the glass
    const auto tip = polar (R + 10.0f, angleFor (needleDb));
    g.setColour (juce::Colours::black.withAlpha (0.18f));
    g.drawLine ({ pivot.translated (2.5f, 3.0f), tip.translated (2.5f, 3.0f) }, 1.6f);
    g.setColour (col::ink);
    g.drawLine ({ pivot, tip }, 1.4f);
    g.restoreState();
    depth::glass (g, face, 2.0f);
}

// ───────────────────────────── Circuit selector ─────────────────────────────
static const char* kCircuitNames[] = { "Tape", "Desk", "Germanium", "Triode", "Pentode" };
static const char* kCircuitDescriptions[] = {
    "a valve tape preamp. treble goes in hot and comes back out, so even hard clipping stays smooth.",
    "a british console channel. transformer weight below, air on top.",
    "an early germanium channel. thick and a little dark, it never quite squares off.",
    "one valve, even harmonics. the bias moves with the signal, so the punch survives.",
    "the hungrier valve. bright and hot, and it breaks up when you lean on it.",
};
static const char* kCircuitTraits[] = { "smooth \xc2\xb7 odd", "weight \xc2\xb7 air", "thick \xc2\xb7 dark", "even \xc2\xb7 punch", "hot \xc2\xb7 bright" };

CircuitSelector::CircuitSelector (juce::AudioProcessorValueTreeState& state)
{
    param = state.getParameter (ids::style);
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
    if (showParameterMenu (*this, e, param)) return;
    const int i = tileAt (e.position);
    if (i < 0) return;
    attachment->setValueAsCompleteGesture ((float) i);
    if (onPick) onPick (i);
}

void CircuitSelector::mouseMove (const juce::MouseEvent& e)
{
    const int i = tileAt (e.position);
    if (i != hover) { hover = i; setMouseCursor (i >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); repaint(); }
}

void CircuitSelector::mouseExit (const juce::MouseEvent&) { hover = -1; repaint(); }

juce::String CircuitSelector::getTooltip()
{
    return hover >= 0 ? juce::String (kCircuitDescriptions[hover]) : juce::String();
}

void CircuitSelector::paint (Graphics& g)
{
    for (int i = 0; i < kiln::kNumStyles; ++i)
    {
        const bool sel = i == current, hov = i == hover;
        // a row of piano-style selector keys: the chosen one is latched down, its lamp lit
        const auto r = tile (i).reduced (1.0f, 0.0f).withTrimmedBottom (2.0f);
        const auto face = depth::key (g, r, sel ? col::oxblood : depth::mat::bakelite.brighter (hov ? 0.30f : 0.16f), sel, 8.0f, 5.0f);

        text (g, "0" + juce::String (i + 1), Rectangle<float> (30.0f, 12.0f).withPosition (face.getX() + 8.0f, face.getY() + 6.0f),
              fonts->mono (9.0f), col::bone.withAlpha (sel ? 0.75f : 0.42f), juce::Justification::centredLeft);
        depth::lamp (g, { face.getRight() - 12.0f, face.getY() + 12.0f }, 3.5f, col::honey, sel ? 1.0f : 0.0f);
        const float gs = face.getHeight() - 28.0f;
        auto glyph = Rectangle<float> (gs, gs).withPosition (face.getX() + 10.0f, face.getY() + 19.0f);
        drawCircuitGlyph (g, i, glyph.translated (0.0f, 1.0f), juce::Colours::black.withAlpha (0.35f), 1.4f);
        drawCircuitGlyph (g, i, glyph, sel ? col::honey : col::bone.withAlpha (hov ? 0.85f : 0.62f), 1.4f);

        auto words = face.withTrimmedLeft (gs + 18.0f).withTrimmedRight (6.0f);
        auto name = words.withHeight (26.0f).withY (face.getCentreY() - 19.0f);
        g.setFont (fonts->display (19.0f));
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawFittedText (kCircuitNames[i], name.translated (0.0f, 1.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
        g.setColour (col::bone.withAlpha (sel ? 1.0f : (hov ? 0.95f : 0.86f)));
        g.drawFittedText (kCircuitNames[i], name.toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
        text (g, juce::String::fromUTF8 (kCircuitTraits[i]), words.withHeight (14.0f).withY (name.getBottom() + 1.0f), fonts->body (11.0f),
              col::bone.withAlpha (sel ? 0.8f : 0.52f), juce::Justification::centredLeft);
    }
}

// ───────────────────────────── Oversampling selector ─────────────────────────────
OversamplingSelector::OversamplingSelector (juce::AudioProcessorValueTreeState& state)
{
    param = state.getParameter (ids::oversampling);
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
    if (showParameterMenu (*this, e, param)) return;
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
        const bool sel = i == current;
        const auto face = depth::key (g, cell (i), sel ? col::honey.darker (0.05f) : depth::mat::bakelite.brighter (0.16f), sel, 3.5f, 2.5f);
        text (g, labels[i], face, fonts->mono (10.0f), sel ? col::ink : col::hair (0.7f));
    }
}

// ───────────────────────────── Choice row ─────────────────────────────
ChoiceRow::ChoiceRow (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& l,
                      juce::StringArray it, float labelWidth, float cellWidth)
    : label (l), items (std::move (it)), labelW (labelWidth), cellW (cellWidth)
{
    attachment = std::make_unique<juce::ParameterAttachment> (*state.getParameter (paramId), [this] (float v)
    {
        current = juce::jlimit (0, items.size() - 1, juce::roundToInt (v));
        repaint();
    });
    attachment->sendInitialUpdate();
}

Rectangle<float> ChoiceRow::cell (int i) const
{
    return { labelW + (float) i * (cellW + 4.0f), 1.0f, cellW, (float) getHeight() - 2.0f };
}

void ChoiceRow::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < items.size(); ++i)
        if (cell (i).contains (e.position)) { attachment->setValueAsCompleteGesture ((float) i); return; }
}

void ChoiceRow::paint (Graphics& g)
{
    text (g, label, Rectangle<float> (labelW, (float) getHeight()), fonts->label (9.5f, 0.16f), col::hair (0.5f),
          juce::Justification::centredLeft);
    for (int i = 0; i < items.size(); ++i)
    {
        const bool sel = i == current;
        const auto face = depth::key (g, cell (i), sel ? col::honey.darker (0.05f) : depth::mat::bakelite.brighter (0.16f), sel, 3.5f, 2.5f);
        text (g, items[i], face, fonts->mono (10.0f), sel ? col::ink : col::hair (0.7f));
    }
}

// ───────────────────────────── Unit tag ─────────────────────────────
UnitTag::UnitTag (KilnAudioProcessor& p) : proc (p)
{
    setTooltip ("This instance's unit. No two boxes are the same: CHARACTER sets how much of this one's quirks you hear. "
                "Click to swap it for another unit off the shelf.");
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    startTimerHz (6);
}

void UnitTag::timerCallback()
{
    const auto serial = proc.getSerial();
    const int style = juce::roundToInt (proc.apvts.getRawParameterValue (ids::style)->load());
    const int mains = juce::roundToInt (proc.apvts.getRawParameterValue (ids::mains)->load());
    const float ch = proc.apvts.getRawParameterValue (ids::character)->load();
    if (serial != shownSerial || style != shownStyle || mains != shownMains || std::abs (ch - shownChar) > 0.05f)
    {
        shownSerial = serial; shownStyle = style; shownMains = mains; shownChar = ch;
        repaint();
    }
}

void UnitTag::mouseDown (const juce::MouseEvent&)
{
    proc.swapUnit();
    timerCallback();
}

void UnitTag::paint (Graphics& g)
{
    const auto& f = *fonts;
    const auto all = getLocalBounds().toFloat();
    const Point<float> nail (10.0f, all.getCentreY() - 14.0f);
    auto r = all.withTrimmedLeft (30.0f).reduced (4.0f, 6.0f);

    // the card hangs a little askew from a screw in the panel, on a string
    const float tilt = hover ? -0.006f : -0.014f;
    const auto eyeC = Point<float> (r.getX() + 16.0f, r.getCentreY()).transformedBy (juce::AffineTransform::rotation (tilt, r.getCentreX(), r.getCentreY()));
    // string from the screw to the grommet (the card covers its far end)
    {
        Path str;
        str.startNewSubPath (nail);
        str.quadraticTo ({ (nail.x + eyeC.x) * 0.5f, juce::jmax (nail.y, eyeC.y) + 14.0f }, eyeC);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.strokePath (str, juce::PathStrokeType (2.2f), juce::AffineTransform::translation (1.0f, 2.0f));
        g.setColour (Colour (0xffcbb48a));
        g.strokePath (str, juce::PathStrokeType (1.4f));
        depth::screw (g, nail, 4.5f, 0.9f);
    }
    Graphics::ScopedSaveState tagState (g);
    {
        Path card;
        card.addRectangle (r);
        card.applyTransform (juce::AffineTransform::rotation (tilt, r.getCentreX(), r.getCentreY()));
        depth::shadow (g, card, 7.0f, { 2.0f, 5.0f }, 0.55f);
    }
    g.addTransform (juce::AffineTransform::rotation (tilt, r.getCentreX(), r.getCentreY()));
    // card stock: bone with a little tooth and a darker, handled edge
    g.setGradientFill (juce::ColourGradient (col::bone.brighter (0.04f), r.getX(), r.getY(), col::bone.darker (0.12f), r.getRight(), r.getBottom(), false));
    g.fillRect (r);
    g.setColour (col::ink.withAlpha (hover ? 0.55f : 0.18f));
    g.drawRect (r, 1.0f);
    const auto eye = Rectangle<float> (12.0f, 12.0f).withCentre ({ r.getX() + 16.0f, r.getCentreY() });
    g.setColour (Colour (0xffb08d4f));
    g.fillEllipse (eye.expanded (3.0f));   // brass grommet
    g.setColour (col::ink);
    g.fillEllipse (eye);
    g.setColour (col::ink.withAlpha (0.25f));
    g.drawVerticalLine ((int) (r.getX() + 32.0f), r.getY() + 8.0f, r.getBottom() - 8.0f);

    const int style = juce::jlimit (0, kiln::kNumStyles - 1, shownStyle);
    const float ch = juce::jmax (0.0f, shownChar) * 0.01f;
    const double mainsHz = shownMains == 1 ? 50.0 : 60.0;
    auto body = r.withTrimmedLeft (44.0f).reduced (8.0f, 8.0f);

    text (g, "Unit No. " + juce::String ((int) shownSerial).paddedLeft ('0', 4), body.removeFromTop (24.0f), f.display (19.0f),
          col::ink, juce::Justification::centredLeft);
    auto sub = body.removeFromTop (14.0f);
    text (g, juce::String (kiln::kStyleNames[style]) + juce::String::fromUTF8 ("  \xc2\xb7  ") + (ch <= 0.0005f ? juce::String ("pristine") : "character " + juce::String (juce::roundToInt (ch * 100.0f)) + "%"),
          sub, f.mono (9.5f, 0.06f), col::ink.withAlpha (0.6f), juce::Justification::centredLeft);
    text (g, hover ? "click to swap unit" : "", sub, f.body (10.5f), col::oxblood, juce::Justification::centredRight);
    body.removeFromTop (6.0f);

    if (ch <= 0.0005f)
    {
        text (g, "the fitted reference: no tolerances, no drift, no hiss. turn up CHARACTER to hear this unit.",
              body, f.body (11.5f), col::ink.withAlpha (0.7f), juce::Justification::topLeft);
        return;
    }

    const auto u = kiln::describeUnit (shownSerial, style, ch, kiln::kStyleTable[style]);
    auto sgn = [] (double v, int dp) { return (v >= 0 ? "+" : "") + juce::String (v, dp); };
    const juce::String cells[6][2] = {
        { "hiss", juce::String (juce::roundToInt (u.hissDbfs)) + " dBfs" },
        { "hum", juce::String ((int) mainsHz) + " Hz, " + juce::String (juce::roundToInt (u.humDbfs)) + " dBfs" },
        { "drive L/R", sgn (u.driveDeltaDb, 2) + " dB" },
        { "bias L/R", sgn (u.biasDeltaPct, 1) + "%" },
        { "sag", "up to " + juce::String (u.sagPct, 1) + "%" },
        { "crosstalk", juce::String (juce::roundToInt (u.crosstalkDb)) + " dB" },
    };
    const float colW = body.getWidth() / 3.0f, rowH = juce::jmin (16.0f, body.getHeight() / 2.0f);
    for (int i = 0; i < 6; ++i)
    {
        const int cx = i / 2, cy = i % 2;
        const auto cellR = Rectangle<float> (body.getX() + colW * (float) cx, body.getY() + rowH * (float) cy, colW - 8.0f, rowH);
        text (g, cells[i][0], cellR, f.body (11.0f), col::ink.withAlpha (0.55f), juce::Justification::centredLeft);
        text (g, cells[i][1], cellR, f.mono (10.5f), col::ink, juce::Justification::centredRight);
    }
}

// ───────────────────────────── Choice strip ─────────────────────────────
ChoiceStrip::ChoiceStrip (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, juce::StringArray labels,
                          const juce::String& tooltip, int columns)
    : names (std::move (labels))
{
    param = state.getParameter (paramId);
    cols = columns > 0 ? columns : juce::jmax (1, names.size());
    attachment = std::make_unique<juce::ParameterAttachment> (*state.getParameter (paramId), [this] (float v)
    {
        current = juce::jlimit (0, names.size() - 1, juce::roundToInt (v));
        repaint();
        if (onChange) onChange (current);
    });
    attachment->sendInitialUpdate();
    setTooltip (tooltip);
}

ChoiceStrip::ChoiceStrip (juce::StringArray labels, const juce::String& tooltip)
    : names (std::move (labels))
{
    cols = juce::jmax (1, names.size());
    setTooltip (tooltip);
}

Rectangle<float> ChoiceStrip::cell (int i) const
{
    constexpr float gap = 4.0f;
    const int rows = (juce::jmax (1, names.size()) + cols - 1) / cols;
    const float w = ((float) getWidth() - gap * (float) (cols - 1)) / (float) cols;
    const float h = ((float) getHeight() - 2.0f - gap * (float) (rows - 1)) / (float) rows;
    return { (float) (i % cols) * (w + gap), 1.0f + (float) (i / cols) * (h + gap), w, h };
}

void ChoiceStrip::mouseDown (const juce::MouseEvent& e)
{
    if (param != nullptr && showParameterMenu (*this, e, param)) return;
    for (int i = 0; i < names.size(); ++i)
        if (cell (i).contains (e.position))
        {
            if (attachment != nullptr) attachment->setValueAsCompleteGesture ((float) i);
            else { current = i; repaint(); if (onChange) onChange (i); }
            return;
        }
}

void ChoiceStrip::paint (Graphics& g)
{
    for (int i = 0; i < names.size(); ++i)
    {
        auto c = cell (i);
        const bool sel = i == current;
        if (sel) { g.setColour (col::honey); g.fillRect (c); }
        g.setColour (sel ? col::honey : col::hair (0.3f));
        g.drawRect (c, 1.0f);
        text (g, names[i], c, fonts->mono (10.0f, 0.06f), sel ? col::ink : col::hair (0.65f));
    }
}

// ───────────────────────────── Level meter ─────────────────────────────
LevelMeter::LevelMeter (KilnAudioProcessor& p, bool measuresOutput) : proc (p), output (measuresOutput)
{
    setTooltip (output ? "Output level (dBFS): left and right, or mid and side in M/S. The tick holds the peak; click to clear it."
                       : "Input level after the Input trim (dBFS): left and right, or mid and side in M/S. "
                         "The tick holds the peak; click to clear it.");
    startTimerHz (30);
}

void LevelMeter::mouseDown (const juce::MouseEvent&)
{
    for (int c = 0; c < 2; ++c) { hold[c] = -100.0f; holdFrames[c] = 0; drawnHold[c] = 1000.0f; }
    repaint();
}

void LevelMeter::timerCallback()
{
    const auto take = [this] (int c) { return output ? proc.takeOutputPeak (c) : proc.takeInputPeak (c); };
    bool changed = false;
    if (const bool nowMs = proc.apvts.getRawParameterValue (ids::stereo)->load() > 0.5f; nowMs != ms)
    {
        ms = nowMs;   // the bars now mean something else: start the peak hold afresh
        for (int c = 0; c < 2; ++c) { hold[c] = -100.0f; holdFrames[c] = 0; }
        changed = true;
    }
    if (! isShowing()) { take (0); take (1); if (changed) repaint(); return; }
    for (int c = 0; c < 2; ++c)
    {
        const float db = juce::Decibels::gainToDecibels (take (c), -100.0f);
        level[c] = db > level[c] ? db : juce::jmax (-100.0f, level[c] - 1.2f);   // ~36 dB/s fall
        if (db >= hold[c]) { hold[c] = db; holdFrames[c] = 45; }                // 1.5 s hold
        else if (holdFrames[c] > 0) --holdFrames[c];
        else hold[c] = juce::jmax (-100.0f, hold[c] - 1.2f);
        const float shown = juce::jlimit (-48.0f, 6.0f, level[c]), shownHold = juce::jlimit (-48.0f, 6.0f, hold[c]);
        if (std::abs (shown - drawn[c]) > 0.2f) { drawn[c] = shown; changed = true; }
        if (std::abs (shownHold - drawnHold[c]) > 0.2f) { drawnHold[c] = shownHold; changed = true; }
    }
    if (changed) repaint();
}

void LevelMeter::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (col::hair (0.10f));
    g.drawRect (r, 1.0f);

    constexpr float lo = -48.0f, hi = 6.0f;
    auto area = r.reduced (10.0f, 12.0f).withTrimmedBottom (12.0f);
    auto yFor = [&] (float db) { return area.getBottom() - area.getHeight() * (juce::jlimit (lo, hi, db) - lo) / (hi - lo); };

    // scale on the left
    auto scale = area.removeFromLeft (26.0f);
    for (float db : { 0.0f, -12.0f, -24.0f, -36.0f, -48.0f })
    {
        text (g, db == 0.0f ? juce::String ("0") : juce::String ((int) db), Rectangle<float> (24.0f, 10.0f).withCentre ({ scale.getCentreX(), yFor (db) }),
              fonts->mono (8.5f), col::hair (db == 0.0f ? 0.6f : 0.4f));
        g.setColour (col::hair (db == 0.0f ? 0.28f : 0.10f));
        g.drawHorizontalLine (juce::roundToInt (yFor (db)), area.getX(), area.getRight());
    }

    // two bars, honey up to 0 dBFS, oxblood above; a tick marks the held peak
    const float bw = 12.0f, gap = 8.0f;
    const float x0 = area.getCentreX() - bw - gap * 0.5f;
    const char* names[] = { ms ? "M" : "L", ms ? "S" : "R" };
    for (int c = 0; c < 2; ++c)
    {
        const float x = x0 + (float) c * (bw + gap);
        g.setColour (col::ink2);
        g.fillRect (Rectangle<float> (x, area.getY(), bw, area.getHeight()));
        const float v = drawn[c] > 100.0f ? lo : drawn[c];
        const float top = yFor (v), zero = yFor (0.0f);
        g.setColour (col::honey);
        g.fillRect (Rectangle<float>::leftTopRightBottom (x, juce::jmax (top, zero), x + bw, area.getBottom()));
        if (top < zero)
        {
            g.setColour (col::oxblood.brighter (0.3f));
            g.fillRect (Rectangle<float>::leftTopRightBottom (x, top, x + bw, zero));
        }
        const float h = drawnHold[c] > 100.0f ? lo : drawnHold[c];
        if (h > lo + 0.5f)
        {
            g.setColour (h > 0.0f ? col::oxblood.brighter (0.5f) : col::bone.withAlpha (0.85f));
            g.fillRect (Rectangle<float> (x, yFor (h) - 1.0f, bw, 2.0f));
        }
        text (g, names[c], Rectangle<float> (bw, 10.0f).withPosition (x, area.getBottom() + 3.0f), fonts->mono (8.5f), col::hair (0.5f));
    }
}

// ───────────────────────────── Gear button ─────────────────────────────
static const char* kOsNames[] = { "1x", "2x", "4x", "8x" };
static const char* kStereoNames[] = { "L/R", "M/S" };

GearButton::GearButton (juce::AudioProcessorValueTreeState& state)
{
    osAttachment = std::make_unique<juce::ParameterAttachment> (*state.getParameter (ids::oversampling), [this] (float v)
        { os = juce::jlimit (0, 3, juce::roundToInt (v)); repaint(); });
    stereoAttachment = std::make_unique<juce::ParameterAttachment> (*state.getParameter (ids::stereo), [this] (float v)
        { stereo = juce::jlimit (0, 1, juce::roundToInt (v)); repaint(); });
    osAttachment->sendInitialUpdate();
    stereoAttachment->sendInitialUpdate();
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setTooltip ("Settings: stereo mode, focus and tooltips.");
}

void GearButton::mouseUp (const juce::MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition()) && onClick) onClick();
}

void GearButton::paint (Graphics& g)
{
    const auto c = (hover || open) ? col::honey : col::hair (0.62f);
    const float h = (float) getHeight();
    const Point<float> centre (h * 0.5f, h * 0.5f);
    const float rOut = h * 0.40f, rIn = h * 0.29f, rHole = h * 0.13f;

    // eight teeth: alternate the outer and inner radius around the rim
    juce::Path gear;
    constexpr int teeth = 8;
    for (int i = 0; i < teeth * 4; ++i)
    {
        const float a = kTwoPiF * ((float) i - 0.5f) / (float) (teeth * 4);
        const float rad = (i % 4 == 0 || i % 4 == 1) ? rOut : rIn;
        const Point<float> pt (centre.x + rad * std::sin (a), centre.y - rad * std::cos (a));
        if (i == 0) gear.startNewSubPath (pt); else gear.lineTo (pt);
    }
    gear.closeSubPath();
    gear.addEllipse (Rectangle<float> (rHole * 2.0f, rHole * 2.0f).withCentre (centre));
    gear.setUsingNonZeroWinding (false);
    g.setColour (c);
    g.fillPath (gear);

    const auto summary = juce::String (kOsNames[os]) + "   " + kStereoNames[stereo];
    text (g, summary, Rectangle<float> (h + 6.0f, 0.0f, (float) getWidth() - h - 6.0f, h), fonts->mono (10.0f, 0.06f),
          (hover || open) ? col::honey : col::hair (0.5f), juce::Justification::centredLeft);
}

// ───────────────────────────── Focus bar ─────────────────────────────
FocusBar::FocusBar (juce::AudioProcessorValueTreeState& state)
{
    param = state.getParameter (ids::focus);
    focusAttachment = std::make_unique<juce::ParameterAttachment> (*state.getParameter (ids::focus), [this] (float v)
        { value = v; repaint(); });
    modeAttachment = std::make_unique<juce::ParameterAttachment> (*state.getParameter (ids::stereo), [this] (float v)
        { ms = v > 0.5f; repaint(); });
    focusAttachment->sendInitialUpdate();
    modeAttachment->sendInitialUpdate();
    addChildComponent (entry);
    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    setTooltip ("How much of each half goes through the circuit. Centred: both fully. "
                "Drag toward one end and the other half fades to clean. Double-click to type a value, Alt-click to centre.");
}

juce::Rectangle<float> FocusBar::track() const
{
    return { 16.0f, 0.0f, (float) getWidth() - 16.0f - 82.0f, (float) getHeight() };
}

float FocusBar::valueAt (float x) const
{
    const auto t = track();
    float v = juce::jlimit (-100.0f, 100.0f, ((x - t.getX()) / t.getWidth() * 2.0f - 1.0f) * 100.0f);
    if (std::abs (v) < 4.0f) v = 0.0f;   // a little detent at the centre
    return std::round (v);
}

void FocusBar::typeValue()
{
    // "even" or "0" centres it; a number from -100 (mid / left only) to 100 (side / right only)
    entry.open (param, juce::Rectangle<int> (82, getHeight()).withRightX (getWidth()), [] (const juce::String& t)
        { return t.containsIgnoreCase ("even") ? 0.0 : parseNumber (t); });
}

void FocusBar::mouseDown (const juce::MouseEvent& e)
{
    if (showParameterMenu (*this, e, param, [safe = juce::Component::SafePointer<FocusBar> (this)] { if (safe != nullptr) safe->typeValue(); }))
        return;
    if (e.mods.isLeftButtonDown() && (e.mods.isCtrlDown() || e.mods.isCommandDown())) { typeValue(); return; }
    if (e.mods.isAltDown()) { focusAttachment->setValueAsCompleteGesture (0.0f); return; }   // Alt-click: centre
    dragging = true;
    focusAttachment->beginGesture();
    focusAttachment->setValueAsPartOfGesture (valueAt (e.position.x));
}

void FocusBar::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging) focusAttachment->setValueAsPartOfGesture (valueAt (e.position.x));
}

void FocusBar::mouseUp (const juce::MouseEvent&)
{
    if (dragging) focusAttachment->endGesture();
    dragging = false;
}

void FocusBar::mouseDoubleClick (const juce::MouseEvent&)
{
    if (dragging) { focusAttachment->endGesture(); dragging = false; }
    typeValue();
}

void FocusBar::paint (Graphics& g)
{
    const auto t = track();
    const float cy = t.getCentreY();
    const char* a = ms ? "M" : "L";
    const char* b = ms ? "S" : "R";
    const auto labelCol = [&] (bool active) { return active ? col::bone.withAlpha (0.85f) : col::hair (0.4f); };
    text (g, a, Rectangle<float> (0.0f, 0.0f, 12.0f, (float) getHeight()), fonts->mono (10.0f), labelCol (value <= 0.0f));
    text (g, b, Rectangle<float> (t.getRight() + 4.0f, 0.0f, 12.0f, (float) getHeight()), fonts->mono (10.0f), labelCol (value >= 0.0f));

    g.setColour (col::hair (0.28f));
    g.drawHorizontalLine (juce::roundToInt (cy), t.getX(), t.getRight());
    for (float x : { t.getX(), t.getCentreX(), t.getRight() })
        g.drawVerticalLine (juce::roundToInt (x), cy - (x == t.getCentreX() ? 5.0f : 3.0f), cy + (x == t.getCentreX() ? 5.0f : 3.0f));

    const float px = t.getX() + (value / 100.0f + 1.0f) * 0.5f * t.getWidth();
    g.setColour (col::honey);
    g.fillRect (Rectangle<float>::leftTopRightBottom (juce::jmin (px, t.getCentreX()), cy - 1.5f, juce::jmax (px, t.getCentreX()), cy + 1.5f));
    g.fillRect (Rectangle<float> (5.0f, 14.0f).withCentre ({ px, cy }));

    // how much of each half is processed
    const int pa = juce::roundToInt (juce::jmin (100.0f, 100.0f - value)), pb = juce::roundToInt (juce::jmin (100.0f, 100.0f + value));
    const auto readout = pa == 100 && pb == 100 ? juce::String ("even")
                                                : juce::String (a) + " " + juce::String (pa) + "  " + juce::String (b) + " " + juce::String (pb);
    text (g, readout, Rectangle<float> ((float) getWidth() - 64.0f, 0.0f, 64.0f, (float) getHeight()), fonts->mono (9.5f),
          col::hair (0.6f), juce::Justification::centredRight);
}

// ───────────────────────────── Settings overlay ─────────────────────────────
SettingsOverlay::SettingsOverlay (juce::AudioProcessorValueTreeState& state)
    : stereo (state, ids::stereo, { "L/R", "M/S" },
              "L/R: left and right each through the circuit. M/S: mid (centre) and side (width) each through the circuit. "
              "FOCUS sets how much of each."),
      focus (state),
      tooltips ({ "ON", "OFF" }, "Show these hover descriptions or not. Remembered for every Kiln.")
{
    addAndMakeVisible (stereo);
    addAndMakeVisible (focus);
    addAndMakeVisible (tooltips);
    tooltips.setSelected (prefs->tooltipsEnabled() ? 0 : 1);
    tooltips.onChange = [this] (int i)
    {
        prefs->setTooltipsEnabled (i == 0);
        if (onTooltipsChanged) onTooltipsChanged (i == 0);
    };
}

void SettingsOverlay::setPanel (juce::Rectangle<int> p)
{
    panel = p;
    const int x = panel.getX() + 14;
    stereo.setBounds (x + 104, panel.getY() + 44, 2 * 40 + 4, 22);
    focus.setBounds (x + 104, panel.getY() + 74, panel.getRight() - 14 - (x + 104), 22);
    tooltips.setBounds (x + 104, panel.getY() + 104, 2 * 30 + 4, 22);
}

void SettingsOverlay::mouseDown (const juce::MouseEvent& e)
{
    if (! panel.contains (e.getPosition()) && onClose) onClose();
}

void SettingsOverlay::paint (Graphics& g)
{
    g.fillAll (col::ink.withAlpha (0.45f));                 // dim the rest of the interface
    const auto p = panel.toFloat();
    depth::raised (g, p, depth::mat::bakelite, 4.0f, 5.0f, 0.06f);
    text (g, "SETTINGS", Rectangle<float> (p.getX() + 14.0f, p.getY() + 12.0f, 160.0f, 16.0f), fonts->label (10.5f, 0.16f),
          col::hair (0.7f), juce::Justification::centredLeft);
    g.setColour (col::hair (0.14f));
    g.drawHorizontalLine (juce::roundToInt (p.getY() + 34.0f), p.getX() + 14.0f, p.getRight() - 14.0f);
    text (g, "STEREO", Rectangle<float> (p.getX() + 14.0f, p.getY() + 44.0f, 100.0f, 22.0f), fonts->label (9.5f, 0.16f),
          col::hair (0.5f), juce::Justification::centredLeft);
    text (g, "FOCUS", Rectangle<float> (p.getX() + 14.0f, p.getY() + 74.0f, 100.0f, 22.0f), fonts->label (9.5f, 0.16f),
          col::hair (0.5f), juce::Justification::centredLeft);
    text (g, "TOOLTIPS", Rectangle<float> (p.getX() + 14.0f, p.getY() + 104.0f, 100.0f, 22.0f), fonts->label (9.5f, 0.16f),
          col::hair (0.5f), juce::Justification::centredLeft);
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
