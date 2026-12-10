// Kiln as a piece of hardware: light, shadow and materials, drawn procedurally so it is
// sharp at any scale and needs no image files. One light, from the upper left.
// Palette stays Velvet Ripple: ink powder-coat, bone legends, oxblood and honey, brass.
#pragma once

#include "VRTheme.h"
#include <map>

namespace vr {
namespace depth {

using juce::Colour;
using juce::ColourGradient;
using juce::Graphics;
using juce::Path;
using juce::Point;
using juce::Rectangle;

constexpr float kPi = juce::MathConstants<float>::pi;
constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
constexpr float kLight = -0.7853982f;          // light direction, radians clockwise from straight up (upper left)

namespace mat {
inline const Colour powder { 0xff1b1714 };      // the faceplate: warm black powder-coat
inline const Colour bakelite { 0xff231e1b };    // small knobs and button caps
inline const Colour brass { 0xffc9a25e };       // knob caps, screws
inline const Colour brassDark { 0xff6e5428 };
inline const Colour steel { 0xffb8b2a8 };
inline const Colour enamel { 0xffefe7d6 };      // the bone nameplate
}

// how lit a surface facing direction `a` is (0 = turned away, 1 = facing the light)
inline float lit (float a) { return 0.5f + 0.5f * std::cos (a - kLight); }

inline Point<float> polar (Point<float> c, float r, float a) { return { c.x + r * std::sin (a), c.y - r * std::cos (a) }; }

inline void shadow (Graphics& g, const Path& p, float radius, Point<float> offset, float alpha)
{
    juce::DropShadow (juce::Colours::black.withAlpha (alpha), juce::jmax (1, juce::roundToInt (radius)), offset.roundToInt()).drawForPath (g, p);
}

// A hole cut into the panel: the shadow falls in from the top, the bottom lip catches the light.
inline void recess (Graphics& g, Rectangle<float> r, Colour floor, float corner = 3.0f, float depth = 7.0f)
{
    Path hole;
    hole.addRoundedRectangle (r, corner);
    g.setColour (floor);
    g.fillPath (hole);
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (hole);
        Path frame;
        frame.addRectangle (r.expanded (depth * 4.0f));
        frame.addRoundedRectangle (r, corner);
        frame.setUsingNonZeroWinding (false);
        shadow (g, frame, depth, { 0.0f, depth * 0.45f }, 0.9f);
    }
    // the cut edges
    Path top, bottom;
    top.addRoundedRectangle (r.expanded (1.0f), corner + 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawRoundedRectangle (r.expanded (0.5f), corner + 0.5f, 1.0f);
    g.setColour (col::bone.withAlpha (0.09f));
    g.drawLine (r.getX() + corner, r.getBottom() + 1.5f, r.getRight() - corner, r.getBottom() + 1.5f, 1.0f);
}

// Something proud of the panel: a soft contact shadow, a lit top edge and a dark bottom edge.
inline void raised (Graphics& g, Rectangle<float> r, Colour face, float corner = 3.0f, float lift = 4.0f, float sheen = 0.12f)
{
    Path p;
    p.addRoundedRectangle (r, corner);
    shadow (g, p, lift * 2.4f, { 0.0f, lift * 0.9f }, 0.70f);
    g.setGradientFill (ColourGradient (face.brighter (sheen), r.getX(), r.getY(), face.darker (sheen * 2.2f), r.getX(), r.getBottom(), false));
    g.fillPath (p);
    g.setColour (juce::Colours::white.withAlpha (0.10f + sheen * 0.6f));
    g.drawLine (r.getX() + corner, r.getY() + 0.75f, r.getRight() - corner, r.getY() + 0.75f, 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
}

// Spun metal: two highlight lobes across the disc plus fine concentric turning marks.
inline void spunMetal (Graphics& g, Point<float> c, float r, Colour base, int wedges = 72)
{
    for (int i = 0; i < wedges; ++i)
    {
        const float a0 = kTwoPi * (float) i / (float) wedges, a1 = kTwoPi * (float) (i + 1) / (float) wedges;
        const float am = 0.5f * (a0 + a1);
        const float k = 0.55f * std::pow (std::abs (std::cos (am - kLight)), 6.0f) + 0.20f * std::cos (am - kLight);
        Path w;
        w.startNewSubPath (c);
        w.lineTo (polar (c, r + 0.5f, a0));
        w.lineTo (polar (c, r + 0.5f, a1));
        w.closeSubPath();
        g.setColour (k >= 0 ? base.brighter (k) : base.darker (-k));
        g.fillPath (w);
    }
    juce::Random rnd (17);
    for (float rr = r * 0.12f; rr < r; rr += 1.3f)
    {
        g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.025f + 0.03f * rnd.nextFloat()));
        g.drawEllipse (Rectangle<float> (rr * 2.0f, rr * 2.0f).withCentre (c), 0.7f);
    }
}

// A slotted (Phillips) screw head, sunk into the panel.
inline void screw (Graphics& g, Point<float> c, float r, float slotAngle = 0.4f)
{
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillEllipse (Rectangle<float> ((r + 1.6f) * 2.0f, (r + 1.6f) * 2.0f).withCentre (c.translated (0.0f, 0.6f)));
    const auto head = Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c);
    g.setGradientFill (ColourGradient (mat::steel.brighter (0.25f), head.getX(), head.getY(), mat::steel.darker (0.9f), head.getRight(), head.getBottom(), true));
    g.setGradientFill (ColourGradient (mat::steel.brighter (0.3f), c.x - r * 0.5f, c.y - r * 0.6f, mat::steel.darker (1.1f), c.x + r, c.y + r, true));
    g.fillEllipse (head);
    for (int k = 0; k < 2; ++k)
    {
        const float a = slotAngle + (float) k * kPi * 0.5f;
        const auto p0 = polar (c, r * 0.72f, a), p1 = polar (c, r * 0.72f, a + kPi);
        g.setColour (juce::Colours::black.withAlpha (0.75f));
        g.drawLine ({ p0, p1 }, juce::jmax (1.0f, r * 0.28f));
        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.drawLine ({ p0.translated (0.0f, r * 0.16f), p1.translated (0.0f, r * 0.16f) }, 0.6f);
    }
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawEllipse (head, 0.8f);
}

