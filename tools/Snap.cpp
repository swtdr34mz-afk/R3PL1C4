// Test builds: pictures of the window (whole and every section zoomed) for the review before a release.
//   Snap <out-dir> [challenge-index] [scale]
#include <cstdio>
#include <thread>

#include "Editor.h"
#include "Processor.h"
#include "Synth.h"

using namespace r3;

static void feed (Processor& p, const std::vector<float>& x, double seconds, int offset)
{
    juce::AudioBuffer<float> buf (2, 256);
    int clock = 0;
    const int blocks = (int) (seconds * 48000.0 / 256);
    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < 256; ++i)
        {
            const int k = clock + i - offset;
            const float v = k >= 0 && k < (int) x.size() ? x[(size_t) k] * 0.7f : 0.0f;
            buf.setSample (0, i, v); buf.setSample (1, i, v);
        }
        juce::MidiBuffer m;
        p.processBlock (buf, m);
        clock += 256;
        if (b % 8 == 0) std::this_thread::sleep_for (std::chrono::milliseconds (1));
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File out (argc > 1 ? juce::String (argv[1]) : juce::String ("snaps"));
    out.createDirectory();
    const int index = argc > 2 ? juce::String (argv[2]).getIntValue() : 17;
    const float scale = argc > 3 ? juce::String (argv[3]).getFloatValue() : 1.0f;

    Processor p;
    p.settings().setValue ("helpSeen", true);
    p.prepareToPlay (48000, 256);
    p.selectChallenge (index);
    auto t = p.target();

    // an attempt that is close but not there: brighter, shorter attack, no vibrato
    auto attempt = t->challenge.patch;
    attempt.cutoff *= 1.8f;
    attempt.attack *= 0.3f;
    attempt.vibDepth *= 0.3f;
    attempt.release *= 1.6f;
    const auto audio = render (attempt, 48000.0, nullptr, 4);
    feed (p, {}, 0.3, 0);
    feed (p, audio, renderLength (attempt) + 1.3, 2000);
    for (int i = 0; i < 300 && p.phase() != Phase::resting; ++i) std::this_thread::sleep_for (std::chrono::milliseconds (10));
    feed (p, {}, 0.05, 0);
    std::printf ("match %.1f\n", p.shown().result.match);

    std::unique_ptr<Editor> ed (dynamic_cast<Editor*> (p.createEditor()));
    ed->setSize (juce::roundToInt (Editor::baseW * scale), juce::roundToInt (Editor::baseH * scale));
    ed->selfTestRefresh();

    auto save = [&] (const juce::String& name)
    {
        ed->selfTestRefresh();
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::FileOutputStream os (out.getChildFile (name));
        os.setPosition (0); os.truncate();
        juce::PNGImageFormat().writeImageToStream (img, os);
        std::printf ("wrote %s\n", out.getChildFile (name).getFullPathName().toRawUTF8());
    };
    save ("editor.png");
    for (int s = 0; s < ed->selfTestSectionCount(); ++s)
    {
        ed->selfTestZoom (s);
        save ("zoom-" + juce::String (s) + ".png");
    }
    ed->selfTestZoom (-1);
    ed->selfTestHelp (true);
    save ("help.png");
    ed->selfTestHelp (false);
    if (auto* prm = p.params.getParameter ("autoPlay")) prm->setValueNotifyingHost (1.0f);
    p.selectChallenge (26);
    p.clearShown();
    save ("fresh-auto.png");
    ed = nullptr;
    return 0;
}
