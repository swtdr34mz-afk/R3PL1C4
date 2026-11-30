#pragma once
// SWTD AUDIO · shared look for all seven tools.
// Dark anodised panels, condensed caps labels, monospaced value displays.
// Each product sets its own accent colour; cyan stays reserved for the brand mark.

#include <juce_gui_basics/juce_gui_basics.h>

namespace swtd
{
    namespace colours
    {
        inline const juce::Colour background  { 0xff0a0b0c };
        inline const juce::Colour chrome      { 0xff0f1112 }; // header, nav
        inline const juce::Colour panel       { 0xff141618 };
        inline const juce::Colour panelTop    { 0xff17191c };
        inline const juce::Colour inset       { 0xff070808 }; // value displays
        inline const juce::Colour well        { 0xff0f1112 };
        inline const juce::Colour border      { 0xff23262a };
        inline const juce::Colour borderHi    { 0xff2c3035 };
        inline const juce::Colour key         { 0xff1b1e21 };
        inline const juce::Colour text        { 0xffe8ebee };
        inline const juce::Colour textMuted   { 0xff9aa1a9 };
        inline const juce::Colour label       { 0xff7d848c };
        inline const juce::Colour textOff     { 0xff5e656d };
        inline const juce::Colour brand       { 0xff00d1e0 }; // SWTD cyan, brand mark only
        inline const juce::Colour good        { 0xff3be08a };
        inline const juce::Colour goodSoft    { 0xff8af2bc };
        inline const juce::Colour goodWell    { 0xff163325 };
        inline const juce::Colour goodEdge    { 0xff2b6b48 };
        inline const juce::Colour warn        { 0xfff2b33d };
        inline const juce::Colour warnWell    { 0xff1a160e };
        inline const juce::Colour danger      { 0xffff4d4d };
        inline const juce::Colour dangerSoft  { 0xffff8080 };
        inline const juce::Colour dangerWell  { 0xff2b1012 };
        inline const juce::Colour blue        { 0xff7fb8ff };
        inline const juce::Colour violet      { 0xffc79bff };
        inline const juce::Colour pink        { 0xffff8fb1 };
    }

    namespace fonts
    {
        inline juce::Font ui (float height, bool bold = false)
        {
            return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
        }