// The faceplate: warm powder-coat with speckle, lit from above, darkening toward the edges.
inline juce::Image faceplate (int w, int h, int scale = 2)
{
    juce::Image img (juce::Image::RGB, juce::jmax (1, w * scale), juce::jmax (1, h * scale), true);
    Graphics g (img);
    g.addTransform (juce::AffineTransform::scale ((float) scale));
    const auto r = Rectangle<float> ((float) w, (float) h);
    g.setColour (mat::powder);
    g.fillRect (r);
    ColourGradient light (juce::Colours::white.withAlpha (0.055f), r.getCentreX() - r.getWidth() * 0.18f, r.getY() - r.getHeight() * 0.1f,
                          juce::Colours::black.withAlpha (0.40f), r.getRight(), r.getBottom() + r.getHeight() * 0.2f, true);
    g.setGradientFill (light);
    g.fillRect (r);
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::readWrite);
    juce::Random rng (29);
    for (int y = 0; y < img.getHeight(); ++y)
        for (int x = 0; x < img.getWidth(); ++x)
        {
            const float n = rng.nextFloat();
            if (n < 0.35f)
            {
                auto c = bd.getPixelColour (x, y);
                const float k = (rng.nextFloat() - 0.5f) * 0.16f;
                bd.setPixelColour (x, y, k > 0 ? c.brighter (k) : c.darker (-k * 1.5f));
            }
        }
    return img;
}

