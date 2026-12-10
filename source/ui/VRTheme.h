// Velvet Ripple theme for Kiln: the brand palette, the four brand typefaces, grain.
// Palette and type roles follow the Velvet Ripple design system (VR — 001).
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

namespace vr {

namespace col {
// grounds
inline const juce::Colour bone { 0xffefe7d6 };
inline const juce::Colour ink { 0xff161311 };
// signature + warm light
inline const juce::Colour oxblood { 0xff6b1e1a };
inline const juce::Colour claret { 0xff8b2a2b };
inline const juce::Colour amber { 0xffc46b1f };
inline const juce::Colour honey { 0xffd9a24b };
// cool counterweights
inline const juce::Colour moss { 0xff3a4a2e };
inline const juce::Colour teal { 0xff2b4549 };
inline const juce::Colour dusk { 0xff6f5c73 };
// flat tints of ink for faceplate layers (no gradients)
inline const juce::Colour ink2 { 0xff1d1916 };
inline const juce::Colour ink3 { 0xff2a2420 };
inline juce::Colour hair (float a = 0.18f) { return bone.withAlpha (a); }
inline juce::Colour inkHair (float a = 0.18f) { return ink.withAlpha (a); }
}

// The four brand faces, one role each. Shared so every component uses one copy.
struct BrandFonts
{
    juce::Typeface::Ptr gloockTf, boldonseTf, sansTf, sansMedTf, monoTf;

    BrandFonts()
    {
        gloockTf = juce::Typeface::createSystemTypefaceFor (BinaryData::GloockRegular_ttf, BinaryData::GloockRegular_ttfSize);
        boldonseTf = juce::Typeface::createSystemTypefaceFor (BinaryData::BoldonseRegular_ttf, BinaryData::BoldonseRegular_ttfSize);
        sansTf = juce::Typeface::createSystemTypefaceFor (BinaryData::InstrumentSansRegular_ttf, BinaryData::InstrumentSansRegular_ttfSize);
        sansMedTf = juce::Typeface::createSystemTypefaceFor (BinaryData::InstrumentSansMedium_ttf, BinaryData::InstrumentSansMedium_ttfSize);
        monoTf = juce::Typeface::createSystemTypefaceFor (BinaryData::GeistMonoRegular_ttf, BinaryData::GeistMonoRegular_ttfSize);
    }

    static juce::Font make (const juce::Typeface::Ptr& t, float h, float kern)
    {
        auto f = juce::Font (juce::FontOptions (t).withHeight (h));
        return kern != 0.0f ? f.withExtraKerningFactor (kern) : f;
    }

    juce::Font display (float h, float kern = 0.0f) const { return make (gloockTf, h, kern); }   // titles, names
    juce::Font stamp (float h, float kern = 0.0f) const { return make (boldonseTf, h, kern); }   // single-word marks
    juce::Font body (float h, float kern = 0.0f) const { return make (sansTf, h, kern); }        // captions
    juce::Font label (float h, float kern = 0.14f) const { return make (sansMedTf, h, kern); }   // section / control labels
    juce::Font mono (float h, float kern = 0.0f) const { return make (monoTf, h, kern); }        // values, catalog marks
};

// Film-like grain: sparse light and dark specks at very low alpha.
inline juce::Image makeGrain (int w, int h, int seed = 7)
{
    juce::Image img (juce::Image::ARGB, juce::jmax (1, w), juce::jmax (1, h), true);
    juce::Random rng (seed);
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < img.getHeight(); ++y)
        for (int x = 0; x < img.getWidth(); ++x)
        {
            const float r = rng.nextFloat();
            if (r < 0.30f)
                bd.setPixelColour (x, y, col::bone.withAlpha (0.010f + 0.030f * rng.nextFloat()));
            else if (r < 0.55f)
                bd.setPixelColour (x, y, juce::Colours::black.withAlpha (0.05f + 0.10f * rng.nextFloat()));
        }
    return img;
}

// Text with the brand's tracking, drawn in one call.
inline void text (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, const juce::Font& f,
                  juce::Colour c, juce::Justification j = juce::Justification::centred)
{
    g.setColour (c);
    g.setFont (f);
    g.drawText (s, r, j, false);
}

} // namespace vr
