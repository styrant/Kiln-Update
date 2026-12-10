// Kiln's controls as hardware: bakelite knobs with brass caps on a screen-printed scale,
// latching push buttons with jewel lamps, and a big lit SLAM button. See VRDepth.h.
#pragma once

#include "VRTheme.h"
#include "VRDepth.h"

namespace vr {

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel()
    {
        setDefaultSansSerifTypeface (fonts->sansTf);
        setColour (juce::TooltipWindow::backgroundColourId, col::bone);
        setColour (juce::TooltipWindow::textColourId, col::ink);
        setColour (juce::TooltipWindow::outlineColourId, col::ink);
        setColour (juce::PopupMenu::backgroundColourId, col::ink2);
        setColour (juce::PopupMenu::textColourId, col::bone);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, col::oxblood);
        setColour (juce::PopupMenu::highlightedTextColourId, col::bone);
    }

    juce::SharedResourcePointer<BrandFonts> fonts;
    depth::KnobCache knobs;

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float a0, float a1, juce::Slider& s) override
    {
        const bool big = s.getProperties().getWithDefault ("big", false);
        auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        const float R = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f - (big ? 4.0f : 2.0f);
        const auto c = b.getCentre();
        const float ang = a0 + pos * (a1 - a0);
        auto polar = [&] (float rad, float a) { return juce::Point<float> (c.x + rad * std::sin (a), c.y - rad * std::cos (a)); };

        // the scale, screen-printed on the panel (in ink on the big knob's honey sun)
        const int nTicks = big ? 21 : 11;
        for (int i = 0; i < nTicks; ++i)
        {
            const float ta = a0 + (a1 - a0) * (float) i / (float) (nTicks - 1);
            const bool major = big ? (i % 2 == 0) : (i % 5 == 0);
            const float r0 = R - (big ? 15.0f : 0.5f), r1 = r0 - (major ? (big ? 7.0f : 5.0f) : (big ? 4.0f : 3.0f));
            const bool passed = ta <= ang + 0.001f;
            g.setColour (big ? col::ink.withAlpha (major ? 0.85f : 0.5f)
                             : (passed ? col::honey.withAlpha (major ? 0.95f : 0.75f) : col::hair (major ? 0.55f : 0.28f)));
            g.drawLine ({ polar (r0, ta), polar (r1, ta) }, major ? 1.4f : 1.0f);
            if (big && major)
            {
                g.setColour (col::ink.withAlpha (0.85f));
                g.setFont (fonts->mono (10.0f));
                g.drawText (juce::String (i / 2), juce::Rectangle<float> (18.0f, 12.0f).withCentre (polar (R - 5.0f, ta)),
                            juce::Justification::centred, false);
            }
        }

        const float knobR = big ? R - 30.0f : R - 9.0f;
        knobs.draw (g, c, knobR, ang, big ? 1 : 0);

        // the big knob's value, in a window let into the gap at the bottom of its scale
        if (big)
            depth::readout (g, juce::Rectangle<float> (50.0f, 19.0f).withCentre ({ c.x, c.y + R - 12.0f }),
                            s.getTextFromValue (s.getValue()), fonts->mono (12.5f));
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (2.0f, 1.0f).withTrimmedBottom (1.0f);
        const bool on = b.getToggleState();
        const bool stamp = b.getProperties().getWithDefault ("stamp", false);
        if (stamp)
        {
            // SLAM: a big oxblood push button that lights from inside when it's in
            const auto face = depth::key (g, r, on ? col::claret : col::oxblood.darker (0.15f), on || down, 7.0f, 5.0f);
            if (on)
            {
                juce::ColourGradient glow (col::amber.withAlpha (0.45f), face.getCentreX(), face.getCentreY(),
                                           col::amber.withAlpha (0.0f), face.getRight(), face.getCentreY(), true);
                g.setGradientFill (glow);
                g.fillRoundedRectangle (face, 5.0f);
            }
            g.setFont (fonts->stamp (face.getHeight() * 0.42f, 0.06f));
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.drawText (b.getButtonText(), face.translated (0.0f, 1.0f), juce::Justification::centred, false);
            g.setColour (on ? col::bone : col::bone.withAlpha (over ? 0.85f : 0.65f));
            g.drawText (b.getButtonText(), face, juce::Justification::centred, false);
            return;
        }
        // latching push button with a jewel lamp
        const auto face = depth::key (g, r, depth::mat::bakelite.brighter (over ? 0.25f : 0.12f), on || down, 5.0f, 3.5f);
        const float lr = juce::jmin (4.0f, face.getHeight() * 0.22f);
        depth::lamp (g, { face.getX() + 10.0f, face.getCentreY() }, lr, col::honey, on ? 1.0f : 0.0f);
        g.setFont (fonts->mono (10.0f, 0.12f));
        g.setColour (on ? col::bone : col::hair (0.66f));
        g.drawText (b.getButtonText(), face.withTrimmedLeft (16.0f), juce::Justification::centred, false);
    }

    // Bottom-right resize grip: three hairline diagonals, honey while dragging or hovered.
    void drawCornerResizer (juce::Graphics& g, int w, int h, bool mouseOver, bool mouseDragging) override
    {
        const float s = (float) juce::jmin (w, h);
        g.setColour (mouseOver || mouseDragging ? col::honey : col::hair (0.42f));
        for (float f : { 0.30f, 0.55f, 0.80f })
            g.drawLine ((float) w - s * f, (float) h - 2.0f, (float) w - 2.0f, (float) h - s * f, 1.2f);
    }

    void drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h) override
    {
        g.fillAll (col::bone);
        g.setColour (col::ink);
        g.drawRect (0, 0, w, h, 1);
        g.setFont (fonts->body (13.0f));
        g.drawFittedText (text, juce::Rectangle<int> (w, h).reduced (8, 4), juce::Justification::centredLeft, 4);
    }

    juce::Rectangle<int> getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent) override
    {
        const auto f = fonts->body (13.0f);
        juce::GlyphArrangement ga;
        ga.addLineOfText (f, text, 0.0f, 0.0f);
        const int w = juce::jmin (320, (int) ga.getBoundingBox (0, -1, true).getWidth() + 18);
        const int lines = (int) std::ceil ((ga.getBoundingBox (0, -1, true).getWidth() + 18.0f) / 320.0f);
        const int h = 10 + 18 * juce::jmax (1, lines);
        return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 12,
                                     pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h)
            .constrainedWithin (parent);
    }
};

} // namespace vr
