// Test builds: the processor driven like a DAW would. A fake synth on the input answers the target.
#include <cstdio>
#include <thread>

#include "LinkServer.h"
#include "Processor.h"
#include "Synth.h"

using namespace r3;
static int fails = 0;
#define CHECK(c) do { if (! (c)) { std::printf ("FAIL %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static void setParam (Processor& p, const char* id, float v)
{
    if (auto* prm = p.params.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

// Runs blocks: input = `synth` from `startAt` on; MIDI out is handed to `onMidi`.
static void run (Processor& p, double seconds, const std::vector<float>& synth, int startAt, int& clock,
                 std::function<void (const juce::MidiMessage&, int)> onMidi = {})
{
    const int bs = 256;
    juce::AudioBuffer<float> buf (2, bs);
    const int blocks = (int) (seconds * 48000.0 / bs);
    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < bs; ++i)
        {
            const int k = clock + i - startAt;
            const float v = (startAt >= 0 && k >= 0 && k < (int) synth.size()) ? synth[(size_t) k] * 0.7f : 0.0f;
            buf.setSample (0, i, v);
            buf.setSample (1, i, v);
        }
        juce::MidiBuffer midi;
        p.processBlock (buf, midi);
        for (auto m : midi) if (onMidi) onMidi (m.getMessage(), clock + m.samplePosition);
        clock += bs;
        if (b % 8 == 0) std::this_thread::sleep_for (std::chrono::milliseconds (1));   // let the worker run
    }
}

