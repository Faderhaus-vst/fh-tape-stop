#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

/** DSP von FH Tape Stop: bremst das Signal wie ein Band oder Plattenspieler bis zum Stillstand ab
    (Tonhöhe und Tempo sinken gemeinsam) und fährt es wieder hoch. Ohne Latenz: im Normalbetrieb geht
    das Signal unverändert durch; nach dem Hochfahren wird kurz auf das aktuelle Signal überblendet. */
class TapeStopDsp
{
public:
    struct Settings
    {
        bool stop = false;          // an = abbremsen und stehen bleiben, aus = (wieder) laufen
        float stopMs = 800.0f;      // Dauer des Abbremsens
        float startMs = 300.0f;     // Dauer des Hochfahrens
        float curve = 0.0f;         // -1 .. +1: 0 linear, + Änderung erst spät, - Änderung gleich zu Beginn
    };

    enum class State { running, stopping, stopped, starting, catchingUp };

    static constexpr float maxStopMs = 5000.0f, maxStartMs = 5000.0f, catchUpMs = 30.0f;

    /** Geschwindigkeit (0..1) beim Abbremsen bzw. Hochfahren an Stelle p (0..1). */
    static float stopSpeed (float p, float curve);
    static float startSpeed (float p, float curve);

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();
    void process (juce::AudioBuffer<float>&, const Settings&);

    State getState() const noexcept     { return state; }
    float getSpeed() const noexcept     { return speed; }
    float getProgress() const noexcept  { return rampLength > 0 ? (float) rampPosition / (float) rampLength : 0.0f; }

private:
    static float exponent (float curve) { return std::pow (3.0f, juce::jlimit (-1.0f, 1.0f, curve)); }
    float read (int channel, double lagSamples) const;

    double sampleRate = 44100.0;
    std::vector<float> tape[2];
    int mask = 0, writePos = 0;

    State state = State::running;
    double lag = 0.0;          // wie weit der Lesekopf hinter dem Schreibkopf liegt (Samples)
    float speed = 1.0f;
    int rampPosition = 0, rampLength = 1;
    int catchUpPosition = 0, catchUpLength = 1;
};
