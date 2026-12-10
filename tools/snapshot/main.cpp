// Dev tool: render the plugin editor to a PNG without a host (used to check the GUI on headless Linux).
// Usage: KilnSnapshot out.png [drive] [style] [scale]
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include "PluginProcessor.h"
#include "PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;

    // KilnSnapshot --size-test: open, resize, close, reopen and check the editor remembers its size,
    // then round-trip the state like a saved session does.
    if (argc > 1 && juce::String (argv[1]) == "--size-test")
    {
        KilnAudioProcessor proc;
        auto open = [&] { return std::unique_ptr<juce::AudioProcessorEditor> (proc.createEditor()); };
        int fails = 0;
        auto check = [&] (const char* what, int w, int h, int ew, int eh)
        {
            const bool ok = std::abs (w - ew) <= 1 && std::abs (h - eh) <= 1;
            fails += ok ? 0 : 1;
            std::printf ("%-34s %4d x %-4d (want %d x %d) %s\n", what, w, h, ew, eh, ok ? "ok" : "FAIL");
        };
        const int W = KilnView::kWidth, H = KilnView::kHeight, W15 = W * 3 / 2, H15 = H * 3 / 2;
        { auto ed = open(); check ("first open", ed->getWidth(), ed->getHeight(), W, H); ed->setSize (W15, H15); }
        { auto ed = open(); check ("reopen after resize to 150%", ed->getWidth(), ed->getHeight(), W15, H15); }
        juce::MemoryBlock saved;
        proc.getStateInformation (saved);
        KilnAudioProcessor reloaded;
        reloaded.setStateInformation (saved.getData(), (int) saved.getSize());
        { std::unique_ptr<juce::AudioProcessorEditor> ed (reloaded.createEditor());
          check ("reload saved session", ed->getWidth(), ed->getHeight(), W15, H15); }
        return fails;
    }

    // KilnSnapshot --ui-test: drives the real knobs with synthetic mouse input: Shift fine drag,
    // Shift pressed mid-drag without a jump, Ctrl-click typing, and the circuit tile tooltips.
    if (argc > 1 && juce::String (argv[1]) == "--ui-test")
    {
        int fails = 0;
        auto report = [&] (const char* what, bool ok, double value)
        {
            fails += ok ? 0 : 1;
            std::printf ("%-52s %10.4f  %s\n", what, value, ok ? "ok" : "FAIL");
        };
        KilnAudioProcessor proc;
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        ed->setVisible (true);

        std::function<void (juce::Component&, std::vector<juce::Component*>&)> collect = [&] (juce::Component& c, std::vector<juce::Component*>& out)
        { out.push_back (&c); for (auto* ch : c.getChildren()) collect (*ch, out); };
        std::vector<juce::Component*> all;
        collect (*ed, all);
        auto knobNamed = [&] (const juce::String& paramName) -> vr::KnobSlider*
        {
            for (auto* c : all)
                if (auto* k = dynamic_cast<vr::KnobSlider*> (c))
                    if (k->getTextFromValue (k->getValue()).isNotEmpty() && k->getParentComponent() != nullptr)
                        if (auto* knob = dynamic_cast<vr::Knob*> (k->getParentComponent()))
                            if (knob->getTitle() == paramName) return k;
            return nullptr;
        };

        auto& src = juce::Desktop::getInstance().getMainMouseSource();
        auto ev = [&] (juce::Component* c, juce::Point<float> pos, juce::Point<float> downPos, juce::ModifierKeys mods)
        {
            return juce::MouseEvent (src, pos, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, juce::Time::getCurrentTime(),
                                     downPos, juce::Time::getCurrentTime(), 1, false);
        };
        const auto left = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
        const auto leftShift = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier);
        const auto leftCtrl = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::ctrlModifier);

        auto* mix = knobNamed ("MIX");
        if (mix == nullptr) { std::puts ("MIX knob not found"); return 1; }
        auto drag = [&] (std::initializer_list<std::pair<float, juce::ModifierKeys>> steps)   // y offsets from the start
        {
            mix->setValue (50.0, juce::sendNotificationSync);
            const juce::Point<float> p0 (20.0f, 60.0f);
            mix->mouseDown (ev (mix, p0, p0, left));
            juce::Point<float> p = p0;
            for (auto [dy, mods] : steps) { p = p.translated (0.0f, dy); mix->mouseDrag (ev (mix, p, p0, mods)); }
            mix->mouseUp (ev (mix, p, p0, left));
            return mix->getValue() - 50.0;
        };
        const double normal = drag ({ { -20.0f, left } });
        const double fine = drag ({ { -20.0f, leftShift } });
        report ("normal drag 20 px up: mix change (%)", normal > 1.0, normal);
        report ("shift drag 20 px up: a tenth of that", std::abs (fine - normal * 0.1) < normal * 0.02, fine);
        // 10 px normal, then Shift held for 10 px more: expect 10 + 1 = 11 px worth, with no jump
        const double mixed = drag ({ { -10.0f, left }, { -10.0f, leftShift } });
        report ("10 px normal then 10 px shift: no jump", std::abs (mixed - normal * 0.55) < normal * 0.02, mixed);

        // Ctrl-click opens the value box; type a value and press return
        auto typeInto = [&] (const juce::String& knob, const juce::String& text) -> double
        {
            auto* k = knobNamed (knob);
            const juce::Point<float> p (20.0f, 60.0f);
            k->mouseDown (ev (k, p, p, leftCtrl));
            k->mouseUp (ev (k, p, p, leftCtrl));
            for (auto* c : k->getParentComponent()->getChildren())
                if (auto* te = dynamic_cast<juce::TextEditor*> (c))
                    if (te->isVisible()) { te->setText (text, false); if (te->onReturnKey) te->onReturnKey(); return k->getValue(); }
            return -12345.0;
        };
        report ("ctrl-click MIX, type \"37\"", std::abs (typeInto ("MIX", "37") - 37.0) < 0.05, mix->getValue());
        const double hc = typeInto ("HIGH CUT", "4.5k");
        report ("ctrl-click HIGH CUT, type \"4.5k\" (Hz)", std::abs (hc - 4500.0) < 1.0, hc);
        const double tn = typeInto ("TONE", "dark 30");
        report ("ctrl-click TONE, type \"dark 30\"", std::abs (tn + 0.30) < 0.002, tn);
        const double od = typeInto ("OUTPUT", "-3.5 dB");
        report ("ctrl-click OUTPUT, type \"-3.5 dB\"", std::abs (od + 3.5) < 0.01, od);
        const double junk = typeInto ("OUTPUT", "abc");
        report ("typing letters only leaves the value alone", std::abs (junk + 3.5) < 0.01, junk);

        // double-click opens the value box too, and clicking anywhere else sets what was typed
        {
            auto* k = knobNamed ("MIX");
            const juce::Point<float> p (20.0f, 60.0f);
            k->mouseDown (ev (k, p, p, left));
            k->mouseDoubleClick (ev (k, p, p, left));
            k->mouseUp (ev (k, p, p, left));
            vr::ValueEntry* box = nullptr;
            for (auto* c : k->getParentComponent()->getChildren())
                if (auto* te = dynamic_cast<vr::ValueEntry*> (c)) if (te->isVisible()) box = te;
            report ("double-click MIX: value box opens", box != nullptr, box != nullptr ? 1.0 : 0.0);
            if (box != nullptr)
            {
                box->setText ("62", false);
                auto* elsewhere = knobNamed ("OUTPUT");
                const juce::MouseEvent click (src, p, juce::ModifierKeys::leftButtonModifier,
                                              0.0f, 0.0f, 0.0f, 0.0f, 0.0f, elsewhere, elsewhere,
                                              juce::Time::getCurrentTime() + juce::RelativeTime::seconds (1.0), p,
                                              juce::Time::getCurrentTime(), 1, false);
                box->outsideClick (click);
                report ("click elsewhere: box closes, typed 62 is set", ! box->isVisible() && std::abs (k->getValue() - 62.0) < 0.05, k->getValue());
            }
        }

        // the EQ curve handles and the focus bar take typed values too
        {
            auto typeIn = [] (juce::Component& owner, const juce::String& text)
            {
                for (auto* c : owner.getChildren())
                    if (auto* te = dynamic_cast<vr::ValueEntry*> (c))
                        if (te->isVisible()) { te->setText (text, false); te->onReturnKey(); return true; }
                return false;
            };
            auto value = [&] (const char* id) { auto* q = proc.apvts.getParameter (id); return q->convertFrom0to1 (q->getValue()); };
            for (auto* c : all)
                if (auto* sh = dynamic_cast<vr::ShapeDisplay*> (c))
                {
                    sh->setSelected (0);
                    sh->typeValue (0);
                    const bool a1 = typeIn (*sh, "120");
                    report ("EQ curve, pre low cut handle: type \"120\"", a1 && std::abs (value (ids::lowCut) - 120.0f) < 0.5f, value (ids::lowCut));
                    sh->setSelected (1);
                    sh->typeValue (1);
                    const bool a2 = typeIn (*sh, "bright 40");
                    report ("EQ curve, post tone handle: type \"bright 40\"", a2 && std::abs (value (ids::postTone) - 0.4f) < 0.002f, value (ids::postTone));
                    sh->typeValue (2);
                    const bool a3 = typeIn (*sh, "7k");
                    report ("EQ curve, post high cut handle: type \"7k\"", a3 && std::abs (value (ids::highCut) - 7000.0f) < 1.0f, value (ids::highCut));
                }
            for (auto* c : all)
                if (auto* fb = dynamic_cast<vr::FocusBar*> (c))
                {
                    fb->typeValue();
                    const bool a4 = typeIn (*fb, "-35");
                    report ("Focus bar: type \"-35\"", a4 && std::abs (value (ids::focus) + 35.0f) < 0.01f, value (ids::focus));
                }
        }

        // right-click opens the parameter menu (the host's, in a host) and must not move or toggle anything
        {
            const auto right = juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier);
            mix->setValue (50.0, juce::sendNotificationSync);
            const juce::Point<float> p0 (20.0f, 60.0f);
            mix->mouseDown (ev (mix, p0, p0, right));
            mix->mouseDrag (ev (mix, p0.translated (0.0f, -30.0f), p0, right));
            mix->mouseUp (ev (mix, p0.translated (0.0f, -30.0f), p0, right));
            report ("right-click drag on MIX: value unchanged", std::abs (mix->getValue() - 50.0) < 1e-6, mix->getValue());
            for (auto* c : all)
                if (auto* b = dynamic_cast<vr::ParamToggleButton*> (c))
                {
                    const bool before = b->getToggleState();
                    b->mouseDown (ev (b, { 5.0f, 5.0f }, { 5.0f, 5.0f }, right));
                    b->mouseUp (ev (b, { 5.0f, 5.0f }, { 5.0f, 5.0f }, right));
                    report ("right-click on a switch: not toggled", b->getToggleState() == before, before ? 1.0 : 0.0);
                    break;
                }
            juce::PopupMenu::dismissAllActiveMenus();
        }

        // circuit tiles: tooltip follows the hovered tile, empty elsewhere
        for (auto* c : all)
            if (auto* sel = dynamic_cast<vr::CircuitSelector*> (c))
            {
                const auto w = (float) sel->getWidth();
                sel->mouseMove (ev (sel, { w * 0.5f, 40.0f }, { w * 0.5f, 40.0f }, {}));
                const auto tip = sel->getTooltip();
                report ("hover middle tile: germanium description", tip.startsWith ("an early germanium"), tip.length());
                sel->mouseExit (ev (sel, { -5.0f, -5.0f }, { -5.0f, -5.0f }, {}));
                report ("after leaving: no tooltip", sel->getTooltip().isEmpty(), 0.0);
            }
        return fails;
    }

    // KilnSnapshot --proc-test: runs the real processor and checks bypass timing, the oversampling
    // switch, the stereo modes and input gain. Returns the number of failures.
    if (argc > 1 && juce::String (argv[1]) == "--proc-test")
    {
        int fails = 0;
        auto report = [&] (const char* what, bool ok, double value)
        {
            fails += ok ? 0 : 1;
            std::printf ("%-52s %10.6f  %s\n", what, value, ok ? "ok" : "FAIL");
        };
        constexpr int B = 512;
        juce::Random rng (7);
        auto setP = [] (KilnAudioProcessor& p, const char* id, float v)
        { auto* prm = p.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };

        // 1) Bypass keeps time: with Mix at 0 the processed output is the latency-delayed input,
        //    and bypass must give exactly the same samples, so switching between them is seamless.
        {
            KilnAudioProcessor a, b;
            for (auto* p : { &a, &b }) { setP (*p, ids::mix, 0.0f); p->prepareToPlay (48000.0, B); }
            juce::AudioBuffer<float> x (2, B), y (2, B);
            juce::MidiBuffer m;
            double worst = 0.0;
            for (int blk = 0; blk < 40; ++blk)
            {
                for (int c = 0; c < 2; ++c) for (int i = 0; i < B; ++i) x.setSample (c, i, rng.nextFloat() * 0.5f - 0.25f);
                y.makeCopyOf (x);
                a.processBlock (x, m);                                   // processing, mix 0
                if (blk < 10) b.processBlock (y, m); else b.processBlockBypassed (y, m);   // processing, then bypassed
                if (blk >= 10)
                    for (int c = 0; c < 2; ++c) for (int i = 0; i < B; ++i)
                        worst = std::max (worst, (double) std::abs (x.getSample (c, i) - y.getSample (c, i)));
            }
            report ("bypass == mix-0 output (max diff, latency 62)", worst < 1e-5, worst);
        }

        // 2) Oversampling switch mid-signal: no jump bigger than the signal's own steps.
        {
            KilnAudioProcessor p;
            setP (p, ids::drive, 5.0f);
            p.prepareToPlay (48000.0, B);
            juce::AudioBuffer<float> x (2, B);
            juce::MidiBuffer m;
            double ph = 0.0, steady = 0.0, during = 0.0;
            float prev = 0.0f;
            for (int blk = 0; blk < 80; ++blk)
            {
                if (blk == 40) setP (p, ids::oversampling, 1.0f);       // 8x -> 2x
                for (int i = 0; i < B; ++i) { const float v = (float) (0.3 * std::sin (ph)); ph += 2.0 * juce::MathConstants<double>::pi * 220.0 / 48000.0; x.setSample (0, i, v); x.setSample (1, i, v); }
                p.processBlock (x, m);
                for (int i = 0; i < B; ++i)
                {
                    const double st = std::abs (x.getSample (0, i) - prev); prev = x.getSample (0, i);
                    if (blk > 10 && blk < 40) steady = std::max (steady, st);
                    if (blk >= 40 && blk < 46) during = std::max (during, st);
                }
            }
            report ("oversampling 8x->2x: max step during switch", during <= steady * 1.05, during);
            report ("   (max step in steady playback)", true, steady);
            report ("   latency after switch (2x = 55)", p.getLatencySamples() == 55, p.getLatencySamples());
        }

        // 3) Stereo modes + 4) input gain, all with mix at 100%.
        // Test shorthands: MID = M/S focused fully on the mid, SIDE = fully on the side;
        // 100 + f = M/S at focus f (-100..100).
        constexpr int kMid = 2, kSide = 3;
        auto setStereo = [&] (KilnAudioProcessor& p, int mode)
        {
            const bool ms = mode != kiln::kStereoLR;
            const float f = mode == kMid ? -100.0f : mode == kSide ? 100.0f : mode >= 50 ? (float) (mode - 100) : 0.0f;
            setP (p, ids::stereo, ms ? 1.0f : 0.0f);
            setP (p, ids::focus, f);
        };
        auto runStereo = [&] (int mode, float lGain, float rGain, float inputDb, bool mix0, double& diffToDry)
        {
            KilnAudioProcessor p;
            setP (p, ids::drive, 6.0f);
            setStereo (p, mode);
            setP (p, ids::input, inputDb);
            if (mix0) setP (p, ids::mix, 0.0f);
            p.prepareToPlay (48000.0, B);
            const int lat = p.getLatencySamples();
            juce::AudioBuffer<float> x (2, B);
            juce::MidiBuffer m;
            std::vector<float> histL, histR;
            diffToDry = 0.0;
            double ph = 0.0;
            for (int blk = 0; blk < 60; ++blk)
            {
                for (int i = 0; i < B; ++i)
                {
                    const float v = (float) (0.3 * std::sin (ph)); ph += 2.0 * juce::MathConstants<double>::pi * 330.0 / 48000.0;
                    x.setSample (0, i, v * lGain); x.setSample (1, i, v * rGain);
                    histL.push_back (v * lGain); histR.push_back (v * rGain);
                }
                p.processBlock (x, m);
                const float g = juce::Decibels::decibelsToGain (inputDb);
                for (int i = 0; i < B; ++i)
                {
                    const size_t n = (size_t) (blk * B + i);
                    if (blk < 20 || n < (size_t) lat) continue;
                    diffToDry = std::max (diffToDry, (double) std::abs (x.getSample (0, i) - g * histL[n - (size_t) lat]));
                    diffToDry = std::max (diffToDry, (double) std::abs (x.getSample (1, i) - g * histR[n - (size_t) lat]));
                }
            }
        };
        double d;
        runStereo (kSide, 1.0f, 1.0f, 0.0f, false, d);    // centred signal, only sides processed
        report ("SIDE mode, centred input: output == clean input", d < 1e-4, d);
        runStereo (kMid, 1.0f, -1.0f, 0.0f, false, d);    // pure side signal, only centre processed
        report ("MID mode, pure-side input: output == clean input", d < 1e-4, d);
        runStereo (kMid, 1.0f, 1.0f, 0.0f, false, d);     // centred signal, centre processed
        report ("MID mode, centred input: output is saturated", d > 0.05, d);
        const double full = d;
        runStereo (100 + 50, 1.0f, 1.0f, 0.0f, false, d);             // M/S, focus halfway to the side: mid half processed
        report ("M/S focus +50, centred input: half the change", std::abs (d / full - 0.5) < 0.02, d / full);
        runStereo (100 + 0, 1.0f, 1.0f, 0.0f, false, d);
        report ("M/S focus centred: mid fully processed", std::abs (d / full - 1.0) < 0.02, d / full);
        runStereo (kiln::kStereoMS, 1.0f, 0.3f, 0.0f, false, d);
        report ("M/S mode: output is saturated", d > 0.05, d);
        // a mono track (one channel in, one out): SIDE must leave it clean, MID must still saturate it
        auto runMono = [&] (int mode)
        {
            KilnAudioProcessor p;
            setP (p, ids::drive, 6.0f);
            setStereo (p, mode);
            p.setPlayConfigDetails (1, 1, 48000.0, B);
            p.prepareToPlay (48000.0, B);
            const int lat = p.getLatencySamples();
            juce::AudioBuffer<float> x (1, B);
            juce::MidiBuffer m;
            std::vector<float> hist;
            double diff = 0.0, ph = 0.0;
            for (int blk = 0; blk < 60; ++blk)
            {
                for (int i = 0; i < B; ++i)
                {
                    const float v = (float) (0.3 * std::sin (ph)); ph += 2.0 * juce::MathConstants<double>::pi * 330.0 / 48000.0;
                    x.setSample (0, i, v); hist.push_back (v);
                }
                p.processBlock (x, m);
                for (int i = 0; i < B; ++i)
                {
                    const size_t n = (size_t) (blk * B + i);
                    if (blk >= 20 && n >= (size_t) lat) diff = std::max (diff, (double) std::abs (x.getSample (0, i) - hist[n - (size_t) lat]));
                }
            }
            return diff;
        };
        d = runMono (kSide);
        report ("SIDE mode, mono track: output == clean input", d < 1e-4, d);
        d = runMono (kMid);
        report ("MID mode, mono track: output is saturated", d > 0.05, d);
        runStereo (kiln::kStereoLR, 1.0f, 1.0f, 6.0f, true, d);       // mix 0: output = input gain x delayed input
        report ("INPUT +6 dB, mix 0: output == 2x delayed input", d < 1e-4, d);

        // 4b) The two EQs. An old session's EQ Placement converts into the matching pre/post settings,
        //     and each EQ only changes its own side of the circuit.
        {
            auto getP = [] (KilnAudioProcessor& p, const char* id)
            { auto* prm = p.apvts.getParameter (id); return prm->convertFrom0to1 (prm->getValue()); };
            auto oldSession = [&] (int placement)
            {
                KilnAudioProcessor a;
                setP (a, ids::lowCut, 80.0f); setP (a, ids::bump, 1.0f); setP (a, ids::tone, -0.3f);
                setP (a, ids::highCut, 6000.0f); setP (a, ids::steep, 1.0f);
                auto xml = a.apvts.copyState().createXml();
                for (auto* id : { ids::preHighCut, ids::preSteep, ids::postLowCut, ids::postBump, ids::postTone })
                    xml->removeChildElement (xml->getChildByAttribute ("id", id), true);   // older builds lacked these
                auto* e = xml->createNewChildElement ("PARAM");
                e->setAttribute ("id", ids::eqPlacementOld);
                e->setAttribute ("value", placement);
                juce::MemoryBlock mb;
                juce::AudioProcessor::copyXmlToBinary (*xml, mb);
                auto b = std::make_unique<KilnAudioProcessor>();
                b->setStateInformation (mb.getData(), (int) mb.getSize());
                return b;
            };
            {
                auto b = oldSession (0);
                const bool ok = std::abs (getP (*b, ids::lowCut) - 80.0f) < 0.5f && getP (*b, ids::bump) > 0.5f
                             && std::abs (getP (*b, ids::preHighCut) - 6000.0f) < 1.0f && getP (*b, ids::preSteep) > 0.5f
                             && getP (*b, ids::highCut) > 21900.0f && getP (*b, ids::steep) < 0.5f;
                report ("old session, EQ Pre: whole EQ moves to the pre EQ", ok, getP (*b, ids::preHighCut));
            }
            {
                auto b = oldSession (1);
                const bool ok = std::abs (getP (*b, ids::lowCut) - 80.0f) < 0.5f && std::abs (getP (*b, ids::highCut) - 6000.0f) < 1.0f
                             && getP (*b, ids::preHighCut) > 21900.0f && getP (*b, ids::postLowCut) < 10.5f;
                report ("old session, EQ Split: low cut/tone pre, high cut post", ok, getP (*b, ids::highCut));
            }
            {
                auto b = oldSession (2);
                const bool ok = std::abs (getP (*b, ids::postLowCut) - 80.0f) < 0.5f && getP (*b, ids::postBump) > 0.5f
                             && std::abs (getP (*b, ids::postTone) + 0.3f) < 0.01f && getP (*b, ids::lowCut) < 10.5f
                             && std::abs (getP (*b, ids::tone)) < 1e-4f && std::abs (getP (*b, ids::highCut) - 6000.0f) < 1.0f;
                report ("old session, EQ Post: whole EQ moves to the post EQ", ok, getP (*b, ids::postLowCut));
            }
            // Pre and post at once, different settings: a dark pre and a bright post must give a
            // different result from either one alone (both are really in the signal path).
            auto renderEq = [&] (std::function<void (KilnAudioProcessor&)> setup)
            {
                KilnAudioProcessor p;
                setP (p, ids::drive, 6.0f);
                setup (p);
                p.prepareToPlay (48000.0, B);
                juce::AudioBuffer<float> x (2, B);
                juce::MidiBuffer m;
                std::vector<float> out;
                double ph = 0.0;
                for (int blk = 0; blk < 40; ++blk)
                {
                    for (int i = 0; i < B; ++i)
                    {
                        const float v = (float) (0.3 * std::sin (ph) + 0.1 * std::sin (ph * 13.0));
                        ph += 2.0 * juce::MathConstants<double>::pi * 220.0 / 48000.0;
                        x.setSample (0, i, v); x.setSample (1, i, v);
                    }
                    p.processBlock (x, m);
                    if (blk >= 20) for (int i = 0; i < B; ++i) out.push_back (x.getSample (0, i));
                }
                return out;
            };
            auto diff = [] (const std::vector<float>& a, const std::vector<float>& b)
            { double d = 0; for (size_t i = 0; i < a.size(); ++i) d = std::max (d, (double) std::abs (a[i] - b[i])); return d; };
            const auto flat = renderEq ([] (KilnAudioProcessor&) {});
            const auto preOnly = renderEq ([&] (KilnAudioProcessor& p) { setP (p, ids::preHighCut, 2000.0f); });
            const auto postOnly = renderEq ([&] (KilnAudioProcessor& p) { setP (p, ids::postLowCut, 300.0f); });
            const auto both = renderEq ([&] (KilnAudioProcessor& p) { setP (p, ids::preHighCut, 2000.0f); setP (p, ids::postLowCut, 300.0f); });
            report ("pre high cut alone changes the sound", diff (flat, preOnly) > 0.01, diff (flat, preOnly));
            report ("post low cut alone changes the sound", diff (flat, postOnly) > 0.01, diff (flat, postOnly));
            report ("pre + post together differ from either alone",
                    diff (both, preOnly) > 0.01 && diff (both, postOnly) > 0.01, std::min (diff (both, preOnly), diff (both, postOnly)));

            // Link: one EQ placed like Kiln 1.0. Linked PRE / POST must equal putting the same settings
            // in the pre / post EQ by hand; linked SPLIT equals the unlinked default wiring.
            auto voicing = [&] (KilnAudioProcessor& p)
            {
                setP (p, ids::lowCut, 120.0f); setP (p, ids::bump, 1.0f); setP (p, ids::tone, -0.3f);
                setP (p, ids::highCut, 5000.0f); setP (p, ids::steep, 1.0f);
                setP (p, ids::preHighCut, 9000.0f); setP (p, ids::postLowCut, 60.0f); setP (p, ids::postTone, 0.5f);   // ignored when linked
            };
            auto linked = [&] (int place) { return renderEq ([&] (KilnAudioProcessor& p)
                { voicing (p); setP (p, ids::eqLink, 1.0f); setP (p, ids::eqLinkPlace, (float) place); }); };
            const auto byHandPre = renderEq ([&] (KilnAudioProcessor& p)
                { setP (p, ids::lowCut, 120.0f); setP (p, ids::bump, 1.0f); setP (p, ids::tone, -0.3f);
                  setP (p, ids::preHighCut, 5000.0f); setP (p, ids::preSteep, 1.0f); });
            const auto byHandSplit = renderEq ([&] (KilnAudioProcessor& p)
                { setP (p, ids::lowCut, 120.0f); setP (p, ids::bump, 1.0f); setP (p, ids::tone, -0.3f);
                  setP (p, ids::highCut, 5000.0f); setP (p, ids::steep, 1.0f); });
            const auto byHandPost = renderEq ([&] (KilnAudioProcessor& p)
                { setP (p, ids::postLowCut, 120.0f); setP (p, ids::postBump, 1.0f); setP (p, ids::postTone, -0.3f);
                  setP (p, ids::highCut, 5000.0f); setP (p, ids::steep, 1.0f); });
            report ("LINK PRE == whole EQ in the pre EQ", diff (linked (0), byHandPre) < 1e-6, diff (linked (0), byHandPre));
            report ("LINK SPLIT == low cut/tone pre, high cut post", diff (linked (1), byHandSplit) < 1e-6, diff (linked (1), byHandSplit));
            report ("LINK POST == whole EQ in the post EQ", diff (linked (2), byHandPost) < 1e-6, diff (linked (2), byHandPost));

            // switching Link and the placement while playing: no click bigger than the music's own steps
            {
                KilnAudioProcessor p;
                setP (p, ids::drive, 6.0f);
                voicing (p);
                p.prepareToPlay (48000.0, B);
                juce::AudioBuffer<float> x (2, B);
                juce::MidiBuffer m;
                double ph = 0.0, steady = 0.0, during = 0.0;
                float last = 0.0f;
                for (int blk = 0; blk < 120; ++blk)
                {
                    if (blk == 40) setP (p, ids::eqLink, 1.0f);
                    if (blk == 60) setP (p, ids::eqLinkPlace, 0.0f);
                    if (blk == 80) setP (p, ids::eqLinkPlace, 2.0f);
                    if (blk == 100) setP (p, ids::eqLink, 0.0f);
                    for (int i = 0; i < B; ++i)
                    {
                        const float v = (float) (0.3 * std::sin (ph)); ph += 2.0 * juce::MathConstants<double>::pi * 110.0 / 48000.0;
                        x.setSample (0, i, v); x.setSample (1, i, v);
                    }
                    p.processBlock (x, m);
                    for (int i = 0; i < B; ++i)
                    {
                        const float y = x.getSample (0, i);
                        const double st = std::abs (y - last); last = y;
                        // each setting against its own settled playback: the circuit's edges differ by placement
                        if (blk >= 20 && blk % 20 >= 10) steady = std::max (steady, st);
                        if (blk >= 40 && blk % 20 < 10) during = std::max (during, st);
                    }
                }
                report ("LINK on/off and PRE/SPLIT/POST while playing: max step", during <= steady * 1.2, during);
                report ("   (max step in steady playback)", true, steady);
            }
        }

        // 5) Output is the final level: it scales everything after the mix, whatever the Mix setting.
        auto render = [&] (float mixPct, float outDb, int mode)
        {
            KilnAudioProcessor p;
            setP (p, ids::drive, 6.0f);
            setP (p, ids::mix, mixPct);
            setP (p, ids::output, outDb);
            setStereo (p, mode);
            p.prepareToPlay (48000.0, B);
            juce::AudioBuffer<float> x (2, B);
            juce::MidiBuffer m;
            std::vector<float> out;
            double ph = 0.0;
            for (int blk = 0; blk < 40; ++blk)
            {
                for (int i = 0; i < B; ++i)
                {
                    const float v = (float) (0.3 * std::sin (ph)); ph += 2.0 * juce::MathConstants<double>::pi * 330.0 / 48000.0;
                    x.setSample (0, i, v); x.setSample (1, i, -0.5f * v);
                }
                p.processBlock (x, m);
                if (blk >= 20) for (int c = 0; c < 2; ++c) for (int i = 0; i < B; ++i) out.push_back (x.getSample (c, i));
            }
            return out;
        };
        auto ratioCheck = [&] (const char* what, float mixPct, int mode)
        {
            // -6.02 dB (the parameter has 0.01 dB steps): compare against that exact gain
            const float g = juce::Decibels::decibelsToGain (-6.02f);
            const auto a = render (mixPct, 0.0f, mode), b = render (mixPct, -6.02f, mode);
            double worst = 0.0;
            for (size_t i = 0; i < a.size(); ++i) worst = std::max (worst, (double) std::abs (b[i] - g * a[i]));
            report (what, worst < 1e-6, worst);
        };
        ratioCheck ("OUTPUT -6 dB at mix 0: scales output (was: no effect)", 0.0f, kiln::kStereoLR);
        ratioCheck ("OUTPUT -6 dB at mix 50: scales output exactly", 50.0f, kiln::kStereoLR);
        ratioCheck ("OUTPUT -6 dB at mix 100: scales output exactly", 100.0f, kiln::kStereoLR);
        ratioCheck ("OUTPUT -6 dB, MID mode: clean half trimmed too", 100.0f, kMid);
        return fails;
    }

    if (argc < 2) { std::puts ("usage: KilnSnapshot out.png [drive] [style] [scale] [slam] [settings]"); return 1; }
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
    if (argc > 7) { set (ids::stereo, 1.0f); set (ids::focus, (float) std::atof (argv[7])); }   // 7th arg: M/S at this focus
    set (ids::postLowCut, 35.0f);
    set (ids::postTone, 0.2f);
    if (juce::SystemStats::getEnvironmentVariable ("KILN_LINK", "").isNotEmpty())   // KILN_LINK=0/1/2: linked, PRE/SPLIT/POST
    {
        set (ids::eqLink, 1.0f);
        set (ids::eqLinkPlace, (float) juce::SystemStats::getEnvironmentVariable ("KILN_LINK", "1").getIntValue());
    }
    // KILN_EQTAB=1: open on the POST EQ tab
    proc.apvts.state.setProperty ("eqTab", juce::SystemStats::getEnvironmentVariable ("KILN_EQTAB", "0").getIntValue(), nullptr);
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
    if (argc > 6 && std::atoi (argv[6]) != 0)   // 6th arg: render with the settings panel open
    {
        std::function<void (juce::Component&)> openGear = [&] (juce::Component& c)
        {
            if (auto* gear = dynamic_cast<vr::GearButton*> (&c)) { if (gear->onClick) gear->onClick(); return; }
            for (auto* child : c.getChildren()) openGear (*child);
        };
        openGear (*ed);
    }
    for (int i = 0; i < 20; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, scale);
    juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("wrote %s (%dx%d)\n", out.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
    return 0;
}