static Result waitResult (Processor& p, int& clock)
{
    std::vector<float> none;
    for (int i = 0; i < 400 && p.phase() != Phase::resting; ++i)
    {
        std::this_thread::sleep_for (std::chrono::milliseconds (10));
        run (p, 0.02, none, -1, clock);
    }
    return p.shown().result;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    Processor p;
    p.prepareToPlay (48000, 256);
    int clock = 0;

    // ---- EARS: the user plays the right sound after a while
    p.selectChallenge (9);     // L2-02 Pluck
    auto t = p.target();
    CHECK (t != nullptr && t->challenge.id == "L2-02");
    std::vector<float> none;
    run (p, 0.3, none, -1, clock);
    CHECK (p.phase() == Phase::armed);
    auto same = render (t->challenge.patch, 48000.0, nullptr, 5);
    run (p, renderLength (t->challenge.patch) + 1.2, same, clock + 4800, clock);
    auto r = waitResult (p, clock);
    std::printf ("ears, same sound: %.1f (%s)\n", r.match, r.problem.c_str());
    CHECK (r.ok && r.match > 90.0);

    // ---- a brighter attempt: the first tip is the filter
    run (p, 0.6, none, -1, clock);   // quiet, so it arms again
    CHECK (p.phase() == Phase::armed);
    auto brighter = t->challenge.patch;
    brighter.cutoff *= 3.0f;
    auto b = render (brighter, 48000.0, nullptr, 5);
    run (p, renderLength (brighter) + 1.2, b, clock + 2400, clock);
    r = waitResult (p, clock);
    std::printf ("ears, brighter: %.1f, tip: %s\n", r.match, r.tips.empty() ? "-" : r.tips[0].text.c_str());
    CHECK (r.ok && r.match < 85.0 && ! r.tips.empty() && r.tips[0].dim == Dim::brightness);

    // ---- LISTEN plays the target on the output
    {
        p.listen();
        juce::AudioBuffer<float> buf (2, 256);
        float peak = 0.0f;
        for (int i = 0; i < 40; ++i)
        {
            buf.clear();
            juce::MidiBuffer m;
            p.processBlock (buf, m);
            peak = juce::jmax (peak, buf.getMagnitude (0, 0, 256));
        }
        CHECK (peak > 0.05f);
        p.stop();
        run (p, 2.5, none, -1, clock);
    }

    // ---- AUTO-PLAY: note on / off go out, the fake synth answers with latency
    setParam (p, "autoPlay", 1.0f);
    setParam (p, "midiChannel", 3.0f);
    run (p, 0.1, none, -1, clock);
    CHECK (p.phase() == Phase::idle);
    p.tryNow();
    int onAt = -1, offAt = -1, noteSeen = -1, chSeen = -1;
    std::vector<float> answer = render (t->challenge.patch, 48000.0, nullptr, 9);
    auto midiSpy = [&] (const juce::MidiMessage& m, int at)
    {
        if (m.isNoteOn()) { onAt = at; noteSeen = m.getNoteNumber(); chSeen = m.getChannel(); }
        if (m.isNoteOff()) offAt = at;
    };
    // the answer starts 7 ms after note-on (we only know note-on after the first block, so start it there)
    run (p, 0.01, none, -1, clock, midiSpy);
    CHECK (onAt >= 0 && noteSeen == t->note && chSeen == 3);
    run (p, renderLength (t->challenge.patch) + 1.0, answer, onAt + 336, clock, midiSpy);
    CHECK (offAt > onAt && std::abs ((offAt - onAt) - (int) (t->hold * 48000.0)) < 300);
    r = waitResult (p, clock);
    std::printf ("auto-play: %.1f\n", r.match);
    CHECK (r.ok && r.match > 90.0);

    // ---- state round trip
    p.selectChallenge (20);
    juce::MemoryBlock mb;
    p.getStateInformation (mb);
    Processor q;
    q.setStateInformation (mb.getData(), (int) mb.getSize());
    CHECK (q.target()->challenge.id == p.target()->challenge.id);
    CHECK (q.autoPlay() && (int) q.params.getRawParameterValue ("midiChannel")->load() == 3);

    // ---- endless and transpose
    p.selectEndless (3, true);
    CHECK (p.target()->challenge.id == "ENDLESS" && p.target()->challenge.level == 3);
    const int before = p.target()->note;
    p.selectChallenge (0);
    const int n0 = p.target()->note;
    setParam (p, "transpose", 12.0f);
    p.selectChallenge (0);      // (the plugin rebuilds on its own via the message loop; here directly)
    CHECK (p.target()->note == n0 + 12);
    juce::ignoreUnused (before);

    // ---- the link's JSON is valid
    const auto json = juce::JSON::parse (p.linkJson());
    CHECK (json.isObject() && json["app"].toString() == "R3PL1C4" && (int) json["target"]["note"] == n0 + 12);

    // ---- the 0MN1 link answers on 127.0.0.1, with CORS for 0MN1's page only
    {
        p.link().setState (p.linkJson());
        auto get = [&] (const juce::String& path, const juce::String& origin)
        {
            juce::StreamingSocket s;
            if (! s.connect ("127.0.0.1", p.link().port(), 1000)) return juce::String();
            const auto req = "GET " + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\n" + (origin.isNotEmpty() ? "Origin: " + origin + "\r\n" : juce::String()) + "\r\n";
            s.write (req.toRawUTF8(), (int) req.getNumBytesAsUTF8());
            juce::MemoryOutputStream mo;
            char b[4096];
            for (int i = 0; i < 50; ++i)
            {
                if (s.waitUntilReady (true, 100) != 1) continue;
                const int n = s.read (b, sizeof (b), false);
                if (n <= 0) break;
                mo.write (b, (size_t) n);
            }
            return mo.toString();
        };
        CHECK (p.link().port() >= LinkServer::firstPort);
        const auto ok = get ("/r3pl1c4/state", "https://swtdr34mz-afk.github.io");
        CHECK (ok.startsWith ("HTTP/1.1 200") && ok.contains ("Access-Control-Allow-Origin: https://swtdr34mz-afk.github.io") && ok.contains ("\"app\":\"R3PL1C4\""));
        CHECK (get ("/r3pl1c4/state", "https://evil.example").startsWith ("HTTP/1.1 403"));
        CHECK (get ("/nothing", {}).startsWith ("HTTP/1.1 404"));
        CHECK (p.link().connected());
    }

    std::printf (fails == 0 ? "Processor test passed.\n" : "Processor test FAILED.\n");
    return fails == 0 ? 0 : 1;
}