// A rotary knob seen from above: contact shadow, flange, knurled side, top face, brass cap, pointer.
// style 0: black bakelite with a brass cap (small). style 1: the big drive knob (oxblood skirt, large cap).
// Everything except the pointer: it looks the same at any angle (the light doesn't turn
// with the knob), so it can be drawn once and cached.
inline void knobBody (Graphics& g, Point<float> c, float R, int style = 0)
{
    const bool big = style == 1;
    // contact shadow on the panel
    {
        Path disc;
        disc.addEllipse (Rectangle<float> (R * 2.0f, R * 2.0f).withCentre (c));
        shadow (g, disc, R * (big ? 0.30f : 0.42f), { R * 0.10f, R * (big ? 0.16f : 0.22f) }, big ? 0.85f : 0.8f);
    }
    const Colour skirt = big ? col::oxblood : mat::bakelite;
    // flange
    {
        const auto fr = Rectangle<float> (R * 2.0f, R * 2.0f).withCentre (c);
        g.setGradientFill (ColourGradient (skirt.brighter (0.35f), c.x - R * 0.6f, c.y - R * 0.7f, skirt.darker (0.9f), c.x + R * 0.7f, c.y + R * 0.8f, false));
        g.fillEllipse (fr);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawEllipse (fr.reduced (0.4f), 0.8f);
    }
    // knurled side
    const float Rs = R * (big ? 0.86f : 0.84f);
    const float Rt = R * (big ? 0.70f : 0.66f);
    {
        g.setColour (skirt.darker (0.5f));
        g.fillEllipse (Rectangle<float> (Rs * 2.0f, Rs * 2.0f).withCentre (c));
        const int n = big ? 84 : 44;
        for (int i = 0; i < n; ++i)
        {
            const float a = kTwoPi * ((float) i + 0.5f) / (float) n;
            const float l = lit (a);
            const auto p0 = polar (c, Rt + 0.5f, a), p1 = polar (c, Rs - 0.6f, a);
            g.setColour (skirt.brighter (0.15f + 0.9f * l).withAlpha (0.85f));
            g.drawLine ({ p0, p1 }, big ? 1.6f : 1.2f);
            const float a2 = a + kTwoPi / (float) n * 0.5f;
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.drawLine ({ polar (c, Rt + 0.5f, a2), polar (c, Rs - 0.6f, a2) }, 0.8f);
        }
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawEllipse (Rectangle<float> (Rs * 2.0f, Rs * 2.0f).withCentre (c), 0.8f);
    }
    // top face, very slightly domed
    {
        const auto tr = Rectangle<float> (Rt * 2.0f, Rt * 2.0f).withCentre (c);
        g.setGradientFill (ColourGradient (skirt.brighter (big ? 0.45f : 0.55f), c.x - Rt * 0.5f, c.y - Rt * 0.6f,
                                          skirt.darker (0.4f), c.x + Rt * 0.6f, c.y + Rt * 0.8f, true));
        g.fillEllipse (tr);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawEllipse (tr.reduced (0.6f), 1.0f);
    }
    // brass cap
    const float Rc = R * (big ? 0.50f : 0.38f);
    {
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillEllipse (Rectangle<float> ((Rc + 1.4f) * 2.0f, (Rc + 1.4f) * 2.0f).withCentre (c.translated (0.0f, 0.8f)));
        spunMetal (g, c, Rc, mat::brass.darker (0.15f), big ? 96 : 60);
        g.setColour (mat::brassDark.withAlpha (0.8f));
        g.drawEllipse (Rectangle<float> (Rc * 2.0f, Rc * 2.0f).withCentre (c), 0.8f);
    }
}

inline void knobPointer (Graphics& g, Point<float> c, float R, float angle, int style = 0)
{
    const bool big = style == 1;
    const float Rs = R * (big ? 0.86f : 0.84f);
    const float Rc = R * (big ? 0.50f : 0.38f);
    // pointer: engraved into the top face and filled with bone (honey on the big knob)
    {
        const Colour inlay = big ? col::honey : col::bone;
        const auto a = polar (c, Rc + (big ? 3.0f : 1.5f), angle), b = polar (c, Rs - (big ? 2.0f : 1.5f), angle);
        g.setColour (juce::Colours::black.withAlpha (0.65f));
        g.drawLine ({ a.translated (0.0f, 0.8f), b.translated (0.0f, 0.8f) }, big ? 4.2f : 3.0f);
        g.setColour (inlay);
        g.drawLine ({ a, b }, big ? 3.0f : 2.0f);
        // a dot on the cap too, so the angle reads at a glance
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (Rectangle<float> (big ? 5.0f : 3.4f, big ? 5.0f : 3.4f).withCentre (polar (c, Rc * 0.62f, angle)));
    }
}

inline void knob (Graphics& g, Point<float> c, float R, float angle, int style = 0)
{
    knobBody (g, c, R, style);
    knobPointer (g, c, R, angle, style);
}

