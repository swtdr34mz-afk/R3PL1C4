/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SWTD AUDIO) */
/* The SWTD AUDIO tools' look (since 13 Dec 2026): dark glass, lit lines in cyan and violet, dot-matrix titles - the
 * look of HERZRASEN's EDIT view and C0PYC4T's simple view. Header only, JUCE graphics, no state:
 *   swtd::glass::background(g, area)                the glass: dark, a little lighter in the middle, a faint sheen
 *   swtd::glass::dotText(g, text, box, h, colour)   text in a 5 x 7 dot matrix (lit dots glow, dark ones faintly there)
 *   swtd::glass::glowStroke(g, path, colour, w)     a lit line with its glow
 *   swtd::glass::frame(g, box, title, colour)       a section: a lit outline, its title in a gap of the top line
 *   swtd::glass::button(g, box, label, colour, primary, over, enabled, h)   a lit button, filled when it is the one to press
 *   swtd::glass::ringKnob(g, box, pos, colour, bipolar)   a knob as a ring of lit segments, a bar and a hub
 *   swtd::glass::bar(g, box, pos, colour)           a level bar (0..1), the empty part faintly there
 * Colours: CYAN (the main one), VIOLET (what is selected / the step), AMBER (attention), RED (clip / stop),
 * TEXT and DIM for plain text (read at a glance: body text in the regular font, not in dots). */
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace swtd::glass
{
inline const juce::Colour CYAN{0xff00d4ff}, VIOLET{0xffc04dff}, AMBER{0xffffd84a}, RED{0xffff5a4a}, TEXT{0xffe9eef0},
    DIM{0xff8a929c}, CARD{0xff16181e};

inline const char *glyph(juce::juce_wchar ch)
{
    switch (juce::CharacterFunctions::toUpperCase(ch)) {
    case 'A': return "01110100011000111111100011000110001";
    case 'B': return "11110100011000111110100011000111110";
    case 'C': return "01110100011000010000100001000101110";
    case 'D': return "11110100011000110001100011000111110";
    case 'E': return "11111100001000011110100001000011111";
    case 'F': return "11111100001000011110100001000010000";
    case 'G': return "01110100011000010111100011000101111";
    case 'H': return "10001100011000111111100011000110001";
    case 'I': return "01110001000010000100001000010001110";
    case 'J': return "00111000100001000010000101001001100";
    case 'K': return "10001100101010011000101001001010001";
    case 'L': return "10000100001000010000100001000011111";
    case 'M': return "10001110111010110101100011000110001";
    case 'N': return "10001100011100110101100111000110001";
    case 'O': return "01110100011000110001100011000101110";
    case 'P': return "11110100011000111110100001000010000";
    case 'Q': return "01110100011000110001101011001001101";
    case 'R': return "11110100011000111110101001001010001";
    case 'S': return "01111100001000001110000010000111110";
    case 'T': return "11111001000010000100001000010000100";
    case 'U': return "10001100011000110001100011000101110";
    case 'V': return "10001100011000110001100010101000100";
    case 'W': return "10001100011000110101101011010101010";
    case 'X': return "10001100010101000100010101000110001";
    case 'Y': return "10001100010101000100001000010000100";
    case 'Z': return "11111000010001000100010001000011111";
    case '0': return "01110100011001110101110011000101110";
    case '1': return "00100011000010000100001000010001110";
    case '2': return "01110100010000100010001000100011111";
    case '3': return "11111000100010000010000011000101110";
    case '4': return "00010001100101010010111110001000010";
    case '5': return "11111100001111000001000011000101110";
    case '6': return "00110010001000011110100011000101110";
    case '7': return "11111000010001000100010000100001000";
    case '8': return "01110100011000101110100011000101110";
    case '9': return "01110100011000101111000010001001100";
    case '-': return "00000000000000011111000000000000000";
    case '+': return "00000001000010011111001000010000000";
    case '/': return "00001000010001000100010001000010000";
    case '.': return "00000000000000000000000000110001100";
    case ',': return "00000000000000000000001100010001000";
    case ':': return "00000011000110000000011000110000000";
    case '>': return "01000001000001000001000100010001000";
    case '<': return "00010001000100010000010000010000010";
    case '!': return "00100001000010000100001000000000100";
    case '?': return "01110100010000100010001000000000100";
    case '%': return "11000110010001000100010001001100011";
    case '#': return "01010010101111101010111110101001010";
    case '&': return "01100100101010001000101011001001101";
    case '(': return "00010001000100001000010000010000010";
    case ')': return "01000001000001000010000100010001000";
    case '=': return "00000000001111100000111110000000000";
    case '_': return "00000000000000000000000000000011111";
    case '\'': return "00100001000100000000000000000000000";
    case '*': return "00000001001010101110101010010000000";
    default: return "00000000000000000000000000000000000";
    }
}

/* the width a text takes at height h (before squeezing into its box) */
inline float dotWidth(const juce::String &t, float h)
{
    const float px = juce::jmax(0.9f, h / 8.2f);
    return (float)t.length() * 6.0f * px - px;
}

inline void dotText(juce::Graphics &g, const juce::String &t, juce::Rectangle<float> r, float h, juce::Colour col,
                    juce::Justification j = juce::Justification::centred, bool on = true)
{
    const float px = juce::jmax(0.9f, h / 8.2f);
    float w = (float)t.length() * 6.0f * px - px, sx = 1.0f;
    if (w > r.getWidth() && w > 0.0f) {
        sx = r.getWidth() / w;
        w = r.getWidth();
    }
    const float hh = 7.0f * px;
    const float x = j.testFlags(juce::Justification::left) ? r.getX() : j.testFlags(juce::Justification::right) ? r.getRight() - w : r.getCentreX() - w * 0.5f;
    const float y = j.testFlags(juce::Justification::top) ? r.getY() : j.testFlags(juce::Justification::bottom) ? r.getBottom() - hh : r.getCentreY() - hh * 0.5f;
    juce::Path lit, off;
    const float dot = px * 0.86f;
    for (int i = 0; i < t.length(); i++) {
        const char *gl = glyph(t[i]);
        const float cx = x + (float)i * 6.0f * px * sx;
        for (int k = 0; k < 35; k++)
            (gl[k] == '1' ? lit : off).addRectangle(cx + (float)(k % 5) * px * sx, y + (float)(k / 5) * px, dot * sx, dot);
    }
    g.setColour(col.withAlpha(0.045f));
    g.fillPath(off);
    if (!on) {
        g.setColour(col.withAlpha(0.32f));
        g.fillPath(lit);
        return;
    }
    g.setColour(col.withAlpha(0.16f));
    g.strokePath(lit, juce::PathStrokeType(juce::jmin(2.2f, px * 1.4f)));
    g.setColour(col.withAlpha(0.95f));
    g.fillPath(lit);
}

inline void glowStroke(juce::Graphics &g, const juce::Path &p, juce::Colour col, float w)
{
    g.setColour(col.withAlpha(col.getFloatAlpha() * 0.13f));
    g.strokePath(p, juce::PathStrokeType(w + 3.5f));
    g.setColour(col.withAlpha(col.getFloatAlpha() * 0.9f));
    g.strokePath(p, juce::PathStrokeType(w));
}

inline void background(juce::Graphics &g, juce::Rectangle<float> a)
{
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff17191c), a.getCentreX(), a.getY() + a.getHeight() * 0.45f, juce::Colour(0xff0a0b0d), a.getX(),
                                           a.getY(), true));
    g.fillRect(a);
    juce::Path sheen;
    const float x0 = a.getX() + a.getWidth() * 0.66f;
    sheen.startNewSubPath(x0, a.getY());
    sheen.lineTo(x0 + a.getWidth() * 0.05f, a.getY());
    sheen.lineTo(x0 - a.getWidth() * 0.10f, a.getBottom());
    sheen.lineTo(x0 - a.getWidth() * 0.15f, a.getBottom());
    sheen.closeSubPath();
    g.setColour(juce::Colours::white.withAlpha(0.018f));
    g.fillPath(sheen);
}

