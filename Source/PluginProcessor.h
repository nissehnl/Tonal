#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/CorrectionEngine.h"

namespace ParamID
{
    inline constexpr auto key        = "key";
    inline constexpr auto scale      = "scale";
    inline constexpr auto voice      = "voice";
    inline constexpr auto retune     = "retune";
    inline constexpr auto humanize   = "humanize";
    inline constexpr auto flex       = "flex";
    inline constexpr auto formant    = "formant";
    inline constexpr auto transpose  = "transpose";
    inline constexpr auto detune     = "detune";
    inline constexpr auto vibDepth   = "vibDepth";
    inline constexpr auto vibRate    = "vibRate";
    inline constexpr auto mix        = "mix";
    inline constexpr auto output     = "output";
    inline constexpr auto midiTarget = "midiTarget";

    inline juce::String noteRemove (int pc) { return "remove" + juce::String (pc); }
}

class TonalProcessor final : public juce::AudioProcessor
{
public:
    TonalProcessor();
    ~TonalProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Tonal"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    tonal::PitchFrameQueue& getFrameQueue() noexcept { return engine.getFrameQueue(); }
    float getCorrectionCents() const noexcept { return engine.lastCorrectionCents.load(); }
    bool  isVoiced() const noexcept { return engine.lastVoiced.load(); }
    tonal::NoteMask getMidiHeldMask() const noexcept { return midiHeldMask.load(); }
    int getLatencyMs() const noexcept { return latencyMs.load(); }

    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f };

    static juce::StringArray getPresetNames();

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void runEngine (juce::AudioBuffer<float>&, juce::MidiBuffer&, bool bypassed);
    void updateMidi (const juce::MidiBuffer&);

    tonal::CorrectionEngine engine;
    tonal::EngineSettings settings;

    struct Params
    {
        juce::AudioParameterChoice* key = nullptr;
        juce::AudioParameterChoice* scale = nullptr;
        juce::AudioParameterChoice* voice = nullptr;
        juce::AudioParameterFloat* retune = nullptr;
        juce::AudioParameterFloat* humanize = nullptr;
        juce::AudioParameterFloat* flex = nullptr;
        juce::AudioParameterFloat* formant = nullptr;
        juce::AudioParameterInt* transpose = nullptr;
        juce::AudioParameterFloat* detune = nullptr;
        juce::AudioParameterFloat* vibDepth = nullptr;
        juce::AudioParameterFloat* vibRate = nullptr;
        juce::AudioParameterFloat* mix = nullptr;
        juce::AudioParameterFloat* output = nullptr;
        juce::AudioParameterBool* midiTarget = nullptr;
        std::array<juce::AudioParameterBool*, 12> remove {};
    } p;

    std::array<int, 128> midiNoteCount {};
    std::atomic<tonal::NoteMask> midiHeldMask { 0 };
    std::atomic<int> latencyMs { 0 };
    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TonalProcessor)
};
