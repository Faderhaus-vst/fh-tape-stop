// Messprogramm für FH Tape Stop - läuft im Release-CI, Release nur wenn alles grün ist.
#include "TapeStopDsp.h"
#include "PbTest.h"

using namespace pbtest;
using juce::String;

namespace
{
    constexpr double sr = 48000.0;

    void processRange (TapeStopDsp& dsp, Buffer& b, int start, int length, const TapeStopDsp::Settings& s)
    {
        for (int pos = start; pos < start + length; pos += 256)
        {
            Buffer view (b.getArrayOfWritePointers(), b.getNumChannels(), pos, juce::jmin (256, start + length - pos));
            dsp.process (view, s);
        }
    }

    int zeroCrossings (const Buffer& b, int start, int length)
    {
        int count = 0;
        for (int i = start + 1; i < start + length; ++i)
            if ((b.getSample (0, i - 1) < 0.0f) != (b.getSample (0, i) < 0.0f))
                ++count;
        return count;
    }
}

int main()
{
    Report r ("FH Tape Stop");

    // läuft: unverändert, Latenz 0
    {
        TapeStopDsp dsp;
        dsp.prepare (sr, 256, 2);
        auto x = noise (1.0, sr, 0.5f);
        const auto in = x;
        processRange (dsp, x, 0, x.getNumSamples(), {});
        float diff = 0.0f;
        for (int i = 0; i < x.getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (x.getSample (0, i) - in.getSample (0, i)));
        r.check (diff == 0.0f, "Stop aus: Signal bitgenau unverändert, Latenz 0");
    }

    // Abbremsen 500 ms (linear): Tonhöhe sinkt, danach Stille
    {
        TapeStopDsp dsp;
        dsp.prepare (sr, 256, 2);
        TapeStopDsp::Settings s;
        s.stopMs = 500.0f;
        auto x = sine (1000.0, 2.0, sr, 0.5f);
        processRange (dsp, x, 0, 24000, s);
        s.stop = true;
        processRange (dsp, x, 24000, x.getNumSamples() - 24000, s);

        const int early = zeroCrossings (x, 24000, 4800), late = zeroCrossings (x, 24000 + 14400, 4800);
        r.check (early > 150 && late < early * 0.55f,
                 "Abbremsen: Nulldurchgänge pro 100 ms von " + String (early) + " auf " + String (late) + " (Tonhöhe sinkt)");
        r.check (peak (x, 24000 + 24000 + 64) < 1.0e-6f, "nach 500 ms Stillstand: Stille");
        const float step = maxStep (x), natural = 0.5f * juce::MathConstants<float>::twoPi * 1000.0f / (float) sr;
        r.check (step <= natural * 1.05f, "Abbremsen ohne Knackser (größter Schritt " + fmt (step, 4) + ", Sinus " + fmt (natural, 4) + ")");
        r.check (dsp.getState() == TapeStopDsp::State::stopped, "Zustand: steht");
    }

    // Hochfahren 300 ms: danach wieder genau das Eingangssignal ohne Verzögerung
    {
        TapeStopDsp dsp;
        dsp.prepare (sr, 256, 2);
        TapeStopDsp::Settings s;
        s.stopMs = 200.0f;
        s.startMs = 300.0f;
        s.curve = 0.5f;
        auto x = sine (200.0, 3.0, sr, 0.5f);
        const auto in = x;
        processRange (dsp, x, 0, 24000, s);
        s.stop = true;
        processRange (dsp, x, 24000, 24000, s);
        s.stop = false;
        processRange (dsp, x, 48000, x.getNumSamples() - 48000, s);

        const int settled = 48000 + 14400 + 1440 + 256;   // Start + Überblendung + ein Block
        float diff = 0.0f;
        for (int i = settled; i < x.getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (x.getSample (0, i) - in.getSample (0, i)));
        r.check (diff == 0.0f, "nach dem Hochfahren: wieder bitgenau das Original, Latenz 0");
        r.check (dsp.getState() == TapeStopDsp::State::running, "Zustand: läuft");

        const float step = maxStep (x), natural = 0.5f * juce::MathConstants<float>::twoPi * 200.0f / (float) sr;
        r.check (step <= natural * 1.3f, "Stop und Start ohne Knackser (größter Schritt " + fmt (step, 4) + ", Sinus " + fmt (natural, 4) + ")");
    }

    // mitten im Abbremsen wieder loslassen und erneut drücken: stetig, kein Knackser
    {
        TapeStopDsp dsp;
        dsp.prepare (sr, 256, 2);
        TapeStopDsp::Settings s;
        s.stopMs = 1000.0f;
        s.startMs = 500.0f;
        auto x = sine (300.0, 3.0, sr, 0.5f);
        processRange (dsp, x, 0, 12000, s);
        s.stop = true;
        processRange (dsp, x, 12000, 24000, s);    // halb abgebremst
        s.stop = false;
        processRange (dsp, x, 36000, 6000, s);     // halb hochgefahren
        s.stop = true;
        processRange (dsp, x, 42000, 30000, s);
        s.stop = false;
        processRange (dsp, x, 72000, x.getNumSamples() - 72000, s);
        const float step = maxStep (x), natural = 0.5f * juce::MathConstants<float>::twoPi * 300.0f / (float) sr;
        r.check (step <= natural * 1.3f && allFinite (x), "Hin- und Herschalten mitten in der Rampe: kein Knackser (Schritt "
                                                              + fmt (step, 4) + ")");
    }

    // Kurve: + bremst erst spät, - gleich zu Beginn
    {
        r.check (TapeStopDsp::stopSpeed (0.5f, 1.0f) > 0.8f && TapeStopDsp::stopSpeed (0.5f, -1.0f) < 0.25f
                     && near (TapeStopDsp::stopSpeed (0.5f, 0.0f), 0.5f, 1.0e-6f),
                 "Kurve: Geschwindigkeit nach halber Zeit +100 " + fmt (TapeStopDsp::stopSpeed (0.5f, 1.0f)) + ", 0 "
                     + fmt (TapeStopDsp::stopSpeed (0.5f, 0.0f)) + ", -100 " + fmt (TapeStopDsp::stopSpeed (0.5f, -1.0f)));
    }

    // Mono, laut, Stille
    {
        TapeStopDsp dsp;
        dsp.prepare (sr, 256, 1);
        TapeStopDsp::Settings s;
        s.stopMs = 300.0f;
        s.startMs = 100.0f;
        auto x = noise (2.0, sr, 1.0f, 1);
        processRange (dsp, x, 0, 10000, s);
        s.stop = true;
        processRange (dsp, x, 10000, 30000, s);
        s.stop = false;
        processRange (dsp, x, 40000, x.getNumSamples() - 40000, s);
        r.check (allFinite (x) && peak (x) <= 1.5f, "Mono, lautes Rauschen: gültige Werte");

        TapeStopDsp quietDsp;
        quietDsp.prepare (sr, 256, 2);
        auto quiet = silence (1.0, sr);
        s.stop = true;
        processRange (quietDsp, quiet, 0, quiet.getNumSamples(), s);
        r.check (peak (quiet) < 1.0e-6f, "Stille bleibt still");
    }

    return r.finish();
}
