#include "Editor.h"
#include "SwtdKofi.h"   /* (a copy of swtd-common's) */
#include "LinkServer.h"

#if JucePlugin_Build_Standalone
 #include <juce_audio_devices/juce_audio_devices.h>
 #include <juce_audio_utils/juce_audio_utils.h>
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

namespace r3
{
    using namespace ui;
    namespace col = swtd::colours;

    namespace
    {
        constexpr int W = Editor::baseW, H = Editor::baseH;

        juce::String percent (double v) { return juce::String (juce::roundToInt (v)) + "%"; }

        // the core speaks UTF-8 ("·", "±")
        juce::String u8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str(), (int) s.size()); }
        juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

        float textWidth (const juce::Font& f, const juce::String& s)
        {
            juce::GlyphArrangement ga;
            ga.addLineOfText (f, s, 0, 0);
            return ga.getBoundingBox (0, -1, true).getWidth();
        }

        // A button that leaves right-clicks to the host's parameter menu.
        class Btn : public juce::TextButton
        {
        public:
            using juce::TextButton::TextButton;
            std::function<void()> onRight;
            void mouseDown (const juce::MouseEvent& e) override
            {
                if (e.mods.isPopupMenu()) { if (onRight) onRight(); return; }
                juce::TextButton::mouseDown (e);
            }
            void mouseUp (const juce::MouseEvent& e) override
            {
                if (e.mods.isPopupMenu()) return;
                juce::TextButton::mouseUp (e);
            }
        };

        // A small value with - / + zones, drag and wheel. Right-click: host menu.
        class ValueBox : public juce::Component, public juce::SettableTooltipClient
        {
        public:
            ValueBox (const Fonts& f, juce::String labelText, int lowest, int highest, int defaultValue)
                : fonts (f), label (std::move (labelText)), lo (lowest), hi (highest), def (defaultValue), value (defaultValue) {}

            std::function<juce::String (int)> text = [] (int v) { return juce::String (v); };
            std::function<void (int)> onChange;
            std::function<void()> onRight;

            int get() const { return value; }
            void set (int v, bool notify = false)
            {
                v = juce::jlimit (lo, hi, v);
                if (v == value) return;
                value = v;
                repaint();
                if (notify && onChange) onChange (value);
            }

            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds();
                drawLabel (g, fonts, label, r.removeFromTop (16), juce::Justification::centredLeft, col::label, 11.5f);
                auto box = r.toFloat().reduced (0.5f);
                g.setColour (col::inset);
                g.fillRoundedRectangle (box, 4.0f);
                g.setColour (isMouseOver() ? col::textOff : col::borderHi);
                g.drawRoundedRectangle (box, 4.0f, 1.0f);
                const int z = juce::jmin (22, r.getWidth() / 4);
                g.setColour (col::textMuted);
                g.setFont (fonts.semi (16.0f));
                g.drawText (juce::String::fromUTF8 ("\xE2\x88\x92"), r.withWidth (z), juce::Justification::centred);
                g.drawText ("+", r.withTrimmedLeft (r.getWidth() - z), juce::Justification::centred);
                g.setColour (col::text);
                g.setFont (fonts.mono (14.0f));
                g.drawFittedText (text (value), r.reduced (z, 0), juce::Justification::centred, 1, 0.8f);
            }
            void mouseDown (const juce::MouseEvent& e) override
            {
                if (e.mods.isPopupMenu()) { if (onRight) onRight(); return; }
                downX = e.x; start = value; dragged = false;
            }
            void mouseDrag (const juce::MouseEvent& e) override
            {
                if (e.mods.isPopupMenu()) return;
                const int d = (downX - e.x) / -8 + (e.getMouseDownY() - e.y) / 8;
                if (std::abs (e.getDistanceFromDragStart()) > 4) dragged = true;
                if (dragged) set (start + d, true);
            }
            void mouseUp (const juce::MouseEvent& e) override
            {
                if (e.mods.isPopupMenu() || dragged) return;
                const int z = juce::jmin (22, getWidth() / 4);
                if (e.x < z) set (value - 1, true);
                else if (e.x > getWidth() - z) set (value + 1, true);
            }
            void mouseDoubleClick (const juce::MouseEvent&) override { set (def, true); }
            void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
            {
                acc += w.deltaY * 6.0f;
                const int steps = (int) acc;
                if (steps != 0) { acc -= (float) steps; set (value + steps, true); }
            }
            void mouseEnter (const juce::MouseEvent&) override { repaint(); }
            void mouseExit (const juce::MouseEvent&) override { repaint(); }

        private:
            const Fonts& fonts;
            juce::String label;
            int lo, hi, def, value;
            int downX = 0, start = 0;
            bool dragged = false;
            float acc = 0.0f;
        };
    }

    // =================================================================================================
    // What the sections show (refreshed by the Content)

    struct View
    {
        std::shared_ptr<const Target> target;
        Shown shown;
        bool has() const { return shown.result.ok; }
    };

    // A panel with a title; a click on the title zooms the section.
    class Section : public juce::Component
    {
    public:
        Section (const Fonts& f, const View& v, juce::String t) : fonts (f), view (v), title (std::move (t)) {}
        std::function<void (Section*)> onZoom;
        bool zoomed = false;

        juce::Rectangle<int> titleArea() const { return { 14, 8, juce::jmin (getWidth() - 28, titleWidth() + 26), 24 }; }
        juce::Rectangle<int> inner() const { return getLocalBounds().reduced (14, 0).withTrimmedTop (36).withTrimmedBottom (12); }

        void paint (juce::Graphics& g) override
        {
            swtd::drawPanel (g, getLocalBounds().toFloat(), 7.0f);
            auto t = titleArea();
            drawLabel (g, fonts, title, t.withWidth (titleWidth() + 2), juce::Justification::centredLeft,
                       titleHover ? col::text : col::label, 12.5f);
            if (titleHover && ! zoomed)
            {
                // magnifier after the name
                const float cx = (float) t.getX() + titleWidth() + 14.0f, cy = (float) t.getCentreY();
                g.setColour (c::rose);
                g.drawEllipse (cx - 5.0f, cy - 5.0f, 8.0f, 8.0f, 1.4f);
                g.drawLine (cx + 2.0f, cy + 2.0f, cx + 5.5f, cy + 5.5f, 1.8f);
            }
            paintContent (g);
        }

        virtual void paintContent (juce::Graphics&) {}

        void mouseMove (const juce::MouseEvent& e) override
        {
            const bool h = titleArea().contains (e.getPosition());
            if (h != titleHover) { titleHover = h; setMouseCursor (h ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); repaint (titleArea().expanded (4)); }
        }
        void mouseExit (const juce::MouseEvent&) override { if (titleHover) { titleHover = false; setMouseCursor ({}); repaint(); } }
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (titleArea().contains (e.getPosition()) && onZoom) onZoom (this);
        }

    protected:
        int titleWidth() const
        {
            juce::GlyphArrangement ga;
            ga.addLineOfText (fonts.label (12.5f), swtd::upper (title), 0, 0);
            return (int) std::ceil (ga.getBoundingBox (0, -1, true).getWidth());
        }

        const Fonts& fonts;
        const View& view;
        juce::String title;
        bool titleHover = false;
    };

    // =================================================================================================
    // Graphs

    namespace
    {
        void grid (juce::Graphics& g, juce::Rectangle<float> r, int rows, int cols)
        {
            g.setColour (col::inset);
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (c::grid);
            for (int i = 1; i < rows; ++i) g.drawHorizontalLine ((int) (r.getY() + r.getHeight() * i / rows), r.getX() + 1, r.getRight() - 1);
            for (int i = 1; i < cols; ++i) g.drawVerticalLine ((int) (r.getX() + r.getWidth() * i / cols), r.getY() + 1, r.getBottom() - 1);
            g.setColour (col::border);
            g.drawRoundedRectangle (r, 4.0f, 1.0f);
        }

        void legend (juce::Graphics& g, const Fonts& f, juce::Rectangle<int> r, bool you)
        {
            auto item = [&] (juce::Colour cl, const juce::String& s)
            {
                auto a = r.removeFromRight (juce::roundToInt (textWidth (f.label (11.5f), s)) + 22);
                g.setColour (cl);
                g.fillRoundedRectangle (juce::Rectangle<float> (12.0f, 3.0f).withCentre ({ (float) a.getX() + 7.0f, (float) a.getCentreY() }), 1.5f);
                drawLabel (g, f, s, a.withTrimmedLeft (17), juce::Justification::centredLeft, col::textMuted, 11.5f);
            };
            if (you) item (c::you, "YOU");
            item (c::rose, "TARGET");
        }
    }

    class EnvelopeGraph : public Section
    {
    public:
        EnvelopeGraph (const Fonts& f, const View& v) : Section (f, v, "Envelope") {}
        void paintContent (juce::Graphics& g) override
        {
            auto in = inner();
            legend (g, fonts, getLocalBounds().reduced (14, 0).withHeight (40).withTrimmedTop (8).withHeight (24), view.has());
            auto plot = in.withTrimmedBottom (18).toFloat();
            grid (g, plot, 4, 8);
            if (view.target == nullptr) return;
            const auto& tf = view.target->features;
            const auto& af = view.shown.attempt;
            const bool you = view.has() && af.ok;
            const double fs = tf.frameSeconds > 0 ? tf.frameSeconds : 0.005;
            const double tLen = (double) (tf.env.size()) * fs - tf.onset / tf.sampleRate;
            double span = juce::jmax (0.6, tLen + 0.05);
            if (you) span = juce::jmax (span, juce::jmin (span * 1.6, (double) af.env.size() * fs - af.onset / af.sampleRate));

            auto xOf = [&] (double t) { return plot.getX() + 2.0f + (float) (t / span) * (plot.getWidth() - 4.0f); };
            auto yOf = [&] (double v)
            {
                const double d = juce::jlimit (-48.0, 3.0, 20.0 * std::log10 (juce::jmax (v, 1.0e-4)));
                return plot.getBottom() - 2.0f - (float) ((d + 48.0) / 51.0) * (plot.getHeight() - 4.0f);
            };
            auto curve = [&] (const Features& f, bool fill, juce::Colour cl, float thick)
            {
                juce::Path p;
                const int on = (int) (f.onset / f.sampleRate / fs);
                bool started = false;
                for (size_t i = (size_t) juce::jmax (0, on - 2); i < f.env.size(); ++i)
                {
                    const double t = ((double) i - on) * fs;
                    if (t > span) break;
                    const float x = xOf (juce::jmax (0.0, t)), y = yOf (f.env[i]);
                    if (! started) { p.startNewSubPath (x, plot.getBottom() - 2.0f); started = true; }
                    p.lineTo (x, y);
                }
                if (! started) return;
                if (fill)
                {
                    juce::Path fp (p);
                    fp.lineTo (p.getCurrentPosition().x, plot.getBottom() - 2.0f);
                    fp.closeSubPath();
                    g.setGradientFill (juce::ColourGradient (cl.withAlpha (0.28f), 0, plot.getY(), cl.withAlpha (0.04f), 0, plot.getBottom(), false));
                    g.fillPath (fp);
                }
                g.setColour (cl);
                g.strokePath (p, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            };
            // key-up markers
            auto keyUp = [&] (const Features& f, juce::Colour cl)
            {
                const double t = (f.noteOff - f.onset) / f.sampleRate;
                if (t <= 0.0 || t > span) return;
                const float x = xOf (t);
                g.setColour (cl.withAlpha (0.55f));
                for (float y = plot.getY() + 4.0f; y < plot.getBottom() - 4.0f; y += 7.0f) g.drawVerticalLine ((int) x, y, y + 3.5f);
            };
            keyUp (tf, c::rose);
            curve (tf, true, c::rose, 2.2f);
            if (you) { keyUp (af, c::you); curve (af, false, c::you, 1.8f); }

            // axis
            g.setFont (fonts.mono (11.5f));
            g.setColour (col::textOff);
            const double stepS = span > 3.0 ? 1.0 : span > 1.5 ? 0.5 : 0.25;
            for (double t = 0.0; t <= span + 1e-6; t += stepS)
                g.drawText (juce::String (t, std::abs (t - std::round (t)) < 1.0e-6 ? 0 : 2) + " s", juce::Rectangle<float> (xOf (t) - 26.0f, plot.getBottom() + 2.0f, 52.0f, 15.0f),
                            juce::Justification::centred);
            g.drawText ("KEY UP", juce::Rectangle<float> (plot.getRight() - 70.0f, plot.getY() + 4.0f, 64.0f, 14.0f), juce::Justification::centredRight);
        }
    };

    class HarmonicsGraph : public Section
    {
    public:
        HarmonicsGraph (const Fonts& f, const View& v) : Section (f, v, "Harmonics") {}
        void paintContent (juce::Graphics& g) override
        {
            auto in = inner();
            legend (g, fonts, getLocalBounds().reduced (14, 0).withTrimmedTop (8).withHeight (24), view.has());
            auto plot = in.withTrimmedBottom (18).toFloat();
            grid (g, plot, 4, 1);
            if (view.target == nullptr) return;
            const auto& tf = view.target->features;
            const auto& af = view.shown.attempt;
            const bool you = view.has() && af.ok && af.f0 > 0.0;
            const int count = 16;
            const float bw = (plot.getWidth() - 8.0f) / count;
            auto yOf = [&] (double d) { return plot.getBottom() - 2.0f - (float) ((juce::jlimit (-60.0, 0.0, d) + 60.0) / 60.0) * (plot.getHeight() - 6.0f); };
            for (int k = 1; k <= count; ++k)
            {
                const float x = plot.getX() + 4.0f + bw * (k - 1);
                if (k <= tf.harmonicCount && tf.harmonicsDb[k - 1] > -60.0)
                {
                    const float y = yOf (tf.harmonicsDb[k - 1]);
                    g.setColour (c::rose.withAlpha (0.35f));
                    g.fillRect (juce::Rectangle<float> (x + bw * 0.12f, y, bw * 0.76f, plot.getBottom() - 2.0f - y));
                    g.setColour (c::rose);
                    g.fillRect (juce::Rectangle<float> (x + bw * 0.12f, y, bw * 0.76f, 2.0f));
                }
                if (you && k <= af.harmonicCount && af.harmonicsDb[k - 1] > -60.0)
                {
                    const float y = yOf (af.harmonicsDb[k - 1]);
                    g.setColour (c::you);
                    g.fillRect (juce::Rectangle<float> (x + bw * 0.34f, y, bw * 0.32f, plot.getBottom() - 2.0f - y));
                }
            }
            g.setFont (fonts.mono (11.5f));
            g.setColour (col::textOff);
            for (int k : { 1, 2, 4, 8, 16 })
                g.drawText (juce::String (k), juce::Rectangle<float> (plot.getX() + 4.0f + bw * (k - 1), plot.getBottom() + 2.0f, bw, 15.0f), juce::Justification::centred);
        }
    };

    class BrightnessGraph : public Section
    {
    public:
        BrightnessGraph (const Fonts& f, const View& v) : Section (f, v, "Brightness") {}
        void paintContent (juce::Graphics& g) override
        {
            auto in = inner();
            legend (g, fonts, getLocalBounds().reduced (14, 0).withTrimmedTop (8).withHeight (24), view.has());
            auto plot = in.withTrimmedBottom (18).toFloat();
            grid (g, plot, 4, 4);
            if (view.target == nullptr) return;
            const auto& tf = view.target->features;
            const auto& af = view.shown.attempt;
            const bool you = view.has() && af.ok;
            const double fs = tf.frameSeconds > 0 ? tf.frameSeconds : 0.005;
            const double span = juce::jmax (0.6, (tf.noteOff - tf.onset) / tf.sampleRate + 0.2);
            // harmonic number on a log scale, fitted to both curves
            double lo = 1.0e9, hi = 0.0;
            auto range = [&] (const Features& f)
            {
                for (auto b : f.bright) if (b > 0.0f) { lo = juce::jmin (lo, (double) b); hi = juce::jmax (hi, (double) b); }
            };
            range (tf);
            if (you) range (af);
            if (hi <= 0.0) { lo = 1.0; hi = 8.0; }
            lo = juce::jmax (0.5, lo / 1.4); hi = juce::jmin (64.0, hi * 1.4);
            if (hi / lo < 4.0) { const double m = std::sqrt (hi * lo); lo = m / 2.0; hi = m * 2.0; }
            auto yOf = [&] (double b)
            {
                const double l = (std::log2 (juce::jlimit (lo, hi, b)) - std::log2 (lo)) / (std::log2 (hi) - std::log2 (lo));
                return plot.getBottom() - 3.0f - (float) l * (plot.getHeight() - 6.0f);
            };
            auto curve = [&] (const Features& f, juce::Colour cl, float thick)
            {
                juce::Path p;
                const int on = (int) (f.onset / f.sampleRate / fs);
                bool started = false;
                for (size_t i = (size_t) juce::jmax (0, on); i < f.bright.size(); ++i)
                {
                    const double t = ((double) i - on) * fs;
                    if (t > span) break;
                    if (f.bright[i] <= 0.0f) { started = false; continue; }
                    const float x = plot.getX() + 2.0f + (float) (t / span) * (plot.getWidth() - 4.0f), y = yOf (f.bright[i]);
                    if (! started) { p.startNewSubPath (x, y); started = true; }
                    else p.lineTo (x, y);
                }
                g.setColour (cl);
                g.strokePath (p, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            };
            curve (tf, c::rose, 2.2f);
            if (you) curve (af, c::you, 1.8f);
            g.setFont (fonts.mono (11.5f));
            g.setColour (col::textOff);
            g.drawText ("bright", juce::Rectangle<float> (plot.getX() + 6.0f, plot.getY() + 4.0f, 80.0f, 14.0f), juce::Justification::centredLeft);
            g.drawText ("dark", juce::Rectangle<float> (plot.getX() + 6.0f, plot.getBottom() - 18.0f, 80.0f, 14.0f), juce::Justification::centredLeft);
            g.drawText ("time", juce::Rectangle<float> (plot.getX(), plot.getBottom() + 2.0f, plot.getWidth(), 15.0f), juce::Justification::centred);
        }
    };

    // =================================================================================================
    // The match and the tips

    class MatchPanel : public Section
    {
    public:
        MatchPanel (const Fonts& f, const View& v) : Section (f, v, "Match") {}
        float flash = 0.0f;

        void paintContent (juce::Graphics& g) override
        {
            auto in = inner();
            auto top = in.removeFromTop (juce::jmin (150, in.getHeight() / 2));
            auto ring = top.removeFromLeft (top.getHeight()).toFloat().reduced (6.0f);
            const bool has = view.has();
            const double m = has ? view.shown.result.match : 0.0;
            const auto colr = m >= 85.0 ? col::good : c::rose;

            // ring
            const float th = ring.getWidth() * 0.075f;
            juce::Path bg;
            bg.addCentredArc (ring.getCentreX(), ring.getCentreY(), ring.getWidth() * 0.5f - th, ring.getHeight() * 0.5f - th, 0.0f,
                              -juce::MathConstants<float>::pi * 0.8f, juce::MathConstants<float>::pi * 0.8f, true);
            g.setColour (col::inset);
            g.strokePath (bg, juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            if (has)
            {
                juce::Path fg;
                fg.addCentredArc (ring.getCentreX(), ring.getCentreY(), ring.getWidth() * 0.5f - th, ring.getHeight() * 0.5f - th, 0.0f,
                                  -juce::MathConstants<float>::pi * 0.8f, -juce::MathConstants<float>::pi * 0.8f + juce::MathConstants<float>::pi * 1.6f * (float) (m / 100.0), true);
                g.setColour (colr.withAlpha (0.25f + 0.3f * flash));
                g.strokePath (fg, juce::PathStrokeType (th * 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (colr);
                g.strokePath (fg, juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            g.setColour (has ? col::text : col::textOff);
            g.setFont (fonts.bold (ring.getHeight() * 0.3f));
            g.drawText (has ? juce::String (juce::roundToInt (m)) : juce::String ("--"), ring.withTrimmedBottom (ring.getHeight() * 0.12f), juce::Justification::centred);
            drawLabel (g, fonts, has ? "% MATCH" : "NO TRY YET", ring.toNearestInt().withTrimmedTop ((int) (ring.getHeight() * 0.6f)).withHeight (16),
                       juce::Justification::centred, col::textMuted, 11.5f);

            // stars, best
            auto side = top.withTrimmedLeft (12);
            auto starRow = side.removeFromTop (44).toFloat();
            const int stars = has ? view.shown.result.stars : 0;
            for (int i = 0; i < 3; ++i)
                drawStar (g, { starRow.getX() + 18.0f + i * 38.0f, starRow.getCentreY() + 4.0f }, 15.0f, i < stars, c::gold);
            side.removeFromTop (6);
            drawLabel (g, fonts, "Best", side.removeFromTop (16), juce::Justification::centredLeft, col::label, 11.5f);
            g.setColour (col::text);
            g.setFont (fonts.semi (19.0f));
            auto bestRow = side.removeFromTop (26);
            g.drawText (view.shown.best > 0.0 ? percent (view.shown.best) : juce::String ("-"), bestRow.removeFromLeft (64), juce::Justification::centredLeft);
            for (int i = 0; i < 3; ++i)
                drawStar (g, { (float) bestRow.getX() + 9.0f + i * 20.0f, (float) bestRow.getCentreY() }, 7.5f, i < view.shown.bestStars, c::gold);
            if (view.shown.newBest && has)
            {
                g.setColour (c::gold);
                g.setFont (fonts.label (12.0f));
                g.drawText ("NEW BEST", side.removeFromTop (18), juce::Justification::centredLeft);
            }

            // tips
            in.removeFromTop (10);
            drawLabel (g, fonts, "Next moves", in.removeFromTop (18), juce::Justification::centredLeft, col::label, 12.0f);
            in.removeFromTop (6);
            const auto& r = view.shown.result;
            if (! has)
            {
                const auto msg = r.problem.empty() ? juce::String ("Play the target with LISTEN, then rebuild it on your synth and play the note. The tips show up here.")
                                                   : u8 (r.problem);
                drawWrapped (g, msg, in, fonts.text (14.5f), r.problem.empty() ? col::textMuted : col::warn);
                return;
            }
            if (r.tips.empty())
            {
                drawWrapped (g, r.match >= 93.0 ? "Spot on. Nothing left to fix: on to the next one." : "Close everywhere. Fine-tune by ear, or try the next one.",
                             in, fonts.text (14.5f), col::goodSoft);
            }
            int n = 0;
            for (const auto& tp : r.tips)
            {
                if (n == 3 || in.getHeight() < 30) break;
                const auto font = fonts.text (14.5f);
                const int h = wrappedHeight (u8 (tp.text), in.getWidth() - 26, font) + 10;
                auto row = in.removeFromTop (h);
                auto badge = row.removeFromLeft (20).withHeight (20).toFloat();
                g.setColour (n == 0 ? c::roseWell : col::key);
                g.fillRoundedRectangle (badge, 4.0f);
                g.setColour (n == 0 ? c::roseSoft : col::textMuted);
                g.setFont (fonts.bold (13.0f));
                g.drawText (juce::String (n + 1), badge, juce::Justification::centred);
                drawWrapped (g, u8 (tp.text), row.withTrimmedLeft (8), font, n == 0 ? col::text : col::textMuted);
                ++n;
            }
            if (! r.note.empty() && in.getHeight() > 24)
                drawWrapped (g, u8 (r.note), in.withTrimmedTop (4), fonts.text (13.0f), col::warn);
        }
    };

    class DetailsPanel : public Section
    {
    public:
        DetailsPanel (const Fonts& f, const View& v) : Section (f, v, "Details") {}
        void paintContent (juce::Graphics& g) override
        {
            auto in = inner();
            const int level = view.target != nullptr ? view.target->challenge.level : 1;
            auto head = in.removeFromTop (16);
            drawLabel (g, fonts, "Target", head.withTrimmedLeft (in.getWidth() - 196).withWidth (96), juce::Justification::centredRight, c::roseDim, 11.0f);
            drawLabel (g, fonts, "You", head.withTrimmedLeft (in.getWidth() - 100), juce::Justification::centredRight, col::textOff, 11.0f);
            const int rowH = juce::jmax (22, in.getHeight() / (int) Dim::count);
            for (int i = 0; i < (int) Dim::count; ++i)
            {
                const auto d = (Dim) i;
                auto row = in.removeFromTop (rowH);
                const bool counts = dimInLevel (d, level);
                const DimResult* dr = view.has() ? &view.shown.result.dims[(size_t) i] : nullptr;
                const bool scored = dr != nullptr && dr->scored;
                auto name = row.removeFromLeft (row.getWidth() - 196);
                g.setColour (counts ? col::text : col::textOff);
                g.setFont (fonts.semi (13.0f));
                g.drawFittedText (u8 (dimName (d)), name.removeFromTop (rowH - 7), juce::Justification::centredLeft, 1, 0.8f);
                // bar
                auto bar = name.removeFromTop (4).withTrimmedRight (10).toFloat();
                g.setColour (col::inset);
                g.fillRoundedRectangle (bar, 2.0f);
                if (scored)
                {
                    const auto colr = dr->score >= 85.0 ? col::good : dr->score >= 60.0 ? col::warn : col::danger;
                    g.setColour (colr);
                    g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * (float) (dr->score / 100.0)), 2.0f);
                }
                g.setFont (fonts.mono (11.5f));
                if (! counts)
                {
                    g.setColour (col::textOff);
                    g.drawText ("from level " + juce::String (d == Dim::detune ? 4 : d >= Dim::filterEnv ? 3 : 2), row, juce::Justification::centredRight);
                    continue;
                }
                if (dr == nullptr) continue;
                g.setColour (c::roseSoft.withAlpha (0.9f));
                g.drawFittedText (u8 (dr->target), row.removeFromLeft (96), juce::Justification::centredRight, 1, 0.7f);
                g.setColour (scored ? col::text : col::textOff);
                g.drawFittedText (u8 (dr->yours), row.withTrimmedLeft (6), juce::Justification::centredRight, 1, 0.7f);
            }
        }
    };

    // =================================================================================================
    // The training list

    class TrainingPanel : public Section
    {
    public:
        TrainingPanel (const Fonts& f, const View& v, Processor& p) : Section (f, v, "Training"), proc (p)
        {
            for (int i = 0; i < numLevels; ++i)
            {
                auto* b = levelTabs.add (new juce::TextButton (juce::String (i + 1)));
                b->setClickingTogglesState (false);
                b->onClick = [this, i] { shownLevel = i + 1; repaint(); refreshButtons(); if (onLevel) onLevel (shownLevel); };
                b->setTooltip (levelInfo (i + 1).name);
                addAndMakeVisible (b);
            }
            for (auto* b : { &endless, &sample })
            {
                b->getProperties().set ("caps", true);
                addAndMakeVisible (*b);
            }
            endless.onClick = [this] { proc.selectEndless (shownLevel, true); };
            endless.setTooltip ("A new target made just now, for the level shown above. Endless.");
            sample.onClick = [this] { if (onLoadSample) onLoadSample(); };
            sample.setTooltip ("Use your own recording of one note (WAV, AIFF, FLAC) as the target. Or drop the file anywhere.");
        }

        std::function<void()> onLoadSample;
        std::function<void (int)> onLevel;
        int shownLevel = 1;

        void refreshButtons()
        {
            for (int i = 0; i < numLevels; ++i) levelTabs[i]->setToggleState (shownLevel == i + 1, juce::dontSendNotification);
            const auto& s = proc.selection();
            endless.setToggleState (s.source == Source::endless, juce::dontSendNotification);
            sample.setToggleState (s.source == Source::sample, juce::dontSendNotification);
            endless.setButtonText (s.source == Source::endless ? "New endless target" : "Endless mode");
        }

        void resized() override
        {
            auto in = inner();
            auto tabs = in.removeFromTop (34);
            const int w = tabs.getWidth() / numLevels;
            for (int i = 0; i < numLevels; ++i) levelTabs[i]->setBounds (tabs.removeFromLeft (w).reduced (i == 0 ? 0 : 3, 0).withTrimmedRight (i == numLevels - 1 ? 0 : 0));
            auto bottom = in.removeFromBottom (82);
            endless.setBounds (bottom.removeFromTop (36));
            bottom.removeFromTop (8);
            sample.setBounds (bottom.removeFromTop (36));
            listArea = in.withTrimmedTop (8).withTrimmedBottom (10);
        }

        void paintContent (juce::Graphics& g) override
        {
            const auto& info = levelInfo (shownLevel);
            auto r = listArea;
            g.setColour (col::text);
            g.setFont (fonts.bold (19.0f));
            auto headRow = r.removeFromTop (26);
            g.drawText ("LEVEL " + juce::String (shownLevel) + "  " + info.name, headRow, juce::Justification::centredLeft);
            // stars of this level
            const int total = proc.totalStars (shownLevel);
            g.setColour (c::gold);
            g.setFont (fonts.semi (14.0f));
            g.drawText (juce::String (total) + " / 24", headRow, juce::Justification::centredRight);
            drawStar (g, { (float) headRow.getRight() - 58.0f, (float) headRow.getCentreY() }, 7.0f, true, c::gold);
            r.removeFromTop (2);
            r.removeFromTop (drawWrapped (g, u8 (info.scored), r, fonts.semi (12.5f), c::roseDim) + 4);
            r.removeFromTop (drawWrapped (g, u8 (info.intro), r, fonts.text (13.0f), col::textMuted) + 10);

            rows.clear();
            const auto& sel = proc.selection();
            const int rowH = juce::jlimit (30, 54, r.getHeight() / 8);
            const bool twoLines = rowH >= 46;
            int i = 0;
            for (const auto& ch : challenges())
            {
                if (ch.level != shownLevel) { ++i; continue; }
                auto row = r.removeFromTop (rowH);
                rows.push_back ({ row, i });
                const bool on = sel.source == Source::challenge && sel.index == i;
                const bool hov = hover == i;
                if (on || hov)
                {
                    g.setColour (on ? c::roseWell : col::key);
                    g.fillRoundedRectangle (row.toFloat().reduced (0.0f, 1.5f), 5.0f);
                    if (on) { g.setColour (c::roseEdge); g.drawRoundedRectangle (row.toFloat().reduced (0.5f, 2.0f), 5.0f, 1.0f); }
                }
                auto in = row.reduced (10, 0);
                g.setColour (col::textOff);
                g.setFont (fonts.mono (12.0f));
                g.drawText (juce::String (ch.id).fromLastOccurrenceOf ("-", false, false), in.removeFromLeft (24), juce::Justification::centredLeft);
                auto starsArea = in.removeFromRight (58);
                const int st = proc.starsFor (ch.id);
                for (int s = 0; s < 3; ++s)
                    drawStar (g, { (float) starsArea.getX() + 9.0f + s * 19.0f, (float) starsArea.getCentreY() }, 7.0f, s < st, c::gold);
                const double best = proc.bestFor (ch.id);
                if (best > 0.0)
                {
                    g.setColour (col::textOff);
                    g.setFont (fonts.mono (11.5f));
                    g.drawText (percent (best), in.removeFromRight (40), juce::Justification::centredRight);
                }
                g.setColour (on ? c::roseSoft : col::text);
                g.setFont (fonts.semi (15.0f));
                if (twoLines)
                {
                    auto lines = in.withSizeKeepingCentre (in.getWidth(), 38);
                    g.drawFittedText (u8 (ch.name), lines.removeFromTop (20), juce::Justification::centredLeft, 1, 0.85f);
                    g.setColour (on ? c::roseSoft.withAlpha (0.7f) : col::textOff);
                    g.setFont (fonts.text (12.5f));
                    g.drawFittedText (u8 (ch.blurb), lines, juce::Justification::centredLeft, 1, 1.0f);
                }
                else g.drawFittedText (u8 (ch.name), in, juce::Justification::centredLeft, 1, 0.85f);
                ++i;
            }
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            Section::mouseMove (e);
            int h = -1;
            for (auto& rw : rows) if (rw.r.contains (e.getPosition())) h = rw.index;
            if (h != hover) { hover = h; repaint(); }
        }
        void mouseExit (const juce::MouseEvent& e) override { Section::mouseExit (e); hover = -1; repaint(); }
        void mouseDown (const juce::MouseEvent& e) override
        {
            Section::mouseDown (e);
            for (auto& rw : rows) if (rw.r.contains (e.getPosition())) proc.selectChallenge (rw.index);
        }

    private:
        struct Row { juce::Rectangle<int> r; int index; };
        Processor& proc;
        juce::OwnedArray<juce::TextButton> levelTabs;
        juce::TextButton endless { "Endless mode" }, sample { "Your sample..." };
        juce::Rectangle<int> listArea;
        std::vector<Row> rows;
        int hover = -1;
    };

    // =================================================================================================
    // The target card: name, story, LISTEN / TRY, the hint, what happens now

    class CardPanel : public Section
    {
    public:
        CardPanel (const Fonts& f, const View& v, Processor& p) : Section (f, v, "Target"), proc (p)
        {
            for (auto* b : { &listen, &tryIt })
            {
                b->getProperties().set ("big", true);
                addAndMakeVisible (*b);
            }
            listen.getProperties().set ("solid", true);
            listen.onClick = [this] { proc.listen(); };
            listen.setTooltip ("Play the target sound (space bar).");
            tryIt.onClick = [this] { if (proc.phase() == Phase::capturing || proc.phase() == Phase::playingTarget) proc.stop(); else proc.tryNow(); };
            tryIt.setTooltip ("Play the note on your synth over MIDI and score what comes back.");
            for (auto* b : { &hint, &prev, &next })
            {
                b->getProperties().set ("caps", true);
                addAndMakeVisible (*b);
            }
            hint.onClick = [this] { proc.revealHint(); hintOpen = true; hint.setVisible (false); repaint(); };
            hint.setTooltip ("Show the recipe. Then this target gives at most two stars.");
            prev.onClick = [this] { proc.step (-1); };
            next.onClick = [this] { proc.step (1); };
            prev.setTooltip ("Previous target");
            next.setTooltip ("Next target");
        }

        void targetChanged()
        {
            hintOpen = proc.hintShown();
            hint.setVisible (! hintOpen);
            const bool endless = proc.selection().source == Source::endless;
            next.setButtonText (endless ? "New" : juce::String::fromUTF8 ("\xE2\x96\xB6"));
            prev.setVisible (! endless && proc.selection().source == Source::challenge);
            next.setVisible (proc.selection().source != Source::sample);
            resized();
            repaint();
        }

        void update()
        {
            const bool autoMode = proc.autoPlay();
            tryIt.setVisible (autoMode);
            const auto ph = proc.phase();
            tryIt.setButtonText (ph == Phase::capturing && autoMode ? "Stop" : "Try");
            listen.setButtonText (ph == Phase::playingTarget ? "Playing" : "Listen");
            auto s = proc.statusText();
            const float hp = proc.holdProgress(), pp = proc.playProgress();
            const float lvl = proc.inputLevel();
            if (s != status || std::abs (hp - hold) > 0.004f || std::abs (pp - play) > 0.004f || std::abs (lvl - level) > 0.002f || ph != lastPhase)
            {
                status = s; hold = hp; play = pp; level = lvl; lastPhase = ph;
                repaint (statusArea.expanded (4));
            }
        }

        void resized() override
        {
            auto in = inner();
            auto nav = juce::Rectangle<int> (getWidth() - 14 - 96, 8, 96, 26);
            next.setBounds (nav.removeFromRight (proc.selection().source == Source::endless ? 64 : 44));
            nav.removeFromRight (6);
            prev.setBounds (nav.removeFromRight (44));
            statusArea = in.removeFromBottom (58);
            auto buttons = in.removeFromBottom (48);
            in.removeFromBottom (8);
            listen.setBounds (buttons.removeFromLeft (150));
            buttons.removeFromLeft (10);
            tryIt.setBounds (buttons.removeFromLeft (150));
            hint.setBounds (buttons.removeFromRight (110).withSizeKeepingCentre (110, 34));
            textArea = in;
        }

        void paintContent (juce::Graphics& g) override
        {
            if (view.target == nullptr) return;
            const auto& t = *view.target;
            auto r = textArea;
            // chips: level, key
            auto chips = r.removeFromTop (24);
            auto chip = [&] (const juce::String& s, juce::Colour fill, juce::Colour text)
            {
                const int w = juce::roundToInt (textWidth (fonts.label (11.5f), swtd::upper (s))) + 18;
                auto c = chips.removeFromLeft (w).toFloat();
                g.setColour (fill);
                g.fillRoundedRectangle (c, 4.0f);
                drawLabel (g, fonts, s, c.toNearestInt(), juce::Justification::centred, text, 11.5f);
                chips.removeFromLeft (8);
            };
            const auto src = proc.selection().source;
            chip (src == Source::endless ? "Endless" : src == Source::sample ? "Your sample" : "Level " + juce::String (t.challenge.level) + "  " + levelInfo (t.challenge.level).name,
                  c::roseWell, c::roseSoft);
            chip ("Play " + juce::String (noteName (t.note)) + "  (MIDI " + juce::String (t.note) + ")", col::key, col::text);
            chip ("Hold " + juce::String (t.hold, 1) + " s", col::key, col::text);
            if (src != Source::challenge) chip ("Scored as level " + juce::String (t.challenge.level), col::key, col::textMuted);

            r.removeFromTop (8);
            g.setColour (col::text);
            g.setFont (fonts.bold (30.0f));
            g.drawFittedText (u8 (t.challenge.name), r.removeFromTop (36), juce::Justification::centredLeft, 1, 0.8f);
            r.removeFromTop (2);
            r.removeFromTop (drawWrapped (g, u8 (t.challenge.blurb), r, fonts.text (15.5f), col::textMuted) + 8);
            if (hintOpen && r.getHeight() > 16)
            {
                auto box = r.withHeight (juce::jmin (r.getHeight(), wrappedHeight (u8 (t.challenge.hint), r.getWidth() - 24, fonts.text (13.5f)) + 14));
                g.setColour (c::roseWell.withAlpha (0.6f));
                g.fillRoundedRectangle (box.toFloat(), 5.0f);
                g.setColour (c::roseEdge);
                g.fillRect (box.withWidth (3));
                drawWrapped (g, u8 (t.challenge.hint), box.reduced (12, 7), fonts.text (13.5f), c::roseSoft);
            }

            // status: progress bar, what to do, input meter
            auto s = statusArea.withTrimmedTop (8);
            auto meter = s.removeFromRight (120);
            auto bar = s.removeFromTop (8).toFloat();
            g.setColour (col::inset);
            g.fillRoundedRectangle (bar, 3.0f);
            if (play >= 0.0f)
            {
                g.setColour (c::rose);
                g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * play), 3.0f);
            }
            else if (hold >= 0.0f)
            {
                g.setColour (hold >= 1.0f ? col::good : c::you);
                g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jmin (1.0f, hold)), 3.0f);
            }
            s.removeFromTop (6);
            const bool yourTurn = lastPhase == Phase::armed || (lastPhase == Phase::capturing && ! proc.autoPlay());
            if (yourTurn)
                swtd::drawLed (g, { (float) s.getX() + 6.0f, (float) s.getY() + 14.0f }, 9.0f, lastPhase == Phase::capturing ? col::good : c::rose,
                               lastPhase == Phase::capturing || (juce::Time::getMillisecondCounter() / 500) % 2 == 0);
            g.setColour (yourTurn ? col::text : col::textMuted);
            g.setFont (fonts.semi (15.5f));
            g.drawFittedText (status, s.withTrimmedLeft (yourTurn ? 20 : 0).withHeight (28), juce::Justification::centredLeft, 1, 0.8f);

            // input meter
            meter = meter.withTrimmedLeft (12).withTrimmedTop (14);
            drawLabel (g, fonts, "Input", meter.removeFromTop (15), juce::Justification::centredLeft, col::label, 11.0f);
            auto m = meter.removeFromTop (8).toFloat();
            g.setColour (col::inset);
            g.fillRoundedRectangle (m, 3.0f);
            const float db = juce::Decibels::gainToDecibels (level, -60.0f);
            const float frac = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
            g.setColour (db > -1.0f ? col::danger : db > -48.0f ? col::good : col::textOff);
            g.fillRoundedRectangle (m.withWidth (m.getWidth() * frac), 3.0f);
        }

    private:
        Processor& proc;
        Btn listen { "Listen" }, tryIt { "Try" };
        juce::TextButton hint { "Hint" }, prev { juce::String::fromUTF8 ("\xE2\x97\x80") }, next { juce::String::fromUTF8 ("\xE2\x96\xB6") };
        juce::Rectangle<int> statusArea, textArea;
        juce::String status;
        float hold = -1.0f, play = -1.0f, level = 0.0f;
        Phase lastPhase = Phase::idle;
        bool hintOpen = false;
    };

    // =================================================================================================
    // How it works

    class HelpOverlay : public juce::Component
    {
    public:
        explicit HelpOverlay (const Fonts& f) : fonts (f) { setWantsKeyboardFocus (true); }
        std::function<void()> onClose;
        void paint (juce::Graphics& g) override
        {
            g.fillAll (juce::Colours::black.withAlpha (0.72f));
            auto box = getLocalBounds().withSizeKeepingCentre (760, 560);
            swtd::drawPanel (g, box.toFloat(), 9.0f);
            auto r = box.reduced (34, 28);
            g.setColour (col::text);
            g.setFont (fonts.bold (28.0f));
            g.drawText ("HOW R3PL1C4 WORKS", r.removeFromTop (38), juce::Justification::centredLeft);
            r.removeFromTop (6);
            const char* steps[][2] = {
                { "Connect", "Put R3PL1C4 on the track where your hardware synth comes in (its audio input). In the app, pick your interface's input under AUDIO / MIDI." },
                { "Listen", "Pick a target on the left and press LISTEN. Hear it a few times: what's the wave, how bright, how does it start and end?" },
                { "Rebuild", "Turn the knobs on your own synth. Then play the key shown on the card and hold it until the bar is full. R3PL1C4 hears it, scores it and tells you what to change next." },
                { "AUTO-PLAY", "R3PL1C4 can also play the note itself over MIDI (TRY, or LOOP while you tweak). Route its MIDI out to your synth: works in Bitwig, Reaper, Cubase, FL Studio and the app." },
                { "0MN1 LINK", "With 0MN1 open in the browser, its R3PL1C4 panel shows the match next to the synth editor and plays your synth after every knob turn." },
                { "Stars", "75 % = one star, 85 % = two, 93 % = three. A hint costs one. Endless mode makes new targets for any level; or load your own sample." },
            };
            for (auto& s : steps)
            {
                auto row = r.removeFromTop (72);
                drawLabel (g, fonts, s[0], row.removeFromLeft (130).withHeight (22), juce::Justification::centredLeft, c::rose, 13.0f);
                drawWrapped (g, s[1], row, fonts.text (15.0f), col::textMuted);
            }
            g.setColour (col::textOff);
            g.setFont (fonts.text (13.0f));
            g.drawText ("Click anywhere or press ESC to close.", r, juce::Justification::bottomRight);
        }
        void mouseDown (const juce::MouseEvent&) override { if (onClose) onClose(); }
        bool keyPressed (const juce::KeyPress& k) override { if (k == juce::KeyPress::escapeKey && onClose) { onClose(); return true; } return false; }
    private:
        const Fonts& fonts;
    };

    // The veil behind a zoomed section, with its X.
    class Veil : public juce::Component
    {
    public:
        Veil() { setWantsKeyboardFocus (true); }
        std::function<void()> onClose;
        juce::Rectangle<int> hole;
        juce::Rectangle<float> closeBox() const { return juce::Rectangle<float> (30.0f, 30.0f).withCentre ({ (float) hole.getRight() - 4.0f, (float) hole.getY() + 4.0f }); }
        void paint (juce::Graphics& g) override
        {
            g.fillAll (juce::Colours::black.withAlpha (0.78f));
            auto b = closeBox();
            g.setColour (col::panelTop);
            g.fillEllipse (b);
            g.setColour (col::borderHi);
            g.drawEllipse (b.reduced (0.5f), 1.0f);
            g.setColour (col::text);
            g.drawLine (b.getX() + 10, b.getY() + 10, b.getRight() - 10, b.getBottom() - 10, 2.0f);
            g.drawLine (b.getRight() - 10, b.getY() + 10, b.getX() + 10, b.getBottom() - 10, 2.0f);
        }
        void mouseDown (const juce::MouseEvent&) override { if (onClose) onClose(); }
        bool keyPressed (const juce::KeyPress& k) override { if (k == juce::KeyPress::escapeKey && onClose) { onClose(); return true; } return false; }
    };

    // =================================================================================================
    // The whole window, drawn at 1280 x 800 and scaled

    class Editor::Content : public juce::Component, public juce::KeyListener
    {
    public:
        using juce::Component::keyPressed;
        Content (Processor& p, Editor& e, const Fonts& f)
            : proc (p), editor (e), fonts (f),
              training (f, view, p), card (f, view, p), envelope (f, view), harmonics (f, view), brightness (f, view),
              match (f, view), details (f, view), help (f),
              channel (f, "MIDI ch", 1, 16, 1), transpose (f, "Key", -24, 24, 0)
        {
            for (auto* s : sections()) { addAndMakeVisible (s); s->onZoom = [this] (Section* x) { zoom (x); }; }

            training.onLoadSample = [this] { chooseSample(); };
            for (auto* b : { &modeEars, &modeAuto })
            {
                b->setClickingTogglesState (false);
                b->getProperties().set ("caps", true);
                addAndMakeVisible (*b);
            }
            modeEars.onClick = [this] { setParam ("autoPlay", 0.0f); };
            modeAuto.onClick = [this] { setParam ("autoPlay", 1.0f); };
            modeEars.onRight = modeAuto.onRight = [this] { hostMenu ("autoPlay"); };
            modeEars.setTooltip ("You play the note on your synth. R3PL1C4 waits for it and listens.");
            modeAuto.setTooltip ("R3PL1C4 plays the note on your synth over MIDI (route its MIDI out to the synth).");

            for (auto* b : { &loop, &monitor })
            {
                b->setClickingTogglesState (false);
                b->getProperties().set ("led", true);
                b->getProperties().set ("caps", true);
                addAndMakeVisible (*b);
            }
            loop.onClick = [this] { setParam ("loop", loop.getToggleState() ? 0.0f : 1.0f); };
            loop.onRight = [this] { hostMenu ("loop"); };
            loop.setTooltip ("AUTO-PLAY again and again while you turn knobs: the match updates every couple of seconds.");
            monitor.onClick = [this] { setParam ("monitor", monitor.getToggleState() ? 0.0f : 1.0f); };
            monitor.onRight = [this] { hostMenu ("monitor"); };
            monitor.setTooltip ("Pass your synth's input through to the output (off when you hear it elsewhere).");

            channel.onChange = [this] (int v) { setParamValue ("midiChannel", (float) v); };
            channel.onRight = [this] { hostMenu ("midiChannel"); };
            channel.setTooltip ("The MIDI channel AUTO-PLAY uses.");
            transpose.onChange = [this] (int v) { setParamValue ("transpose", (float) v); };
            transpose.onRight = [this] { hostMenu ("transpose"); };
            transpose.text = [] (int v) { return v == 0 ? juce::String ("0") : (v > 0 ? "+" : "") + juce::String (v) + " st"; };
            transpose.setTooltip ("Move the targets up or down, e.g. when your synth only plays higher notes.");
            addAndMakeVisible (channel);
            addAndMakeVisible (transpose);

            targetLevel.setSliderStyle (juce::Slider::LinearHorizontal);
            targetLevel.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            targetLevelAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.params, "targetLevel", targetLevel);
            targetLevel.setTooltip ("How loud the target plays.");
            targetLevel.addMouseListener (&rightClick, false);
            rightClick.fn = [this] { hostMenu ("targetLevel"); };
            addAndMakeVisible (targetLevel);

            helpBtn.onClick = [this] { showHelp (true); };
            helpBtn.setTooltip ("How it works");
            addAndMakeVisible (helpBtn);
            addAndMakeVisible (kofi);
            if (proc.isStandalone())
            {
                audioBtn.getProperties().set ("caps", true);
                audioBtn.onClick = [] {
                   #if JucePlugin_Build_Standalone
                    if (auto* h = juce::StandalonePluginHolder::getInstance()) h->showAudioSettingsDialog();
                   #endif
                };
                audioBtn.setTooltip ("Audio input (your synth), output and MIDI out.");
                addAndMakeVisible (audioBtn);
            }

            addChildComponent (veil);
            veil.onClose = [this] { zoom (nullptr); };
            addChildComponent (help);
            help.onClose = [this] { showHelp (false); };
            addKeyListener (this);
            setWantsKeyboardFocus (true);

            tooltip = std::make_unique<juce::TooltipWindow> (this, 600);
            refresh (true);
            card.targetChanged();
            training.shownLevel = proc.target() != nullptr ? proc.target()->challenge.level : 1;
            training.refreshButtons();
            if (proc.settings().getBoolValue ("helpSeen", false) == false)
            {
                proc.settings().setValue ("helpSeen", true);
                showHelp (true);
            }
        }

        ~Content() override { zoomAnim.stop(); removeKeyListener (this); }

        std::vector<Section*> sections() { return { &training, &card, &envelope, &harmonics, &brightness, &match, &details }; }

        void targetChanged()
        {
            refresh (true);
            card.targetChanged();
            if (auto t = proc.target(); t != nullptr && proc.selection().source == Source::challenge) training.shownLevel = t->challenge.level;
            training.refreshButtons();
            repaint();
        }

        void refresh (bool full)
        {
            const int seq = proc.shownSeq();
            if (full || seq != lastSeq || view.target != proc.target())
            {
                lastSeq = seq;
                view.target = proc.target();
                const bool before = view.shown.result.ok;
                view.shown = proc.shown();
                if (view.shown.result.ok && (! before || full == false)) match.flash = 1.0f;
                for (auto* s : sections()) s->repaint();
            }
            card.update();
            const bool autoMode = proc.autoPlay();
            modeEars.setToggleState (! autoMode, juce::dontSendNotification);
            modeAuto.setToggleState (autoMode, juce::dontSendNotification);
            loop.setVisible (autoMode);
            channel.setVisible (autoMode);
            loop.setToggleState (proc.looping(), juce::dontSendNotification);
            monitor.setToggleState (proc.params.getRawParameterValue ("monitor")->load() > 0.5f, juce::dontSendNotification);
            channel.set ((int) proc.params.getRawParameterValue ("midiChannel")->load());
            transpose.set ((int) proc.params.getRawParameterValue ("transpose")->load());
            const bool lk = proc.link().connected();
            if (lk != linkOn) { linkOn = lk; repaint (linkArea); }
            if (match.flash > 0.0f) { match.flash = juce::jmax (0.0f, match.flash - 0.05f); match.repaint(); }
        }

        void paint (juce::Graphics& g) override
        {
            swtd::drawBackground (g, getLocalBounds().toFloat());
            auto head = juce::Rectangle<int> (0, 0, W, 64);
            g.setColour (col::chrome);
            g.fillRect (head);
            g.setColour (col::border);
            g.fillRect (0, 63, W, 1);

            auto r = head.reduced (20, 10);
            g.setColour (col::brand);
            g.setFont (fonts.label (11.0f).withExtraKerningFactor (0.3f));
            g.drawText ("SWTD AUDIO", r.withHeight (14), juce::Justification::topLeft);
            g.setColour (col::textOff);
            g.setFont (fonts.mono (11.0f));
            g.drawText ("v" JucePlugin_VersionString, r.withTrimmedLeft (104).withHeight (14), juce::Justification::topLeft);
            g.setColour (col::text);
            g.setFont (fonts.bold (27.0f).withExtraKerningFactor (0.06f));
            swtd::drawName (g, "R3PL1C4", r.withTrimmedTop (14).withWidth (140));
            g.setColour (col::textMuted);
            g.setFont (fonts.text (14.0f));
            g.drawText ("sound design training", r.withTrimmedTop (16).withTrimmedLeft (142).withWidth (200), juce::Justification::centredLeft);

            drawLabel (g, fonts, "Mode", juce::Rectangle<int> (modeEars.getX(), 4, 100, 16), juce::Justification::centredLeft, col::label, 11.5f);
            drawLabel (g, fonts, "Target level", juce::Rectangle<int> (targetLevel.getX() + 4, 4, 110, 16), juce::Justification::centredLeft, col::label, 11.5f);

            // 0MN1 link lamp
            auto l = linkArea;
            swtd::drawLed (g, { (float) l.getX() + 7.0f, (float) l.getCentreY() }, 8.0f, col::brand, linkOn);
            drawLabel (g, fonts, "0MN1", l.withTrimmedLeft (18), juce::Justification::centredLeft, linkOn ? col::text : col::textOff, 12.0f);
        }

        void resized() override
        {
            // header
            int x = 360;
            drawnHeaderControls (x);
            // body
            training.setBounds (16, 76, 290, 708);
            card.setBounds (318, 76, 600, 262);
            envelope.setBounds (318, 350, 600, 200);
            harmonics.setBounds (318, 562, 294, 222);
            brightness.setBounds (624, 562, 294, 222);
            match.setBounds (930, 76, 334, 366);
            details.setBounds (930, 454, 334, 330);
            help.setBounds (getLocalBounds());
            if (zoomedSection != nullptr) { veil.setBounds (getLocalBounds()); zoomedSection->setTransform (zoomTransform (zoomedSection)); veil.hole = zoomedSection->getBounds().transformedBy (zoomTransform (zoomedSection)); }
        }

        void drawnHeaderControls (int x)
        {
            modeEars.setBounds (x, 22, 96, 32);
            modeAuto.setBounds (x + 100, 22, 112, 32);
            x += 224;
            loop.setBounds (x, 22, 92, 32);
            channel.setBounds (x + 100, 4, 92, 50);
            x += 208;
            transpose.setBounds (x, 4, 100, 50);
            x += 112;
            targetLevel.setBounds (x, 22, 120, 32);
            x += 132;
            monitor.setBounds (x, 22, 112, 32);
            x += 124;
            linkArea = { x, 22, 70, 32 };
            kofi.setBounds (W - 20 - 36 + 3, 21, 30, 30);
            helpBtn.setBounds (W - 20 - 36 - 10 - 36, 18, 36, 36);
            if (proc.isStandalone()) audioBtn.setBounds (W - 20 - 36 - 10 - 36 - 10 - 120, 18, 120, 36);
        }

        // ---- section zoom: the section itself, scaled up (all vector, so it stays sharp)
        juce::Rectangle<int> zoomRect() const { return { 40, 76, W - 80, H - 100 }; }

        juce::AffineTransform zoomTransform (Section* s) const
        {
            const auto b = s->getBounds().toFloat();
            const auto z = zoomRect().toFloat();
            const float k = juce::jmin (z.getWidth() / b.getWidth(), z.getHeight() / b.getHeight());
            const auto target = juce::Rectangle<float> (b.getWidth() * k, b.getHeight() * k).withCentre (z.getCentre());
            return juce::AffineTransform::translation (-b.getX(), -b.getY()).scaled (k).translated (target.getX(), target.getY());
        }

        void zoom (Section* s)
        {
            if (s == zoomedSection || s == nullptr)
            {
                if (zoomedSection != nullptr)
                {
                    auto* z = zoomedSection;
                    zoomedSection = nullptr;
                    z->zoomed = false;
                    z->setTransform ({});
                    veil.setVisible (false);
                    zoomAnim.stop();
                    z->repaint();
                }
                return;
            }
            if (zoomedSection != nullptr) zoom (nullptr);
            zoomedSection = s;
            s->zoomed = true;
            const auto end = zoomTransform (s);
            veil.hole = s->getBounds().transformedBy (end);
            veil.setBounds (getLocalBounds());
            veil.setVisible (true);
            veil.toFront (true);
            s->toFront (false);
            if (animate) zoomAnim.run (*s, end);
            else s->setTransform (end);
            veil.grabKeyboardFocus();
        }

        // a short ease from the panel's place to the zoomed one
        struct ZoomAnim : juce::Timer
        {
            juce::Component* c = nullptr;
            juce::AffineTransform end;
            double t0 = 0.0;
            void run (juce::Component& comp, juce::AffineTransform e)
            {
                c = &comp; end = e; t0 = juce::Time::getMillisecondCounterHiRes();
                startTimerHz (60);
                timerCallback();
            }
            void stop() { stopTimer(); c = nullptr; }
            void timerCallback() override
            {
                if (c == nullptr) { stopTimer(); return; }
                const double p = juce::jlimit (0.0, 1.0, (juce::Time::getMillisecondCounterHiRes() - t0) / 170.0);
                const float e = (float) (1.0 - std::pow (1.0 - p, 3.0));
                const juce::AffineTransform id;
                c->setTransform (juce::AffineTransform (id.mat00 + (end.mat00 - id.mat00) * e, (end.mat01) * e, end.mat02 * e,
                                                        (end.mat10) * e, id.mat11 + (end.mat11 - id.mat11) * e, end.mat12 * e));
                if (p >= 1.0) { c->setTransform (end); stopTimer(); }
            }
        } zoomAnim;

        void showHelp (bool on)
        {
            help.setVisible (on);
            if (on) { help.toFront (true); help.grabKeyboardFocus(); }
        }

        bool keyPressed (const juce::KeyPress& k, juce::Component*) override
        {
            if (k == juce::KeyPress::escapeKey && zoomedSection != nullptr) { zoom (nullptr); return true; }
            if (k == juce::KeyPress::spaceKey) { proc.listen(); return true; }
            return false;
        }

        // ---- files
        void chooseSample()
        {
            chooser = std::make_unique<juce::FileChooser> ("Load one note as the target", juce::File (proc.settings().getValue ("lastFolder")),
                                                           "*.wav;*.aif;*.aiff;*.flac;*.ogg");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc)
                                  {
                                      if (fc.getResult().existsAsFile()) loadSample (fc.getResult());
                                  });
        }

        void loadSample (const juce::File& f)
        {
            proc.settings().setValue ("lastFolder", f.getParentDirectory().getFullPathName());
            juce::String err;
            proc.setSampleLevel (training.shownLevel);
            if (! proc.loadSample (f, err))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "R3PL1C4", err);
        }

    private:
        void setParam (const juce::String& id, float v01)
        {
            if (auto* prm = proc.params.getParameter (id))
            {
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (v01);
                prm->endChangeGesture();
            }
        }
        void setParamValue (const juce::String& id, float v)
        {
            if (auto* prm = proc.params.getParameter (id)) { prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); prm->endChangeGesture(); }
        }
        void hostMenu (const juce::String& id)
        {
            auto* ctx = editor.getHostContext();
            auto* prm = proc.params.getParameter (id);
            if (ctx == nullptr || prm == nullptr) return;
            if (auto menu = ctx->getContextMenuForParameter (prm))
                menu->getEquivalentPopupMenu().showMenuAsync (juce::PopupMenu::Options().withMousePosition());
        }
        struct RightClick : juce::MouseListener
        {
            std::function<void()> fn;
            void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu() && fn) fn(); }
        } rightClick;

        Processor& proc;
        Editor& editor;
        const Fonts& fonts;
        View view;
        TrainingPanel training;
        CardPanel card;
        EnvelopeGraph envelope;
        HarmonicsGraph harmonics;
        BrightnessGraph brightness;
        MatchPanel match;
        DetailsPanel details;
        HelpOverlay help;
        Veil veil;
        Section* zoomedSection = nullptr;
    public:
        bool animate = true;
    private:

        Btn modeEars { "Ears" }, modeAuto { "Auto-play" }, loop { "Loop" }, monitor { "Monitor" };
        ValueBox channel, transpose;
        juce::Slider targetLevel;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> targetLevelAttach;
        juce::TextButton helpBtn { "?" }, audioBtn { "Audio / MIDI" };
        swtd::KofiButton kofi;   /* right of the ?, at the edge */
        juce::Rectangle<int> linkArea;
        bool linkOn = false;
        int lastSeq = -1;
        std::unique_ptr<juce::FileChooser> chooser;
        std::unique_ptr<juce::TooltipWindow> tooltip;
    };

    // =================================================================================================

    Editor::Editor (Processor& p) : AudioProcessorEditor (p), proc (p)
    {
        setLookAndFeel (&look);
        body = std::make_unique<Content> (p, *this, look.fonts);
        body->setBounds (0, 0, baseW, baseH);
        addAndMakeVisible (*body);

        proc.onTargetChanged = [this] { if (body) body->targetChanged(); };
        proc.onResult = [this] { if (body) body->refresh (false); };

       #if JucePlugin_Build_Standalone
        if (proc.isStandalone())
            if (auto* h = juce::StandalonePluginHolder::getInstance())
            {
                // R3PL1C4 has to hear the input: the app's feedback guard would silence it
                h->processorHasPotentialFeedbackLoop = false;
                h->getMuteInputValue().setValue (false);
            }
       #endif

        setResizable (true, true);
        if (auto* c = getConstrainer())
        {
            c->setFixedAspectRatio ((double) baseW / baseH);
            c->setSizeLimits (baseW / 2, baseH / 2, baseW * 2, baseH * 2);
        }
        // the project's size, else the last one used anywhere, else as big as the screen allows
        double scale = proc.projectUiScale > 0.0 ? proc.projectUiScale : proc.settings().getDoubleValue ("uiScale", 0.0);
        if (scale <= 0.0)
        {
            scale = 1.0;
            if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
                scale = juce::jmin (d->userArea.getWidth() * 0.9 / baseW, d->userArea.getHeight() * 0.85 / baseH);
        }
       #if R3PL1C4_SELFTEST
        if (auto s = juce::SystemStats::getEnvironmentVariable ("R3PL1C4_UI_SCALE", {}).getDoubleValue(); s > 0.1) scale = s;
       #endif
        scale = juce::jlimit (0.5, 2.0, scale);
        setSize (juce::roundToInt (baseW * scale), juce::roundToInt (baseH * scale));
        startTimerHz (30);
    }

    Editor::~Editor()
    {
        stopTimer();
        proc.onTargetChanged = nullptr;
        proc.onResult = nullptr;
        const double scale = (double) getWidth() / baseW;
        proc.projectUiScale = scale;
        proc.settings().setValue ("uiScale", scale);
        proc.settings().saveIfNeeded();
        body = nullptr;
        setLookAndFeel (nullptr);
    }

    void Editor::paint (juce::Graphics& g) { swtd::drawBackground (g, getLocalBounds().toFloat()); }

   #if R3PL1C4_SELFTEST
    int Editor::selfTestSectionCount() const { return (int) body->sections().size(); }
    void Editor::selfTestZoom (int index)
    {
        body->animate = false;
        body->showHelp (false);
        body->zoom (nullptr);
        if (index >= 0) body->zoom (body->sections()[(size_t) index]);
    }
    void Editor::selfTestRefresh() { body->refresh (true); }
    void Editor::selfTestHelp (bool on) { body->showHelp (on); }
   #endif

    void Editor::resized()
    {
        const float s = (float) getWidth() / (float) baseW;
        body->setTransform (juce::AffineTransform::scale (s));
    }

    void Editor::timerCallback() { body->refresh (false); }

    bool Editor::isInterestedInFileDrag (const juce::StringArray& files)
    {
        for (auto& f : files)
            if (f.endsWithIgnoreCase (".wav") || f.endsWithIgnoreCase (".aif") || f.endsWithIgnoreCase (".aiff")
                || f.endsWithIgnoreCase (".flac") || f.endsWithIgnoreCase (".ogg")) return true;
        return false;
    }

    void Editor::filesDropped (const juce::StringArray& files, int, int)
    {
        for (auto& f : files)
            if (isInterestedInFileDrag ({ f })) { body->loadSample (juce::File (f)); return; }
    }
}
