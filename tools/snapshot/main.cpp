// Dev tool: render the plugin editor to a PNG without a host (used to check the GUI on headless Linux).
// Usage: KilnSnapshot out.png [drive] [style] [scale]
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2) { std::puts ("usage: KilnSnapshot out.png [drive] [style] [scale]"); return 1; }
    const float drive = argc > 2 ? (float) std::atof (argv[2]) : 6.2f;
    const int style = argc > 3 ? std::atoi (argv[3]) : 0;
    const float scale = argc > 4 ? (float) std::atof (argv[4]) : 2.0f;
    const bool slamOn = argc > 5 && std::atoi (argv[5]) != 0;

    KilnAudioProcessor proc;
    auto set = [&] (const char* id, float v) { if (auto* p = proc.apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    set (ids::drive, drive);
    set (ids::style, (float) style);
    set (ids::lowCut, 60.0f);
    set (ids::bump, 1.0f);
    set (ids::tone, -0.25f);
    set (ids::highCut, 9000.0f);
    set (ids::mix, 85.0f);
    set (ids::autoGain, 1.0f);
    set (ids::slam, slamOn ? 1.0f : 0.0f);
    set (ids::character, 64.0f);

    proc.prepareToPlay (48000.0, 512);
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    for (int b = 0; b < 40; ++b)   // feed a tone so the heat meter shows something
    {
        for (int i = 0; i < 512; ++i)
        {
            const float v = 0.3f * std::sin (2.0f * juce::MathConstants<float>::pi * 110.0f * (float) (b * 512 + i) / 48000.0f);
            buf.setSample (0, i, v); buf.setSample (1, i, v);
        }
        proc.processBlock (buf, midi);
    }

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    ed->setVisible (true);
    for (int i = 0; i < 20; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, scale);
    juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("wrote %s (%dx%d)\n", out.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
    return 0;
}