// Knob bodies rendered once per size, style and screen scale.
class KnobCache
{
public:
    void draw (Graphics& g, Point<float> c, float R, float angle, int style)
    {
        const float sc = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        const float m = R * 0.75f;
        const juce::int64 k = (juce::int64) juce::roundToInt (R * 8.0f) | ((juce::int64) style << 24) | ((juce::int64) juce::roundToInt (sc * 8.0f) << 32);
        auto it = cache.find (k);
        if (it == cache.end())
        {
            const int px = juce::jmax (1, juce::roundToInt ((R + m) * 2.0f * sc));
            juce::Image img (juce::Image::ARGB, px, px, true);
            Graphics ig (img);
            ig.addTransform (juce::AffineTransform::scale (sc));
            knobBody (ig, { R + m, R + m }, R, style);
            it = cache.emplace (k, img).first;
        }
        g.setOpacity (1.0f);   // drawImage multiplies by the current colour's alpha
        g.drawImage (it->second, Rectangle<float> ((R + m) * 2.0f, (R + m) * 2.0f).withCentre (c));
        knobPointer (g, c, R, angle, style);
    }

private:
    std::map<juce::int64, juce::Image> cache;
};

// A jewel pilot lamp: chrome bezel, faceted lens; lit, it glows.
inline void lamp (Graphics& g, Point<float> c, float r, Colour colour, float on)
{
    on = juce::jlimit (0.0f, 1.0f, on);
    if (on > 0.01f)
    {
        ColourGradient bloom (colour.withAlpha (0.45f * on), c.x, c.y, colour.withAlpha (0.0f), c.x + r * 3.2f, c.y, true);
        g.setGradientFill (bloom);
        g.fillEllipse (Rectangle<float> (r * 6.4f, r * 6.4f).withCentre (c));
    }
    const auto bez = Rectangle<float> ((r + 1.8f) * 2.0f, (r + 1.8f) * 2.0f).withCentre (c);
    g.setGradientFill (ColourGradient (mat::steel.brighter (0.4f), bez.getX(), bez.getY(), mat::steel.darker (1.4f), bez.getRight(), bez.getBottom(), false));
    g.fillEllipse (bez);
    const auto lens = Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c);
    const Colour off = colour.darker (2.2f).withMultipliedSaturation (0.7f);
    const Colour core = off.interpolatedWith (colour.brighter (0.7f), on);
    const Colour rim = off.darker (0.6f).interpolatedWith (colour.darker (0.2f), on);
    g.setGradientFill (ColourGradient (core, c.x - r * 0.2f, c.y - r * 0.25f, rim, c.x + r, c.y + r, true));
    g.fillEllipse (lens);
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.fillEllipse (Rectangle<float> (r * 0.55f, r * 0.42f).withCentre ({ c.x - r * 0.32f, c.y - r * 0.38f }));
}

// Glass over a screen: inner shadow from the bezel and a soft diagonal glare.
inline void glass (Graphics& g, Rectangle<float> r, float corner = 4.0f)
{
    Path hole;
    hole.addRoundedRectangle (r, corner);
    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (hole);
    Path frame;
    frame.addRectangle (r.expanded (40.0f));
    frame.addRoundedRectangle (r, corner);
    frame.setUsingNonZeroWinding (false);
    shadow (g, frame, 9.0f, { 0.0f, 3.0f }, 0.85f);
    Path glare;
    glare.startNewSubPath (r.getX(), r.getY());
    glare.lineTo (r.getX() + r.getWidth() * 0.62f, r.getY());
    glare.lineTo (r.getX() + r.getWidth() * 0.30f, r.getBottom());
    glare.lineTo (r.getX(), r.getBottom());
    glare.closeSubPath();
    g.setGradientFill (ColourGradient (juce::Colours::white.withAlpha (0.075f), r.getX(), r.getY(),
                                      juce::Colours::white.withAlpha (0.0f), r.getX() + r.getWidth() * 0.35f, r.getY() + r.getHeight() * 0.8f, false));
    g.fillPath (glare);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawLine (r.getX() + corner, r.getY() + 1.0f, r.getRight() - corner, r.getY() + 1.0f, 1.0f);
}

