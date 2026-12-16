/* SwtdKofi.h - the small Ko-fi button of every SWTD plugin and tool (header only, JUCE gui basics).
   SwtdHelp.h includes it; tools without the help button include it alone. */
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace swtd {

class KofiButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    static constexpr const char *url = "https://ko-fi.com/swtdr34mz";
    KofiButton()
    {
        setTooltip("KO-FI\nEverything stays free. A coffee helps keep it going.");
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setTitle("Ko-fi"); setDescription("Buy me a coffee on Ko-fi (opens the browser)");
        setWantsKeyboardFocus(false);
    }
    void paint(juce::Graphics &g) override
    {
        const juce::Colour amber(0xffffb627);
        auto r = getLocalBounds().toFloat().reduced(1.0f);
        float d = juce::jmin(r.getWidth(), r.getHeight());
        auto c = r.withSizeKeepingCentre(d, d);
        if (over) { g.setColour(amber.withAlpha(0.22f)); g.fillEllipse(c.expanded(0.5f)); }
        g.setColour(juce::Colour(0xff0b1012).withAlpha(over ? 1.0f : 0.85f)); g.fillEllipse(c.reduced(over ? 1.0f : 0.0f));
        g.setColour(amber.withAlpha(over ? 1.0f : 0.8f)); g.drawEllipse(c.reduced(0.6f), 1.2f);
        /* the homepage's cup (viewBox 16 x 14), centred, about half the button wide */
        const float w = d * 0.52f, h = w * 14.0f / 16.0f;
        auto box = c.withSizeKeepingCentre(w, h).translated(d * 0.02f, d * 0.02f);
        auto tf = juce::AffineTransform::scale(w / 16.0f, h / 14.0f).translated(box.getX(), box.getY());
        juce::Path cup;
        cup.startNewSubPath(1.2f, 3.6f); cup.lineTo(11.8f, 3.6f); cup.lineTo(11.8f, 8.0f);
        cup.quadraticTo(11.8f, 12.2f, 8.0f, 12.2f); cup.lineTo(5.0f, 12.2f); cup.quadraticTo(1.2f, 12.2f, 1.2f, 8.0f); cup.closeSubPath();
        cup.addRoundedRectangle(0.4f, 2.4f, 12.2f, 1.5f, 0.75f);   /* the rim: a touch wider than the cup, so the top looks finished */
        juce::Path handle;
        handle.startNewSubPath(12, 4.8f); handle.lineTo(13.2f, 4.8f);
        handle.quadraticTo(15.0f, 4.8f, 15.0f, 6.4f); handle.quadraticTo(15.0f, 8.1f, 13.2f, 8.1f); handle.lineTo(12, 8.1f);
        juce::Path heart;
        heart.startNewSubPath(6.5f, 9.6f); heart.lineTo(4.6f, 7.8f);
        heart.quadraticTo(4.0f, 6.6f, 5.4f, 6.3f); heart.quadraticTo(6.2f, 6.2f, 6.5f, 6.9f);
        heart.quadraticTo(6.8f, 6.2f, 7.6f, 6.3f); heart.quadraticTo(9.0f, 6.6f, 8.4f, 7.8f); heart.closeSubPath();
        g.setColour(amber.withAlpha(over ? 1.0f : 0.9f));
        g.fillPath(cup, tf);
        g.strokePath(handle, juce::PathStrokeType(1.6f * w / 16.0f), tf);
        g.setColour(juce::Colour(0xff0b1012));
        g.fillPath(heart, juce::AffineTransform::translation(0.0f, 0.3f).followedBy(tf));
    }
    void mouseEnter(const juce::MouseEvent &) override { over = true; repaint(); }
    void mouseExit(const juce::MouseEvent &) override { over = false; repaint(); }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (getLocalBounds().contains(e.getPosition()) && !e.mods.isPopupMenu()) juce::URL(url).launchInDefaultBrowser();
    }
private:
    bool over = false;
};

} // namespace swtd
