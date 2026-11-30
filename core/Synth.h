#pragma once
// R3PL1C4 · the reference synth that plays the target sounds.
// A plain subtractive voice (two oscillators, sub, noise, 24 dB low-pass, two envelopes, vibrato), the same
// building blocks every analog-style synth has, so every target can be rebuilt on real hardware.
// Plain C++, no JUCE: the tests and the plugin use the same code.

#include <cstdint>
#include <vector>

namespace r3
{
    enum class Wave { sine, triangle, saw, square, pulse };

    const char* waveName (Wave);

    struct Patch
    {
        Wave wave = Wave::saw;
        float osc2Mix = 0.0f;     // 0..1, a second oscillator with the same wave
        float detune = 0.0f;      // cents, oscillator 2 against oscillator 1
        float sub = 0.0f;         // 0..1, square one octave down
        float noise = 0.0f;       // 0..1, white noise through the filter

        float cutoff = 16.0f;     // filter cutoff in harmonics of the played note (key follow 100 %)
        float resonance = 0.0f;   // 0..1 (1 = just below self-oscillation)
        float envAmount = 0.0f;   // octaves the filter envelope opens the cutoff at its peak
        float fDecay = 0.3f;      // s, filter envelope decay (attack is instant, sustain 0)

        float attack = 0.004f;    // s
        float decay = 0.4f;       // s
        float sustain = 1.0f;     // 0..1
        float release = 0.15f;    // s

        float vibRate = 5.0f;     // Hz
        float vibDepth = 0.0f;    // cents

        int note = 48;            // MIDI note (48 = C3)
        float hold = 1.6f;        // s the key is held
    };

    // The whole note, from key down to silence, as mono audio peaking at -6 dBFS.
    // noteOffSample: where the key is let go.
    std::vector<float> render (const Patch& p, double sampleRate, int* noteOffSample = nullptr, uint32_t seed = 1);

    // Length of the rendered note in seconds (hold + release tail).
    double renderLength (const Patch& p);

    double noteHz (double midiNote);
}
