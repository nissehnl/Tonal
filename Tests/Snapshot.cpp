// Renders the plugin editor (fed with a synthetic off-key vocal) to a PNG for visual review.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include <iostream>
#include <juce_gui_extra/juce_gui_extra.h>

using namespace juce;

class SnapshotApp final : public JUCEApplication, private Timer
{
public:
    const String getApplicationName() override { return "TonalSnapshot"; }
    const String getApplicationVersion() override { return "1.0"; }

    void initialise (const String& cmd) override
    {
        auto args = StringArray::fromTokens (cmd, true);
        outPath = args.size() > 0 ? args[0].unquoted() : String ("snapshot.png");
        scale = args.size() > 1 ? args[1].getFloatValue() : 1.0f;

        proc = std::make_unique<TonalProcessor>();
        proc->setPlayConfigDetails (2, 2, 48000.0, 512);
        proc->prepareToPlay (48000.0, 512);
        if (args.size() > 2) proc->setCurrentProgram (args[2].getIntValue());

        editor.reset (proc->createEditorIfNeeded());
        editor->setSize ((int) (editor->getWidth() * scale), (int) (editor->getHeight() * scale));
        editor->setVisible (true);
        startTimer (10);
    }

    void shutdown() override { editor.reset(); proc.reset(); }

private:
    void timerCallback() override
    {
        // feed ~70 ms of signal per tick, roughly real time
        const double sr = 48000.0;
        const float notes[] = { 60.35f, 62.7f, 63.3f, 67.4f, 65.6f, 63.25f, 62.6f, 60.2f };
        AudioBuffer<float> buf (2, 512);
        MidiBuffer midi;
        for (int b = 0; b < 2; ++b)
        {
            for (int i = 0; i < 512; ++i, ++sample)
            {
                const double t = sample / sr;
                const int ni = std::min (7, (int) (t / 0.55));
                const double tin = t - ni * 0.55;
                float m = notes[ni];
                if (ni > 0) m = notes[ni - 1] + (notes[ni] - notes[ni - 1]) * (float) std::min (1.0, tin / 0.07);
                m += 0.3f * (float) std::sin (2 * MathConstants<double>::pi * 5.3 * t) * (float) std::clamp ((tin - 0.15) / 0.2, 0.0, 1.0);
                const bool gap = tin > 0.5;
                phase += 440.0 * std::exp2 ((m - 69.0) / 12.0) / sr;
                float s = 0.0f;
                for (int h = 1; h < 25; ++h) s += (float) (std::sin (2 * MathConstants<double>::pi * phase * h) / std::pow (h, 1.1));
                const float v = gap ? 0.0f : 0.25f * s;
                buf.setSample (0, i, v);
                buf.setSample (1, i, v);
            }
            proc->processBlock (buf, midi);
        }
        if (sample < (int) (4.18 * sr)) return;

        stopTimer();
        auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        File f (outPath); f.deleteFile();
        { FileOutputStream os (f); PNGImageFormat().writeImageToStream (img, os); }
        std::cout << "wrote " << f.getFullPathName() << " " << img.getWidth() << "x" << img.getHeight() << std::endl;
        quit();
    }

    std::unique_ptr<TonalProcessor> proc;
    std::unique_ptr<AudioProcessorEditor> editor;
    String outPath;
    float scale = 1.0f;
    int sample = 0, settle = 0;
    double phase = 0.0;
};

START_JUCE_APPLICATION (SnapshotApp)
JUCE_MAIN_FUNCTION_DEFINITION
