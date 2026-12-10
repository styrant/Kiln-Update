// Hairline line drawings of the five circuits, so each style reads at a glance.
// Stroke only, square caps, one colour: the design system's affordance rule.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace vr {

inline void strokeP (juce::Graphics& g, const juce::Path& p, float w)
{
    g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::mitered, juce::PathStrokeType::square));
}

inline void dashedV (juce::Path& p, float x, float y0, float y1, float dash, float gap)
{
    for (float y = y0; y < y1; y += dash + gap)
    {
        p.startNewSubPath (x, y);
        p.lineTo (x, juce::jmin (y + dash, y1));
    }
}

// Reel-to-reel: two reels, the tape running over a head.
inline void glyphTape (juce::Graphics& g, juce::Rectangle<float> r, float w)
{
    const float s = juce::jmin (r.getWidth(), r.getHeight());
    const auto o = r.getCentre() - juce::Point<float> (s * 0.5f, s * 0.5f);
    const float R = s * 0.21f;
    const juce::Point<float> cl (o.x + s * 0.27f, o.y + s * 0.36f), cr (o.x + s * 0.73f, o.y + s * 0.36f);
    juce::Path p;
    for (auto c : { cl, cr })
    {
        p.addEllipse (c.x - R, c.y - R, 2 * R, 2 * R);
        p.addEllipse (c.x - R * 0.22f, c.y - R * 0.22f, R * 0.44f, R * 0.44f);
        for (int k = 0; k < 3; ++k)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) k / 3.0f + 0.3f;
            p.startNewSubPath (c.x + R * 0.22f * std::sin (a), c.y - R * 0.22f * std::cos (a));
            p.lineTo (c.x + R * 0.78f * std::sin (a), c.y - R * 0.78f * std::cos (a));
        }
    }
    const float hy = o.y + s * 0.80f, hw = s * 0.15f;
    p.addRectangle (r.getCentreX() - hw * 0.5f, hy, hw, s * 0.07f);
    p.startNewSubPath (cl.x, cl.y + R);
    p.lineTo (r.getCentreX() - hw * 0.5f, hy);
    p.lineTo (r.getCentreX() + hw * 0.5f, hy);
    p.lineTo (cr.x, cr.y + R);
    strokeP (g, p, w);
}

// Console channel strip: two pots and a fader.
inline void glyphDesk (juce::Graphics& g, juce::Rectangle<float> r, float w)
{
    const float s = juce::jmin (r.getWidth(), r.getHeight());
    const float sw = s * 0.36f, sh = s * 0.88f;
    const auto strip = juce::Rectangle<float> (sw, sh).withCentre (r.getCentre());
    juce::Path p;
    p.addRectangle (strip);
    const float kr = s * 0.065f;
    for (int k = 0; k < 2; ++k)
    {
        const juce::Point<float> c (strip.getCentreX(), strip.getY() + s * (0.13f + 0.16f * (float) k));
        p.addEllipse (c.x - kr, c.y - kr, 2 * kr, 2 * kr);
        const float a = k == 0 ? -0.8f : 0.6f;
        p.startNewSubPath (c);
        p.lineTo (c.x + kr * std::sin (a), c.y - kr * std::cos (a));
    }
    const float slotTop = strip.getY() + s * 0.44f, slotBot = strip.getBottom() - s * 0.07f;
    p.startNewSubPath (strip.getCentreX(), slotTop);
    p.lineTo (strip.getCentreX(), slotBot);
    for (int t = 0; t < 5; ++t)
    {
        const float ty = slotTop + (slotBot - slotTop) * (float) t / 4.0f;
        p.startNewSubPath (strip.getCentreX() + s * 0.07f, ty);
        p.lineTo (strip.getCentreX() + s * 0.11f, ty);
    }
    const float fy = slotTop + (slotBot - slotTop) * 0.38f;
    p.addRectangle (strip.getCentreX() - s * 0.10f, fy - s * 0.035f, s * 0.20f, s * 0.07f);
    strokeP (g, p, w);
}

