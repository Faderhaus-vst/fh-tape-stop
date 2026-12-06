#include "TapeStopDsp.h"

float TapeStopDsp::stopSpeed (float p, float curve)
{
    return 1.0f - std::pow (juce::jlimit (0.0f, 1.0f, p), exponent (curve));
}

float TapeStopDsp::startSpeed (float p, float curve)
{
    return stopSpeed (1.0f - p, curve);   // spiegelbildlich zum Abbremsen
}

void TapeStopDsp::prepare (double sr, int, int)
{
    sampleRate = sr;
    const int size = juce::nextPowerOfTwo ((int) std::ceil ((maxStopMs + maxStartMs + 1000.0f) * sr / 1000.0));
    mask = size - 1;
    for (auto& t : tape)
        t.assign ((size_t) size, 0.0f);
    catchUpLength = juce::jmax (1, (int) (catchUpMs * sr / 1000.0));
    reset();
}

void TapeStopDsp::reset()
{
    for (auto& t : tape)
        std::fill (t.begin(), t.end(), 0.0f);
    writePos = 0;
    lag = 0.0;
    speed = 1.0f;
    state = State::running;
    rampPosition = 0;
}

float TapeStopDsp::read (int channel, double lagSamples) const
{
    const auto& b = tape[channel];
    const int whole = (int) lagSamples;
    const float f = (float) (lagSamples - whole);
    const int i0 = (writePos - whole) & mask;           // jüngeres Sample
    const float x0 = b[(size_t) i0];
    if (f == 0.0f)
        return x0;

    const float x1 = b[(size_t) ((i0 - 1) & mask)];     // älteres Sample
    if (whole < 1)
        return x0 + f * (x1 - x0);                      // ganz vorne: linear (keine "Zukunft" lesen)

    // kubisch (Hermite) zwischen x0 und x1, Nachbarn xm (jünger) und x2 (älter)
    const float xm = b[(size_t) ((i0 + 1) & mask)], x2 = b[(size_t) ((i0 - 2) & mask)];
    const float c1 = 0.5f * (x1 - xm);
    const float c2 = xm - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    const float c3 = 0.5f * (x2 - xm) + 1.5f * (x0 - x1);
    return ((c3 * f + c2) * f + c1) * f + x0;
}

void TapeStopDsp::process (juce::AudioBuffer<float>& buffer, const Settings& s)
{
    const int n = buffer.getNumSamples();
    const int channels = juce::jmin (2, buffer.getNumChannels());
    const int stopLength = juce::jmax (1, (int) (juce::jlimit (1.0f, maxStopMs, s.stopMs) * sampleRate / 1000.0));
    const int startLength = juce::jmax (1, (int) (juce::jlimit (1.0f, maxStartMs, s.startMs) * sampleRate / 1000.0));
    const float e = exponent (s.curve);
    const double maxLag = (double) mask - 8.0;

    // Schalter umgelegt: Rampe so ansetzen, dass die Geschwindigkeit stetig weiterläuft
    if (s.stop && (state == State::running || state == State::starting || state == State::catchingUp))
    {
        if (state == State::catchingUp)
        {
            lag = 0.0;   // Überblendung abbrechen: vom aktuellen Signal aus abbremsen
            speed = 1.0f;
        }
        rampLength = stopLength;
        rampPosition = (int) std::round (std::pow (juce::jlimit (0.0f, 1.0f, 1.0f - speed), 1.0f / e) * (float) rampLength);
        state = State::stopping;
    }
    else if (! s.stop && (state == State::stopping || state == State::stopped))
    {
        if (state == State::stopped)
            lag = 0.0;   // still: Lesekopf springt unhörbar auf "jetzt"
        rampLength = startLength;
        rampPosition = (int) std::round ((1.0f - std::pow (juce::jlimit (0.0f, 1.0f, 1.0f - speed), 1.0f / e)) * (float) rampLength);
        state = State::starting;
    }

    for (int i = 0; i < n; ++i)
    {
        for (int ch = 0; ch < channels; ++ch)
            tape[ch][(size_t) writePos] = buffer.getSample (ch, i);

        if (state == State::running)
        {
            // unverändert durch (Puffer wird nur beschrieben)
        }
        else if (state == State::stopped)
        {
            for (int ch = 0; ch < channels; ++ch)
                buffer.setSample (ch, i, 0.0f);
        }
        else if (state == State::catchingUp)
        {
            // Band läuft wieder mit 1, liegt aber zurück: kurz auf das aktuelle Signal überblenden
            // (linear: beide Seiten sind dasselbe Material, gleiche Leistung würde den Pegel anheben)
            const float t = ((float) catchUpPosition + 0.5f) / (float) catchUpLength;
            const float newGain = t * t * (3.0f - 2.0f * t), oldGain = 1.0f - newGain;
            for (int ch = 0; ch < channels; ++ch)
                buffer.setSample (ch, i, oldGain * read (ch, lag) + newGain * buffer.getSample (ch, i));
            if (++catchUpPosition >= catchUpLength)
            {
                state = State::running;
                lag = 0.0;
            }
        }
        else
        {
            const float p = ((float) rampPosition + 0.5f) / (float) rampLength;
            speed = state == State::stopping ? 1.0f - std::pow (p, e) : 1.0f - std::pow (1.0f - p, e);

            // sehr langsam = tiefer als hörbar: weich ausblenden statt Gleichspannung auszugeben
            const float fade = juce::jmin (1.0f, speed * 10.0f);
            const float gain = fade * fade * (3.0f - 2.0f * fade);
            for (int ch = 0; ch < channels; ++ch)
                buffer.setSample (ch, i, gain * read (ch, lag));

            lag = juce::jmin (maxLag, lag + (1.0 - speed));

            if (++rampPosition >= rampLength)
            {
                if (state == State::stopping)
                {
                    state = State::stopped;
                    speed = 0.0f;
                }
                else
                {
                    speed = 1.0f;
                    catchUpPosition = 0;
                    state = lag > 1.0e-6 ? State::catchingUp : State::running;
                }
            }
        }

        writePos = (writePos + 1) & mask;
    }
}
