#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

namespace tonal::ui
{
    using namespace juce;

    namespace colours
    {
        inline const Colour bg       { 0xff121211 };
        inline const Colour panel    { 0xff191917 };
        inline const Colour raised   { 0xff21211e };
        inline const Colour raisedHi { 0xff2a2a26 };
        inline const Colour fg       { 0xffe9e7df };
        inline const Colour muted    { 0xff8e8d85 };
        inline const Colour dim      { 0xff5a5952 };
        inline const Colour accent   { 0xffe0735f };
        inline Colour line (float a = 0.10f) { return fg.withAlpha (a); }
    }

    enum class Weight { regular, medium, semibold, bold };

    class Fonts
    {
    public:
        static Fonts& get()
        {
            static Fonts f;
            return f;
        }

        Font make (Weight w, float height, float kerning = 0.0f) const
        {
            Typeface::Ptr tf = regular;
            switch (w)
            {
                case Weight::regular:  tf = regular; break;
                case Weight::medium:   tf = medium; break;
                case Weight::semibold: tf = semibold; break;
                case Weight::bold:     tf = bold; break;
            }
            return Font (FontOptions (tf).withHeight (height).withKerningFactor (kerning));
        }

        /** Small capitals style label: uppercase, tracked out. */
        Font caps (float height = 10.5f) const { return make (Weight::semibold, height, 0.12f); }

        Typeface::Ptr regular, medium, semibold, bold;

    private:
        Fonts()
        {
            regular  = Typeface::createSystemTypefaceFor (BinaryData::InterRegular_ttf,  BinaryData::InterRegular_ttfSize);
            medium   = Typeface::createSystemTypefaceFor (BinaryData::InterMedium_ttf,   BinaryData::InterMedium_ttfSize);
            semibold = Typeface::createSystemTypefaceFor (BinaryData::InterSemiBold_ttf, BinaryData::InterSemiBold_ttfSize);
            bold     = Typeface::createSystemTypefaceFor (BinaryData::InterBold_ttf,     BinaryData::InterBold_ttfSize);
        }
    };

    //==========================================================================
    class TonalLookAndFeel final : public LookAndFeel_V4
    {
    public:
        TonalLookAndFeel()
        {
            using namespace colours;
            setDefaultSansSerifTypeface (Fonts::get().regular);

            setColour (ResizableWindow::backgroundColourId, bg);
            setColour (PopupMenu::backgroundColourId, raised);
            setColour (PopupMenu::textColourId, fg);
            setColour (PopupMenu::highlightedBackgroundColourId, raisedHi);
            setColour (PopupMenu::highlightedTextColourId, fg);
            setColour (PopupMenu::headerTextColourId, muted);
            setColour (ComboBox::textColourId, fg);
            setColour (ComboBox::backgroundColourId, raised);
            setColour (ComboBox::outlineColourId, line (0.12f));
            setColour (ComboBox::arrowColourId, muted);
            setColour (TooltipWindow::backgroundColourId, raised);
            setColour (TooltipWindow::textColourId, fg);
            setColour (TooltipWindow::outlineColourId, line (0.15f));
            setColour (Label::textColourId, fg);
        }

