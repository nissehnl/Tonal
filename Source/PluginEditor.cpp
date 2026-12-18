#include "PluginEditor.h"

using namespace juce;
using namespace tonal::ui;

namespace
{
    /** Small chevron button for stepping through presets. */
    class StepButton final : public Button
    {
    public:
        explicit StepButton (bool pointsRight) : Button (pointsRight ? "next" : "prev"), right (pointsRight)
        {
            setMouseCursor (MouseCursor::PointingHandCursor);
        }

        void paintButton (Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (down ? colours::raisedHi : (over ? colours::raisedHi : colours::raised));
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (colours::line (0.12f));
            g.drawRoundedRectangle (r, 4.0f, 1.0f);

            const auto c = r.getCentre();
            const float d = right ? 1.0f : -1.0f;
            Path p;
            p.startNewSubPath (c.x - 2.0f * d, c.y - 4.0f);
            p.lineTo (c.x + 2.0f * d, c.y);
            p.lineTo (c.x - 2.0f * d, c.y + 4.0f);
            g.setColour (over ? colours::fg : colours::muted);
            g.strokePath (p, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::rounded));
        }

    private:
        bool right;
    };
}

//==============================================================================
class TonalEditor::Content final : public Component
{
public:
    explicit Content (TonalProcessor& p)
        : proc (p),
          keyBox (p.apvts, ParamID::key, "Key"),
          scaleBox (p.apvts, ParamID::scale, "Scale"),
          voiceBox (p.apvts, ParamID::voice, "Input Type"),
          noteStrip (p),
          midiToggle (p.apvts, ParamID::midiTarget, "MIDI"),
          display (p),
          side (p, display),
          retune (p.apvts, ParamID::retune, "Retune Speed", true),
          humanize (p.apvts, ParamID::humanize, "Humanize"),
          flex (p.apvts, ParamID::flex, "Flex Tune"),
          formant (p.apvts, ParamID::formant, "Formant", false, true),
          transpose (p.apvts, ParamID::transpose, "Transpose", false, true),
          detune (p.apvts, ParamID::detune, "Detune", false, true),
          vibDepth (p.apvts, ParamID::vibDepth, "Depth"),
          vibRate (p.apvts, ParamID::vibRate, "Rate"),
          mix (p.apvts, ParamID::mix, "Mix"),
          output (p.apvts, ParamID::output, "Output")
    {
        for (Component* c : std::initializer_list<Component*> {
                 &keyBox, &scaleBox, &voiceBox, &noteStrip, &midiToggle, &display, &side, &presetBox, &prevButton, &nextButton,
                 &retune, &humanize, &flex, &formant, &transpose, &detune, &vibDepth, &vibRate, &mix, &output })
            addAndMakeVisible (c);

        presetBox.addItemList (TonalProcessor::getPresetNames(), 1);
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, dontSendNotification);
        presetBox.setTooltip ("Factory presets. Presets change the correction and character controls but keep key, scale and input type.");
        presetBox.onChange = [this]
        {
            const int idx = presetBox.getSelectedId() - 1;
            if (idx >= 0 && idx != proc.getCurrentProgram())
                proc.setCurrentProgram (idx);
        };
        prevButton.onClick = [this] { stepPreset (-1); };
        nextButton.onClick = [this] { stepPreset (+1); };

        keyBox.setTooltip ("Root note of the scale the voice is tuned to.");
        scaleBox.setTooltip ("Scale used for the correction targets. Choose Chromatic to snap to every semitone.");
        voiceBox.setTooltip ("Pitch range of the source. Narrower ranges track more reliably and have lower latency: "
                             "Soprano ~18 ms, Alto/Tenor ~33 ms, Low Male ~48 ms, Instrument ~58 ms.");
        midiToggle.setTooltip ("Use notes held on the plugin's MIDI input as correction targets (overrides the scale while notes are held).");

