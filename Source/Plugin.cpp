#include "PbPlugin.h"
#include "TapeStopDsp.h"

using namespace juce;

namespace
{
    /** Anzeige mit einer Aufgabe: die Geschwindigkeit beim Abbremsen und Hochfahren, mit der aktuellen Stelle. */
    class SpeedDisplay : public pb::Display, private Timer
    {
    public:
        SpeedDisplay (pb::Processor& p, std::atomic<int>& stateRef, std::atomic<float>& progressRef)
            : processor (p), state (stateRef), progress (progressRef) { startTimerHz (30); }

        void paintBackground (Graphics& g, Rectangle<float> bounds, const ds::AluTheme& t, Colour) override
        {
            auto area = plotArea (bounds);
            // Raster: halbe Geschwindigkeit, volle Geschwindigkeit als Hauptlinie oben, Stillstand unten
            g.setColour (t.grid);
            g.drawHorizontalLine (roundToInt (area.getCentreY()), area.getX(), area.getRight());
            g.setColour (t.gridStrong);
            g.drawHorizontalLine (roundToInt (area.getY()), area.getX(), area.getRight());
            g.drawHorizontalLine (roundToInt (area.getBottom()), area.getX(), area.getRight());

            // Skala: volle Geschwindigkeit oben rechts
            g.setFont (ds::alu::scaleFont());
            g.setColour (t.scale);
            g.drawText ("100 %", Rectangle<float> (area.getRight() - 60.0f, bounds.getY() + 2.0f, 60.0f, area.getY() - bounds.getY() - 2.0f),
                        Justification::centredRight);
        }

        void paintContent (Graphics& g, Rectangle<float> bounds, const ds::AluTheme& t, Colour pc) override
        {
            const float stopMs = processor.param ("stopTime"), startMs = processor.param ("startTime");
            const float curve = processor.param ("curve") / 100.0f;

            auto area = plotArea (bounds);
            auto labels = bounds.reduced (16.0f, 10.0f).removeFromBottom (18.0f);

            // Stop-Teil links, Start-Teil rechts, Breite nach Dauer (jeweils mindestens ein Viertel)
            const float gap = 24.0f, total = area.getWidth() - gap;
            const float stopShare = jlimit (0.25f, 0.75f, stopMs / (stopMs + startMs));
            auto stopArea = area.removeFromLeft (total * stopShare);
            area.removeFromLeft (gap);
            auto startArea = area;

            auto fmtMs = [] (float ms) { return ms >= 1000.0f ? String (ms / 1000.0f, 2) + " s" : String (roundToInt (ms)) + " ms"; };
            auto drawLabel = [&] (const String& name, const String& value, Rectangle<float> r)
            {
                g.setFont (ds::alu::scaleFont());
                g.setColour (t.scale);
                g.drawText (name + "  " + value, r, Justification::centredLeft);
            };
            drawLabel ("STOP", fmtMs (stopMs), labels.withWidth (stopArea.getWidth()));
            drawLabel ("START", fmtMs (startMs), labels.withTrimmedLeft (startArea.getX() - labels.getX()));

            auto curvePath = [&] (Rectangle<float> r, bool stopping)
            {
                Path path;
                for (int k = 0; k <= 64; ++k)
                {
                    const float p = (float) k / 64.0f;
                    const float v = stopping ? TapeStopDsp::stopSpeed (p, curve) : TapeStopDsp::startSpeed (p, curve);
                    const Point<float> pt (r.getX() + p * r.getWidth(), r.getBottom() - v * r.getHeight());
                    k == 0 ? path.startNewSubPath (pt) : path.lineTo (pt);
                }
                return path;
            };

            for (auto [r, stopping] : { std::pair { stopArea, true }, std::pair { startArea, false } })
            {
                const auto path = curvePath (r, stopping);
                Path fill (path);
                fill.lineTo (r.getRight(), r.getBottom());
                fill.lineTo (r.getX(), r.getBottom());
                fill.closeSubPath();
                g.setColour (pc.withAlpha (0.15f));
                g.fillPath (fill);
                ds::alu::strokeGlow (g, path, pc, 2.0f, 2.2f);
            }

            // aktuelle Stelle
            const auto st = (TapeStopDsp::State) state.load();
            const float p = progress.load();
            Point<float> dot;
            if (st == TapeStopDsp::State::stopping)
                dot = { stopArea.getX() + p * stopArea.getWidth(), stopArea.getBottom() - TapeStopDsp::stopSpeed (p, curve) * stopArea.getHeight() };
            else if (st == TapeStopDsp::State::starting)
                dot = { startArea.getX() + p * startArea.getWidth(), startArea.getBottom() - TapeStopDsp::startSpeed (p, curve) * startArea.getHeight() };
            else if (st == TapeStopDsp::State::stopped)
                dot = { stopArea.getRight(), stopArea.getBottom() };
            else
                dot = { stopArea.getX(), stopArea.getY() };

            ds::alu::drawHandle (g, dot, pc, t);
        }

