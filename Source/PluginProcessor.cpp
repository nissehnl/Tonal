#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

namespace
{
    struct Preset
    {
        const char* name;
        float retune, humanize, flex, formant;
        int transpose;
        float detune, vibDepth, vibRate, mix;
    };

    constexpr Preset kPresets[] = {
        //  name                 retune  hum   flex  formant trans detune vibD  vibR  mix
        { "Default",              20.0f, 0.0f,  0.0f, 0.0f,   0,   0.0f,  0.0f, 5.5f, 100.0f },
        { "Transparent",          80.0f, 50.0f, 45.0f, 0.0f,  0,   0.0f,  0.0f, 5.5f, 100.0f },
        { "Pop Polish",           30.0f, 25.0f, 15.0f, 0.0f,  0,   0.0f,  0.0f, 5.5f, 100.0f },
        { "Melodic Rap",           6.0f, 10.0f,  0.0f, 0.0f,  0,   0.0f,  0.0f, 5.5f, 100.0f },
        { "Hard Tune",             0.0f, 0.0f,  0.0f, 0.0f,   0,   0.0f,  0.0f, 5.5f, 100.0f },
        { "Hard Tune + Vibrato",   0.0f, 0.0f,  0.0f, 0.0f,   0,   0.0f, 35.0f, 6.0f, 100.0f },
        { "Octave Down Double",   10.0f, 0.0f,  0.0f, 1.5f, -12,   0.0f,  0.0f, 5.5f,  50.0f },
        { "Pitched Up",            0.0f, 0.0f,  0.0f, 2.0f,   7,   0.0f,  0.0f, 5.5f, 100.0f },
        { "Dark Formant",          8.0f, 0.0f,  0.0f, -3.0f,  0,   0.0f,  0.0f, 5.5f, 100.0f },
        { "Chorus Detune",        15.0f, 0.0f,  0.0f, 0.0f,   0,  12.0f,  0.0f, 5.5f,  50.0f },
    };
}

//==============================================================================
AudioProcessorValueTreeState::ParameterLayout TonalProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;

    StringArray keys, scales;
    keys = { "C", "C# / Db", "D", "D# / Eb", "E", "F", "F# / Gb", "G", "G# / Ab", "A", "A# / Bb", "B" };
    for (auto& s : tonal::kScales) scales.add (s.name);

    auto pct = [] (float v, int) { return String (roundToInt (v)) + " %"; };

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::key, 1 }, "Key", keys, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::scale, 1 }, "Scale", scales, 2));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::voice, 1 }, "Input Type",
                                                        StringArray { "Soprano", "Alto / Tenor", "Low Male", "Instrument" }, 1));

    NormalisableRange<float> retuneRange (0.0f, 400.0f, 0.1f);
    retuneRange.setSkewForCentre (40.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::retune, 1 }, "Retune Speed", retuneRange, 20.0f,
                    AudioParameterFloatAttributes().withLabel ("ms")
                        .withStringFromValueFunction ([] (float v, int) { return v < 0.05f ? String ("0 ms") : String (v, v < 10 ? 1 : 0) + " ms"; })));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::humanize, 1 }, "Humanize",
                    NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
                    AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction (pct)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::flex, 1 }, "Flex Tune",
                    NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
                    AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction (pct)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::formant, 1 }, "Formant",
                    NormalisableRange<float> (-tonal::CorrectionEngine::kMaxFormantSemis, tonal::CorrectionEngine::kMaxFormantSemis, 0.01f), 0.0f,
                    AudioParameterFloatAttributes().withLabel ("st")
                        .withStringFromValueFunction ([] (float v, int) { return (v > 0.004f ? "+" : "") + String (v, 2) + " st"; })));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { ParamID::transpose, 1 }, "Transpose", -12, 12, 0,
                    AudioParameterIntAttributes().withLabel ("st")
                        .withStringFromValueFunction ([] (int v, int) { return (v > 0 ? "+" : "") + String (v) + " st"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::detune, 1 }, "Detune",
                    NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f,
                    AudioParameterFloatAttributes().withLabel ("ct")
                        .withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " ct"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::vibDepth, 1 }, "Vibrato Depth",
                    NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
                    AudioParameterFloatAttributes().withLabel ("ct")
                        .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " ct"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::vibRate, 1 }, "Vibrato Rate",
                    NormalisableRange<float> (2.0f, 9.0f, 0.01f), 5.5f,
                    AudioParameterFloatAttributes().withLabel ("Hz")
                        .withStringFromValueFunction ([] (float v, int) { return String (v, 2) + " Hz"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::mix, 1 }, "Mix",
                    NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
                    AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction (pct)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamID::output, 1 }, "Output",
                    NormalisableRange<float> (-24.0f, 12.0f, 0.01f), 0.0f,
                    AudioParameterFloatAttributes().withLabel ("dB")
                        .withStringFromValueFunction ([] (float v, int) { return (v > 0.005f ? "+" : "") + String (v, 1) + " dB"; })));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamID::midiTarget, 1 }, "MIDI Target Notes", false));

    for (int i = 0; i < 12; ++i)
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamID::noteRemove (i), 1 },
                                                          String ("Remove ") + tonal::kNoteNames[i], false));
    return layout;
}