        // ---- rotary ---------------------------------------------------------
        void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                               float startAngle, float endAngle, Slider& s) override
        {
            using namespace colours;
            const bool hero    = (bool) s.getProperties().getWithDefault ("hero", false);
            const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
            const bool hot     = s.isMouseOverOrDragging();

            auto area = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
            const float size = jmin (area.getWidth(), area.getHeight());
            const auto c = area.getCentre();
            const float rArc = size * 0.5f - (hero ? 7.0f : 3.0f);
            const float arcW = hero ? 3.0f : 2.0f;

            // tick marks (hero only)
            if (hero)
            {
                for (int i = 0; i <= 10; ++i)
                {
                    const float a = startAngle + (endAngle - startAngle) * (float) i / 10.0f;
                    const float r0 = rArc + 4.0f, r1 = rArc + (i % 5 == 0 ? 8.0f : 6.0f);
                    g.setColour (line (i % 5 == 0 ? 0.35f : 0.18f));
                    g.drawLine (c.x + r0 * std::sin (a), c.y - r0 * std::cos (a),
                                c.x + r1 * std::sin (a), c.y - r1 * std::cos (a), 1.0f);
                }
            }

            // track
            Path track;
            track.addCentredArc (c.x, c.y, rArc, rArc, 0.0f, startAngle, endAngle, true);
            g.setColour (line (0.10f));
            g.strokePath (track, PathStrokeType (arcW, PathStrokeType::curved, PathStrokeType::rounded));

            // value arc
            const float valueAngle = startAngle + pos * (endAngle - startAngle);
            const float fromAngle = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
            if (std::abs (valueAngle - fromAngle) > 0.001f)
            {
                Path arc;
                arc.addCentredArc (c.x, c.y, rArc, rArc, 0.0f, jmin (fromAngle, valueAngle), jmax (fromAngle, valueAngle), true);
                g.setColour (hero ? accent : fg.withAlpha (hot ? 1.0f : 0.85f));
                g.strokePath (arc, PathStrokeType (arcW, PathStrokeType::curved, PathStrokeType::rounded));
            }

            // body
            const float rBody = rArc - (hero ? 9.0f : 6.0f);
            g.setColour (raised);
            g.fillEllipse (c.x - rBody, c.y - rBody, rBody * 2.0f, rBody * 2.0f);
            g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.05f), c.x, c.y - rBody,
                                               Colours::transparentWhite, c.x, c.y + rBody, false));
            g.fillEllipse (c.x - rBody, c.y - rBody, rBody * 2.0f, rBody * 2.0f);
            g.setColour (line (hot ? 0.22f : 0.12f));
            g.drawEllipse (c.x - rBody, c.y - rBody, rBody * 2.0f, rBody * 2.0f, 1.0f);

            // pointer
            const float p0 = rBody * 0.35f, p1 = rBody * 0.82f;
            g.setColour (fg);
            g.drawLine (c.x + p0 * std::sin (valueAngle), c.y - p0 * std::cos (valueAngle),
                        c.x + p1 * std::sin (valueAngle), c.y - p1 * std::cos (valueAngle), hero ? 2.5f : 2.0f);
        }

        // ---- combo box ----------------------------------------------------------
        void drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box) override
        {
            using namespace colours;
            auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
            g.setColour (box.isMouseOver (true) ? raisedHi : raised);
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (line (box.hasKeyboardFocus (true) ? 0.25f : 0.12f));
            g.drawRoundedRectangle (r, 4.0f, 1.0f);

            // chevron
            const float cx = (float) w - 14.0f, cy = (float) h * 0.5f;
            Path p;
            p.startNewSubPath (cx - 4.0f, cy - 2.0f);
            p.lineTo (cx, cy + 2.0f);
            p.lineTo (cx + 4.0f, cy - 2.0f);
            g.setColour (muted);
            g.strokePath (p, PathStrokeType (1.4f, PathStrokeType::curved, PathStrokeType::rounded));
        }

        Font getComboBoxFont (ComboBox&) override { return Fonts::get().make (Weight::medium, 13.5f); }

        void positionComboBoxText (ComboBox& box, Label& label) override
        {
            label.setBounds (1, 1, box.getWidth() - 26, box.getHeight() - 2);
            label.setFont (getComboBoxFont (box));
            label.setJustificationType (Justification::centredLeft);
            label.setBorderSize (BorderSize<int> (0, 10, 0, 0));
        }

        // ---- popup menu --------------------------------------------------------
        Font getPopupMenuFont() override { return Fonts::get().make (Weight::regular, 14.0f); }

        void drawPopupMenuBackground (Graphics& g, int w, int h) override
        {
            g.fillAll (colours::raised);
            g.setColour (colours::line (0.14f));
            g.drawRect (0, 0, w, h, 1);
        }

        void drawPopupMenuItem (Graphics& g, const Rectangle<int>& area, bool isSeparator, bool isActive,
                                bool isHighlighted, bool isTicked, bool hasSubMenu, const String& text,
                                const String& shortcut, const Drawable* icon, const Colour* textColour) override
        {
            using namespace colours;
            if (isSeparator)
            {
                g.setColour (line (0.10f));
                g.fillRect (area.reduced (8, 0).withHeight (1).withY (area.getCentreY()));
                return;
            }
            auto r = area.reduced (4, 1);
            if (isHighlighted && isActive)
            {
                g.setColour (raisedHi);
                g.fillRoundedRectangle (r.toFloat(), 3.0f);
            }
            if (isTicked)
            {
                g.setColour (accent);
                g.fillEllipse ((float) r.getX() + 8.0f, (float) r.getCentreY() - 3.0f, 6.0f, 6.0f);
            }
            g.setColour (isActive ? (isTicked ? fg : fg.withAlpha (0.88f)) : dim);
            g.setFont (getPopupMenuFont());
            g.drawText (text, r.withTrimmedLeft (24), Justification::centredLeft, true);
            ignoreUnused (hasSubMenu, shortcut, icon, textColour);
        }

        void getIdealPopupMenuItemSize (const String& text, bool isSeparator, int standardHeight, int& w, int& h) override
        {
            LookAndFeel_V4::getIdealPopupMenuItemSize (text, isSeparator, standardHeight, w, h);
            if (! isSeparator) h = 26;
            w += 16;
        }

        int getPopupMenuBorderSize() override { return 4; }

        // ---- tooltip -------------------------------------------------------------
        void drawTooltip (Graphics& g, const String& text, int w, int h) override
        {
            g.fillAll (colours::raised);
            g.setColour (colours::line (0.16f));
            g.drawRect (0, 0, w, h, 1);
            g.setColour (colours::fg);
            g.setFont (Fonts::get().make (Weight::regular, 13.0f));
            g.drawFittedText (text, Rectangle<int> (w, h).reduced (10, 6), Justification::centredLeft, 4);
        }

        Rectangle<int> getTooltipBounds (const String& text, Point<int> pos, Rectangle<int> parent) override
        {
            const auto f = Fonts::get().make (Weight::regular, 13.0f);
            const int w = jmin (320, (int) GlyphArrangement::getStringWidth (f, text) + 24);
            AttributedString as; as.append (text, f);
            TextLayout tl; tl.createLayout (as, (float) w - 20.0f);
            const int h = (int) tl.getHeight() + 14;
            return Rectangle<int> (pos.x - w / 2, pos.y + 18, w, h).constrainedWithin (parent);
        }
    };
}
