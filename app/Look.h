#pragma once
// R3PL1C4's touches on the shared SWTD AUDIO look: rose for the target, ice white for you, Fira Sans everywhere.
// Fonts live in a SharedResourcePointer: made with the first window, freed with the last (no statics that
// outlive the plugin, so hosts never hang when the plugin closes).

#include <BinaryData.h>

#include "SwtdTheme.h"

namespace r3::ui
{
    namespace c
    {
        inline const juce::Colour rose      { 0xffff6fae };   // the target, the product colour
        inline const juce::Colour roseSoft  { 0xffffc4de };
        inline const juce::Colour roseWell  { 0xff2b1421 };
        inline const juce::Colour roseEdge  { 0xff7c3157 };
        inline const juce::Colour roseDim   { 0xff9b4c73 };
        inline const juce::Colour you       { 0xffdfe7ef };   // your attempt
        inline const juce::Colour youDim    { 0xff8d99a6 };
        inline const juce::Colour grid      { 0xff22262b };
        inline const juce::Colour gold      { 0xffffc857 };   // stars
    }

    struct FontSet
    {
        juce::Typeface::Ptr regular, semi, bold, mono;
        FontSet()
        {
            regular = juce::Typeface::createSystemTypefaceFor (BinaryData::FiraSansRegular_ttf, BinaryData::FiraSansRegular_ttfSize);
            semi    = juce::Typeface::createSystemTypefaceFor (BinaryData::FiraSansSemiBold_ttf, BinaryData::FiraSansSemiBold_ttfSize);
            bold    = juce::Typeface::createSystemTypefaceFor (BinaryData::FiraSansBold_ttf, BinaryData::FiraSansBold_ttfSize);
            mono    = juce::Typeface::createSystemTypefaceFor (BinaryData::DejaVuSansMono_ttf, BinaryData::DejaVuSansMono_ttfSize);
        }
    };

    // One place for the text size: every font goes through here.
    inline constexpr float printScale = 1.0f;

    struct Fonts
    {
        juce::SharedResourcePointer<FontSet> set;
        juce::Font text (float h) const  { return juce::Font (juce::FontOptions (set->regular).withHeight (h * printScale)); }
        juce::Font semi (float h) const  { return juce::Font (juce::FontOptions (set->semi).withHeight (h * printScale)); }
        juce::Font bold (float h) const  { return juce::Font (juce::FontOptions (set->bold).withHeight (h * printScale)); }
        juce::Font mono (float h) const  { return juce::Font (juce::FontOptions (set->mono).withHeight (h * printScale)); }
        juce::Font label (float h = 12.5f) const { return semi (h).withExtraKerningFactor (0.12f); }
    };

    inline void drawLabel (juce::Graphics& g, const Fonts& f, const juce::String& s, juce::Rectangle<int> r,
                           juce::Justification j = juce::Justification::centredLeft,
                           juce::Colour col = swtd::colours::label, float h = 12.5f)
    {
        g.setColour (col);
        g.setFont (f.label (h));
        g.drawFittedText (swtd::upper (s), r, j, 1, 0.85f);
    }

    // Word-wrapped text, returns the height used.
    inline int drawWrapped (juce::Graphics& g, const juce::String& s, juce::Rectangle<int> r, juce::Font font, juce::Colour col, float spacing = 2.0f)
    {
        juce::AttributedString a;
        a.setText (s);
        a.setFont (font);
        a.setColour (col);
        a.setWordWrap (juce::AttributedString::byWord);
        a.setLineSpacing (spacing);
        juce::TextLayout layout;
        layout.createLayout (a, (float) r.getWidth());
        layout.draw (g, r.toFloat().withHeight (juce::jmax ((float) r.getHeight(), layout.getHeight())));
        return (int) std::ceil (layout.getHeight());
    }

    inline int wrappedHeight (const juce::String& s, int width, juce::Font font, float spacing = 2.0f)
    {
        juce::AttributedString a;
        a.setText (s);
        a.setFont (font);
        a.setWordWrap (juce::AttributedString::byWord);
        a.setLineSpacing (spacing);
        juce::TextLayout layout;
        layout.createLayout (a, (float) width);
        return (int) std::ceil (layout.getHeight());
    }

    inline void drawStar (juce::Graphics& g, juce::Point<float> c, float r, bool filled, juce::Colour col)
    {
        juce::Path p;
        p.addStar (c, 5, r * 0.45f, r, 0.0f);
        if (filled) { g.setColour (col); g.fillPath (p); }
        else { g.setColour (swtd::colours::borderHi); g.strokePath (p, juce::PathStrokeType (juce::jmax (1.0f, r * 0.12f))); }
    }