//==============================================================================
TonalProcessor::TonalProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "TonalState", createLayout())
{
    auto get = [this] (const char* id) { return apvts.getParameter (id); };
    p.key        = dynamic_cast<AudioParameterChoice*> (get (ParamID::key));
    p.scale      = dynamic_cast<AudioParameterChoice*> (get (ParamID::scale));
    p.voice      = dynamic_cast<AudioParameterChoice*> (get (ParamID::voice));
    p.retune     = dynamic_cast<AudioParameterFloat*>  (get (ParamID::retune));
    p.humanize   = dynamic_cast<AudioParameterFloat*>  (get (ParamID::humanize));
    p.flex       = dynamic_cast<AudioParameterFloat*>  (get (ParamID::flex));
    p.formant    = dynamic_cast<AudioParameterFloat*>  (get (ParamID::formant));
    p.transpose  = dynamic_cast<AudioParameterInt*>    (get (ParamID::transpose));
    p.detune     = dynamic_cast<AudioParameterFloat*>  (get (ParamID::detune));
    p.vibDepth   = dynamic_cast<AudioParameterFloat*>  (get (ParamID::vibDepth));
    p.vibRate    = dynamic_cast<AudioParameterFloat*>  (get (ParamID::vibRate));
    p.mix        = dynamic_cast<AudioParameterFloat*>  (get (ParamID::mix));
    p.output     = dynamic_cast<AudioParameterFloat*>  (get (ParamID::output));
    p.midiTarget = dynamic_cast<AudioParameterBool*>   (get (ParamID::midiTarget));
    for (int i = 0; i < 12; ++i)
        p.remove[(size_t) i] = dynamic_cast<AudioParameterBool*> (apvts.getParameter (ParamID::noteRemove (i)));
}

bool TonalProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return out == AudioChannelSet::mono() || out == AudioChannelSet::stereo();
}

void TonalProcessor::prepareToPlay (double sampleRate, int)
{
    engine.setVoiceType ((tonal::VoiceType) p.voice->getIndex());
    engine.prepare (sampleRate, std::max (1, getTotalNumOutputChannels()));
    setLatencySamples (engine.getLatencySamples());
    latencyMs.store (roundToInt (1000.0 * engine.getLatencySamples() / sampleRate));
    midiNoteCount.fill (0);
    midiHeldMask.store (0);
}

void TonalProcessor::updateMidi (const MidiBuffer& midi)
{
    bool changed = false;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())
        {
            ++midiNoteCount[(size_t) m.getNoteNumber()];
            changed = true;
        }
        else if (m.isNoteOff())
        {
            auto& c = midiNoteCount[(size_t) m.getNoteNumber()];
            c = std::max (0, c - 1);
            changed = true;
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
        {
            midiNoteCount.fill (0);
            changed = true;
        }
    }

    if (changed)
    {
        tonal::NoteMask mask = 0;
        for (int n = 0; n < 128; ++n)
            if (midiNoteCount[(size_t) n] > 0)
                mask |= (tonal::NoteMask) (1u << (n % 12));
        midiHeldMask.store (mask);
    }
}