        retune.setTooltip ("How fast the pitch is pulled to the target note. 0 ms gives the hard, stepped 'robot' effect; "
                           "20-50 ms is a modern pop sound; 80+ ms is transparent and lets slides and vibrato through.");
        humanize.setTooltip ("Slows the correction down on sustained notes so long notes keep their natural movement while short notes still snap.");
        flex.setTooltip ("Leaves small deviations close to the note centre untouched, preserving natural intonation and expression.");
        formant.setTooltip ("Shifts the vocal formants (throat size) independently of pitch. Negative = darker/bigger, positive = brighter/smaller.");
        transpose.setTooltip ("Shifts the corrected voice by semitones, with formants preserved.");
        detune.setTooltip ("Fine offset of the output pitch in cents.");
        vibDepth.setTooltip ("Adds a synthetic vibrato that fades in on sustained notes.");
        vibRate.setTooltip ("Speed of the synthetic vibrato.");
        mix.setTooltip ("Blend between the latency-aligned dry signal and the corrected signal.");
        output.setTooltip ("Output level.");
    }

    void syncPreset()
    {
        const int id = proc.getCurrentProgram() + 1;
        if (presetBox.getSelectedId() != id)
            presetBox.setSelectedId (id, dontSendNotification);

        const int ms = proc.getLatencyMs();
        if (ms != shownLatency)
        {
            shownLatency = ms;
            repaint (latencyArea);
        }
    }

    void paint (Graphics& g) override
    {
        g.fillAll (colours::bg);

        // ---- header ----
        auto header = getLocalBounds().removeFromTop (64).reduced (24, 0);
        auto mark = header.removeFromLeft (260);
        g.setColour (colours::fg);
        g.setFont (Fonts::get().make (Weight::bold, 22.0f, 0.28f));
        g.drawText ("TONAL", mark.removeFromLeft (100).withTrimmedTop (2), Justification::centredLeft, false);
        g.setColour (colours::line (0.18f));
        g.drawVerticalLine (mark.getX() + 4, 24.0f, 42.0f);
        g.setFont (Fonts::get().make (Weight::medium, 12.5f));
        g.setColour (colours::muted);
        g.drawText ("Pitch Correction", mark.withTrimmedLeft (18), Justification::centredLeft, false);

        auto la = latencyRect;
        g.setFont (Fonts::get().caps (9.5f));
        g.setColour (colours::muted);
        g.drawText ("LATENCY", la.removeFromTop (la.getHeight() / 2), Justification::bottomRight, false);
        g.setFont (Fonts::get().make (Weight::medium, 12.5f));
        g.setColour (colours::fg.withAlpha (0.85f));
        g.drawText (String (shownLatency) + " ms", la, Justification::topRight, false);

        g.setColour (colours::line (0.08f));
        g.drawHorizontalLine (64, 0.0f, (float) getWidth());

        // ---- control deck ----
        auto deck = deckRect.toFloat();
        g.setColour (colours::panel);
        g.fillRoundedRectangle (deck, 6.0f);
        g.setColour (colours::line (0.08f));
        g.drawRoundedRectangle (deck.reduced (0.5f), 6.0f, 1.0f);

        for (auto& grp : groups)
        {
            g.setFont (Fonts::get().caps (9.5f));
            g.setColour (colours::dim);
            g.drawText (grp.name, grp.area.withHeight (14), Justification::centredLeft, false);
            g.setColour (colours::line (0.07f));
            const int textW = (int) GlyphArrangement::getStringWidth (g.getCurrentFont(), grp.name) + 10;
            g.drawHorizontalLine (grp.area.getY() + 7, (float) (grp.area.getX() + textW), (float) grp.area.getRight());
        }
        for (int x : separators)
        {
            g.setColour (colours::line (0.07f));
            g.drawVerticalLine (x, (float) deckRect.getY() + 18.0f, (float) deckRect.getBottom() - 18.0f);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();

        // header
        auto header = r.removeFromTop (64).reduced (24, 16);
        latencyRect = header.removeFromRight (70);
        latencyArea = latencyRect;
        header.removeFromRight (16);
        midiToggle.setBounds (header.removeFromRight (96).withSizeKeepingCentre (96, 30));
        auto presetArea = header.withSizeKeepingCentre (330, 32);
        prevButton.setBounds (presetArea.removeFromLeft (32));
        nextButton.setBounds (presetArea.removeFromRight (32));
        presetBox.setBounds (presetArea.reduced (6, 0));

        r.removeFromTop (16);
        auto area = r.reduced (24, 0);

        // key bar
        auto keyBar = area.removeFromTop (58);
        keyBox.setBounds (keyBar.removeFromLeft (112));
        keyBar.removeFromLeft (12);
        scaleBox.setBounds (keyBar.removeFromLeft (176));
        keyBar.removeFromLeft (12);
        voiceBox.setBounds (keyBar.removeFromLeft (140));
        keyBar.removeFromLeft (24);
        noteStrip.setBounds (keyBar.withTrimmedTop (18));

        area.removeFromTop (16);

        // control deck
        deckRect = area.removeFromBottom (178).withTrimmedBottom (20);
        area.removeFromBottom (16);

        // graph + side panel
        side.setBounds (area.removeFromRight (196));
        area.removeFromRight (12);
        display.setBounds (area);

        layoutDeck();
    }

private:
    struct Group { String name; Rectangle<int> area; };

    void layoutDeck()
    {
        groups.clear();
        separators.clear();
        auto d = deckRect.reduced (20, 14);

        constexpr int gapW = 24;                         // gap between groups (separator in the middle)
        const int u = (d.getWidth() - 3 * gapW - 8) * 10 / 106; // 9 small knobs + hero (1.6 units)
        const int heroW = u * 16 / 10;

        auto place = [&] (Knob& k, int w, int top = 26)
        {
            k.setBounds (d.removeFromLeft (w).withTrimmedTop (top).withTrimmedBottom (2));
        };
        auto gap = [&]
        {
            d.removeFromLeft (gapW / 2);
            separators.push_back (d.getX());
            d.removeFromLeft (gapW / 2);
        };

        groups.push_back ({ "CORRECTION", d.withWidth (heroW + 8 + 2 * u) });
        place (retune, heroW, 16);
        d.removeFromLeft (8);
        place (humanize, u);
        place (flex, u);
        gap();
        groups.push_back ({ "CHARACTER", d.withWidth (3 * u) });
        place (formant, u);
        place (transpose, u);
        place (detune, u);
        gap();
        groups.push_back ({ "VIBRATO", d.withWidth (2 * u) });
        place (vibDepth, u);
        place (vibRate, u);
        gap();
        groups.push_back ({ "OUTPUT", d });
        place (mix, d.getWidth() / 2);
        place (output, d.getWidth());
    }

    void stepPreset (int delta)
    {
        const int n = proc.getNumPrograms();
        proc.setCurrentProgram ((proc.getCurrentProgram() + delta + n) % n);
        syncPreset();
    }

    TonalProcessor& proc;
    ChoiceBox keyBox, scaleBox, voiceBox;
    NoteStrip noteStrip;
    PillToggle midiToggle;
    PitchDisplay display;
    PitchSidePanel side;
    ComboBox presetBox;
    StepButton prevButton { false }, nextButton { true };
    Knob retune, humanize, flex, formant, transpose, detune, vibDepth, vibRate, mix, output;

    Rectangle<int> deckRect, latencyRect, latencyArea;
    std::vector<Group> groups;
    std::vector<int> separators;
    int shownLatency = 0;
};

//==============================================================================
TonalEditor::TonalEditor (TonalProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);
    tooltips.setLookAndFeel (&lnf);
    content = std::make_unique<Content> (p);
    addAndMakeVisible (*content);

    setResizable (true, true);
    setResizeLimits (baseWidth * 3 / 4, baseHeight * 3 / 4, baseWidth * 2, baseHeight * 2);
    getConstrainer()->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);
    setSize (baseWidth, baseHeight);
    startTimerHz (10);
}

TonalEditor::~TonalEditor()
{
    tooltips.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void TonalEditor::paint (Graphics& g) { g.fillAll (colours::bg); }

void TonalEditor::resized()
{
    const float scale = (float) getWidth() / (float) baseWidth;
    content->setBounds (0, 0, baseWidth, baseHeight);
    content->setTransform (AffineTransform::scale (scale));
}

void TonalEditor::timerCallback() { content->syncPreset(); }
