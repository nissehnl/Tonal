#pragma once

#include "Theme.h"
#include "../PluginProcessor.h"

namespace tonal::ui
{
    using namespace juce;

    //==========================================================================
    /** Scrolling piano-roll style graph of detected (input) and corrected (output) pitch. */
    class PitchDisplay final : public Component, private Timer
    {
    public:
        explicit PitchDisplay (TonalProcessor& p) : proc (p)
        {
            history.resize (kCapacity);
            startTimerHz (60);
            setOpaque (false);
        }

        const PitchFrame& latest() const noexcept { return lastFrame; }
        bool hasRecentVoice() const noexcept { return framesSinceVoiced < 40; }
        const PitchFrame& lastVoicedFrame() const noexcept { return lastVoiced; }

        void paint (Graphics& g) override
        {
            using namespace colours;
            auto bounds = getLocalBounds().toFloat();
            g.setColour (panel);
            g.fillRoundedRectangle (bounds, 6.0f);

            auto plot = bounds.reduced (1.0f);
            auto gutter = plot.removeFromLeft (46.0f);
            plot.removeFromRight (8.0f);
            plotArea = plot;

            const float lo = viewCentre - kSpan * 0.5f, hi = viewCentre + kSpan * 0.5f;
            auto yFor = [&] (float midi) { return jmap (midi, lo, hi, plot.getBottom() - 6.0f, plot.getY() + 6.0f); };

            const auto key = (int) proc.apvts.getRawParameterValue (ParamID::key)->load();
            const auto scl = (int) proc.apvts.getRawParameterValue (ParamID::scale)->load();
            NoteMask allowed = scaleMask (key, scl);
            for (int i = 0; i < 12; ++i)
                if (proc.apvts.getRawParameterValue (ParamID::noteRemove (i))->load() > 0.5f)
                    allowed = (NoteMask) (allowed & ~(1u << i));
            const bool midiMode = proc.apvts.getRawParameterValue (ParamID::midiTarget)->load() > 0.5f;
            if (midiMode && proc.getMidiHeldMask() != 0) allowed = proc.getMidiHeldMask();

            const float target = hasRecentVoice() ? lastVoiced.targetMidi : -1.0f;
            const bool flats = prefersFlats (key, scl);

            g.saveState();
            g.reduceClipRegion (getLocalBounds().reduced (1));

            // target lane
            if (target >= 0.0f)
            {
                const float y0 = yFor (target + 0.5f), y1 = yFor (target - 0.5f);
                g.setColour (accent.withAlpha (0.07f));
                g.fillRect (Rectangle<float> (plot.getX(), y0, plot.getWidth(), y1 - y0));
            }

            // note lanes + labels
            for (int n = (int) std::floor (lo); n <= (int) std::ceil (hi); ++n)
            {
                const float y = yFor ((float) n);
                if (y < plot.getY() - 2.0f || y > plot.getBottom() + 2.0f) continue;
                const bool on = maskHas (allowed, n);
                const bool isTarget = target >= 0.0f && std::abs ((float) n - target) < 0.01f;
                g.setColour (line (isTarget ? 0.28f : (on ? 0.11f : 0.035f)));
                g.drawHorizontalLine ((int) std::round (y), plot.getX(), plot.getRight());

                if ((on || n % 12 == 0) && y > plot.getY() + 8.0f && y < plot.getBottom() - 8.0f)
                {
                    const String name = String (noteName (n, flats)) + String (n / 12 - 1);
                    g.setFont (Fonts::get().make (isTarget ? Weight::semibold : Weight::medium, 11.0f));
                    g.setColour (isTarget ? fg : (on ? muted : dim));
                    g.drawText (name, gutter.withY (y - 8.0f).withHeight (16.0f).reduced (8.0f, 0.0f),
                                Justification::centredRight, false);
                }
            }

            // time grid (1 s)
            const float pxPerFrame = plot.getWidth() / (float) kVisibleFrames;
            const double offset = std::fmod ((double) totalFrames, kFramesPerSecond);
            for (int s = 0; s <= (int) (kVisibleFrames / kFramesPerSecond) + 1; ++s)
            {
                const float x = plot.getRight() - (float) (offset + s * kFramesPerSecond) * pxPerFrame;
                if (x < plot.getX()) break;
                g.setColour (line (0.035f));
                g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
            }

            // curves
            Path inPath, outPath;
            buildPaths (inPath, outPath, plot, yFor, pxPerFrame);
            g.setColour (fg.withAlpha (0.38f));
            g.strokePath (inPath, PathStrokeType (1.4f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (accent.withAlpha (0.18f));
            g.strokePath (outPath, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (accent);
            g.strokePath (outPath, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));

            // left fade
            g.setGradientFill (ColourGradient (panel, plot.getX(), 0.0f, panel.withAlpha (0.0f), plot.getX() + 60.0f, 0.0f, false));
            g.fillRect (plot.withWidth (60.0f));
            g.restoreState();

            // gutter separator + legend
            g.setColour (line (0.08f));
            g.drawVerticalLine ((int) gutter.getRight(), plot.getY() + 6.0f, plot.getBottom() - 6.0f);

            auto legend = plot.reduced (12.0f, 10.0f).removeFromTop (14.0f);
            g.setFont (Fonts::get().caps (9.5f));
            auto drawKey = [&] (Colour c, const String& t)
            {
                const float w = GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 22.0f;
                auto r = legend.removeFromRight (w);
                g.setColour (c);
                g.fillRoundedRectangle (r.getX(), r.getCentreY() - 1.0f, 12.0f, 2.0f, 1.0f);
                g.setColour (muted);
                g.drawText (t, r.withTrimmedLeft (18.0f), Justification::centredLeft, false);
                legend.removeFromRight (14.0f);
            };
            drawKey (accent, "OUTPUT");
            drawKey (fg.withAlpha (0.45f), "INPUT");

            g.setColour (line (0.08f));
            g.drawRoundedRectangle (bounds.reduced (0.5f), 6.0f, 1.0f);
        }

    private:
        static constexpr int kCapacity = 4096;
        static constexpr double kFramesPerSecond = 1.0 / 0.0027;
        static constexpr int kVisibleFrames = (int) (5.0 * kFramesPerSecond);
        static constexpr float kSpan = 15.0f;

        template <typename YFn>
        void buildPaths (Path& inPath, Path& outPath, Rectangle<float> plot, YFn&& yFor, float pxPerFrame) const
        {
            bool inOpen = false, outOpen = false;
            const int n = (int) std::min<uint64_t> ((uint64_t) kVisibleFrames, totalFrames);
            for (int i = n - 1; i >= 0; --i)
            {
                const auto& f = history[(size_t) ((totalFrames - 1 - (uint64_t) i) % kCapacity)];
                const float x = plot.getRight() - (float) i * pxPerFrame;
                if (! f.voiced) { inOpen = outOpen = false; continue; }

                const float yi = yFor (f.inputMidi), yo = yFor (f.outputMidi);
                if (inOpen) inPath.lineTo (x, yi); else { inPath.startNewSubPath (x, yi); inOpen = true; }
                if (outOpen) outPath.lineTo (x, yo); else { outPath.startNewSubPath (x, yo); outOpen = true; }
            }
        }

        void timerCallback() override
        {
            bool any = false;
            proc.getFrameQueue().drain ([&] (const PitchFrame& f)
            {
                history[(size_t) (totalFrames % kCapacity)] = f;
                ++totalFrames;
                lastFrame = f;
                if (f.voiced) { lastVoiced = f; framesSinceVoiced = 0; }
                else ++framesSinceVoiced;
                any = true;
            });

            // follow the singer smoothly
            if (hasRecentVoice())
            {
                const float wanted = 0.5f * (lastVoiced.inputMidi + lastVoiced.outputMidi);
                if (std::abs (wanted - viewCentre) > kSpan * 0.32f || ! centreInitialised)
                {
                    viewTarget = wanted;
                    centreInitialised = true;
                }
            }
            viewCentre += (viewTarget - viewCentre) * 0.08f;

            if (any || std::abs (viewTarget - viewCentre) > 0.01f)
                repaint();
        }

        TonalProcessor& proc;
        std::vector<PitchFrame> history;
        uint64_t totalFrames = 0;
        PitchFrame lastFrame, lastVoiced;
        int framesSinceVoiced = 1000;
        float viewCentre = 60.0f, viewTarget = 60.0f;
        bool centreInitialised = false;
        Rectangle<float> plotArea;
    };

    //==========================================================================
    /** Current note, deviation, correction meter and I/O meters. */
    class PitchSidePanel final : public Component, private Timer
    {
    public:
        PitchSidePanel (TonalProcessor& p, PitchDisplay& d) : proc (p), display (d) { startTimerHz (30); }

        void paint (Graphics& g) override
        {
            using namespace colours;
            auto bounds = getLocalBounds().toFloat();
            g.setColour (panel);
            g.fillRoundedRectangle (bounds, 6.0f);
            g.setColour (line (0.08f));
            g.drawRoundedRectangle (bounds.reduced (0.5f), 6.0f, 1.0f);

            auto r = bounds.reduced (16.0f, 14.0f);
            const bool live = display.hasRecentVoice();
            const auto& f = display.lastVoicedFrame();

            // ---- detected note ----
            g.setFont (Fonts::get().caps (9.5f));
            g.setColour (muted);
            g.drawText ("PITCH", r.removeFromTop (14.0f), Justification::centredLeft, false);

            String note = "--", cents = " ";
            if (live)
            {
                const int nearest = (int) std::lround (f.inputMidi);
                const bool flats = prefersFlats ((int) proc.apvts.getRawParameterValue (ParamID::key)->load(),
                                                 (int) proc.apvts.getRawParameterValue (ParamID::scale)->load());
                note = String (noteName (nearest, flats)) + String (nearest / 12 - 1);
                const int dev = (int) std::lround ((f.inputMidi - (float) nearest) * 100.0f);
                cents = (dev > 0 ? "+" : (dev < 0 ? "-" : "")) + String (std::abs (dev)) + " ct";
            }
            auto noteRow = r.removeFromTop (44.0f);
            g.setFont (Fonts::get().make (Weight::semibold, 34.0f, -0.02f));
            g.setColour (live ? fg : dim);
            g.drawText (note, noteRow, Justification::centredLeft, false);
            g.setFont (Fonts::get().make (Weight::medium, 13.0f));
            g.setColour (muted);
            g.drawText (cents, noteRow, Justification::bottomRight, false);

            r.removeFromTop (16.0f);

            // ---- correction meter ----
            g.setFont (Fonts::get().caps (9.5f));
            g.setColour (muted);
            auto capRow = r.removeFromTop (14.0f);
            g.drawText ("CORRECTION", capRow, Justification::centredLeft, false);
            g.setFont (Fonts::get().make (Weight::medium, 11.0f));
            g.drawText ((corrShown > 0.5f ? "+" : "") + String (roundToInt (corrShown)) + " ct", capRow, Justification::centredRight, false);
            r.removeFromTop (8.0f);

            auto bar = r.removeFromTop (10.0f);
            g.setColour (raised);
            g.fillRoundedRectangle (bar, 3.0f);
            for (int i = -4; i <= 4; ++i)
            {
                const float x = bar.getCentreX() + bar.getWidth() * 0.5f * (float) i / 4.0f;
                g.setColour (line (i == 0 ? 0.35f : 0.10f));
                g.drawVerticalLine ((int) x, bar.getY() - (i == 0 ? 3.0f : 0.0f), bar.getBottom() + (i == 0 ? 3.0f : 0.0f));
            }
            const float frac = jlimit (-1.0f, 1.0f, corrShown / 100.0f);
            if (std::abs (frac) > 0.003f)
            {
                const float x0 = bar.getCentreX(), x1 = x0 + frac * bar.getWidth() * 0.5f;
                g.setColour (accent);
                g.fillRoundedRectangle (Rectangle<float> (jmin (x0, x1), bar.getY() + 2.0f, std::abs (x1 - x0), bar.getHeight() - 4.0f), 2.0f);
            }
            auto scaleRow = r.removeFromTop (16.0f);
            g.setFont (Fonts::get().make (Weight::regular, 9.5f));
            g.setColour (dim);
            g.drawText ("-100", scaleRow, Justification::bottomLeft, false);
            g.drawText ("0", scaleRow, Justification::centredBottom, false);
            g.drawText ("+100", scaleRow, Justification::bottomRight, false);

            r.removeFromTop (18.0f);

            // ---- I/O meters ----
            auto meters = r;
            const float colW = (meters.getWidth() - 16.0f) * 0.5f;
            drawMeter (g, meters.removeFromLeft (colW), "IN", inDb);
            meters.removeFromLeft (16.0f);
            drawMeter (g, meters.removeFromLeft (colW), "OUT", outDb);
        }

    private:
        void drawMeter (Graphics& g, Rectangle<float> r, const String& name, float db)
        {
            using namespace colours;
            g.setFont (Fonts::get().caps (9.5f));
            g.setColour (muted);
            g.drawText (name, r.removeFromTop (14.0f), Justification::centredLeft, false);
            auto val = r.removeFromBottom (16.0f);
            g.setFont (Fonts::get().make (Weight::medium, 11.0f));
            g.setColour (db > -0.1f ? accent : muted);
            g.drawText (db <= -59.0f ? String ("-inf") : String (db, 1), val, Justification::centredLeft, false);
            r.removeFromTop (6.0f);
            r.removeFromBottom (6.0f);

            auto track = r.withWidth (6.0f);
            g.setColour (raised);
            g.fillRoundedRectangle (track, 3.0f);
            const float norm = jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
            auto fill = track.withTop (track.getBottom() - track.getHeight() * norm);
            g.setColour (db > -0.1f ? accent : fg.withAlpha (0.85f));
            g.fillRoundedRectangle (fill, 3.0f);

            // scale ticks
            g.setFont (Fonts::get().make (Weight::regular, 9.0f));
            for (int t : { 0, -6, -12, -24, -48 })
            {
                const float y = track.getBottom() - track.getHeight() * (float) (t + 60) / 60.0f;
                g.setColour (line (0.12f));
                g.drawHorizontalLine ((int) y, track.getRight() + 3.0f, track.getRight() + 7.0f);
                g.setColour (dim);
                g.drawText (String (t), Rectangle<float> (track.getRight() + 9.0f, y - 6.0f, 30.0f, 12.0f), Justification::centredLeft, false);
            }
        }

        void timerCallback() override
        {
            auto toDb = [] (float v) { return v > 1.0e-6f ? Decibels::gainToDecibels (v, -60.0f) : -60.0f; };
            const float in = toDb (proc.inputPeak.exchange (0.0f));
            const float out = toDb (proc.outputPeak.exchange (0.0f));
            inDb  = in  > inDb  ? in  : jmax (-60.0f, inDb  - 1.2f);
            outDb = out > outDb ? out : jmax (-60.0f, outDb - 1.2f);
            const float target = display.hasRecentVoice() ? display.lastVoicedFrame().correction * 100.0f : 0.0f;
            corrShown += (target - corrShown) * 0.35f;
            repaint();
        }

        TonalProcessor& proc;
        PitchDisplay& display;
        float inDb = -60.0f, outDb = -60.0f, corrShown = 0.0f;
    };
}
