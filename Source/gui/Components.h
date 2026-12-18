#pragma once

#include "Theme.h"
#include "../PluginProcessor.h"

namespace tonal::ui
{
    using namespace juce;
    using APVTS = AudioProcessorValueTreeState;

    //==========================================================================
    /** Rotary control with caption and live value read-out. */
    class Knob final : public Component, private AudioProcessorParameter::Listener, private AsyncUpdater
    {
    public:
        Knob (APVTS& state, const String& paramId, String caption, bool isHero = false, bool isBipolar = false)
            : param (*state.getParameter (paramId)), title (std::move (caption)), hero (isHero)
        {
            slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
            slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
            slider.setMouseDragSensitivity (hero ? 260 : 200);
            slider.setVelocityBasedMode (false);
            slider.getProperties().set ("hero", hero);
            slider.getProperties().set ("bipolar", isBipolar);
            slider.setPopupMenuEnabled (true);
            addAndMakeVisible (slider);

            attachment = std::make_unique<APVTS::SliderAttachment> (state, paramId, slider);
            slider.setDoubleClickReturnValue (true, (double) param.convertFrom0to1 (param.getDefaultValue()));
            param.addListener (this);
        }

        ~Knob() override { param.removeListener (this); }

        void setTooltip (const String& t) { slider.setTooltip (t); }

        void paint (Graphics& g) override
        {
            using namespace colours;
            auto r = getLocalBounds();
            g.setFont (Fonts::get().caps (hero ? 11.0f : 10.0f));
            g.setColour (muted);
            g.drawText (title.toUpperCase(), r.removeFromTop (18), Justification::centred, false);

            g.setFont (Fonts::get().make (hero ? Weight::semibold : Weight::medium, hero ? 15.0f : 13.0f));
            g.setColour (slider.isMouseOverOrDragging() || hero ? fg : fg.withAlpha (0.8f));
            g.drawText (param.getCurrentValueAsText(), r.removeFromBottom (20), Justification::centred, false);
        }

        void resized() override
        {
            auto r = getLocalBounds();
            r.removeFromTop (20);
            r.removeFromBottom (22);
            const int s = jmin (r.getWidth(), r.getHeight(), hero ? 86 : 50);
            slider.setBounds (r.withSizeKeepingCentre (s, s));
        }

    private:
        void parameterValueChanged (int, float) override { triggerAsyncUpdate(); }
        void parameterGestureChanged (int, bool) override {}
        void handleAsyncUpdate() override { repaint(); }

        RangedAudioParameter& param;
        Slider slider;
        std::unique_ptr<APVTS::SliderAttachment> attachment;
        String title;
        bool hero;
    };

    //==========================================================================
    /** Caption + combo box bound to a choice parameter. */
    class ChoiceBox final : public Component
    {
    public:
        ChoiceBox (APVTS& state, const String& paramId, String caption) : title (std::move (caption))
        {
            if (auto* c = dynamic_cast<AudioParameterChoice*> (state.getParameter (paramId)))
                box.addItemList (c->choices, 1);
            addAndMakeVisible (box);
            attachment = std::make_unique<APVTS::ComboBoxAttachment> (state, paramId, box);
        }

        void setTooltip (const String& t) { box.setTooltip (t); }

        void paint (Graphics& g) override
        {
            g.setFont (Fonts::get().caps (10.0f));
            g.setColour (colours::muted);
            g.drawText (title.toUpperCase(), getLocalBounds().removeFromTop (16), Justification::centredLeft, false);
        }

        void resized() override { box.setBounds (getLocalBounds().withTrimmedTop (18)); }

    private:
        String title;
        ComboBox box;
        std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
    };

    //==========================================================================
    /** Pill-shaped toggle bound to a bool parameter. */
    class PillToggle final : public Component, public SettableTooltipClient, private AudioProcessorParameter::Listener, private AsyncUpdater
    {
    public:
        PillToggle (APVTS& state, const String& paramId, String text)
            : param (*state.getParameter (paramId)), label (std::move (text))
        {
            param.addListener (this);
            setMouseCursor (MouseCursor::PointingHandCursor);
        }
        ~PillToggle() override { param.removeListener (this); }

        void paint (Graphics& g) override
        {
            using namespace colours;
            const bool on = param.getValue() > 0.5f;
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            const float rad = r.getHeight() * 0.5f;
            if (on)
            {
                g.setColour (fg);
                g.fillRoundedRectangle (r, rad);
            }
            else
            {
                g.setColour (isMouseOver() ? raisedHi : raised);
                g.fillRoundedRectangle (r, rad);
                g.setColour (line (0.14f));
                g.drawRoundedRectangle (r, rad, 1.0f);
            }
            // status dot
            const float d = 6.0f;
            g.setColour (on ? accent : dim);
            g.fillEllipse (r.getX() + 11.0f, r.getCentreY() - d * 0.5f, d, d);

            g.setColour (on ? bg : fg.withAlpha (0.85f));
            g.setFont (Fonts::get().caps (10.5f));
            g.drawText (label.toUpperCase(), r.withTrimmedLeft (22.0f), Justification::centred, false);
        }

        void mouseUp (const MouseEvent& e) override
        {
            if (! getLocalBounds().contains (e.getPosition())) return;
            param.beginChangeGesture();
            param.setValueNotifyingHost (param.getValue() > 0.5f ? 0.0f : 1.0f);
            param.endChangeGesture();
        }
        void mouseEnter (const MouseEvent&) override { repaint(); }
        void mouseExit (const MouseEvent&) override { repaint(); }