// A raised metal frame around a screen or meter, held by four screws.
inline void bezel (Graphics& g, Rectangle<float> screen, float w = 9.0f, bool screws = true)
{
    const auto outer = screen.expanded (w);
    Path p;
    p.addRoundedRectangle (outer, 5.0f);
    p.addRoundedRectangle (screen, 3.0f);
    p.setUsingNonZeroWinding (false);
    shadow (g, p, 8.0f, { 0.0f, 4.0f }, 0.75f);
    g.setGradientFill (ColourGradient (Colour (0xff3a332d), outer.getX(), outer.getY(), Colour (0xff120f0d), outer.getX(), outer.getBottom(), false));
    g.fillPath (p);
    g.setColour (juce::Colours::white.withAlpha (0.14f));
    g.drawLine (outer.getX() + 5.0f, outer.getY() + 0.8f, outer.getRight() - 5.0f, outer.getY() + 0.8f, 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (outer.reduced (0.5f), 5.0f, 1.0f);
    g.drawRoundedRectangle (screen.expanded (0.5f), 3.0f, 1.0f);
    if (screws)
    {
        const float s = w * 0.5f;
        for (auto pt : { Point<float> (outer.getX() + s, outer.getY() + s), Point<float> (outer.getRight() - s, outer.getY() + s),
                         Point<float> (outer.getX() + s, outer.getBottom() - s), Point<float> (outer.getRight() - s, outer.getBottom() - s) })
            screw (g, pt, w * 0.28f, pt.x * 0.13f);
    }
}

// A mechanical key or push button. Up, you see its front edge; pressed, it sinks into its well.
// Returns the face, for the caller to print on.
inline Rectangle<float> key (Graphics& g, Rectangle<float> r, Colour face, bool down, float travel = 6.0f, float corner = 4.0f)
{
    // the well it sits in
    g.setColour (juce::Colours::black.withAlpha (0.65f));
    g.fillRoundedRectangle (r.expanded (2.0f).withTrimmedTop (-1.0f), corner + 1.0f);
    const float lipH = down ? 1.5f : travel;
    auto body = r.withTrimmedTop (down ? travel - 1.5f : 0.0f);
    auto top = body.withTrimmedBottom (lipH);
    Path bp;
    bp.addRoundedRectangle (body, corner);
    if (! down) shadow (g, bp, 6.0f, { 0.0f, 3.0f }, 0.6f);
    // front edge (thickness of the key)
    g.setColour (face.darker (down ? 0.9f : 0.7f));
    g.fillPath (bp);
    // face
    Path fp;
    fp.addRoundedRectangle (top, corner);
    g.setGradientFill (ColourGradient (face.brighter (down ? 0.02f : 0.16f), top.getX(), top.getY(),
                                      face.darker (down ? 0.35f : 0.18f), top.getX(), top.getBottom(), false));
    g.fillPath (fp);
    g.setColour (juce::Colours::white.withAlpha (down ? 0.04f : 0.14f));
    g.drawLine (top.getX() + corner, top.getY() + 0.8f, top.getRight() - corner, top.getY() + 0.8f, 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (body.reduced (0.4f), corner, 0.8f);
    return top;
}

// A small window cut into the panel with an amber readout behind it.
inline void readout (Graphics& g, Rectangle<float> r, const juce::String& textValue, const juce::Font& f, float alpha = 1.0f)
{
    recess (g, r, Colour (0xff0d0b0a), 2.5f, 4.0f);
    ColourGradient back (col::amber.withAlpha (0.10f * alpha), r.getCentreX(), r.getCentreY(), col::amber.withAlpha (0.0f), r.getRight(), r.getCentreY(), true);
    g.setGradientFill (back);
    g.fillRoundedRectangle (r, 2.5f);
    g.setFont (f);
    g.setColour (col::amber.withAlpha (0.35f * alpha));
    g.drawText (textValue, r.translated (0.0f, 0.5f).expanded (1.0f, 0.0f), juce::Justification::centred, false);
    g.setColour (col::honey.brighter (0.25f).withAlpha (alpha));
    g.drawText (textValue, r, juce::Justification::centred, false);
}

} // namespace depth
} // namespace vr
