#pragma once
/* The window's pictures, cheap to draw (from PROBLEM 12 2.4, measured: README of tools/cpu in the homepage's repository).
 *
 * Windows: a panel is one kept picture of which only the changed spots are copied. JUCE's Direct2D renderer composes them on
 * the graphics card; without a fast one the processor does it, with several knobs automated 35 % of a core instead of 10 %.
 * So the window is drawn by JUCE's software renderer there (swtd::SoftWindow, one member of the editor), and every kept
 * picture lies in main memory (swtd::picture, swtd::soft): one from the graphics card would be read back at every draw.
 * Always both together: one without the other is slower. The Mac and Linux: nothing changes. */
#include <juce_gui_basics/juce_gui_basics.h>

namespace swtd {

/* a new picture (instead of juce::Image(format, w, h, clear)) */
inline juce::Image picture(juce::Image::PixelFormat format, int w, int h, bool clear = true)
{
#if JUCE_WINDOWS
    return juce::Image(format, w, h, clear, juce::SoftwareImageType());
#else
    return juce::Image(format, w, h, clear);
#endif
}

/* a loaded one (a PNG out of the binary data) */
inline juce::Image soft(juce::Image im)
{
#if JUCE_WINDOWS
    return im.isValid() ? juce::SoftwareImageType().convert(im) : im;
#else
    return im;
#endif
}

/* a member of the editor: swtd::SoftWindow softWindow{*this}; */
class SoftWindow : private juce::ComponentListener
{
public:
    explicit SoftWindow(juce::Component &c) : editor(c) { editor.addComponentListener(this); }
    ~SoftWindow() override { editor.removeComponentListener(this); }

private:
    void componentParentHierarchyChanged(juce::Component &) override
    {
#if JUCE_WINDOWS
        if (auto *peer = editor.getPeer()) {
            const int i = peer->getAvailableRenderingEngines().indexOf("Software Renderer");
            if (i >= 0 && peer->getCurrentRenderingEngine() != i)
                peer->setCurrentRenderingEngine(i);
        }
#endif
    }
    juce::Component &editor;
};

/* a picture whose size follows the window: made anew once the size has stood still for a moment, until then only stretched
 * (dragging the window's corner would render the whole panel at every step).
 *   if (settle.due(picture.isNull(), made, wanted, [this] { repaint(); })) -> render it now */
class Settle
{
public:
    static constexpr juce::uint32 MS = 180;
    bool due(bool none, float made, float want, std::function<void()> again)
    {
        if (none || std::fabs(want - made) <= 0.001f) {
            wanted = want; waiting = false;
            return none;
        }
        const auto now = juce::Time::getMillisecondCounter();
        if (std::fabs(want - wanted) > 0.001f) { wanted = want; since = now; }
        if (now - since >= MS || again == nullptr) { waiting = false; return true; }
        if (!waiting) wake(std::move(again), MS - (now - since));
        waiting = true;
        return false;
    }
    bool isWaiting() const { return waiting; }   /* (being resized: the parts' own pictures are stretched as well) */

private:
    void wake(std::function<void()> again, juce::uint32 ms)
    {
        juce::Timer::callAfterDelay((int)ms + 10, [this, again = std::move(again), a = std::weak_ptr<int>(alive)]() mutable {
            if (a.expired() || !waiting) return;
            const auto still = juce::Time::getMillisecondCounter() - since;
            if (still < MS) { wake(std::move(again), MS - still); return; }
            waiting = false;
            again();
        });
    }
    float wanted = 0.0f;
    juce::uint32 since = 0;
    bool waiting = false;
    std::shared_ptr<int> alive = std::make_shared<int>(0);
};

} // namespace swtd