inline void frame(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &title, juce::Colour col = CYAN, float th = 13.0f)
{
    const float tw = title.isEmpty() ? 0.0f : dotWidth(title, th);
    const float gx0 = r.getX() + 16.0f, gx1 = gx0 + tw + 14.0f, cr = 6.0f;
    g.setColour(CARD.withAlpha(0.55f));
    g.fillRoundedRectangle(r, cr);
    juce::Path p;
    if (title.isEmpty())
        p.addRoundedRectangle(r, cr);
    else {
        p.startNewSubPath(gx1, r.getY());
        p.lineTo(r.getRight() - cr, r.getY());
        p.quadraticTo(r.getRight(), r.getY(), r.getRight(), r.getY() + cr);
        p.lineTo(r.getRight(), r.getBottom() - cr);
        p.quadraticTo(r.getRight(), r.getBottom(), r.getRight() - cr, r.getBottom());
        p.lineTo(r.getX() + cr, r.getBottom());
        p.quadraticTo(r.getX(), r.getBottom(), r.getX(), r.getBottom() - cr);
        p.lineTo(r.getX(), r.getY() + cr);
        p.quadraticTo(r.getX(), r.getY(), r.getX() + cr, r.getY());
        p.lineTo(gx0, r.getY());
    }
    glowStroke(g, p, col.withAlpha(0.7f), 1.3f);
    if (title.isNotEmpty())
        dotText(g, title, juce::Rectangle<float>(gx0 + 7.0f, r.getY() - th * 0.5f - 1.0f, tw + 2.0f, th + 2.0f), th, col, juce::Justification::centredLeft);
}

