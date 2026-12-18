#pragma once

#include "PluginProcessor.h"
#include "gui/Theme.h"
#include "gui/Components.h"
#include "gui/PitchDisplay.h"

class TonalEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TonalEditor (TonalProcessor&);
    ~TonalEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int baseWidth = 1040, baseHeight = 640;

private:
    class Content;
    void timerCallback() override;

    TonalProcessor& proc;
    tonal::ui::TonalLookAndFeel lnf;
    std::unique_ptr<Content> content;
    juce::TooltipWindow tooltips { nullptr, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TonalEditor)
};