// Metal-can transistor, side view: can, flange with its tab, three legs.
inline void glyphGerm (juce::Graphics& g, juce::Rectangle<float> r, float w)
{
    const float s = juce::jmin (r.getWidth(), r.getHeight());
    const float cx = r.getCentreX(), top = r.getCentreY() - s * 0.40f;
    juce::Path p;
    const float cw = s * 0.36f, ch = s * 0.34f;
    p.addRectangle (cx - cw * 0.5f, top, cw, ch);
    p.startNewSubPath (cx - cw * 0.5f, top + ch * 0.28f);
    p.lineTo (cx + cw * 0.5f, top + ch * 0.28f);
    const float fy = top + ch, fw = s * 0.48f, fh = s * 0.06f;
    p.addRectangle (cx - fw * 0.5f, fy, fw, fh);
    p.addRectangle (cx + fw * 0.5f, fy, s * 0.06f, fh);
    const float ly = fy + fh;
    const float legs[3][2] = { { -0.12f, 0.32f }, { 0.0f, 0.38f }, { 0.12f, 0.32f } };
    for (auto& l : legs)
    {
        p.startNewSubPath (cx + s * l[0], ly);
        p.lineTo (cx + s * l[0], ly + s * l[1] * 0.85f);
    }
    strokeP (g, p, w);
}

// Valve: glass envelope, base and pins; plate, cathode and `grids` grid pairs.
inline void glyphValve (juce::Graphics& g, juce::Rectangle<float> r, float w, int grids)
{
    const float s = juce::jmin (r.getWidth(), r.getHeight());
    const float cx = r.getCentreX();
    const float ew = s * 0.46f, top = r.getCentreY() - s * 0.44f, glassBot = r.getCentreY() + s * 0.26f;
    juce::Path p;
    p.startNewSubPath (cx - ew * 0.5f, glassBot);
    p.lineTo (cx - ew * 0.5f, top + ew * 0.5f);
    p.addCentredArc (cx, top + ew * 0.5f, ew * 0.5f, ew * 0.5f, 0.0f,
                     -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, false);
    p.lineTo (cx + ew * 0.5f, glassBot);
    const float bw = ew * 1.12f, bh = s * 0.09f;
    p.addRectangle (cx - bw * 0.5f, glassBot, bw, bh);
    for (int k = -1; k <= 1; ++k)
    {
        p.startNewSubPath (cx + (float) k * ew * 0.28f, glassBot + bh);
        p.lineTo (cx + (float) k * ew * 0.28f, glassBot + bh + s * 0.08f);
    }
    const float y0 = top + ew * 0.38f, y1 = glassBot - s * 0.06f;
    // plate
    for (float sx : { -1.0f, 1.0f })
    {
        p.startNewSubPath (cx + sx * ew * 0.34f, y0);
        p.lineTo (cx + sx * ew * 0.34f, y1);
    }
    // cathode
    p.startNewSubPath (cx, y0 + s * 0.03f);
    p.lineTo (cx, y1);
    // grids
    for (int k = 0; k < grids; ++k)
    {
        const float gx = ew * (0.10f + 0.20f * (float) (k + 1) / (float) (grids + 1));
        for (float sx : { -1.0f, 1.0f })
            dashedV (p, cx + sx * gx, y0 + s * 0.02f, y1, s * 0.035f, s * 0.03f);
    }
    strokeP (g, p, w);
}

inline void drawCircuitGlyph (juce::Graphics& g, int style, juce::Rectangle<float> r, juce::Colour c, float w = 1.4f)
{
    g.setColour (c);
    switch (style)
    {
        case 0: glyphTape (g, r, w); break;
        case 1: glyphDesk (g, r, w); break;
        case 2: glyphGerm (g, r, w); break;
        case 3: glyphValve (g, r, w, 1); break;
        default: glyphValve (g, r, w, 3); break;
    }
}

} // namespace vr