    class Look : public swtd::LookAndFeel
    {
    public:
        Look() : swtd::LookAndFeel (c::rose)
        {
            setColour (juce::PopupMenu::highlightedBackgroundColourId, c::roseWell);
            setColour (juce::PopupMenu::highlightedTextColourId, c::roseSoft);
            setColour (juce::TextButton::buttonOnColourId, c::roseWell);
            setColour (juce::TextButton::textColourOnId, c::roseSoft);
            setDefaultSansSerifTypeface (fonts.set->regular);
        }

        Fonts fonts;

        juce::Typeface::Ptr getTypefaceForFont (const juce::Font& f) override
        {
            if (f.getTypefaceName() == juce::Font::getDefaultMonospacedFontName()) return fonts.set->mono;
            if (f.isBold()) return fonts.set->semi;
            return fonts.set->regular;
        }

        juce::Font getComboBoxFont (juce::ComboBox&) override { return fonts.text (14.5f); }
        juce::Font getPopupMenuFont() override               { return fonts.text (15.0f); }
        juce::Font getTextButtonFont (juce::TextButton&, int h) override
        {
            return fonts.label (juce::jmin (13.5f, (float) h * 0.42f)).withExtraKerningFactor (0.14f);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
        {
            const bool solid = b.getProperties().getWithDefault ("solid", false);
            const bool on = b.getToggleState() || solid;
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            auto fill = on ? c::roseWell : swtd::colours::key;
            if (b.getProperties().getWithDefault ("big", false) && ! on) fill = fill.brighter (0.04f);
            if (! b.isEnabled()) fill = fill.withMultipliedAlpha (0.5f);
            if (down) fill = fill.darker (0.25f);
            else if (over) fill = fill.brighter (0.1f);
            g.setColour (fill);
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (on ? c::roseEdge : swtd::colours::borderHi);
            g.drawRoundedRectangle (r, 5.0f, 1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.05f));
            g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 5, r.getRight() - 5);
            if (b.getProperties().getWithDefault ("led", false))
                swtd::drawLed (g, { r.getX() + 13.0f, r.getCentreY() }, 7.0f, c::rose, b.getToggleState());
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
        {
            const bool on = b.getToggleState() || (bool) b.getProperties().getWithDefault ("solid", false);
            const bool plain = b.getProperties().getWithDefault ("plain", false);
            const bool big = b.getProperties().getWithDefault ("big", false);
            g.setFont (big ? fonts.label (16.0f).withExtraKerningFactor (0.16f) : plain ? fonts.semi (14.5f) : getTextButtonFont (b, b.getHeight()));
            g.setColour ((on ? c::roseSoft : (plain || big ? swtd::colours::text : swtd::colours::textMuted)).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.45f));
            auto r = b.getLocalBounds().reduced (6, 0);
            if (b.getProperties().getWithDefault ("led", false)) r.removeFromLeft (16);
            g.drawFittedText (plain ? b.getButtonText() : swtd::upper (b.getButtonText()), r, juce::Justification::centred, 1, 0.85f);
        }

        void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
        {
            auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
            g.setColour (swtd::colours::inset);
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (box.isMouseOver (true) ? swtd::colours::textOff : swtd::colours::borderHi);
            g.drawRoundedRectangle (r, 4.0f, 1.0f);
            juce::Path p;
            const float cx = (float) w - 14.0f, cy = (float) h * 0.5f;
            p.addTriangle (cx - 4.5f, cy - 2.0f, cx + 4.5f, cy - 2.0f, cx, cy + 3.5f);
            g.setColour (swtd::colours::textMuted);
            g.fillPath (p);
        }

        void positionComboBoxText (juce::ComboBox& box, juce::Label& l) override
        {
            l.setBounds (8, 1, box.getWidth() - 30, box.getHeight() - 2);
            l.setFont (getComboBoxFont (box));
        }

        void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                               juce::Slider::SliderStyle, juce::Slider& s) override
        {
            auto r = juce::Rectangle<float> ((float) x, (float) y + h * 0.5f - 3.0f, (float) w, 6.0f);
            g.setColour (swtd::colours::inset);
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (c::roseDim);
            g.fillRoundedRectangle (r.withRight (pos), 3.0f);
            const auto knob = juce::Rectangle<float> (12.0f, 18.0f).withCentre ({ pos, r.getCentreY() });
            g.setColour (s.isMouseOverOrDragging() ? swtd::colours::text : swtd::colours::textMuted);
            g.fillRoundedRectangle (knob, 3.0f);
            g.setColour (swtd::colours::background.withAlpha (0.6f));
            g.drawLine (knob.getCentreX(), knob.getY() + 4.0f, knob.getCentreX(), knob.getBottom() - 4.0f, 1.0f);
        }
    };
}
