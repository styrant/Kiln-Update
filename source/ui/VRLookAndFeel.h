// Analog controls in the Velvet Ripple language: flat ink knobs on a printed scale,
// square hairline switches, a Boldonse stamp for SLAM. No gradients, no glow.
#pragma once

#include "VRTheme.h"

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

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float a0, float a1, juce::Slider& s) override
    {
        const bool big = s.getProperties().getWithDefault ("big", false);
        const bool bipolar = s.getProperties().getWithDefault ("bipolar", false);
        auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        const float R = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f - (big ? 4.0f : 2.0f);
        const auto c = b.getCentre();
        const float ang = a0 + pos * (a1 - a0);
        auto polar = [&] (float rad, float a) { return juce::Point<float> (c.x + rad * std::sin (a), c.y - rad * std::cos (a)); };

        // printed scale: ticks (and numerals on the big knob)
        const int nTicks = big ? 21 : 11;
        for (int i = 0; i < nTicks; ++i)
        {
            const float ta = a0 + (a1 - a0) * (float) i / (float) (nTicks - 1);
            const bool major = big ? (i % 2 == 0) : (i % 5 == 0);
            const float r0 = R - (big ? 15.0f : 1.0f), r1 = r0 - (major ? (big ? 7.0f : 5.0f) : (big ? 4.0f : 3.0f));
            // the big knob is printed in ink on the honey sun; small knobs in bone on the faceplate
            g.setColour (big ? col::ink.withAlpha (major ? 0.85f : 0.5f) : col::hair (major ? 0.55f : 0.28f));
            g.drawLine ({ polar (r0, ta), polar (r1, ta) }, major ? 1.3f : 1.0f);
            if (big && major)
            {
                g.setColour (col::ink.withAlpha (0.85f));
                g.setFont (fonts->mono (10.0f));
                const auto p = polar (R - 5.0f, ta);
                g.drawText (juce::String (i / 2), juce::Rectangle<float> (18.0f, 12.0f).withCentre (p), juce::Justification::centred, false);
            }
        }

        // value arc on the scale ring
        const float arcR = R - (big ? 26.0f : 8.0f);
        const float from = bipolar ? (a0 + a1) * 0.5f : a0;
        {
            juce::Path track;
            track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, a1, true);
            g.setColour (big ? col::ink.withAlpha (0.22f) : col::hair (0.12f));
            g.strokePath (track, juce::PathStrokeType (big ? 3.0f : 2.0f));
        }
        if (std::abs (ang - from) > 0.005f)
        {
            juce::Path arc;
            arc.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, juce::jmin (from, ang), juce::jmax (from, ang), true);
            g.setColour (big ? col::oxblood : col::honey);
            g.strokePath (arc, juce::PathStrokeType (big ? 3.5f : 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        }

        // knob body: flat ink disc with a knurled edge
        const float bodyR = arcR - (big ? 10.0f : 6.0f);
        auto body = juce::Rectangle<float> (bodyR * 2, bodyR * 2).withCentre (c);
        g.setColour (col::ink);
        g.fillEllipse (body.expanded (big ? 3.0f : 2.0f));
        g.setColour (col::ink3);
        g.fillEllipse (body);
        g.setColour (col::ink);
        const int knurls = big ? 60 : 32;
        for (int i = 0; i < knurls; ++i)
        {
            const float ka = juce::MathConstants<float>::twoPi * (float) i / (float) knurls;
            g.drawLine ({ polar (bodyR - 0.5f, ka), polar (bodyR - (big ? 6.0f : 3.5f), ka) }, 1.0f);
        }
        if (big)
        {
            auto cap = body.reduced (bodyR * 0.24f);
            g.setColour (col::ink2);
            g.fillEllipse (cap);
            g.setColour (col::hair (0.14f));
            g.drawEllipse (cap, 1.0f);
            g.setColour (col::bone.withAlpha (0.92f));
            g.setFont (fonts->mono (13.0f));
            g.drawText (s.getTextFromValue (s.getValue()), juce::Rectangle<float> (bodyR * 0.62f, 16.0f).withCentre (c),
                        juce::Justification::centred, false);
        }
        g.setColour (col::hair (0.20f));
        g.drawEllipse (body, 1.0f);

        // pointer
        g.setColour (col::bone);
        g.drawLine ({ polar (bodyR * (big ? 0.30f : 0.22f), ang), polar (bodyR * 0.92f, ang) }, big ? 2.6f : 2.0f);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        const bool stamp = b.getProperties().getWithDefault ("stamp", false);
        if (stamp)
        {
            // a printed stamp: double hairline frame, Boldonse word
            g.setColour (on ? col::oxblood : col::ink);
            g.fillRect (r);
            g.setColour (on ? col::bone.withAlpha (0.9f) : (over ? col::oxblood.brighter (0.4f) : col::hair (0.4f)));
            g.drawRect (r, 1.0f);
            g.drawRect (r.reduced (3.0f), 1.0f);
            g.setColour (on ? col::bone : col::hair (down ? 0.8f : 0.6f));
            g.setFont (fonts->stamp (r.getHeight() * 0.42f, 0.06f));
            g.drawText (b.getButtonText(), r, juce::Justification::centred, false);
            return;
        }
        if (on) { g.setColour (col::honey); g.fillRect (r); }
        g.setColour (on ? col::honey : (over ? col::oxblood.brighter (0.5f) : col::hair (0.30f)));
        g.drawRect (r, 1.0f);
        g.setColour (on ? col::ink : col::hair (down ? 0.85f : 0.62f));
        g.setFont (fonts->mono (10.5f, 0.10f));
        g.drawText (b.getButtonText(), r, juce::Justification::centred, false);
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