    private:
        void parameterValueChanged (int, float) override { triggerAsyncUpdate(); }
        void parameterGestureChanged (int, bool) override {}
        void handleAsyncUpdate() override { repaint(); }

        RangedAudioParameter& param;
        String label;
    };

    //==========================================================================
    /** The twelve pitch classes: shows the active scale, click a note to remove/restore it. */
    class NoteStrip final : public Component, public SettableTooltipClient, private Timer
    {
    public:
        explicit NoteStrip (TonalProcessor& p) : proc (p)
        {
            setTooltip ("Notes of the selected key and scale. Click a note to remove it from (or restore it to) "
                        "the correction targets. Held MIDI notes are outlined when MIDI targeting is active.");
            startTimerHz (20);
        }

        void paint (Graphics& g) override
        {
            using namespace colours;
            const auto inScale = scaleMask (keyIndex(), scaleIndex());
            const auto midi = proc.getMidiHeldMask();
            const bool midiMode = proc.apvts.getRawParameterValue (ParamID::midiTarget)->load() > 0.5f;

            for (int i = 0; i < 12; ++i)
            {
                auto r = cellBounds (i).toFloat().reduced (2.0f, 0.0f);
                const bool member = maskHas (inScale, i);
                const bool removed = isRemoved (i);
                const bool active = member && ! removed;
                const bool sharp = String (kNoteNames[i]).containsChar ('#');
                const bool flats = prefersFlats (keyIndex(), scaleIndex());
                const bool hover = hoverIndex == i && member;
                const float rad = 5.0f;

                if (active)
                {
                    g.setColour (hover ? fg.brighter (0.1f) : fg);
                    g.fillRoundedRectangle (r, rad);
                }
                else
                {
                    g.setColour (member && hover ? raisedHi : (sharp ? panel : raised));
                    g.fillRoundedRectangle (r, rad);
                    g.setColour (line (member ? 0.20f : 0.07f));
                    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
                }

                if (midiMode && maskHas (midi, i))
                {
                    g.setColour (accent);
                    g.drawRoundedRectangle (r.reduced (1.0f), rad, 2.0f);
                }

                // key root marker
                if (i == keyIndex())
                {
                    g.setColour (active ? bg.withAlpha (0.55f) : muted);
                    g.fillEllipse (r.getCentreX() - 2.0f, r.getBottom() - 9.0f, 4.0f, 4.0f);
                }

                g.setFont (Fonts::get().make (Weight::semibold, 13.5f));
                g.setColour (active ? bg : (member ? muted : dim));
                g.drawText (noteName (i, flats), r.withTrimmedBottom (4.0f), Justification::centred, false);

                if (removed && member)
                {
                    g.setColour (muted);
                    g.drawLine (r.getX() + 8.0f, r.getBottom() - 8.0f, r.getRight() - 8.0f, r.getY() + 8.0f, 1.2f);
                }
            }
        }

        void mouseMove (const MouseEvent& e) override { setHover (indexAt (e.getPosition())); }
        void mouseExit (const MouseEvent&) override { setHover (-1); }

        void mouseUp (const MouseEvent& e) override
        {
            const int i = indexAt (e.getPosition());
            if (i < 0 || ! maskHas (scaleMask (keyIndex(), scaleIndex()), i)) return;
            auto* prm = proc.apvts.getParameter (ParamID::noteRemove (i));
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->getValue() > 0.5f ? 0.0f : 1.0f);
            prm->endChangeGesture();
        }

    private:
        int keyIndex() const   { return (int) proc.apvts.getRawParameterValue (ParamID::key)->load(); }
        int scaleIndex() const { return (int) proc.apvts.getRawParameterValue (ParamID::scale)->load(); }
        bool isRemoved (int i) const { return proc.apvts.getRawParameterValue (ParamID::noteRemove (i))->load() > 0.5f; }

        Rectangle<int> cellBounds (int i) const
        {
            const float w = (float) getWidth() / 12.0f;
            return Rectangle<float> (w * (float) i, 0.0f, w, (float) getHeight()).toNearestInt();
        }

        int indexAt (Point<int> p) const
        {
            if (! getLocalBounds().contains (p)) return -1;
            return jlimit (0, 11, (int) ((float) p.x / ((float) getWidth() / 12.0f)));
        }

        void setHover (int i)
        {
            if (i == hoverIndex) return;
            hoverIndex = i;
            const bool clickable = i >= 0 && maskHas (scaleMask (keyIndex(), scaleIndex()), i);
            setMouseCursor (clickable ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
            repaint();
        }

        void timerCallback() override
        {
            uint32_t sig = (uint32_t) keyIndex() | ((uint32_t) scaleIndex() << 4) | ((uint32_t) proc.getMidiHeldMask() << 9);
            for (int i = 0; i < 12; ++i) sig = sig * 31u + (isRemoved (i) ? 1u : 0u);
            sig = sig * 31u + (proc.apvts.getRawParameterValue (ParamID::midiTarget)->load() > 0.5f ? 7u : 3u);
            if (sig != lastSig) { lastSig = sig; repaint(); }
        }

        TonalProcessor& proc;
        int hoverIndex = -1;
        uint32_t lastSig = 0;
    };
}