    private:
        /** Zeichenfläche für die Kurven, unten Platz für die Beschriftung. */
        static Rectangle<float> plotArea (Rectangle<float> bounds)
        {
            auto area = bounds.reduced (16.0f, 10.0f);
            area.removeFromBottom (24.0f);
            return area.withTrimmedTop (6.0f);
        }

        void timerCallback() override
        {
            const String key = String (processor.param ("stopTime")) + "|" + String (processor.param ("startTime")) + "|"
                             + String (processor.param ("curve")) + "|" + String (state.load()) + "|" + String (progress.load(), 3);
            if (key != lastKey)
            {
                lastKey = key;
                repaint();
            }
        }

        pb::Processor& processor;
        std::atomic<int>& state;
        std::atomic<float>& progress;
        String lastKey;
    };
}

/** FH Tape Stop: bremst das Signal wie ein Band ab und fährt es wieder hoch. Latenz 0. */
class TapeStopProcessor : public pb::Processor
{
public:
    TapeStopProcessor() : pb::Processor (createLayout()) {}

    static pb::Layout createLayout()
    {
        pb::Layout layout;
        layout.add (pb::boolParam ("stop", "param.stop", false));
        layout.add (pb::msParam ("stopTime", "param.stopTime", 50.0f, TapeStopDsp::maxStopMs, 800.0f));
        layout.add (pb::msParam ("startTime", "param.startTime", 10.0f, TapeStopDsp::maxStartMs, 300.0f));
        layout.add (pb::floatParam ("curve", "param.curve", -100.0f, 100.0f, 0.0f, {}, 0.0f, 0));
        return layout;
    }

    StringArray getEditorParameters() const override { return { "stop", "stopTime", "startTime", "curve" }; }
    Point<int> getEditorSize() const override { return { 560, 340 }; }

    std::vector<pb::Preset> getFactoryPresets() const override
    {
        return {
            { "Schnell", "Sofort-Stopp",           { { "stopTime", 80 },   { "startTime", 10 } } },
            { "Schnell", "Kurzer Bremser",         { { "stopTime", 300 },  { "startTime", 100 }, { "curve", 20 } } },
            { "Schnell", "Platte aus",             { { "stopTime", 600 },  { "startTime", 150 }, { "curve", -50 } } },

            { "Langsam", "Auslaufen",              { { "stopTime", 2000 }, { "startTime", 300 }, { "curve", 30 } } },
            { "Langsam", "Langer Anlauf",         { { "stopTime", 400 },  { "startTime", 2000 }, { "curve", -30 } } },
            { "Langsam", "Aus und an",             { { "stopTime", 2500 }, { "startTime", 2500 } } },
            { "Langsam", "Ganz langsam",            { { "stopTime", 5000 }, { "startTime", 5000 }, { "curve", 60 } } },
        };
    }
    Colour getPluginColour() const override { return Colour (0xFFFFC23D); }
    std::unique_ptr<Component> createDisplay() override { return std::make_unique<SpeedDisplay> (*this, state, progress); }

    void prepareDsp (double newSampleRate, int maxBlockSize, int numChannels) override
    {
        dsp.prepare (newSampleRate, maxBlockSize, numChannels);
    }

    void resetDsp() override { dsp.reset(); }

    void processDsp (AudioBuffer<float>& buffer) override
    {
        TapeStopDsp::Settings s;
        s.stop = param ("stop") > 0.5f;
        s.stopMs = param ("stopTime");
        s.startMs = param ("startTime");
        s.curve = param ("curve") / 100.0f;
        dsp.process (buffer, s);
        state.store ((int) dsp.getState());
        progress.store (dsp.getProgress());
    }

private:
    TapeStopDsp dsp;
    std::atomic<int> state { 0 };
    std::atomic<float> progress { 0.0f };
};

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TapeStopProcessor(); }
