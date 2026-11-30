#pragma once
// R3PL1C4 · listens to one note and describes it the way a sound designer would:
// pitch, waveform, brightness, resonance, amp envelope, filter movement, vibrato, noise, detune.
// The target and your attempt go through exactly the same analysis, so what differs is the sound, not the method.

#include <vector>

namespace r3
{
    struct Features
    {
        bool ok = false;               // false: no note found (silence)
        double sampleRate = 48000.0;

        // level and timing
        double peakDb = -120.0;        // dBFS of the loudest moment
        bool clipped = false;
        int onset = 0;                 // sample where the note starts
        int noteOff = 0;               // sample where the key was let go (known or estimated)
        double length = 0.0;           // s from onset to silence

        // pitch
        double f0 = 0.0;               // Hz
        double midi = 0.0;             // fractional MIDI note

        // tone (from a steady part of the note)
        double harmonicsDb[32] {};     // harmonic 1..32 in dB relative to the loudest one (-90 = none)
        int harmonicCount = 0;
        double brightness = 1.0;       // spectral centroid in harmonics of f0
        double evenOdd = 0.0;          // dB, even harmonics against odd ones (square: very low, saw: ~-2)
        double tilt = 0.0;             // dB, harmonic 3 against harmonic 1 (how fast the harmonics fall)
        double resonance = 0.0;        // dB, the biggest bump above the harmonics' trend
        double noiseDb = -60.0;        // dB, energy between the harmonics against the total

        // amp envelope
        double attack = 0.0;           // s, 10 % to 90 %
        double sustainDb = 0.0;        // dB of the level just before key up, against the peak
        double decay = 0.0;            // s, peak to (almost) the sustain level
        double release = 0.0;          // s, key up to -20 dB
        bool hasRelease = false;       // false: the sound was gone before key up

        // movement
        double filterEnv = 0.0;        // octaves the brightness falls from the start to the steady part
        double filterDecay = 0.0;      // s until half of that fall
        double vibDepth = 0.0;         // cents (amplitude of the pitch wobble)
        double vibRate = 0.0;          // Hz
        double motion = 0.0;           // dB, how much the harmonics beat (detuned oscillators, chorus)
        bool hasSteady = false;        // a long enough steady part for vibrato / detune

        // for the displays
        std::vector<float> env;        // amp envelope, one value per frame (linear, 1 = peak)
        std::vector<float> bright;     // brightness per frame (harmonics), 0 = too quiet
        double frameSeconds = 0.0;
    };

    struct AnalysisOptions
    {
        int noteOffSample = -1;        // known key-up position (from the start of the buffer); -1: estimate
        double expectedHold = 0.0;     // s the key should be held (helps the estimate); 0: unknown
    };

    Features analyse (const std::vector<float>& mono, double sampleRate, const AnalysisOptions& opt = {});

    // In-place radix-2 FFT (n = power of two). re/im: n values each.
    void fft (std::vector<double>& re, std::vector<double>& im);

    // f0 of a stretch of audio (YIN). 0: no clear pitch.
    double detectPitch (const float* x, int n, double sampleRate, double minHz = 28.0, double maxHz = 2200.0);
}