        inline juce::Font mono (float height, bool bold = false)
        {
            return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), height,
                                                  bold ? juce::Font::bold : juce::Font::plain));
        }

        // Small caps label: "MASTER CLOCK". Uses extra letter spacing.
        inline juce::Font label (float height = 10.5f)
        {
            return ui (height, true).withExtraKerningFactor (0.14f);
        }
    }

    // Draws a raised panel: subtle vertical shade, 1 px border, highlight on the top edge.
    inline void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, float radius = 6.0f)
    {
        g.setGradientFill (juce::ColourGradient (colours::panelTop, r.getX(), r.getY(),
                                                 colours::panel, r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, radius);
        g.setColour (colours::border);
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.045f));
        g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + radius, r.getRight() - radius);
    }

    inline void drawLed (juce::Graphics& g, juce::Point<float> centre, float diameter, juce::Colour c, bool lit)
    {
        auto r = juce::Rectangle<float> (diameter, diameter).withCentre (centre);
        if (lit)
        {
            g.setColour (c.withAlpha (0.25f));
            g.fillEllipse (r.expanded (diameter * 0.6f));
        }
        g.setColour (lit ? c : colours::borderHi);
        g.fillEllipse (r);
    }

    // Upper case that also works for Cyrillic, whatever the system locale is.
    inline juce::String upper (const juce::String& s)
    {
        juce::String out;
        out.preallocateBytes (s.getNumBytesAsUTF8() + 4);
        for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p)
        {
            auto c = *p;
            if (c >= 0x430 && c <= 0x44F) c -= 0x20;          // а..я
            else if (c >= 0x450 && c <= 0x45F) c -= 0x50;     // ѐ..џ (ё)
            else c = juce::CharacterFunctions::toUpperCase (c);
            out += juce::String::charToString (c);
        }
        return out;
    }

    inline void drawLabel (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> r,
                           juce::Justification j = juce::Justification::centredLeft,
                           juce::Colour c = colours::label)
    {
        g.setColour (c);
        g.setFont (fonts::label());
        g.drawText (upper (text), r, j, true);
    }

    class LookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        explicit LookAndFeel (juce::Colour productAccent) : accent (productAccent)
        {
            using namespace colours;
            setColourScheme ({ background, panel, panel, border, textMuted, accent, juce::Colours::black, well, text });

            setColour (juce::ResizableWindow::backgroundColourId, background);
            setColour (juce::DocumentWindow::textColourId, text);
            setColour (juce::TextButton::buttonColourId, key);
            setColour (juce::TextButton::buttonOnColourId, goodWell);
            setColour (juce::TextButton::textColourOffId, text);
            setColour (juce::TextButton::textColourOnId, goodSoft);
            setColour (juce::ToggleButton::textColourId, text);
            setColour (juce::ToggleButton::tickColourId, accent);
            setColour (juce::ListBox::backgroundColourId, panel);
            setColour (juce::ListBox::outlineColourId, border);
            setColour (juce::TableHeaderComponent::backgroundColourId, panelTop);
            setColour (juce::TableHeaderComponent::textColourId, label);
            setColour (juce::TableHeaderComponent::outlineColourId, border);
            setColour (juce::TableHeaderComponent::highlightColourId, key);
            setColour (juce::ScrollBar::thumbColourId, borderHi);
            setColour (juce::ComboBox::backgroundColourId, well);
            setColour (juce::ComboBox::outlineColourId, borderHi);
            setColour (juce::ComboBox::textColourId, text);
            setColour (juce::ComboBox::arrowColourId, textMuted);
            setColour (juce::PopupMenu::backgroundColourId, panelTop);
            setColour (juce::PopupMenu::textColourId, text);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, goodWell);
            setColour (juce::PopupMenu::highlightedTextColourId, goodSoft);
            setColour (juce::TooltipWindow::backgroundColourId, panelTop);
            setColour (juce::TooltipWindow::textColourId, text);
            setColour (juce::TooltipWindow::outlineColourId, borderHi);
            setColour (juce::AlertWindow::backgroundColourId, panel);
            setColour (juce::AlertWindow::textColourId, text);
            setColour (juce::AlertWindow::outlineColourId, borderHi);
        }

        juce::Colour getAccent() const { return accent; }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base,
                                   bool over, bool down) override
        {
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            auto fill = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId) : base;
            if (down) fill = fill.darker (0.25f);
            else if (over) fill = fill.brighter (0.08f);

            g.setColour (fill);
            g.fillRoundedRectangle (r, 4.0f);

            auto edge = b.getProperties().getWithDefault ("edge", juce::var()).toString();
            g.setColour (edge.isNotEmpty() ? juce::Colour::fromString (edge)
                                           : (b.getToggleState() ? colours::goodEdge : colours::borderHi));
            g.drawRoundedRectangle (r, 4.0f, 1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.05f));
            g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 4, r.getRight() - 4);
        }

        juce::Font getTextButtonFont (juce::TextButton& b, int buttonHeight) override
        {
            const bool caps = b.getProperties().getWithDefault ("caps", false);
            return caps ? fonts::label (juce::jmin (13.0f, (float) buttonHeight * 0.36f)).withExtraKerningFactor (0.18f)
                        : fonts::ui (juce::jmin (13.0f, (float) buttonHeight * 0.4f), true);
        }

        void drawTableHeaderColumn (juce::Graphics& g, juce::TableHeaderComponent&, const juce::String& name, int,
                                    int width, int height, bool, bool, int) override
        {
            swtd::drawLabel (g, name, { 10, 0, width - 12, height });
            g.setColour (colours::border);
            g.fillRect (width - 1, 6, 1, height - 12);
        }

        void drawTableHeaderBackground (juce::Graphics& g, juce::TableHeaderComponent& h) override
        {
            g.fillAll (colours::panelTop);
            g.setColour (colours::border);
            g.fillRect (0, h.getHeight() - 1, h.getWidth(), 1);
        }

        void drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                            int thumbPos, int thumbSize, bool over, bool) override
        {
            auto thumb = vertical ? juce::Rectangle<int> (x, thumbPos, w, thumbSize)
                                  : juce::Rectangle<int> (thumbPos, y, thumbSize, h);
            g.setColour (over ? colours::textOff : colours::borderHi);
            g.fillRoundedRectangle (thumb.toFloat().reduced (3.0f, 2.0f), 3.0f);
        }

    private:
        juce::Colour accent;
    };
}