inline void button(juce::Graphics &g, juce::Rectangle<float> r, const juce::String &label, juce::Colour col, bool primary, bool over, bool enabled, float th)
{
    juce::Path box;
    box.addRoundedRectangle(r, juce::jmin(6.0f, r.getHeight() * 0.2f));
    if (!enabled) {
        g.setColour(col.withAlpha(0.05f));
        g.fillPath(box);
        g.setColour(col.withAlpha(0.18f));
        g.strokePath(box, juce::PathStrokeType(1.0f));
        dotText(g, label, r.reduced(juce::jmin(10.0f, r.getWidth() * 0.08f), 0.0f), th, col, juce::Justification::centred, false);
        return;
    }
    g.setColour(col.withAlpha(primary ? (over ? 0.30f : 0.22f) : (over ? 0.12f : 0.05f)));
    g.fillPath(box);
    glowStroke(g, box, col.withAlpha(primary ? 1.0f : (over ? 0.8f : 0.5f)), primary ? 1.8f : 1.1f);
    dotText(g, label, r.reduced(juce::jmin(10.0f, r.getWidth() * 0.08f), 0.0f), th, primary ? col.brighter(0.35f) : col, juce::Justification::centred, true);
}

/* a knob as a ring of lit segments (HERZRASEN's EDIT view): filled up to the value (from the middle when bipolar), the
 * dark ones faintly there, a short bar and a hub; dead: all dark */
inline void ringKnob(juce::Graphics &g, juce::Rectangle<float> k, float pos, juce::Colour col, bool bipolar = false, bool dead = false)
{
    using namespace juce;
    const float a0 = -2.36f, a1 = 2.36f;
    k = k.withSizeKeepingCentre(jmin(k.getWidth(), k.getHeight()), jmin(k.getWidth(), k.getHeight()));
    const auto c = k.getCentre();
    const float R = k.getWidth() * 0.5f * 0.96f, th = jmax(3.0f, R * 0.24f);
    const int n = jlimit(11, 21, (int)(R * 0.62f));
    pos = jlimit(0.0f, 1.0f, pos);
    auto fill = [&](const Path &p, bool on) {
        if (!on) {
            g.setColour(col.withAlpha(dead ? 0.05f : 0.09f));
            g.fillPath(p);
            return;
        }
        g.setColour(col.withAlpha(0.14f));
        g.strokePath(p, PathStrokeType(4.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour(col.withAlpha(0.95f));
        g.fillPath(p);
    };
    for (int i = 0; i < n; i++) {
        const float t0 = a0 + (a1 - a0) * (float)i / (float)n + 0.045f, t1 = a0 + (a1 - a0) * (float)(i + 1) / (float)n - 0.045f;
        Path p;
        p.addCentredArc(c.x, c.y, R, R, 0.0f, t0, t1, true);
        p.lineTo(c.getPointOnCircumference(R - th, t1));
        p.addCentredArc(c.x, c.y, R - th, R - th, 0.0f, t1, t0, false);
        p.closeSubPath();
        const float k0 = ((float)i + 0.5f) / (float)n;
        bool on = bipolar ? ((k0 - 0.5f) * (pos - 0.5f) >= 0.0f && std::abs(k0 - 0.5f) <= std::abs(pos - 0.5f) + 0.25f / (float)n)
                          : k0 <= pos + 0.25f / (float)n;
        if (bipolar && std::abs(pos - 0.5f) < 0.02f)
            on = std::abs(k0 - 0.5f) < 0.5f / (float)n + 1e-3f;
        fill(p, on && !dead);
    }
    if (dead)
        return;
    const float ang = a0 + pos * (a1 - a0);
    Path barP, hub;
    barP.addLineSegment(Line<float>(c.getPointOnCircumference(R * 0.22f, ang), c.getPointOnCircumference(R - th - jmax(2.0f, R * 0.12f), ang)), jmax(1.8f, R * 0.13f));
    hub.addEllipse(Rectangle<float>(R * 0.26f, R * 0.26f).withCentre(c));
    fill(barP, true);
    fill(hub, true);
}

/* a level bar: lit up to pos (0..1), the rest faintly there */
inline void bar(juce::Graphics &g, juce::Rectangle<float> r, float pos, juce::Colour col)
{
    g.setColour(col.withAlpha(0.07f));
    g.fillRoundedRectangle(r, juce::jmin(4.0f, r.getHeight() * 0.3f));
    const float p = juce::jlimit(0.0f, 1.0f, pos);
    if (p <= 0.0f)
        return;
    auto lit = r.reduced(juce::jmin(3.0f, r.getHeight() * 0.15f));
    lit = r.getWidth() >= r.getHeight() ? lit.withWidth(lit.getWidth() * p) : lit.withTrimmedTop(lit.getHeight() * (1.0f - p));
    g.setColour(col.withAlpha(0.18f));
    g.fillRoundedRectangle(lit.expanded(1.5f), 3.0f);
    g.setColour(col.withAlpha(0.92f));
    g.fillRoundedRectangle(lit, juce::jmin(3.0f, lit.getHeight() * 0.3f));
}
} // namespace swtd::glass