void TonalProcessor::runEngine (AudioBuffer<float>& buffer, MidiBuffer& midi, bool bypassed)
{
    ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    for (int c = numIn; c < numOut; ++c)
        buffer.clear (c, 0, buffer.getNumSamples());

    updateMidi (midi);

    const auto voice = (tonal::VoiceType) p.voice->getIndex();
    if (voice != engine.getVoiceType())
    {
        engine.setVoiceType (voice);
        setLatencySamples (engine.getLatencySamples());
        latencyMs.store (roundToInt (1000.0 * engine.getLatencySamples() / getSampleRate()));
    }

    settings.key            = p.key->getIndex();
    settings.scale          = p.scale->getIndex();
    settings.retuneMs       = p.retune->get();
    settings.humanize       = p.humanize->get() * 0.01f;
    settings.flex           = p.flex->get() * 0.01f;
    settings.formantSemis   = p.formant->get();
    settings.transposeSemis = (float) p.transpose->get();
    settings.detuneCents    = p.detune->get();
    settings.vibratoCents   = p.vibDepth->get();
    settings.vibratoRateHz  = p.vibRate->get();
    settings.mix            = bypassed ? 0.0f : p.mix->get() * 0.01f;
    settings.outputGain     = bypassed ? 1.0f : Decibels::decibelsToGain (p.output->get());
    settings.midiTarget     = p.midiTarget->get();
    settings.midiHeld       = midiHeldMask.load();

    tonal::NoteMask removed = 0;
    for (int i = 0; i < 12; ++i)
        if (p.remove[(size_t) i]->get())
            removed |= (tonal::NoteMask) (1u << i);
    settings.removed = removed;

    const int n = buffer.getNumSamples();
    const int nch = std::min (buffer.getNumChannels(), numOut);

    float inPk = 0.0f;
    for (int c = 0; c < nch; ++c) inPk = std::max (inPk, buffer.getMagnitude (c, 0, n));

    engine.process (buffer.getArrayOfWritePointers(), nch, n, settings);

    float outPk = 0.0f;
    for (int c = 0; c < nch; ++c) outPk = std::max (outPk, buffer.getMagnitude (c, 0, n));

    inputPeak.store (std::max (inputPeak.load(), inPk));
    outputPeak.store (std::max (outputPeak.load(), outPk));
}

void TonalProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    runEngine (buffer, midi, false);
}

void TonalProcessor::processBlockBypassed (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    // keep the latency constant while bypassed: the engine outputs the delayed dry signal
    runEngine (buffer, midi, true);
}

//==============================================================================
juce::StringArray TonalProcessor::getPresetNames()
{
    StringArray names;
    for (auto& pr : kPresets) names.add (pr.name);
    return names;
}

int TonalProcessor::getNumPrograms() { return (int) std::size (kPresets); }

const String TonalProcessor::getProgramName (int index)
{
    return isPositiveAndBelow (index, getNumPrograms()) ? String (kPresets[index].name) : String();
}

void TonalProcessor::setCurrentProgram (int index)
{
    if (! isPositiveAndBelow (index, getNumPrograms())) return;
    currentProgram = index;
    const auto& pr = kPresets[index];

    auto set = [] (RangedAudioParameter* param, float value)
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 (value));
        param->endChangeGesture();
    };

    set (p.retune, pr.retune);
    set (p.humanize, pr.humanize);
    set (p.flex, pr.flex);
    set (p.formant, pr.formant);
    set (p.transpose, (float) pr.transpose);
    set (p.detune, pr.detune);
    set (p.vibDepth, pr.vibDepth);
    set (p.vibRate, pr.vibRate);
    set (p.mix, pr.mix);
}

//==============================================================================
void TonalProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void TonalProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = ValueTree::fromXml (*xml);
            currentProgram = (int) tree.getProperty ("program", 0);
            apvts.replaceState (tree);
        }
}

AudioProcessorEditor* TonalProcessor::createEditor() { return new TonalEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TonalProcessor(); }
