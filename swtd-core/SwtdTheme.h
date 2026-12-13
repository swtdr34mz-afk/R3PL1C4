#pragma once
#include "SwtdGlass.h"
// SWTD AUDIO · shared look for all seven tools.
// Dark anodised panels, condensed caps labels, monospaced value displays.
// Each product sets its own accent colour; cyan stays reserved for the brand mark.

#include <juce_gui_basics/juce_gui_basics.h>

namespace swtd
{
    namespace colours
    {
        // the glass look (C0PYC4T / HERZRASEN EDIT): dark glass, cyan light, violet for what is picked
        inline const juce::Colour background  { 0xff0b0c0e };
        inline const juce::Colour chrome      { 0xff0e1013 }; // header, nav
        inline const juce::Colour panel       { 0xff121419 };
        inline const juce::Colour panelTop    { 0xff16181e };
        inline const juce::Colour inset       { 0xff0c0d11 }; // value displays
        inline const juce::Colour well        { 0xff0e1014 };
        inline const juce::Colour border      { 0xff17414b };
        inline const juce::Colour borderHi    { 0xff1e5866 };
        inline const juce::Colour key         { 0xff13161b };
        inline const juce::Colour text        { 0xffe9eef0 };
        inline const juce::Colour textMuted   { 0xff8a929c };
        inline const juce::Colour label       { 0xff4fb6cc };
        inline const juce::Colour textOff     { 0xff5e656d };
        inline const juce::Colour brand       { 0xff00d4ff }; // SWTD cyan, brand mark only
        inline const juce::Colour good        { 0xff00d4ff };
        inline const juce::Colour goodSoft    { 0xff9ff0ff };
        inline const juce::Colour goodWell    { 0xff0a2a33 };
        inline const juce::Colour goodEdge    { 0xff00a8cc };
        inline const juce::Colour warn        { 0xffffd84a };
        inline const juce::Colour warnWell    { 0xff1a160e };
        inline const juce::Colour danger      { 0xffff5a4a };
        inline const juce::Colour dangerSoft  { 0xffff8080 };
        inline const juce::Colour dangerWell  { 0xff2b1012 };
        inline const juce::Colour blue        { 0xff7fb8ff };
        inline const juce::Colour violet      { 0xffc04dff };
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

    // A glass panel: a dark card with a softly glowing cyan edge.
    inline void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, float radius = 6.0f)
    {
        g.setColour (colours::panelTop.withAlpha (0.6f));
        g.fillRoundedRectangle (r, radius);
        juce::Path p;
        p.addRoundedRectangle (r.reduced (0.5f), radius);
        g.setColour (colours::brand.withAlpha (0.09f));
        g.strokePath (p, juce::PathStrokeType (4.5f));
        g.setColour (colours::brand.withAlpha (0.6f));
        g.strokePath (p, juce::PathStrokeType (1.2f));
    }

    // A tool's name in lit dots: letters cyan, digits violet (BR41NROD, SYNC0P ...), left aligned in the box.
    inline void drawName (juce::Graphics& g, const juce::String& name, juce::Rectangle<float> r, float h = 0.0f)
    {
        if (h <= 0.0f) h = juce::jmin (22.0f, r.getHeight() * 0.8f);
        const float cw = 6.0f * h / 8.2f;
        float x = r.getX();
        int i = 0;
        while (i < name.length())
        {
            const bool digit = juce::CharacterFunctions::isDigit (name[i]);
            int j = i;
            while (j < name.length() && juce::CharacterFunctions::isDigit (name[j]) == digit) ++j;
            const auto part = name.substring (i, j);
            const float w = cw * (float) part.length();
            swtd::glass::dotText (g, part, { x, r.getY(), w, r.getHeight() }, h, digit ? swtd::glass::VIOLET : swtd::glass::CYAN,
                                  juce::Justification::centredLeft);
            x += w;
            i = j;
        }
    }
    inline void drawName (juce::Graphics& g, const juce::String& name, juce::Rectangle<int> r, float h = 0.0f) { drawName (g, name, r.toFloat(), h); }

    // The window's ground: the glass gradient.
    inline void drawBackground (juce::Graphics& g, juce::Rectangle<float> r) { swtd::glass::background (g, r); }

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

    // Section labels in lit dots (cyan); text the dots can't spell (Cyrillic) in the label font.
    inline void drawLabel (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> r,
                           juce::Justification j = juce::Justification::centredLeft,
                           juce::Colour c = colours::label)
    {
        const auto t = upper (text);
        bool ascii = true;
        for (auto p = t.getCharPointer(); ! p.isEmpty(); ++p)
            if (*p > 126) { ascii = false; break; }
        const auto col = c == colours::label ? swtd::glass::CYAN : c;
        if (ascii)
        {
            swtd::glass::dotText (g, t, r.toFloat(), juce::jmin (10.0f, (float) r.getHeight()), col, j);
            return;
        }
        g.setColour (col);
        g.setFont (fonts::label());
        g.drawText (t, r, j, true);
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
            setColour (juce::TextButton::textColourOnId, juce::Colour (0xffe6b3ff));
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
            setColour (juce::ComboBox::outlineColourId, brand.withAlpha (0.5f));
            setColour (juce::ComboBox::textColourId, text);
            setColour (juce::ComboBox::arrowColourId, textMuted);
            setColour (juce::PopupMenu::backgroundColourId, panelTop);
            setColour (juce::PopupMenu::textColourId, text);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, goodWell);
            setColour (juce::ScrollBar::trackColourId, juce::Colours::transparentBlack);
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
            // a glass key: a cyan edge that glows, lit through when on; a button's own "edge" colour wins
            auto r = b.getLocalBounds().toFloat().reduced (1.0f);
            auto edge = b.getProperties().getWithDefault ("edge", juce::var()).toString();
            const bool on = b.getToggleState();
            const auto c = edge.isNotEmpty() ? juce::Colour::fromString (edge).brighter (0.9f) : (on ? colours::violet : colours::brand);
            const float a = b.isEnabled() ? 1.0f : 0.4f;
            juce::ignoreUnused (base);
            juce::Path box;
            box.addRoundedRectangle (r, 5.0f);
            g.setColour (c.withAlpha (((on ? 0.22f : 0.05f) + (over ? 0.07f : 0.0f) + (down ? 0.1f : 0.0f)) * a));
            g.fillPath (box);
            swtd::glass::glowStroke (g, box, c.withAlpha ((on ? 1.0f : (over ? 0.85f : 0.5f)) * a), on ? 1.5f : 1.1f);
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
